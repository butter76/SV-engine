// Handlers of the moves, and the conditions they carry (data/moves.ts), from `grasspledge` to `magicroom`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// A condition by its id, for one the tables may not have: Condition::None if
// there is none.
constexpr Condition moves_3_condition_by_id(std::string_view id) {
  for (int i = 1; i < CONDITIONS; i++) {
    if (CONDITION_NAMES[i].id == id) return Condition(i);
  }
  return Condition::None;
}

// --- grasspledge ---
SV_HANDLER(Move, GrassPledge, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  const std::string_view from = id_of(move.source_effect);
  if (move.source_effect && (from == "waterpledge" || from == "firepledge")) {
    SV_ADD(c, {part::text("-combine")});
    return relay::number(150);
  }
  return relay::number(move.base_power);
}
SV_HANDLER(Move, GrassPledge, onPrepareHit) {
  // onPrepareHit(target, source, move). In singles the one ally of the user
  // that can have an action queued is the user itself, when Instruct made it
  // use this move before the one it chose.
  const ActiveMove& move = *c.event.move;
  Queue& q = c.b.queue;
  for (int i = 0; i < q.size; i++) {
    Action& action = q.list[size_t(i)];
    if (action.move == Move::None || !action.pokemon || !mon(c, action.pokemon).is_active || mon(c, action.pokemon).fainted) continue;
    if (is_ally(action.pokemon, source) && (action.move == Move::WaterPledge || action.move == Move::FirePledge)) {
      const Ref waiting = action.pokemon;
      prioritize_action(c, &action, effect(move.id));
      SV_ADD(c, {part::text("-waiting"), part::pokemon(c.b, source), part::pokemon(c.b, waiting)});
      return relay::null;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Move, GrassPledge, onModifyMove) {
  ActiveMove& move = *c.event.move;
  const std::string_view from = move.source_effect ? id_of(move.source_effect) : std::string_view();
  if (from == "waterpledge") {
    move.type = Type::Grass;
    move.force_stab = true;
    move.hit.side_condition = Condition::GrassPledge;
  }
  if (from == "firepledge") {
    move.type = Type::Fire;
    move.force_stab = true;
    move.hit.side_condition = Condition::FirePledge;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, GrassPledge, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Grass Pledge")});
  return relay::undefined;
}
SV_HANDLER(Condition, GrassPledge, onSideEnd) {
  SV_ADD(c, {part::text("-sideend"), part::side_name(t.side), part::text("Grass Pledge")});
  return relay::undefined;
}
SV_HANDLER(Condition, GrassPledge, onModifySpe) {
  chain_modify(c, 0.25);
  return relay::undefined;
}

// --- grassyglide ---
SV_HANDLER(Move, GrassyGlide, onModifyPriority) {
  // onModifyPriority(priority, source, target, move): the event's target is the user.
  if (is_terrain(c, Condition::GrassyTerrain) && is_grounded(c, t.pokemon) > 0) return relay::number(value.number + 1);
  return relay::undefined;
}

// --- grassyterrain ---
SV_HANDLER(Condition, GrassyTerrain, durationCallback) {
  // durationCallback(source, effect): called with the source as its target too.
  if (t.pokemon && has_item(c, t.pokemon, Item::TerrainExtender)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, GrassyTerrain, onBasePower) {
  // onBasePower(basePower, attacker, defender, move)
  const Ref attacker = t.pokemon, defender = source;
  const ActiveMove& move = *c.event.move;
  const std::string_view id = id_of(effect(move.id));
  if ((id == "earthquake" || id == "bulldoze" || id == "magnitude") && is_grounded(c, defender) > 0 && !is_semi_invulnerable(c, defender)) {
    chain_modify(c, 0.5);
    return relay::undefined;
  }
  if (move.type == Type::Grass && is_grounded(c, attacker) > 0) {
    chain_modify(c, 5325, 4096);
    return relay::undefined;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, GrassyTerrain, onFieldStart) {
  if (source_effect.is_ability()) {
    SV_ADD(c, {part::text("-fieldstart"), part::text("move: Grassy Terrain"), part::tagged("[from] ability: ", part::name(source_effect)),
            part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-fieldstart"), part::text("move: Grassy Terrain")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, GrassyTerrain, onResidual) {
  const Ref pokemon = t.pokemon;
  if (is_grounded(c, pokemon) > 0 && !is_semi_invulnerable(c, pokemon)) heal(c, double(mon(c, pokemon).base_maxhp) / 16, pokemon, pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, GrassyTerrain, onFieldEnd) {
  SV_ADD(c, {part::text("-fieldend"), part::text("move: Grassy Terrain")});
  return relay::undefined;
}

// --- gravapple ---
SV_HANDLER(Move, GravApple, onBasePower) {
  if (pseudo_weather_state(c.b, effect(Condition::Gravity))) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- gravity ---
SV_HANDLER(Condition, Gravity, durationCallback) {
  // Persistent is an ability Gen 9 does not have.
  return relay::number(5);
}
SV_HANDLER(Condition, Gravity, onFieldStart) {
  // Persistent is an ability Gen 9 does not have.
  SV_ADD(c, {part::text("-fieldstart"), part::text("move: Gravity")});
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref pokemon = actives[size_t(i)];
    bool applies = false;
    if (remove_volatile(c, pokemon, Condition::Bounce) || remove_volatile(c, pokemon, Condition::Fly)) {
      applies = true;
      cancel_move(c.b, pokemon);
      remove_volatile(c, pokemon, Condition::Twoturnmove);
    }
    if (const EffectState* sky_drop = volatile_state(c.b, pokemon, Condition::SkyDrop)) {
      // Sky Drop is not a move of Gen 9, so nothing has this volatile.
      applies = true;
      cancel_move(c.b, pokemon);
      if (sky_drop->source) {
        const EffectState* two_turn = volatile_state(c.b, pokemon, Condition::Twoturnmove);
        if (!two_turn) unported("Gravity on a Sky Drop with no two-turn move");
        SV_ADD(c, {part::text("-end"), part::pokemon(c.b, two_turn->source), part::text("Sky Drop"), part::text("[interrupt]")});
      }
      remove_volatile(c, pokemon, Condition::SkyDrop);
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
    if (applies) SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("move: Gravity")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Gravity, onModifyAccuracy) {
  if (!value.is_number()) return relay::undefined;
  chain_modify(c, 6840, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, Gravity, onDisableMove) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  for (int i = 0; i < p.moves; i++) {
    if (has_flag(p.move_slots[size_t(i)].id, MoveFlag::Gravity)) disable_move(c, pokemon, p.move_slots[size_t(i)].id);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Gravity, onBeforeMove) {
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Gravity)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Gravity"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Gravity, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Gravity)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Gravity"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Gravity, onFieldEnd) {
  SV_ADD(c, {part::text("-fieldend"), part::text("move: Gravity")});
  return relay::undefined;
}

// --- growth ---
SV_HANDLER(Move, Growth, onModifyMove) {
  const Condition weather = effective_weather(c, t.pokemon);
  if (weather == Condition::Sunnyday || weather == Condition::Desolateland) c.event.move->hit.boosts = sparse({{ATK, 2}, {SPA, 2}});
  return relay::undefined;
}

// --- guardsplit ---
SV_HANDLER(Move, GuardSplit, onHit) {
  Pokemon& target = mon(c, t.pokemon);
  Pokemon& user = mon(c, source);
  const uint16_t newdef = uint16_t(std::floor(double(target.stored_stats.def + user.stored_stats.def) / 2));
  target.stored_stats.def = newdef;
  user.stored_stats.def = newdef;
  const uint16_t newspd = uint16_t(std::floor(double(target.stored_stats.spd + user.stored_stats.spd) / 2));
  target.stored_stats.spd = newspd;
  user.stored_stats.spd = newspd;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Guard Split"), part::of(c.b, t.pokemon)});
  return relay::undefined;
}

// --- guardswap ---
SV_HANDLER(Move, GuardSwap, onHit) {
  const Ref target = t.pokemon;
  SparseBoosts target_boosts, source_boosts;
  for (const int stat : {DEF, SPD}) {
    target_boosts.set(stat, mon(c, target).boosts[stat]);
    source_boosts.set(stat, mon(c, source).boosts[stat]);
  }
  set_boost(c, source, target_boosts);
  set_boost(c, target, source_boosts);
  SV_ADD(c, {part::text("-swapboost"), part::pokemon(c.b, source), part::pokemon(c.b, target), part::text("def, spd"),
          part::text("[from] move: Guard Swap")});
  return relay::undefined;
}

// --- gyroball ---
SV_HANDLER(Move, GyroBall, basePowerCallback) {
  // basePowerCallback(pokemon, target)
  const double target_speed = get_stat(c, source, Stat::Spe);
  const double user_speed = get_stat(c, t.pokemon, Stat::Spe);
  double power = std::floor(25 * target_speed / user_speed) + 1;
  if (!std::isfinite(power)) power = 1;
  if (power > 150) power = 150;
  return relay::number(power);
}

// --- happyhour ---
// A move that targets a side is never asked its onTryHit (spreadMoveHit asks
// its onTryHitSide), so this does not run.
SV_HANDLER(Move, HappyHour, onTryHit) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Happy Hour")});
  return relay::undefined;
}

// --- hardpress ---
SV_HANDLER(Move, HardPress, basePowerCallback) {
  const double hp = mon(c, source).hp;
  const double max_hp = mon(c, source).maxhp;
  const double bp = std::floor(std::floor((100 * (100 * std::floor(hp * 4096 / max_hp)) + 2048 - 1) / 4096) / 100);
  return relay::number(bp ? bp : 1);
}

// --- haze ---
SV_HANDLER(Move, Haze, onHitField) {
  SV_ADD(c, {part::text("-clearallboost")});
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) clear_boosts(c, actives[size_t(i)]);
  return relay::undefined;
}

// --- healbell ---
SV_HANDLER(Move, HealBell, onHit) {
  const Ref target = t.pokemon;
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Heal Bell")});
  bool success = false;
  // target.side.pokemon, in its order; singles has no ally side.
  const Side& side = c.b.sides[target.side];
  for (int position = 0; position < side.size; position++) {
    const Ref ally{target.side, index_at(side, position)};
    if (ally != source && !suppressing_ability(c, ally)) {
      if (has_ability(c, ally, Ability::Soundproof)) {
        SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, ally), part::text("[from] ability: Soundproof")});
        continue;
      }
      if (has_ability(c, ally, Ability::GoodAsGold)) {
        SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, ally), part::text("[from] ability: Good as Gold")});
        continue;
      }
    }
    if (cure_status(c, ally)) success = true;
  }
  return relay::boolean(success);
}

// --- healingwish ---
SV_HANDLER(Move, HealingWish, onTryHit) {
  // onTryHit(source): the move targets its user.
  if (!can_switch(c.b, t.pokemon.side)) {
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon)});
    return relay::not_fail;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, HealingWish, onSwitchIn) {
  SV_SINGLE(c, "Swap", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Condition, HealingWish, onSwap) {
  const Ref target = t.pokemon;
  Pokemon& p = mon(c, target);
  if (!p.fainted && (p.hp < p.maxhp || p.status != Condition::None)) {
    heal_pokemon(c, target, p.maxhp);
    clear_status(c, target);
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), part::health(c.b, target), part::text("[from] move: Healing Wish")});
    remove_slot_condition(c, target.side, Condition::HealingWish);
  }
  return relay::undefined;
}

