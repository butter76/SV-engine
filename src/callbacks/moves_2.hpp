// Handlers of the moves, and the conditions they carry (data/moves.ts), from `direclaw` to `grassknot`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// The first turn of a move that charges (Fly, Dive, Freeze Shock): its
// onTryMove(attacker, defender, move), whose event's target is the user.
inline Relay charge_turn(Ctx& c, Ref attacker, Ref defender) {
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}

// `effect && ['costar', 'imposter', 'psychup', 'transform'].includes(effect.id)`
inline bool copies_crit_boost(Effect e) {
  return e.is(Ability::Costar) || e.is(Ability::Imposter) || e.is(Move::PsychUp) || e.is(Move::Transform);
}

// --- direclaw ---
SV_HANDLER(Move, DireClaw, secondaryOnHit) {
  static constexpr Condition STATUSES[] = {Condition::Psn, Condition::Par, Condition::Slp};
  const Condition status = sample(c, STATUSES);
  try_set_status(c, t.pokemon, status, source);
  return relay::undefined;
}

// --- disable ---
SV_HANDLER(Move, Disable, onTryHit) {
  // lastMove.isZOrMaxPowered and isMax: not in Gen 9.
  const Move last = mon(c, t.pokemon).last_move;
  if (last == Move::None || last == Move::Struggle) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, Disable, onStart) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  // The target hasn't taken its turn, or Cursed Body activated and the move was not used through Dancer or Instruct.
  if (will_move(c.b, pokemon) || (pokemon == c.active_pokemon && c.active_move && !c.active_move->is_external)) c.effect_state->duration--;
  if (p.last_move == Move::None) return relay::no;
  for (int i = 0; i < p.moves; i++) {
    const MoveSlot& slot = p.move_slots[size_t(i)];
    if (slot.id == p.last_move && !slot.pp) return relay::no;
  }
  if (source_effect.is_ability()) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Disable"), part::move(p.last_move),
            part::tagged("[from] ability: ", part::name(source_effect)), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Disable"), part::move(p.last_move)});
  }
  c.effect_state->move = p.last_move;
  return relay::undefined;
}
SV_HANDLER(Condition, Disable, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Disable")});
  return relay::undefined;
}
SV_HANDLER(Condition, Disable, onBeforeMove) {
  // onBeforeMove(attacker, defender, move). `move.isZ && move.isZOrMaxPowered`: not in Gen 9.
  const ActiveMove& move = *c.event.move;
  if (move.id == c.effect_state->move) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("Disable"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Disable, onDisableMove) {
  const Pokemon& p = mon(c, t.pokemon);
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].id == c.effect_state->move) disable_move(c, t.pokemon, p.move_slots[size_t(i)].id);
  }
  return relay::undefined;
}

// --- dive ---
SV_HANDLER(Move, Dive, onTryMove) {
  // onTryMove(attacker, defender, move)
  const Ref attacker = t.pokemon, defender = source;
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  const Pokemon& p = mon(c, attacker);
  if (has_ability(c, attacker, Ability::GulpMissile) && p.species == Species::Cramorant && !p.transformed) {
    const Species forme = p.hp <= double(p.maxhp) / 2 ? Species::CramorantGorging : Species::CramorantGulping;
    forme_change(c, attacker, forme, effect(move.id));
  }
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}
SV_HANDLER(Condition, Dive, onImmunity) {
  const Condition type = value.effect().condition();
  if (type == Condition::Sandstorm || type == Condition::Hail) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, Dive, onInvulnerability) {
  // onInvulnerability(target, source, move)
  const std::string_view id = id_of(c.event.move->id);
  if (id == "surf" || id == "whirlpool") return relay::undefined;
  return relay::no;
}
SV_HANDLER(Condition, Dive, onSourceModifyDamage) {
  const std::string_view id = id_of(c.event.move->id);
  if (id == "surf" || id == "whirlpool") chain_modify(c, 2);
  return relay::undefined;
}

// --- doodle ---
SV_HANDLER(Move, Doodle, onHit) {
  // onHit(target, source, move)
  const Ref target = t.pokemon;
  // success: false, true, or null.
  Relay success = relay::no;
  if (!has_flag(mon(c, target).ability, AbilityFlag::Failroleplay)) {
    // source.alliesAndSelf(): in singles the user, if it has HP.
    if (const Ref pokemon = ally_with_hp(c.b, source.side)) {
      if (!(mon(c, pokemon).ability == mon(c, target).ability || has_flag(mon(c, pokemon).ability, AbilityFlag::Cantsuppress))) {
        const Relay old_ability = set_ability(c, pokemon, mon(c, target).ability, Ref{}, effect(c.event.move->id));
        if (old_ability.truthy()) success = relay::yes;
        else if (!success.truthy() && old_ability.is_null()) success = relay::null;
      }
    }
  }
  if (!success.truthy()) {
    if (success.is_false()) SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source)});
    attr_last_move(c, "[still]");
    return relay::not_fail;
  }
  return relay::undefined;
}

