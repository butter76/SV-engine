// Handlers of the abilities (data/abilities.ts), from `steelyspirit` to `the last`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect?.status` of a status event's effect: the status a move in use
// names as its own (not a secondary's), or the one an object made up with a
// status names (Synchronize's).
inline bool effect_names_status(Ctx& c, Effect source_effect) {
  SourceEffect e(source_effect);
  e.move = c.event.move;
  e.made_up_status = c.event.made_up_status;
  return status_of(e) != Condition::None;
}
// `!!effect.secondaries` of a boost's effect: only a move has any.
inline bool effect_has_secondaries(Ctx& c, Effect source_effect) {
  if (c.event.move) return c.event.move->n_secondaries > 0;
  return source_effect.is_move() && data(source_effect.move()).n_secondaries > 0;
}

// --- steelyspirit ---
SV_HANDLER(Ability, SteelySpirit, onAllyBasePower) {
  if (c.event.move->type == Type::Steel) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- stench ---
SV_HANDLER(Ability, Stench, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.category != Category::Status) {
    for (int i = 0; i < move.n_secondaries; i++) {
      if (move.secondaries[size_t(i)].volatile_status == Condition::Flinch) return relay::undefined;
    }
    if (move.n_secondaries == MAX_SECONDARIES) unported("more secondaries than a move has room for");
    HitEffect flinch;
    flinch.present = true;
    flinch.chance = 10;
    flinch.volatile_status = Condition::Flinch;
    flinch.kings_rock = true;
    move.secondaries[move.n_secondaries++] = flinch;
  }
  return relay::undefined;
}

// --- stickyhold ---
SV_HANDLER(Ability, StickyHold, onTakeItem) {
  // onTakeItem(item, pokemon, source)
  const Ref pokemon = t.pokemon;
  if (!c.active_move) unported("Sticky Hold with no move in use"); // Showdown throws
  if (!mon(c, pokemon).hp || mon(c, pokemon).item == Item::StickyBarb) return relay::undefined;
  if ((source && source != pokemon) || c.active_move->id == Move::KnockOff) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Sticky Hold")});
    return relay::no;
  }
  return relay::undefined;
}

// --- stormdrain ---
SV_HANDLER(Ability, StormDrain, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Water) {
    if (!boost(c, sparse({{SPA, 1}})).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Storm Drain")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, StormDrain, onAnyRedirectTarget) {
  // onAnyRedirectTarget(target, source, source2, move). Showdown runs
  // RedirectTarget only with more than one active Pokémon a side
  // (pokemon.ts:850), so singles never comes here.
  ActiveMove& move = *c.event.move;
  if (move.type != Type::Water || move.has_flag(MoveFlag::Pledgecombo)) return relay::undefined;
  const Target redirect_target = move.target == Target::RandomNormal || move.target == Target::AdjacentFoe ? Target::Normal : move.target;
  // validTarget(holder, source, type)
  if (valid_target_loc(get_loc_of(source, holder(c)), redirect_target)) {
    if (move.smart_target == Tri::True) move.smart_target = Tri::False;
    if (holder(c) != t.pokemon) add(c, {part::text("-activate"), part::pokemon(c.b, holder(c)), part::text("ability: Storm Drain")});
    return relay::pokemon(holder(c));
  }
  return relay::undefined;
}

// --- strongjaw ---
SV_HANDLER(Ability, StrongJaw, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Bite)) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- sturdy ---
SV_HANDLER(Ability, Sturdy, onTryHit) {
  // onTryHit(pokemon, target, move)
  if (c.event.move->ohko != Ohko::None) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Sturdy")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Sturdy, onDamage) {
  // onDamage(damage, target, source, effect)
  const Pokemon& target = mon(c, t.pokemon);
  if (target.hp == target.maxhp && value.number >= target.hp && source_effect.is_move()) {
    add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Sturdy")});
    return relay::number(target.hp - 1);
  }
  return relay::undefined;
}

