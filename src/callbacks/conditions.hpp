// The standalone conditions (data/conditions.ts): the statuses, confusion,
// the volatiles the simulator itself gives, the weathers, and the species
// that answer events.

#pragma once

#include "../actions.hpp"

namespace sv {

// `[from] ability: Name` and `[of] source`, as a status's onStart writes them
// when an ability gave it.
inline void status_start(Ctx& c, Ref target, Ref source, Effect source_effect, std::string_view status) {
  // An object made up with an ability's id (Synchronize's) is no ability.
  if (source_effect.is_ability() && c.event.made_up_status == Condition::None) {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, target), part::text(status), part::from(source_effect), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, target), part::text(status)});
  }
}

// --- brn ---
SV_HANDLER(Condition, Brn, onStart) {
  if (source_effect.is(Item::FlameOrb)) {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, t.pokemon), part::text("brn"), part::text("[from] item: Flame Orb")});
  } else {
    status_start(c, t.pokemon, source, source_effect, "brn");
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Brn, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}

// --- par ---
SV_HANDLER(Condition, Par, onStart) {
  status_start(c, t.pokemon, source, source_effect, "par");
  return relay::undefined;
}
SV_HANDLER(Condition, Par, onModifySpe) {
  double spe = final_modify(c, value.number);
  if (!has_ability(c, t.pokemon, Ability::QuickFeet)) spe = std::floor(spe * 50 / 100);
  return relay::number(spe);
}
SV_HANDLER(Condition, Par, onBeforeMove) {
  if (random_chance(c, 1, 4)) {
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("par")});
    return relay::no;
  }
  return relay::undefined;
}

// --- slp ---
SV_HANDLER(Condition, Slp, onStart) {
  if (source_effect.is_ability()) {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, t.pokemon), part::text("slp"), part::from(source_effect), part::of(c.b, source)});
  } else if (source_effect.is_move()) {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, t.pokemon), part::text("slp"), part::from(source_effect)});
  } else {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, t.pokemon), part::text("slp")});
  }
  c.effect_state->start_time = int32_t(random(c, 2, 5));
  c.effect_state->time = c.effect_state->start_time;
  if (remove_volatile(c, t.pokemon, Condition::Nightmare)) {
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Nightmare"), part::text("[silent]")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Slp, onBeforeMove) {
  Pokemon& p = mon(c, t.pokemon);
  if (has_ability(c, t.pokemon, Ability::EarlyBird)) p.status_state.time--;
  p.status_state.time--;
  if (p.status_state.time <= 0) {
    cure_status(c, t.pokemon);
    return relay::undefined;
  }
  SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("slp")});
  if (c.event.move && c.event.move->sleep_usable) return relay::undefined;
  return relay::no;
}

