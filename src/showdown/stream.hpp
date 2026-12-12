// A battle driven as Showdown's BattleStream drives one, writing what
// tools/trace.cjs records in the same lines: draws, choices as tried, log
// updates, and what each side is sent. A test compares the two line by line.

#pragma once

#include <string>
#include <vector>

#include "../sim.hpp"
#include "text.hpp"

namespace sv::showdown {

// Side.emitChoiceError's message for a refused choice.
inline std::string error_text(const ChoiceResult& r, const Battle& b, const Names& names, std::string_view input = {}) {
  using Error = ChoiceResult::Error;
  const auto name = [&](Ref p) { return names.teams[p.side].names[p.index]; };
  const auto state = [](RequestState s) {
    switch (s) {
    case RequestState::TeamPreview: return "teampreview";
    case RequestState::Move: return "move";
    case RequestState::Switch: return "switch";
    case RequestState::None: break;
    }
    return "";
  };
  (void)b;
  // What followed the choice's first word, as Side.choose trims it.
  const auto data = [&] {
    const auto trim = [](std::string_view text) {
      while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
      while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
      return text;
    };
    const std::string_view piece = trim(input);
    const size_t space = piece.find(' ');
    return std::string(space == std::string_view::npos ? std::string_view() : trim(piece.substr(space + 1)));
  };
  const std::string number = r.nan ? "NaN" : std::to_string(r.number);
  switch (r.error) {
  case Error::None: break;
  case Error::NotYourTurn: return "Can't do anything: It's not your turn";
  case Error::GameOver: return "Can't do anything: The game is over";
  case Error::CantUndo: return "Can't undo: A trapping/disabling effect would cause undo to leak information";
  case Error::NeedResponse: return std::string(r.for_move ? "Can't move" : "Can't switch") + ": You need a " + state(r.state) + " response";
  case Error::NoSuchMove: return "Can't move: Your " + name(r.pokemon) + " doesn't have a move " + std::to_string(r.number);
  case Error::MoveDisabled: return "Can't move: " + name(r.pokemon) + "'s " + std::string(name_of(r.move)) + " is disabled";
  case Error::CantTerastallize: return "Can't move: " + name(r.pokemon) + " can't Terastallize.";
  case Error::NoSuchSlot: return "Can't switch: You do not have a Pokémon in slot " + std::to_string(r.number) + " to switch to";
  case Error::SwitchToActive: return "Can't switch: You can't switch to an active Pokémon";
  case Error::SwitchToFainted: return "Can't switch: You can't switch to a fainted Pokémon";
  case Error::Trapped: return "Can't switch: The active Pokémon is trapped";
  case Error::MustSwitch: return "Can't pass: You need to switch in a Pokémon to replace " + name(r.pokemon);
  case Error::NotFainted: return "Can't switch: You have to pass to a fainted Pokémon";
  case Error::NotTeamPreview: return "Can't choose for Team Preview: You're not in a Team Preview phase";
  case Error::SwitchInOnce: return "Can't switch: The Pokémon in slot " + std::to_string(r.number) + " can only switch in once";
  case Error::NoSuchName: return "Can't switch: You do not have a Pokémon named \"" + data() + "\" to switch to";
  case Error::NeedSelect: return "Can't switch: You need to select a Pokémon to switch in";
  case Error::TeamNoSuchSlot: return "Can't choose for Team Preview: You do not have a Pokémon in slot " + number;
  case Error::TeamSwitchInOnce: return "Can't choose for Team Preview: The Pokémon in slot " + number + " can only switch in once";
  case Error::MustMove: return "Can't pass: Your " + name(r.pokemon) + " must make a move (or switch)";
  case Error::PassNotAsked: return "Can't pass: Not a move or switch request";
  case Error::PassData: return "Unrecognized data after \"pass\": " + data();
  case Error::ShiftNotMove: return "Can't shift: You can only shift during a move phase";
  case Error::ShiftNotTriples: return "Can't shift: You can only shift to the center in triples";
  case Error::TooManyChoices: return "Can't make choices: You sent choices for " + number + " Pokémon, but this is a singles game!";
  case Error::Unrecognized: return "Unrecognized choice: " + std::string(input);
  case Error::NoMoveMatching: {
    // The id of what followed `move`, less its target and its event.
    std::string text = data();
    for (bool more = true; more;) {
      more = false;
      const size_t n = text.size();
      const auto blank = [](char ch) { return ch == ' ' || ch == '\t'; };
      const bool digit = n >= 2 && text[n - 1] >= '1' && text[n - 1] <= '3';
      const bool signed_ = digit && n >= 3 && (text[n - 2] == '+' || text[n - 2] == '-') && blank(text[n - 3]);
      if (digit && (blank(text[n - 2]) || signed_) && to_id(text) != "conversion2") {
        text.resize(n - 2), more = true;
        while (!text.empty() && blank(text.back())) text.pop_back();
        while (!text.empty() && blank(text.front())) text.erase(0, 1);
      } else if (text.ends_with(" terastal")) {
        text.resize(n - 9), more = true;
      } else if (text.ends_with(" terastallize")) {
        text.resize(n - 13), more = true;
      }
    }
    std::string id = to_id(text);
    if (id.starts_with("hiddenpower")) id = "hiddenpower";
    return "Can't move: Your " + name(r.pokemon) + " doesn't have a move matching " + id;
  }
  case Error::InvalidTarget: return "Can't move: Invalid target for " + std::string(name_of(r.move));
  case Error::NoTargetToChoose: return "Can't move: You can't choose a target for " + std::string(name_of(r.move));
  case Error::Conflicting: return "Conflicting arguments for \"move\": " + data();
  case Error::FightSafe: return "Can't move: " + name(r.pokemon) + "'s Fight button is known to be safe";
  case Error::TestFight: break;
  }
  return "";
}

// A battle as it is made, made by the compiler: one more is a copy of it,
// which is quicker than making it field by field.
inline constexpr Battle NEW_BATTLE{};

struct Stream {
  Battle battle = NEW_BATTLE;
  Out out;
  std::vector<Draw> draws;
  Ctx ctx;
  Names names;
  std::vector<std::string> lines;
  // With `joined` set, the lines go into `text` instead, each ended by a
  // newline: the same characters, and no string made for each line. Whoever
  // reads `text` clears it, and it keeps its room.
  bool joined = false;
  std::string text;
  size_t sent_log = 0, sent_draws = 0;
  RequestCache requests; // each Pokémon's part of the last request it was in

