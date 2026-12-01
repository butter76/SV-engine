// Handlers of the moves, and the conditions they carry (data/moves.ts), from `revivalblessing` to `substitute`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

namespace m5 {
// The first turn of a move that charges (Shadow Force, Sky Attack): the
// whole of its onTryMove(attacker, defender, move).
inline Relay charge(Ctx& c, Ref attacker, Ref defender) {
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}
// Solar Beam's and Solar Blade's, which strong sun lets through at once.
inline Relay solar_charge(Ctx& c, Ref attacker, Ref defender) {
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  const Condition weather = effective_weather(c, attacker);
  if (weather == Condition::Sunnyday || weather == Condition::Desolateland) {
    attr_last_move(c, "[still]");
    SV_ADD_MOVE(c, {part::text("-anim"), part::pokemon(c.b, attacker), part::move(move.id), part::pokemon(c.b, defender)});
    return relay::undefined;
  }
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}
inline Relay solar_power(Ctx& c, Ref pokemon) {
  switch (effective_weather(c, pokemon)) {
  case Condition::Raindance:
  case Condition::Primordialsea:
  case Condition::Sandstorm:
  case Condition::Hail:
  case Condition::Snowscape: chain_modify(c, 0.5); break;
  default: break;
  }
  return relay::undefined;
}
// onPrepareHit of the moves that protect: `!!this.queue.willAct() &&
// this.runEvent('StallMove', pokemon)`.
inline Relay stall_prepare(Ctx& c, Ref pokemon) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(pokemon));
}
// What Silk Trap's and Spiky Shield's onTryHit(target, source, move) share,
// up to what a move that makes contact meets. False: the move goes through.
inline bool protect_blocks(Ctx& c, Ref target, Ref source, ActiveMove& move, bool block_status) {
  if (check_move_bypasses_protect(c, move, source, target, block_status)) return false;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  if (const EffectState* locked = volatile_state(c.b, source, Condition::Lockedmove)) {
    // Outrage counter is reset.
    if (locked->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
  return true;
}
} // namespace m5

// --- revivalblessing ---
SV_HANDLER(Move, RevivalBlessing, onTryHit) {
  // onTryHit(source): the move targets its user.
  const Side& side = c.b.sides[t.pokemon.side];
  for (int i = 0; i < side.size; i++) {
    if (side.pokemon[size_t(i)].fainted) return relay::undefined;
  }
  return relay::no;
}

// --- risingvoltage ---
SV_HANDLER(Move, RisingVoltage, basePowerCallback) {
  // basePowerCallback(source, target, move)
  const ActiveMove& move = *c.event.move;
  if (is_terrain(c, Condition::ElectricTerrain) && is_grounded(c, source) == 1) {
    if (!is_ally(t.pokemon, source)) hint(c, "Rising Voltage's BP doubled on grounded target.");
    return relay::number(move.base_power * 2);
  }
  return relay::number(move.base_power);
}

// --- roleplay ---
SV_HANDLER(Move, RolePlay, onTryHit) {
  // onTryHit(target, source)
  const Pokemon& target = mon(c, t.pokemon);
  const Pokemon& user = mon(c, source);
  if (target.ability == user.ability) return relay::no;
  if (has_flag(target.ability, AbilityFlag::Failroleplay) || has_flag(user.ability, AbilityFlag::Cantsuppress)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, RolePlay, onHit) {
  const Relay old_ability = set_ability(c, source, mon(c, t.pokemon).ability, t.pokemon);
  if (!old_ability.truthy()) return old_ability;
  return relay::undefined;
}

// --- rollout ---
SV_HANDLER(Move, Rollout, basePowerCallback) {
  const Ref pokemon = t.pokemon;
  double bp = c.event.move->base_power;
  EffectState* rollout = volatile_state(c.b, pokemon, Condition::Rollout);
  if (rollout && rollout->hit_count) bp *= double(1 << rollout->contact_hit_count);
  if (rollout && mon(c, pokemon).status != Condition::Slp) {
    rollout->hit_count++;
    rollout->contact_hit_count++;
    if (rollout->hit_count < 5) rollout->duration = 2;
  }
  if (has_volatile(c.b, pokemon, Condition::DefenseCurl)) bp *= 2;
  return relay::number(bp);
}
SV_HANDLER(Move, Rollout, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  const Ref pokemon = t.pokemon;
  if (has_volatile(c.b, pokemon, Condition::Rollout) || mon(c, pokemon).status == Condition::Slp || !source) return relay::undefined;
  add_volatile(c, pokemon, Condition::Rollout);
  if (c.event.move->source_effect) mon(c, pokemon).last_move_target_loc = int8_t(get_loc_of(pokemon, source));
  return relay::undefined;
}
SV_HANDLER(Move, Rollout, onAfterMove) {
  // onAfterMove(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const EffectState* rollout = volatile_state(c.b, user, Condition::Rollout);
  if (rollout && rollout->hit_count == 5 && rollout->contact_hit_count < 5) {
    const int32_t contact_hit_count = rollout->contact_hit_count;
    add_volatile(c, user, Condition::Rolloutstorage);
    if (EffectState* storage = volatile_state(c.b, user, Condition::Rolloutstorage)) storage->contact_hit_count = contact_hit_count;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Rollout, onLockMove) { return relay::move(Move::Rollout); }
SV_HANDLER(Condition, Rollout, onStart) {
  c.effect_state->hit_count = 0;
  c.effect_state->contact_hit_count = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, Rollout, onResidual) {
  if (mon(c, t.pokemon).last_move == Move::Struggle) delete_volatile(c, t.pokemon, Condition::Rollout);
  return relay::undefined;
}

// --- roost ---
SV_HANDLER(Condition, Roost, onStart) {
  const Ref target = t.pokemon;
  if (mon(c, target).terastallized != Type::None) {
    if (has_type(c, target, Type::Flying)) {
      SV_ADD(c, {part::text("-hint"), part::text("If a Terastallized Pokemon uses Roost, it remains Flying-type.")});
    }
    return relay::no;
  }
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, target), part::text("move: Roost")});
  return relay::undefined;
}
SV_HANDLER(Condition, Roost, onType) {
  const TypeList types = value.types();
  c.effect_state->type_was = types;
  TypeList kept;
  for (int i = 0; i < types.n; i++) {
    if (types.list[size_t(i)] != Type::Flying) kept.push(types.list[size_t(i)]);
  }
  return relay::types(kept);
}

