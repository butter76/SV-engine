// Handlers of the moves, and the conditions they carry (data/moves.ts), from `magneticflux` to `reversal`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect.secondaries` of an event's effect: the move in use's, or the
// move's own when the effect is a move by name; nothing else has any.
inline bool effect_has_secondaries(Ctx& c, Effect e) {
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move->n_secondaries > 0;
  return data(e.move()).n_secondaries > 0;
}

// What a protecting volatile does to the user of the move it blocked: a
// move it was locked into for one more turn (Outrage) is over.
inline void protect_ends_locked_move(Ctx& c, Ref source) {
  if (const EffectState* lockedmove = volatile_state(c.b, source, Condition::Lockedmove)) {
    if (lockedmove->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
}

// --- magneticflux ---
SV_HANDLER(Move, MagneticFlux, onHitSide) {
  // side.allies(): in singles the side's active Pokémon, if it has HP.
  const Ref ally = ally_with_hp(c.b, t.side);
  ActiveMove& move = *c.event.move;
  if (!ally || !has_ability(c, ally, {Ability::Plus, Ability::Minus}) ||
      !(!has_volatile(c.b, ally, Condition::MaxGuard) || SV_EVENT(c, "TryHit", on(ally), source, move).truthy())) {
    return relay::no;
  }
  bool did_something = false;
  did_something = boost(c, sparse({{DEF, 1}, {SPD, 1}}), ally, source, move, false, true).truthy() || did_something;
  return relay::boolean(did_something);
}

// --- magnetrise ---
SV_HANDLER(Move, MagnetRise, onTry) {
  // onTry(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const Ref target = source;
  if (has_volatile(c.b, target, Condition::SmackDown) || has_volatile(c.b, target, Condition::Ingrain)) return relay::no;
  if (pseudo_weather_state(c.b, effect(Condition::Gravity))) {
    add(c, {part::text("cant"), part::pokemon(c.b, user), part::text("move: Gravity"), part::move(c.event.move->id)});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MagnetRise, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Magnet Rise")});
  return relay::undefined;
}
SV_HANDLER(Condition, MagnetRise, onImmunity) {
  // The Immunity event is run for statuses and the like, never for a type
  // of move, so this is never true.
  if (value.type() == Type::Ground) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, MagnetRise, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Magnet Rise")});
  return relay::undefined;
}

// --- maxguard: a volatile of Dynamax, which nothing in Gen 9 gives ---
SV_HANDLER(Condition, MaxGuard, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Max Guard")});
  return relay::undefined;
}
SV_HANDLER(Condition, MaxGuard, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  static constexpr std::string_view BYPASSES[] = {
      "acupressure", "afteryou",   "allyswitch",    "aromatherapy", "aromaticmist", "coaching",  "confide",
      "copycat",     "curse",      "decorate",      "doomdesire",   "feint",        "futuresight", "gmaxoneblow",
      "gmaxrapidflow", "healbell", "holdhands",     "howl",         "junglehealing", "lifedew",  "meanlook",
      "perishsong",  "playnice",   "powertrick",    "roar",         "roleplay",     "tearfullook"};
  for (const std::string_view id : BYPASSES) {
    if (id_of(move.id) == id) return relay::undefined;
  }
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Max Guard")});
  }
  protect_ends_locked_move(c, source);
  return relay::not_fail;
}

// --- meanlook ---
SV_HANDLER(Move, MeanLook, onHit) { return add_volatile(c, t.pokemon, Condition::Trapped, source, *c.event.move, Condition::Trapper); }

// --- metalburst ---
SV_HANDLER(Move, MetalBurst, damageCallback) {
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (last_damaged_by) {
    const double dmg = last_damaged_by->damage * 1.5;
    return relay::number(dmg ? dmg : 1);
  }
  return relay::number(0);
}
SV_HANDLER(Move, MetalBurst, onTry) {
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (!last_damaged_by || !last_damaged_by->this_turn) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, MetalBurst, onModifyTarget) {
  // onModifyTarget(targetRelayVar, source, target, move): the new target is
  // returned, as the relay variable cannot be changed in place.
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (last_damaged_by) return relay::pokemon(active_of(c.b, last_damaged_by->slot));
  return relay::undefined;
}

// --- meteorbeam ---
SV_HANDLER(Move, MeteorBeam, onTryMove) {
  // onTryMove(attacker, defender, move)
  const Ref attacker = t.pokemon;
  const Ref defender = source;
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  add(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  boost(c, sparse({{SPA, 1}}), attacker, attacker, move);
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}

// --- metronome ---
// The moves Metronome can call: every move that is standard in Gen 9 or
// marked Unobtainable and has the `metronome` flag, by number. The tables
// leave out what Showdown marks nonstandard, the four Unobtainable moves
// among them; each still has its place in the list, so that the draw and
// every other move's place are Showdown's, and is Move::None here.
struct MetronomeMoves {
  std::array<Move, MOVES + 4> list{};
  int n = 0;
};
inline constexpr MetronomeMoves METRONOME_MOVES = [] {
  struct Entry {
    uint16_t num;
    Move move;
  };
  std::array<Entry, MOVES + 4> all{};
  int n = 0;
  for (int i = 1; i < MOVES; i++) {
    if (has_flag(Move(i), MoveFlag::Metronome)) all[size_t(n++)] = {MOVE_DATA[i].num, Move(i)};
  }
  // Cut, Hold Back, Burn Up and Corrosive Gas.
  for (const uint16_t num : {15, 610, 682, 810}) all[size_t(n++)] = {num, Move::None};
  std::sort(all.begin(), all.begin() + n, [](const Entry& a, const Entry& b) { return a.num < b.num; });
  MetronomeMoves out;
  for (int i = 0; i < n; i++) out.list[size_t(i)] = all[size_t(i)].move;
  out.n = n;
  return out;
}();
static_assert(METRONOME_MOVES.n == 581);
SV_HANDLER(Move, Metronome, onHit) {
  const Move random_move = METRONOME_MOVES.list[random(c, uint32_t(METRONOME_MOVES.n))];
  if (random_move == Move::None) unported("Metronome calling a move Gen 9 marks Unobtainable (Cut, Hold Back, Burn Up, Corrosive Gas)");
  use_move(c, random_move, t.pokemon);
  return relay::undefined;
}

// --- mimic ---
SV_HANDLER(Move, Mimic, onHit) {
  const Ref target = t.pokemon;
  Pokemon& user = mon(c, source);
  const Move move = mon(c, target).last_move;
  if (user.transformed || move == Move::None || has_flag(move, MoveFlag::Failmimic) || has_move(c.b, source, move)) return relay::no;
  // Gen 9 has no Z or Max move to refuse.
  int mimic_index = -1;
  for (int i = 0; i < user.moves && mimic_index < 0; i++) {
    if (user.move_slots[size_t(i)].id == Move::Mimic) mimic_index = i;
  }
  if (mimic_index < 0) return relay::no;
  MoveSlot& slot = user.move_slots[size_t(mimic_index)];
  // The slot Mimic covers is kept aside, to come back when the user leaves.
  if (!slot.is_virtual) user.base_move_slots[size_t(mimic_index)] = slot;
  const uint8_t pp = data(move).pp;
  slot = {.id = move, .pp = pp, .maxpp = pp, .target = mon(c, target).last_move_target, .is_virtual = true};
  add(c, {part::text("-start"), part::pokemon(c.b, source), part::text("Mimic"), part::move(move)});
  return relay::undefined;
}

// --- minimize ---
SV_HANDLER(Condition, Minimize, onRestart) { return relay::null; }
SV_HANDLER(Condition, Minimize, onSourceModifyDamage) {
  if (c.event.move->has_flag(MoveFlag::Minimize)) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Condition, Minimize, onAccuracy) {
  if (c.event.move->has_flag(MoveFlag::Minimize)) return relay::yes;
  return value;
}

// --- mirrorcoat ---
SV_HANDLER(Move, MirrorCoat, damageCallback) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::MirrorCoat);
  if (!state) return relay::number(0);
  return relay::number(state->damage ? state->damage : 1);
}
SV_HANDLER(Move, MirrorCoat, beforeTurnCallback) {
  add_volatile(c, t.pokemon, Condition::MirrorCoat);
  return relay::undefined;
}
SV_HANDLER(Move, MirrorCoat, onTry) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::MirrorCoat);
  if (!state) return relay::no;
  if (state->slot < 0) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, MirrorCoat, onStart) {
  c.effect_state->slot = -1;
  c.effect_state->damage = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, MirrorCoat, onRedirectTarget) {
  // onRedirectTarget(target, source, source2, move): the relay variable is
  // the target, and the event's target the user. Singles never redirects.
  if (c.event.move->id != Move::MirrorCoat) return relay::undefined;
  if (t.pokemon != holder(c) || c.effect_state->slot < 0) return relay::undefined;
  return relay::pokemon(active_of(c.b, c.effect_state->slot));
}
SV_HANDLER(Condition, MirrorCoat, onDamagingHit) {
  // getCategory(move) of a move in use is that move's category.
  if (!is_ally(source, t.pokemon) && c.event.move->category == Category::Special) {
    c.effect_state->slot = int8_t(source.side);
    c.effect_state->damage = int32_t(2 * value.number);
  }
  return relay::undefined;
}