// --- doomdesire ---
SV_HANDLER(Move, DoomDesire, onTry) {
  // onTry(source, target): the event's target is the user.
  const Ref user = t.pokemon, target = source;
  if (!add_slot_condition(c, target.side, Condition::Futuremove).truthy()) return relay::no;
  // Object.assign(..., {move, source, moveData}): the move's data is made
  // again from its id when the attack lands (futuremove's onEnd).
  EffectState* state = slot_condition_state(c.b, target.side, Condition::Futuremove);
  state->move = Move::DoomDesire;
  state->source = user;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, user), part::text("Doom Desire")});
  return relay::not_fail;
}

// --- doubleshock ---
SV_HANDLER(Move, DoubleShock, onTryMove) {
  // onTryMove(pokemon, target, move)
  const Ref pokemon = t.pokemon;
  if (has_type(c, pokemon, Type::Electric)) return relay::undefined;
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("move: Double Shock")});
  attr_last_move(c, "[still]");
  return relay::null;
}
SV_HANDLER(Move, DoubleShock, selfOnHit) {
  const Ref pokemon = t.pokemon;
  const TypeList types = get_types(c, pokemon, true);
  TypeList changed;
  for (int i = 0; i < types.n; i++) changed.push(types.list[size_t(i)] == Type::Electric ? Type::Unknown : types.list[size_t(i)]);
  set_type(c, pokemon, changed);
  const TypeList types_now = get_types(c, pokemon); // asked whether or not the line is written
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("typechange"), part::types(types_now),
          part::text("[from] move: Double Shock")});
  return relay::undefined;
}

// --- dragoncheer ---
SV_HANDLER(Condition, DragonCheer, onStart) {
  const Ref target = t.pokemon;
  if (has_volatile(c.b, target, Condition::FocusEnergy)) return relay::no;
  if (copies_crit_boost(source_effect)) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("move: Dragon Cheer"), part::text("[silent]")});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("move: Dragon Cheer")});
  }
  // Store at the start because the boost doesn't change if a Pokemon
  // Terastallizes into Dragon while having this volatile.
  c.effect_state->has_dragon_type = has_type(c, target, Type::Dragon);
  return relay::undefined;
}
SV_HANDLER(Condition, DragonCheer, onModifyCritRatio) { return relay::number(value.number + (c.effect_state->has_dragon_type ? 2 : 1)); }

// --- dragonenergy ---
SV_HANDLER(Move, DragonEnergy, basePowerCallback) {
  // basePowerCallback(pokemon, target, move)
  const Pokemon& p = mon(c, t.pokemon);
  return relay::number(double(c.event.move->base_power) * p.hp / p.maxhp);
}

// --- dreameater ---
SV_HANDLER(Move, DreamEater, onTryImmunity) {
  return relay::boolean(mon(c, t.pokemon).status == Condition::Slp || has_ability(c, t.pokemon, Ability::Comatose));
}

// --- echoedvoice ---
SV_HANDLER(Move, EchoedVoice, basePowerCallback) {
  double bp = c.event.move->base_power;
  if (const EffectState* state = pseudo_weather_state(c.b, effect(Condition::EchoedVoice))) bp = double(c.event.move->base_power) * state->multiplier;
  return relay::number(bp);
}
SV_HANDLER(Move, EchoedVoice, onTryMove) {
  add_pseudo_weather(c, effect(Condition::EchoedVoice));
  return relay::undefined;
}
SV_HANDLER(Condition, EchoedVoice, onFieldStart) {
  c.effect_state->multiplier = 1;
  return relay::undefined;
}
SV_HANDLER(Condition, EchoedVoice, onFieldRestart) {
  if (c.effect_state->duration != 2) {
    c.effect_state->duration = 2;
    if (c.effect_state->multiplier < 5) c.effect_state->multiplier++;
  }
  return relay::undefined;
}