// --- round ---
SV_HANDLER(Move, Round, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  if (move.source_effect && id_of(move.source_effect) == "round") return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}
SV_HANDLER(Move, Round, onTry) {
  // onTry(source, target, move)
  Queue& queue = c.b.queue;
  for (int i = 0; i < queue.size; i++) {
    Action& action = queue.list[size_t(i)];
    if (!action.pokemon || action.move == Move::None) continue;
    if (action.move == Move::Round) {
      prioritize_action(c, &action, effect(c.event.move->id));
      return relay::undefined;
    }
  }
  return relay::undefined;
}

// --- ruination ---
SV_HANDLER(Move, Ruination, damageCallback) {
  // damageCallback(pokemon, target). getUndynamaxedHP: the HP, with no Dynamax.
  return relay::number(clamp_min(std::floor(double(mon(c, source).hp) / 2), 1));
}

// --- safeguard ---
SV_HANDLER(Condition, Safeguard, durationCallback) {
  // Persistent, which makes it seven turns, is no ability of Gen 9.
  return relay::number(5);
}
SV_HANDLER(Condition, Safeguard, onSetStatus) {
  // onSetStatus(status, target, source, effect). `if (!effect || !source)
  // return` never returns: setStatus gives the event the Pokémon itself for
  // want of a source, and for want of an effect the effect in progress, which
  // is always an object, if one with no id (a secondary's onHit). Such an
  // effect is no move: the status is stopped, and nothing is written.
  const Ref target = t.pokemon;
  if (source_effect && id_of(source_effect) == "yawn") return relay::undefined;
  const ActiveMove* move = source_effect.is_move() ? c.event.move : nullptr;
  if (source_effect.is_move() && move && move->infiltrates && !is_ally(target, source)) return relay::undefined;
  if (target != source) {
    const bool no_secondaries = source_effect.is_move() && (move ? !move->has_secondaries() : !data(source_effect.move()).n_secondaries);
    if (source_effect.is(Ability::Synchronize) || no_secondaries) {
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Safeguard")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Safeguard, onTryAddVolatile) {
  // onTryAddVolatile(status, target, source, effect). As in onSetStatus,
  // `if (!effect || !source) return` never returns.
  const Ref target = t.pokemon;
  const ActiveMove* move = source_effect.is_move() ? c.event.move : nullptr;
  if (source_effect.is_move() && move && move->infiltrates && !is_ally(target, source)) return relay::undefined;
  const Condition status = value.effect().condition();
  if ((status == Condition::Confusion || status == Condition::Yawn) && target != source) {
    const bool no_secondaries = source_effect.is_move() && (move ? !move->has_secondaries() : !data(source_effect.move()).n_secondaries);
    if (no_secondaries) SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Safeguard")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Safeguard, onSideStart) {
  // With Persistent (no ability of Gen 9) the line has `[persistent]`.
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Safeguard")});
  return relay::undefined;
}
SV_HANDLER(Condition, Safeguard, onSideEnd) {
  SV_ADD(c, {part::text("-sideend"), part::side_name(t.side), part::text("Safeguard")});
  return relay::undefined;
}

// --- saltcure ---
SV_HANDLER(Condition, SaltCure, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Salt Cure")});
  return relay::undefined;
}
SV_HANDLER(Condition, SaltCure, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / (has_type(c, t.pokemon, {Type::Water, Type::Steel}) ? 4 : 8));
  return relay::undefined;
}
SV_HANDLER(Condition, SaltCure, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Salt Cure")});
  return relay::undefined;
}

// --- sandsearstorm ---
SV_HANDLER(Move, SandsearStorm, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  if (!source) return relay::undefined;
  const Condition weather = effective_weather(c, source);
  if (weather == Condition::Raindance || weather == Condition::Primordialsea) c.event.move->accuracy = 0; // true
  return relay::undefined;
}

// --- shadowforce ---
SV_HANDLER(Move, ShadowForce, onTryMove) { return m5::charge(c, t.pokemon, source); }
SV_HANDLER(Condition, ShadowForce, onInvulnerability) { return relay::no; }

// --- shedtail ---
SV_HANDLER(Move, ShedTail, onTryHit) {
  // onTryHit(source): the move targets its user.
  const Ref user = t.pokemon;
  const Pokemon& p = mon(c, user);
  if (!can_switch(c.b, user.side) || has_volatile(c.b, user, Condition::Commanded)) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user)});
    return relay::not_fail;
  }
  if (has_volatile(c.b, user, Condition::Substitute)) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Shed Tail")});
    return relay::not_fail;
  }
  if (p.hp <= std::ceil(double(p.maxhp) / 2)) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Shed Tail"), part::text("[weak]")});
    return relay::not_fail;
  }
  return relay::undefined;
}
SV_HANDLER(Move, ShedTail, onHit) {
  direct_damage(c, std::ceil(double(mon(c, t.pokemon).maxhp) / 2));
  return relay::undefined;
}
SV_HANDLER(Move, ShedTail, selfOnHit) {
  mon(c, t.pokemon).skip_pursuit = true;
  return relay::undefined;
}

