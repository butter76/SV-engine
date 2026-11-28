// Teams in Showdown's export text (Teams.import, sim/teams.ts:556), the form
// people write and share them in, and a file of them: one team under each
// `=== [format] name ===` line.
//
// A team read here is the team `unpack` (text.hpp) reads from what Showdown
// packs of the same text; tests/export_test.cpp holds the two equal. So what
// packing loses is lost here too: a nickname that is the species' name but
// for its punctuation is no nickname. Of what import takes, the JSON and
// packed forms are not read here, nor a species by a name that is only an
// alias of Showdown's (`Lando-T`).

#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "text.hpp"

namespace sv::showdown {

namespace exports {

inline std::string_view trim(std::string_view text) {
  // JavaScript's trim, of the white space ASCII has.
  const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; };
  while (!text.empty() && space(text.front())) text.remove_prefix(1);
  while (!text.empty() && space(text.back())) text.remove_suffix(1);
  return text;
}

inline std::vector<std::string_view> split(std::string_view text, std::string_view by) {
  std::vector<std::string_view> parts;
  for (;;) {
    const size_t at = text.find(by);
    parts.push_back(text.substr(0, at));
    if (at == std::string_view::npos) return parts;
    text.remove_prefix(at + by.size());
  }
}

// Teams.packName: letters and digits only, in their case.
inline std::string pack_name(std::string_view text) {
  std::string out;
  for (const char c : text) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
  }
  return out;
}

// JavaScript's `text.substr(0, units)`: a prefix of that many UTF-16 units.
inline std::string_view utf16_prefix(std::string_view text, int units) {
  size_t at = 0;
  while (at < text.size()) {
    const unsigned char c = static_cast<unsigned char>(text[at]);
    const size_t bytes = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    const int cost = bytes == 4 ? 2 : 1;
    if (cost > units) break; // half of a pair is not kept, where JavaScript keeps it
    units -= cost;
    at += bytes;
  }
  return text.substr(0, at);
}

// parseInt: the digits a text begins with, after a sign; `0x` begins
// hexadecimal ones. No digits is NaN, which is nothing.
inline std::optional<long> parse_int(std::string_view text) {
  bool negative = false;
  if (!text.empty() && (text[0] == '+' || text[0] == '-')) {
    negative = text[0] == '-';
    text.remove_prefix(1);
  }
  int base = 10;
  if (text.starts_with("0x") || text.starts_with("0X")) base = 16, text.remove_prefix(2);
  const auto digit = [&](char c) {
    const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
    return d < base ? d : -1;
  };
  if (text.empty() || digit(text[0]) < 0) return std::nullopt;
  long value = 0;
  for (const char c : text) {
    if (digit(c) < 0) break;
    value = std::min(value * base + digit(c), 1000000L);
  }
  return negative ? -value : value;
}

// `+text` for the whole numbers a set holds: nothing for what is no number.
// An empty text is 0.
inline std::optional<long> to_number(std::string_view text) {
  text = trim(text);
  if (text.empty()) return 0;
  const size_t digits = text[0] == '+' || text[0] == '-' ? 1 : 0;
  if (text.size() == digits || !std::all_of(text.begin() + long(digits), text.end(), [](char c) { return c >= '0' && c <= '9'; })) return std::nullopt;
  return parse_int(text);
}

// Dex.stats.getID (dex-data.ts:383): a stat by its id or one of the names
// people write. `Spd`, written so, is Speed.
inline int stat_index(std::string_view name) {
  if (name == "Spd") return 5;
  const std::string id = to_id(name);
  static constexpr std::pair<std::string_view, int> names[] = {
      {"hp", 0},  {"hitpoints", 0},
      {"atk", 1}, {"attack", 1},
      {"def", 2}, {"defense", 2},
      {"spa", 3}, {"specialattack", 3},  {"spatk", 3}, {"spattack", 3},  {"specialatk", 3}, {"special", 3}, {"spc", 3},
      {"spd", 4}, {"specialdefense", 4}, {"spdef", 4}, {"spdefense", 4}, {"specialdef", 4},
      {"spe", 5}, {"speed", 5}};
  for (const auto& [text, index] : names) {
    if (text == id) return index;
  }
  return -1;
}

} // namespace exports

