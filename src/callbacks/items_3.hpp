// Handlers of the items (data/items.ts), from `poisonbarb` to `the last`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// What many items of this file share. (The names begin `i3_` because every
// batch's file is included into the one namespace.)
//
// onBasePower(basePower, user, target, move) of an item that strengthens the
// moves of one type.
inline Relay i3_type_boost(Ctx& c, Type type) {
  if (c.event.move->type == type) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
// onTakeItem(item, pokemon, source) of an item that the species with this
// number keeps.
inline Relay i3_kept_by(Ctx& c, Ref pokemon, Ref source, int num) {
  if ((source && data(mon(c, source).base_species).num == num) || data(mon(c, pokemon).base_species).num == num) return relay::no;
  return relay::yes;
}
// onSourceModifyDamage(damage, source, target, move) of a berry that halves
// the damage of a super-effective move of one type. The holder is the move's
// target, which is the event's source.
inline Relay i3_resist_berry(Ctx& c, Ref target, Type type) {
  ActiveMove& move = *c.event.move;
  if (move.type == type && move.hit_data_of(target).type_mod > 0) {
    const bool hit_sub = has_volatile(c.b, target, Condition::Substitute) && !move.has_flag(MoveFlag::Bypasssub) && !move.infiltrates;
    if (hit_sub) return relay::undefined;
    if (eat_item(c, target)) {
      SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, target), part::name(c.effect), part::text("[weaken]")});
      chain_modify(c, 0.5);
    }
  }
  return relay::undefined;
}
// onUpdate(pokemon) of a berry eaten at a quarter of the HP, or at half with
// Gluttony.
inline Relay i3_pinch_berry(Ctx& c, Ref pokemon) {
  const Pokemon& p = mon(c, pokemon);
  if (p.hp <= double(p.maxhp) / 4 || (p.hp <= double(p.maxhp) / 2 && has_ability(c, pokemon, Ability::Gluttony) && p.ability_state.gluttony)) {
    eat_item(c, pokemon);
  }
  return relay::undefined;
}

// --- poisonbarb ---
SV_HANDLER(Item, PoisonBarb, onBasePower) { return i3_type_boost(c, Type::Poison); }

// --- pomegberry ---
SV_HANDLER(Item, PomegBerry, onEat) { return relay::no; }

// --- the Power items ---
SV_HANDLER(Item, PowerAnklet, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Item, PowerBand, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Item, PowerBelt, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Item, PowerBracer, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Item, PowerLens, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Item, PowerWeight, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}

// --- powerherb ---
SV_HANDLER(Item, PowerHerb, onChargeMove) {
  // onChargeMove(pokemon, target, move)
  const Ref pokemon = t.pokemon;
  if (use_item(c, pokemon)) {
    attr_last_move(c, "[still]");
    SV_ADD_MOVE(c, {part::text("-anim"), part::pokemon(c.b, pokemon), part::move(c.event.move->id), part::pokemon(c.b, source)});
    return relay::no;
  }
  return relay::undefined;
}

// --- psychicseed ---
SV_HANDLER(Item, PsychicSeed, onStart) {
  if (!ignoring_item(c, t.pokemon) && is_terrain(c, Condition::PsychicTerrain)) use_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, PsychicSeed, onTerrainChange) {
  if (is_terrain(c, Condition::PsychicTerrain)) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- punchingglove ---
SV_HANDLER(Item, PunchingGlove, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Punch)) chain_modify(c, 4506, 4096);
  return relay::undefined;
}
SV_HANDLER(Item, PunchingGlove, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Punch)) move.flags &= ~flag(MoveFlag::Contact);
  return relay::undefined;
}

// --- qualotberry ---
SV_HANDLER(Item, QualotBerry, onEat) { return relay::no; }

// --- quickclaw ---
SV_HANDLER(Item, QuickClaw, onFractionalPriority) {
  // onFractionalPriority(priority, pokemon, target, move)
  const Ref pokemon = t.pokemon;
  if (c.event.move->category == Category::Status && has_ability(c, pokemon, Ability::MyceliumMight)) return relay::undefined;
  if (value.number <= 0 && random_chance(c, 1, 5)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("item: Quick Claw")});
    return relay::number(0.1);
  }
  return relay::undefined;
}