// --- healpulse ---
SV_HANDLER(Move, HealPulse, onHit) {
  const Ref target = t.pokemon;
  bool success = false;
  if (has_ability(c, source, Ability::MegaLauncher)) {
    success = heal(c, modify(mon(c, target).base_maxhp, 0.75)).truthy();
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

// --- heartswap ---
SV_HANDLER(Move, HeartSwap, onHit) {
  const Ref target = t.pokemon;
  const SparseBoosts target_boosts = sparse(mon(c, target).boosts);
  const SparseBoosts source_boosts = sparse(mon(c, source).boosts);
  set_boost(c, target, source_boosts);
  set_boost(c, source, target_boosts);
  SV_ADD(c, {part::text("-swapboost"), part::pokemon(c.b, source), part::pokemon(c.b, target), part::text("[from] move: Heart Swap")});
  return relay::undefined;
}

// --- heatcrash, heavyslam ---
inline Relay moves_3_weight_ratio_power(Ctx& c, Ref pokemon, Ref target) {
  const double target_weight = get_weight(c, target);
  const double pokemon_weight = get_weight(c, pokemon);
  double bp;
  if (pokemon_weight >= target_weight * 5) bp = 120;
  else if (pokemon_weight >= target_weight * 4) bp = 100;
  else if (pokemon_weight >= target_weight * 3) bp = 80;
  else if (pokemon_weight >= target_weight * 2) bp = 60;
  else bp = 40;
  return relay::number(bp);
}
// onTryHit(target, pokemon, move) of the moves that fail against a Dynamaxed
// target, which Gen 9 has none of.
inline Relay moves_3_fail_on_dynamax(Ctx& c, Ref target, Ref pokemon) {
  if (has_volatile(c.b, target, Condition::Dynamax)) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("Dynamax")});
    attr_last_move(c, "[still]");
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Move, HeatCrash, basePowerCallback) { return moves_3_weight_ratio_power(c, t.pokemon, source); }
SV_HANDLER(Move, HeatCrash, onTryHit) { return moves_3_fail_on_dynamax(c, t.pokemon, source); }
SV_HANDLER(Move, HeavySlam, basePowerCallback) { return moves_3_weight_ratio_power(c, t.pokemon, source); }
SV_HANDLER(Move, HeavySlam, onTryHit) { return moves_3_fail_on_dynamax(c, t.pokemon, source); }