// --- shellsidearm ---
SV_HANDLER(Move, ShellSideArm, onPrepareHit) {
  // onPrepareHit(target, source, move)
  if (!is_ally(source, t.pokemon)) {
    attr_last_move(c, c.event.move->category == Category::Physical ? "[anim] Shell Side Arm Physical" : "[anim] Shell Side Arm Special");
  }
  return relay::undefined;
}
SV_HANDLER(Move, ShellSideArm, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  const Ref pokemon = t.pokemon;
  const Ref target = source;
  if (!target) return relay::undefined;
  ActiveMove& move = *c.event.move;
  const double atk = get_stat(c, pokemon, Stat::Atk, false, true);
  const double spa = get_stat(c, pokemon, Stat::Spa, false, true);
  const double def = get_stat(c, target, Stat::Def, false, true);
  const double spd = get_stat(c, target, Stat::Spd, false, true);
  const double level = mon(c, pokemon).level;
  const double physical = std::floor(std::floor(std::floor(std::floor(2 * level / 5 + 2) * 90 * atk) / def) / 50);
  const double special = std::floor(std::floor(std::floor(std::floor(2 * level / 5 + 2) * 90 * spa) / spd) / 50);
  if (physical > special || (physical == special && random_chance(c, 1, 2))) {
    move.category = Category::Physical;
    move.flags |= flag(MoveFlag::Contact);
  }
  return relay::undefined;
}
SV_HANDLER(Move, ShellSideArm, onHit) {
  // onHit(target, source, move)
  if (!is_ally(source, t.pokemon)) {
    hint(c, c.event.move->category == Category::Physical ? "Physical Shell Side Arm" : "Special Shell Side Arm");
  }
  return relay::undefined;
}
SV_HANDLER(Move, ShellSideArm, onAfterSubDamage) {
  // onAfterSubDamage(damage, target, source, move)
  if (!is_ally(source, t.pokemon)) {
    hint(c, c.event.move->category == Category::Physical ? "Physical Shell Side Arm" : "Special Shell Side Arm");
  }
  return relay::undefined;
}

