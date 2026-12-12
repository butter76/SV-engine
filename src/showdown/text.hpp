// Showdown's text: the names a battle does not hold, packed teams
// (sim/teams.ts), the log's lines as Showdown writes them and the requests
// it sends (side.ts, pokemon.ts).

#pragma once

#include <algorithm>
#include <charconv>
#include <cstring>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../engine.hpp"

namespace sv::showdown {

// What the battle does not hold: the players' names, and each Pokémon's
// nickname and ball.
struct TeamNames {
  std::array<std::string, TEAM_SIZE> names;
  std::array<std::string, TEAM_SIZE> pokeballs;
};
struct Names {
  std::array<std::string, 2> players{"Player 1", "Player 2"};
  std::array<TeamNames, 2> teams;
};

inline std::string to_id(std::string_view text) {
  std::string id;
  for (const char ch : text) {
    if (ch >= 'A' && ch <= 'Z') id += char(ch - 'A' + 'a');
    else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) id += ch;
  }
  return id;
}
template <size_t N> int find_id(const Name (&table)[N], std::string_view text) {
  static const std::unordered_map<std::string, int> index = [&] {
    std::unordered_map<std::string, int> map;
    for (size_t i = 1; i < N; i++) map.emplace(std::string(table[i].id), int(i));
    return map;
  }();
  const auto it = index.find(to_id(text));
  return it == index.end() ? 0 : it->second;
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

// Teams.unpack of one packed team, as far as a battle reads a set. A team the
// engine cannot hold gives nothing, and `error` says why.
inline std::optional<Team> unpack(std::string_view packed, TeamNames& names, std::string& error) {
  Team team;
  size_t at = 0;
  const auto field = [&](char end) {
    const size_t stop = packed.find(end, at);
    const std::string_view text = packed.substr(at, stop == std::string_view::npos ? std::string_view::npos : stop - at);
    at = stop == std::string_view::npos ? packed.size() : stop + 1;
    return text;
  };
  while (at < packed.size()) {
    if (team.size == TEAM_SIZE) return error = "a team of more than six", std::nullopt;
    Set set;
    const std::string_view name = field('|');
    const std::string_view species = field('|');
    set.species = Species(find_id(SPECIES_NAMES, species.empty() ? name : species));
    if (set.species == Species::None) return error = "species " + std::string(species.empty() ? name : species), std::nullopt;
    // A set with no name of its own is named for its base species.
    const std::string_view base_name = SPECIES_NAMES[uint16_t(data(set.species).base_species)].name;
    names.names[team.size] = std::string(utf16_prefix(species.empty() ? base_name : name, 20));
    const std::string_view item = field('|');
    set.item = Item(find_id(ITEM_NAMES, item));
    if (!item.empty() && set.item == Item::None) return error = "item " + std::string(item), std::nullopt;
    const std::string_view ability = field('|');
    set.ability = Ability(find_id(ABILITY_NAMES, ability));
    if (!to_id(ability).empty() && set.ability == Ability::None) {
      return error = "ability " + std::string(ability), std::nullopt;
    }
    std::string_view moves = field('|');
    int n_moves = 0;
    while (!moves.empty()) {
      const size_t comma = moves.find(',');
      const std::string_view move = moves.substr(0, comma);
      moves = comma == std::string_view::npos ? std::string_view() : moves.substr(comma + 1);
      if (to_id(move).empty()) continue;
      if (n_moves == MOVE_SLOTS) return error = "more than four moves", std::nullopt;
      const Move id = Move(find_id(MOVE_NAMES, move));
      if (id == Move::None || id == Move::Recharge || id == Move::Confused) return error = "move " + std::string(move), std::nullopt;
      set.moves[size_t(n_moves++)] = id;
    }
    if (!n_moves) return error = "a set with no moves", std::nullopt;
    const std::string_view nature = field('|');
    set.nature = Nature(find_id(NATURE_NAMES, nature));
    const auto numbers = [&](std::string_view text, std::array<uint8_t, 6>& out, int otherwise, int highest) {
      for (int i = 0; i < 6; i++) {
        const size_t comma = text.find(',');
        const std::string_view one = text.substr(0, comma);
        text = comma == std::string_view::npos ? std::string_view() : text.substr(comma + 1);
        int value = otherwise;
        if (!one.empty()) std::from_chars(one.data(), one.data() + one.size(), value);
        out[size_t(i)] = uint8_t(std::clamp(value, 0, highest));
      }
    };
    numbers(field('|'), set.evs, 0, 255);
    const std::string_view gender = field('|');
    set.gender = gender == "M" ? Gender::Male : gender == "F" ? Gender::Female : gender == "N" ? Gender::None : Gender::Either;
    numbers(field('|'), set.ivs, 31, 31);
    set.shiny = field('|') == "S";
    const std::string_view level = field('|');
    int level_value = 100;
    if (!level.empty()) std::from_chars(level.data(), level.data() + level.size(), level_value);
    if (level_value < 1 || level_value > MAX_LEVEL) return error = "a level past 100", std::nullopt;
    set.level = uint8_t(level_value);
    // happiness,hpType,pokeball,gigantamax,dynamaxLevel,teraType
    std::string_view rest = field(']');
    const auto next = [&] {
      const size_t comma = rest.find(',');
      const std::string_view one = rest.substr(0, comma);
      rest = comma == std::string_view::npos ? std::string_view() : rest.substr(comma + 1);
      return one;
    };
    const std::string_view happiness = next();
    int happiness_value = 255;
    if (!happiness.empty()) std::from_chars(happiness.data(), happiness.data() + happiness.size(), happiness_value);
    set.happiness = uint8_t(std::clamp(happiness_value, 0, 255));
    next(); // hpType
    const std::string pokeball = to_id(next());
    names.pokeballs[team.size] = pokeball.empty() ? "pokeball" : pokeball;
    next(); // gigantamax
    next(); // dynamaxLevel
    const std::string_view tera = next();
    set.tera_type = Type(find_id(TYPE_NAMES, tera));
    team.sets[team.size++] = set;
  }
  if (!team.size) return error = "an empty team", std::nullopt;
  return team;
}

// The names of a team that brings none of its own, as a generated one
// (random_teams.hpp): each Pokémon is named for its base species and is in a
// Poké Ball, which is what `unpack` makes of such a team packed.
inline TeamNames names_of(const Team& team) {
  TeamNames names;
  for (int i = 0; i < team.size; i++) {
    names.names[size_t(i)] = std::string(SPECIES_NAMES[uint16_t(data(team.sets[size_t(i)].species).base_species)].name);
    names.pokeballs[size_t(i)] = "pokeball";
  }
  return names;
}

inline std::string side_id(int side) { return side == 0 ? "p1" : "p2"; }

// Where text is written: the end of a string that is given room ahead and
// more when it runs out, so that a request is some hundreds of bytes stored
// and not as many small strings made, joined and thrown away. `finish` cuts
// the string to what was written.
struct Cursor {
  std::string& out;
  char* at;  // where the next character goes
  char* end; // the end of the room there is
  // The room is not written before the text is: `resize` would fill it
  // with zeros first.
  static void stretch(std::string& text, size_t size) {
#ifdef __cpp_lib_string_resize_and_overwrite
    text.resize_and_overwrite(size, [size](char*, size_t) { return size; });
#else
    text.resize(size);
#endif
  }
  explicit Cursor(std::string& text, size_t room = 256) : out(text) {
    const size_t length = out.size();
    stretch(out, length + room);
    at = out.data() + length, end = out.data() + out.size();
  }
  Cursor(const Cursor&) = delete;
  ~Cursor() { out.resize(size_t(at - out.data())); }
  [[gnu::noinline]] void grow(size_t n) {
    const size_t length = size_t(at - out.data());
    stretch(out, std::max(out.size() * 2, length + n));
    at = out.data() + length, end = out.data() + out.size();
  }
  void need(size_t n) {
    if (size_t(end - at) < n) [[unlikely]] grow(n);
  }
  void put(char ch) {
    need(1);
    *at++ = ch;
  }
  // Most of what is written is a few characters long (a name, an id, a
  // word of the protocol): up to sixteen are copied here, as two pieces that
  // may overlap, and only longer text by the library's call.
  void put(std::string_view text) {
    const size_t n = text.size();
    need(n);
    const char* from = text.data();
    const auto piece = [&]<typename Word>(Word) {
      Word first, last;
      std::memcpy(&first, from, sizeof first), std::memcpy(&last, from + n - sizeof last, sizeof last);
      std::memcpy(at, &first, sizeof first), std::memcpy(at + n - sizeof last, &last, sizeof last);
    };
    if (n > 16) std::memcpy(at, from, n);
    else if (n >= 8) piece(uint64_t{});
    else if (n >= 4) piece(uint32_t{});
    else if (n >= 2) piece(uint16_t{});
    else if (n == 1) *at = *from;
    at += n;
  }
  void number(int64_t v) {
    need(24);
    at = std::to_chars(at, end, v).ptr;
  }
  void side(int s) { put(s == 0 ? std::string_view("p1") : std::string_view("p2")); }
  // JSON.stringify of a string.
  void json(std::string_view text) {
    // Room for the quotes and for every character as the longest escape.
    need(text.size() * 6 + 2);
    *at++ = '"';
    // Most have nothing to escape, and are copied as they are.
    bool plain = true;
    for (const char ch : text) plain &= static_cast<unsigned char>(ch) >= 0x20 && ch != '"' && ch != '\\';
    if (plain) {
      std::memcpy(at, text.data(), text.size());
      at += text.size();
      *at++ = '"';
      return;
    }
    for (const char ch : text) {
      const auto escape = [&](char with) { *at++ = '\\', *at++ = with; };
      switch (ch) {
      case '"': escape('"'); break;
      case '\\': escape('\\'); break;
      case '\n': escape('n'); break;
      case '\t': escape('t'); break;
      case '\r': escape('r'); break;
      case '\b': escape('b'); break;
      case '\f': escape('f'); break;
      default:
        if (static_cast<unsigned char>(ch) < 0x20) {
          static constexpr char HEX[] = "0123456789abcdef";
          *at++ = '\\', *at++ = 'u', *at++ = '0', *at++ = '0', *at++ = HEX[ch >> 4 & 15], *at++ = HEX[ch & 15];
        } else {
          *at++ = ch;
        }
      }
    }
    *at++ = '"';
  }
};

// Pokemon.getUpdatedDetails: the species (two forms go by their base
// species' name), the level unless 100, the gender, and whether shiny.
inline void write_details(Cursor& w, Species species, int level, Gender gender, bool shiny) {
  if (species == Species::GreninjaBond || species == Species::RockruffDusk) species = data(species).base_species;
  w.put(name_of(species));
  if (level != 100) w.put(", L"), w.number(level);
  if (gender == Gender::Male) w.put(", M");
  if (gender == Gender::Female) w.put(", F");
  if (shiny) w.put(", shiny");
}
inline std::string details_text(Species species, int level, Gender gender, bool shiny) {
  std::string out;
  {
    Cursor w(out, 64);
    write_details(w, species, level, gender, shiny);
  }
  return out;
}
inline std::string details_text(const Pokemon& p) { return details_text(p.details_species, p.level, p.gender, p.set.shiny); }

// Pokemon.getHealth: what its own side is told, and what the other is.
inline void write_health(Cursor& w, int hp, int maxhp, Condition status, bool secret) {
  if (!hp) return w.put("0 fnt");
  if (secret) {
    w.number(hp), w.put('/'), w.number(maxhp);
  } else {
    // Math.ceil(100 * hp / maxhp), and never 100 when not full.
    int percentage = (100 * hp + maxhp - 1) / maxhp;
    if (percentage == 100 && hp < maxhp) percentage = 99;
    w.number(percentage), w.put("/100");
  }
  if (status != Condition::None) w.put(' '), w.put(id_of(status));
}
inline std::string health_text(int hp, int maxhp, Condition status, bool secret) {
  std::string out;
  {
    Cursor w(out, 32);
    write_health(w, hp, maxhp, status, secret);
  }
  return out;
}

inline std::string_view effect_name(EffectKind kind, uint16_t id) {
  switch (kind) {
  case EffectKind::Move: return MOVE_NAMES[id].name;
  case EffectKind::Ability: return ABILITY_NAMES[id].name;
  case EffectKind::Item: return ITEM_NAMES[id].name;
  case EffectKind::Condition: return CONDITION_NAMES[id].name;
  case EffectKind::Rule: return RULE_NAMES[id].name;
  }
  return {};
}
inline void write_effect_fullname(Cursor& w, EffectKind kind, uint16_t id) {
  if (!id) return;
  switch (kind) {
  case EffectKind::Move: w.put("move: "); break;
  case EffectKind::Ability: w.put("ability: "); break;
  case EffectKind::Item: w.put("item: "); break;
  case EffectKind::Condition:
  case EffectKind::Rule: break;
  }
  w.put(effect_name(kind, id));
}
inline std::string effect_fullname(EffectKind kind, uint16_t id) {
  std::string out;
  {
    Cursor w(out, 64);
    write_effect_fullname(w, kind, id);
  }
  return out;
}

// What a team preview shows of a Pokémon: its details without `shiny`, and
// with the forms it does not give away written as `-*`.
inline std::string preview_details(std::string details) {
  if (const size_t at = details.find(", shiny"); at != std::string::npos) details.erase(at, 7);
  const auto hide = [&](std::string_view name, bool forms, std::string_view unless) {
    const size_t at = details.find(name);
    if (at != 0) return;
    size_t end = name.size();
    if (!unless.empty() && details.compare(end, unless.size(), unless) == 0) return;
    if (forms && end < details.size() && details[end] == '-') {
      size_t stop = end + 1;
      while (stop < details.size() && (std::isalpha(static_cast<unsigned char>(details[stop])) || details[stop] == '?' || details[stop] == '-')) stop++;
      if (stop > end + 1) {
        details.replace(end, stop - end, "-*");
        return;
      }
    }
    details.insert(end, "-*");
  };
  hide("Zacian", false, "-Crowned");
  hide("Zamazenta", false, "-Crowned");
  for (const std::string_view name : {"Greninja", "Gourgeist", "Pumpkaboo", "Xerneas", "Silvally", "Urshifu", "Dudunsparce"}) hide(name, true, "");
  return details;
}

// One part of a line, as one side reads it (`secret`: the side whose
// Pokémon it is about).
inline void write_part(Cursor& w, const Part& p, const Names& names, bool secret) {
  w.put(p.prefix_text());
  switch (p.kind) {
  case Part::Kind::Text: w.put(p.text()); break;
  case Part::Kind::Number: w.number(p.number()); break;
  case Part::Kind::Side: w.side(p.number()); break;
  case Part::Kind::SideName: w.side(p.number()), w.put(": "), w.put(names.players[size_t(p.number())]); break;
  case Part::Kind::Player: w.put(names.players[size_t(p.number())]); break;
  case Part::Kind::PlayerSays:
    w.put(names.players[p.active ? 1 : 0]);
    w.put(p.text());
    break;
  case Part::Kind::Pokemon:
    w.side(p.pokemon().side);
    if (p.active) w.put('a');
    w.put(": "), w.put(names.teams[p.shown().side].names[p.shown().index]);
    break;
  case Part::Kind::Slot: w.side(p.pokemon().side), w.put('a'); break;
  case Part::Kind::Details:
    write_details(w, p.species(), p.level, p.gender, p.shiny);
    if (p.tera != Type::None) w.put(", tera:"), w.put(name_of(p.tera));
    w.put('|');
    write_health(w, p.hp(), p.maxhp(), p.status, secret);
    break;
  case Part::Kind::DetailsOnly:
    write_details(w, p.species(), p.level, p.gender, p.shiny);
    if (p.tera != Type::None) w.put(", tera:"), w.put(name_of(p.tera));
    break;
  case Part::Kind::PokeDetails: w.put(preview_details(details_text(p.species(), p.level, p.gender, p.shiny))); break;
  case Part::Kind::Health: write_health(w, p.hp(), p.maxhp(), p.status, secret); break;
  case Part::Kind::Ability: w.put(ABILITY_NAMES[p.id()].name); break;
  case Part::Kind::Move: w.put(MOVE_NAMES[p.id()].name); break;
  case Part::Kind::Item: w.put(ITEM_NAMES[p.id()].name); break;
  case Part::Kind::Species: w.put(SPECIES_NAMES[p.id()].name); break;
  case Part::Kind::Type: w.put(TYPE_NAMES[p.id()].name); break;
  case Part::Kind::Types:
    for (int i = 0; i < p.big.types.n; i++) {
      if (i) w.put('/');
      w.put(name_of(p.big.types.list[size_t(i)]));
    }
    break;
  case Part::Kind::Stat: w.put(BOOST_NAMES[p.id()]); break;
  case Part::Kind::Status: w.put(CONDITION_NAMES[p.id()].id); break;
  case Part::Kind::Fullname: write_effect_fullname(w, p.effect_kind, p.id()); break;
  case Part::Kind::Name: w.put(effect_name(p.effect_kind, p.id())); break;
  case Part::Kind::Id: w.put(id_of(Effect{p.effect_kind, p.id()})); break;
  case Part::Kind::Nickname: w.put(names.teams[p.pokemon().side].names[p.pokemon().index]); break;
  }
  w.put(p.suffix_text());
}
inline void write_part(std::string& out, const Part& p, const Battle&, const Names& names, bool secret) {
  Cursor w(out, 96);
  write_part(w, p, names, secret);
}
inline void write_line(Cursor& w, const Line& line, const Names& names, bool secret) {
  for (int i = 0; i < line.n; i++) {
    w.put('|');
    write_part(w, line.parts[size_t(i)], names, secret);
  }
}
inline std::string line_text(const Line& line, const Battle&, const Names& names, bool secret) {
  std::string out;
  {
    Cursor w(out, 128);
    write_line(w, line, names, secret);
  }
  return out;
}
// The side a split line is about: that of its details or health.
inline int split_side(const Line& line) {
  if (line.secret_side >= 0) return line.secret_side;
  for (int i = 0; i < line.n; i++) {
    const Part& p = line.parts[size_t(i)];
    if (p.kind == Part::Kind::Details || p.kind == Part::Kind::Health) return p.pokemon().side;
  }
  return -1;
}
// Where lines of text go: each a string of its own, or all into one string,
// each ended by a newline. A string a line and thrown away after is an
// allocation a line; one string that keeps its room is none.
struct Lines {
  std::vector<std::string>* each = nullptr;
  Cursor* joined = nullptr; // at the end of the one string
  // One line, written by `fn` through the cursor it is given.
  template <typename Fn> void line(size_t room, Fn&& fn) const {
    if (joined) {
      fn(*joined);
      joined->put('\n');
    } else {
      Cursor w(each->emplace_back(), room);
      fn(w);
    }
  }
};
// A line as Showdown's log has it: one line, or the three of a split.
inline void write(const Line& line, const Battle&, const Names& names, const Lines& out, std::string_view prefix = {}) {
  if (line.removed) return;
  const int side = split_side(line);
  const auto push = [&](bool secret) {
    out.line(128, [&](Cursor& w) {
      w.put(prefix);
      write_line(w, line, names, secret);
    });
  };
  if (side < 0) return push(false);
  out.line(16, [&](Cursor& w) { w.put(prefix), w.put("|split|"), w.side(side); });
  push(true);
  if (line.secret_side >= 0) out.line(prefix.size(), [&](Cursor& w) { w.put(prefix); });
  else push(false);
}
inline void write(const Line& line, const Battle& b, const Names& names, std::vector<std::string>& out, std::string_view prefix = {}) {
  write(line, b, names, Lines{&out, nullptr}, prefix);
}

// ---------------------------------------------------------------------------
// Requests.
// ---------------------------------------------------------------------------
inline void append_json_string(std::string& out, std::string_view text) {
  Cursor w(out, text.size() + 16);
  w.json(text);
}
// A Pokémon's entry in a request's side, kept with what it was written
// from. A request lists all six of a side, and between two requests most of
// them have not changed but in their HP and status: the entry is kept as
// what comes before its `condition` and what comes after, and those are
// copied when nothing they were written from has changed.
struct PokemonJson {
  struct From {
    Species details = Species::None;
    uint8_t level = 0;
    Gender gender = Gender::None;
    bool shiny = false;
    bool active = false;
    std::array<uint16_t, 5> stats{};
    uint8_t moves = 0;
    std::array<Move, MOVE_SLOTS> move{};
    Ability base_ability = Ability::None, ability = Ability::None;
    Item item = Item::None;
    bool commanding = false, reviving = false;
    Type tera_type = Type::None, terastallized = Type::None;
    bool operator==(const From&) const = default;
  };
  bool made = false;
  From from;
  std::string name, pokeball; // the two that are text, as they were
  std::string before, after;
};
struct RequestCache {
  std::array<std::array<PokemonJson, TEAM_SIZE>, 2> pokemon;
};
inline PokemonJson::From json_from(const Pokemon& p, bool reviving) {
  PokemonJson::From from;
  from.details = p.details_species, from.level = p.level, from.gender = p.gender, from.shiny = p.set.shiny;
  from.active = p.position < 1;
  const Stats& stats = p.base_stored_stats;
  from.stats = {stats.atk, stats.def, stats.spa, stats.spd, stats.spe};
  from.moves = p.moves;
  for (int i = 0; i < p.moves; i++) from.move[size_t(i)] = p.move_slots[size_t(i)].id;
  from.base_ability = p.base_ability, from.ability = p.ability, from.item = p.item;
  bool commanding = false;
  for (int i = 0; i < p.n_volatiles; i++) commanding |= p.volatiles[size_t(i)].id == Condition::Commanding;
  from.commanding = commanding && !p.fainted;
  from.reviving = p.is_active && reviving;
  from.tera_type = p.tera_type, from.terastallized = p.terastallized;
  return from;
}
// The entry up to its condition, and from there on.
inline void write_pokemon_json_before(Cursor& w, int s, const PokemonJson::From& p, std::string_view name) {
  w.put("{\"ident\":");
  std::string ident(s == 0 ? "p1: " : "p2: ");
  ident += name;
  w.json(ident);
  w.put(",\"details\":\"");
  write_details(w, p.details, p.level, p.gender, p.shiny);
  w.put("\",\"condition\":\"");
}
inline void write_pokemon_json_after(Cursor& w, const PokemonJson::From& p, std::string_view pokeball) {
  const auto truth = [&](bool v) { w.put(v ? std::string_view("true") : std::string_view("false")); };
  w.put("\",\"active\":"), truth(p.active);
  w.put(",\"stats\":{\"atk\":"), w.number(p.stats[0]);
  w.put(",\"def\":"), w.number(p.stats[1]);
  w.put(",\"spa\":"), w.number(p.stats[2]);
  w.put(",\"spd\":"), w.number(p.stats[3]);
  w.put(",\"spe\":"), w.number(p.stats[4]);
  w.put("},\"moves\":[");
  for (int i = 0; i < p.moves; i++) {
    if (i) w.put(',');
    w.put('"'), w.put(id_of(p.move[size_t(i)])), w.put('"');
  }
  w.put("],\"baseAbility\":\""), w.put(id_of(p.base_ability));
  w.put("\",\"item\":\""), w.put(id_of(p.item));
  w.put("\",\"pokeball\":\""), w.put(pokeball);
  w.put("\",\"ability\":\""), w.put(id_of(p.ability));
  w.put("\",\"commanding\":"), truth(p.commanding);
  w.put(",\"reviving\":"), truth(p.reviving);
  w.put(",\"teraType\":\""), w.put(name_of(p.tera_type));
  w.put("\",\"terastallized\":\"");
  if (p.terastallized != Type::None) w.put(name_of(p.terastallized));
  w.put("\"}");
}
// Whether two short texts are the same, without a call for it.
inline bool same_text(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  const size_t n = a.size();
  if (n > 16) return std::memcmp(a.data(), b.data(), n) == 0;
  const auto same = [&]<typename Word>(Word) {
    Word a_first, a_last, b_first, b_last;
    std::memcpy(&a_first, a.data(), sizeof a_first), std::memcpy(&a_last, a.data() + n - sizeof a_last, sizeof a_last);
    std::memcpy(&b_first, b.data(), sizeof b_first), std::memcpy(&b_last, b.data() + n - sizeof b_last, sizeof b_last);
    return a_first == b_first && a_last == b_last;
  };
  if (n >= 8) return same(uint64_t{});
  if (n >= 4) return same(uint32_t{});
  if (n >= 2) return same(uint16_t{});
  return n == 0 || a[0] == b[0];
}
inline void write_side_json(Cursor& w, const Battle& b, int s, const Names& names, RequestCache* cache = nullptr) {
  const Side& side = b.sides[size_t(s)];
  w.put("{\"name\":");
  w.json(names.players[size_t(s)]);
  w.put(",\"id\":\""), w.side(s), w.put("\",\"pokemon\":[");
  bool reviving = false;
  for (int i = 0; i < side.n_slot_conditions; i++) reviving |= side.slot_conditions[size_t(i)].id == Condition::RevivalBlessing;
  for (int position = 0; position < side.size; position++) {
    const uint8_t index = index_at(side, position);
    const Pokemon& p = side.pokemon[index];
    const PokemonJson::From from = json_from(p, reviving);
    const std::string& name = names.teams[size_t(s)].names[index];
    const std::string& pokeball = names.teams[size_t(s)].pokeballs[index];
    if (position) w.put(',');
    if (!cache) {
      write_pokemon_json_before(w, s, from, name);
      write_health(w, p.hp, p.maxhp, p.status, true);
      write_pokemon_json_after(w, from, pokeball);
      continue;
    }
    PokemonJson& kept = cache->pokemon[size_t(s)][index];
    if (!kept.made || !(kept.from == from) || !same_text(kept.name, name) || !same_text(kept.pokeball, pokeball)) {
      kept.before.clear(), kept.after.clear();
      {
        Cursor before(kept.before, 128);
        write_pokemon_json_before(before, s, from, name);
      }
      {
        Cursor after(kept.after, 512);
        write_pokemon_json_after(after, from, pokeball);
      }
      kept.from = from, kept.name = name, kept.pokeball = pokeball, kept.made = true;
    }
    w.put(kept.before);
    write_health(w, p.hp, p.maxhp, p.status, true);
    w.put(kept.after);
  }
  w.put("]}");
}
inline void append_side_json(std::string& out, const Battle& b, int s, const Names& names) {
  Cursor w(out, 2048);
  write_side_json(w, b, s, names);
}
inline void write_request_json(Cursor& w, const Battle& b, int s, const Names& names, RequestCache* cache = nullptr) {
  const Request& r = b.requests[size_t(s)];
  w.put('{');
  switch (r.kind) {
  case Request::Kind::TeamPreview: w.put("\"teamPreview\":true,"); break;
  case Request::Kind::Switch: w.put("\"forceSwitch\":[true],"); break;
  case Request::Kind::Wait:
  case Request::Kind::None: w.put("\"wait\":true,"); break;
  case Request::Kind::Move: {
    w.put("\"active\":[{\"moves\":[");
    for (int i = 0; i < r.n_moves; i++) {
      const RequestMove& m = r.moves[size_t(i)];
      if (i) w.put(',');
      w.put("{\"move\":");
      w.json(m.id == Move::Recharge ? std::string_view("Recharge") : MOVE_NAMES[uint16_t(m.id)].name);
      w.put(",\"id\":\""), w.put(id_of(m.id)), w.put('"');
      if (!m.bare) {
        if (m.id != Move::Struggle || m.maxpp) w.put(",\"pp\":"), w.number(m.pp), w.put(",\"maxpp\":"), w.number(m.maxpp);
        w.put(",\"target\":\""), w.put(TARGET_NAMES[uint8_t(m.target)]), w.put('"');
        w.put(m.disabled ? std::string_view(",\"disabled\":true") : std::string_view(",\"disabled\":false"));
        if (m.has_disabled_source) w.put(",\"disabledSource\":\"\"");
      }
      w.put('}');
    }
    w.put(']');
    if (r.maybe_disabled) w.put(",\"maybeDisabled\":true");
    if (r.maybe_locked) w.put(",\"maybeLocked\":true");
    if (r.trapped && !r.trapped_added) w.put(",\"trapped\":true");
    if (r.maybe_trapped) w.put(",\"maybeTrapped\":true");
    if (r.can_terastallize != Type::None) w.put(",\"canTerastallize\":\""), w.put(name_of(r.can_terastallize)), w.put('"');
    if (r.trapped && r.trapped_added) w.put(",\"trapped\":true");
    w.put("}],");
    break;
  }
  }
  w.put("\"side\":");
  write_side_json(w, b, s, names, cache);
  if (r.no_cancel) w.put(",\"noCancel\":true");
  if (r.update) w.put(",\"update\":true");
  w.put('}');
}
inline std::string request_json(const Battle& b, int s, const Names& names) {
  std::string out;
  {
    Cursor w(out, 4096);
    write_request_json(w, b, s, names);
  }
  return out;
}

} // namespace sv::showdown