// --- eeriespell ---
SV_HANDLER(Move, EerieSpell, secondaryOnHit) {
  const Ref target = t.pokemon;
  if (!mon(c, target).hp) return relay::undefined;
  // move.isZ, move.isMax: not in Gen 9.
  const Move move = mon(c, target).last_move;
  if (move == Move::None) return relay::undefined;
  const int pp_deducted = deduct_pp(c, target, move, 3);
  if (!pp_deducted) return relay::undefined;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Eerie Spell"), part::move(move), part::number(pp_deducted)});
  return relay::undefined;
}

// --- electricterrain ---
SV_HANDLER(Condition, ElectricTerrain, durationCallback) {
  // durationCallback(source, effect): called with the source first.
  if (t.pokemon && has_item(c, t.pokemon, Item::TerrainExtender)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, ElectricTerrain, onSetStatus) {
  // onSetStatus(status, target, source, effect)
  const Ref target = t.pokemon;
  if (value.effect().is(Condition::Slp) && is_grounded(c, target) > 0 && !is_semi_invulnerable(c, target)) {
    // `effect.effectType === 'Move' && !effect.secondaries`: of the move in use, or of the move's data.
    const bool plain_move = source_effect.is_move() && !(c.event.move ? c.event.move->has_secondaries() : data(source_effect.move()).n_secondaries > 0);
    if (source_effect.is(Condition::Yawn) || plain_move) {
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Electric Terrain")});
    }
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ElectricTerrain, onTryAddVolatile) {
  const Ref target = t.pokemon;
  if (is_grounded(c, target) <= 0 || is_semi_invulnerable(c, target)) return relay::undefined;
  if (value.effect().is(Condition::Yawn)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Electric Terrain")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ElectricTerrain, onBasePower) {
  // onBasePower(basePower, attacker, defender, move)
  const Ref attacker = t.pokemon;
  if (c.event.move->type == Type::Electric && is_grounded(c, attacker) > 0 && !is_semi_invulnerable(c, attacker)) chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, ElectricTerrain, onFieldStart) {
  // onFieldStart(field, source, effect)
  if (source_effect.is_ability()) {
    SV_ADD(c, {part::text("-fieldstart"), part::text("move: Electric Terrain"), part::tagged("[from] ability: ", part::name(source_effect)),
            part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-fieldstart"), part::text("move: Electric Terrain")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ElectricTerrain, onFieldEnd) {
  SV_ADD(c, {part::text("-fieldend"), part::text("move: Electric Terrain")});
  return relay::undefined;
}

// --- electroball ---
SV_HANDLER(Move, ElectroBall, basePowerCallback) {
  // basePowerCallback(pokemon, target)
  const double mine = get_stat(c, t.pokemon, Stat::Spe);
  const double theirs = get_stat(c, source, Stat::Spe);
  double ratio = std::floor(mine / theirs);
  if (!std::isfinite(ratio)) ratio = 0;
  static constexpr int BP[] = {40, 60, 80, 120, 150};
  return relay::number(BP[size_t(std::min(ratio, 4.0))]);
}

// --- electrodrift ---
SV_HANDLER(Move, ElectroDrift, onBasePower) {
  // onBasePower(basePower, source, target, move): the event's target is the user.
  if (run_effectiveness(c, source, *c.event.move) > 0) chain_modify(c, 5461, 4096);
  return relay::undefined;
}

// --- electroshot ---
SV_HANDLER(Move, ElectroShot, onTryMove) {
  // onTryMove(attacker, defender, move)
  const Ref attacker = t.pokemon, defender = source;
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  boost(c, sparse({{SPA, 1}}), attacker, attacker, move);
  const Condition weather = effective_weather(c, attacker);
  if (weather == Condition::Raindance || weather == Condition::Primordialsea) {
    attr_last_move(c, "[still]");
    SV_ADD_MOVE(c, {part::text("-anim"), part::pokemon(c.b, attacker), part::move(move.id), part::pokemon(c.b, defender)});
    return relay::undefined;
  }
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}

// --- embargo: the move is not in Gen 9, the condition is ---
SV_HANDLER(Condition, Embargo, onStart) {
  const Ref pokemon = t.pokemon;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Embargo")});
  SV_SINGLE(c, "End", effect(mon(c, pokemon).item), &mon(c, pokemon).item_state, on(pokemon));
  return relay::undefined;
}
SV_HANDLER(Condition, Embargo, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Embargo")});
  return relay::undefined;
}

// --- encore ---
SV_HANDLER(Condition, Encore, onStart) {
  const Ref target = t.pokemon;
  const Move move = mon(c, target).last_move;
  if (move == Move::None || has_volatile(c.b, target, Condition::Dynamax)) return relay::no;
  // move.isMax, move.isZ: not in Gen 9.
  const MoveSlot* slot = get_move_data(c.b, target, move);
  if (has_flag(move, MoveFlag::Failencore) || !slot || slot->pp <= 0) {
    // It failed.
    return relay::no;
  }
  c.effect_state->move = move;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("Encore")});
  if (!will_move(c.b, target)) c.effect_state->duration++;
  return relay::undefined;
}
SV_HANDLER(Condition, Encore, onOverrideAction) {
  // onOverrideAction(pokemon, target, move)
  if (c.event.move->id != c.effect_state->move) return relay::move(c.effect_state->move);
  return relay::undefined;
}
SV_HANDLER(Condition, Encore, onResidual) {
  const Ref target = t.pokemon;
  const MoveSlot* slot = get_move_data(c.b, target, c.effect_state->move);
  if (!slot || slot->pp <= 0) {
    // Early termination if you run out of PP.
    remove_volatile(c, target, Condition::Encore);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Encore, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Encore")});
  return relay::undefined;
}
SV_HANDLER(Condition, Encore, onDisableMove) {
  const Ref pokemon = t.pokemon;
  if (c.effect_state->move == Move::None || !has_move(c.b, pokemon, c.effect_state->move)) return relay::undefined;
  const Pokemon& p = mon(c, pokemon);
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].id != c.effect_state->move) disable_move(c, pokemon, p.move_slots[size_t(i)].id);
  }
  return relay::undefined;
}

// --- endeavor ---
SV_HANDLER(Move, Endeavor, damageCallback) {
  // damageCallback(pokemon, target). getUndynamaxedHP: the HP, with no Dynamax.
  return relay::number(double(mon(c, source).hp) - double(mon(c, t.pokemon).hp));
}
SV_HANDLER(Move, Endeavor, onTryImmunity) {
  // onTryImmunity(target, pokemon)
  return relay::boolean(mon(c, source).hp < mon(c, t.pokemon).hp);
}

// --- endure ---
SV_HANDLER(Move, Endure, onPrepareHit) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(t.pokemon));
}
SV_HANDLER(Move, Endure, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, Endure, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Endure")});
  return relay::undefined;
}
SV_HANDLER(Condition, Endure, onDamage) {
  // onDamage(damage, target, source, effect)
  const Pokemon& p = mon(c, t.pokemon);
  if (source_effect.is_move() && value.number >= p.hp) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Endure")});
    return relay::number(p.hp - 1);
  }
  return relay::undefined;
}