// --- rawstberry ---
SV_HANDLER(Item, RawstBerry, onUpdate) {
  if (mon(c, t.pokemon).status == Condition::Brn) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, RawstBerry, onEat) {
  if (mon(c, t.pokemon).status == Condition::Brn) cure_status(c, t.pokemon);
  return relay::undefined;
}

// --- razorclaw ---
SV_HANDLER(Item, RazorClaw, onModifyCritRatio) { return relay::number(value.number + 1); }

// --- razorfang ---
SV_HANDLER(Item, RazorFang, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.category != Category::Status) {
    for (int i = 0; i < move.n_secondaries; i++) {
      if (move.secondaries[size_t(i)].volatile_status == Condition::Flinch) return relay::undefined;
    }
    if (move.n_secondaries == MAX_SECONDARIES) unported("more secondaries than there is room for");
    HitEffect flinch;
    flinch.present = true, flinch.chance = 10, flinch.volatile_status = Condition::Flinch;
    move.secondaries[move.n_secondaries++] = flinch;
  }
  return relay::undefined;
}

// --- redcard ---
SV_HANDLER(Item, RedCard, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const Ref target = t.pokemon;
  if (source && source != target && mon(c, source).hp && mon(c, target).hp && c.event.move && c.event.move->category != Category::Status) {
    if (!mon(c, source).is_active || !can_switch(c.b, source.side) || mon(c, source).force_switch_flag || mon(c, target).force_switch_flag) {
      return relay::undefined;
    }
    // The item is used up even against a Pokémon that cannot be forced out.
    if (use_item(c, target, source)) {
      if (SV_EVENT(c, "DragOut", on(source), target, *c.event.move).truthy()) mon(c, source).force_switch_flag = true;
    }
  }
  return relay::undefined;
}

// --- rindoberry ---
SV_HANDLER(Item, RindoBerry, onSourceModifyDamage) { return i3_resist_berry(c, source, Type::Grass); }
SV_HANDLER(Item, RindoBerry, onEat) { return relay::undefined; }

// --- ringtarget ---
SV_HANDLER(Item, RingTarget, onNegateImmunity) { return relay::no; }

// --- rockyhelmet ---
SV_HANDLER(Item, RockyHelmet, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target)) damage(c, double(mon(c, source).base_maxhp) / 6, source, target);
  return relay::undefined;
}

// --- roomservice ---
SV_HANDLER(Item, RoomService, onStart) {
  if (!ignoring_item(c, t.pokemon) && pseudo_weather_state(c.b, effect(Condition::TrickRoom))) use_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, RoomService, onAnyPseudoWeatherChange) {
  const Ref pokemon = holder(c);
  if (pseudo_weather_state(c.b, effect(Condition::TrickRoom))) use_item(c, pokemon, pokemon);
  return relay::undefined;
}

// --- roseliberry ---
SV_HANDLER(Item, RoseliBerry, onSourceModifyDamage) { return i3_resist_berry(c, source, Type::Fairy); }
SV_HANDLER(Item, RoseliBerry, onEat) { return relay::undefined; }

// --- rowapberry ---
SV_HANDLER(Item, RowapBerry, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (c.event.move->category == Category::Special && mon(c, source).hp && mon(c, source).is_active && !has_ability(c, source, Ability::MagicGuard)) {
    if (eat_item(c, target)) {
      damage(c, double(mon(c, source).base_maxhp) / (has_ability(c, target, Ability::Ripen) ? 4 : 8), source, target);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, RowapBerry, onEat) { return relay::undefined; }

// --- rustedshield, rustedsword ---
SV_HANDLER(Item, RustedShield, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 889); }
SV_HANDLER(Item, RustedSword, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 888); }

// --- safetygoggles ---
SV_HANDLER(Item, SafetyGoggles, onImmunity) {
  const Condition type = value.effect().condition();
  if (type == Condition::Sandstorm || type == Condition::Hail || type == Condition::Powder) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Item, SafetyGoggles, onTryHit) {
  // onTryHit(pokemon, source, move)
  const Ref pokemon = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Powder) && pokemon != source && get_immunity(c, Condition::Powder, pokemon)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("item: Safety Goggles"), part::move(move.id)});
    return relay::null;
  }
  return relay::undefined;
}

// --- salacberry ---
SV_HANDLER(Item, SalacBerry, onUpdate) { return i3_pinch_berry(c, t.pokemon); }
SV_HANDLER(Item, SalacBerry, onEat) {
  boost(c, sparse({{SPE, 1}}));
  return relay::undefined;
}

