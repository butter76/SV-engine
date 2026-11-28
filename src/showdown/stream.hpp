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

struct Stream {
  Battle battle;
  Out out;
  std::vector<Draw> draws;
  Ctx ctx;
  Names names;
  std::vector<std::string> lines;
  size_t sent_log = 0, sent_draws = 0;

  Stream() : ctx(battle, out) {
    out.draws = &draws;
    out.log.reserve(2048);
  }

  // Battle.sendUpdates (battle.ts:3325): the new log lines, then the requests
  // if they were not sent yet. The draws made since the last call come
  // first, as the recorder writes them when they are made.
  void send_updates() {
    for (; sent_draws < draws.size(); sent_draws++) {
      const Draw& d = draws[sent_draws];
      std::string line = "d ";
      for (const int32_t argument : {d.from, d.to}) line += argument < 0 ? std::string("- ") : std::to_string(argument) + " ";
      line += std::to_string(d.result) + " " + std::to_string(d.log_lines);
      lines.push_back(std::move(line));
    }
    if (sent_log < out.log.size()) {
      lines.push_back("U");
      for (; sent_log < out.log.size(); sent_log++) write(out.log[sent_log], battle, names, lines, "u ");
    }
    if (!battle.sent_requests) {
      for (int side = 0; side < 2; side++) send_request(side);
      battle.sent_requests = true;
    }
  }
  void send_request(int side) { lines.push_back("s " + side_id(side) + " |request|" + request_json(battle, side, names)); }

  // `>start`, `>player p1` and `>player p2` written as one chunk.
  void start(const PRNG& prng, const Team& p1, const Team& p2) {
    battle.prng = prng;
    construct(ctx);
    set_player(ctx, 0, p1);
    set_player(ctx, 1, p2);
    sv::start(ctx);
    send_updates();
  }

  // `>p1 switch 3`: Battle.choose, then the updates.
  void choose(int side, std::string_view text) {
    lines.push_back("c " + side_id(side) + " " + std::string(text));
    // `>p1 undo`: Battle.undoChoice.
    if (text == "undo") {
      const ChoiceResult result = undo_choice(ctx, side);
      if (!result) lines.push_back("s " + side_id(side) + " |error|[Invalid choice] " + error_text(result, battle, names, text));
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
        const auto lower = [](std::string_view t) {
          std::string out(t);
          for (char& ch : out) {
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
          }
          return out;
        };
        const auto ascii = [](std::string_view t) {
          for (const char ch : t) {
            if (uint8_t(ch) >= 0x80) return false;
          }
          return true;
        };
        const Side& s = battle.sides[size_t(side)];
        for (int position = 0; by_name.empty() && position < s.size; position++) {
          const uint8_t index = index_at(s, position);
          const std::string& name = names.teams[size_t(side)].names[index];
          const bool same = lower(slot) == lower(name);
          // Two names that differ may still be one to toLowerCase, which
          // knows more letters than these.
          if (!same && !ascii(slot) && !ascii(name)) throw Unported{"a Pokémon chosen by a name that is not ASCII"};
          if (same || (ascii(slot) && to_id(slot) == id_of(s.pokemon[index].species))) by_name = "switch " + std::to_string(position + 1);
        }
      }
    }
    const ChoiceResult result = sv::choose(ctx, side, by_name.empty() ? text : std::string_view(by_name));
    if (!result) {
      // Side.emitChoiceError (side.ts:527).
      if (!result.silent) {
        lines.push_back("s " + side_id(side) + " |error|[" + (result.updated ? "Unavailable" : "Invalid") + " choice] " +
                        error_text(result, battle, names, text));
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

} // namespace sv::showdown