// --- helpinghand: its target is an ally, which singles has none of ---
SV_HANDLER(Move, HelpingHand, onTryHit) {
  if (!mon(c, t.pokemon).newly_switched && !will_move(c.b, t.pokemon)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, HelpingHand, onStart) {
  c.effect_state->multiplier_real = 1.5;
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Helping Hand"), part::of(c.b, source)});
  return relay::undefined;
}
SV_HANDLER(Condition, HelpingHand, onRestart) {
  c.effect_state->multiplier_real *= 1.5;
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Helping Hand"), part::of(c.b, source)});
  return relay::undefined;
}
SV_HANDLER(Condition, HelpingHand, onBasePower) {
  chain_modify(c, c.effect_state->multiplier_real);
  return relay::undefined;
}

// --- hex ---
SV_HANDLER(Move, Hex, basePowerCallback) {
  // basePowerCallback(pokemon, target, move)
  const ActiveMove& move = *c.event.move;
  if (mon(c, source).status != Condition::None || has_ability(c, source, Ability::Comatose)) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- highjumpkick ---
SV_HANDLER(Move, HighJumpKick, onMoveFail) {
  // onMoveFail(target, source, move). The damage is from
  // `this.dex.conditions.get('High Jump Kick')`: the move carries no
  // condition, so Showdown makes an empty one named for the id, which the log
  // writes as `[from] highjumpkick`. The tables have such made-up conditions
  // only where tools/gen_tables.cjs lists them (MADE_UP).
  constexpr Condition crash = moves_3_condition_by_id("highjumpkick");
  if (crash == Condition::None) unported("High Jump Kick's crash: no condition `highjumpkick` in the tables (tools/gen_tables.cjs MADE_UP)");
  damage(c, double(mon(c, source).base_maxhp) / 2, source, source, effect(crash));
  return relay::undefined;
}
// --- hurricane ---
SV_HANDLER(Move, Hurricane, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  if (!source) return relay::undefined;
  switch (effective_weather(c, source)) {
  case Condition::Raindance:
  case Condition::Primordialsea: c.event.move->accuracy = 0; break; // true
  case Condition::Sunnyday:
  case Condition::Desolateland: c.event.move->accuracy = 50; break;
  default: break;
  }
  return relay::undefined;
}

// --- hyperspacefury ---
SV_HANDLER(Move, HyperspaceFury, onTry) {
  // onTry(source): the event's target is the user.
  const Ref user = t.pokemon;
  const Species species = mon(c, user).species;
  if (species == Species::HoopaUnbound) return relay::undefined;
  hint(c, "Only a Pokemon whose form is Hoopa Unbound can use this move.");
  if (species == Species::Hoopa) {
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Hyperspace Fury"), part::text("[forme]")});
    return relay::null;
  }
  attr_last_move(c, "[still]");
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Hyperspace Fury")});
  return relay::null;
}

// --- iceburn ---
SV_HANDLER(Move, IceBurn, onTryMove) {
  // onTryMove(attacker, defender, move)
  const Ref attacker = t.pokemon, defender = source;
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}

// --- icespinner ---
SV_HANDLER(Move, IceSpinner, onAfterHit) {
  clear_terrain(c);
  return relay::undefined;
}
SV_HANDLER(Move, IceSpinner, onAfterSubDamage) {
  // onAfterSubDamage(damage, target, source)
  if (mon(c, source).hp) clear_terrain(c);
  return relay::undefined;
}

// --- imprison ---
SV_HANDLER(Condition, Imprison, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("move: Imprison")});
  return relay::undefined;
}
SV_HANDLER(Condition, Imprison, onFoeDisableMove) {
  const Ref pokemon = t.pokemon;
  const Pokemon& imprisoner = mon(c, c.effect_state->source);
  for (int i = 0; i < imprisoner.moves; i++) {
    const Move id = imprisoner.move_slots[size_t(i)].id;
    if (id == Move::Struggle) continue;
    disable_move(c, pokemon, id, true);
  }
  mon(c, pokemon).maybe_disabled = true;
  return relay::undefined;
}
SV_HANDLER(Condition, Imprison, onFoeBeforeMove) {
  // onFoeBeforeMove(attacker, defender, move)
  const ActiveMove& move = *c.event.move;
  if (move.id != Move::Struggle && has_move(c.b, c.effect_state->source, move.id)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Imprison"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}

// --- incinerate ---
SV_HANDLER(Move, Incinerate, onHit) {
  // onHit(pokemon, source)
  const Ref pokemon = t.pokemon;
  const Item item = mon(c, pokemon).item;
  if ((data(item).is_berry || data(item).is_gem) && take_item(c, pokemon, source) != Item::None) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, pokemon), part::item(item), part::text("[from] move: Incinerate")});
  }
  return relay::undefined;
}

