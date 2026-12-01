// Handlers of the moves, and the conditions they carry (data/moves.ts), from `acrobatics` to `dig`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// --- acrobatics ---
SV_HANDLER(Move, Acrobatics, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  if (mon(c, t.pokemon).item == Item::None) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- acupressure ---
SV_HANDLER(Move, Acupressure, onHit) {
  const Pokemon& target = mon(c, t.pokemon);
  std::array<int, BOOST_STATS> stats{};
  uint32_t n = 0;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (target.boosts[stat] < 6) stats[n++] = stat;
  }
  if (!n) return relay::no;
  const int random_stat = stats[random(c, n)];
  boost(c, sparse({{random_stat, 2}}));
  return relay::undefined;
}

// --- afteryou ---
SV_HANDLER(Move, AfterYou, onHit) {
  // `if (this.activePerHalf === 1) return false;`: singles. What follows
  // (the target's action goes first) needs a second active Pokémon.
  return relay::no;
}

// --- alluringvoice ---
SV_HANDLER(Move, AlluringVoice, secondaryOnHit) {
  if (t.pokemon && mon(c, t.pokemon).stats_raised_this_turn) add_volatile(c, t.pokemon, Condition::Confusion, source, *c.event.move);
  return relay::undefined;
}

// --- allyswitch ---
SV_HANDLER(Move, AllySwitch, onPrepareHit) { return add_volatile(c, t.pokemon, Condition::AllySwitch); }
SV_HANDLER(Move, AllySwitch, onHit) {
  // In singles `success` is false at once: there is no ally to change places
  // with, and so no swapPosition.
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::text("move: Ally Switch")});
  attr_last_move(c, "[still]");
  return relay::not_fail;
}
SV_HANDLER(Condition, AllySwitch, onStart) {
  c.effect_state->counter = 3;
  return relay::undefined;
}
SV_HANDLER(Condition, AllySwitch, onRestart) {
  const int counter = c.effect_state->counter ? c.effect_state->counter : 1;
  const bool success = random_chance(c, 1, uint32_t(counter));
  if (!success) {
    delete_volatile(c, t.pokemon, Condition::AllySwitch);
    return relay::no;
  }
  if (c.effect_state->counter < data(c.effect.condition()).counter_max) c.effect_state->counter *= 3;
  c.effect_state->duration = 2;
  return relay::undefined;
}

// --- aquaring ---
SV_HANDLER(Condition, AquaRing, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Aqua Ring")});
  return relay::undefined;
}
SV_HANDLER(Condition, AquaRing, onResidual) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}

// --- assurance ---
SV_HANDLER(Move, Assurance, basePowerCallback) {
  // basePowerCallback(pokemon, target, move). hurtThisTurn is null, or the HP
  // the target was left with, which is falsy at 0.
  const ActiveMove& move = *c.event.move;
  if (mon(c, source).hurt_this_turn > 0) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- attract ---
inline bool moves_1_opposite_genders(Ctx& c, Ref a, Ref b) {
  const Gender ga = mon(c, a).gender, gb = mon(c, b).gender;
  return (ga == Gender::Male && gb == Gender::Female) || (ga == Gender::Female && gb == Gender::Male);
}
SV_HANDLER(Condition, Attract, onStart) {
  const Ref pokemon = t.pokemon;
  if (!moves_1_opposite_genders(c, pokemon, source)) return relay::no;
  if (!SV_EVENT(c, "Attract", on(pokemon), source).truthy()) return relay::no;
  if (source_effect.is(Ability::CuteCharm)) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Attract"), part::text("[from] ability: Cute Charm"), part::of(c.b, source)});
  } else if (source_effect.is(Item::DestinyKnot)) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Attract"), part::text("[from] item: Destiny Knot"), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Attract")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Attract, onUpdate) {
  const Ref src = c.effect_state->source;
  if (src && !mon(c, src).is_active && has_volatile(c.b, t.pokemon, Condition::Attract)) remove_volatile(c, t.pokemon, Condition::Attract);
  return relay::undefined;
}
SV_HANDLER(Condition, Attract, onBeforeMove) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Attract"), part::of(c.b, c.effect_state->source)});
  if (random_chance(c, 1, 2)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("Attract")});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Attract, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Attract"), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Move, Attract, onTryImmunity) { return relay::boolean(moves_1_opposite_genders(c, t.pokemon, source)); }