// --- suctioncups ---
SV_HANDLER(Ability, SuctionCups, onDragOut) {
  add(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Suction Cups")});
  return relay::null;
}

// --- superluck ---
SV_HANDLER(Ability, SuperLuck, onModifyCritRatio) { return relay::number(value.number + 1); }

// --- supersweetsyrup ---
SV_HANDLER(Ability, SupersweetSyrup, onStart) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).syrup_triggered) return relay::undefined;
  mon(c, pokemon).syrup_triggered = true;
  add(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("Supersweet Syrup")});
  // pokemon.adjacentFoes()
  if (const Ref target = ally_with_hp(c.b, pokemon.side ^ 1)) {
    if (has_volatile(c.b, target, Condition::Substitute)) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target)});
    } else {
      boost(c, sparse({{EVASION, -1}}), target, pokemon, {}, true);
    }
  }
  return relay::undefined;
}

// --- supremeoverlord ---
inline constexpr std::string_view FALLEN[] = {"fallen0", "fallen1", "fallen2", "fallen3", "fallen4", "fallen5"};
SV_HANDLER(Ability, SupremeOverlord, onStart) {
  const Ref pokemon = t.pokemon;
  const int total_fainted = c.b.sides[pokemon.side].total_fainted;
  if (total_fainted) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Supreme Overlord")});
    const int fallen = std::min(total_fainted, 5);
    add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text(FALLEN[fallen]), part::text("[silent]")});
    c.effect_state->fallen = fallen;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, SupremeOverlord, onEnd) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).being_called_back || !c.effect_state->fallen) return relay::undefined;
  add(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text(FALLEN[c.effect_state->fallen]), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Ability, SupremeOverlord, onBasePower) {
  if (c.effect_state->fallen) {
    static constexpr double POW_MOD[] = {4096, 4506, 4915, 5325, 5734, 6144};
    chain_modify(c, POW_MOD[c.effect_state->fallen], 4096);
  }
  return relay::undefined;
}

// --- surgesurfer ---
SV_HANDLER(Ability, SurgeSurfer, onModifySpe) {
  if (is_terrain(c, Condition::ElectricTerrain)) chain_modify(c, 2);
  return relay::undefined;
}

// --- swarm ---
SV_HANDLER(Ability, Swarm, onModifyAtk) {
  // onModifyAtk(atk, attacker, defender, move)
  const Pokemon& attacker = mon(c, t.pokemon);
  if (c.event.move->type == Type::Bug && attacker.hp <= double(attacker.maxhp) / 3) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, Swarm, onModifySpA, Ability, Swarm, onModifyAtk)