// --- infernalparade ---
SV_HANDLER(Move, InfernalParade, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  if (mon(c, source).status != Condition::None || has_ability(c, source, Ability::Comatose)) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- ingrain ---
SV_HANDLER(Condition, Ingrain, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("move: Ingrain")});
  return relay::undefined;
}
SV_HANDLER(Condition, Ingrain, onResidual) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}
SV_HANDLER(Condition, Ingrain, onTrapPokemon) {
  try_trap(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, Ingrain, onDragOut) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Ingrain")});
  return relay::null;
}

// --- instruct ---
SV_HANDLER(Move, Instruct, onHit) {
  const Ref target = t.pokemon;
  const Pokemon& p = mon(c, target);
  if (p.last_move == Move::None || has_volatile(c.b, target, Condition::Dynamax)) return relay::no;
  const Move last_move = p.last_move;
  const MoveSlot* move_slot = get_move_data(c.b, target, last_move);
  if (has_flag(last_move, MoveFlag::Failinstruct) || has_flag(last_move, MoveFlag::Charge) || has_flag(last_move, MoveFlag::Recharge) ||
      has_volatile(c.b, target, Condition::BeakBlast) || has_volatile(c.b, target, Condition::FocusPunch) ||
      has_volatile(c.b, target, Condition::ShellTrap) || (move_slot && move_slot->pp <= 0)) {
    return relay::no;
  }
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, target), part::text("move: Instruct"), part::of(c.b, source)});
  // prioritizeAction(resolveAction({...})[0]): the action is not in the
  // queue, so it is only put at its front.
  ResolvedActions resolved;
  Action instructed{.choice = Choice::Move, .pokemon = target, .move = last_move, .target_loc = p.last_move_target_loc};
  resolve_action(c, instructed, resolved);
  Action action = resolved[0];
  action.source_effect = Effect{};
  action.order = 3;
  push(c.b.queue, action, 0);
  return relay::undefined;
}