// --- aurawheel ---
SV_HANDLER(Move, AuraWheel, onTry) {
  // onTry(source): the event's target is the user.
  const Ref user = t.pokemon;
  if (data(mon(c, user).species).base_species == Species::Morpeko) return relay::undefined;
  attr_last_move(c, "[still]");
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Aura Wheel")});
  hint(c, "Only a Pokemon whose form is Morpeko or Morpeko-Hangry can use this move.");
  return relay::null;
}
SV_HANDLER(Move, AuraWheel, onModifyType) {
  ActiveMove& move = *c.event.move;
  if (mon(c, t.pokemon).species == Species::MorpekoHangry) move.type = Type::Dark;
  else move.type = Type::Electric;
  return relay::undefined;
}

// --- auroraveil ---
SV_HANDLER(Move, AuroraVeil, onTry) { return relay::boolean(is_weather(c, {Condition::Hail, Condition::Snowscape})); }
SV_HANDLER(Condition, AuroraVeil, durationCallback) {
  if (source && has_item(c, source, Item::LightClay)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, AuroraVeil, onAnyModifyDamage) {
  // onAnyModifyDamage(damage, source, target, move): the event's target is
  // the attacker and its source the defender.
  const Ref attacker = t.pokemon, defender = source;
  const ActiveMove& move = *c.event.move;
  if (defender != attacker && defender.side == c.effect_state->target_side) {
    if ((side_condition_state(c.b, defender.side, Condition::Reflect) && move.category == Category::Physical) ||
        (side_condition_state(c.b, defender.side, Condition::LightScreen) && move.category == Category::Special)) {
      return relay::undefined;
    }
    if (!c.event.move->hit_data_of(defender).crit && !move.infiltrates) {
      // activePerHalf is 1.
      chain_modify(c, 0.5);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Condition, AuroraVeil, onSideStart) {
  SV_ADD(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Aurora Veil")});
  return relay::undefined;
}
SV_HANDLER(Condition, AuroraVeil, onSideEnd) {
  SV_ADD(c, {part::text("-sideend"), part::side_name(t.side), part::text("move: Aurora Veil")});
  return relay::undefined;
}

// --- avalanche ---
SV_HANDLER(Move, Avalanche, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  const Pokemon& user = mon(c, t.pokemon);
  bool damaged_by_target = false;
  for (int i = 0; i < user.n_attacked_by; i++) {
    const Attacker& p = user.attacked_by[size_t(i)];
    if (p.source == source && p.damage > 0 && p.this_turn) damaged_by_target = true;
  }
  if (damaged_by_target) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- axekick ---
SV_HANDLER(Move, AxeKick, onMoveFail) {
  // onMoveFail(target, source, move). `this.dex.conditions.get('Axe Kick')`:
  // the move carries no condition, so Showdown makes an empty one named for
  // the id, which the log writes as `[from] axekick`.
  damage(c, double(mon(c, source).base_maxhp) / 2, source, source, effect(Condition::AxeKick));
  return relay::undefined;
}

// --- banefulbunker, burningbulwark ---
// The two conditions' onTryHit: Protect, and a status for whoever made contact.
inline Relay moves_1_protect_and_punish(Ctx& c, Ref target, Ref source, ActiveMove& move, bool block_status, Condition status, Move punisher) {
  if (check_move_bypasses_protect(c, move, source, target, block_status)) return relay::undefined;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  if (const EffectState* lockedmove = volatile_state(c.b, source, Condition::Lockedmove)) {
    // Outrage counter is reset
    if (lockedmove->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
  // this.dex.getActiveMove(...): the status is from a move that is not in use.
  if (check_move_makes_contact(c, move, source, target)) try_set_status(c, source, status, target, SourceEffect(punisher));
  return relay::not_fail;
}
SV_HANDLER(Move, BanefulBunker, onPrepareHit) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(t.pokemon));
}
SV_HANDLER(Move, BanefulBunker, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, BanefulBunker, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, BanefulBunker, onTryHit) {
  return moves_1_protect_and_punish(c, t.pokemon, source, *c.event.move, true, Condition::Psn, Move::BanefulBunker);
}
SV_HANDLER(Condition, BanefulBunker, onHit) {
  // `if (move.isZOrMaxPowered && ...)`: no move of Gen 9 is.
  return relay::undefined;
}

// --- barbbarrage ---
SV_HANDLER(Move, BarbBarrage, onBasePower) {
  // onBasePower(basePower, pokemon, target)
  const Condition status = mon(c, source).status;
  if (status == Condition::Psn || status == Condition::Tox) chain_modify(c, 2);
  return relay::undefined;
}

// --- batonpass ---
SV_HANDLER(Move, BatonPass, onHit) {
  const Ref target = t.pokemon;
  if (!can_switch(c.b, target.side) || has_volatile(c.b, target, Condition::Commanded)) {
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target)});
    return relay::not_fail;
  }
  return relay::undefined;
}
SV_HANDLER(Move, BatonPass, selfOnHit) {
  mon(c, t.pokemon).skip_pursuit = true;
  return relay::undefined;
}

// --- beakblast ---
SV_HANDLER(Move, BeakBlast, priorityChargeCallback) {
  add_volatile(c, t.pokemon, Condition::BeakBlast);
  return relay::undefined;
}
SV_HANDLER(Condition, BeakBlast, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Beak Blast")});
  return relay::undefined;
}
SV_HANDLER(Condition, BeakBlast, onHit) {
  // onHit(target, source, move)
  if (check_move_makes_contact(c, *c.event.move, source, t.pokemon)) try_set_status(c, source, Condition::Brn, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Move, BeakBlast, onAfterMove) {
  remove_volatile(c, t.pokemon, Condition::BeakBlast);
  return relay::undefined;
}

// --- beatup ---
SV_HANDLER(Move, BeatUp, basePowerCallback) {
  ActiveMove& move = *c.event.move;
  // move.allies.shift(): with none left Showdown throws.
  if (!move.n_allies) unported("Beat Up with no Pokémon left to hit for it");
  const uint8_t index = move.allies[0];
  for (int i = 1; i < move.n_allies; i++) move.allies[size_t(i - 1)] = move.allies[size_t(i)];
  move.n_allies--;
  const Species set_species = c.b.sides[t.pokemon.side].pokemon[index].set.species;
  return relay::number(5 + std::floor(double(data(set_species).base[size_t(Stat::Atk)]) / 10));
}
SV_HANDLER(Move, BeatUp, onModifyMove) {
  ActiveMove& move = *c.event.move;
  const Side& side = c.b.sides[t.pokemon.side];
  move.n_allies = 0;
  for (int position = 0; position < side.size; position++) {
    const uint8_t index = index_at(side, position);
    const Pokemon& ally = side.pokemon[index];
    if (index == t.pokemon.index || (!ally.fainted && ally.status == Condition::None)) move.allies[move.n_allies++] = index;
  }
  move.multihit = {move.n_allies, move.n_allies};
  return relay::undefined;
}

// --- belch ---
SV_HANDLER(Move, Belch, onDisableMove) {
  if (!mon(c, t.pokemon).ate_berry) disable_move(c, t.pokemon, Move::Belch);
  return relay::undefined;
}
SV_HANDLER(Move, Belch, onTry) { return relay::boolean(mon(c, t.pokemon).ate_berry); }

// --- bellydrum ---
SV_HANDLER(Move, BellyDrum, onHit) {
  const Ref target = t.pokemon;
  const Pokemon& p = mon(c, target);
  if (p.hp <= double(p.maxhp) / 2 || p.boosts.atk >= 6 || p.maxhp == 1) return relay::no; // Shedinja clause
  direct_damage(c, double(p.maxhp) / 2);
  boost(c, sparse({{ATK, 12}}), target);
  return relay::undefined;
}

// --- bleakwindstorm ---
SV_HANDLER(Move, BleakwindStorm, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  const Ref target = source;
  if (!target) return relay::undefined;
  const Condition weather = effective_weather(c, target);
  if (weather == Condition::Raindance || weather == Condition::Primordialsea) c.event.move->accuracy = 0; // true
  return relay::undefined;
}

// --- blizzard ---
SV_HANDLER(Move, Blizzard, onModifyMove) {
  if (is_weather(c, {Condition::Hail, Condition::Snowscape})) c.event.move->accuracy = 0; // true
  return relay::undefined;
}

// --- block ---
SV_HANDLER(Move, Block, onHit) { return add_volatile(c, t.pokemon, Condition::Trapped, source, *c.event.move, Condition::Trapper); }

// --- bounce, dig ---
// The onTryMove of a move that charges for a turn.
inline Relay moves_1_charge_turn(Ctx& c, Ref attacker, Ref defender, ActiveMove& move) {
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}
SV_HANDLER(Move, Bounce, onTryMove) { return moves_1_charge_turn(c, t.pokemon, source, *c.event.move); }
SV_HANDLER(Condition, Bounce, onInvulnerability) {
  // onInvulnerability(target, source, move). Some of these are not moves of Gen 9.
  const std::string_view id = id_of(c.event.move->id);
  for (const std::string_view hits : {"gust", "twister", "skyuppercut", "thunder", "hurricane", "smackdown", "thousandarrows"}) {
    if (id == hits) return relay::undefined;
  }
  return relay::no;
}
SV_HANDLER(Condition, Bounce, onSourceBasePower) {
  const Move id = c.event.move->id;
  if (id == Move::Gust || id == Move::Twister) chain_modify(c, 2);
  return relay::undefined;
}

// --- brickbreak ---
SV_HANDLER(Move, BrickBreak, onTryHit) {
  // onTryHit(pokemon): the target. Shatters the screens, for real moves.
  const int side = t.pokemon.side;
  remove_side_condition(c, side, Condition::Reflect);
  remove_side_condition(c, side, Condition::LightScreen);
  remove_side_condition(c, side, Condition::AuroraVeil);
  return relay::undefined;
}

// --- brine ---
SV_HANDLER(Move, Brine, onBasePower) {
  // onBasePower(basePower, pokemon, target)
  const Pokemon& target = mon(c, source);
  if (target.hp * 2 <= target.maxhp) chain_modify(c, 2);
  return relay::undefined;
}

// --- bugbite ---
SV_HANDLER(Move, BugBite, onHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  const Item item = mon(c, target).item;
  if (mon(c, source).hp && data(item).is_berry && take_item(c, target, source) != Item::None) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, target), part::item(item), part::text("[from] stealeat"), part::text("[move] Bug Bite"),
            part::of(c.b, source)});
    if (SV_SINGLE(c, "Eat", effect(item), &mon(c, target).item_state, on(source), source, move).truthy()) {
      SV_EVENT(c, "EatItem", on(source), source, move, relay::effect(effect(item)));
      if (item == Item::LeppaBerry) mon(c, target).staleness = Staleness::External;
    }
    // `if (item.onEat)`: the berries that only lower EVs have `onEat: false`.
    bool on_eat = has(effect(item), Callback::onEat);
    for (const Item berry : {Item::GrepaBerry, Item::HondewBerry, Item::KelpsyBerry, Item::PomegBerry, Item::QualotBerry, Item::TamatoBerry}) {
      if (item == berry) on_eat = false;
    }
    if (on_eat) mon(c, source).ate_berry = true;
  }
  return relay::undefined;
}

