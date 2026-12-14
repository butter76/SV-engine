// Showdown's Gen 9 random-battle team generator (RandomTeams.randomTeam,
// data/random-battles/gen9/teams.ts at a78551b), for singles: the team a
// `[Gen 9] Random Battle` gives a player who brings none. From the same seed
// it makes the same draws in the same order as Showdown's and so the same
// team, function for function: queryMoves, cullMovePool, randomMoveset,
// getAbility, getPriorityItem, getItem, randomSet, randomTeam. What Showdown
// has only for doubles, for other formats (Monotype, 9 for 9, a Pokémon of the
// Day) or for other generations is left out.
//
// The sets and the generator's own lists are generated from Showdown
// (data/random_sets.inc, by tools/gen_tables.cjs). A team here is the engine's
// Team: each Pokémon's name is its base species' name, which is also what
// showdown::unpack gives a set that names none.
//
// Showdown's generator draws from a generator of its own, not the battle's:
// a seed the player gave, or one made up. So this takes the PRNG to draw from.
//
// A Random Battle from three seeds, the battle's and each player's:
//
//   PRNG a = ..., b = ...;                       // the players' seeds
//   const Team p1 = random_battle::random_team(a).team;
//   const Team p2 = random_battle::random_team(b).team;
//   showdown::Stream stream;                     // showdown/stream.hpp
//   stream.names.teams = {showdown::names_of(p1), showdown::names_of(p2)};
//   stream.start(seed, p1, p2, FORMAT_RANDOM_BATTLE);
//
// (Without the stream: set Battle::format before construct().) Showdown's
// generator throws where it cannot fill a team; this throws Failure there.
// Of 2,620,000 seeds neither did.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>

#include "battle.hpp"
#include "prng.hpp"

namespace sv::random_battle {

// A set's role (sets.json), which decides the moves that are enforced and
// the item.
enum class Role : uint8_t {
  BulkySupport,
  BulkyAttacker,
  FastAttacker,
  SetupSweeper,
  TeraBlastUser,
  FastSupport,
  BulkySetup,
  Wallbreaker,
  FastBulkySetup,
  AVPivot,
};
inline constexpr std::string_view ROLE_NAMES[] = {
  "Bulky Support", "Bulky Attacker", "Fast Attacker", "Setup Sweeper", "Tera Blast user",
  "Fast Support",  "Bulky Setup",    "Wallbreaker",   "Fast Bulky Setup", "AV Pivot",
};

// One set of a species: what its moves, ability and Tera type are drawn from.
struct SetData {
  Role role = Role::BulkySupport;
  std::array<Move, 10> moves{};
  uint8_t n_moves = 0;
  std::array<Ability, 3> abilities{};
  uint8_t n_abilities = 0;
  std::array<Type, 8> tera{};
  uint8_t n_tera = 0;
};
// A species of sets.json, in its order.
struct SpeciesSets {
  Species species = Species::None;
  uint16_t base = 0; // its base species: a place in BASES
  uint8_t level = 0;
  uint16_t first_set = 0;
  uint8_t n_sets = 0;
  // getForme: the forms it is given as, and whether one is drawn (a list of
  // one that is drawn still takes a draw).
  uint16_t first_forme = 0;
  uint8_t n_formes = 0;
  bool forme_draw = false;
  Gender gender = Gender::Either; // Either: drawn
  Item required_item = Item::None;
  bool required_item_draw = false; // `sample(requiredItems)`, a draw though there is one
  Move required_move = Move::None;
};
struct BaseSpecies {
  uint16_t first = 0;
  uint8_t n = 0;
};
struct IncompatiblePair {
  uint16_t a_first = 0, a_n = 0, b_first = 0, b_n = 0;
};

#include "data/random_sets.inc"

// Showdown throws: a set that cannot be built (a move enforced after it was
// culled, no set left to draw, a pool that ran out). None is known to happen
// with the sets as they are.
struct Failure : std::runtime_error {
  using std::runtime_error::runtime_error;
};

namespace detail {

// A short list in the order things were put in it, as a JavaScript array or
// Set keeps them.
template <typename T, int N> struct List {
  std::array<T, N> at{};
  int n = 0;
  constexpr const T* begin() const { return at.data(); }
  constexpr const T* end() const { return at.data() + n; }
  constexpr int size() const { return n; }
  constexpr bool empty() const { return n == 0; }
  constexpr T operator[](int i) const { return at[size_t(i)]; }
  constexpr int index_of(T value) const {
    for (int i = 0; i < n; i++) {
      if (at[size_t(i)] == value) return i;
    }
    return -1;
  }
  constexpr bool has(T value) const { return index_of(value) >= 0; }
  constexpr void push(T value) {
    if (n == N) throw Failure("a list of the team generator's is full");
    at[size_t(n++)] = value;
  }
  // Set.add.
  constexpr void add(T value) {
    if (!has(value)) push(value);
  }
  // fastPop: the last takes the place of the one removed.
  constexpr T fast_pop(int index) {
    if (index < 0 || index >= n) throw Failure("Index out of bounds for given array");
    const T value = at[size_t(index)];
    at[size_t(index)] = at[size_t(n - 1)];
    n--;
    return value;
  }
  constexpr void remove(T value) { fast_pop(index_of(value)); }
};
using MoveList = List<Move, 16>;

constexpr uint32_t traits(Move m) { return MOVE_TRAITS[uint16_t(m)]; }
constexpr bool is(Move m, uint32_t trait) { return (traits(m) & trait) != 0; }
template <size_t N> constexpr bool among(const Species (&list)[N], Species s) {
  for (const Species each : list) {
    if (each == s) return true;
  }
  return false;
}
constexpr bool among(std::initializer_list<Species> list, Species s) {
  for (const Species each : list) {
    if (each == s) return true;
  }
  return false;
}

// Dex.getEffectiveness of a type against a species: the sum over its types.
constexpr int effectiveness(Type attacking, Type defending) {
  switch (damage_taken(defending, attacking)) {
  case 1: return 1;
  case 2: return -1;
  default: return 0;
  }
}
constexpr int effectiveness(Type attacking, Species s) {
  int total = 0;
  for (const Type t : data(s).types) {
    if (t != Type::None) total += effectiveness(attacking, t);
  }
  return total;
}

// MoveCounter: what the moves chosen so far come to.
struct Counter {
  std::array<uint8_t, TYPES> type{};
  uint8_t damage = 0, technician = 0, skilllink = 0, recoil = 0, drain = 0, stab = 0, stabtera = 0, strongjaw = 0;
  uint8_t ironfist = 0, sound = 0, priority = 0, sheerforce = 0, inaccurate = 0, recovery = 0, contrary = 0;
  uint8_t physicalsetup = 0, specialsetup = 0, mixedsetup = 0, speedsetup = 0, speedcontrol = 0, setup = 0, hazards = 0;
  uint8_t physical = 0, special = 0, status = 0;
  MoveList damaging; // damagingMoves, each once, in the order added
  constexpr uint8_t of(Type t) const { return type[uint8_t(t)]; }
};

// RandomTeamsTypes.TeamDetails: what the team has so far.
struct Details {
  bool rain = false, sun = false, sand = false, snow = false, status_cure = false, toxic_spikes = false;
  bool stealth_rock = false, sticky_web = false, defog = false, rapid_spin = false, screens = false, tera_blast = false;
  int spikes = 0;
};

inline constexpr int MAX_MOVE_COUNT = 4;

// One set being built: what every step of randomSet is handed.
struct Build {
  PRNG& prng;
  const SpeciesSets& entry;
  Species species;
  const SpeciesData& dex;
  std::span<const Ability> abilities; // the set's
  const Details& team;
  bool is_lead;
  Type tera;
  Role role;
  MoveList moves, pool;
  Counter counter;