  Stream() : ctx(battle, out) {
    out.draws = &draws;
    out.log.reserve(2048);
  }

  // Battle.sendUpdates (battle.ts:3325): the new log lines, then the requests
  // if they were not sent yet. The draws made since the last call come
  // first, as the recorder writes them when they are made.
  // What `fn` writes, to wherever the lines go.
  template <typename Fn> void write_lines(Fn&& fn) {
    if (joined) {
      Cursor w(text, 1024);
      fn(Lines{nullptr, &w});
    } else {
      fn(Lines{&lines, nullptr});
    }
  }
  void send_updates() {
    write_lines([&](const Lines& to) { send_updates(to); });
  }
  void send_updates(const Lines& to) {
    for (; sent_draws < draws.size(); sent_draws++) {
      const Draw& d = draws[sent_draws];
      to.line(64, [&](Cursor& w) {
        w.put("d ");
        for (const int32_t argument : {d.from, d.to}) {
          if (argument < 0) w.put("- ");
          else w.number(argument), w.put(' ');
        }
        w.number(d.result), w.put(' '), w.number(d.log_lines);
      });
    }
    if (sent_log < out.log.size()) {
      to.line(1, [](Cursor& w) { w.put('U'); });
      for (; sent_log < out.log.size(); sent_log++) write(out.log[sent_log], battle, names, to, "u ");
    }
    if (!battle.sent_requests) {
      for (int side = 0; side < 2; side++) send_request(to, side);
      battle.sent_requests = true;
    }
  }
  void send_request(const Lines& to, int side) {
    to.line(4096, [&](Cursor& w) {
      w.put(side == 0 ? std::string_view("s p1 |request|") : std::string_view("s p2 |request|"));
      write_request_json(w, battle, side, names, &requests);
    });
  }
  void send_request(int side) {
    write_lines([&](const Lines& to) { send_request(to, side); });
  }
  // A line made of pieces.
  void send(std::initializer_list<std::string_view> pieces) {
    size_t length = 0;
    for (const std::string_view piece : pieces) length += piece.size();
    write_lines([&](const Lines& to) {
      to.line(length, [&](Cursor& w) {
        for (const std::string_view piece : pieces) w.put(piece);
      });
    });
  }