// --- burningbulwark ---
SV_HANDLER(Move, BurningBulwark, onPrepareHit) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(t.pokemon));
}
SV_HANDLER(Move, BurningBulwark, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, BurningBulwark, onStart) {
  SV_ADD(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, BurningBulwark, onTryHit) {
  return moves_1_protect_and_punish(c, t.pokemon, source, *c.event.move, false, Condition::Brn, Move::BurningBulwark);
}
SV_HANDLER(Condition, BurningBulwark, onHit) {
  // `if (move.isZOrMaxPowered && ...)`: no move of Gen 9 is.
  return relay::undefined;
}

// --- burningjealousy ---
SV_HANDLER(Move, BurningJealousy, secondaryOnHit) {
  if (t.pokemon && mon(c, t.pokemon).stats_raised_this_turn) try_set_status(c, t.pokemon, Condition::Brn, source, *c.event.move);
  return relay::undefined;
}

// --- ceaselessedge ---
SV_HANDLER(Move, CeaselessEdge, onAfterHit) {
  // source.side.foeSidesWithConditions(): the one foe side.
  if (!c.event.move->has_sheer_force) add_side_condition(c, source.side ^ 1, Condition::Spikes);
  return relay::undefined;
}
SV_HANDLER(Move, CeaselessEdge, onAfterSubDamage) {
  // onAfterSubDamage(damage, target, source, move)
  if (!c.event.move->has_sheer_force && mon(c, source).hp) add_side_condition(c, source.side ^ 1, Condition::Spikes);
  return relay::undefined;
}

// --- celebrate ---
SV_HANDLER(Move, Celebrate, onTryHit) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Celebrate")});
  return relay::undefined;
}

