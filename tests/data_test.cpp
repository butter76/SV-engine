// The generated tables (src/data.hpp) written one fact per line and compared
// with the same facts read straight from Showdown (tools/tables_ref.cjs, kept
// as tests/fixtures/tables.txt). What the generator adds of its own is left
// out here as it is there: the moves `recharge` and `confused`, and the
// conditions Showdown has no data for, of which it is only checked that they
// are empty.
//
// Usage: data_test FIXTURE

#include <algorithm>
#include <cctype>
#include <charconv>
#include <concepts>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "data.hpp"
#include "random_teams.hpp"

using namespace sv;

namespace {

std::string str(std::string_view s) { return std::string(s); }
std::string num(std::integral auto v) { return std::to_string(v); }
// A rank as JavaScript writes a number.
std::string rank(double v) {
  char buffer[32];
  return std::string(buffer, std::to_chars(buffer, buffer + sizeof buffer, v).ptr);
}
std::string bit(bool b) { return b ? "1" : "0"; }
template <typename E> std::string id(const Name* names, E e) {
  return uint16_t(e) == 0 ? "-" : str(names[uint16_t(e)].id);
}
std::string boosts(const SparseBoosts& b) {
  std::string out;
  for (int i = 0; i < b.n; i++) {
    if (i) out += ',';
    out += str(BOOST_NAMES[b.order[size_t(i)]]) + ":" + num(b.get(b.order[size_t(i)]));
  }
  return out.empty() ? "-" : out;
}
std::string frac(Fraction f) { return f ? num(f.num) + "/" + num(f.den) : "-"; }
std::string join(const std::vector<std::string>& parts, char sep = ' ') {
  std::string out;
  for (const std::string& p : parts) {
    if (!out.empty()) out += sep;
    out += p;
  }
  return out;
}
std::string list(const std::vector<std::string>& parts) { return parts.empty() ? "-" : join(parts, ','); }

constexpr const char* STAT[] = {"-", "atk", "def", "spa", "spd", "spe"};
// Showdown's keys of an ability's flags, by the enum and not by its order.
constexpr std::pair<AbilityFlag, const char*> ABILITY_FLAG_KEYS[] = {
    {AbilityFlag::Breakable, "breakable"},         {AbilityFlag::Cantsuppress, "cantsuppress"},
    {AbilityFlag::Failroleplay, "failroleplay"},   {AbilityFlag::Failskillswap, "failskillswap"},
    {AbilityFlag::Noentrain, "noentrain"},         {AbilityFlag::Noreceiver, "noreceiver"},
    {AbilityFlag::Notrace, "notrace"},             {AbilityFlag::Notransform, "notransform"},
};
static_assert(std::size(ABILITY_FLAG_KEYS) == ABILITY_FLAGS);

std::string hit(std::string_view move, const std::string& part, const HitEffect& e) {
  return join({"hit", str(move), part, num(e.chance), boosts(e.boosts), id(CONDITION_NAMES, e.status),
               id(CONDITION_NAMES, e.volatile_status), id(CONDITION_NAMES, e.side_condition),
               id(CONDITION_NAMES, e.slot_condition), id(CONDITION_NAMES, e.pseudo_weather), id(CONDITION_NAMES, e.terrain),
               id(CONDITION_NAMES, e.weather), frac(e.heal), boosts(e.self_boosts), bit(e.on_hit), "-"});
}

// A table that gives the entry of another with the same id.
template <typename To, size_t N, size_t M>
size_t check_map(const char* what, const To (&map)[N], const Name (&from)[N], const Name (&to)[M]) {
  size_t wrong = 0;
  for (size_t i = 1; i < N; i++) {
    size_t same = 0;
    for (size_t k = 1; k < M; k++) {
      if (to[k].id == from[i].id) same = k;
    }
    if (size_t(map[i]) == same) continue;
    std::fprintf(stderr, "%s: %s is given entry %zu, and the one of its id is %zu\n", what, str(from[i].id).c_str(), size_t(map[i]), same);
    wrong++;
  }
  return wrong;
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: data_test FIXTURE\n");
    return 2;
  }
  std::vector<std::string> lines;
  size_t differences = 0;

