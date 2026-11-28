// Showdown's text: the names a battle does not hold, packed teams
// (sim/teams.ts), the log's lines as Showdown writes them and the requests
// it sends (side.ts, pokemon.ts).

#pragma once

#include <charconv>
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

inline std::string side_id(int side) { return side == 0 ? "p1" : "p2"; }

// Pokemon.getUpdatedDetails: the species (two forms go by their base
// species' name), the level unless 100, the gender, and whether shiny.
inline std::string details_text(Species species, int level, Gender gender, bool shiny) {
  if (species == Species::GreninjaBond || species == Species::RockruffDusk) species = data(species).base_species;
  std::string out(name_of(species));
  if (level != 100) out += ", L" + std::to_string(level);
  if (gender == Gender::Male) out += ", M";
  if (gender == Gender::Female) out += ", F";
  if (shiny) out += ", shiny";
  return out;
}
inline std::string details_text(const Pokemon& p) { return details_text(p.details_species, p.level, p.gender, p.set.shiny); }

// Pokemon.getHealth: what its own side is told, and what the other is.
inline std::string health_text(int hp, int maxhp, Condition status, bool secret) {
  if (!hp) return "0 fnt";
  std::string out;
  if (secret) {
    out = std::to_string(hp) + "/" + std::to_string(maxhp);
  } else {
    // Math.ceil(100 * hp / maxhp), and never 100 when not full.
    int percentage = (100 * hp + maxhp - 1) / maxhp;
    if (percentage == 100 && hp < maxhp) percentage = 99;
    out = std::to_string(percentage) + "/100";
  }
  if (status != Condition::None) out += " " + std::string(id_of(status));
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
inline std::string effect_fullname(EffectKind kind, uint16_t id) {
  if (!id) return "";
  switch (kind) {
  case EffectKind::Move: return "move: " + std::string(MOVE_NAMES[id].name);
  case EffectKind::Ability: return "ability: " + std::string(ABILITY_NAMES[id].name);
  case EffectKind::Item: return "item: " + std::string(ITEM_NAMES[id].name);
  case EffectKind::Condition: return std::string(CONDITION_NAMES[id].name);
  case EffectKind::Rule: return std::string(RULE_NAMES[id].name);
  }
  return "";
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
inline void write_part(std::string& out, const Part& p, const Battle& b, const Names& names, bool secret) {
  out += p.prefix_text();
  switch (p.kind) {
  case Part::Kind::Text: out += p.text(); break;
  case Part::Kind::Number: out += std::to_string(p.number()); break;
  case Part::Kind::Side: out += side_id(p.number()); break;
  case Part::Kind::SideName: out += side_id(p.number()) + ": " + names.players[size_t(p.number())]; break;
  case Part::Kind::Player: out += names.players[size_t(p.number())]; break;
  case Part::Kind::PlayerSays:
    out += names.players[p.active ? 1 : 0];
    out += p.text();
    break;
  case Part::Kind::Pokemon:
    out += side_id(p.pokemon().side);
    if (p.active) out += 'a';
    out += ": " + names.teams[p.shown().side].names[p.shown().index];
    break;
  case Part::Kind::Slot: out += side_id(p.pokemon().side) + "a"; break;
  case Part::Kind::Details:
    out += details_text(p.species(), p.level, p.gender, p.shiny);
    if (p.tera != Type::None) out += ", tera:" + std::string(name_of(p.tera));
    out += "|" + health_text(p.hp(), p.maxhp(), p.status, secret);
    break;
  case Part::Kind::DetailsOnly:
    out += details_text(p.species(), p.level, p.gender, p.shiny);
    if (p.tera != Type::None) out += ", tera:" + std::string(name_of(p.tera));
    break;
  case Part::Kind::PokeDetails: out += preview_details(details_text(p.species(), p.level, p.gender, p.shiny)); break;
  case Part::Kind::Health: out += health_text(p.hp(), p.maxhp(), p.status, secret); break;
  case Part::Kind::Ability: out += ABILITY_NAMES[p.id()].name; break;
  case Part::Kind::Move: out += MOVE_NAMES[p.id()].name; break;
  case Part::Kind::Item: out += ITEM_NAMES[p.id()].name; break;
  case Part::Kind::Species: out += SPECIES_NAMES[p.id()].name; break;
  case Part::Kind::Type: out += TYPE_NAMES[p.id()].name; break;
  case Part::Kind::Types:
    for (int i = 0; i < p.big.types.n; i++) {
      if (i) out += '/';
      out += name_of(p.big.types.list[size_t(i)]);
    }
    break;
  case Part::Kind::Stat: out += BOOST_NAMES[p.id()]; break;
  case Part::Kind::Status: out += CONDITION_NAMES[p.id()].id; break;
  case Part::Kind::Fullname: out += effect_fullname(p.effect_kind, p.id()); break;
  case Part::Kind::Name: out += effect_name(p.effect_kind, p.id()); break;
  case Part::Kind::Id: out += id_of(Effect{p.effect_kind, p.id()}); break;
  case Part::Kind::Nickname: out += names.teams[p.pokemon().side].names[p.pokemon().index]; break;
  }
  out += p.suffix_text();
  (void)b;
}
inline std::string line_text(const Line& line, const Battle& b, const Names& names, bool secret) {
  std::string out;
  for (int i = 0; i < line.n; i++) {
    out += '|';
    write_part(out, line.parts[size_t(i)], b, names, secret);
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
// A line as Showdown's log has it: one line, or the three of a split.
inline void write(const Line& line, const Battle& b, const Names& names, std::vector<std::string>& out, std::string_view prefix = {}) {
  if (line.removed) return;
  const int side = split_side(line);
  const auto push = [&](const std::string& text) { out.push_back(std::string(prefix) + text); };
  if (side < 0) return push(line_text(line, b, names, false));
  push("|split|" + side_id(side));
  push(line_text(line, b, names, true));
  if (line.secret_side >= 0) push("");
  else push(line_text(line, b, names, false));
}

// ---------------------------------------------------------------------------
// Requests.
// ---------------------------------------------------------------------------
inline void append_json_string(std::string& out, std::string_view text) {
  out += '"';
  for (const char ch : text) {
    switch (ch) {
    case '"': out += "\\\""; break;
    case '\\': out += "\\\\"; break;
    case '\n': out += "\\n"; break;
    case '\t': out += "\\t"; break;
    case '\r': out += "\\r"; break;
    case '\b': out += "\\b"; break;
    case '\f': out += "\\f"; break;
    default:
      if (static_cast<unsigned char>(ch) < 0x20) {
        char buffer[8];
        std::snprintf(buffer, sizeof buffer, "\\u%04x", ch);
        out += buffer;
      } else {
        out += ch;
      }
    }
  }
  out += '"';
}

// Side.getRequestData: each Pokémon of the side, in the side's order.
inline void append_side_json(std::string& out, const Battle& b, int s, const Names& names) {
  const Side& side = b.sides[size_t(s)];
  out += "{\"name\":";
  append_json_string(out, names.players[size_t(s)]);
  out += ",\"id\":\"" + side_id(s) + "\",\"pokemon\":[";
  for (int position = 0; position < side.size; position++) {
    const uint8_t index = index_at(side, position);
    const Pokemon& p = side.pokemon[index];
    if (position) out += ',';
    out += "{\"ident\":";
    append_json_string(out, side_id(s) + ": " + names.teams[size_t(s)].names[index]);
    out += ",\"details\":";
    append_json_string(out, details_text(p));
    out += ",\"condition\":\"" + health_text(p.hp, p.maxhp, p.status, true) + "\"";
    out += std::string(",\"active\":") + (p.position < 1 ? "true" : "false");
    out += ",\"stats\":{\"atk\":" + std::to_string(p.base_stored_stats.atk) + ",\"def\":" + std::to_string(p.base_stored_stats.def) +
           ",\"spa\":" + std::to_string(p.base_stored_stats.spa) + ",\"spd\":" + std::to_string(p.base_stored_stats.spd) +
           ",\"spe\":" + std::to_string(p.base_stored_stats.spe) + "}";
    out += ",\"moves\":[";
    for (int i = 0; i < p.moves; i++) {
      if (i) out += ',';
      out += "\"" + std::string(id_of(p.move_slots[size_t(i)].id)) + "\"";
    }
    out += "],\"baseAbility\":\"" + std::string(id_of(p.base_ability)) + "\"";
    out += ",\"item\":\"" + std::string(id_of(p.item)) + "\"";
    out += ",\"pokeball\":\"" + names.teams[size_t(s)].pokeballs[index] + "\"";
    out += ",\"ability\":\"" + std::string(id_of(p.ability)) + "\"";
    bool commanding = false;
    for (int i = 0; i < p.n_volatiles; i++) commanding |= p.volatiles[size_t(i)].id == Condition::Commanding;
    out += std::string(",\"commanding\":") + (commanding && !p.fainted ? "true" : "false");
    bool reviving = false;
    for (int i = 0; i < side.n_slot_conditions; i++) reviving |= side.slot_conditions[size_t(i)].id == Condition::RevivalBlessing;
    out += std::string(",\"reviving\":") + (p.is_active && reviving ? "true" : "false");
    out += ",\"teraType\":\"" + std::string(name_of(p.tera_type)) + "\"";
    out += ",\"terastallized\":\"" + std::string(p.terastallized != Type::None ? name_of(p.terastallized) : std::string_view()) + "\"}";
  }
  out += "]}";
}

// A side's request as Showdown sends it (Battle.getRequests, JSON.stringify).
inline std::string request_json(const Battle& b, int s, const Names& names) {
  const Request& r = b.requests[size_t(s)];
  std::string out = "{";
  switch (r.kind) {
  case Request::Kind::TeamPreview: out += "\"teamPreview\":true,"; break;
  case Request::Kind::Switch: out += "\"forceSwitch\":[true],"; break;
  case Request::Kind::Wait:
  case Request::Kind::None: out += "\"wait\":true,"; break;
  case Request::Kind::Move: {
    out += "\"active\":[{\"moves\":[";
    for (int i = 0; i < r.n_moves; i++) {
      const RequestMove& m = r.moves[size_t(i)];
      if (i) out += ',';
      out += "{\"move\":";
      append_json_string(out, m.id == Move::Recharge ? std::string_view("Recharge") : MOVE_NAMES[uint16_t(m.id)].name);
      out += ",\"id\":\"" + std::string(id_of(m.id)) + "\"";
      if (!m.bare) {
        if (m.id != Move::Struggle || m.maxpp) out += ",\"pp\":" + std::to_string(m.pp) + ",\"maxpp\":" + std::to_string(m.maxpp);
        out += ",\"target\":\"" + std::string(TARGET_NAMES[uint8_t(m.target)]) + "\"";
        out += std::string(",\"disabled\":") + (m.disabled ? "true" : "false");
        if (m.has_disabled_source) out += ",\"disabledSource\":\"\"";
      }
      out += '}';
    }
    out += ']';
    if (r.maybe_disabled) out += ",\"maybeDisabled\":true";
    if (r.maybe_locked) out += ",\"maybeLocked\":true";
    if (r.trapped && !r.trapped_added) out += ",\"trapped\":true";
    if (r.maybe_trapped) out += ",\"maybeTrapped\":true";
    if (r.can_terastallize != Type::None) out += ",\"canTerastallize\":\"" + std::string(name_of(r.can_terastallize)) + "\"";
    if (r.trapped && r.trapped_added) out += ",\"trapped\":true";
    out += "}],";
    break;
  }
  }
  out += "\"side\":";
  append_side_json(out, b, s, names);
  if (r.no_cancel) out += ",\"noCancel\":true";
  if (r.update) out += ",\"update\":true";
  out += '}';
  return out;
}

} // namespace sv::showdown