// --- mist ---
SV_HANDLER(Condition, Mist, onTryBoost) {
  const Ref target = t.pokemon;
  if (source_effect.is_move() && c.event.move && c.event.move->infiltrates && !is_ally(target, source)) return relay::undefined;
  if (source && target != source) {
    bool show_msg = false;
    SparseBoosts b = value.boosts();
    for (int i = 0; i < BOOST_STATS; i++) {
      if (b.has(i) && b.get(i) < 0) {
        b.remove(i);
        show_msg = true;
      }
    }
    if (show_msg && !effect_has_secondaries(c, source_effect)) {
      add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Mist")});
    }
    return relay::boosts(b);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Mist, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Mist")});
  return relay::undefined;
}
SV_HANDLER(Condition, Mist, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("Mist")});
  return relay::undefined;
}

// --- mistyexplosion ---
SV_HANDLER(Move, MistyExplosion, onBasePower) {
  // onBasePower(basePower, source): the event's target is the user.
  if (is_terrain(c, Condition::MistyTerrain) && is_grounded(c, t.pokemon) > 0) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- mistyterrain ---
SV_HANDLER(Condition, MistyTerrain, durationCallback) {
  // durationCallback(source, effect): setTerrain gives the source first.
  if (t.pokemon && has_item(c, t.pokemon, Item::TerrainExtender)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, MistyTerrain, onSetStatus) {
  const Ref target = t.pokemon;
  if (is_grounded(c, target) <= 0 || is_semi_invulnerable(c, target)) return relay::undefined;
  if (source_effect && (status_of(SourceEffect(c.event.move ? SourceEffect(c.event.move) : SourceEffect(source_effect))) != Condition::None ||
                        id_of(source_effect) == "yawn")) {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Misty Terrain")});
  }
  return relay::no;
}
SV_HANDLER(Condition, MistyTerrain, onTryAddVolatile) {
  const Ref target = t.pokemon;
  if (is_grounded(c, target) <= 0 || is_semi_invulnerable(c, target)) return relay::undefined;
  if (value.effect().is(Condition::Confusion)) {
    if (source_effect.is_move() && !effect_has_secondaries(c, source_effect)) {
      add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Misty Terrain")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MistyTerrain, onBasePower) {
  // onBasePower(basePower, attacker, defender, move)
  const Ref defender = source;
  if (c.event.move->type == Type::Dragon && is_grounded(c, defender) > 0 && !is_semi_invulnerable(c, defender)) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Condition, MistyTerrain, onFieldStart) {
  if (source_effect.is_ability()) {
    add(c, {part::text("-fieldstart"), part::text("move: Misty Terrain"), part::from(source_effect), part::of(c.b, source)});
  } else {
    add(c, {part::text("-fieldstart"), part::text("move: Misty Terrain")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MistyTerrain, onFieldEnd) {
  add(c, {part::text("-fieldend"), part::text("Misty Terrain")});
  return relay::undefined;
}

// --- moonlight, morningsun ---
inline Relay heal_by_weather(Ctx& c, Ref pokemon) {
  double factor = 0.5;
  switch (effective_weather(c, pokemon)) {
  case Condition::Sunnyday:
  case Condition::Desolateland: factor = 0.667; break;
  case Condition::Raindance:
  case Condition::Primordialsea:
  case Condition::Sandstorm:
  case Condition::Hail:
  case Condition::Snowscape: factor = 0.25; break;
  default: break;
  }
  const bool success = heal(c, modify(mon(c, pokemon).maxhp, factor)).truthy();
  if (!success) {
    add(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("heal")});
    return relay::not_fail;
  }
  return relay::yes;
}
SV_HANDLER(Move, Moonlight, onHit) { return heal_by_weather(c, t.pokemon); }
SV_HANDLER(Move, MorningSun, onHit) { return heal_by_weather(c, t.pokemon); }

// --- mortalspin, rapidspin ---
// onAfterHit(target, pokemon, move) and onAfterSubDamage(damage, target,
// pokemon, move): the user is the event's source. After a substitute took
// the hit, each step also asks that the user has HP.
inline void spin_away(Ctx& c, Ref pokemon, const ActiveMove& move, bool needs_hp, std::string_view from) {
  if (move.has_sheer_force) return;
  Pokemon& p = mon(c, pokemon);
  if ((!needs_hp || p.hp) && remove_volatile(c, pokemon, Condition::LeechSeed)) {
    add(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text("Leech Seed"), part::text(from), part::of(c.b, pokemon)});
  }
  // G-Max Steelsurge is not in Gen 9.
  for (const Condition condition : {Condition::Spikes, Condition::ToxicSpikes, Condition::StealthRock, Condition::StickyWeb}) {
    if ((!needs_hp || p.hp) && remove_side_condition(c, pokemon.side, condition)) {
      add(c, {part::text("-sideend"), part::side_name(pokemon.side), part::name(effect(condition)), part::text(from), part::of(c.b, pokemon)});
    }
  }
  if ((!needs_hp || p.hp) && has_volatile(c.b, pokemon, Condition::Partiallytrapped)) {
    remove_volatile(c, pokemon, Condition::Partiallytrapped);
  }
}
SV_HANDLER(Move, MortalSpin, onAfterHit) {
  spin_away(c, source, *c.event.move, false, "[from] move: Mortal Spin");
  return relay::undefined;
}
SV_HANDLER(Move, MortalSpin, onAfterSubDamage) {
  spin_away(c, source, *c.event.move, true, "[from] move: Mortal Spin");
  return relay::undefined;
}
SV_HANDLER(Move, RapidSpin, onAfterHit) {
  spin_away(c, source, *c.event.move, false, "[from] move: Rapid Spin");
  return relay::undefined;
}
SV_HANDLER(Move, RapidSpin, onAfterSubDamage) {
  spin_away(c, source, *c.event.move, true, "[from] move: Rapid Spin");
  return relay::undefined;
}

// --- nightmare: the volatile of a move Gen 9 lacks ---
SV_HANDLER(Condition, Nightmare, onStart) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status != Condition::Slp && !has_ability(c, pokemon, Ability::Comatose)) return relay::no;
  add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Nightmare")});
  return relay::undefined;
}
SV_HANDLER(Condition, Nightmare, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 4);
  return relay::undefined;
}

// --- noretreat ---
SV_HANDLER(Move, NoRetreat, onTry) {
  if (has_volatile(c.b, t.pokemon, Condition::NoRetreat)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, NoRetreat, onStart) {
  const Ref pokemon = t.pokemon;
  if (!add_volatile(c, pokemon, Condition::Trapped).truthy()) return relay::no;
  add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("move: No Retreat")});
  return relay::undefined;
}

// --- obstruct: the volatile of a move Gen 9 lacks ---
SV_HANDLER(Condition, Obstruct, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, Obstruct, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (check_move_bypasses_protect(c, move, source, target, false)) return relay::undefined;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  protect_ends_locked_move(c, source);
  if (check_move_makes_contact(c, move, source, target)) {
    // this.boost({def: -2}, source, target, this.dex.getActiveMove("Obstruct")):
    // the effect is a move the tables do not have.
    unported("Obstruct lowering Defense: the move is not in Gen 9");
  }
  return relay::not_fail;
}
SV_HANDLER(Condition, Obstruct, onHit) {
  // Only a Z or Max move gets through to lower Defense here.
  return relay::undefined;
}

} // namespace sv