  for (int i = 1; i < SPECIESS; i++) {
    const SpeciesData& s = SPECIES_DATA[i];
    static constexpr const char* GENDER[] = {"-", "M", "F", "N"};
    const std::string sid = str(SPECIES_NAMES[i].id);
    lines.push_back(join(
        {"species", sid, num(s.num), id(TYPE_NAMES, s.types[0]), id(TYPE_NAMES, s.types[1]),
         num(s.base[0]), num(s.base[1]), num(s.base[2]),
         num(s.base[3]), num(s.base[4]), num(s.base[5]),
         join({id(ABILITY_NAMES, s.abilities[0]), id(ABILITY_NAMES, s.abilities[1]), id(ABILITY_NAMES, s.abilities[2]),
               id(ABILITY_NAMES, s.abilities[3])}, ','),
         num(s.weight_hg), GENDER[uint8_t(s.gender)], num(s.female_eighths),
         id(SPECIES_NAMES, s.base_species), id(SPECIES_NAMES, s.battle_only), id(SPECIES_NAMES, s.changes_from),
         id(ITEM_NAMES, s.required_item), id(ABILITY_NAMES, s.required_ability), id(MOVE_NAMES, s.required_move),
         id(TYPE_NAMES, s.required_tera_type), bit(s.nfe) + bit(s.is_cosmetic) + bit(s.unreleased_hidden) + bit(s.paradox)}));
    lines.push_back("name species " + sid + " " + str(SPECIES_NAMES[i].name));
    if (!SPECIES_FORMES[i].empty()) lines.push_back("forme " + sid + " " + str(SPECIES_FORMES[i]));
  }

  for (int i = 1; i < MOVES; i++) {
    if (Move(i) == Move::Recharge || Move(i) == Move::Confused) continue;
    const MoveData& m = MOVE_DATA[i];
    static constexpr const char* CATEGORY[] = {"Physical", "Special", "Status"};
    static constexpr const char* DESTRUCT[] = {"-", "ifHit", "always"};
    static constexpr const char* SWITCH[] = {"-", "true", "copyvolatile", "shedtail"};
    static constexpr const char* OHKO[] = {"-", "true", "Ice"};
    const std::string_view mid = MOVE_NAMES[i].id;
    std::vector<std::string> flags;
    for (int f = 0; f < MOVE_FLAGS; f++) {
      if (m.flags >> f & 1) flags.push_back(str(MOVE_FLAG_NAMES[f]));
    }
    lines.push_back(join(
        {"move", str(mid), num(m.num), id(TYPE_NAMES, m.type), CATEGORY[uint8_t(m.category)],
         num(m.base_power), m.accuracy ? num(m.accuracy) : "true",
         num(m.pp), num(m.priority), str(TARGET_NAMES[uint8_t(m.target)]),
         num(m.crit_ratio), list(flags),
         m.damage_level ? "level" : m.damage ? num(m.damage) : "-", frac(m.drain), frac(m.recoil),
         m.multihit[1] ? num(m.multihit[0]) + "-" + num(m.multihit[1]) : "-",
         DESTRUCT[uint8_t(m.selfdestruct)], SWITCH[uint8_t(m.self_switch)], OHKO[uint8_t(m.ohko)],
         bit(m.multiaccuracy) + bit(m.force_switch) + bit(m.ignore_immunity) + bit(m.no_pp_boosts) + bit(m.sleep_usable) +
             bit(m.stalling_move) + bit(m.calls_move) + bit(m.has_crash_damage) + bit(m.ignore_evasion) +
             bit(m.ignore_defensive) + bit(m.ignore_ability) + bit(m.will_crit) + bit(m.breaks_protect) +
             bit(m.thaws_target) + bit(m.smart_target) + bit(m.tracks_target) + bit(m.struggle_recoil) +
             bit(m.mind_blown_recoil) + bit(m.chloroblast_recoil) + bit(m.has_sheer_force_boost),
         STAT[uint8_t(m.override_offensive_stat)], STAT[uint8_t(m.override_defensive_stat)],
         m.override_offensive_target ? "target" : "-", "-"}));
    lines.push_back("name move " + str(mid) + " " + str(MOVE_NAMES[i].name));
    if (m.hit.present) lines.push_back(hit(mid, "move", m.hit));
    for (int k = 0; k < m.n_secondaries; k++) lines.push_back(hit(mid, "secondary" + num(k), m.secondaries[size_t(k)]));
    if (m.self.present) lines.push_back(hit(mid, "self", m.self));
    if (m.self_boost) lines.push_back("selfboost " + str(mid) + " " + boosts(m.self_boost));
  }