// --- charge ---
inline void moves_1_charge_start(Ctx& c, Ref pokemon, Effect effect_) {
  if (effect_.is(Ability::Electromorphosis) || effect_.is(Ability::WindPower)) {
    if (!c.active_move) unported("Charge from an ability with no move in use");
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Charge"), part::move(c.active_move->id), part::from(effect_)});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Charge")});
  }
}
SV_HANDLER(Condition, Charge, onStart) {
  moves_1_charge_start(c, t.pokemon, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Charge, onRestart) {
  moves_1_charge_start(c, t.pokemon, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Charge, onBasePower) {
  if (c.event.move->type == Type::Electric) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Condition, Charge, onMoveAborted) {
  const ActiveMove& move = *c.event.move;
  if (move.type == Type::Electric && move.id != Move::Charge) remove_volatile(c, t.pokemon, Condition::Charge);
  return relay::undefined;
}
SV_HANDLER(Condition, Charge, onAfterMove) {
  const ActiveMove& move = *c.event.move;
  if (move.type == Type::Electric && move.id != Move::Charge) remove_volatile(c, t.pokemon, Condition::Charge);
  return relay::undefined;
}
SV_HANDLER(Condition, Charge, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Charge"), part::text("[silent]")});
  return relay::undefined;
}

// --- chillyreception ---
SV_HANDLER(Move, ChillyReception, priorityChargeCallback) {
  add_volatile(c, t.pokemon, Condition::ChillyReception);
  return relay::undefined;
}
SV_HANDLER(Condition, ChillyReception, onBeforeMove) {
  if (c.event.move->id != Move::ChillyReception) return relay::undefined;
  SV_ADD(c, {part::text("-prepare"), part::pokemon(c.b, t.pokemon), part::text("Chilly Reception"), part::text("[premajor]")});
  return relay::undefined;
}

// --- clangoroussoul ---
SV_HANDLER(Move, ClangorousSoul, onTry) {
  // onTry(source): the user.
  const Pokemon& user = mon(c, t.pokemon);
  if (user.hp <= double(user.maxhp) * 33 / 100 || user.maxhp == 1) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, ClangorousSoul, onTryHit) {
  ActiveMove& move = *c.event.move;
  if (!boost(c, move.hit.boosts).truthy()) return relay::null;
  move.hit.boosts = SparseBoosts{}; // delete move.boosts
  return relay::undefined;
}
SV_HANDLER(Move, ClangorousSoul, onHit) {
  direct_damage(c, double(mon(c, t.pokemon).maxhp) * 33 / 100);
  return relay::undefined;
}

// --- clearsmog ---
SV_HANDLER(Move, ClearSmog, onHit) {
  clear_boosts(c, t.pokemon);
  SV_ADD(c, {part::text("-clearboost"), part::pokemon(c.b, t.pokemon)});
  return relay::undefined;
}

// --- collisioncourse ---
SV_HANDLER(Move, CollisionCourse, onBasePower) {
  // onBasePower(basePower, source, target, move): the event's source is the target.
  if (run_effectiveness(c, source, *c.event.move) > 0) chain_modify(c, 5461, 4096);
  return relay::undefined;
}

// --- comeuppance ---
SV_HANDLER(Move, Comeuppance, damageCallback) {
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (last_damaged_by) {
    const double dmg = last_damaged_by->damage * 1.5;
    return relay::number(dmg ? dmg : 1);
  }
  return relay::number(0);
}
SV_HANDLER(Move, Comeuppance, onTry) {
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (!last_damaged_by || !last_damaged_by->this_turn) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, Comeuppance, onModifyTarget) {
  // onModifyTarget(targetRelayVar, source, target, move): the event's target
  // is the user. `targetRelayVar.target = ...` is the relay returned.
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (last_damaged_by) return relay::pokemon(active_of(c.b, last_damaged_by->slot)); // getAtSlot
  return relay::undefined;
}

// --- conversion ---
SV_HANDLER(Move, Conversion, onHit) {
  const Ref target = t.pokemon;
  const Type type = data(mon(c, target).move_slots[0].id).type;
  if (has_type(c, target, type) || !set_type(c, target, types_of({type}))) return relay::no;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, target), part::text("typechange"), part::type(type)});
  return relay::undefined;
}