  constexpr bool has_type(Type t) const { return dex.types[0] == t || dex.types[1] == t; }
  constexpr int n_types() const { return dex.types[1] == Type::None ? 1 : 2; }
  constexpr bool has_ability(Ability a) const {
    for (const Ability each : abilities) {
      if (each == a) return true;
    }
    return false;
  }
  constexpr int base(Stat s) const { return dex.base[size_t(s)]; }
  constexpr uint32_t random(uint32_t n) { return prng.random(n); }
  constexpr Move sample(const MoveList& list) { return list[int(prng.random(uint32_t(list.size())))]; }
  constexpr bool room_left() const { return moves.size() + pool.size() > MAX_MOVE_COUNT; }
};

// getMoveType: a move's type as STAB and coverage count it.
constexpr Type move_type(const Build& b, Move move) {
  const Species s = b.species;
  if (move == Move::TeraBlast) return b.tera;
  // (Multi-Attack, the third such move, is no move of Gen 9.)
  if (move == Move::Judgment || move == Move::RevelationDance) return b.dex.types[0];
  if (move == Move::RagingBull) {
    if (s == Species::TaurosPaldeaCombat) return Type::Fighting;
    if (s == Species::TaurosPaldeaBlaze) return Type::Fire;
    if (s == Species::TaurosPaldeaAqua) return Type::Water;
  }
  if (move == Move::IvyCudgel) {
    if (s == Species::OgerponWellspring) return Type::Water;
    if (s == Species::OgerponHearthflame) return Type::Fire;
    if (s == Species::OgerponCornerstone) return Type::Rock;
  }
  if (move == Move::TerrainPulse) {
    if (b.has_ability(Ability::GrassySurge) || b.has_ability(Ability::SeedSower)) return Type::Grass;
    if (b.has_ability(Ability::PsychicSurge)) return Type::Psychic;
    if (b.has_ability(Ability::ElectricSurge)) return Type::Electric;
  }
  if (move == Move::WeatherBall) {
    // (Mega Sol, and a Mega's own abilities, are of no species with sets.)
    if (b.has_ability(Ability::Chlorophyll) || b.has_ability(Ability::Drought) || b.has_ability(Ability::OrichalcumPulse)) return Type::Fire;
    if (b.has_ability(Ability::Drizzle)) return Type::Water;
  }
  const Type type = data(move).type;
  if (type == Type::Normal) {
    if (b.has_ability(Ability::Aerilate)) return Type::Flying;
    if (b.has_ability(Ability::Galvanize)) return Type::Electric;
    if (b.has_ability(Ability::Pixilate)) return Type::Fairy;
    if (b.has_ability(Ability::Refrigerate)) return Type::Ice;
  }
  return type;
}

// queryMoves.
constexpr Counter query_moves(const Build& b) {
  Counter counter;
  int physical = 0, special = 0, status = 0;
  for (const Move move : b.moves) {
    const uint32_t t = traits(move);
    const Type type = move_type(b, move);
    if (t & TRAIT_FIXED) {
      counter.damage++;
      counter.damaging.add(move);
    } else {
      const Category category = data(move).category;
      (category == Category::Physical ? physical : category == Category::Special ? special : status)++;
    }
    if (move == Move::LowKick || ((t & TRAIT_WEAK) && move != Move::Nuzzle && move != Move::RapidSpin)) counter.technician++;
    if (t & TRAIT_FIVE_HITS) counter.skilllink++;
    if (t & TRAIT_RECOIL) counter.recoil++;
    if (t & TRAIT_DRAIN) counter.drain++;
    if (t & TRAIT_POWER) {
      if (!(t & TRAIT_NO_STAB) || (among(PRIORITY_POKEMON, b.species) && (t & TRAIT_PRIORITY))) {
        counter.type[uint8_t(type)]++;
        if (b.has_type(type)) counter.stab++;
        if (b.tera == type) counter.stabtera++;
        counter.damaging.add(move);
      }
      if (t & TRAIT_BITE) counter.strongjaw++;
      if (t & TRAIT_PUNCH) counter.ironfist++;
      if (t & TRAIT_SOUND) counter.sound++;
      if ((t & TRAIT_PRIORITY) || (move == Move::GrassyGlide && b.has_ability(Ability::GrassySurge))) counter.priority++;
    }
    if (t & TRAIT_SECONDARY) counter.sheerforce++;
    if (t & TRAIT_INACCURATE) counter.inaccurate++;
    if (t & TRAIT_RECOVERY) counter.recovery++;
    if (t & TRAIT_CONTRARY) counter.contrary++;
    if (t & TRAIT_PHYSICAL_SETUP) counter.physicalsetup++;
    if (t & TRAIT_SPECIAL_SETUP) counter.specialsetup++;
    if (t & TRAIT_MIXED_SETUP) counter.mixedsetup++;
    if (t & TRAIT_SPEED_SETUP) counter.speedsetup++;
    if (t & TRAIT_SPEED_CONTROL) counter.speedcontrol++;
    if (t & TRAIT_SETUP) counter.setup++;
    if (t & TRAIT_HAZARD) counter.hazards++;
  }
  counter.physical = uint8_t(physical), counter.special = uint8_t(special), counter.status = uint8_t(status);
  return counter;
}

constexpr bool contains(std::span<const Move> list, Move m) {
  for (const Move each : list) {
    if (each == m) return true;
  }
  return false;
}

// incompatibleMoves: for each move chosen that is on one side, the moves of
// the other side leave the pool, in the list's order, while there is still
// more to choose from than room.
constexpr void incompatible_moves(Build& b, std::span<const Move> moves_a, std::span<const Move> moves_b) {
  if (!b.room_left()) return;
  for (const Move chosen : b.moves) {
    if (contains(moves_b, chosen)) {
      for (const Move other : moves_a) {
        if (chosen != other && b.pool.has(other)) {
          b.pool.remove(other);
          if (!b.room_left()) return;
        }
      }
    }
    if (contains(moves_a, chosen)) {
      for (const Move other : moves_b) {
        if (chosen != other && b.pool.has(other)) {
          b.pool.remove(other);
          if (!b.room_left()) return;
        }
      }
    }
  }
}
constexpr void incompatible_moves(Build& b, std::initializer_list<Move> moves_a, std::initializer_list<Move> moves_b) {
  incompatible_moves(b, std::span<const Move>(moves_a.begin(), moves_a.size()), std::span<const Move>(moves_b.begin(), moves_b.size()));
}

// cullMovePool.
constexpr void cull_move_pool(Build& b) {
  MoveList& pool = b.pool;
  if (!b.room_left()) return;
  const auto drop = [&](Move m) {
    if (pool.has(m)) pool.remove(m);
  };
  // With two moves to go and one move that has no partner, that one goes.
  if (b.moves.size() == MAX_MOVE_COUNT - 2) {
    MoveList unpaired = pool;
    for (const auto& pair : MOVE_PAIRS) {
      if (pool.has(pair[0]) && pool.has(pair[1])) {
        unpaired.remove(pair[0]);
        unpaired.remove(pair[1]);
      }
    }
    if (unpaired.size() == 1) pool.remove(unpaired[0]);
  }
  // With one move to go there is no room for a pair.
  if (b.moves.size() == MAX_MOVE_COUNT - 1) {
    for (const auto& pair : MOVE_PAIRS) {
      if (pool.has(pair[0]) && pool.has(pair[1])) {
        pool.remove(pair[0]);
        pool.remove(pair[1]);
      }
    }
  }

  // What the team has already.
  const Details& team = b.team;
  if (team.screens) {
    drop(Move::AuroraVeil);
    if (pool.size() >= MAX_MOVE_COUNT + 2) {
      drop(Move::Reflect);
      drop(Move::LightScreen);
    }
  }
  if (team.sticky_web) {
    drop(Move::StickyWeb);
    if (!b.room_left()) return;
  }
  if (team.stealth_rock) {
    drop(Move::StealthRock);
    if (!b.room_left()) return;
  }
  if (team.defog || team.rapid_spin) {
    drop(Move::Defog);
    drop(Move::RapidSpin);
    if (!b.room_left()) return;
  }
  if (team.toxic_spikes) {
    drop(Move::ToxicSpikes);
    if (!b.room_left()) return;
  }
  if (team.spikes >= 2) {
    drop(Move::Spikes);
    if (!b.room_left()) return;
  }
  if (team.status_cure) {
    drop(Move::HealBell);
    if (!b.room_left()) return;
  }

  for (const IncompatiblePair& pair : INCOMPATIBLE_PAIRS) {
    incompatible_moves(b, std::span<const Move>(PAIR_MOVES + pair.a_first, pair.a_n), std::span<const Move>(PAIR_MOVES + pair.b_first, pair.b_n));
  }
  if (!b.has_type(Type::Ice)) incompatible_moves(b, {Move::IceBeam}, {Move::IcyWind});
  incompatible_moves(b, {Move::Taunt}, {Move::Encore});
  if (!b.has_type(Type::Dark) && b.tera != Type::Dark) incompatible_moves(b, {Move::KnockOff}, {Move::SuckerPunch});
  if (!b.has_ability(Ability::Prankster)) incompatible_moves(b, {Move::ThunderWave}, {Move::Yawn});
  if (b.species == Species::Barraskewda) {
    incompatible_moves(b, {Move::PsychicFangs, Move::ThroatChop}, {Move::PoisonJab, Move::ThroatChop});
  }
  if (b.species == Species::Quagsire) incompatible_moves(b, {Move::Spikes}, {Move::IceBeam});
  if (b.species == Species::Cyclizar) incompatible_moves(b, {Move::Taunt}, {Move::KnockOff});
  if (b.species == Species::Coalossal) incompatible_moves(b, {Move::Flamethrower}, {Move::Overheat});
}

// addMove: the move joins the set and leaves the pool, and the pool is
// culled for what the set now is.
constexpr void add_move(Build& b, Move move) {
  b.moves.add(move);
  b.pool.fast_pop(b.pool.index_of(move));
  b.counter = query_moves(b);
  cull_move_pool(b);
}

// moveEnforcementCheckers: whether a STAB move of the type is still wanted.
constexpr bool wants_stab(const Build& b, Type type) {
  const Counter& counter = b.counter;
  const MoveList& pool = b.pool;
  switch (type) {
  case Type::Bug:
    return pool.has(Move::Megahorn) || pool.has(Move::XScissor) ||
           (!counter.of(Type::Bug) && (b.has_type(Type::Electric) || b.has_type(Type::Psychic)));
  case Type::Dark:
    if (counter.of(Type::Dark) < 2 && among(PRIORITY_POKEMON, b.species) && b.role == Role::Wallbreaker) return true;
    return !counter.of(Type::Dark);
  case Type::Grass:
    return !counter.of(Type::Grass) &&
           (pool.has(Move::LeafStorm) || b.base(Stat::Atk) >= 100 || b.has_type(Type::Electric) || b.has_ability(Ability::SeedSower));
  case Type::Ice: return pool.has(Move::FreezeDry) || pool.has(Move::Blizzard) || !counter.of(Type::Ice);
  case Type::Normal: return pool.has(Move::Boomburst) || pool.has(Move::HyperVoice);
  case Type::Poison:
    if (b.has_type(Type::Ground)) return false;
    return !counter.of(Type::Poison);
  case Type::Psychic:
    if (b.species == Species::Bruxish && pool.has(Move::PsychicFangs)) return true;
    if (b.species == Species::HoopaUnbound && pool.has(Move::Psychic)) return true;
    if (b.has_type(Type::Dark) || b.has_type(Type::Steel) || b.has_type(Type::Water)) return false;
    return !counter.of(Type::Psychic);
  case Type::Rock: return !counter.of(Type::Rock) && b.base(Stat::Atk) >= 80;
  case Type::Steel:
    return !counter.of(Type::Steel) && (b.base(Stat::Atk) >= 90 || pool.has(Move::GigatonHammer) || pool.has(Move::MakeItRain));
  case Type::Water: return !counter.of(Type::Water) && !b.has_type(Type::Ground);
  case Type::Dragon:
  case Type::Electric:
  case Type::Fairy:
  case Type::Fighting:
  case Type::Fire:
  case Type::Flying:
  case Type::Ghost:
  case Type::Ground: return !counter.of(type);
  default: return false; // a type with no checker
  }
}

// randomMoveset: the set's moves, drawn from its pool. They are left in
// b.moves, in the order they were chosen.
constexpr void random_moveset(Build& b) {
  b.counter = query_moves(b);
  cull_move_pool(b);
  MoveList& pool = b.pool;

  // No more moves than room: all of them.
  if (pool.size() <= MAX_MOVE_COUNT) {
    for (const Move move : pool) b.moves.add(move);
    return;
  }
  const auto enforce = [&](Move move) {
    if (pool.has(move)) add_move(b, move);
  };
  // The moves of the pool that `fits` holds of.
  const auto those = [&](auto&& fits) {
    MoveList out;
    for (const Move move : pool) {
      if (fits(move)) out.push(move);
    }
    return out;
  };
  const auto one_of = [&](const MoveList& list) {
    if (!list.empty()) add_move(b, b.sample(list));
  };
  const Role role = b.role;
  const Details& team = b.team;

  if (role == Role::TeraBlastUser) add_move(b, Move::TeraBlast);
  // A move the form needs (Secret Sword for Keldeo-Resolute).
  if (b.entry.required_move != Move::None) add_move(b, b.entry.required_move);

  // Facade with Guts.
  if (pool.has(Move::Facade) && b.has_ability(Ability::Guts)) add_move(b, Move::Facade);
  for (const Move move : {Move::NightShade, Move::RevelationDance, Move::RevivalBlessing, Move::StickyWeb}) enforce(move);
  // Hazard removal on Bulky Support, if the team has none.
  if (role == Role::BulkySupport && !team.defog && !team.rapid_spin) {
    enforce(Move::RapidSpin);
    enforce(Move::Defog);
  }
  // Stealth Rock on slow sets that phaze.
  if ((pool.has(Move::DragonTail) || pool.has(Move::Roar) || pool.has(Move::Whirlwind)) && b.base(Stat::Spe) <= 60) {
    if (pool.has(Move::StealthRock) && !team.stealth_rock) add_move(b, Move::StealthRock);
  }
  // Aurora Veil, if the team has no screens.
  if (!team.screens && pool.has(Move::AuroraVeil)) add_move(b, Move::AuroraVeil);
  // Knock Off on pure Normal and Fighting types.
  if (b.n_types() == 1 && (b.has_type(Type::Normal) || b.has_type(Type::Fighting))) enforce(Move::KnockOff);
  // Spore on Smeargle.
  if (b.species == Species::Smeargle) enforce(Move::Spore);

  // STAB priority.
  if (role == Role::BulkyAttacker || role == Role::BulkySetup || role == Role::Wallbreaker || among(PRIORITY_POKEMON, b.species)) {
    one_of(those([&](Move move) {
      return b.has_type(move_type(b, move)) &&
             (is(move, TRAIT_PRIORITY) || (move == Move::GrassyGlide && b.has_ability(Ability::GrassySurge))) && is(move, TRAIT_POWER);
    }));
  }

  // STAB of each type, while its checker wants one.
  for (int i = 0; i < b.n_types(); i++) {
    const Type type = b.dex.types[size_t(i)];
    MoveList stab = those([&](Move move) { return !is(move, TRAIT_NO_STAB) && is(move, TRAIT_POWER) && type == move_type(b, move); });
    while (wants_stab(b, type)) {
      if (stab.empty()) break;
      // sampleNoReplace.
      add_move(b, stab.fast_pop(int(b.random(uint32_t(stab.size())))));
    }
  }

  // STAB of the Tera type.
  if (!b.counter.stabtera && role != Role::BulkySupport) {
    one_of(those([&](Move move) { return !is(move, TRAIT_NO_STAB) && is(move, TRAIT_POWER) && b.tera == move_type(b, move); }));
  }

  // A STAB move, if there is none yet.
  if (!b.counter.stab) {
    one_of(those([&](Move move) { return !is(move, TRAIT_NO_STAB) && is(move, TRAIT_POWER) && b.has_type(move_type(b, move)); }));
  }

  // Recovery.
  if (role == Role::BulkySupport || role == Role::BulkyAttacker || role == Role::BulkySetup) {
    one_of(those([](Move move) { return is(move, TRAIT_RECOVERY); }));
  }

  // A pivoting move on AV Pivot.
  if (role == Role::AVPivot) one_of(those([](Move move) { return move == Move::UTurn || move == Move::VoltSwitch; }));

  // Setup: one that is not for Speed alone, or failing that any.
  if (role == Role::BulkySetup || role == Role::SetupSweeper || role == Role::FastBulkySetup || role == Role::TeraBlastUser) {
    const MoveList not_speed = those([](Move move) { return is(move, TRAIT_SETUP) && !is(move, TRAIT_SPEED_SETUP); });
    if (!not_speed.empty()) {
      add_move(b, b.sample(not_speed));
    } else {
      one_of(those([](Move move) { return is(move, TRAIT_SETUP); }));
    }
  }

  // An attack that is not on the no-STAB list.
  if (b.counter.damaging.empty()) {
    one_of(those([](Move move) { return !is(move, TRAIT_NO_STAB) && data(move).category != Category::Status; }));
  }

  // A coverage move: of another type than the one attack. (The one attack's
  // type is the move's own, not what getMoveType makes of it.)
  if (role != Role::AVPivot && role != Role::FastSupport && role != Role::BulkySupport) {
    if (b.counter.damaging.size() == 1) {
      const Type current = data(b.counter.damaging[0]).type;
      one_of(those([&](Move move) { return !is(move, TRAIT_NO_STAB) && is(move, TRAIT_POWER) && current != move_type(b, move); }));
    }
  }

  // The rest at random.
  while (b.moves.size() < MAX_MOVE_COUNT && !pool.empty()) {
    if (!b.room_left()) {
      for (const Move move : pool) b.moves.add(move);
      break;
    }
    const Move move = b.sample(pool);
    add_move(b, move);
    for (const auto& pair : MOVE_PAIRS) {
      if (move == pair[0] && pool.has(pair[1])) add_move(b, pair[1]);
      if (move == pair[1] && pool.has(pair[0])) add_move(b, pair[0]);
    }
  }
}

// shouldCullAbility.
constexpr bool should_cull_ability(const Build& b, Ability ability) {
  const Counter& counter = b.counter;
  switch (ability) {
  case Ability::Chlorophyll:
  case Ability::SolarPower: return !b.team.sun;
  case Ability::Defiant: return b.species == Species::Thundurus && counter.status;
  case Ability::Hydration:
  case Ability::SwiftSwim: return !b.team.rain;
  case Ability::IronFist: return !counter.ironfist;
  case Ability::SkillLink: return !counter.skilllink;
  case Ability::Overgrow: return !counter.of(Type::Grass);
  case Ability::Prankster: return !counter.status;
  case Ability::SandForce:
  case Ability::SandRush: return !b.team.sand;
  case Ability::SlushRush: return !b.team.snow;
  case Ability::Swarm: return !counter.of(Type::Bug);
  case Ability::Torrent: return !counter.of(Type::Water) && !b.moves.has(Move::FlipTurn);
  default: return false;
  }
}

// getAbility.
constexpr Ability get_ability(Build& b) {
  const std::span<const Ability> abilities = b.abilities;
  if (abilities.size() <= 1) return abilities[0];
  const Counter& counter = b.counter;
  const Species s = b.species;
  if (s == Species::Drifblim) return b.moves.has(Move::Defog) ? Ability::Aftermath : Ability::Unburden;
  if (b.has_ability(Ability::FlashFire) && effectiveness(Type::Fire, b.tera) >= 1) return Ability::FlashFire;
  if ((s == Species::Thundurus || s == Species::Tornadus) && !counter.physical) return Ability::Prankster;
  if (s == Species::Swampert && (counter.of(Type::Water) || b.moves.has(Move::FlipTurn))) return Ability::Torrent;
  if (s == Species::Toucannon && counter.skilllink) return Ability::SkillLink;
  if (b.has_ability(Ability::SlushRush) && b.moves.has(Move::Snowscape)) return Ability::SlushRush;
  if (s == Species::Golduck && b.team.rain) return Ability::SwiftSwim;

  List<Ability, 4> allowed;
  for (const Ability ability : abilities) {
    if (!should_cull_ability(b, ability)) allowed.push(ability);
  }
  if (!allowed.empty()) return allowed[int(b.random(uint32_t(allowed.size())))];

  // All of them culled: one that wants weather, before any.
  List<Ability, 4> weather;
  for (const Ability ability : abilities) {
    switch (ability) {
    case Ability::Chlorophyll:
    case Ability::Hydration:
    case Ability::SandForce:
    case Ability::SandRush:
    case Ability::SlushRush:
    case Ability::SolarPower:
    case Ability::SwiftSwim: weather.push(ability); break;
    default: break;
    }
  }
  if (!weather.empty()) return weather[int(b.random(uint32_t(weather.size())))];
  return abilities[b.random(uint32_t(abilities.size()))];
}

// What getPriorityItem gives: an item, none (Acrobatics), or nothing decided.
struct Chosen {
  bool decided = false;
  Item item = Item::None;
};
constexpr Chosen chose(Item item) { return {true, item}; }

// getPriorityItem.
constexpr Chosen get_priority_item(Build& b, Ability ability) {
  const Species s = b.species;
  const Counter& counter = b.counter;
  const MoveList& moves = b.moves;
  const Role role = b.role;
  if (role == Role::FastBulkySetup && (ability == Ability::QuarkDrive || ability == Ability::Protosynthesis)) return chose(Item::BoosterEnergy);
  if (s == Species::Lokix) return chose(role == Role::FastAttacker ? Item::SilverPowder : Item::LifeOrb);
  if (b.entry.required_item != Item::None) {
    // An Arceus takes its Plate; any other has one item to draw from.
    if (b.entry.required_item_draw) b.random(1);
    return chose(b.entry.required_item);
  }
  if (s == Species::Pikachu) return chose(Item::LightBall);
  if (role == Role::AVPivot) return chose(Item::AssaultVest);
  if (s == Species::Regieleki) return chose(Item::Magnet);
  if (b.has_type(Type::Normal) && moves.has(Move::DoubleEdge) && moves.has(Move::FakeOut)) return chose(Item::SilkScarf);
  if (s == Species::Froslass || moves.has(Move::PopulationBomb) || (ability == Ability::Hustle && counter.setup && b.prng.chance(1, 2))) {
    return chose(Item::WideLens);
  }
  if (s == Species::Smeargle) return chose(Item::FocusSash);
  if (moves.has(Move::ClangorousSoul) || (s == Species::Toxtricity && moves.has(Move::ShiftGear))) return chose(Item::ThroatSpray);
  if (data(s).base_species == Species::Magearna && role == Role::TeraBlastUser) return chose(Item::WeaknessPolicy);
  if (moves.has(Move::DragonEnergy) || moves.has(Move::LastRespects) || moves.has(Move::WaterSpout)) return chose(Item::ChoiceScarf);
  if (ability == Ability::Imposter || (s == Species::Magnezone && role == Role::FastAttacker)) return chose(Item::ChoiceScarf);
  if (s == Species::Rampardos && role == Role::FastAttacker) return chose(Item::ChoiceScarf);
  if (s == Species::Palkia && counter.status) return chose(Item::LustrousOrb);
  if (moves.has(Move::CourtChange) || s == Species::Luvdisc || (s == Species::Terapagos && !moves.has(Move::Rest))) {
    return chose(Item::HeavyDutyBoots);
  }
  if (ability == Ability::CheekPouch || ability == Ability::CudChew || ability == Ability::Harvest || ability == Ability::Ripen ||
      moves.has(Move::BellyDrum) || moves.has(Move::FilletAway)) {
    return chose(Item::SitrusBerry);
  }
  if (moves.has(Move::HealingWish) || moves.has(Move::Switcheroo) || moves.has(Move::Trick)) {
    if (b.base(Stat::Spe) >= 60 && b.base(Stat::Spe) <= 108 && role != Role::Wallbreaker && !counter.priority) return chose(Item::ChoiceScarf);
    return chose(counter.physical > counter.special ? Item::ChoiceBand : Item::ChoiceSpecs);
  }
  if (counter.status && (s == Species::Latias || s == Species::Latios)) return chose(Item::SoulDew);
  if (s == Species::Scyther) return chose(b.is_lead && !moves.has(Move::UTurn) ? Item::Eviolite : Item::HeavyDutyBoots);
  if (ability == Ability::PoisonHeal || ability == Ability::QuickFeet) return chose(Item::ToxicOrb);
  if (b.dex.nfe) return chose(Item::Eviolite);
  if ((ability == Ability::Guts || moves.has(Move::Facade)) && !moves.has(Move::SleepTalk)) {
    return chose(b.has_type(Type::Fire) || ability == Ability::ToxicBoost ? Item::ToxicOrb : Item::FlameOrb);
  }
  if (ability == Ability::MagicGuard || (ability == Ability::SheerForce && counter.sheerforce)) return chose(Item::LifeOrb);
  if (ability == Ability::AngerShell) {
    constexpr Item ITEMS[] = {Item::ExpertBelt, Item::LumBerry, Item::ScopeLens, Item::SitrusBerry};
    return chose(ITEMS[b.random(4)]);
  }
  if (counter.skilllink && ability != Ability::SkillLink && s != Species::Breloom) return chose(Item::LoadedDice);
  if (ability == Ability::Unburden) {
    return chose(moves.has(Move::CloseCombat) || moves.has(Move::LeafStorm) ? Item::WhiteHerb : Item::SitrusBerry);
  }
  if (moves.has(Move::ShellSmash) && ability != Ability::WeakArmor) return chose(Item::WhiteHerb);
  if (moves.has(Move::MeteorBeam) || (moves.has(Move::ElectroShot) && !b.team.rain)) return chose(Item::PowerHerb);
  if (moves.has(Move::Acrobatics) && ability != Ability::Protosynthesis) return chose(Item::None);
  if (moves.has(Move::AuroraVeil) || (moves.has(Move::LightScreen) && moves.has(Move::Reflect))) return chose(Item::LightClay);
  if (ability == Ability::Gluttony) {
    constexpr Item BERRIES[] = {Item::AguavBerry, Item::FigyBerry, Item::IapapaBerry, Item::MagoBerry, Item::WikiBerry};
    return chose(BERRIES[b.random(5)]);
  }
  if (s == Species::Giratina && moves.has(Move::Rest) && !moves.has(Move::SleepTalk)) return chose(Item::Leftovers);
  if (moves.has(Move::Rest) && !moves.has(Move::SleepTalk) && ability != Ability::NaturalCure && ability != Ability::ShedSkin) {
    return chose(Item::ChestoBerry);
  }
  if (s != Species::Yanmega && effectiveness(Type::Rock, s) >= 2) return chose(Item::HeavyDutyBoots);
  return {};
}

// getItem.
constexpr Item get_item(Build& b, Ability ability) {
  const Species s = b.species;
  const Counter& counter = b.counter;
  const MoveList& moves = b.moves;
  const Role role = b.role;
  const int atk = b.base(Stat::Atk), spa = b.base(Stat::Spa), spe = b.base(Stat::Spe);
  const int hp = b.base(Stat::Hp), def = b.base(Stat::Def), spd = b.base(Stat::Spd);
  const bool life_orb = !moves.has(Move::FlameCharge) && !moves.has(Move::Nuzzle) && !moves.has(Move::RapidSpin);

  if (s != Species::Jirachi && counter.physical >= moves.size() && !moves.has(Move::DragonTail) && !moves.has(Move::FakeOut) &&
      !moves.has(Move::FirstImpression) && !moves.has(Move::FlameCharge) && !moves.has(Move::RapidSpin) && !moves.has(Move::Trailblaze)) {
    const bool scarf = role != Role::Wallbreaker && (atk >= 100 || ability == Ability::HugePower || ability == Ability::PurePower) &&
                       spe >= 60 && spe <= 108 && ability != Ability::SpeedBoost && !counter.priority;
    return scarf && b.prng.chance(1, 2) ? Item::ChoiceScarf : Item::ChoiceBand;
  }
  if (counter.special >= moves.size() || (counter.special >= moves.size() - 1 && (moves.has(Move::FlipTurn) || moves.has(Move::UTurn)))) {
    const bool scarf = role != Role::Wallbreaker && spa >= 100 && spe >= 60 && spe <= 108 && ability != Ability::SpeedBoost &&
                       ability != Ability::TintedLens && !moves.has(Move::UTurn) && !counter.priority;
    return scarf && b.prng.chance(1, 2) ? Item::ChoiceScarf : Item::ChoiceSpecs;
  }
  if (counter.speedsetup && !counter.physicalsetup && role == Role::BulkySetup) return Item::WeaknessPolicy;
  if (!counter.status && role != Role::FastAttacker && role != Role::Wallbreaker && role != Role::TeraBlastUser) return Item::AssaultVest;
  if (s == Species::Golem) return counter.speedsetup ? Item::WeaknessPolicy : Item::CustapBerry;
  if (moves.has(Move::Substitute)) return Item::Leftovers;
  if (moves.has(Move::StickyWeb) && b.is_lead && hp + def + spd <= 235) return Item::FocusSash;
  if (effectiveness(Type::Rock, s) >= 1) return Item::HeavyDutyBoots;
  if (moves.has(Move::ChillyReception)) return Item::HeavyDutyBoots;
  if (role == Role::FastSupport && !b.has_type(Type::Flying) && ability != Ability::Levitate) {
    bool leaves = moves.has(Move::Defog) || moves.has(Move::MortalSpin) || moves.has(Move::RapidSpin);
    for (const Move move : moves) leaves |= is(move, TRAIT_PIVOT);
    if (leaves) return Item::HeavyDutyBoots;
  }

  // Low priority.
  if (moves.has(Move::DragonDance) && role == Role::BulkySetup) return Item::WeaknessPolicy;
  if (ability == Ability::RoughSkin ||
      (ability == Ability::Regenerator && (role == Role::BulkySupport || role == Role::BulkyAttacker) && hp + def >= 180 && b.prng.chance(1, 2)) ||
      (ability != Ability::Regenerator && !counter.setup && counter.recovery && effectiveness(Type::Fighting, s) < 1 && hp + def > 200 &&
       b.prng.chance(1, 2))) {
    return Item::RockyHelmet;
  }
  if (moves.has(Move::Outrage) && counter.setup) return Item::LumBerry;
  if (moves.has(Move::Protect) && ability != Ability::SpeedBoost) return Item::Leftovers;
  if (role == Role::FastSupport && b.is_lead && !counter.recovery && !counter.recoil && (counter.hazards || counter.setup) &&
      hp + def + spd < 258) {
    return Item::FocusSash;
  }
  if (!counter.setup && ability != Ability::Levitate && effectiveness(Type::Ground, s) >= 2) return Item::AirBalloon;
  if (role == Role::BulkyAttacker || role == Role::BulkySupport || role == Role::BulkySetup) return Item::Leftovers;
  if (s == Species::Pawmot && moves.has(Move::Nuzzle)) return Item::LeppaBerry;
  if (role == Role::FastSupport || role == Role::FastBulkySetup) {
    return counter.physical + counter.special > counter.status && life_orb ? Item::LifeOrb : Item::Leftovers;
  }
  if (role == Role::TeraBlastUser && among(DEFENSIVE_TERA_BLAST_USERS, s)) return Item::Leftovers;
  if (life_orb && (role == Role::FastAttacker || role == Role::SetupSweeper || role == Role::TeraBlastUser || role == Role::Wallbreaker)) {
    return Item::LifeOrb;
  }
  return Item::Leftovers;
}

// The HP EVs of a set at a level: as many switches into Stealth Rock as can
// be had, and the HP that Substitute, Belly Drum and a Sitrus Berry want.
// `species` is the set's species of sets.json, whose base HP and types
// randomSet reads, whatever form the set is given as. Nothing is drawn.
constexpr uint8_t hp_evs(Species species, int level, const MoveList& moves, Item item, Ability ability) {
  const int base_hp = data(species).base[size_t(Stat::Hp)];
  const bool sr_immune = ability == Ability::MagicGuard || item == Item::HeavyDutyBoots;
  int sr_weakness = sr_immune ? 0 : effectiveness(Type::Rock, species);
  // One that crashes wants an odd HP, to live through two misses. (Jump Kick is no move of Gen 9.)
  if (moves.has(Move::AxeKick) || moves.has(Move::HighJumpKick) || moves.has(Move::SupercellSlam)) sr_weakness = 2;
  int evs = 85;
  while (evs > 1) {
    const int hp = (2 * base_hp + 31 + evs / 4 + 100) * level / 100 + 10;
    if ((moves.has(Move::Substitute) && item == Item::SitrusBerry) || species == Species::Minior) {
      if (hp % 4 == 0) break;
    } else if ((moves.has(Move::BellyDrum) || moves.has(Move::FilletAway) || moves.has(Move::ShedTail)) &&
               (item == Item::SitrusBerry || ability == Ability::Gluttony)) {
      if (hp % 2 == 0) break;
    } else if (moves.has(Move::Substitute) && moves.has(Move::Endeavor)) {
      if (hp % 4 > 0) break;
    } else {
      if (sr_weakness <= 0 || ability == Ability::Regenerator || item == Item::Leftovers || item == Item::LifeOrb) break;
      if (item != Item::SitrusBerry && hp % (4 / sr_weakness) > 0) break;
      if (item == Item::SitrusBerry && hp % (4 / sr_weakness) == 0) break;
    }
    evs -= 4;
  }
  return uint8_t(evs);
}

// A set as randomSet returns it: the engine's set, and what the team's
// bookkeeping asks of it.
struct Made {
  Set set;
  Role role = Role::BulkySupport;
  MoveList moves;
  Species species = Species::None; // its species of sets.json, which a form may not be
};

// randomSet.
constexpr Made random_set(PRNG& prng, const SpeciesSets& entry, const Details& team, bool is_lead) {
  const Species species = entry.species;
  // getForme.
  const Species forme = FORMES[entry.first_forme + (entry.forme_draw ? prng.random(entry.n_formes) : 0)];

  List<const SetData*, 4> possible;
  for (int i = 0; i < entry.n_sets; i++) {
    const SetData& set = SETS[entry.first_set + i];
    const std::span<const Ability> abilities(set.abilities.data(), set.n_abilities);
    bool paradox = false;
    for (const Ability a : abilities) paradox |= a == Ability::Protosynthesis || a == Ability::QuarkDrive;
    // A lead Paradox Pokémon is not given the role that holds Booster Energy.
    if (is_lead && paradox && set.role == Role::FastBulkySetup) continue;
    // One Tera Blast user a team.
    if (team.tera_blast && set.role == Role::TeraBlastUser) continue;
    possible.push(&set);
  }
  if (possible.empty()) throw Failure("Cannot sample an empty array");
  const SetData& data_ = *possible[int(prng.random(uint32_t(possible.size())))];
  const Type tera = data_.tera[prng.random(data_.n_tera)];

  Build b{prng, entry, species, data(species), std::span<const Ability>(data_.abilities.data(), data_.n_abilities), team, is_lead, tera,
          data_.role, {}, {}, {}};
  for (int i = 0; i < data_.n_moves; i++) b.pool.push(data_.moves[size_t(i)]);

  random_moveset(b);
  if (b.moves.size() > MOVE_SLOTS) throw Failure("a set of more than four moves");
  b.counter = query_moves(b);
  const MoveList& moves = b.moves;
  const Ability ability = get_ability(b);
  const Chosen priority = get_priority_item(b, ability);
  const Item item = priority.decided ? priority.item : get_item(b, ability);
  const int level = entry.level;

  std::array<uint8_t, 6> evs{85, 85, 85, 85, 85, 85}, ivs{31, 31, 31, 31, 31, 31};
  evs[size_t(Stat::Hp)] = hp_evs(species, level, moves, item, ability);

  // No Attack, for less damage from confusion, if no move uses it.
  bool no_attack = true;
  for (const Move move : moves) {
    bool unused;
    if (is(move, TRAIT_FIXED)) {
      unused = true;
    } else if (move == Move::ShellSideArm) {
      unused = false;
    } else if (move == Move::TeraBlast && (species == Species::Porygon2 || ability == Ability::Contrary || ability == Ability::Defiant ||
                                           moves.has(Move::ShiftGear) || b.base(Stat::Atk) > b.base(Stat::Spa))) {
      unused = false; // a physical Tera Blast
    } else {
      unused = data(move).category != Category::Physical || move == Move::BodyPress || move == Move::FoulPlay;
    }
    no_attack &= unused;
  }
  if (no_attack && !moves.has(Move::Transform)) evs[size_t(Stat::Atk)] = 0, ivs[size_t(Stat::Atk)] = 0;
  if (moves.has(Move::GyroBall) || moves.has(Move::TrickRoom)) evs[size_t(Stat::Spe)] = 0, ivs[size_t(Stat::Spe)] = 0;

  Made made;
  made.role = data_.role;
  made.moves = moves;
  made.species = species;
  Set& set = made.set;
  set.species = forme;
  set.level = uint8_t(level);
  set.item = item;
  set.ability = ability;
  set.evs = evs, set.ivs = ivs;
  set.tera_type = tera;
  // The moves in an order drawn, then the gender, then whether shiny.
  std::array<Move, 16> shuffled = moves.at;
  prng.shuffle(std::span<Move>(shuffled.data(), size_t(moves.size())), 0, uint32_t(moves.size()));
  for (int i = 0; i < moves.size(); i++) set.moves[size_t(i)] = shuffled[size_t(i)];
  set.gender = entry.gender != Gender::Either ? entry.gender : prng.random(2) ? Gender::Female : Gender::Male;
  set.shiny = prng.chance(1, 1024);
  return made;
}

// A count that JavaScript keeps in an object: -1 for what is not there, or
// is no number. Neither is ever at a limit, both are made 0 when asked for,
// and adding one to either gives no number.
constexpr void started(int& count) {
  if (count <= 0) count = 0;
}
constexpr void counted(int& count) {
  if (count >= 0) count++;
}

// getPokemonCompatibility: whether the species goes with the team so far.
constexpr bool compatible(Species s, const List<Species, TEAM_SIZE>& team) {
  constexpr Species WEB[] = {Species::Ariados, Species::Smeargle, Species::Masquerain, Species::Kricketune, Species::Leavanny,
                             Species::Galvantula, Species::Vikavolt, Species::Ribombee, Species::Araquanid, Species::Spidops};
  constexpr Species SCREENS[] = {Species::Meowstic, Species::Grimmsnarl, Species::NinetalesAlola, Species::Abomasnow};
  constexpr Species SUN[] = {Species::Ninetales, Species::Torkoal, Species::Groudon, Species::Koraidon};
  constexpr Species BLISSEY[] = {Species::Blissey}, CHANSEY[] = {Species::Chansey};
  constexpr Species ILLUMISE[] = {Species::Illumise}, VOLBEAT[] = {Species::Volbeat};
  constexpr Species TOXICROAK[] = {Species::Toxicroak};
  const auto any = [&](std::span<const Species> list) {
    for (const Species member : team) {
      for (const Species each : list) {
        if (each == member) return true;
      }
    }
    return false;
  };
  const auto in = [&](std::span<const Species> list) {
    for (const Species each : list) {
      if (each == s) return true;
    }
    return false;
  };
  const std::span<const Species> pairs[][2] = {
    {BLISSEY, CHANSEY}, {ILLUMISE, VOLBEAT}, {WEB, WEB}, {SCREENS, SCREENS}, {TOXICROAK, SUN},
  };
  for (const auto& pair : pairs) {
    if (in(pair[1]) && any(pair[0])) return false;
    if (in(pair[0]) && any(pair[1])) return false;
  }
  return true;
}

} // namespace detail

// A team and each set's role, which Showdown keeps on the set though a
// battle does not read it.
struct RandomTeam {
  Team team;
  std::array<Role, TEAM_SIZE> roles{};
};

// Levels other than the ones sets.json gives: `moved[i]` is added to the
// level of the Pokémon at place i of the team, kept within 1 to 100. Showdown
// moves a species' level a little whenever it rebalances the format, so a
// team made this way is one a later sets.json could give.
using LevelMoves = std::array<int8_t, TEAM_SIZE>;

// RandomTeams.randomTeam: six Pokémon, of no more than two of a type, three
// weak to a type and one doubly weak, one at level 100, and one of a base
// species. Throws Failure where Showdown throws.
//
// With levels moved, the team is the one made without, but for each moved
// Pokémon's level and the HP EVs randomSet tunes to it: nothing is drawn by a
// level, and the rule of one at level 100 is held to the levels of sets.json.
constexpr RandomTeam random_team(PRNG& prng, const LevelMoves& moved = {}) {
  using namespace detail;
  // The type a Monotype team would be of is drawn for every team.
  prng.random(18);

  std::array<uint16_t, std::size(POOL)> pool{};
  int pool_size = int(std::size(POOL));
  for (size_t i = 0; i < std::size(POOL); i++) pool[i] = POOL[i];
  std::array<bool, std::size(BASES)> base_used{};
  std::array<int, TYPES> type_count{};
  std::array<int, TYPES> weak, doubly_weak;
  weak.fill(-1), doubly_weak.fill(-1);
  int weak_to_freeze_dry = -1;
  int max_level = 0;
  Details details;

  // The team in its order, a lead put in front.
  List<Species, TEAM_SIZE> members; // each one's species of sets.json
  std::array<Made, TEAM_SIZE> made{};
  int size = 0;
  int leads_remaining = 1;

  while (pool_size && size < TEAM_SIZE) {
    // sampleNoReplace of the base species, then one of its species.
    const uint32_t at = prng.random(uint32_t(pool_size));
    const BaseSpecies& base = BASES[pool[at]];
    const uint16_t base_index = pool[at];
    pool[at] = pool[size_t(pool_size - 1)];
    pool_size--;
    const SpeciesSets& entry = SPECIES_SETS[BASE_MEMBERS[base.first + prng.random(base.n)]];
    const Species species = entry.species;
    const SpeciesData& dex = data(species);

    // Species Clause.
    if (base_used[base_index]) continue;
    // Ogerpon and Terapagos count as Tera Blast users.
    if ((species == Species::Ogerpon || species == Species::OgerponHearthflame || species == Species::Terapagos) && details.tera_blast) continue;
    // An Illusion is not in the last place.
    if (dex.base_species == Species::Zoroark && size >= TEAM_SIZE - 1) continue;

    const int ice = effectiveness(Type::Ice, species);
    const bool weak_to_freeze_dry_ = ice > 0 || (ice > -2 && (dex.types[0] == Type::Water || dex.types[1] == Type::Water));

    // No more than two of a type.
    bool skip = false;
    for (const Type type : dex.types) {
      if (type != Type::None && type_count[uint8_t(type)] >= 2) skip = true;
    }
    if (skip) continue;
    // No more than three weak to a type, nor more than one doubly weak.
    for (int t = 1; t < TYPES && !skip; t++) {
      const Type type = Type(t);
      if (type == Type::Unknown) continue;
      const int e = effectiveness(type, species);
      if (e > 0) {
        started(weak[size_t(t)]);
        if (weak[size_t(t)] >= 3) skip = true;
      }
      if (!skip && e > 1) {
        started(doubly_weak[size_t(t)]);
        if (doubly_weak[size_t(t)] >= 1) skip = true;
      }
    }
    if (skip) continue;
    // Dry Skin and Fluffy count as a weakness to Fire.
    int& fire = weak[uint8_t(Type::Fire)];
    bool dry = false;
    for (const Ability a : dex.abilities) dry |= a == Ability::DrySkin || a == Ability::Fluffy;
    if (effectiveness(Type::Fire, species) == 0 && dry) {
      started(fire);
      if (fire >= 3) continue;
    }
    // No more than four weak to Freeze-Dry.
    if (weak_to_freeze_dry_) {
      started(weak_to_freeze_dry);
      if (weak_to_freeze_dry >= 4) continue;
    }
    // One at level 100.
    if (entry.level == 100 && max_level >= 1) continue;
    if (!compatible(species, members)) continue;

    Made set;
    if (leads_remaining) {
      if (among(NO_LEAD_POKEMON, species)) {
        if (size + leads_remaining == TEAM_SIZE) continue;
        set = random_set(prng, entry, details, false);
        made[size_t(size++)] = set;
        members.push(species);
      } else {
        set = random_set(prng, entry, details, true);
        for (int i = size; i > 0; i--) made[size_t(i)] = made[size_t(i - 1)];
        made[0] = set;
        size++;
        members.push(species);
        leads_remaining--;
      }
    } else {
      set = random_set(prng, entry, details, false);
      made[size_t(size++)] = set;
      members.push(species);
    }

    // The last one's details are not kept.
    if (size == TEAM_SIZE) break;

    base_used[base_index] = true;
    for (const Type type : dex.types) {
      if (type != Type::None) type_count[uint8_t(type)]++;
    }
    for (int t = 1; t < TYPES; t++) {
      if (Type(t) == Type::Unknown) continue;
      const int e = effectiveness(Type(t), species);
      if (e > 0) counted(weak[size_t(t)]);
      if (e > 1) counted(doubly_weak[size_t(t)]);
    }
    const Ability ability = set.set.ability;
    if ((ability == Ability::DrySkin || ability == Ability::Fluffy) && effectiveness(Type::Fire, species) == 0) counted(fire);
    if (weak_to_freeze_dry_) counted(weak_to_freeze_dry);
    if (entry.level == 100) max_level++;

    // What the team now has.
    const MoveList& moves = set.moves;
    if (ability == Ability::Drizzle || moves.has(Move::RainDance)) details.rain = true;
    if (ability == Ability::Drought || ability == Ability::OrichalcumPulse || moves.has(Move::SunnyDay)) details.sun = true;
    if (ability == Ability::SandStream) details.sand = true;
    if (ability == Ability::SnowWarning || moves.has(Move::Snowscape) || moves.has(Move::ChillyReception)) details.snow = true;
    if (moves.has(Move::HealBell)) details.status_cure = true;
    if (moves.has(Move::Spikes) || moves.has(Move::CeaselessEdge)) details.spikes++;
    if (moves.has(Move::ToxicSpikes) || ability == Ability::ToxicDebris) details.toxic_spikes = true;
    if (moves.has(Move::StealthRock) || moves.has(Move::StoneAxe)) details.stealth_rock = true;
    if (moves.has(Move::StickyWeb)) details.sticky_web = true;
    if (moves.has(Move::Defog)) details.defog = true;
    if (moves.has(Move::RapidSpin) || moves.has(Move::MortalSpin)) details.rapid_spin = true;
    if (moves.has(Move::AuroraVeil) || (moves.has(Move::Reflect) && moves.has(Move::LightScreen))) details.screens = true;
    if (set.role == Role::TeraBlastUser || species == Species::Ogerpon || species == Species::OgerponHearthflame ||
        species == Species::Terapagos) {
      details.tera_blast = true;
    }
  }
  if (size < TEAM_SIZE) throw Failure("Could not build a random team");

  RandomTeam out;
  out.team.size = TEAM_SIZE;
  for (int i = 0; i < TEAM_SIZE; i++) {
    const Made& one = made[size_t(i)];
    Set& set = out.team.sets[size_t(i)] = one.set;
    out.roles[size_t(i)] = one.role;
    // The HP EVs are tuned here again for every Pokémon, moved or not: one
    // not moved gets the EVs it had, which holds what is read here of a set
    // to Showdown's teams wherever those are (tests/random_teams_test.cpp).
    const int level = std::clamp(int(set.level) + moved[size_t(i)], 1, 100);
    set.level = uint8_t(level);
    set.evs[size_t(Stat::Hp)] = hp_evs(one.species, level, one.moves, set.item, set.ability);
  }
  return out;
}

} // namespace sv::random_battle