// --- sweetveil ---
SV_HANDLER(Ability, SweetVeil, onAllySetStatus) {
  // onAllySetStatus(status, target, source, effect)
  if (value.effect().is(Condition::Slp)) {
    add(c, {part::text("-block"), part::pokemon(c.b, t.pokemon), part::text("ability: Sweet Veil"), part::of(c.b, holder(c))});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, SweetVeil, onAllyTryAddVolatile) {
  if (value.effect().is(Condition::Yawn)) {
    add(c, {part::text("-block"), part::pokemon(c.b, t.pokemon), part::text("ability: Sweet Veil"), part::of(c.b, holder(c))});
    return relay::null;
  }
  return relay::undefined;
}

// --- swiftswim ---
SV_HANDLER(Ability, SwiftSwim, onModifySpe) {
  const Condition weather = effective_weather(c, t.pokemon);
  if (weather == Condition::Raindance || weather == Condition::Primordialsea) chain_modify(c, 2);
  return relay::undefined;
}

// --- swordofruin ---
SV_HANDLER(Ability, SwordOfRuin, onStart) {
  if (suppressing_ability(c, t.pokemon)) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Sword of Ruin")});
  return relay::undefined;
}
SV_HANDLER(Ability, SwordOfRuin, onAnyModifyDef) {
  // onAnyModifyDef(def, target, source, move). Only the damage formula asks
  // with a move; Showdown throws without one.
  if (!c.event.move) unported("Sword of Ruin asked of a stat with no move in use");
  ActiveMove& move = *c.event.move;
  const Ref ability_holder = holder(c);
  if (has_ability(c, t.pokemon, Ability::SwordOfRuin)) return relay::undefined;
  if (!(move.ruined_def && has_ability(c, move.ruined_def, Ability::SwordOfRuin))) move.ruined_def = ability_holder;
  if (move.ruined_def != ability_holder) return relay::undefined;
  chain_modify(c, 0.75);
  return relay::undefined;
}

// --- symbiosis ---
SV_HANDLER(Ability, Symbiosis, onAllyAfterUseItem) {
  // onAllyAfterUseItem(item, pokemon). In singles the one ally is the holder
  // itself, whose item is already gone, so nothing is taken.
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).switch_flag) return relay::undefined;
  const Ref src = holder(c);
  const Item my_item = take_item(c, src);
  if (my_item == Item::None) return relay::undefined;
  if (!SV_SINGLE(c, "TakeItem", effect(my_item), &mon(c, src).item_state, on(pokemon), src, c.effect, relay::effect(effect(my_item))).truthy() ||
      !set_item(c, pokemon, my_item)) {
    mon(c, src).item = my_item;
    return relay::undefined;
  }
  add(c, {part::text("-activate"), part::pokemon(c.b, src), part::text("ability: Symbiosis"), part::item(my_item), part::of(c.b, pokemon)});
  return relay::undefined;
}

// --- synchronize ---
SV_HANDLER(Ability, Synchronize, onAfterSetStatus) {
  // onAfterSetStatus(status, target, source, effect)
  const Ref target = t.pokemon;
  if (!source || source == target) return relay::undefined;
  if (source_effect && id_of(source_effect) == "toxicspikes") return relay::undefined;
  const Condition status = value.effect().condition();
  if (status == Condition::Slp || status == Condition::Frz) return relay::undefined;
  add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Synchronize")});
  // `{status: status.id, id: 'synchronize'}`: an object made up to pass for a
  // status move, with an id and a status and no type.
  SourceEffect made_up(effect(Ability::Synchronize));
  made_up.made_up_status = status;
  try_set_status(c, source, status, target, made_up);
  return relay::undefined;
}

// --- tabletsofruin ---
SV_HANDLER(Ability, TabletsOfRuin, onStart) {
  if (suppressing_ability(c, t.pokemon)) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Tablets of Ruin")});
  return relay::undefined;
}
SV_HANDLER(Ability, TabletsOfRuin, onAnyModifyAtk) {
  // onAnyModifyAtk(atk, source, target, move): the event's target is the attacker.
  if (!c.event.move) unported("Tablets of Ruin asked of a stat with no move in use");
  ActiveMove& move = *c.event.move;
  const Ref ability_holder = holder(c);
  if (has_ability(c, t.pokemon, Ability::TabletsOfRuin)) return relay::undefined;
  if (!move.ruined_atk) move.ruined_atk = ability_holder;
  if (move.ruined_atk != ability_holder) return relay::undefined;
  chain_modify(c, 0.75);
  return relay::undefined;
}

// --- tangledfeet ---
SV_HANDLER(Ability, TangledFeet, onModifyAccuracy) {
  // onModifyAccuracy(accuracy, target)
  if (!value.is_number()) return relay::undefined;
  if (t.is_pokemon() && has_volatile(c.b, t.pokemon, Condition::Confusion)) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- tanglinghair ---
SV_HANDLER(Ability, TanglingHair, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target, true)) {
    add(c, {part::text("-ability"), part::pokemon(c.b, target), part::text("Tangling Hair")});
    boost(c, sparse({{SPE, -1}}), source, target, {}, true);
  }
  return relay::undefined;
}