// --- conversion2 ---
SV_HANDLER(Move, Conversion2, onHit) {
  const Ref target = t.pokemon;
  if (mon(c, target).last_move_used == Move::None) return relay::no;
  std::array<Type, TYPES> possible_types{};
  uint32_t n = 0;
  const Type attack_type = mon(c, target).last_move_used_type;
  // this.dex.types.names(): Bug to Water, as the types are numbered.
  for (int i = int(Type::Bug); i <= int(Type::Water); i++) {
    const Type type = Type(i);
    if (has_type(c, source, type)) continue;
    const int type_check = damage_taken(type, attack_type);
    if (type_check == 2 || type_check == 3) possible_types[n++] = type;
  }
  if (!n) return relay::no;
  const Type random_type = possible_types[random(c, n)];
  if (!set_type(c, source, types_of({random_type}))) return relay::no;
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, source), part::text("typechange"), part::type(random_type)});
  return relay::undefined;
}

// --- copycat ---
SV_HANDLER(Move, Copycat, onHit) {
  const Move move = c.b.last_move;
  if (move == Move::None) return relay::undefined;
  // Neither a Z-Move nor a Max Move is a move of Gen 9.
  if (has_flag(move, MoveFlag::Failcopycat)) return relay::no;
  use_move(c, move, t.pokemon);
  return relay::undefined;
}