// --- ivycudgel ---
SV_HANDLER(Move, IvyCudgel, onPrepareHit) {
  const ActiveMove& move = *c.event.move;
  if (move.type != Type::Grass) attr_last_move(c, part::tagged("[anim] Ivy Cudgel ", part::type(move.type)));
  return relay::undefined;
}
SV_HANDLER(Move, IvyCudgel, onModifyType) {
  // onModifyType(move, pokemon)
  ActiveMove& move = *c.event.move;
  switch (mon(c, t.pokemon).species) {
  case Species::OgerponWellspring:
  case Species::OgerponWellspringTera: move.type = Type::Water; break;
  case Species::OgerponHearthflame:
  case Species::OgerponHearthflameTera: move.type = Type::Fire; break;
  case Species::OgerponCornerstone:
  case Species::OgerponCornerstoneTera: move.type = Type::Rock; break;
  default: break;
  }
  return relay::undefined;
}

// --- jawlock ---
SV_HANDLER(Move, JawLock, onHit) {
  // onHit(target, source, move)
  ActiveMove& move = *c.event.move;
  add_volatile(c, source, Condition::Trapped, t.pokemon, move, Condition::Trapper);
  add_volatile(c, t.pokemon, Condition::Trapped, source, move, Condition::Trapper);
  return relay::undefined;
}