// --- frz ---
SV_HANDLER(Condition, Frz, onStart) {
  status_start(c, t.pokemon, source, source_effect, "frz");
  Pokemon& p = mon(c, t.pokemon);
  if (p.species == Species::ShayminSky && data(p.base_species).base_species == Species::Shaymin) {
    forme_change(c, t.pokemon, Species::Shaymin, c.effect, true);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Frz, onBeforeMove) {
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Defrost) && !(move.id == Move::BurnUp && !has_type(c, t.pokemon, Type::Fire))) return relay::undefined;
  if (random_chance(c, 1, 5)) {
    cure_status(c, t.pokemon);
    return relay::undefined;
  }
  SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("frz")});
  return relay::no;
}
SV_HANDLER(Condition, Frz, onModifyMove) {
  // onModifyMove(move, pokemon): the event's target is the user.
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Defrost)) {
    SV_ADD(c, {part::text("-curestatus"), part::pokemon(c.b, t.pokemon), part::text("frz"), part::tagged("[from] move: ", part::move(move.id))});
    clear_status(c, t.pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Frz, onAfterMoveSecondary) {
  if (c.event.move->thaws_target) cure_status(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, Frz, onDamagingHit) {
  const ActiveMove& move = *c.event.move;
  if (move.type == Type::Fire && move.category != Category::Status && id_of(move.id) != "polarflare") cure_status(c, t.pokemon);
  return relay::undefined;
}

// --- psn, tox ---
SV_HANDLER(Condition, Psn, onStart) {
  status_start(c, t.pokemon, source, source_effect, "psn");
  return relay::undefined;
}
SV_HANDLER(Condition, Psn, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 8);
  return relay::undefined;
}
SV_HANDLER(Condition, Tox, onStart) {
  c.effect_state->stage = 0;
  if (source_effect.is(Item::ToxicOrb)) {
    SV_ADD(c, {part::text("-status"), part::pokemon(c.b, t.pokemon), part::text("tox"), part::text("[from] item: Toxic Orb")});
  } else {
    status_start(c, t.pokemon, source, source_effect, "tox");
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Tox, onSwitchIn) {
  c.effect_state->stage = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, Tox, onResidual) {
  if (c.effect_state->stage < 15) c.effect_state->stage++;
  damage(c, clamp_min(double(mon(c, t.pokemon).base_maxhp) / 16, 1) * c.effect_state->stage);
  return relay::undefined;
}

// --- confusion ---
SV_HANDLER(Condition, Confusion, onStart) {
  if (source_effect.is(Condition::Lockedmove)) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("confusion"), part::text("[fatigue]")});
  } else if (source_effect.is_ability()) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("confusion"), part::from(source_effect), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("confusion")});
  }
  const uint32_t min = source_effect.is(Move::AxeKick) ? 3 : 2;
  c.effect_state->time = int32_t(random(c, min, 6));
  return relay::undefined;
}
SV_HANDLER(Condition, Confusion, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("confusion")});
  return relay::undefined;
}
SV_HANDLER(Condition, Confusion, onBeforeMove) {
  const Ref pokemon = t.pokemon;
  EffectState* state = volatile_state(c.b, pokemon, Condition::Confusion);
  state->time--;
  if (!state->time) {
    remove_volatile(c, pokemon, Condition::Confusion);
    return relay::undefined;
  }
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("confusion")});
  if (!random_chance(c, 33, 100)) return relay::undefined;
  c.active_target = pokemon;
  const double dmg = get_confusion_damage(c, pokemon, 40);
  // The damage is dealt as by a move with the id `confused`.
  damage(c, dmg, pokemon, pokemon, effect(Move::Confused));
  return relay::no;
}

// --- flinch ---
SV_HANDLER(Condition, Flinch, onBeforeMove) {
  SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("flinch")});
  SV_EVENT(c, "Flinch", on(t.pokemon));
  return relay::no;
}

// --- trapped, trapper ---
SV_HANDLER(Condition, Trapped, onTrapPokemon) {
  try_trap(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, Trapped, onStart) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("trapped")});
  return relay::undefined;
}

// --- partiallytrapped ---
SV_HANDLER(Condition, Partiallytrapped, durationCallback) {
  if (source && has_item(c, source, Item::GripClaw)) return relay::number(8);
  return relay::number(random(c, 5, 7));
}
SV_HANDLER(Condition, Partiallytrapped, onStart) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::tagged("move: ", part::name(c.effect_state->source_effect)),
          part::of(c.b, source)});
  c.effect_state->bound_divisor = has_item(c, source, Item::BindingBand) ? 6 : 8;
  return relay::undefined;
}
SV_HANDLER(Condition, Partiallytrapped, onResidual) {
  const Ref src = c.effect_state->source;
  if (src && (!mon(c, src).is_active || mon(c, src).hp <= 0 || !mon(c, src).active_turns)) {
    delete_volatile(c, t.pokemon, Condition::Partiallytrapped);
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::name(c.effect_state->source_effect), part::text("[partiallytrapped]"),
            part::text("[silent]")});
    return relay::undefined;
  }
  damage(c, double(mon(c, t.pokemon).base_maxhp) / c.effect_state->bound_divisor);
  return relay::undefined;
}
SV_HANDLER(Condition, Partiallytrapped, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::name(c.effect_state->source_effect), part::text("[partiallytrapped]")});
  return relay::undefined;
}
SV_HANDLER(Condition, Partiallytrapped, onTrapPokemon) {
  const Ref src = c.effect_state->source;
  if (src && mon(c, src).is_active) try_trap(c, t.pokemon);
  return relay::undefined;
}