// --- counter ---
SV_HANDLER(Move, Counter, damageCallback) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::Counter);
  if (!state) return relay::number(0);
  return relay::number(state->damage ? state->damage : 1);
}
SV_HANDLER(Move, Counter, beforeTurnCallback) {
  add_volatile(c, t.pokemon, Condition::Counter);
  return relay::undefined;
}
SV_HANDLER(Move, Counter, onTry) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::Counter);
  if (!state) return relay::no;
  if (state->slot < 0) return relay::no; // null
  return relay::undefined;
}
SV_HANDLER(Condition, Counter, onStart) {
  c.effect_state->slot = -1; // null
  c.effect_state->damage = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, Counter, onRedirectTarget) {
  // onRedirectTarget(target, source, source2, move). Showdown runs this event
  // only with more than one active Pokémon a side.
  if (c.event.move->id != Move::Counter) return relay::undefined;
  if (source != holder(c) || c.effect_state->slot < 0) return relay::undefined;
  return relay::pokemon(active_of(c.b, c.effect_state->slot)); // getAtSlot
}
SV_HANDLER(Condition, Counter, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  if (!is_ally(source, t.pokemon) && c.event.move->category == Category::Physical) {
    c.effect_state->slot = int8_t(source.side); // source.getSlot()
    c.effect_state->damage = int32_t(2 * value.number);
  }
  return relay::undefined;
}

// --- courtchange ---
SV_HANDLER(Move, CourtChange, onHitField) {
  // Of Showdown's list, Lucky Chant and the G-Max conditions are not in Gen 9.
  static constexpr Condition SIDE_CONDITIONS[] = {
      Condition::Mist,        Condition::LightScreen, Condition::Reflect,     Condition::Spikes,      Condition::Safeguard,
      Condition::Tailwind,    Condition::ToxicSpikes, Condition::StealthRock, Condition::WaterPledge, Condition::FirePledge,
      Condition::GrassPledge, Condition::StickyWeb,   Condition::AuroraVeil,
  };
  bool success = false;
  struct Taken {
    std::array<SideCondition, 16> list{};
    int n = 0;
  };
  // The conditions leave their side in the order they were added, and join
  // the other side's after what it kept.
  const auto take = [&](int side) {
    Taken temp;
    Side& s = c.b.sides[size_t(side)];
    for (int i = 0; i < s.n_side_conditions; i++) {
      SideCondition& sc = s.side_conditions[size_t(i)];
      if (std::find(std::begin(SIDE_CONDITIONS), std::end(SIDE_CONDITIONS), sc.id) == std::end(SIDE_CONDITIONS)) continue;
      temp.list[size_t(temp.n++)] = sc;
      sc.id = Condition::None;
      success = true;
    }
    return temp;
  };
  const auto give = [&](int side, const Taken& temp) {
    Side& s = c.b.sides[size_t(side)];
    for (int i = 0; i < temp.n; i++) {
      EffectState& state = push_condition(c, s.side_conditions, s.n_side_conditions, temp.list[size_t(i)].id);
      state = temp.list[size_t(i)].state;
      state.target = HolderKind::Side, state.target_side = uint8_t(side);
    }
  };
  const int own = source.side, foe = source.side ^ 1;
  const Taken source_temp = take(own);
  const Taken target_temp = take(foe);
  give(foe, source_temp);
  give(own, target_temp);
  if (!success) return relay::no;
  SV_ADD(c, {part::text("-swapsideconditions")});
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Court Change")});
  return relay::undefined;
}

