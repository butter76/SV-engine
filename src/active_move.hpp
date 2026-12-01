// Showdown's ActiveMove: a move in use, as a copy of its data that its use
// may change. One is made for each use of a move (useMove) and lives while
// that use runs; a handler reaches it as the event's move.

#pragma once

#include "battle.hpp"

namespace sv {

// A value that Showdown leaves undefined, or sets false or true.
enum class Tri : uint8_t { Undefined, False, True };

// Pokemon.getMoveHitData: what a move's hit on one target found.
struct MoveHitData {
  bool crit = false;
  int8_t type_mod = 0;
  bool bypass_protect = false;
  bool z_broke_protect = false;
};

enum class MultihitType : uint8_t { None, ParentalBond };

struct Ctx;
struct Relay;
struct Subject;

struct ActiveMove {
  Move id = Move::None;
  Type type = Type::None;
  Category category = Category::Status;
  int32_t base_power = 0;
  int32_t accuracy = 0; // 0: Showdown's `true`
  int8_t priority = 0;
  Target target = Target::Normal;
  int8_t crit_ratio = 0;
  uint64_t flags = 0;
  // What the move itself does on hitting (its boosts, status, volatileStatus
  // and so on), its secondaries and its `self`.
  HitEffect hit;
  std::array<HitEffect, MAX_SECONDARIES> secondaries{};
  uint8_t n_secondaries = 0;
  // `move.secondaries = []`: a list with nothing in it, which JavaScript
  // still takes for secondaries where it asks `if (move.secondaries)`. Fling
  // leaves one when the item flung gives nothing.
  bool empty_secondaries = false;
  constexpr bool has_secondaries() const { return n_secondaries > 0 || empty_secondaries; }
  HitEffect self;
  SparseBoosts self_boost;
  int32_t damage = 0; // a fixed amount
  bool damage_level = false;
  Fraction drain, recoil;
  std::array<uint8_t, 2> multihit{}; // least and most hits, or {0, 0}
  MultihitType multihit_type = MultihitType::None;
  SelfDestruct selfdestruct = SelfDestruct::None;
  SelfSwitch self_switch = SelfSwitch::None;
  Ohko ohko = Ohko::None;
  bool multiaccuracy = false, force_switch = false;
  // ignoreImmunity: true, or the types it is true of.
  bool ignore_immunity = false;
  uint32_t ignore_immunity_types = 0;
  bool sleep_usable = false, stalling_move = false, calls_move = false, has_crash_damage = false;
  bool ignore_accuracy = false, ignore_evasion = false, ignore_defensive = false, ignore_offensive = false;
  bool ignore_negative_offensive = false, ignore_positive_defensive = false;
  bool ignore_ability = false, infiltrates = false, always_hit = false;
  bool breaks_protect = false, steals_boosts = false, force_stab = false, thaws_target = false;
  bool tracks_target = false, spread_hit = false;
  bool struggle_recoil = false, mind_blown_recoil = false, chloroblast_recoil = false;
  Tri will_crit = Tri::Undefined;
  Tri smart_target = Tri::Undefined;
  Stat override_offensive_stat = Stat::Hp, override_defensive_stat = Stat::Hp; // Hp: none
  bool override_offensive_target = false;
  // The handlers of its own it has lost: `delete move.onHit`.
  bool no_on_hit = false;
  // A move Showdown made up from a few fields (a Future Sight landing): it
  // has the id of a real move and none of that move's handlers.
  bool detached = false;

  // What its use sets.
  Effect source_effect; // what the move was used from: a move that called it, an ability, `lockedmove`
  bool has_bounced = false, is_external = false, self_dropped = false, prankster_boosted = false;
  bool has_sheer_force = false, stellar_boosted = false, last_hit = false;
  uint8_t hit_number = 0; // move.hit: which hit of a multi-hit move this is, from 1
  int32_t total_damage = 0;
  std::array<MoveHitData, 2> hit_data{}; // by the target's side
  Ref hit_target;                        // move.hitTargets, of which singles has one at most
  bool has_hit_targets = false;
  // Kept on the move by handlers.
  Effect type_changer_boosted;                    // Pixilate and its kind
  Ref aura_booster;                               // Fairy Aura, Dark Aura
  bool has_aura_break = false;
  Ref ruined_atk, ruined_def, ruined_spa, ruined_spd; // the Ruin abilities
  std::array<uint8_t, TEAM_SIZE> allies{};        // Beat Up: the Pokémon that still have a hit to give
  uint8_t n_allies = 0;
  // `move.onHit = ...`: an onHit a handler gave the move in place of its own
  // (Fling), called as the move's own is; and the item Fling threw.
  Relay (*on_hit)(Ctx&, Relay, Subject, Ref, Effect) = nullptr;
  Item flung = Item::None;

  constexpr bool has_flag(MoveFlag f) const { return flags & flag(f); }
  constexpr bool ignores_immunity_to(Type t) const { return ignore_immunity || (ignore_immunity_types >> uint8_t(t) & 1); }
  MoveHitData& hit_data_of(Ref target) { return hit_data[target.side]; }
  // The effect whose handlers are the move's own.
  constexpr Effect own() const { return detached ? Effect{} : effect(id); }
};

// Dex.getActiveMove: a fresh copy of a move's data.
[[gnu::always_inline]] constexpr ActiveMove get_active_move(Move id) {
  const MoveData& d = data(id);
  ActiveMove m;
  m.id = id, m.type = d.type, m.category = d.category, m.base_power = d.base_power, m.accuracy = d.accuracy;
  m.priority = d.priority, m.target = d.target, m.crit_ratio = int8_t(d.crit_ratio), m.flags = d.flags;
  m.hit = d.hit;
  for (int i = 0; i < d.n_secondaries; i++) m.secondaries[size_t(i)] = d.secondaries[size_t(i)];
  m.n_secondaries = d.n_secondaries;
  m.self = d.self, m.self_boost = d.self_boost;
  m.damage = d.damage, m.damage_level = d.damage_level, m.drain = d.drain, m.recoil = d.recoil, m.multihit = d.multihit;
  m.selfdestruct = d.selfdestruct, m.self_switch = d.self_switch, m.ohko = d.ohko;
  m.multiaccuracy = d.multiaccuracy, m.force_switch = d.force_switch, m.ignore_immunity = d.ignore_immunity;
  m.sleep_usable = d.sleep_usable, m.stalling_move = d.stalling_move, m.calls_move = d.calls_move;
  m.has_crash_damage = d.has_crash_damage, m.ignore_evasion = d.ignore_evasion, m.ignore_defensive = d.ignore_defensive;
  m.ignore_ability = d.ignore_ability, m.breaks_protect = d.breaks_protect, m.thaws_target = d.thaws_target;
  m.tracks_target = d.tracks_target, m.struggle_recoil = d.struggle_recoil, m.mind_blown_recoil = d.mind_blown_recoil;
  m.chloroblast_recoil = d.chloroblast_recoil;
  m.will_crit = d.will_crit ? Tri::True : Tri::Undefined;
  m.smart_target = d.smart_target ? Tri::True : Tri::Undefined;
  m.override_offensive_stat = d.override_offensive_stat, m.override_defensive_stat = d.override_defensive_stat;
  m.override_offensive_target = d.override_offensive_target;
  return m;
}

} // namespace sv