// --- shelltrap: the condition of a move Gen 9 lacks ---
SV_HANDLER(Condition, ShellTrap, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Shell Trap")});
  return relay::undefined;
}
SV_HANDLER(Condition, ShellTrap, onHit) {
  // onHit(pokemon, source, move)
  const Ref pokemon = t.pokemon;
  if (!is_ally(pokemon, source) && c.event.move->category == Category::Physical) {
    c.effect_state->got_hit = true;
    if (Action* action = will_move(c.b, pokemon)) prioritize_action(c, action);
  }
  return relay::undefined;
}

// --- shoreup ---
SV_HANDLER(Move, ShoreUp, onHit) {
  const Ref pokemon = t.pokemon;
  double factor = 0.5;
  if (is_weather(c, Condition::Sandstorm)) factor = 0.667;
  const bool success = heal(c, modify(mon(c, pokemon).maxhp, factor)).truthy();
  if (!success) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("heal")});
    return relay::not_fail;
  }
  return relay::yes;
}

// --- silktrap ---
SV_HANDLER(Move, SilkTrap, onPrepareHit) { return m5::stall_prepare(c, t.pokemon); }
SV_HANDLER(Move, SilkTrap, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, SilkTrap, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, SilkTrap, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (!m5::protect_blocks(c, target, source, move, false)) return relay::undefined;
  if (check_move_makes_contact(c, move, source, target)) {
    ActiveMove silk_trap = get_active_move(Move::SilkTrap);
    boost(c, sparse({{SPE, -1}}), source, target, silk_trap);
  }
  return relay::not_fail;
}
SV_HANDLER(Condition, SilkTrap, onHit) {
  // Only for a Z-Move or a Max Move that made contact, and Gen 9 has neither.
  return relay::undefined;
}

// --- simplebeam ---
SV_HANDLER(Move, SimpleBeam, onTryHit) {
  const Ability ability = mon(c, t.pokemon).ability;
  if (has_flag(ability, AbilityFlag::Cantsuppress) || ability == Ability::Simple || ability == Ability::Truant) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, SimpleBeam, onHit) {
  const Relay old_ability = set_ability(c, t.pokemon, Ability::Simple);
  if (!old_ability.truthy()) return old_ability;
  return relay::undefined;
}

// --- sketch ---
SV_HANDLER(Move, Sketch, onHit) {
  // onHit(target, source)
  const Pokemon& target = mon(c, t.pokemon);
  Pokemon& user = mon(c, source);
  const Move move = target.last_move;
  if (user.transformed || move == Move::None || has_move(c.b, source, move)) return relay::no;
  if (has_flag(move, MoveFlag::Nosketch)) return relay::no;
  int sketch_index = -1;
  for (int i = 0; i < user.moves && sketch_index < 0; i++) {
    if (user.move_slots[size_t(i)].id == Move::Sketch) sketch_index = i;
  }
  if (sketch_index < 0) return relay::no;
  // The move object's own pp and target: the target as its last use left it.
  const uint8_t pp = uint8_t(data(move).pp);
  const MoveSlot sketched{.id = move, .pp = pp, .maxpp = pp, .target = target.last_move_target};
  user.move_slots[size_t(sketch_index)] = sketched;
  user.base_move_slots[size_t(sketch_index)] = sketched;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Sketch"), part::move(move)});
  return relay::undefined;
}

// --- skillswap ---
SV_HANDLER(Move, SkillSwap, onHit) { return skill_swap(c, source, t.pokemon); }

// --- skyattack ---
SV_HANDLER(Move, SkyAttack, onTryMove) { return m5::charge(c, t.pokemon, source); }

// --- skydrop: the condition of a move Gen 9 lacks ---
SV_HANDLER(Condition, SkyDrop, onAnyDragOut) {
  if (t.pokemon == holder(c) || t.pokemon == c.effect_state->source) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, SkyDrop, onFoeTrapPokemon) {
  if (t.pokemon != c.effect_state->source) return relay::undefined;
  mon(c, t.pokemon).trapped = Trapped::Yes;
  return relay::undefined;
}
SV_HANDLER(Condition, SkyDrop, onFoeBeforeMove) {
  // onFoeBeforeMove(attacker, defender, move)
  if (t.pokemon == c.effect_state->source) {
    mon(c, t.pokemon).active_move_actions--;
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, SkyDrop, onRedirectTarget) {
  // onRedirectTarget(target, source, source2)
  if (source != holder(c)) return relay::undefined;
  if (mon(c, c.effect_state->source).fainted) return relay::undefined;
  return relay::pokemon(c.effect_state->source);
}
SV_HANDLER(Condition, SkyDrop, onAnyInvulnerability) {
  // onAnyInvulnerability(target, source, move)
  const Ref target = t.pokemon;
  if (target != holder(c) && target != c.effect_state->source) return relay::undefined;
  if (source == holder(c) && target == c.effect_state->source) return relay::undefined;
  const std::string_view id = id_of(c.event.move->id);
  for (const std::string_view hits : {"gust", "twister", "skyuppercut", "thunder", "hurricane", "smackdown", "thousandarrows"}) {
    if (id == hits) return relay::undefined;
  }
  return relay::no;
}
SV_HANDLER(Condition, SkyDrop, onAnyBasePower) {
  // onAnyBasePower(basePower, target, source, move)
  const Ref target = t.pokemon;
  if (target != holder(c) && target != c.effect_state->source) return relay::undefined;
  if (source == holder(c) && target == c.effect_state->source) return relay::undefined;
  const std::string_view id = id_of(c.event.move->id);
  if (id == "gust" || id == "twister") chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Condition, SkyDrop, onFaint) {
  const Ref target = t.pokemon;
  const EffectState* two_turn = volatile_state(c.b, target, Condition::Twoturnmove);
  if (has_volatile(c.b, target, Condition::SkyDrop) && two_turn && two_turn->source) {
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, two_turn->source), part::text("Sky Drop"), part::text("[interrupt]")});
  }
  return relay::undefined;
}