// --- judgment ---
SV_HANDLER(Move, Judgment, onModifyType) {
  // onModifyType(move, pokemon): the type of the user's Plate (`item.onPlate`).
  if (ignoring_item(c, t.pokemon)) return relay::undefined;
  const Item item = mon(c, t.pokemon).item;
  if (has(effect(item), Callback::onPlate)) c.event.move->type = call(c, {effect(item), Callback::onPlate}, relay::undefined, t, {}, {}).type();
  return relay::undefined;
}

// --- junglehealing, lunarblessing ---
SV_HANDLER(Move, JungleHealing, onHit) {
  const Ref pokemon = t.pokemon;
  const bool success = heal(c, modify(mon(c, pokemon).maxhp, 0.25)).truthy();
  return relay::boolean(cure_status(c, pokemon) || success);
}
SV_HANDLER(Move, LunarBlessing, onHit) {
  const Ref pokemon = t.pokemon;
  const bool success = heal(c, modify(mon(c, pokemon).maxhp, 0.25)).truthy();
  return relay::boolean(cure_status(c, pokemon) || success);
}

// --- knockoff ---
SV_HANDLER(Move, KnockOff, onBasePower) {
  // onBasePower(basePower, source, target, move): the event's target is the user.
  const Ref target = source;
  ActiveMove& move = *c.event.move;
  const Item item = mon(c, target).item;
  if (!SV_SINGLE(c, "TakeItem", effect(item), &mon(c, target).item_state, on(target), target, move, relay::effect(effect(item))).truthy()) {
    return relay::undefined;
  }
  if (item != Item::None) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Move, KnockOff, onAfterHit) {
  // onAfterHit(target, source)
  const Ref target = t.pokemon;
  const Item item = take_item(c, target);
  if (item != Item::None) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, target), part::item(item), part::text("[from] move: Knock Off"), part::of(c.b, source)});
  }
  return relay::undefined;
}

// --- lashout ---
SV_HANDLER(Move, LashOut, onBasePower) {
  // onBasePower(basePower, source): the user.
  if (mon(c, t.pokemon).stats_lowered_this_turn) chain_modify(c, 2);
  return relay::undefined;
}

// --- lastresort ---
SV_HANDLER(Move, LastResort, onTry) {
  // onTry(source): the event's target is the user.
  const Pokemon& p = mon(c, t.pokemon);
  if (p.moves < 2) return relay::no; // Last Resort fails unless the user knows at least 2 moves
  bool has_last_resort = false;
  for (int i = 0; i < p.moves; i++) {
    const MoveSlot& slot = p.move_slots[size_t(i)];
    if (slot.id == Move::LastResort) {
      has_last_resort = true; // Last Resort must be one of the known moves
      continue;
    }
    if (!slot.used) return relay::no;
  }
  return relay::boolean(has_last_resort);
}

// --- lastrespects ---
SV_HANDLER(Move, LastRespects, basePowerCallback) {
  return relay::number(50 + 50 * c.b.sides[t.pokemon.side].total_fainted);
}

// --- leechseed ---
SV_HANDLER(Condition, LeechSeed, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("move: Leech Seed")});
  return relay::undefined;
}
SV_HANDLER(Condition, LeechSeed, onResidual) {
  const Ref pokemon = t.pokemon;
  // getAtSlot(sourceSlot): whatever is in the slot the source was in.
  const EffectState* state = volatile_state(c.b, pokemon, Condition::LeechSeed);
  const Ref target = state->source_slot < 0 ? Ref{} : active_of(c.b, state->source_slot);
  if (!target || mon(c, target).fainted || mon(c, target).hp <= 0) return relay::undefined;
  const Relay dealt = damage(c, double(mon(c, pokemon).base_maxhp) / 8, pokemon, target);
  if (dealt.truthy()) heal(c, dealt.number, target, pokemon);
  return relay::undefined;
}
SV_HANDLER(Move, LeechSeed, onTryImmunity) { return relay::boolean(!has_type(c, t.pokemon, Type::Grass)); }