// --- scopelens ---
SV_HANDLER(Item, ScopeLens, onModifyCritRatio) { return relay::number(value.number + 1); }

// --- sharpbeak ---
SV_HANDLER(Item, SharpBeak, onBasePower) { return i3_type_boost(c, Type::Flying); }

// --- shedshell ---
SV_HANDLER(Item, ShedShell, onTrapPokemon) {
  mon(c, t.pokemon).trapped = Trapped::No;
  return relay::undefined;
}
SV_HANDLER(Item, ShedShell, onMaybeTrapPokemon) {
  mon(c, t.pokemon).maybe_trapped = false;
  return relay::undefined;
}

// --- shellbell ---
SV_HANDLER(Item, ShellBell, onAfterMoveSecondarySelf) {
  // onAfterMoveSecondarySelf(pokemon, target, move)
  const Ref pokemon = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (move.total_damage && !mon(c, pokemon).force_switch_flag) heal(c, double(move.total_damage) / 8, pokemon);
  return relay::undefined;
}

// --- shucaberry ---
SV_HANDLER(Item, ShucaBerry, onSourceModifyDamage) { return i3_resist_berry(c, source, Type::Ground); }
SV_HANDLER(Item, ShucaBerry, onEat) { return relay::undefined; }

// --- silkscarf, silverpowder ---
SV_HANDLER(Item, SilkScarf, onBasePower) { return i3_type_boost(c, Type::Normal); }
SV_HANDLER(Item, SilverPowder, onBasePower) { return i3_type_boost(c, Type::Bug); }

// --- sitrusberry ---
SV_HANDLER(Item, SitrusBerry, onUpdate) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.hp <= double(p.maxhp) / 2) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, SitrusBerry, onTryEatItem) {
  // onTryEatItem(item, pokemon)
  const Ref pokemon = t.pokemon;
  if (!SV_EVENT(c, "TryHeal", on(pokemon), {}, c.effect, relay::number(double(mon(c, pokemon).base_maxhp) / 4)).truthy()) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Item, SitrusBerry, onEat) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 4);
  return relay::undefined;
}

// --- skyplate ---
SV_HANDLER(Item, SkyPlate, onPlate) { return relay::type(Type::Flying); }
SV_HANDLER(Item, SkyPlate, onBasePower) { return i3_type_boost(c, Type::Flying); }
SV_HANDLER(Item, SkyPlate, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 493); }

// --- snowball ---
SV_HANDLER(Item, Snowball, onDamagingHit) {
  if (c.event.move->type == Type::Ice) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- softsand ---
SV_HANDLER(Item, SoftSand, onBasePower) { return i3_type_boost(c, Type::Ground); }

// --- souldew ---
SV_HANDLER(Item, SoulDew, onBasePower) {
  // onBasePower(basePower, user, target, move)
  const ActiveMove* move = c.event.move;
  const int num = data(mon(c, t.pokemon).base_species).num;
  if (move && (num == 380 || num == 381) && (move->type == Type::Psychic || move->type == Type::Dragon)) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- spelltag ---
SV_HANDLER(Item, SpellTag, onBasePower) { return i3_type_boost(c, Type::Ghost); }

// --- splashplate ---
SV_HANDLER(Item, SplashPlate, onPlate) { return relay::type(Type::Water); }
SV_HANDLER(Item, SplashPlate, onBasePower) { return i3_type_boost(c, Type::Water); }
SV_HANDLER(Item, SplashPlate, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 493); }

// --- spookyplate ---
SV_HANDLER(Item, SpookyPlate, onPlate) { return relay::type(Type::Ghost); }
SV_HANDLER(Item, SpookyPlate, onBasePower) { return i3_type_boost(c, Type::Ghost); }
SV_HANDLER(Item, SpookyPlate, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 493); }

// --- starfberry ---
SV_HANDLER(Item, StarfBerry, onUpdate) { return i3_pinch_berry(c, t.pokemon); }
SV_HANDLER(Item, StarfBerry, onEat) {
  const Pokemon& p = mon(c, t.pokemon);
  std::array<int, BOOST_STATS> stats{};
  int n = 0;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (stat != ACCURACY && stat != EVASION && p.boosts[stat] < 6) stats[size_t(n++)] = stat;
  }
  if (n) {
    const int random_stat = sample(c, std::span<const int>(stats.data(), size_t(n)));
    boost(c, sparse({{random_stat, 2}}));
  }
  return relay::undefined;
}