  for (int i = 1; i < ITEMS; i++) {
    const ItemData& it = ITEM_DATA[i];
    std::vector<std::string> users;
    for (const Species s : it.users) {
      if (s != Species::None) users.push_back(str(SPECIES_NAMES[uint16_t(s)].id));
    }
    const ItemData::Fling& f = it.fling;
    lines.push_back(join(
        {"item", str(ITEM_NAMES[i].id), num(it.num),
         bit(it.is_berry) + bit(it.is_choice) + bit(it.is_gem) + bit(it.is_pokeball) + bit(it.ignore_klutz),
         f.present ? join({num(f.base_power), id(CONDITION_NAMES, f.status),
                           id(CONDITION_NAMES, f.volatile_status), bit(f.effect), "-"}, ',')
                   : "-",
         boosts(it.boosts), id(SPECIES_NAMES, it.forced_forme), list(users)}));
    lines.push_back("name item " + str(ITEM_NAMES[i].id) + " " + str(ITEM_NAMES[i].name));
  }
  for (int i = 1; i < ABILITYS; i++) {
    const AbilityData& a = ABILITY_DATA[i];
    std::vector<std::string> flags;
    for (const auto& [f, key] : ABILITY_FLAG_KEYS) {
      if (a.flags & aflag(f)) flags.push_back(key);
    }
    lines.push_back(join({"ability", str(ABILITY_NAMES[i].id), num(a.num), bit(a.suppress_weather), list(flags)}));
    lines.push_back("name ability " + str(ABILITY_NAMES[i].id) + " " + str(ABILITY_NAMES[i].name));
  }

  for (int i = 1; i < CONDITIONS; i++) {
    const ConditionData& c = CONDITION_DATA[i];
    static constexpr const char* HOLDER[] = {"standalone", "move", "ability", "item"};
    static constexpr const char* KIND[] = {"condition", "status", "weather", "terrain"};
    const std::string cid = str(CONDITION_NAMES[i].id);
    if (c.bare) {
      // No data: nothing but who has its id.
      if (c.kind != ConditionKind::Condition || c.duration || c.counter_max || c.no_copy || c.affects_fainted) {
        std::fprintf(stderr, "condition %s has no data in Showdown, and something here\n", cid.c_str());
        differences++;
      }
      const Move move = move_of(Condition(i));
      if (c.holder != Holder::Move || !(has_flag(move, MoveFlag::Charge) || has_flag(move, MoveFlag::Cantusetwice))) continue;
    }
    lines.push_back(join({"condition", cid, HOLDER[uint8_t(c.holder)], KIND[uint8_t(c.kind)], num(c.duration),
                          num(c.counter_max), bit(c.no_copy) + bit(c.affects_fainted)}) +
                    (c.bare ? " bare" : ""));
    if (!c.bare) lines.push_back("name condition " + cid + " " + str(CONDITION_NAMES[i].name));
  }

  for (int d = 1; d < TYPES; d++) {
    lines.push_back("name type " + str(TYPE_NAMES[d].id) + " " + str(TYPE_NAMES[d].name));
    for (int a = 1; a < TYPES; a++) {
      if (damage_taken(Type(d), Type(a))) {
        lines.push_back(join({"chart", str(TYPE_NAMES[d].id), str(TYPE_NAMES[a].id), num(damage_taken(Type(d), Type(a)))}));
      }
    }
    for (int k = 0; k < IMMUNITIES; k++) {
      if (immune(Type(d), Immunity(k))) lines.push_back(join({"immune", str(TYPE_NAMES[d].id), str(IMMUNITY_NAMES[k]), "3"}));
    }
  }
  for (int i = 1; i < NATURES; i++) {
    const NatureData& n = NATURE_DATA[i];
    lines.push_back(join({"nature", str(NATURE_NAMES[i].id), STAT[uint8_t(n.plus)], STAT[uint8_t(n.minus)]}));
    lines.push_back("name nature " + str(NATURE_NAMES[i].id) + " " + str(NATURE_NAMES[i].name));
  }

  for (size_t i = 0; i < std::size(FORMATS); i++) {
    const FormatData& f = FORMATS[i];
    std::vector<std::string> rules, banned;
    for (int k = 0; k < f.n_rules; k++) rules.push_back(str(RULE_NAMES[uint8_t(f.rules[size_t(k)])].id));
    for (int k = 0; k < f.n_banned_abilities; k++) banned.push_back(str(ABILITY_NAMES[uint16_t(f.banned_abilities[size_t(k)])].id));
    std::sort(banned.begin(), banned.end());
    lines.push_back(join({"format", num(i), str(RULE_NAMES[uint8_t(f.format)].id), list(rules),
                          bit(f.obtainable_abilities) + bit(f.endless_battle_clause) + bit(f.illusion_level_mod), list(banned)}));
  }
  for (int i = 1; i < RULES; i++) lines.push_back("name rule " + str(RULE_NAMES[i].id) + " " + str(RULE_NAMES[i].name));