  // `>start`, `>player p1` and `>player p2` written as one chunk. `format`
  // is a place in FORMATS: FORMAT_OU or FORMAT_RANDOM_BATTLE.
  void start(const PRNG& prng, const Team& p1, const Team& p2, uint8_t format = FORMAT_OU) {
    battle.format = format;
    battle.prng = prng;
    construct(ctx);
    set_player(ctx, 0, p1);
    set_player(ctx, 1, p2);
    sv::start(ctx);
    send_updates();
  }

  // `>forcewin p1`, `>forcetie`, `>forcelose p1`: the game is ended from
  // outside, as a server ends it for a player who forfeits or runs out of
  // time. Battle.win, and Battle.lose, which in singles is the other's win.
  void force(std::string_view command) {
    send({"x ", command});
    if (command == "forcetie") win(ctx, -1);
    else if (command == "forcewin p1" || command == "forcelose p2") win(ctx, 0);
    else if (command == "forcewin p2" || command == "forcelose p1") win(ctx, 1);
    else throw Unported{"a command the engine does not read: " + std::string(command)};
    send_updates();
  }

  // `>p1 switch 3`: Battle.choose, then the updates.
  void choose(int side, std::string_view text) {
    send({"c ", side == 0 ? "p1 " : "p2 ", text});
    // `>p1 undo`: Battle.undoChoice.
    if (text == "undo") {
      const ChoiceResult result = undo_choice(ctx, side);
      if (!result) send({"s ", side == 0 ? "p1" : "p2", " |error|[Invalid choice] ", error_text(result, battle, names, text)});
      else if (result.updated) send_request(side);
      send_updates();
      return;
    }
    // A switch to what is no place (`switch 0`, `switch bob`) is to Showdown
    // a switch to the first Pokémon of that name, whatever its case, or of
    // that species. The names are kept here: the place is found here, and
    // chosen by its number.
    std::string by_name;
    {
      const auto trim = [](std::string_view t) {
        while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
        while (!t.empty() && (t.back() == ' ' || t.back() == '\t')) t.remove_suffix(1);
        return t;
      };
      const std::string_view piece = trim(text);
      const size_t space = piece.find(' ');
      const std::string_view slot = space == std::string_view::npos ? std::string_view() : trim(piece.substr(space + 1));
      int64_t number = 0;
      if (piece.substr(0, space) == "switch" && !slot.empty() && text.find(',') == std::string_view::npos &&
          !(parse_int(slot, number) && number >= 1)) {
        // toLowerCase for the letters of Latin, Greek and Cyrillic; `known`
        // is cleared by a letter from elsewhere, whose lower case is not
        // known here.
        const auto lower = [](std::string_view t, bool& known) {
          std::string out;
          for (size_t i = 0; i < t.size();) {
            const uint8_t lead = uint8_t(t[i]);
            if (lead < 0x80) {
              out += lead >= 'A' && lead <= 'Z' ? char(lead - 'A' + 'a') : char(lead);
              i++;
              continue;
            }
            // Its length in bytes; punctuation and the scripts of East Asia
            // have no case, and whatever else is not Latin, Greek or
            // Cyrillic is not known.
            const size_t length = (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
            if (length != 2 || i + 1 >= t.size()) {
              uint32_t wide = 0;
              if (length == 3 && i + 2 < t.size()) wide = uint32_t(lead & 0x0F) << 12 | uint32_t(uint8_t(t[i + 1]) & 0x3F) << 6 | (uint8_t(t[i + 2]) & 0x3F);
              if (!((wide >= 0x2000 && wide <= 0x20FF) || (wide >= 0x3000 && wide <= 0xD7FF))) known = false;
              out.append(t.substr(i, length));
              i += length;
              continue;
            }
            uint32_t cp = uint32_t(lead & 0x1F) << 6 | (uint8_t(t[i + 1]) & 0x3F);
            if ((cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) || (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) || (cp >= 0x410 && cp <= 0x42F)) cp += 32;
            else if (cp >= 0x400 && cp <= 0x40F) cp += 80;
            else if (cp == 0x130 || cp == 0x178) known = false;
            else if (((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14A && cp <= 0x177)) && cp % 2 == 0) cp += 1;
            else if (((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E)) && cp % 2 == 1) cp += 1;
            // (Showdown's own "Flabébé" is spelt with combining accents,
            // U+0300 and on, which have no case.)
            else if (cp >= 0x180 && !(cp >= 0x300 && cp <= 0x36F) && !(cp >= 0x3B1 && cp <= 0x3C9) && !(cp >= 0x430 && cp <= 0x45F)) known = false;
            out += char(0xC0 | cp >> 6), out += char(0x80 | (cp & 0x3F));
            i += 2;
          }
          return out;
        };
        const Side& s = battle.sides[size_t(side)];
        for (int position = 0; by_name.empty() && position < s.size; position++) {
          const uint8_t index = index_at(s, position);
          const std::string& name = names.teams[size_t(side)].names[index];
          bool known = true;
          const bool same = lower(slot, known) == lower(name, known);
          if (!same && !known) throw Unported{"a Pokémon chosen by a name in letters whose lower case the engine does not know"};
          if (same || choice_id(slot) == id_of(s.pokemon[index].species)) by_name = "switch " + std::to_string(position + 1);
        }
      }
    }
    const ChoiceResult result = sv::choose(ctx, side, by_name.empty() ? text : std::string_view(by_name));
    if (!result) {
      // Side.emitChoiceError (side.ts:527).
      if (!result.silent) {
        send({"s ", side == 0 ? "p1" : "p2", " |error|[", result.updated ? "Unavailable" : "Invalid", " choice] ",
              error_text(result, battle, names, text)});
      }
      if (result.updated) send_request(side);
    }
    send_updates();
  }
};

// A seed as Showdown writes it: `gen5,<16 hex digits>`, `sodium,<hex>` or
// four numbers.
inline bool parse_seed(std::string_view text, PRNG& prng) {
  const auto hex = [](char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; };
  if (text.starts_with("gen5,")) {
    uint64_t seed = 0;
    for (const char ch : text.substr(5)) {
      if (hex(ch) < 0) return false;
      seed = seed << 4 | uint64_t(hex(ch));
    }
    prng = PRNG::gen5(seed);
    return true;
  }
  if (text.starts_with("sodium,")) {
    std::array<uint8_t, 32> key{};
    const std::string_view digits = text.substr(7);
    if (digits.size() > 64) return false;
    for (size_t i = 0; i < digits.size(); i++) {
      if (hex(digits[i]) < 0) return false;
      key[i / 2] |= uint8_t(hex(digits[i]) << (i % 2 ? 0 : 4));
    }
    prng = PRNG::from_sodium(key);
    return true;
  }
  // Four 16-bit numbers, high first.
  uint64_t seed = 0;
  int n = 0;
  size_t at = 0;
  while (at <= text.size() && n < 4) {
    size_t comma = text.find(',', at);
    if (comma == std::string_view::npos) comma = text.size();
    uint64_t word = 0;
    for (size_t i = at; i < comma; i++) {
      if (text[i] < '0' || text[i] > '9') return false;
      word = word * 10 + uint64_t(text[i] - '0');
    }
    seed = seed << 16 | (word & 0xFFFF);
    n++;
    at = comma + 1;
  }
  if (n != 4) return false;
  prng = PRNG::gen5(seed);
  return true;
}

// A trace's `G <format> <seed>` line (tools/trace.cjs): the format's place
// in FORMATS and the seed. False for a format the engine does not run or
// for what is no seed.
inline bool parse_game(std::string_view line, uint8_t& format, PRNG& prng) {
  if (!line.starts_with("G ")) return false;
  const size_t space = line.rfind(' ');
  if (space < 2) return false;
  const int index = format_index(line.substr(2, space - 2));
  if (index < 0) return false;
  format = uint8_t(index);
  return parse_seed(line.substr(space + 1), prng);
}

} // namespace sv::showdown