// --- technician ---
SV_HANDLER(Ability, Technician, onBasePower) {
  const double base_power_after_multiplier = modify(value.number, c.event.modifier);
  if (base_power_after_multiplier <= 60) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- telepathy ---
SV_HANDLER(Ability, Telepathy, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && is_ally(target, source) && c.event.move->category != Category::Status) {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Telepathy")});
    return relay::null;
  }
  return relay::undefined;
}

// --- teraformzero ---
SV_HANDLER(Ability, TeraformZero, onAfterTerastallization) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).base_species != Species::TerapagosStellar) return relay::undefined;
  if (c.b.field.weather != Condition::None || c.b.field.terrain != Condition::None) {
    add(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("Teraform Zero")});
    clear_weather(c);
    clear_terrain(c);
  }
  return relay::undefined;
}

// --- terashift ---
SV_HANDLER(Ability, TeraShift, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  if (data(mon(c, pokemon).base_species).base_species != Species::Terapagos) return relay::undefined;
  // species.forme !== 'Terastal'
  if (mon(c, pokemon).species != Species::TerapagosTerastal) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Tera Shift")});
    forme_change(c, pokemon, Species::TerapagosTerastal, c.effect, true);
  }
  return relay::undefined;
}

// --- teravolt ---
SV_HANDLER(Ability, Teravolt, onStart) {
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Teravolt")});
  return relay::undefined;
}
SV_HANDLER(Ability, Teravolt, onModifyMove) {
  c.event.move->ignore_ability = true;
  return relay::undefined;
}

// --- thermalexchange ---
SV_HANDLER(Ability, ThermalExchange, onDamagingHit) {
  if (c.event.move->type == Type::Fire) boost(c, sparse({{ATK, 1}}));
  return relay::undefined;
}
SV_HANDLER(Ability, ThermalExchange, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Brn) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Thermal Exchange")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, ThermalExchange, onSetStatus) {
  // onSetStatus(status, target, source, effect)
  if (!value.effect().is(Condition::Brn)) return relay::undefined;
  if (effect_names_status(c, source_effect)) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Thermal Exchange")});
  }
  return relay::no;
}

// --- thickfat ---
SV_HANDLER(Ability, ThickFat, onSourceModifyAtk) {
  const Type type = c.event.move->type;
  if (type == Type::Ice || type == Type::Fire) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, ThickFat, onSourceModifySpA, Ability, ThickFat, onSourceModifyAtk)

// --- tintedlens ---
SV_HANDLER(Ability, TintedLens, onModifyDamage) {
  // onModifyDamage(damage, source, target, move): the event's source is the move's target.
  if (c.event.move->hit_data_of(source).type_mod < 0) chain_modify(c, 2);
  return relay::undefined;
}

// --- torrent ---
SV_HANDLER(Ability, Torrent, onModifyAtk) {
  const Pokemon& attacker = mon(c, t.pokemon);
  if (c.event.move->type == Type::Water && attacker.hp <= double(attacker.maxhp) / 3) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, Torrent, onModifySpA, Ability, Torrent, onModifyAtk)