// --- lightscreen ---
SV_HANDLER(Condition, LightScreen, durationCallback) {
  // durationCallback(target, source, effect)
  if (source && has_item(c, source, Item::LightClay)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, LightScreen, onAnyModifyDamage) {
  // onAnyModifyDamage(damage, source, target, move): the event's target is
  // the attacker and its source the defender.
  const Ref attacker = t.pokemon, defender = source;
  ActiveMove& move = *c.event.move;
  if (defender != attacker && c.effect_state->target_side == defender.side && move.category == Category::Special) {
    if (!move.hit_data_of(defender).crit && !move.infiltrates) {
      // One Pokémon a side: never the 2732/4096 of doubles.
      chain_modify(c, 0.5);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Condition, LightScreen, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Light Screen")});
  return relay::undefined;
}
SV_HANDLER(Condition, LightScreen, onSideEnd) {
  SV_ADD(c, {part::text("-sideend"), part::side_name(t.side), part::text("move: Light Screen")});
  return relay::undefined;
}

// --- lockon ---
SV_HANDLER(Move, LockOn, onTryHit) {
  if (has_volatile(c.b, source, Condition::LockOn)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, LockOn, onHit) {
  add_volatile(c, source, Condition::LockOn, t.pokemon);
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Lock-On"), part::of(c.b, t.pokemon)});
  return relay::undefined;
}
SV_HANDLER(Condition, LockOn, onSourceInvulnerability) {
  // onSourceInvulnerability(target, source, move)
  if (c.event.move && source == holder(c) && t.pokemon == c.effect_state->source) return relay::number(0);
  return relay::undefined;
}
SV_HANDLER(Condition, LockOn, onSourceAccuracy) {
  // onSourceAccuracy(accuracy, target, source, move)
  if (c.event.move && source == holder(c) && t.pokemon == c.effect_state->source) return relay::yes;
  return relay::undefined;
}

// --- lowkick ---
SV_HANDLER(Move, LowKick, basePowerCallback) {
  // basePowerCallback(pokemon, target)
  const double target_weight = get_weight(c, source);
  double bp;
  if (target_weight >= 2000) bp = 120;
  else if (target_weight >= 1000) bp = 100;
  else if (target_weight >= 500) bp = 80;
  else if (target_weight >= 250) bp = 60;
  else if (target_weight >= 100) bp = 40;
  else bp = 20;
  return relay::number(bp);
}
SV_HANDLER(Move, LowKick, onTryHit) { return moves_3_fail_on_dynamax(c, t.pokemon, source); }

// --- lunardance ---
SV_HANDLER(Move, LunarDance, onTryHit) {
  // onTryHit(source): the move targets its user.
  if (!can_switch(c.b, t.pokemon.side)) {
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon)});
    return relay::not_fail;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, LunarDance, onSwitchIn) {
  SV_SINGLE(c, "Swap", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Condition, LunarDance, onSwap) {
  const Ref target = t.pokemon;
  Pokemon& p = mon(c, target);
  bool pp_missing = false;
  for (int i = 0; i < p.moves; i++) pp_missing |= p.move_slots[size_t(i)].pp < p.move_slots[size_t(i)].maxpp;
  if (!p.fainted && (p.hp < p.maxhp || p.status != Condition::None || pp_missing)) {
    heal_pokemon(c, target, p.maxhp);
    clear_status(c, target);
    for (int i = 0; i < p.moves; i++) p.move_slots[size_t(i)].pp = p.move_slots[size_t(i)].maxpp;
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), part::health(c.b, target), part::text("[from] move: Lunar Dance")});
    remove_slot_condition(c, target.side, Condition::LunarDance);
  }
  return relay::undefined;
}

// --- magicpowder ---
SV_HANDLER(Move, MagicPowder, onHit) {
  const Ref target = t.pokemon;
  const TypeList types = get_types(c, target);
  if ((types.n == 1 && types.list[0] == Type::Psychic) || !set_type(c, target, types_of({Type::Psychic}))) return relay::no;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("typechange"), part::text("Psychic")});
  return relay::undefined;
}

// --- magicroom ---
SV_HANDLER(Condition, MagicRoom, durationCallback) {
  // Persistent is an ability Gen 9 does not have.
  return relay::number(5);
}
SV_HANDLER(Condition, MagicRoom, onFieldStart) {
  // onFieldStart(target, source). Persistent is an ability Gen 9 does not have.
  SV_ADD(c, {part::text("-fieldstart"), part::text("move: Magic Room"), part::of(c.b, source)});
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    Pokemon& p = mon(c, actives[size_t(i)]);
    SV_SINGLE(c, "End", effect(p.item), &p.item_state, on(actives[size_t(i)]));
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MagicRoom, onFieldRestart) {
  remove_pseudo_weather(c, effect(Condition::MagicRoom));
  return relay::undefined;
}
SV_HANDLER(Condition, MagicRoom, onFieldEnd) {
  SV_ADD(c, {part::text("-fieldend"), part::text("move: Magic Room"), part::of(c.b, c.effect_state->source)});
  return relay::undefined;
}