// --- stickybarb ---
SV_HANDLER(Item, StickyBarb, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 8);
  return relay::undefined;
}
SV_HANDLER(Item, StickyBarb, onHit) {
  // onHit(target, source, move)
  const Ref target = t.pokemon;
  if (source && source != target && mon(c, source).item == Item::None && c.event.move &&
      check_move_makes_contact(c, *c.event.move, source, target)) {
    const Item barb = take_item(c, target);
    if (barb == Item::None) return relay::undefined;
    set_item(c, source, barb);
    // no message for Sticky Barb changing hands
  }
  return relay::undefined;
}

// --- stoneplate ---
SV_HANDLER(Item, StonePlate, onPlate) { return relay::type(Type::Rock); }
SV_HANDLER(Item, StonePlate, onBasePower) { return i3_type_boost(c, Type::Rock); }
SV_HANDLER(Item, StonePlate, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 493); }

// --- tamatoberry ---
SV_HANDLER(Item, TamatoBerry, onEat) { return relay::no; }

// --- tangaberry ---
SV_HANDLER(Item, TangaBerry, onSourceModifyDamage) { return i3_resist_berry(c, source, Type::Bug); }
SV_HANDLER(Item, TangaBerry, onEat) { return relay::undefined; }

// --- throatspray ---
SV_HANDLER(Item, ThroatSpray, onAfterMoveSecondarySelf) {
  // onAfterMoveSecondarySelf(target, source, move): the first is the move's user.
  if (c.event.move->has_flag(MoveFlag::Sound)) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- toxicorb ---
SV_HANDLER(Item, ToxicOrb, onResidual) {
  try_set_status(c, t.pokemon, Condition::Tox, t.pokemon);
  return relay::undefined;
}

// --- toxicplate ---
SV_HANDLER(Item, ToxicPlate, onPlate) { return relay::type(Type::Poison); }
SV_HANDLER(Item, ToxicPlate, onBasePower) { return i3_type_boost(c, Type::Poison); }
SV_HANDLER(Item, ToxicPlate, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 493); }

// --- twistedspoon ---
SV_HANDLER(Item, TwistedSpoon, onBasePower) { return i3_type_boost(c, Type::Psychic); }

// --- utilityumbrella ---
// The weathers the umbrella hides from its holder.
inline bool i3_umbrella_weather(Ctx& c) {
  return is_weather(c, {Condition::Sunnyday, Condition::Raindance, Condition::Desolateland, Condition::Primordialsea});
}
SV_HANDLER(Item, UtilityUmbrella, onStart) {
  const Ref pokemon = t.pokemon;
  if (!ignoring_item(c, pokemon)) return relay::undefined;
  if (i3_umbrella_weather(c)) SV_EVENT(c, "WeatherChange", on(pokemon), pokemon, c.effect);
  return relay::undefined;
}
SV_HANDLER(Item, UtilityUmbrella, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (!c.effect_state->inactive) return relay::undefined;
  c.effect_state->inactive = false;
  if (i3_umbrella_weather(c)) SV_EVENT(c, "WeatherChange", on(pokemon), pokemon, c.effect);
  return relay::undefined;
}
SV_HANDLER(Item, UtilityUmbrella, onEnd) {
  const Ref pokemon = t.pokemon;
  if (i3_umbrella_weather(c)) SV_EVENT(c, "WeatherChange", on(pokemon), pokemon, c.effect);
  c.effect_state->inactive = true;
  return relay::undefined;
}

// --- wacanberry ---
SV_HANDLER(Item, WacanBerry, onSourceModifyDamage) { return i3_resist_berry(c, source, Type::Electric); }
SV_HANDLER(Item, WacanBerry, onEat) { return relay::undefined; }

// --- weaknesspolicy ---
SV_HANDLER(Item, WeaknessPolicy, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (!move.damage && !move.damage_level && !has(move.own(), Callback::damageCallback) && move.hit_data_of(target).type_mod > 0) {
    use_item(c, target);
  }
  return relay::undefined;
}

