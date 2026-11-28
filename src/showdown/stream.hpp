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
inline std::string error_text(const ChoiceResult& r, const Battle& b, const Names& names) {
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
    const ChoiceResult result = sv::choose(ctx, side, text);
    if (!result) {
      // Side.emitChoiceError (side.ts:527).
      lines.push_back("s " + side_id(side) + " |error|[" + (result.updated ? "Unavailable" : "Invalid") + " choice] " +
                      error_text(result, battle, names));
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