// --- kingsshield: the volatile of King's Shield, a move Gen 9 does not have ---
// Battle.checkMoveBypassesProtect, without what a Z-Move or a Max Move does.
inline bool moves_3_check_move_bypasses_protect(Ctx& c, ActiveMove& move, Ref attacker, Ref defender, bool block_status = true) {
  if ((move.category != Category::Status || block_status) && move.has_flag(MoveFlag::Protect) &&
      SV_EVENT(c, "HitProtect", on(attacker), defender, move).truthy()) {
    return false;
  }
  return true;
}
SV_HANDLER(Condition, KingsShield, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, KingsShield, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (moves_3_check_move_bypasses_protect(c, move, source, target, false)) return relay::undefined;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  if (const EffectState* lockedmove = volatile_state(c.b, source, Condition::Lockedmove)) {
    // Outrage counter is reset
    if (lockedmove->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
  if (check_move_makes_contact(c, move, source, target)) {
    // The drop is by `getActiveMove("King's Shield")`, a move the tables do not have.
    unported("King's Shield lowering Attack: not a move of Gen 9");
  }
  return relay::not_fail;
}
SV_HANDLER(Condition, KingsShield, onHit) {
  // Only a Z-Move or a Max Move that made contact: neither is in Gen 9.
  return relay::undefined;
}

// --- healblock: the volatile Psychic Noise gives; Heal Block is not a move of Gen 9 ---
SV_HANDLER(Condition, HealBlock, durationCallback) {
  // durationCallback(target, source, effect). Persistent is an ability Gen 9
  // does not have.
  if (source_effect.is(Move::PsychicNoise)) return relay::number(2);
  return relay::number(5);
}
SV_HANDLER(Condition, HealBlock, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("move: Heal Block")});
  mon(c, source).move_this_turn_result = MoveResult::True;
  return relay::undefined;
}
SV_HANDLER(Condition, HealBlock, onDisableMove) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  for (int i = 0; i < p.moves; i++) {
    if (has_flag(p.move_slots[size_t(i)].id, MoveFlag::Heal)) disable_move(c, pokemon, p.move_slots[size_t(i)].id);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, HealBlock, onBeforeMove) {
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Heal)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Heal Block"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, HealBlock, onModifyMove) {
  // onModifyMove(move, pokemon)
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Heal)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Heal Block"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, HealBlock, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("move: Heal Block")});
  return relay::undefined;
}
SV_HANDLER(Condition, HealBlock, onTryHeal) {
  // onTryHeal(damage, target, source, effect). (The first test is of Z-Power.)
  const Ref target = t.pokemon;
  if (source && target != source && mon(c, target).hp != mon(c, target).maxhp && source_effect.is(Move::PollenPuff)) {
    attr_last_move(c, "[still]");
    // Heal Block effect is active on the target
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, source), part::text("move: Heal Block"), part::move(Move::PollenPuff)});
    return relay::null;
  }
  return relay::no;
}
SV_HANDLER(Condition, HealBlock, onRestart) {
  // onRestart(target, source, effect)
  if (source_effect.is(Move::PsychicNoise)) return relay::undefined;
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::text("move: Heal Block")}); // Succeeds to suppress downstream messages
  if (mon(c, source).move_this_turn_result != MoveResult::True) mon(c, source).move_this_turn_result = MoveResult::False;
  return relay::undefined;
}

// --- iceball: the volatile of Ice Ball, a move Gen 9 does not have ---
SV_HANDLER(Condition, IceBall, onLockMove) {
  // onLockMove: 'iceball', which the tables have no move for.
  unported("Ice Ball's lock: not a move of Gen 9");
}
SV_HANDLER(Condition, IceBall, onStart) {
  c.effect_state->hit_count = 0;
  c.effect_state->contact_hit_count = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, IceBall, onResidual) {
  if (mon(c, t.pokemon).last_move == Move::Struggle) delete_volatile(c, t.pokemon, Condition::IceBall);
  return relay::undefined;
}

// --- holdback: a move no set can have, which Metronome still calls ---
SV_HANDLER(Move, HoldBack, onDamage) {
  // onDamage(damage, target, source, effect)
  const Pokemon& p = mon(c, t.pokemon);
  if (value.number >= p.hp) return relay::number(p.hp - 1);
  return relay::undefined;
}

} // namespace sv