// --- toughclaws ---
SV_HANDLER(Ability, ToughClaws, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Contact)) chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- toxicboost ---
SV_HANDLER(Ability, ToxicBoost, onBasePower) {
  const Condition status = mon(c, t.pokemon).status;
  if ((status == Condition::Psn || status == Condition::Tox) && c.event.move->category == Category::Physical) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- toxicchain ---
SV_HANDLER(Ability, ToxicChain, onSourceDamagingHit) {
  // onSourceDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (has_ability(c, target, Ability::ShieldDust) || has_item(c, target, Item::CovertCloak)) return relay::undefined;
  if (random_chance(c, 3, 10)) try_set_status(c, target, Condition::Tox, source);
  return relay::undefined;
}

// --- toxicdebris ---
SV_HANDLER(Ability, ToxicDebris, onDamagingHit) {
  const Ref target = t.pokemon;
  const int side = is_ally(source, target) ? source.side ^ 1 : source.side;
  const EffectState* toxic_spikes = side_condition_state(c.b, side, Condition::ToxicSpikes);
  if (c.event.move->category == Category::Physical && (!toxic_spikes || toxic_spikes->layers < 2)) {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Toxic Debris")});
    add_side_condition(c, side, Condition::ToxicSpikes, target);
  }
  return relay::undefined;
}

// --- trace ---
SV_HANDLER(Ability, Trace, onStart) {
  const Ref pokemon = t.pokemon;
  c.effect_state->seek = true;
  // n.b. only affects Hackmons
  if (const Ref foe = ally_with_hp(c.b, pokemon.side ^ 1); foe && mon(c, foe).ability == Ability::NoAbility) c.effect_state->seek = false;
  // The interaction with Ability Shield is like that with No Ability.
  if (has_item(c, pokemon, Item::AbilityShield)) {
    add(c, {part::text("-block"), part::pokemon(c.b, pokemon), part::text("item: Ability Shield")});
    c.effect_state->seek = false;
  }
  if (c.effect_state->seek) SV_SINGLE(c, "Update", c.effect, c.effect_state, on(pokemon));
  return relay::undefined;
}
SV_HANDLER(Ability, Trace, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (!c.effect_state->seek) return relay::undefined;
  // pokemon.adjacentFoes(), filtered.
  const Ref foe = ally_with_hp(c.b, pokemon.side ^ 1);
  if (!foe || has_flag(mon(c, foe).ability, AbilityFlag::Notrace) || mon(c, foe).ability == Ability::NoAbility) return relay::undefined;
  // this.sample(possibleTargets): one target, and still a draw.
  random(c, 1);
  set_ability(c, pokemon, mon(c, foe).ability, foe);
  return relay::undefined;
}

// --- transistor ---
SV_HANDLER(Ability, Transistor, onModifyAtk) {
  if (c.event.move->type == Type::Electric) chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, Transistor, onModifySpA, Ability, Transistor, onModifyAtk)

// --- triage ---
SV_HANDLER(Ability, Triage, onModifyPriority) {
  // onModifyPriority(priority, pokemon, target, move)
  if (c.event.move && c.event.move->has_flag(MoveFlag::Heal)) return relay::number(value.number + 3);
  return relay::undefined;
}

// --- truant ---
SV_HANDLER(Ability, Truant, onStart) {
  const Ref pokemon = t.pokemon;
  remove_volatile(c, pokemon, Condition::Truant);
  if (mon(c, pokemon).active_turns && (mon(c, pokemon).move_this_turn_result != MoveResult::Undefined || !will_move(c.b, pokemon))) {
    add_volatile(c, pokemon, Condition::Truant);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Truant, onBeforeMove) {
  const Ref pokemon = t.pokemon;
  if (remove_volatile(c, pokemon, Condition::Truant)) {
    add(c, {part::text("cant"), part::pokemon(c.b, pokemon), part::text("ability: Truant")});
    return relay::no;
  }
  add_volatile(c, pokemon, Condition::Truant);
  return relay::undefined;
}

// --- turboblaze ---
SV_HANDLER(Ability, Turboblaze, onStart) {
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Turboblaze")});
  return relay::undefined;
}
SV_HANDLER(Ability, Turboblaze, onModifyMove) {
  c.event.move->ignore_ability = true;
  return relay::undefined;
}

// --- unaware ---
SV_HANDLER(Ability, Unaware, onAnyModifyBoost) {
  // onAnyModifyBoost(boosts, pokemon)
  const Ref pokemon = t.pokemon;
  const Ref unaware_user = holder(c);
  if (unaware_user == pokemon) return relay::undefined;
  SparseBoosts boosts = value.boosts();
  if (unaware_user == c.active_pokemon && pokemon == c.active_target) {
    boosts.set(DEF, 0);
    boosts.set(SPD, 0);
    boosts.set(EVASION, 0);
  }
  if (pokemon == c.active_pokemon && unaware_user == c.active_target) {
    boosts.set(ATK, 0);
    boosts.set(DEF, 0);
    boosts.set(SPA, 0);
    boosts.set(ACCURACY, 0);
  }
  return relay::boosts(boosts);
}

// --- unburden ---
SV_HANDLER(Ability, Unburden, onAfterUseItem) {
  // onAfterUseItem(item, pokemon)
  if (t.pokemon != holder(c)) return relay::undefined;
  add_volatile(c, t.pokemon, Condition::Unburden);
  return relay::undefined;
}
SV_HANDLER(Ability, Unburden, onTakeItem) {
  add_volatile(c, t.pokemon, Condition::Unburden);
  return relay::undefined;
}
SV_HANDLER(Ability, Unburden, onEnd) {
  remove_volatile(c, t.pokemon, Condition::Unburden);
  return relay::undefined;
}
SV_HANDLER(Condition, Unburden, onModifySpe) {
  if (mon(c, t.pokemon).item == Item::None && !ignoring_ability(c, t.pokemon)) chain_modify(c, 2);
  return relay::undefined;
}

// --- unnerve ---
SV_HANDLER(Ability, Unnerve, onStart) {
  if (c.effect_state->unnerved) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Unnerve")});
  c.effect_state->unnerved = true;
  return relay::undefined;
}
SV_HANDLER(Ability, Unnerve, onEnd) {
  c.effect_state->unnerved = false;
  return relay::undefined;
}
SV_HANDLER(Ability, Unnerve, onFoeTryEatItem) { return relay::boolean(!c.effect_state->unnerved); }

// --- unseenfist ---
SV_HANDLER(Ability, UnseenFist, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Contact)) move.flags &= ~flag(MoveFlag::Protect);
  return relay::undefined;
}