// --- sleeptalk ---
SV_HANDLER(Move, SleepTalk, onTry) {
  // onTry(source)
  return relay::boolean(mon(c, t.pokemon).status == Condition::Slp || has_ability(c, t.pokemon, Ability::Comatose));
}
SV_HANDLER(Move, SleepTalk, onHit) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  std::array<Move, MOVE_SLOTS> moves{};
  size_t n = 0;
  for (int i = 0; i < p.moves; i++) {
    const Move id = p.move_slots[size_t(i)].id;
    if (id == Move::None) continue;
    if (has_flag(id, MoveFlag::Nosleeptalk) || has_flag(id, MoveFlag::Charge)) continue;
    moves[n++] = id;
  }
  if (!n) return relay::no;
  const Move random_move = sample(c, std::span<const Move>(moves.data(), n));
  use_move(c, random_move, pokemon);
  return relay::undefined;
}

// --- smackdown ---
SV_HANDLER(Condition, SmackDown, onStart) {
  const Ref pokemon = t.pokemon;
  bool applies = false;
  // (Or the ability `eelevate`, which Gen 9 does not have.)
  if (has_type(c, pokemon, Type::Flying) || has_ability(c, pokemon, Ability::Levitate)) applies = true;
  if (has_item(c, pokemon, Item::IronBall) || has_volatile(c.b, pokemon, Condition::Ingrain) ||
      pseudo_weather_state(c.b, effect(Condition::Gravity))) {
    applies = false;
  }
  if (remove_volatile(c, pokemon, Condition::Fly) || remove_volatile(c, pokemon, Condition::Bounce)) {
    applies = true;
    cancel_move(c.b, pokemon);
    remove_volatile(c, pokemon, Condition::Twoturnmove);
  }
  if (has_volatile(c.b, pokemon, Condition::MagnetRise)) {
    applies = true;
    delete_volatile(c, pokemon, Condition::MagnetRise);
  }
  if (has_volatile(c.b, pokemon, Condition::Telekinesis)) {
    applies = true;
    delete_volatile(c, pokemon, Condition::Telekinesis);
  }
  if (!applies) return relay::no;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Smack Down")});
  return relay::undefined;
}
SV_HANDLER(Condition, SmackDown, onRestart) {
  const Ref pokemon = t.pokemon;
  if (remove_volatile(c, pokemon, Condition::Fly) || remove_volatile(c, pokemon, Condition::Bounce)) {
    cancel_move(c.b, pokemon);
    remove_volatile(c, pokemon, Condition::Twoturnmove);
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Smack Down")});
  }
  return relay::undefined;
}

// --- snore ---
SV_HANDLER(Move, Snore, onTry) {
  return relay::boolean(mon(c, t.pokemon).status == Condition::Slp || has_ability(c, t.pokemon, Ability::Comatose));
}

// --- soak ---
SV_HANDLER(Move, Soak, onHit) {
  const Ref target = t.pokemon;
  const TypeList types = get_types(c, target);
  if ((types.n == 1 && types.list[0] == Type::Water) || !set_type(c, target, types_of({Type::Water}))) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target)});
    return relay::null;
  }
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("typechange"), part::text("Water")});
  return relay::undefined;
}

// --- solarbeam, solarblade ---
SV_HANDLER(Move, SolarBeam, onTryMove) { return m5::solar_charge(c, t.pokemon, source); }
SV_HANDLER(Move, SolarBeam, onBasePower) { return m5::solar_power(c, t.pokemon); }
SV_HANDLER(Move, SolarBlade, onTryMove) { return m5::solar_charge(c, t.pokemon, source); }
SV_HANDLER(Move, SolarBlade, onBasePower) { return m5::solar_power(c, t.pokemon); }