// --- lockedmove: Outrage, Petal Dance and the like ---
SV_HANDLER(Condition, Lockedmove, onResidual) {
  if (mon(c, t.pokemon).status == Condition::Slp) delete_volatile(c, t.pokemon, Condition::Lockedmove);
  c.effect_state->true_duration--;
  return relay::undefined;
}
SV_HANDLER(Condition, Lockedmove, onStart) {
  c.effect_state->true_duration = int32_t(random(c, 2, 4));
  c.effect_state->move = source_effect.move();
  return relay::undefined;
}
SV_HANDLER(Condition, Lockedmove, onRestart) {
  if (c.effect_state->true_duration >= 2) c.effect_state->duration = 2;
  return relay::undefined;
}
SV_HANDLER(Condition, Lockedmove, onAfterMove) {
  if (c.effect_state->duration == 1) remove_volatile(c, t.pokemon, Condition::Lockedmove);
  return relay::undefined;
}
SV_HANDLER(Condition, Lockedmove, onEnd) {
  if (c.effect_state->true_duration > 1) return relay::undefined;
  add_volatile(c, t.pokemon, Condition::Confusion);
  return relay::undefined;
}
SV_HANDLER(Condition, Lockedmove, onLockMove) {
  if (has_volatile(c.b, t.pokemon, Condition::Dynamax)) return relay::undefined;
  return relay::move(c.effect_state->move);
}

// --- twoturnmove: Fly, Solar Beam and the like ---
SV_HANDLER(Condition, Twoturnmove, onStart) {
  // onStart(attacker, defender, effect): the effect is the move in use.
  const Ref attacker = t.pokemon;
  Ref defender = source;
  const Move move = source_effect.move();
  c.effect_state->move = move;
  add_volatile(c, attacker, condition_of(move));
  int target_loc = mon(c, attacker).last_move_target_loc;
  const ActiveMove* active = c.event.move;
  if (active && active->source_effect && data(move).target != Target::Self) {
    if (mon(c, defender).fainted) {
      // this.sample(attacker.foes(true)): one foe, and still a draw.
      random(c, 1);
      defender = active_of(c.b, attacker.side ^ 1);
    }
    target_loc = get_loc_of(attacker, defender);
  }
  if (EffectState* state = volatile_state(c.b, attacker, condition_of(move))) state->target_loc = int8_t(target_loc);
  attr_last_move(c, "[still]");
  SV_EVENT(c, "PrepareHit", on(attacker), defender, c.event.move ? SourceEffect(c.event.move) : SourceEffect(source_effect));
  return relay::undefined;
}
SV_HANDLER(Condition, Twoturnmove, onEnd) {
  remove_volatile(c, t.pokemon, condition_of(c.effect_state->move));
  return relay::undefined;
}
SV_HANDLER(Condition, Twoturnmove, onLockMove) { return relay::move(c.effect_state->move); }
SV_HANDLER(Condition, Twoturnmove, onMoveAborted) {
  remove_volatile(c, t.pokemon, Condition::Twoturnmove);
  return relay::undefined;
}