  for (const Handler& h : HANDLERS) {
    static constexpr const char* KIND[] = {"move", "ability", "item", "condition", "rule"};
    const Name* names[] = {MOVE_NAMES, ABILITY_NAMES, ITEM_NAMES, CONDITION_NAMES, RULE_NAMES};
    lines.push_back(join({h.handled ? "handler" : "rank", KIND[uint8_t(h.kind)], str(names[uint8_t(h.kind)][h.id].id),
                          str(CALLBACK_NAMES[uint8_t(h.callback)]), rank(h.order), rank(h.priority), rank(h.sub_order)}));
  }

  // The random-battle sets.
  for (size_t i = 0; i < std::size(random_battle::SPECIES_SETS); i++) {
    const random_battle::SpeciesSets& e = random_battle::SPECIES_SETS[i];
    std::vector<std::string> formes;
    for (int k = 0; k < e.n_formes; k++) formes.push_back(id(SPECIES_NAMES, random_battle::FORMES[e.first_forme + k]));
    static constexpr const char* GENDER[] = {"-", "M", "F", "N"};
    lines.push_back(join({"randomset", num(i), id(SPECIES_NAMES, e.species), num(e.level), list(formes), bit(e.forme_draw),
                          GENDER[uint8_t(e.gender)], id(ITEM_NAMES, e.required_item), bit(e.required_item_draw), id(MOVE_NAMES, e.required_move)}));
    for (int k = 0; k < e.n_sets; k++) {
      const random_battle::SetData& set = random_battle::SETS[e.first_set + k];
      std::vector<std::string> moves, abilities, tera;
      for (int m = 0; m < set.n_moves; m++) moves.push_back(id(MOVE_NAMES, set.moves[size_t(m)]));
      for (int m = 0; m < set.n_abilities; m++) abilities.push_back(id(ABILITY_NAMES, set.abilities[size_t(m)]));
      for (int m = 0; m < set.n_tera; m++) tera.push_back(id(TYPE_NAMES, set.tera[size_t(m)]));
      std::string role;
      for (const char ch : random_battle::ROLE_NAMES[size_t(set.role)]) {
        if (ch != ' ') role += char(std::tolower(static_cast<unsigned char>(ch)));
      }
      lines.push_back(join({"randomset-set", num(i), num(k), role, list(moves), list(abilities), list(tera)}));
    }
  }

  differences += check_map("a move's condition", detail::CONDITION_OF_MOVE, MOVE_NAMES, CONDITION_NAMES);
  differences += check_map("an ability's condition", detail::CONDITION_OF_ABILITY, ABILITY_NAMES, CONDITION_NAMES);
  differences += check_map("an item's condition", detail::CONDITION_OF_ITEM, ITEM_NAMES, CONDITION_NAMES);
  differences += check_map("a condition's move", detail::MOVE_OF_CONDITION, CONDITION_NAMES, MOVE_NAMES);
  differences += check_map("a condition's ability", detail::ABILITY_OF_CONDITION, CONDITION_NAMES, ABILITY_NAMES);
  differences += check_map("a condition's item", detail::ITEM_OF_CONDITION, CONDITION_NAMES, ITEM_NAMES);

  std::ifstream fixture(argv[1]);
  if (!fixture) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  std::vector<std::string> wanted;
  for (std::string line; std::getline(fixture, line);) wanted.push_back(line);
  std::sort(wanted.begin(), wanted.end());
  std::sort(lines.begin(), lines.end());
  // Both in order: a fact only one side states is a difference.
  size_t want = 0, have = 0, shown = 0;
  while (want < wanted.size() || have < lines.size()) {
    const int order = want == wanted.size() ? 1 : have == lines.size() ? -1 : wanted[want].compare(lines[have]);
    if (order == 0) {
      want++, have++;
      continue;
    }
    differences++;
    if (shown++ < 40) std::fprintf(stderr, "%s %s\n", order < 0 ? "Showdown:" : "tables:  ", (order < 0 ? wanted[want] : lines[have]).c_str());
    if (order < 0) want++;
    else have++;
  }
  std::printf("%zu facts, %zu differences\n", lines.size(), differences);
  return differences ? 1 : 0;
}