// --- sparklingaria ---
SV_HANDLER(Move, SparklingAria, onAfterMove) {
  // onAfterMove(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (mon(c, user).fainted || !move.has_hit_targets || move.has_sheer_force) {
    std::array<Ref, 2> active;
    const int n = all_active(c.b, active);
    for (int i = 0; i < n; i++) delete_volatile(c, active[size_t(i)], Condition::SparklingAria);
    return relay::undefined;
  }
  // move.hitTargets, of which singles has one at most: never "more than one".
  if (const Ref pokemon = move.hit_target) {
    if (pokemon != user && mon(c, pokemon).is_active && remove_volatile(c, pokemon, Condition::SparklingAria) &&
        mon(c, pokemon).status == Condition::Brn) {
      cure_status(c, pokemon);
    }
  }
  return relay::undefined;
}

// --- speedswap ---
SV_HANDLER(Move, SpeedSwap, onHit) {
  // onHit(target, source)
  std::swap(mon(c, t.pokemon).stored_stats.spe, mon(c, source).stored_stats.spe);
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Speed Swap"), part::of(c.b, t.pokemon)});
  return relay::undefined;
}

// --- spikes ---
SV_HANDLER(Condition, Spikes, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Spikes")});
  c.effect_state->layers = 1;
  return relay::undefined;
}
SV_HANDLER(Condition, Spikes, onSideRestart) {
  if (c.effect_state->layers >= 3) return relay::no;
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Spikes")});
  c.effect_state->layers++;
  return relay::undefined;
}
SV_HANDLER(Condition, Spikes, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  if (is_grounded(c, pokemon) != 1 || has_item(c, pokemon, Item::HeavyDutyBoots)) return relay::undefined;
  static constexpr double DAMAGE_AMOUNTS[] = {0, 3, 4, 6}; // 1/8, 1/6, 1/4
  damage(c, DAMAGE_AMOUNTS[c.effect_state->layers] * mon(c, pokemon).maxhp / 24);
  return relay::undefined;
}

// --- spikyshield ---
SV_HANDLER(Move, SpikyShield, onPrepareHit) { return m5::stall_prepare(c, t.pokemon); }
SV_HANDLER(Move, SpikyShield, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, SpikyShield, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, SpikyShield, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (!m5::protect_blocks(c, target, source, move, true)) return relay::undefined;
  if (check_move_makes_contact(c, move, source, target)) damage(c, double(mon(c, source).base_maxhp) / 8, source, target);
  return relay::not_fail;
}
SV_HANDLER(Condition, SpikyShield, onHit) {
  // Only for a Z-Move or a Max Move that made contact, and Gen 9 has neither.
  return relay::undefined;
}

// --- spiritshackle ---
SV_HANDLER(Move, SpiritShackle, secondaryOnHit) {
  // onHit(target, source, move)
  if (mon(c, source).is_active) add_volatile(c, t.pokemon, Condition::Trapped, source, *c.event.move, Condition::Trapper);
  return relay::undefined;
}

// --- spite ---
SV_HANDLER(Move, Spite, onHit) {
  const Ref target = t.pokemon;
  const Move move = mon(c, target).last_move;
  if (move == Move::None) return relay::no;
  const int pp_deducted = deduct_pp(c, target, move, 4);
  if (!pp_deducted) return relay::no;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Spite"), part::move(move), part::number(pp_deducted)});
  return relay::undefined;
}

// --- spitup ---
SV_HANDLER(Move, SpitUp, basePowerCallback) {
  const EffectState* stockpile = volatile_state(c.b, t.pokemon, Condition::Stockpile);
  if (!stockpile || !stockpile->layers) return relay::no;
  return relay::number(stockpile->layers * 100);
}
SV_HANDLER(Move, SpitUp, onTry) { return relay::boolean(has_volatile(c.b, t.pokemon, Condition::Stockpile)); }
SV_HANDLER(Move, SpitUp, onAfterMove) {
  remove_volatile(c, t.pokemon, Condition::Stockpile);
  return relay::undefined;
}

// --- splash ---
SV_HANDLER(Move, Splash, onTry) {
  // onTry(source, target, move)
  if (pseudo_weather_state(c.b, effect(Condition::Gravity))) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Gravity"), part::move(c.event.move->id)});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Move, Splash, onTryHit) {
  SV_ADD(c, {part::text("-nothing")});
  return relay::undefined;
}

