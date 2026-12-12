// The static data of Gen 9 as the pinned Showdown has it. The tables under
// data/ are generated (tools/gen_tables.cjs); this file gives them their
// shapes. An index is the enum's value, and entry 0 is None.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <utility>

#include "data/ids.hpp"

namespace sv {

enum class Stat : uint8_t { Hp, Atk, Def, Spa, Spd, Spe };
enum class Category : uint8_t { Physical, Special, Status };
enum class Gender : uint8_t { Either, Male, Female, None };
enum class SelfDestruct : uint8_t { None, IfHit, Always };
enum class SelfSwitch : uint8_t { None, Yes, Copyvolatile, Shedtail };
enum class Ohko : uint8_t { None, Yes, Ice };

// Showdown's id and display name.
struct Name {
  std::string_view id;
  std::string_view name;
};

struct Boosts {
  int8_t atk = 0, def = 0, spa = 0, spd = 0, spe = 0, accuracy = 0, evasion = 0;
  constexpr bool operator==(const Boosts&) const = default;
  constexpr int8_t& operator[](int stat) { return (&atk)[stat]; }
  constexpr int8_t operator[](int stat) const { return (&atk)[stat]; }
};
inline constexpr int BOOST_STATS = 7;
inline constexpr std::string_view BOOST_NAMES[BOOST_STATS] = {"atk", "def", "spa", "spd", "spe", "accuracy", "evasion"};
enum BoostId : int { ATK, DEF, SPA, SPD, SPE, ACCURACY, EVASION };

// A boosts table with only some stats present (Showdown's SparseBoostsTable),
// which keeps the order its stats were written in: boost() goes through them
// in that order, and so do the log's lines.
struct SparseBoosts {
  std::array<int8_t, BOOST_STATS> value{};
  std::array<uint8_t, BOOST_STATS> order{}; // the stats, in the order they were set
  uint8_t n = 0;
  uint8_t present = 0; // a bit for each stat that is there
  constexpr bool has(int stat) const { return present >> stat & 1; }
  constexpr int get(int stat) const { return value[size_t(stat)]; }
  constexpr void set(int stat, int v) {
    if (!has(stat)) order[n++] = uint8_t(stat), present |= uint8_t(1 << stat);
    value[size_t(stat)] = int8_t(v);
  }
  constexpr void remove(int stat) {
    if (!has(stat)) return;
    present &= uint8_t(~(1 << stat));
    value[size_t(stat)] = 0;
    uint8_t kept = 0;
    for (uint8_t i = 0; i < n; i++) {
      if (order[i] != stat) order[kept++] = order[i];
    }
    n = kept;
  }
  constexpr explicit operator bool() const { return n != 0; }
  constexpr bool operator==(const SparseBoosts&) const = default;
};
constexpr SparseBoosts sparse(std::initializer_list<std::pair<int, int>> list) {
  SparseBoosts b;
  for (const auto& [stat, v] : list) b.set(stat, v);
  return b;
}
// Every stat of a full table, in Showdown's order.
constexpr SparseBoosts sparse(const Boosts& all) {
  SparseBoosts b;
  for (int i = 0; i < BOOST_STATS; i++) b.set(i, all[i]);
  return b;
}

// [numerator, denominator], or {0, 0} for none.
struct Fraction {
  uint8_t num = 0, den = 0;
  constexpr explicit operator bool() const { return den != 0; }
};

struct SpeciesData {
  uint16_t num = 0;
  std::array<Type, 2> types{};
  std::array<uint8_t, 6> base{};      // by Stat
  std::array<Ability, 4> abilities{}; // Showdown's slots 0, 1, H and S
  uint16_t weight_hg = 0;
  Gender gender = Gender::Either; // the one gender it can have, or Either
  uint8_t female_eighths = 4;     // of Either: how many in eight are female
  Species base_species = Species::None;
  Species battle_only = Species::None;  // the form it is a battle-only form of
  Species changes_from = Species::None;
  Item required_item = Item::None;
  Ability required_ability = Ability::None;
  Move required_move = Move::None;
  Type required_tera_type = Type::None;
  bool nfe = false, is_cosmetic = false, unreleased_hidden = false, paradox = false;
};

constexpr uint64_t flag(MoveFlag f) { return uint64_t{1} << uint8_t(f); }
static_assert(MOVE_FLAGS <= 64);
constexpr uint16_t aflag(AbilityFlag f) { return uint16_t(1u << uint8_t(f)); }
static_assert(ABILITY_FLAGS <= 16);

// Showdown's HitEffect: what a move, one of its secondaries or its `self`
// does to what it hits.
struct HitEffect {
  bool present = false; // there is one
  uint8_t chance = 0;   // of a secondary, or of a `self`; 0: none given, so it always happens
  SparseBoosts boosts;
  Condition status = Condition::None;
  Condition volatile_status = Condition::None;
  Condition side_condition = Condition::None;
  Condition slot_condition = Condition::None;
  Condition pseudo_weather = Condition::None;
  Condition terrain = Condition::None;
  Condition weather = Condition::None;
  Fraction heal;
  SparseBoosts self_boosts; // a secondary's `self.boosts`
  bool on_hit = false;      // it has an onHit of its own (Callback::secondaryOnHit, selfOnHit)
  Ability ability = Ability::None; // a secondary an ability added: the ability, for the status it sets
  bool kings_rock = false;         // a secondary King's Rock, Razor Fang or Stench added
};

inline constexpr int MAX_SECONDARIES = 4;

struct MoveData {
  uint16_t num = 0;
  Type type = Type::None;
  Category category = Category::Status;
  uint8_t base_power = 0;
  uint8_t accuracy = 0; // 0: Showdown's `true`, no accuracy check
  uint8_t pp = 0;
  int8_t priority = 0;
  Target target = Target::Normal;
  uint8_t crit_ratio = 0;
  uint64_t flags = 0;
  uint8_t damage = 0;        // a fixed amount
  bool damage_level = false; // Showdown's `damage: 'level'`
  Fraction drain, recoil;
  std::array<uint8_t, 2> multihit{}; // least and most hits, or {0, 0}
  SelfDestruct selfdestruct = SelfDestruct::None;
  SelfSwitch self_switch = SelfSwitch::None;
  Ohko ohko = Ohko::None;
  bool multiaccuracy = false, force_switch = false, ignore_immunity = false;
  bool no_pp_boosts = false, sleep_usable = false, stalling_move = false, calls_move = false;
  bool has_crash_damage = false, ignore_evasion = false, ignore_defensive = false, ignore_ability = false;
  bool will_crit = false, breaks_protect = false, thaws_target = false, smart_target = false, tracks_target = false;
  bool struggle_recoil = false, mind_blown_recoil = false, chloroblast_recoil = false, has_sheer_force_boost = false;
  Stat override_offensive_stat = Stat::Hp, override_defensive_stat = Stat::Hp; // Hp: none
  bool override_offensive_target = false; // overrideOffensivePokemon: 'target'
  HitEffect hit; // what the move itself does: its boosts, status and so on
  std::array<HitEffect, 2> secondaries{};
  uint8_t n_secondaries = 0;
  HitEffect self;
  SparseBoosts self_boost; // selfBoost.boosts
};

struct ItemData {
  uint16_t num = 0;
  bool is_berry = false, is_choice = false, is_gem = false, is_pokeball = false, ignore_klutz = false;
  struct Fling {
    bool present = false;
    uint8_t base_power = 0;
    Condition status = Condition::None, volatile_status = Condition::None;
    bool effect = false; // it has a handler (Callback::flingEffect)
  } fling;
  SparseBoosts boosts;
  Species forced_forme = Species::None;
  std::array<Species, 12> users{}; // Showdown's itemUser, among Gen 9's species
};

struct AbilityData {
  uint16_t num = 0;
  bool suppress_weather = false;
  uint16_t flags = 0;
};

// What carries a condition's definition: Showdown's conditions table, or a
// move, ability or item of the same id.
enum class Holder : uint8_t { Standalone, Move, Ability, Item };
enum class ConditionKind : uint8_t { Condition, Status, Weather, Terrain };

struct ConditionData {
  Holder holder = Holder::Standalone;
  ConditionKind kind = ConditionKind::Condition;
  uint8_t duration = 0;
  uint16_t counter_max = 0;
  bool no_copy = false, affects_fainted = false;
  bool bare = false; // Showdown has no data for it: an id used as a volatile
};

struct NatureData {
  Stat plus = Stat::Hp, minus = Stat::Hp; // Hp and Hp: neutral
};

// Which table an effect's id is an index of.
enum class EffectKind : uint8_t { Move, Ability, Item, Condition, Rule };

// One handler as Showdown gathers it: who answers to which name, and the
// `Order`, `Priority` and `SubOrder` it is sorted by. `handled` is false for
// ranks given under a name the effect has no handler for (an ability's
// `onSwitchInPriority` when its handler is `onStart`).
struct Handler {
  EffectKind kind;
  uint16_t id;
  Callback callback;
  double order;
  double priority;
  double sub_order;
  bool handled;
};

// What the simulator asks of a format.
struct FormatData {
  Rule format = Rule::None;
  std::array<Rule, 24> rules{}; // in the rule table's order
  uint8_t n_rules = 0;
  bool obtainable_abilities = false, endless_battle_clause = false, illusion_level_mod = false;
  std::array<Ability, 8> banned_abilities{};
  uint8_t n_banned_abilities = 0;
};

constexpr uint16_t immunity(Immunity i) { return uint16_t(1u << uint8_t(i)); }

#include "data/names.inc"
#include "data/types.inc"

inline constexpr SpeciesData SPECIES_DATA[SPECIESS] = {
  {},
#include "data/species.inc"
};
inline constexpr MoveData MOVE_DATA[MOVES] = {
  {},
#include "data/moves.inc"
};
inline constexpr ItemData ITEM_DATA[ITEMS] = {
  {},
#include "data/items.inc"
};
inline constexpr AbilityData ABILITY_DATA[ABILITYS] = {
  {},
#include "data/abilities.inc"
};
inline constexpr ConditionData CONDITION_DATA[CONDITIONS] = {
  {},
#include "data/conditions.inc"
};
inline constexpr NatureData NATURE_DATA[NATURES] = {
  {},
#include "data/natures.inc"
};
// Sorted by kind, then the effect's name, then the callback's.
inline constexpr Handler HANDLERS[] = {
#include "data/handlers.inc"
};
inline constexpr FormatData FORMATS[] = {
#include "data/formats.inc"
};
// A format's place in FORMATS by its id (`gen9randombattle`), or -1 if the
// engine does not run it. Battle::format is such a place.
constexpr int format_index(std::string_view id) {
  for (size_t i = 0; i < std::size(FORMATS); i++) {
    if (RULE_NAMES[uint8_t(FORMATS[i].format)].id == id) return int(i);
  }
  return -1;
}
inline constexpr uint8_t FORMAT_OU = uint8_t(format_index("gen9ou"));
inline constexpr uint8_t FORMAT_RANDOM_BATTLE = uint8_t(format_index("gen9randombattle"));

constexpr const SpeciesData& data(Species s) { return SPECIES_DATA[uint16_t(s)]; }
constexpr const MoveData& data(Move m) { return MOVE_DATA[uint16_t(m)]; }
constexpr const ItemData& data(Item i) { return ITEM_DATA[uint16_t(i)]; }
constexpr const AbilityData& data(Ability a) { return ABILITY_DATA[uint16_t(a)]; }
constexpr const ConditionData& data(Condition c) { return CONDITION_DATA[uint16_t(c)]; }
constexpr const NatureData& data(Nature n) { return NATURE_DATA[uint8_t(n)]; }

constexpr bool has_flag(Move m, MoveFlag f) { return data(m).flags & flag(f); }
constexpr bool has_flag(Ability a, AbilityFlag f) { return data(a).flags & aflag(f); }

constexpr std::string_view id_of(Species s) { return SPECIES_NAMES[uint16_t(s)].id; }
constexpr std::string_view id_of(Move m) { return MOVE_NAMES[uint16_t(m)].id; }
constexpr std::string_view id_of(Ability a) { return ABILITY_NAMES[uint16_t(a)].id; }
constexpr std::string_view id_of(Item i) { return ITEM_NAMES[uint16_t(i)].id; }
constexpr std::string_view id_of(Condition c) { return CONDITION_NAMES[uint16_t(c)].id; }
constexpr std::string_view name_of(Species s) { return SPECIES_NAMES[uint16_t(s)].name; }
constexpr std::string_view name_of(Move m) { return MOVE_NAMES[uint16_t(m)].name; }
constexpr std::string_view name_of(Ability a) { return ABILITY_NAMES[uint16_t(a)].name; }
constexpr std::string_view name_of(Item i) { return ITEM_NAMES[uint16_t(i)].name; }
constexpr std::string_view name_of(Condition c) { return CONDITION_NAMES[uint16_t(c)].name; }
constexpr std::string_view name_of(Type t) { return TYPE_NAMES[uint8_t(t)].name; }

namespace detail {
#include "data/maps.inc"
} // namespace detail
// The volatile, side condition or the like that has a move's id (None if
// nothing ever uses that id as one).
constexpr Condition condition_of(Move m) { return detail::CONDITION_OF_MOVE[uint16_t(m)]; }
constexpr Condition condition_of(Ability a) { return detail::CONDITION_OF_ABILITY[uint16_t(a)]; }
constexpr Condition condition_of(Item i) { return detail::CONDITION_OF_ITEM[uint16_t(i)]; }
constexpr Move move_of(Condition c) { return detail::MOVE_OF_CONDITION[uint16_t(c)]; }
constexpr Ability ability_of(Condition c) { return detail::ABILITY_OF_CONDITION[uint16_t(c)]; }
constexpr Item item_of(Condition c) { return detail::ITEM_OF_CONDITION[uint16_t(c)]; }

// Showdown's `damageTaken` of a defending type against an attacking one:
// 0 normal, 1 super effective, 2 resisted, 3 immune.
constexpr uint8_t damage_taken(Type defender, Type attacker) { return TYPE_CHART[uint8_t(defender)][uint8_t(attacker)]; }
constexpr bool immune(Type type, Immunity to) { return TYPE_IMMUNITIES[uint8_t(type)] & immunity(to); }

} // namespace sv