// --- entrainment ---
SV_HANDLER(Move, Entrainment, onTryHit) {
  // onTryHit(target, source)
  const Ref target = t.pokemon;
  if (target == source || has_volatile(c.b, target, Condition::Dynamax)) return relay::no;
  const Ability theirs = mon(c, target).ability, mine = mon(c, source).ability;
  if (theirs == mine || has_flag(theirs, AbilityFlag::Cantsuppress) || theirs == Ability::Truant || has_flag(mine, AbilityFlag::Noentrain)) {
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Move, Entrainment, onHit) {
  const Ref target = t.pokemon;
  const Relay old_ability = set_ability(c, target, mon(c, source).ability, source);
  if (!old_ability.truthy()) return old_ability;
  if (!is_ally(target, source)) mon(c, target).volatile_staleness = true;
  return relay::undefined;
}

// --- eruption ---
SV_HANDLER(Move, Eruption, basePowerCallback) {
  const Pokemon& p = mon(c, t.pokemon);
  return relay::number(double(c.event.move->base_power) * p.hp / p.maxhp);
}

// --- expandingforce ---
SV_HANDLER(Move, ExpandingForce, onBasePower) {
  // onBasePower(basePower, source): the event's target is the user.
  if (is_terrain(c, Condition::PsychicTerrain) && is_grounded(c, t.pokemon) > 0) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Move, ExpandingForce, onModifyMove) {
  // onModifyMove(move, source, target)
  if (is_terrain(c, Condition::PsychicTerrain) && is_grounded(c, t.pokemon) > 0) c.event.move->target = Target::AllAdjacentFoes;
  return relay::undefined;
}

// --- facade ---
SV_HANDLER(Move, Facade, onBasePower) {
  const Condition status = mon(c, t.pokemon).status;
  if (status != Condition::None && status != Condition::Slp) chain_modify(c, 2);
  return relay::undefined;
}

// --- fairylock ---
SV_HANDLER(Condition, FairyLock, onFieldStart) {
  SV_ADD(c, {part::text("-fieldactivate"), part::text("move: Fairy Lock")});
  return relay::undefined;
}
SV_HANDLER(Condition, FairyLock, onTrapPokemon) {
  try_trap(c, t.pokemon);
  return relay::undefined;
}

// --- fakeout ---
SV_HANDLER(Move, FakeOut, onTry) {
  // onTry(source): the event's target is the user.
  if (mon(c, t.pokemon).active_move_actions > 1) {
    hint(c, "Fake Out only works on your first turn out.");
    return relay::no;
  }
  return relay::undefined;
}

// --- falseswipe ---
SV_HANDLER(Move, FalseSwipe, onDamage) {
  // onDamage(damage, target, source, effect)
  const Pokemon& p = mon(c, t.pokemon);
  if (value.number >= p.hp) return relay::number(p.hp - 1);
  return relay::undefined;
}

// --- fellstinger ---
SV_HANDLER(Move, FellStinger, onAfterMoveSecondarySelf) {
  // onAfterMoveSecondarySelf(pokemon, target, move)
  const Ref pokemon = t.pokemon, target = source;
  if (!target || mon(c, target).fainted || mon(c, target).hp <= 0) boost(c, sparse({{ATK, 3}}), pokemon, pokemon, *c.event.move);
  return relay::undefined;
}

// --- ficklebeam ---
SV_HANDLER(Move, FickleBeam, onBasePower) {
  if (random_chance(c, 3, 10)) {
    attr_last_move(c, "[anim] Fickle Beam All Out");
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Fickle Beam")});
    chain_modify(c, 2);
  }
  return relay::undefined;
}

// --- filletaway ---
SV_HANDLER(Move, FilletAway, onTry) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.hp <= double(p.maxhp) / 2 || p.maxhp == 1) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, FilletAway, onTryHit) {
  // onTryHit(pokemon, target, move)
  ActiveMove& move = *c.event.move;
  if (!boost(c, move.hit.boosts).truthy()) return relay::null;
  move.hit.boosts = SparseBoosts{};
  return relay::undefined;
}
SV_HANDLER(Move, FilletAway, onHit) {
  direct_damage(c, double(mon(c, t.pokemon).maxhp) / 2);
  return relay::undefined;
}