// --- stealthrock ---
SV_HANDLER(Condition, StealthRock, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Stealth Rock")});
  return relay::undefined;
}
SV_HANDLER(Condition, StealthRock, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  if (has_item(c, pokemon, Item::HeavyDutyBoots)) return relay::undefined;
  ActiveMove stealth_rock = get_active_move(Move::StealthRock);
  const int type_mod = std::clamp(run_effectiveness(c, pokemon, stealth_rock), -6, 6);
  damage(c, double(mon(c, pokemon).maxhp) * std::pow(2.0, type_mod) / 8);
  return relay::undefined;
}

// --- steelbeam ---
SV_HANDLER(Move, SteelBeam, onMoveFail) {
  // onMoveFail(target, source, move). The damage is by the condition named
  // for the move, `dex.conditions.get('Steel Beam')`.
  if (c.event.move->multihit[0]) return relay::undefined;
  damage(c, std::round(double(mon(c, source).maxhp) / 2), source, source, effect(Condition::SteelBeam));
  return relay::undefined;
}

// --- steelroller ---
SV_HANDLER(Move, SteelRoller, onTry) { return relay::boolean(!is_terrain(c, Condition::None)); }
SV_HANDLER(Move, SteelRoller, onHit) {
  clear_terrain(c);
  return relay::undefined;
}
SV_HANDLER(Move, SteelRoller, onAfterSubDamage) {
  clear_terrain(c);
  return relay::undefined;
}

// --- stickyweb ---
SV_HANDLER(Condition, StickyWeb, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Sticky Web")});
  return relay::undefined;
}
SV_HANDLER(Condition, StickyWeb, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  if (is_grounded(c, pokemon) != 1 || has_item(c, pokemon, Item::HeavyDutyBoots)) return relay::undefined;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("move: Sticky Web")});
  ActiveMove sticky_web = get_active_move(Move::StickyWeb);
  boost(c, sparse({{SPE, -1}}), pokemon, foe_active(c.b, pokemon), sticky_web);
  return relay::undefined;
}

// --- stockpile ---
SV_HANDLER(Move, Stockpile, onTry) {
  const EffectState* stockpile = volatile_state(c.b, t.pokemon, Condition::Stockpile);
  if (stockpile && stockpile->layers >= 3) return relay::no;
  return relay::undefined;
}
namespace m5 {
inline void stockpile_layer(Ctx& c, Ref target) {
  static constexpr std::string_view NAMES[] = {"stockpile0", "stockpile1", "stockpile2", "stockpile3"};
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text(NAMES[c.effect_state->layers])});
  const int cur_def = mon(c, target).boosts.def;
  const int cur_spd = mon(c, target).boosts.spd;
  boost(c, sparse({{DEF, 1}, {SPD, 1}}), target, target);
  if (cur_def != mon(c, target).boosts.def) c.effect_state->def--;
  if (cur_spd != mon(c, target).boosts.spd) c.effect_state->spd--;
}
} // namespace m5
SV_HANDLER(Condition, Stockpile, onStart) {
  c.effect_state->layers = 1;
  c.effect_state->def = 0;
  c.effect_state->spd = 0;
  m5::stockpile_layer(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, Stockpile, onRestart) {
  if (c.effect_state->layers >= 3) return relay::no;
  c.effect_state->layers++;
  m5::stockpile_layer(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, Stockpile, onEnd) {
  const Ref target = t.pokemon;
  if (c.effect_state->def || c.effect_state->spd) {
    SparseBoosts boosts;
    if (c.effect_state->def) boosts.set(DEF, c.effect_state->def);
    if (c.effect_state->spd) boosts.set(SPD, c.effect_state->spd);
    boost(c, boosts, target, target);
  }
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, target), part::text("Stockpile")});
  if (c.effect_state->def != c.effect_state->layers * -1 || c.effect_state->spd != c.effect_state->layers * -1) {
    hint(c, "In Gen 7, Stockpile keeps track of how many times it successfully altered each stat individually.");
  }
  return relay::undefined;
}