// --- wellspringmask ---
SV_HANDLER(Item, WellspringMask, onBasePower) {
  // onBasePower(basePower, user, target, move)
  if (name_of(mon(c, t.pokemon).base_species).starts_with("Ogerpon-Wellspring")) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
SV_HANDLER(Item, WellspringMask, onTakeItem) {
  // onTakeItem(item, source): the second is the Pokémon that holds it.
  if (data(mon(c, t.pokemon).base_species).base_species == Species::Ogerpon) return relay::no;
  return relay::yes;
}

// --- whiteherb ---
// onStart(pokemon), which the item's other handlers call with its holder.
inline Relay i3_white_herb_start(Ctx& c, Ref pokemon) {
  c.effect_state->boosts = SparseBoosts{};
  bool ready = false;
  const Pokemon& p = mon(c, pokemon);
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (p.boosts[stat] < 0) {
      ready = true;
      c.effect_state->boosts.set(stat, 0);
    }
  }
  if (ready) use_item(c, holder(c));
  c.effect_state->boosts = SparseBoosts{};
  return relay::undefined;
}
SV_HANDLER(Item, WhiteHerb, flingEffect) {
  // effect(pokemon): Fling's onHit, so the Pokémon is the one hit.
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  bool activate = false;
  SparseBoosts boosts;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (p.boosts[stat] < 0) {
      activate = true;
      boosts.set(stat, 0);
    }
  }
  if (activate) {
    set_boost(c, pokemon, boosts);
    SV_ADD(c, {part::text("-clearnegativeboost"), part::pokemon(c.b, pokemon), part::text("[silent]")});
  }
  return relay::undefined;
}
SV_HANDLER(Item, WhiteHerb, onStart) { return i3_white_herb_start(c, t.pokemon); }
SV_HANDLER(Item, WhiteHerb, onAnySwitchIn) { return i3_white_herb_start(c, holder(c)); }
SV_HANDLER(Item, WhiteHerb, onAnyAfterMega) { return i3_white_herb_start(c, holder(c)); }
SV_HANDLER(Item, WhiteHerb, onAnyAfterMove) { return i3_white_herb_start(c, holder(c)); }
SV_HANDLER(Item, WhiteHerb, onResidual) { return i3_white_herb_start(c, t.pokemon); }
SV_HANDLER(Item, WhiteHerb, onUse) {
  set_boost(c, t.pokemon, c.effect_state->boosts);
  SV_ADD(c, {part::text("-clearnegativeboost"), part::pokemon(c.b, t.pokemon), part::text("[silent]")});
  return relay::undefined;
}

// --- widelens ---
SV_HANDLER(Item, WideLens, onSourceModifyAccuracy) {
  if (value.is_number()) chain_modify(c, 4505, 4096);
  return relay::undefined;
}

// --- wikiberry ---
SV_HANDLER(Item, WikiBerry, onUpdate) { return i3_pinch_berry(c, t.pokemon); }
SV_HANDLER(Item, WikiBerry, onTryEatItem) {
  // onTryEatItem(item, pokemon)
  const Ref pokemon = t.pokemon;
  if (!SV_EVENT(c, "TryHeal", on(pokemon), {}, c.effect, relay::number(double(mon(c, pokemon).base_maxhp) / 3)).truthy()) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Item, WikiBerry, onEat) {
  const Ref pokemon = t.pokemon;
  heal(c, double(mon(c, pokemon).base_maxhp) / 3);
  if (data(mon(c, pokemon).set.nature).minus == Stat::Spa) add_volatile(c, pokemon, Condition::Confusion);
  return relay::undefined;
}

// --- wiseglasses ---
SV_HANDLER(Item, WiseGlasses, onBasePower) {
  if (c.event.move->category == Category::Special) chain_modify(c, 4505, 4096);
  return relay::undefined;
}

// --- yacheberry ---
SV_HANDLER(Item, YacheBerry, onSourceModifyDamage) { return i3_resist_berry(c, source, Type::Ice); }
SV_HANDLER(Item, YacheBerry, onEat) { return relay::undefined; }

// --- zapplate ---
SV_HANDLER(Item, ZapPlate, onPlate) { return relay::type(Type::Electric); }
SV_HANDLER(Item, ZapPlate, onBasePower) { return i3_type_boost(c, Type::Electric); }
SV_HANDLER(Item, ZapPlate, onTakeItem) { return i3_kept_by(c, t.pokemon, source, 493); }

// --- zoomlens ---
SV_HANDLER(Item, ZoomLens, onSourceModifyAccuracy) {
  // onSourceModifyAccuracy(accuracy, target)
  if (value.is_number() && !will_move(c.b, t.pokemon)) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

} // namespace sv