// --- vesselofruin ---
SV_HANDLER(Ability, VesselOfRuin, onStart) {
  if (suppressing_ability(c, t.pokemon)) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Vessel of Ruin")});
  return relay::undefined;
}
SV_HANDLER(Ability, VesselOfRuin, onAnyModifySpA) {
  // onAnyModifySpA(spa, source, target, move): the event's target is the attacker.
  if (!c.event.move) unported("Vessel of Ruin asked of a stat with no move in use");
  ActiveMove& move = *c.event.move;
  const Ref ability_holder = holder(c);
  if (has_ability(c, t.pokemon, Ability::VesselOfRuin)) return relay::undefined;
  if (!move.ruined_spa) move.ruined_spa = ability_holder;
  if (move.ruined_spa != ability_holder) return relay::undefined;
  chain_modify(c, 0.75);
  return relay::undefined;
}

// --- victorystar ---
SV_HANDLER(Ability, VictoryStar, onAnyModifyAccuracy) {
  // onAnyModifyAccuracy(accuracy, target, source)
  if (is_ally(source, holder(c)) && value.is_number()) chain_modify(c, 4506, 4096);
  return relay::undefined;
}

// --- vitalspirit ---
SV_HANDLER(Ability, VitalSpirit, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Slp) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Vital Spirit")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, VitalSpirit, onSetStatus) {
  if (!value.effect().is(Condition::Slp)) return relay::undefined;
  if (effect_names_status(c, source_effect)) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Vital Spirit")});
  }
  return relay::no;
}
SV_HANDLER(Ability, VitalSpirit, onTryAddVolatile) {
  if (value.effect().is(Condition::Yawn)) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Vital Spirit")});
    return relay::null;
  }
  return relay::undefined;
}