// --- stompingtantrum ---
SV_HANDLER(Move, StompingTantrum, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  if (mon(c, t.pokemon).move_last_turn_result == MoveResult::False) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- stoneaxe ---
SV_HANDLER(Move, StoneAxe, onAfterHit) {
  // onAfterHit(target, source, move). foeSidesWithConditions: the one foe side.
  if (!c.event.move->has_sheer_force) add_side_condition(c, source.side ^ 1, Condition::StealthRock);
  return relay::undefined;
}
SV_HANDLER(Move, StoneAxe, onAfterSubDamage) {
  // onAfterSubDamage(damage, target, source, move)
  if (!c.event.move->has_sheer_force && mon(c, source).hp) add_side_condition(c, source.side ^ 1, Condition::StealthRock);
  return relay::undefined;
}

// --- storedpower ---
SV_HANDLER(Move, StoredPower, basePowerCallback) {
  return relay::number(c.event.move->base_power + 20 * positive_boosts(c.b, t.pokemon));
}

// --- strengthsap ---
SV_HANDLER(Move, StrengthSap, onHit) {
  // onHit(target, source)
  const Ref target = t.pokemon;
  if (mon(c, target).boosts.atk == -6) return relay::no;
  const double atk = get_stat(c, target, Stat::Atk, false, true);
  const Relay success = boost(c, sparse({{ATK, -1}}), target, source, {}, false, true);
  return relay::boolean(heal(c, atk, source, target).truthy() || success.truthy());
}

// --- struggle ---
SV_HANDLER(Move, Struggle, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  c.event.move->type = Type::Unknown;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Struggle")});
  return relay::undefined;
}

// --- stuffcheeks ---
SV_HANDLER(Move, StuffCheeks, onDisableMove) {
  if (!data(mon(c, t.pokemon).item).is_berry) disable_move(c, t.pokemon, Move::StuffCheeks);
  return relay::undefined;
}
SV_HANDLER(Move, StuffCheeks, onTry) { return relay::boolean(data(mon(c, t.pokemon).item).is_berry); }
SV_HANDLER(Move, StuffCheeks, onHit) {
  if (!boost(c, sparse({{DEF, 2}})).truthy()) return relay::null;
  eat_item(c, t.pokemon, true);
  return relay::undefined;
}

// --- substitute ---
SV_HANDLER(Move, Substitute, onTryHit) {
  // onTryHit(source): the move targets its user.
  const Ref user = t.pokemon;
  const Pokemon& p = mon(c, user);
  if (has_volatile(c.b, user, Condition::Substitute)) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Substitute")});
    return relay::not_fail;
  }
  if (p.hp <= double(p.maxhp) / 4 || p.maxhp == 1) { // Shedinja clause
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Substitute"), part::text("[weak]")});
    return relay::not_fail;
  }
  return relay::undefined;
}
SV_HANDLER(Move, Substitute, onHit) {
  direct_damage(c, double(mon(c, t.pokemon).maxhp) / 4);
  return relay::undefined;
}
SV_HANDLER(Condition, Substitute, onStart) {
  // onStart(target, source, effect)
  const Ref target = t.pokemon;
  if (source_effect && id_of(source_effect) == "shedtail") {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("Substitute"), part::text("[from] move: Shed Tail")});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("Substitute")});
  }
  c.effect_state->hp = int32_t(std::floor(double(mon(c, target).maxhp) / 4));
  if (const EffectState* trapped = volatile_state(c.b, target, Condition::Partiallytrapped)) {
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, target), part::name(trapped->source_effect), part::text("[partiallytrapped]"),
            part::text("[silent]")});
    delete_volatile(c, target, Condition::Partiallytrapped);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Substitute, onTryPrimaryHit) {
  // onTryPrimaryHit(target, source, move)
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (target == source || move.has_flag(MoveFlag::Bypasssub) || move.infiltrates) return relay::undefined;
  const Relay dealt = get_damage(c, source, target, move);
  if (!dealt.truthy_or_zero()) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source)});
    attr_last_move(c, "[still]");
    return relay::null;
  }
  // A number, or `true`, which no getDamage answers.
  double damage_ = dealt.is_number() ? dealt.number : 1;
  EffectState* substitute = volatile_state(c.b, target, Condition::Substitute);
  if (damage_ > substitute->hp) damage_ = substitute->hp;
  substitute->hp -= int32_t(damage_);
  mon(c, source).last_damage = uint16_t(damage_);
  if (substitute->hp <= 0) {
    if (move.ohko != Ohko::None) SV_ADD(c, {part::text("-ohko")});
    remove_volatile(c, target, Condition::Substitute);
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Substitute"), part::text("[damage]")});
  }
  if (damage_) apply_recoil_damage(c, damage_, move, source);
  if (move.drain) heal(c, std::ceil(damage_ * move.drain.num / move.drain.den), source, target, effect(Condition::Drain));
  SV_SINGLE(c, "AfterSubDamage", move.own(), nullptr, on(target), source, move, relay::number(damage_));
  SV_EVENT(c, "AfterSubDamage", on(target), source, move, relay::number(damage_));
  return relay::number(0); // HIT_SUBSTITUTE
}
SV_HANDLER(Condition, Substitute, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Substitute")});
  return relay::undefined;
}

} // namespace sv