// One team of a text. On text the engine cannot hold, `error` says what.
inline std::optional<Team> parse_export(std::string_view text, TeamNames& names, std::string& error) {
  using exports::trim;
  Team team;
  bool open = false; // a set is being read
  bool happiness_given = false;
  int moves = 0;
  const auto fail = [&](std::string_view what, std::string_view value) {
    error = std::string(what) + " " + std::string(value);
    return std::nullopt;
  };

  for (std::string_view line : exports::split(text, "\n")) {
    line = trim(line);
    if (line.empty() || line == "---") {
      open = false;
      continue;
    }
    if (line.starts_with("===")) continue;
    if (!open) {
      if (team.size == TEAM_SIZE) return error = "a team of more than six", std::nullopt;
      open = true;
      happiness_given = false;
      moves = 0;
      Set& set = team.sets[team.size] = Set{};
      names.pokeballs[team.size] = "pokeball";
      // `Name (Species) (M) @ Item`: of `line.split(' @ ')`, the first two.
      const std::vector<std::string_view> at = exports::split(line, " @ ");
      line = at[0];
      if (at.size() > 1 && !exports::pack_name(at[1]).empty() && to_id(at[1]) != "noitem") {
        if ((set.item = Item(find_id(ITEM_NAMES, at[1]))) == Item::None) return fail("item", at[1]);
      }
      if (line.ends_with(" (M)")) set.gender = Gender::Male, line.remove_suffix(4);
      if (line.ends_with(" (F)")) set.gender = Gender::Female, line.remove_suffix(4);
      std::string_view species = line, name;
      if (line.ends_with(")") && line.find('(') != std::string_view::npos) {
        // `line.slice(0, -1).split('(')`: the first two.
        const std::vector<std::string_view> pieces = exports::split(line.substr(0, line.size() - 1), "(");
        name = trim(pieces[0]);
        species = pieces[1];
      }
      if ((set.species = Species(find_id(SPECIES_NAMES, species))) == Species::None) return fail("species", species);
      // Packed, a set whose name is its species' has only the name; and the
      // Pokémon of such a set is named for its base species (pokemon.ts:350).
      const std::string_view species_name = name_of(set.species);
      if (name.empty() || exports::pack_name(name) == exports::pack_name(species_name)) name = name_of(data(set.species).base_species);
      names.names[team.size] = std::string(exports::utf16_prefix(name, 20));
      team.size++;
      continue;
    }

    Set& set = team.sets[team.size - 1];
    if (line.starts_with("Trait: ") || line.starts_with("Ability: ")) {
      const std::string_view ability = line.substr(line.find(' ') + 1);
      set.ability = Ability(find_id(ABILITY_NAMES, ability));
      if (set.ability == Ability::None && !to_id(ability).empty()) return fail("ability", ability);
    } else if (line == "Shiny: Yes") {
      set.shiny = true;
    } else if (line.starts_with("Level: ")) {
      // What is no number, or 0, is left out of the packed set: 100.
      const long level = exports::to_number(line.substr(7)).value_or(0);
      if (level < 0 || level > MAX_LEVEL) return error = "a level past 100", std::nullopt;
      set.level = uint8_t(level ? level : 100);
    } else if (line.starts_with("Happiness: ")) {
      set.happiness = uint8_t(std::clamp(exports::to_number(line.substr(11)).value_or(255), 0L, 255L));
      happiness_given = true;
    } else if (line.starts_with("Pokeball: ")) {
      if (const std::string ball = to_id(line.substr(10)); !ball.empty()) names.pokeballs[team.size - 1] = ball;
    } else if (line.starts_with("Tera Type: ")) {
      set.tera_type = Type(find_id(TYPE_NAMES, line.substr(11)));
    } else if (line.starts_with("EVs: ") || line.starts_with("IVs: ")) {
      const bool evs = line[0] == 'E';
      (evs ? set.evs : set.ivs).fill(evs ? 0 : 31);
      for (std::string_view part : exports::split(line.substr(5), "/")) {
        // `part.trim().split(' ')`: the value, and the stat's name.
        const std::vector<std::string_view> words = exports::split(trim(part), " ");
        const int index = words.size() > 1 ? exports::stat_index(words[1]) : -1;
        if (index < 0) continue;
        const std::optional<long> value = exports::parse_int(words[0]);
        // A missing IV is 31; a missing EV is NaN, which packs as nothing.
        if (evs) set.evs[size_t(index)] = uint8_t(std::clamp(value.value_or(0), 0L, 255L));
        else set.ivs[size_t(index)] = uint8_t(std::clamp(value.value_or(31), 0L, 31L));
      }
    } else if (const size_t letters = size_t(std::find_if_not(line.begin(), line.end(), [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }) - line.begin());
               letters > 0 && (line.substr(letters).starts_with(" Nature") || line.substr(letters).starts_with(" nature"))) {
      // /^[A-Za-z]+ (N|n)ature/, and then the text before the first
      // ` Nature`, or ` nature` if there is none.
      size_t at = line.find(" Nature");
      if (at == std::string_view::npos) at = line.find(" nature");
      if (line.substr(0, at) != "undefined") set.nature = Nature(find_id(NATURE_NAMES, line.substr(0, at)));
    } else if (line[0] == '-' || line[0] == '~') {
      line.remove_prefix(line.size() > 1 && line[1] == ' ' ? 2 : 1);
      if (line == "Frustration" && !happiness_given) set.happiness = 0, happiness_given = true;
      if (to_id(line).empty()) continue;
      if (moves == MOVE_SLOTS) return error = "more than four moves", std::nullopt;
      const Move move = Move(find_id(MOVE_NAMES, line));
      if (move == Move::None || move == Move::Recharge || move == Move::Confused) return fail("move", line);
      set.moves[size_t(moves++)] = move;
    }
  }
  if (team.size == 0) return error = "an empty team", std::nullopt;
  for (int i = 0; i < team.size; i++) {
    if (team.sets[size_t(i)].moves[0] == Move::None) return error = "a set with no moves", std::nullopt;
  }
  return team;
}

// One team of a file of them.
struct Exported {
  std::string name; // its header line, without the `===`
  std::optional<Team> team;
  TeamNames text;
  std::string error; // why there is no team
};

// The teams of a file: what is under each `=== ... ===` line, or the whole
// text as one team if it has no such line.
inline std::vector<Exported> parse_exports(std::string_view text) {
  std::vector<Exported> out;
  std::string_view name;
  size_t begin = 0;
  bool any = false;
  const auto flush = [&](size_t end) {
    const std::string_view body = text.substr(begin, end - begin);
    if (!any && exports::trim(body).empty()) return;
    Exported one;
    one.name = std::string(name);
    one.team = parse_export(body, one.text, one.error);
    out.push_back(std::move(one));
  };
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    const std::string_view line = exports::trim(text.substr(at, end - at));
    if (line.starts_with("===") && line.ends_with("===") && line.size() >= 6) {
      if (any) flush(at); // what is before the first is no team
      any = true;
      name = exports::trim(line.substr(3, line.size() - 6));
      begin = std::min(end + 1, text.size());
    }
    at = end + 1;
  }
  flush(text.size());
  return out;
}

} // namespace sv::showdown