// --- finalgambit ---
SV_HANDLER(Move, FinalGambit, damageCallback) {
  const double damage = mon(c, t.pokemon).hp;
  faint(c, t.pokemon);
  return relay::number(damage);
}

// --- firepledge ---
inline bool is_pledge(Effect e, Move a, Move b) { return e.is(a) || e.is(b); }
SV_HANDLER(Move, FirePledge, basePowerCallback) {
  // basePowerCallback(target, source, move)
  ActiveMove& move = *c.event.move;
  if (is_pledge(move.source_effect, Move::GrassPledge, Move::WaterPledge)) {
    SV_ADD(c, {part::text("-combine")});
    return relay::number(150);
  }
  return relay::number(move.base_power);
}
SV_HANDLER(Move, FirePledge, onPrepareHit) {
  // onPrepareHit(target, source, move). action.maxMove, action.zmove: not in Gen 9.
  Queue& q = c.b.queue;
  for (int i = 0; i < q.size; i++) {
    Action& action = q.list[size_t(i)];
    if (action.move == Move::None || !action.pokemon || !mon(c, action.pokemon).is_active || mon(c, action.pokemon).fainted) continue;
    if (is_ally(action.pokemon, source) && (action.move == Move::GrassPledge || action.move == Move::WaterPledge)) {
      const Ref waiting = action.pokemon;
      prioritize_action(c, &action, effect(c.event.move->id));
      SV_ADD(c, {part::text("-waiting"), part::pokemon(c.b, source), part::pokemon(c.b, waiting)});
      return relay::null;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Move, FirePledge, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.source_effect.is(Move::WaterPledge)) {
    move.type = Type::Water;
    move.force_stab = true;
    move.self = HitEffect{};
    move.self.present = true;
    move.self.side_condition = Condition::WaterPledge;
  }
  if (move.source_effect.is(Move::GrassPledge)) {
    move.type = Type::Fire;
    move.force_stab = true;
    move.hit.side_condition = Condition::FirePledge;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, FirePledge, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Fire Pledge")});
  return relay::undefined;
}
SV_HANDLER(Condition, FirePledge, onResidual) {
  const Ref pokemon = t.pokemon;
  if (!has_type(c, pokemon, Type::Fire)) damage(c, double(mon(c, pokemon).base_maxhp) / 8, pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, FirePledge, onSideEnd) {
  SV_ADD(c, {part::text("-sideend"), part::side_name(t.side), part::text("Fire Pledge")});
  return relay::undefined;
}

// --- firstimpression ---
SV_HANDLER(Move, FirstImpression, onTry) {
  if (mon(c, t.pokemon).active_move_actions > 1) {
    hint(c, "First Impression only works on your first turn out.");
    return relay::no;
  }
  return relay::undefined;
}

// --- flail ---
SV_HANDLER(Move, Flail, basePowerCallback) {
  const Pokemon& p = mon(c, t.pokemon);
  const double ratio = std::max(std::floor(double(p.hp) * 48 / p.maxhp), 1.0);
  int bp;
  if (ratio < 2) bp = 200;
  else if (ratio < 5) bp = 150;
  else if (ratio < 10) bp = 100;
  else if (ratio < 17) bp = 80;
  else if (ratio < 33) bp = 40;
  else bp = 20;
  return relay::number(bp);
}

// --- fling ---
// The onHit that Fling's onPrepareHit gives the move: the flung item's
// `fling.effect`, or for a berry the foe eating it.
inline Relay fling_on_hit(Ctx& c, Relay value, Subject t, Ref source, Effect source_effect) {
  ActiveMove& move = *c.event.move;
  const Item item = move.flung;
  if (!data(item).is_berry) return call(c, {effect(item), Callback::flingEffect}, value, t, source, source_effect);
  const Ref foe = t.pokemon;
  if (SV_SINGLE(c, "Eat", effect(item), &mon(c, source).item_state, on(foe), source, move).truthy()) {
    SV_EVENT(c, "EatItem", on(foe), source, move, relay::effect(effect(item)));
    if (item == Item::LeppaBerry) mon(c, foe).staleness = Staleness::External;
  }
  // `if (item.onEat)`: an onEat that is `false` is none.
  bool on_eat = has(effect(item), Callback::onEat);
  for (const Item berry : {Item::GrepaBerry, Item::HondewBerry, Item::KelpsyBerry, Item::PomegBerry, Item::QualotBerry, Item::TamatoBerry}) {
    if (item == berry) on_eat = false;
  }
  if (on_eat) mon(c, foe).ate_berry = true;
  return relay::undefined;
}
SV_HANDLER(Move, Fling, onPrepareHit) {
  // onPrepareHit(target, source, move)
  ActiveMove& move = *c.event.move;
  if (ignoring_item(c, source, true)) return relay::no;
  const Item item = mon(c, source).item;
  if (!SV_SINGLE(c, "TakeItem", effect(item), &mon(c, source).item_state, on(source), source, move, relay::effect(effect(item))).truthy()) {
    return relay::no;
  }
  const ItemData& d = data(item);
  if (!d.fling.present) return relay::no;
  move.base_power = d.fling.base_power;
  if (d.is_berry) {
    if (has_ability(c, source, Ability::CudChew)) {
      SV_SINGLE(c, "EatItem", effect(mon(c, source).ability), &mon(c, source).ability_state, on(source), source, move, relay::effect(effect(item)));
    }
    move.flung = item;
    move.on_hit = &fling_on_hit;
  } else if (d.fling.effect) {
    move.flung = item;
    move.on_hit = &fling_on_hit;
  } else {
    // `if (!move.secondaries) move.secondaries = []`, whether or not anything
    // is then put in it: Safeguard and the like say nothing of a status they
    // stop for a move "with secondaries" (Gulp Missile's, after a Fling).
    if (!move.n_secondaries) move.empty_secondaries = true;
    HitEffect secondary;
    secondary.present = true;
    if (d.fling.status != Condition::None) {
      secondary.status = d.fling.status;
      if (move.n_secondaries == MAX_SECONDARIES) unported("more secondaries than there is room for");
      move.secondaries[move.n_secondaries++] = secondary;
    } else if (d.fling.volatile_status != Condition::None) {
      secondary.volatile_status = d.fling.volatile_status;
      if (move.n_secondaries == MAX_SECONDARIES) unported("more secondaries than there is room for");
      move.secondaries[move.n_secondaries++] = secondary;
    }
  }
  add_volatile(c, source, Condition::Fling);
  return relay::undefined;
}
SV_HANDLER(Condition, Fling, onUpdate) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  const Item item = p.item;
  set_item(c, pokemon, Item::None);
  p.last_item = item;
  p.used_item_this_turn = true;
  SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, pokemon), part::item(item), part::text("[from] move: Fling")});
  SV_EVENT(c, "AfterUseItem", on(pokemon), {}, {}, relay::effect(effect(item)));
  remove_volatile(c, pokemon, Condition::Fling);
  return relay::undefined;
}