// --- covet ---
SV_HANDLER(Move, Covet, onAfterHit) {
  const Ref target = t.pokemon;
  if (mon(c, source).item != Item::None || has_volatile(c.b, source, Condition::Gem)) return relay::undefined;
  const Item your_item = take_item(c, target, source);
  if (your_item == Item::None) return relay::undefined;
  if (!SV_SINGLE(c, "TakeItem", effect(your_item), &mon(c, target).item_state, on(source), target, *c.event.move,
                 relay::effect(effect(your_item)))
           .truthy() ||
      !set_item(c, source, your_item)) {
    mon(c, target).item = your_item; // bypass setItem so we don't break choicelock or anything
    held_written(c);
    return relay::undefined;
  }
  SV_ADD(c, {part::text("-item"), part::pokemon(c.b, source), part::item(your_item), part::text("[from] move: Covet"), part::of(c.b, target)});
  return relay::undefined;
}

// --- crushgrip ---
SV_HANDLER(Move, CrushGrip, basePowerCallback) {
  // basePowerCallback(pokemon, target)
  const double hp = mon(c, source).hp, max_hp = mon(c, source).maxhp;
  const double bp = std::floor(std::floor((120 * (100 * std::floor(hp * 4096 / max_hp)) + 2048 - 1) / 4096) / 100);
  return relay::number(bp ? bp : 1);
}

// --- curse ---
SV_HANDLER(Move, Curse, onModifyMove) {
  // onModifyMove(move, source, target): the event's target is the user.
  ActiveMove& move = *c.event.move;
  const Ref user = t.pokemon, target = source;
  if (!has_type(c, user, Type::Ghost)) {
    move.target = Target::Self;
  } else if (!target || is_ally(user, target)) {
    move.target = Target::RandomNormal;
  }
  return relay::undefined;
}
SV_HANDLER(Move, Curse, onTryHit) {
  ActiveMove& move = *c.event.move;
  if (!has_type(c, source, Type::Ghost)) {
    move.hit.volatile_status = Condition::None; // delete move.volatileStatus
    move.no_on_hit = true;                      // delete move.onHit
    move.self = HitEffect{};
    move.self.present = true;
    move.self.boosts = sparse({{SPE, -1}, {ATK, 1}, {DEF, 1}});
  } else if (move.hit.volatile_status != Condition::None && has_volatile(c.b, t.pokemon, Condition::Curse)) {
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Move, Curse, onHit) {
  direct_damage(c, double(mon(c, source).maxhp) / 2, source, source);
  return relay::undefined;
}
SV_HANDLER(Condition, Curse, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Curse"), part::of(c.b, source)});
  return relay::undefined;
}
SV_HANDLER(Condition, Curse, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 4);
  return relay::undefined;
}

// --- darkvoid ---
SV_HANDLER(Move, DarkVoid, onTry) {
  // onTry(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  if (data(mon(c, user).species).base_species == Species::Darkrai || c.event.move->has_bounced) return relay::undefined;
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Dark Void")});
  hint(c, "Only a Pokemon whose form is Darkrai can use this move.");
  return relay::null;
}

// --- defensecurl ---
SV_HANDLER(Condition, DefenseCurl, onRestart) { return relay::null; }

// --- defog ---
SV_HANDLER(Move, Defog, onHit) {
  const Ref target = t.pokemon;
  const ActiveMove& move = *c.event.move;
  bool success = false;
  if (!has_volatile(c.b, target, Condition::Substitute) || move.infiltrates) success = boost(c, sparse({{EVASION, -1}})).truthy();
  // G-Max Steelsurge, which Showdown lists too, is not in Gen 9.
  static constexpr Condition REMOVE_ALL[] = {Condition::Spikes, Condition::ToxicSpikes, Condition::StealthRock, Condition::StickyWeb};
  static constexpr Condition REMOVE_TARGET[] = {Condition::Reflect, Condition::LightScreen, Condition::AuroraVeil, Condition::Safeguard, Condition::Mist,
                                                Condition::Spikes,  Condition::ToxicSpikes, Condition::StealthRock, Condition::StickyWeb};
  for (const Condition target_condition : REMOVE_TARGET) {
    if (remove_side_condition(c, target.side, target_condition)) {
      if (std::find(std::begin(REMOVE_ALL), std::end(REMOVE_ALL), target_condition) == std::end(REMOVE_ALL)) continue;
      SV_ADD(c, {part::text("-sideend"), part::side_name(target.side), part::name(effect(target_condition)), part::text("[from] move: Defog"),
              part::of(c.b, source)});
      success = true;
    }
  }
  for (const Condition side_condition : REMOVE_ALL) {
    if (remove_side_condition(c, source.side, side_condition)) {
      SV_ADD(c, {part::text("-sideend"), part::side_name(source.side), part::name(effect(side_condition)), part::text("[from] move: Defog"),
              part::of(c.b, source)});
      success = true;
    }
  }
  clear_terrain(c);
  return relay::boolean(success);
}