// --- choicelock ---
SV_HANDLER(Condition, Choicelock, onStart) {
  if (!c.active_move) unported("a choice lock with no move in use");
  if (c.active_move->id == Move::None || c.active_move->has_bounced || id_of(c.active_move->source_effect) == "snatch") return relay::no;
  c.effect_state->move = c.active_move->id;
  return relay::undefined;
}
SV_HANDLER(Condition, Choicelock, onBeforeMove) {
  const Ref pokemon = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (!data(mon(c, pokemon).item).is_choice) {
    remove_volatile(c, pokemon, Condition::Choicelock);
    return relay::undefined;
  }
  if (!ignoring_item(c, pokemon) && !has_volatile(c.b, pokemon, Condition::Dynamax) && move.id != c.effect_state->move &&
      move.id != Move::Struggle) {
    // Fails unless the Choice item is being ignored, and no PP is lost.
    SV_ADD_MOVE(c, {part::text("move"), part::pokemon(c.b, pokemon), part::move(move.id)});
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Choicelock, onDisableMove) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (!data(p.item).is_choice || !has_move(c.b, pokemon, c.effect_state->move)) {
    remove_volatile(c, pokemon, Condition::Choicelock);
    return relay::undefined;
  }
  if (ignoring_item(c, pokemon) || has_volatile(c.b, pokemon, Condition::Dynamax)) return relay::undefined;
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].id != c.effect_state->move) disable_move(c, pokemon, p.move_slots[size_t(i)].id, false, c.effect_state->source_effect);
  }
  return relay::undefined;
}

// --- mustrecharge ---
SV_HANDLER(Condition, Mustrecharge, onBeforeMove) {
  SV_ADD(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("recharge")});
  remove_volatile(c, t.pokemon, Condition::Mustrecharge);
  remove_volatile(c, t.pokemon, Condition::Truant);
  return relay::null;
}
SV_HANDLER(Condition, Mustrecharge, onStart) {
  SV_ADD(c, {part::text("-mustrecharge"), part::pokemon(c.b, t.pokemon)});
  return relay::undefined;
}
SV_HANDLER(Condition, Mustrecharge, onLockMove) { return relay::move(Move::Recharge); }

// --- futuremove: Future Sight and Doom Desire, as conditions of a slot ---
SV_HANDLER(Condition, Futuremove, onStart) {
  c.effect_state->target_slot = int8_t(t.pokemon.side);
  c.effect_state->ending_turn = c.b.turn - 1 + 2;
  if (c.effect_state->ending_turn >= 256) hint(c, "In Gen 8+, Future attacks will never resolve when used on the 255th turn or later.");
  return relay::undefined;
}
SV_HANDLER(Condition, Futuremove, onRestart) {
  if (c.effect_state->ending_turn >= 256) hint(c, "A previous future attack is stuck on this slot and will never resolve.");
  return relay::no;
}
SV_HANDLER(Condition, Futuremove, onResidual) {
  // getOverflowedTurnCount: the turn before this one, in eight bits.
  if (((c.b.turn - 1) & 0xFF) < c.effect_state->ending_turn) return relay::undefined;
  remove_slot_condition(c, c.effect_state->target_slot, Condition::Futuremove);
  return relay::undefined;
}
SV_HANDLER(Condition, Futuremove, onEnd) {
  // The state is read first: ending the condition is about to free it.
  const EffectState state = *c.effect_state;
  const Ref target = t.pokemon;
  const Ref src = state.source;
  const Move id = state.move;
  if (mon(c, target).fainted || target == src) {
    SV_ADD(c, {part::text("-hint"), part::between("", part::move(id), mon(c, target).fainted ? " did not hit because the target is fainted."
                                                                                           : " did not hit because the target is the user.")});
    return relay::undefined;
  }
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, target), part::move_fullname(id)});
  // new Move(moveData): the few fields the move's onTry wrote, and nothing
  // of the move's own.
  ActiveMove& hit = c.new_move(id);
  const MoveData& d = data(id);
  hit = ActiveMove{};
  hit.id = id, hit.detached = true;
  hit.accuracy = 100, hit.base_power = d.base_power, hit.category = Category::Special, hit.priority = 0;
  hit.flags = flag(MoveFlag::Allyanim) | flag(MoveFlag::Metronome) | flag(MoveFlag::Futuremove);
  hit.ignore_immunity = false, hit.type = d.type, hit.crit_ratio = 1, hit.target = Target::Normal;
  if (has_ability(c, src, Ability::Infiltrator)) hit.infiltrates = true;
  if (has_ability(c, src, Ability::Normalize)) hit.type = Type::Normal;
  try_spread_move_hit(c, target, src, hit, true);
  if (mon(c, src).is_active && has_item(c, src, Item::LifeOrb)) {
    SV_SINGLE(c, "AfterMoveSecondarySelf", effect(Item::LifeOrb), &mon(c, src).item_state, on(src), target, effect(Item::LifeOrb));
  }
  c.active_move = nullptr;
  check_win(c);
  return relay::undefined;
}