// --- floralhealing ---
SV_HANDLER(Move, FloralHealing, onHit) {
  // onHit(target, source)
  const Ref target = t.pokemon;
  bool success = false;
  if (is_terrain(c, Condition::GrassyTerrain)) {
    success = heal(c, modify(mon(c, target).base_maxhp, 0.667)).truthy();
  } else {
    success = heal(c, std::ceil(mon(c, target).base_maxhp * 0.5)).truthy();
  }
  if (success && !is_ally(target, source)) mon(c, target).staleness = Staleness::External;
  if (!success) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("heal")});
    return relay::not_fail;
  }
  return relay::yes;
}

// --- fly ---
SV_HANDLER(Move, Fly, onTryMove) { return charge_turn(c, t.pokemon, source); }
SV_HANDLER(Condition, Fly, onInvulnerability) {
  // Sky Uppercut and Thousand Arrows are not in Gen 9.
  for (const Move m : {Move::Gust, Move::Twister, Move::Thunder, Move::Hurricane, Move::SmackDown}) {
    if (c.event.move->id == m) return relay::undefined;
  }
  return relay::no;
}
SV_HANDLER(Condition, Fly, onSourceModifyDamage) {
  if (c.event.move->id == Move::Gust || c.event.move->id == Move::Twister) chain_modify(c, 2);
  return relay::undefined;
}

