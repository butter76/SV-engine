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
  add(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}
// Solar Beam's and Solar Blade's, which strong sun lets through at once.
inline Relay solar_charge(Ctx& c, Ref attacker, Ref defender) {
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  add(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  const Condition weather = effective_weather(c, attacker);
  if (weather == Condition::Sunnyday || weather == Condition::Desolateland) {
    attr_last_move(c, "[still]");
    add_move(c, {part::text("-anim"), part::pokemon(c.b, attacker), part::move(move.id), part::pokemon(c.b, defender)});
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
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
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
      add(c, {part::text("-hint"), part::text("If a Terastallized Pokemon uses Roost, it remains Flying-type.")});
    }
    return relay::no;
  }
  add(c, {part::text("-singleturn"), part::pokemon(c.b, target), part::text("move: Roost")});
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
  // onSetStatus(status, target, source, effect)
  const Ref target = t.pokemon;
  if (!source_effect || !source) return relay::undefined;
  if (id_of(source_effect) == "yawn") return relay::undefined;
  const ActiveMove* move = source_effect.is_move() ? c.event.move : nullptr;
  if (source_effect.is_move() && move && move->infiltrates && !is_ally(target, source)) return relay::undefined;
  if (target != source) {
    const bool no_secondaries = move ? !move->n_secondaries : !data(source_effect.move()).n_secondaries;
    if (source_effect.is(Ability::Synchronize) || (source_effect.is_move() && no_secondaries)) {
      add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Safeguard")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Safeguard, onTryAddVolatile) {
  // onTryAddVolatile(status, target, source, effect)
  const Ref target = t.pokemon;
  if (!source_effect || !source) return relay::undefined;
  const ActiveMove* move = source_effect.is_move() ? c.event.move : nullptr;
  if (source_effect.is_move() && move && move->infiltrates && !is_ally(target, source)) return relay::undefined;
  const Condition status = value.effect().condition();
  if ((status == Condition::Confusion || status == Condition::Yawn) && target != source) {
    const bool no_secondaries = move ? !move->n_secondaries : !data(source_effect.move()).n_secondaries;
    if (source_effect.is_move() && no_secondaries) add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Safeguard")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Safeguard, onSideStart) {
  // With Persistent (no ability of Gen 9) the line has `[persistent]`.
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Safeguard")});
  return relay::undefined;
}
SV_HANDLER(Condition, Safeguard, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("Safeguard")});
  return relay::undefined;
}

// --- saltcure ---
SV_HANDLER(Condition, SaltCure, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Salt Cure")});
  return relay::undefined;
}
SV_HANDLER(Condition, SaltCure, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / (has_type(c, t.pokemon, {Type::Water, Type::Steel}) ? 4 : 8));
  return relay::undefined;
}
SV_HANDLER(Condition, SaltCure, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Salt Cure")});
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
    add(c, {part::text("-fail"), part::pokemon(c.b, user)});
    return relay::not_fail;
  }
  if (has_volatile(c.b, user, Condition::Substitute)) {
    add(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Shed Tail")});
    return relay::not_fail;
  }
  if (p.hp <= std::ceil(double(p.maxhp) / 2)) {
    add(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Shed Tail"), part::text("[weak]")});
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
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Shell Trap")});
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
    add(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("heal")});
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
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Protect")});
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

} // namespace sv