// --- stall: Protect and its kind, used again and again ---
SV_HANDLER(Condition, Stall, onStart) {
  c.effect_state->counter = 3;
  return relay::undefined;
}
SV_HANDLER(Condition, Stall, onStallMove) {
  const int counter = c.effect_state->counter ? c.effect_state->counter : 1;
  const bool success = random_chance(c, 1, uint32_t(counter));
  if (!success) delete_volatile(c, t.pokemon, Condition::Stall);
  return relay::boolean(success);
}
SV_HANDLER(Condition, Stall, onRestart) {
  if (c.effect_state->counter < data(Condition::Stall).counter_max) c.effect_state->counter *= 3;
  c.effect_state->duration = 2;
  return relay::undefined;
}

// --- gem ---
SV_HANDLER(Condition, Gem, onBasePower) {
  chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- the weathers ---
inline Relay weather_duration(Ctx& c, Ref source, Item rock) { return relay::number(source && has_item(c, source, rock) ? 8 : 5); }
inline void weather_start(Ctx& c, std::string_view name, Ref source, Effect effect_, bool always_ability = false) {
  if (effect_.is_ability() || always_ability) {
    SV_ADD(c, {part::text("-weather"), part::text(name), part::from(effect_), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-weather"), part::text(name)});
  }
}
inline void weather_upkeep(Ctx& c, std::string_view name, Condition only_if = Condition::None) {
  SV_ADD(c, {part::text("-weather"), part::text(name), part::text("[upkeep]")});
  if (only_if == Condition::None || is_weather(c, only_if)) each_event(c, event_of<"Weather">());
}
inline Relay weather_end(Ctx& c) {
  SV_ADD(c, {part::text("-weather"), part::text("none")});
  return relay::undefined;
}

SV_HANDLER(Condition, Raindance, durationCallback) { return weather_duration(c, t.pokemon, Item::DampRock); }
SV_HANDLER(Condition, Raindance, onWeatherModifyDamage) {
  // onWeatherModifyDamage(damage, attacker, defender, move)
  if (effective_weather(c, source) != Condition::Raindance) return relay::undefined;
  if (c.event.move->type == Type::Water) chain_modify(c, 1.5);
  else if (c.event.move->type == Type::Fire) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Condition, Raindance, onFieldStart) {
  weather_start(c, "RainDance", source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Raindance, onFieldResidual) {
  weather_upkeep(c, "RainDance");
  return relay::undefined;
}
SV_HANDLER(Condition, Raindance, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Primordialsea, onTryMove) {
  const ActiveMove& move = *c.event.move;
  if (move.type == Type::Fire && move.category != Category::Status) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::move(move.id), part::text("[from] Primordial Sea")});
    attr_last_move(c, "[still]");
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Primordialsea, onWeatherModifyDamage) {
  if (effective_weather(c, source) != Condition::Primordialsea) return relay::undefined;
  if (c.event.move->type == Type::Water) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Condition, Primordialsea, onFieldStart) {
  weather_start(c, "PrimordialSea", source, source_effect, true);
  return relay::undefined;
}
SV_HANDLER(Condition, Primordialsea, onFieldResidual) {
  weather_upkeep(c, "PrimordialSea");
  return relay::undefined;
}
SV_HANDLER(Condition, Primordialsea, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Sunnyday, durationCallback) { return weather_duration(c, t.pokemon, Item::HeatRock); }
SV_HANDLER(Condition, Sunnyday, onWeatherModifyDamage) {
  const ActiveMove& move = *c.event.move;
  if (move.id == Move::HydroSteam && effective_weather(c, t.pokemon) == Condition::Sunnyday) {
    chain_modify(c, 1.5);
    return relay::undefined;
  }
  if (effective_weather(c, source) != Condition::Sunnyday) return relay::undefined;
  if (move.type == Type::Fire) chain_modify(c, 1.5);
  else if (move.type == Type::Water) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Condition, Sunnyday, onFieldStart) {
  weather_start(c, "SunnyDay", source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Sunnyday, onImmunity) {
  if (effective_weather(c, t.pokemon) != Condition::Sunnyday) return relay::undefined;
  if (value.effect().is(Condition::Frz)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, Sunnyday, onFieldResidual) {
  weather_upkeep(c, "SunnyDay");
  return relay::undefined;
}
SV_HANDLER(Condition, Sunnyday, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Desolateland, onTryMove) {
  const ActiveMove& move = *c.event.move;
  if (move.type == Type::Water && move.category != Category::Status) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::move(move.id), part::text("[from] Desolate Land")});
    attr_last_move(c, "[still]");
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Desolateland, onWeatherModifyDamage) {
  if (effective_weather(c, source) != Condition::Desolateland) return relay::undefined;
  if (c.event.move->type == Type::Fire) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Condition, Desolateland, onFieldStart) {
  weather_start(c, "DesolateLand", source, source_effect, true);
  return relay::undefined;
}
SV_HANDLER(Condition, Desolateland, onImmunity) {
  if (effective_weather(c, t.pokemon) != Condition::Desolateland) return relay::undefined;
  if (value.effect().is(Condition::Frz)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, Desolateland, onFieldResidual) {
  weather_upkeep(c, "DesolateLand");
  return relay::undefined;
}
SV_HANDLER(Condition, Desolateland, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Sandstorm, durationCallback) { return weather_duration(c, t.pokemon, Item::SmoothRock); }
SV_HANDLER(Condition, Sandstorm, onModifySpD) {
  if (has_type(c, t.pokemon, Type::Rock) && effective_weather(c, t.pokemon) == Condition::Sandstorm) return relay::number(modify(value.number, 1.5));
  return relay::undefined;
}
SV_HANDLER(Condition, Sandstorm, onFieldStart) {
  weather_start(c, "Sandstorm", source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Sandstorm, onFieldResidual) {
  weather_upkeep(c, "Sandstorm", Condition::Sandstorm);
  return relay::undefined;
}
SV_HANDLER(Condition, Sandstorm, onWeather) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}
SV_HANDLER(Condition, Sandstorm, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Hail, durationCallback) { return weather_duration(c, t.pokemon, Item::IcyRock); }
SV_HANDLER(Condition, Hail, onFieldStart) {
  weather_start(c, "Hail", source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Hail, onFieldResidual) {
  weather_upkeep(c, "Hail", Condition::Hail);
  return relay::undefined;
}
SV_HANDLER(Condition, Hail, onWeather) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}
SV_HANDLER(Condition, Hail, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Snowscape, durationCallback) { return weather_duration(c, t.pokemon, Item::IcyRock); }
SV_HANDLER(Condition, Snowscape, onModifyDef) {
  if (has_type(c, t.pokemon, Type::Ice) && effective_weather(c, t.pokemon) == Condition::Snowscape) return relay::number(modify(value.number, 1.5));
  return relay::undefined;
}
SV_HANDLER(Condition, Snowscape, onFieldStart) {
  weather_start(c, "Snowscape", source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Condition, Snowscape, onFieldResidual) {
  weather_upkeep(c, "Snowscape", Condition::Snowscape);
  return relay::undefined;
}
SV_HANDLER(Condition, Snowscape, onFieldEnd) { return weather_end(c); }

SV_HANDLER(Condition, Deltastream, onEffectiveness) {
  // onEffectiveness(typeMod, target, type, move): the type is c.event_type.
  const ActiveMove* move = c.event.move;
  if (move && move->category != Category::Status && c.event_type == Type::Flying && value.number > 0) {
    SV_ADD(c, {part::text("-fieldactivate"), part::text("Delta Stream")});
    return relay::number(0);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Deltastream, onFieldStart) {
  weather_start(c, "DeltaStream", source, source_effect, true);
  return relay::undefined;
}
SV_HANDLER(Condition, Deltastream, onFieldResidual) {
  weather_upkeep(c, "DeltaStream");
  return relay::undefined;
}
SV_HANDLER(Condition, Deltastream, onFieldEnd) { return weather_end(c); }

// --- commanded, commanding: Dondozo and Tatsugiri, which doubles alone
// brings about ---
SV_HANDLER(Condition, Commanded, onStart) {
  boost(c, sparse({{ATK, 2}, {SPA, 2}, {SPE, 2}, {DEF, 2}, {SPD, 2}}), t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, Commanded, onDragOut) { return relay::no; }
SV_HANDLER(Condition, Commanded, onTrapPokemon) {
  mon(c, t.pokemon).trapped = Trapped::Yes;
  return relay::undefined;
}
SV_HANDLER(Condition, Commanding, onDragOut) { return relay::no; }
SV_HANDLER(Condition, Commanding, onTrapPokemon) {
  mon(c, t.pokemon).trapped = Trapped::Yes;
  return relay::undefined;
}
SV_HANDLER(Condition, Commanding, onInvulnerability) { return relay::no; }
SV_HANDLER(Condition, Commanding, onBeforeTurn) {
  cancel_action(c.b, t.pokemon);
  return relay::undefined;
}

// --- the species that answer events ---
// Arceus: the type of its plate (`pokemon.getItem().onPlate`), or Normal.
SV_HANDLER(Condition, Arceus, onType) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.transformed || p.ability != Ability::Multitype) return value;
  Type type = Type::Normal;
  if (has(effect(p.item), Callback::onPlate)) type = call(c, {effect(p.item), Callback::onPlate}, relay::undefined, t, {}, {}).type();
  return relay::types(types_of({type}));
}
// Zacian and Zamazenta holding their rusted item start the battle crowned,
// with Iron Head turned into their own move.
inline void crown(Ctx& c, Ref pokemon, Item item, Species crowned, Move signature) {
  Pokemon& p = mon(c, pokemon);
  if (p.item != item) return;
  if (!set_species(c, pokemon, crowned, c.effect)) return;
  p.base_species = crowned;
  c.b.stamps++; // a species can answer events (Ctx::Present)
  p.details_species = crowned;
  set_ability(c, pokemon, data(crowned).abilities[0], {}, {}, true);
  p.base_ability = p.ability;
  for (int i = 0; i < p.base_moves; i++) {
    if (base_slot(p, i).id != Move::IronHead) continue;
    const uint8_t pp = uint8_t(calculate_pp(signature, p.pp_ups[size_t(i)]));
    p.move_slots[size_t(i)] = {.id = signature, .pp = pp, .maxpp = pp, .target = data(signature).target};
    break;
  }
}
SV_HANDLER(Condition, Zacian, onBattleStart) {
  crown(c, t.pokemon, Item::RustedSword, Species::ZacianCrowned, Move::BehemothBlade);
  return relay::undefined;
}
SV_HANDLER(Condition, Zamazenta, onBattleStart) {
  crown(c, t.pokemon, Item::RustedShield, Species::ZamazentaCrowned, Move::BehemothBash);
  return relay::undefined;
}

// --- rolloutstorage: Rollout or Ice Ball called by another move ---
SV_HANDLER(Condition, Rolloutstorage, onBasePower) {
  // onBasePower(relayVar, source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  double bp = std::max<double>(1, c.event.move->base_power);
  const EffectState* state = volatile_state(c.b, user, Condition::Rolloutstorage);
  bp *= double(1 << state->contact_hit_count);
  if (has_volatile(c.b, user, Condition::DefenseCurl)) bp *= 2;
  remove_volatile(c, user, Condition::Rolloutstorage);
  return relay::number(bp);
}

} // namespace sv