// --- voltabsorb ---
SV_HANDLER(Ability, VoltAbsorb, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Electric) {
    if (!heal(c, double(mon(c, target).base_maxhp) / 4).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Volt Absorb")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- wanderingspirit ---
SV_HANDLER(Ability, WanderingSpirit, onDamagingHit) {
  if (check_move_makes_contact(c, *c.event.move, source, t.pokemon)) skill_swap(c, source, t.pokemon);
  return relay::undefined;
}

// --- waterabsorb ---
SV_HANDLER(Ability, WaterAbsorb, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Water) {
    if (!heal(c, double(mon(c, target).base_maxhp) / 4).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Water Absorb")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- waterbubble ---
SV_HANDLER(Ability, WaterBubble, onSourceModifyAtk) {
  if (c.event.move->type == Type::Fire) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, WaterBubble, onSourceModifySpA, Ability, WaterBubble, onSourceModifyAtk)
SV_HANDLER(Ability, WaterBubble, onModifyAtk) {
  if (c.event.move->type == Type::Water) chain_modify(c, 2);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, WaterBubble, onModifySpA, Ability, WaterBubble, onModifyAtk)
SV_HANDLER(Ability, WaterBubble, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Brn) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Water Bubble")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, WaterBubble, onSetStatus) {
  if (!value.effect().is(Condition::Brn)) return relay::undefined;
  if (effect_names_status(c, source_effect)) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Water Bubble")});
  }
  return relay::no;
}

// --- watercompaction ---
SV_HANDLER(Ability, WaterCompaction, onDamagingHit) {
  if (c.event.move->type == Type::Water) boost(c, sparse({{DEF, 2}}));
  return relay::undefined;
}

// --- waterveil ---
SV_HANDLER(Ability, WaterVeil, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Brn) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Water Veil")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, WaterVeil, onSetStatus) {
  if (!value.effect().is(Condition::Brn)) return relay::undefined;
  if (effect_names_status(c, source_effect)) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Water Veil")});
  }
  return relay::no;
}

// --- weakarmor ---
SV_HANDLER(Ability, WeakArmor, onDamagingHit) {
  if (c.event.move->category == Category::Physical) boost(c, sparse({{DEF, -1}, {SPE, 2}}), t.pokemon, t.pokemon);
  return relay::undefined;
}

// --- wellbakedbody ---
SV_HANDLER(Ability, WellBakedBody, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Fire) {
    if (!boost(c, sparse({{DEF, 2}})).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Well-Baked Body")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- whitesmoke ---
SV_HANDLER(Ability, WhiteSmoke, onTryBoost) {
  // onTryBoost(boost, target, source, effect)
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts boosts = value.boosts();
  bool show_msg = false;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (boosts.has(stat) && boosts.get(stat) < 0) {
      boosts.remove(stat);
      show_msg = true;
    }
  }
  if (show_msg && !effect_has_secondaries(c, source_effect) && id_of(source_effect) != "octolock") {
    add(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("[from] ability: White Smoke"),
            part::of(c.b, target)});
  }
  return relay::boosts(boosts);
}

// --- wimpout ---
SV_HANDLER(Ability, WimpOut, onEmergencyExit) {
  // onEmergencyExit(originalHp, target)
  const Ref target = t.pokemon;
  Pokemon& p = mon(c, target);
  if (!p.hp || p.hp > double(p.maxhp) / 2 || value.number <= double(p.maxhp) / 2) return relay::undefined;
  if (!can_switch(c.b, target.side) || p.force_switch_flag || p.switch_flag) return relay::undefined;
  for (int s = 0; s < 2; s++) {
    if (const Ref active = active_of(c.b, s)) {
      mon(c, active).switch_flag = false;
      mon(c, active).switch_flag_move = Move::None;
    }
  }
  p.switch_flag = true;
  add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Wimp Out")});
  return relay::undefined;
}

// --- windpower ---
SV_HANDLER(Ability, WindPower, onDamagingHit) {
  if (c.event.move->has_flag(MoveFlag::Wind)) add_volatile(c, t.pokemon, Condition::Charge);
  return relay::undefined;
}
SV_HANDLER(Ability, WindPower, onSideConditionStart) {
  // onSideConditionStart(side, source, sideCondition)
  if (source_effect.is(Condition::Tailwind)) add_volatile(c, holder(c), Condition::Charge);
  return relay::undefined;
}