// --- destinybond ---
SV_HANDLER(Move, DestinyBond, onPrepareHit) { return relay::boolean(!remove_volatile(c, t.pokemon, Condition::DestinyBond)); }
SV_HANDLER(Condition, DestinyBond, onStart) {
  SV_ADD(c, {part::text("-singlemove"), part::pokemon(c.b, t.pokemon), part::text("Destiny Bond")});
  return relay::undefined;
}
SV_HANDLER(Condition, DestinyBond, onFaint) {
  // onFaint(target, source, effect)
  const Ref target = t.pokemon;
  if (!source || !mon(c, source).hp || !source_effect || is_ally(target, source)) return relay::undefined;
  if (source_effect.is_move() && !has_flag(source_effect.move(), MoveFlag::Futuremove)) {
    if (has_volatile(c.b, source, Condition::Dynamax)) {
      SV_ADD(c, {part::text("-hint"), part::text("Dynamaxed Pokémon are immune to Destiny Bond.")});
      return relay::undefined;
    }
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Destiny Bond")});
    faint(c, source);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, DestinyBond, onBeforeMove) {
  if (c.event.move->id == Move::DestinyBond) return relay::undefined;
  remove_volatile(c, t.pokemon, Condition::DestinyBond);
  return relay::undefined;
}
SV_HANDLER(Condition, DestinyBond, onMoveAborted) {
  remove_volatile(c, t.pokemon, Condition::DestinyBond);
  return relay::undefined;
}

// --- detect ---
SV_HANDLER(Move, Detect, onPrepareHit) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(t.pokemon));
}
SV_HANDLER(Move, Detect, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}

// --- dig ---
SV_HANDLER(Move, Dig, onTryMove) { return moves_1_charge_turn(c, t.pokemon, source, *c.event.move); }
SV_HANDLER(Condition, Dig, onImmunity) {
  const Condition type = value.effect().condition();
  if (type == Condition::Sandstorm || type == Condition::Hail) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, Dig, onInvulnerability) {
  // Magnitude is not a move of Gen 9.
  const std::string_view id = id_of(c.event.move->id);
  if (id == "earthquake" || id == "magnitude") return relay::undefined;
  return relay::no;
}
SV_HANDLER(Condition, Dig, onSourceModifyDamage) {
  const std::string_view id = id_of(c.event.move->id);
  if (id == "earthquake" || id == "magnitude") chain_modify(c, 2);
  return relay::undefined;
}

// --- burnup, corrosivegas: moves no set can have, which Metronome still calls ---
SV_HANDLER(Move, BurnUp, onTryMove) {
  if (has_type(c, t.pokemon, Type::Fire)) return relay::undefined;
  SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::text("move: Burn Up")});
  attr_last_move(c, "[still]");
  return relay::null;
}
SV_HANDLER(Move, BurnUp, selfOnHit) {
  const Ref pokemon = t.pokemon;
  const TypeList types = get_types(c, pokemon, true);
  TypeList changed;
  for (int k = 0; k < types.n; k++) changed.push(types.list[size_t(k)] == Type::Fire ? Type::Unknown : types.list[size_t(k)]);
  set_type(c, pokemon, changed);
  const TypeList types_now = get_types(c, pokemon); // asked whether or not the line is written
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("typechange"), part::types(types_now),
          part::text("[from] move: Burn Up")});
  return relay::undefined;
}
SV_HANDLER(Move, CorrosiveGas, onHit) {
  const Ref target = t.pokemon;
  const Item item = take_item(c, target, source);
  if (item != Item::None) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, target), part::item(item), part::text("[from] move: Corrosive Gas"), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("move: Corrosive Gas")});
  }
  return relay::undefined;
}

} // namespace sv