// --- flyingpress ---
SV_HANDLER(Move, FlyingPress, onEffectiveness) {
  // onEffectiveness(typeMod, target, type, move): the type is c.event_type.
  return relay::number(value.number + get_effectiveness(Type::Flying, c.event_type));
}

// --- focusenergy ---
SV_HANDLER(Condition, FocusEnergy, onStart) {
  const Ref target = t.pokemon;
  if (has_volatile(c.b, target, Condition::DragonCheer)) return relay::no;
  // `effect?.id === 'zpower'`: not in Gen 9.
  if (copies_crit_boost(source_effect)) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("move: Focus Energy"), part::text("[silent]")});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("move: Focus Energy")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, FocusEnergy, onModifyCritRatio) { return relay::number(value.number + 2); }

// --- focuspunch ---
SV_HANDLER(Move, FocusPunch, priorityChargeCallback) {
  add_volatile(c, t.pokemon, Condition::FocusPunch);
  return relay::undefined;
}
SV_HANDLER(Move, FocusPunch, beforeMoveCallback) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::FocusPunch);
  if (state && state->lost_focus) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("Focus Punch"), part::text("Focus Punch")});
    return relay::yes;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, FocusPunch, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Focus Punch")});
  return relay::undefined;
}
SV_HANDLER(Condition, FocusPunch, onHit) {
  // onHit(pokemon, source, move)
  if (c.event.move->category != Category::Status) c.effect_state->lost_focus = true;
  return relay::undefined;
}
SV_HANDLER(Condition, FocusPunch, onTryAddVolatile) {
  if (value.effect().is(Condition::Flinch)) return relay::null;
  return relay::undefined;
}

// --- followme ---
SV_HANDLER(Move, FollowMe, onTry) {
  // `this.activePerHalf > 1`: never in singles.
  return relay::no;
}
SV_HANDLER(Condition, FollowMe, onStart) {
  // `effect?.id === 'zpower'`: not in Gen 9.
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Follow Me")});
  return relay::undefined;
}
SV_HANDLER(Condition, FollowMe, onFoeRedirectTarget) {
  // Singles redirects nothing, and Follow Me's onTry fails there.
  unported("Follow Me redirecting a move");
}

// --- forestscurse ---
SV_HANDLER(Move, ForestsCurse, onHit) {
  const Ref target = t.pokemon;
  if (has_type(c, target, Type::Grass)) return relay::no;
  if (!add_type(c, target, Type::Grass)) return relay::no;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("typeadd"), part::text("Grass"), part::text("[from] move: Forest's Curse")});
  return relay::undefined;
}

// --- freezedry ---
SV_HANDLER(Move, FreezeDry, onEffectiveness) {
  if (c.event_type == Type::Water) return relay::number(1);
  return relay::undefined;
}

// --- freezeshock ---
SV_HANDLER(Move, FreezeShock, onTryMove) { return charge_turn(c, t.pokemon, source); }