// --- windrider ---
SV_HANDLER(Ability, WindRider, onStart) {
  const Ref pokemon = t.pokemon;
  if (side_condition_state(c.b, pokemon.side, Condition::Tailwind)) boost(c, sparse({{ATK, 1}}), pokemon, pokemon);
  return relay::undefined;
}
SV_HANDLER(Ability, WindRider, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->has_flag(MoveFlag::Wind)) {
    if (!boost(c, sparse({{ATK, 1}}), target, target).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Wind Rider")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, WindRider, onSideConditionStart) {
  if (source_effect.is(Condition::Tailwind)) boost(c, sparse({{ATK, 1}}), holder(c), holder(c));
  return relay::undefined;
}

// --- wonderguard ---
SV_HANDLER(Ability, WonderGuard, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (target == source || move.category == Category::Status || move.id == Move::Struggle) return relay::undefined;
  // Sky Drop, which this lets through while it lifts, is not in Gen 9.
  if (run_effectiveness(c, target, move) <= 0 || !run_immunity(c, target, move)) {
    if (move.smart_target == Tri::True) {
      move.smart_target = Tri::False;
    } else {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Wonder Guard")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- wonderskin ---
SV_HANDLER(Ability, WonderSkin, onModifyAccuracy) {
  // onModifyAccuracy(accuracy, target, source, move)
  if (c.event.move->category == Category::Status && value.is_number()) return relay::number(50);
  return relay::undefined;
}

// --- zenmode ---
// Darmanitan is not in Gen 9, so nothing past the first test of each of
// these can be reached; its formes have no names here and are told by id.
inline bool is_zen_forme(Species s) { return id_of(s) == "darmanitanzen" || id_of(s) == "darmanitangalarzen"; }
SV_HANDLER(Ability, ZenMode, onResidual) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  if (id_of(data(p.base_species).base_species) != "darmanitan" || p.transformed) return relay::undefined;
  if (p.hp <= double(p.maxhp) / 2 && !is_zen_forme(p.species)) {
    add_volatile(c, pokemon, Condition::ZenMode);
  } else if (p.hp > double(p.maxhp) / 2 && is_zen_forme(p.species)) {
    add_volatile(c, pokemon, Condition::ZenMode); // in case of base Darmanitan-Zen
    remove_volatile(c, pokemon, Condition::ZenMode);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, ZenMode, onEnd) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (!has_volatile(c.b, pokemon, Condition::ZenMode) || !p.hp) return relay::undefined;
  p.transformed = false;
  delete_volatile(c, pokemon, Condition::ZenMode);
  if (id_of(data(p.species).base_species) == "darmanitan" && data(p.species).battle_only != Species::None) {
    forme_change(c, pokemon, data(p.species).battle_only, c.effect, false, 0, "[silent]");
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ZenMode, onStart) {
  // formeChange('Darmanitan-Zen') or ('Darmanitan-Galar-Zen'): species Gen 9 has not.
  unported("Zen Mode: Darmanitan is not in Gen 9");
}
SV_HANDLER(Condition, ZenMode, onEnd) {
  const Ref pokemon = t.pokemon;
  if (is_zen_forme(mon(c, pokemon).species)) forme_change(c, pokemon, data(mon(c, pokemon).species).battle_only, c.effect);
  return relay::undefined;
}

// --- zerotohero ---
SV_HANDLER(Ability, ZeroToHero, onSwitchOut) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (data(p.base_species).base_species != Species::Palafin) return relay::undefined;
  // species.forme !== 'Hero'
  if (p.species != Species::PalafinHero) {
    forme_change(c, pokemon, Species::PalafinHero, c.effect, true);
    p.hero_message_displayed = false;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, ZeroToHero, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (data(p.base_species).base_species != Species::Palafin) return relay::undefined;
  if (!p.hero_message_displayed && p.species == Species::PalafinHero) {
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Zero to Hero")});
    p.hero_message_displayed = true;
  }
  return relay::undefined;
}

} // namespace sv