// --- furycutter ---
SV_HANDLER(Move, FuryCutter, basePowerCallback) {
  // basePowerCallback(pokemon, target, move)
  const Ref pokemon = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (!has_volatile(c.b, pokemon, Condition::FuryCutter) || move.hit_number == 1) add_volatile(c, pokemon, Condition::FuryCutter);
  const EffectState* state = volatile_state(c.b, pokemon, Condition::FuryCutter);
  if (!state) unported("Fury Cutter with no volatile of its own"); // Showdown throws
  return relay::number(clamp_int_range(double(move.base_power) * state->multiplier, 1, 160));
}
SV_HANDLER(Condition, FuryCutter, onStart) {
  c.effect_state->multiplier = 1;
  return relay::undefined;
}
SV_HANDLER(Condition, FuryCutter, onRestart) {
  if (c.effect_state->multiplier < 4) c.effect_state->multiplier <<= 1;
  c.effect_state->duration = 2;
  return relay::undefined;
}

// --- fusionbolt, fusionflare ---
SV_HANDLER(Move, FusionBolt, onBasePower) {
  if (c.b.last_successful_move_this_turn == Move::FusionFlare) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Move, FusionFlare, onBasePower) {
  if (c.b.last_successful_move_this_turn == Move::FusionBolt) chain_modify(c, 2);
  return relay::undefined;
}

// --- futuresight ---
SV_HANDLER(Move, FutureSight, onTry) {
  // onTry(source, target): the event's target is the user.
  const Ref user = t.pokemon, target = source;
  if (!add_slot_condition(c, target.side, Condition::Futuremove).truthy()) return relay::no;
  EffectState* state = slot_condition_state(c.b, target.side, Condition::Futuremove);
  state->move = Move::FutureSight;
  state->source = user;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, user), part::text("move: Future Sight")});
  return relay::not_fail;
}

// --- gastroacid ---
SV_HANDLER(Move, GastroAcid, onTryHit) {
  const Ref target = t.pokemon;
  if (has_flag(mon(c, target).ability, AbilityFlag::Cantsuppress)) return relay::no;
  if (has_item(c, target, Item::AbilityShield)) {
    SV_ADD(c, {part::text("-block"), part::pokemon(c.b, target), part::text("item: Ability Shield")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, GastroAcid, onStart) {
  const Ref pokemon = t.pokemon;
  if (has_item(c, pokemon, Item::AbilityShield)) return relay::no;
  SV_ADD(c, {part::text("-endability"), part::pokemon(c.b, pokemon)});
  SV_SINGLE(c, "End", effect(mon(c, pokemon).ability), &mon(c, pokemon).ability_state, on(pokemon), pokemon, effect(Condition::GastroAcid));
  return relay::undefined;
}
SV_HANDLER(Condition, GastroAcid, onCopy) {
  if (has_flag(mon(c, t.pokemon).ability, AbilityFlag::Cantsuppress)) remove_volatile(c, t.pokemon, Condition::GastroAcid);
  return relay::undefined;
}

// --- glaiverush ---
SV_HANDLER(Condition, GlaiveRush, onStart) {
  SV_ADD(c, {part::text("-singlemove"), part::pokemon(c.b, t.pokemon), part::text("Glaive Rush"), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Condition, GlaiveRush, onAccuracy) { return relay::yes; }
SV_HANDLER(Condition, GlaiveRush, onSourceModifyDamage) {
  chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Condition, GlaiveRush, onBeforeMove) {
  remove_volatile(c, t.pokemon, Condition::GlaiveRush);
  return relay::undefined;
}

// --- grassknot ---
SV_HANDLER(Move, GrassKnot, basePowerCallback) {
  // basePowerCallback(pokemon, target)
  const double weight = get_weight(c, source);
  int bp;
  if (weight >= 2000) bp = 120;
  else if (weight >= 1000) bp = 100;
  else if (weight >= 500) bp = 80;
  else if (weight >= 250) bp = 60;
  else if (weight >= 100) bp = 40;
  else bp = 20;
  return relay::number(bp);
}
SV_HANDLER(Move, GrassKnot, onTryHit) {
  // onTryHit(target, source, move). Nothing Dynamaxes in Gen 9.
  if (has_volatile(c.b, t.pokemon, Condition::Dynamax)) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source), part::text("move: Grass Knot"), part::text("[from] Dynamax")});
    attr_last_move(c, "[still]");
    return relay::null;
  }
  return relay::undefined;
}

} // namespace sv
