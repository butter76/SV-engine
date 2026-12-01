// Handlers of the abilities (data/abilities.ts), from `psychicsurge` to `steelworker`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect?.status`: the status a move itself gives, when the event's effect
// is a move (a secondary's status is not the move's).
inline bool a4_effect_has_status(Ctx& c, Effect e) {
  // Synchronize passes a status on from an object made up with one.
  if (c.event.made_up_status != Condition::None) return true;
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move->hit.status != Condition::None;
  return data(e.move()).hit.status != Condition::None;
}
// `effect.isBerry`.
constexpr bool a4_is_berry(Effect e) { return e.is_item() && data(e.item()).is_berry; }
// `for (i in boost) boost[i] *= 2`.
constexpr SparseBoosts a4_doubled(SparseBoosts b) {
  for (int i = 0; i < b.n; i++) b.set(b.order[size_t(i)], b.get(b.order[size_t(i)]) * 2);
  return b;
}

// --- psychicsurge ---
SV_HANDLER(Ability, PsychicSurge, onStart) {
  set_terrain(c, Condition::PsychicTerrain);
  return relay::undefined;
}

// --- punkrock ---
SV_HANDLER(Ability, PunkRock, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Sound)) chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Ability, PunkRock, onSourceModifyDamage) {
  if (c.event.move->has_flag(MoveFlag::Sound)) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- purepower ---
SV_HANDLER(Ability, PurePower, onModifyAtk) {
  chain_modify(c, 2);
  return relay::undefined;
}

// --- purifyingsalt ---
SV_HANDLER(Ability, PurifyingSalt, onSetStatus) {
  if (a4_effect_has_status(c, source_effect)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Purifying Salt")});
  }
  return relay::no;
}
SV_HANDLER(Ability, PurifyingSalt, onTryAddVolatile) {
  if (value.effect().is(Condition::Yawn)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Purifying Salt")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, PurifyingSalt, onSourceModifyAtk) {
  if (c.event.move->type == Type::Ghost) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Ability, PurifyingSalt, onSourceModifySpA) {
  if (c.event.move->type == Type::Ghost) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- quarkdrive ---
SV_HANDLER(Ability, QuarkDrive, onStart) {
  SV_SINGLE(c, "TerrainChange", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Ability, QuarkDrive, onTerrainChange) {
  const Ref pokemon = t.pokemon;
  if (is_terrain(c, Condition::ElectricTerrain)) {
    add_volatile(c, pokemon, Condition::QuarkDrive);
  } else {
    const EffectState* state = volatile_state(c.b, pokemon, Condition::QuarkDrive);
    if (!(state && state->from_booster)) remove_volatile(c, pokemon, Condition::QuarkDrive);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, QuarkDrive, onEnd) {
  delete_volatile(c, t.pokemon, Condition::QuarkDrive);
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Quark Drive"), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onStart) {
  const Ref pokemon = t.pokemon;
  if (source_effect.is(Item::BoosterEnergy)) {
    c.effect_state->from_booster = true;
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Quark Drive"), part::text("[fromitem]")});
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Quark Drive")});
  }
  c.effect_state->best_stat = get_best_stat(c, pokemon, false, true);
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::tagged("quarkdrive", part::stat(boost_id(c.effect_state->best_stat)))});
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onModifyAtk) {
  if (c.effect_state->best_stat != Stat::Atk || ignoring_ability(c, t.pokemon)) return relay::undefined;
  chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onModifyDef) {
  if (c.effect_state->best_stat != Stat::Def || ignoring_ability(c, t.pokemon)) return relay::undefined;
  chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onModifySpA) {
  if (c.effect_state->best_stat != Stat::Spa || ignoring_ability(c, t.pokemon)) return relay::undefined;
  chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onModifySpD) {
  if (c.effect_state->best_stat != Stat::Spd || ignoring_ability(c, t.pokemon)) return relay::undefined;
  chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onModifySpe) {
  if (c.effect_state->best_stat != Stat::Spe || ignoring_ability(c, t.pokemon)) return relay::undefined;
  chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Condition, QuarkDrive, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Quark Drive")});
  return relay::undefined;
}

// --- queenlymajesty ---
SV_HANDLER(Ability, QueenlyMajesty, onFoeTryMove) {
  // onFoeTryMove(target, source, move): the event's target is the move's
  // user, and its source the Pokémon the move is aimed at.
  const ActiveMove& move = *c.event.move;
  const std::string_view id = id_of(move.id);
  const bool exception = id == "perishsong" || id == "flowershield" || id == "rototiller";
  if (move.target == Target::FoeSide || (move.target == Target::All && !exception)) return relay::undefined;
  const Ref dazzling_holder = holder(c);
  if ((is_ally(source, dazzling_holder) || move.target == Target::All) && move.priority > 0.1) {
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("cant"), part::pokemon(c.b, dazzling_holder), part::text("ability: Queenly Majesty"), part::move(move.id),
            part::of(c.b, t.pokemon)});
    return relay::no;
  }
  return relay::undefined;
}

// --- quickdraw ---
SV_HANDLER(Ability, QuickDraw, onFractionalPriority) {
  // The turn spent recharging is a move `recharge` that Showdown has no data
  // for: its category is undefined, which is not "Status".
  const ActiveMove& move = *c.event.move;
  if ((move.category != Category::Status || move.id == Move::Recharge) && random_chance(c, 3, 10)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Quick Draw")});
    return relay::number(0.1);
  }
  return relay::undefined;
}

// --- quickfeet ---
SV_HANDLER(Ability, QuickFeet, onModifySpe) {
  if (mon(c, t.pokemon).status != Condition::None) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- raindish ---
SV_HANDLER(Ability, RainDish, onWeather) {
  // onWeather(target, source, effect): the effect is the weather.
  const Ref target = t.pokemon;
  if (effective_weather(c, target) != source_effect.condition()) return relay::undefined;
  if (source_effect.is(Condition::Raindance) || source_effect.is(Condition::Primordialsea)) {
    heal(c, double(mon(c, target).base_maxhp) / 16);
  }
  return relay::undefined;
}

// --- rattled ---
SV_HANDLER(Ability, Rattled, onDamagingHit) {
  const Type type = c.event.move->type;
  if (type == Type::Dark || type == Type::Bug || type == Type::Ghost) boost(c, sparse({{SPE, 1}}));
  return relay::undefined;
}
SV_HANDLER(Ability, Rattled, onAfterBoost) {
  if (source_effect.is(Ability::Intimidate) && value.boosts().get(ATK)) boost(c, sparse({{SPE, 1}}));
  return relay::undefined;
}

// --- receiver ---
SV_HANDLER(Ability, Receiver, onAllyFaint) {
  // An ally fainting: singles has none, and the holder's own faint finds it
  // without HP.
  const Ref self = holder(c);
  if (!mon(c, self).hp) return relay::undefined;
  const Ability ability = mon(c, t.pokemon).ability;
  if (has_flag(ability, AbilityFlag::Noreceiver) || ability == Ability::NoAbility) return relay::undefined;
  set_ability(c, self, ability, t.pokemon);
  return relay::undefined;
}

// --- reckless ---
SV_HANDLER(Ability, Reckless, onBasePower) {
  const ActiveMove& move = *c.event.move;
  if (move.recoil || move.has_crash_damage) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- refrigerate ---
SV_HANDLER(Ability, Refrigerate, onModifyType) {
  // onModifyType(move, pokemon). Multi-Attack, Natural Gift and Techno Blast
  // are not moves of Gen 9, and nothing here is a Max Move or a Z-Move.
  ActiveMove& move = *c.event.move;
  const bool no_modify_type = move.id == Move::Judgment || move.id == Move::RevelationDance || move.id == Move::TerrainPulse ||
                              move.id == Move::WeatherBall;
  if (move.type == Type::Normal && !no_modify_type && !(move.id == Move::TeraBlast && mon(c, t.pokemon).terastallized != Type::None)) {
    move.type = Type::Ice;
    move.type_changer_boosted = c.effect;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Refrigerate, onBasePower) {
  if (c.event.move->type_changer_boosted == c.effect) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- regenerator ---
SV_HANDLER(Ability, Regenerator, onSwitchOut) {
  heal_pokemon(c, t.pokemon, double(mon(c, t.pokemon).base_maxhp) / 3);
  return relay::undefined;
}

// --- ripen ---
SV_HANDLER(Ability, Ripen, onTryHeal) {
  if (!source_effect) return relay::undefined;
  // Berry Juice is not an item of Gen 9.
  if (source_effect.is(Item::Leftovers)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Ripen")});
  }
  if (a4_is_berry(source_effect)) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Ability, Ripen, onChangeBoost) {
  if (a4_is_berry(source_effect)) return relay::boosts(a4_doubled(value.boosts()));
  return relay::undefined;
}
SV_HANDLER(Ability, Ripen, onSourceModifyDamage) {
  // onSourceModifyDamage(damage, source, target, move): the holder is the
  // target, which is the event's source.
  Pokemon& target = mon(c, source);
  if (target.ability_state.berry_weaken) {
    target.ability_state.berry_weaken = false;
    chain_modify(c, 0.5);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Ripen, onTryEatItem) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Ripen")});
  return relay::undefined;
}
SV_HANDLER(Ability, Ripen, onEatItem) {
  static constexpr Item WEAKEN_BERRIES[] = {
    Item::BabiriBerry, Item::ChartiBerry, Item::ChilanBerry, Item::ChopleBerry, Item::CobaBerry,   Item::ColburBerry,
    Item::HabanBerry,  Item::KasibBerry,  Item::KebiaBerry,  Item::OccaBerry,   Item::PasshoBerry, Item::PayapaBerry,
    Item::RindoBerry,  Item::RoseliBerry, Item::ShucaBerry,  Item::TangaBerry,  Item::WacanBerry,  Item::YacheBerry,
  };
  const Item item = value.effect().item();
  bool weaken = false;
  for (const Item berry : WEAKEN_BERRIES) weaken |= item == berry;
  mon(c, t.pokemon).ability_state.berry_weaken = weaken;
  return relay::undefined;
}

// --- rivalry ---
SV_HANDLER(Ability, Rivalry, onBasePower) {
  // onBasePower(basePower, attacker, defender, move). A Pokémon with no
  // gender has the empty string for one.
  const Gender attacker = mon(c, t.pokemon).gender, defender = mon(c, source).gender;
  if (attacker != Gender::None && defender != Gender::None) {
    if (attacker == defender) chain_modify(c, 1.25);
    else chain_modify(c, 0.75);
  }
  return relay::undefined;
}

// --- rockhead ---
SV_HANDLER(Ability, RockHead, onDamage) {
  if (source_effect.is(Condition::Recoil)) {
    if (!c.active_move) unported("Rock Head and recoil with no move in use");
    if (c.active_move->id != Move::Struggle) return relay::null;
  }
  return relay::undefined;
}

// --- rockypayload ---
SV_HANDLER(Ability, RockyPayload, onModifyAtk) {
  if (c.event.move->type == Type::Rock) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Ability, RockyPayload, onModifySpA) {
  if (c.event.move->type == Type::Rock) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- roughskin ---
SV_HANDLER(Ability, RoughSkin, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  if (check_move_makes_contact(c, *c.event.move, source, t.pokemon, true)) {
    damage(c, double(mon(c, source).base_maxhp) / 8, source, t.pokemon);
  }
  return relay::undefined;
}

// --- sandforce ---
SV_HANDLER(Ability, SandForce, onBasePower) {
  if (is_weather(c, Condition::Sandstorm)) {
    const Type type = c.event.move->type;
    if (type == Type::Rock || type == Type::Ground || type == Type::Steel) chain_modify(c, 5325, 4096);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, SandForce, onImmunity) {
  if (value.effect().is(Condition::Sandstorm)) return relay::no;
  return relay::undefined;
}

// --- sandrush ---
SV_HANDLER(Ability, SandRush, onModifySpe) {
  if (is_weather(c, Condition::Sandstorm)) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Ability, SandRush, onImmunity) {
  if (value.effect().is(Condition::Sandstorm)) return relay::no;
  return relay::undefined;
}

// --- sandspit ---
SV_HANDLER(Ability, SandSpit, onDamagingHit) {
  set_weather(c, Condition::Sandstorm);
  return relay::undefined;
}

// --- sandstream ---
SV_HANDLER(Ability, SandStream, onStart) {
  set_weather(c, Condition::Sandstorm);
  return relay::undefined;
}

// --- sandveil ---
SV_HANDLER(Ability, SandVeil, onImmunity) {
  if (value.effect().is(Condition::Sandstorm)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Ability, SandVeil, onModifyAccuracy) {
  if (!value.is_number()) return relay::undefined;
  if (is_weather(c, Condition::Sandstorm)) chain_modify(c, 3277, 4096);
  return relay::undefined;
}

// --- sapsipper ---
SV_HANDLER(Ability, SapSipper, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Grass) {
    if (!boost(c, sparse({{ATK, 1}})).truthy()) {
      SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Sap Sipper")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, SapSipper, onAllyTryHitSide) {
  // In singles the side's one Pokémon is the holder: a move of its own, or a
  // foe's, which is no ally.
  const Ref self = holder(c);
  if (source == self || !is_ally(t.pokemon, source)) return relay::undefined;
  if (c.event.move->type == Type::Grass) boost(c, sparse({{ATK, 1}}), self);
  return relay::undefined;
}

// --- schooling ---
// Wishiwashi is not a species of Gen 9, so `pokemon.baseSpecies.baseSpecies
// !== 'Wishiwashi'` is true of every holder.
SV_HANDLER(Ability, Schooling, onStart) { return relay::undefined; }
SV_HANDLER(Ability, Schooling, onResidual) { return relay::undefined; }

// --- scrappy ---
SV_HANDLER(Ability, Scrappy, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (!move.ignore_immunity) move.ignore_immunity_types |= (uint32_t{1} << uint8_t(Type::Fighting)) | (uint32_t{1} << uint8_t(Type::Normal));
  return relay::undefined;
}
SV_HANDLER(Ability, Scrappy, onTryBoost) {
  SparseBoosts b = value.boosts();
  if (source_effect.is(Ability::Intimidate) && b.get(ATK)) {
    b.remove(ATK);
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::text("unboost"), part::text("atk"),
            part::text("[from] ability: Scrappy"), part::of(c.b, t.pokemon)});
    return relay::boosts(b);
  }
  return relay::undefined;
}

// --- screencleaner ---
SV_HANDLER(Ability, ScreenCleaner, onStart) {
  const Ref pokemon = t.pokemon;
  bool activated = false;
  for (const Condition side_condition : {Condition::Reflect, Condition::LightScreen, Condition::AuroraVeil}) {
    // [pokemon.side, ...pokemon.side.foeSidesWithConditions()]
    for (const int side : {int(pokemon.side), int(pokemon.side ^ 1)}) {
      if (side_condition_state(c.b, side, side_condition)) {
        if (!activated) {
          SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Screen Cleaner")});
          activated = true;
        }
        remove_side_condition(c, side, side_condition);
      }
    }
  }
  return relay::undefined;
}

// --- seedsower ---
SV_HANDLER(Ability, SeedSower, onDamagingHit) {
  set_terrain(c, Condition::GrassyTerrain);
  return relay::undefined;
}

// --- serenegrace ---
SV_HANDLER(Ability, SereneGrace, onModifyMove) {
  // A chance is compared with a number under 100, so one past 255 is 255.
  ActiveMove& move = *c.event.move;
  for (int i = 0; i < move.n_secondaries; i++) {
    HitEffect& secondary = move.secondaries[size_t(i)];
    if (secondary.chance) secondary.chance = uint8_t(std::min(255, secondary.chance * 2));
  }
  if (move.self.present && move.self.chance) move.self.chance = uint8_t(std::min(255, move.self.chance * 2));
  return relay::undefined;
}

// --- shadowshield ---
SV_HANDLER(Ability, ShadowShield, onSourceModifyDamage) {
  const Pokemon& target = mon(c, source);
  if (target.hp >= target.maxhp) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- shadowtag ---
SV_HANDLER(Ability, ShadowTag, onFoeTrapPokemon) {
  // pokemon.isAdjacent(holder): in singles, any two that have not fainted.
  const Ref pokemon = t.pokemon;
  if (!has_ability(c, pokemon, Ability::ShadowTag) && !mon(c, pokemon).fainted && !mon(c, holder(c)).fainted) try_trap(c, pokemon, true);
  return relay::undefined;
}
SV_HANDLER(Ability, ShadowTag, onFoeMaybeTrapPokemon) {
  // onFoeMaybeTrapPokemon(pokemon, source). The turn's end also asks this
  // of every ability the foe's species could have, with no state of its own.
  const Ref pokemon = t.pokemon;
  const Ref src = source ? source : holder(c);
  if (!src || mon(c, pokemon).fainted || mon(c, src).fainted) return relay::undefined;
  if (!has_ability(c, pokemon, Ability::ShadowTag)) mon(c, pokemon).maybe_trapped = true;
  return relay::undefined;
}

// --- sharpness ---
SV_HANDLER(Ability, Sharpness, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Slicing)) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- shedskin ---
SV_HANDLER(Ability, ShedSkin, onResidual) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).hp && mon(c, pokemon).status != Condition::None && random_chance(c, 33, 100)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Shed Skin")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}

// --- sheerforce ---
SV_HANDLER(Ability, SheerForce, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.has_secondaries() && !data(move.id).has_sheer_force_boost) {
    move.n_secondaries = 0;
    move.empty_secondaries = false;
    move.self = HitEffect{};
    // Clangorous Soulblaze, whose selfBoost would go too, is a Z-Move.
    move.has_sheer_force = true;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, SheerForce, onBasePower) {
  const ActiveMove& move = *c.event.move;
  if (move.has_sheer_force || data(move.id).has_sheer_force_boost) chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- shellarmor ---
SV_HANDLER(Ability, ShellArmor, onCriticalHit) { return relay::no; }

// --- shielddust ---
SV_HANDLER(Ability, ShieldDust, onModifySecondaries) {
  // secondaries.filter(effect => !!effect.self)
  Ctx::Secondaries& list = *c.secondaries;
  int kept = 0;
  for (int i = 0; i < list.n; i++) {
    if (list.list[size_t(i)].self_boosts) list.list[size_t(kept++)] = list.list[size_t(i)];
  }
  list.n = kept;
  return relay::undefined;
}

// --- shieldsdown ---
inline void a4_shields_down(Ctx& c, Ref pokemon) {
  Pokemon& p = mon(c, pokemon);
  if (p.hp > double(p.maxhp) / 2) {
    if (p.species != Species::MiniorMeteor) forme_change(c, pokemon, Species::MiniorMeteor, c.effect);
  } else {
    if (p.species == Species::MiniorMeteor) forme_change(c, pokemon, p.set.species, c.effect);
  }
}
SV_HANDLER(Ability, ShieldsDown, onStart) {
  const Pokemon& p = mon(c, t.pokemon);
  if (data(p.base_species).base_species != Species::Minior || p.transformed) return relay::undefined;
  a4_shields_down(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Ability, ShieldsDown, onResidual) {
  const Pokemon& p = mon(c, t.pokemon);
  if (data(p.base_species).base_species != Species::Minior || p.transformed || !p.hp) return relay::undefined;
  a4_shields_down(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Ability, ShieldsDown, onSetStatus) {
  const Pokemon& target = mon(c, t.pokemon);
  if (target.species != Species::MiniorMeteor || target.transformed) return relay::undefined;
  if (a4_effect_has_status(c, source_effect)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Shields Down")});
  }
  return relay::no;
}
SV_HANDLER(Ability, ShieldsDown, onTryAddVolatile) {
  const Pokemon& target = mon(c, t.pokemon);
  if (target.species != Species::MiniorMeteor || target.transformed) return relay::undefined;
  if (!value.effect().is(Condition::Yawn)) return relay::undefined;
  SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Shields Down")});
  return relay::null;
}

// --- simple ---
SV_HANDLER(Ability, Simple, onChangeBoost) {
  // No effect of Gen 9 has the id `zpower`.
  return relay::boosts(a4_doubled(value.boosts()));
}

// --- skilllink ---
SV_HANDLER(Ability, SkillLink, onModifyMove) {
  ActiveMove& move = *c.event.move;
  // A move that hits a set number of times has no list, and is left alone.
  if (move.multihit[0] != move.multihit[1]) move.multihit[0] = move.multihit[1];
  if (move.multiaccuracy) move.multiaccuracy = false;
  return relay::undefined;
}

// --- slowstart ---
SV_HANDLER(Ability, SlowStart, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("ability: Slow Start")});
  c.effect_state->counter = 5;
  return relay::undefined;
}
SV_HANDLER(Ability, SlowStart, onResidual) {
  if (mon(c, t.pokemon).active_turns && c.effect_state->counter) {
    c.effect_state->counter--;
    if (!c.effect_state->counter) SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Slow Start")});
  }
  return relay::undefined;
}
SV_HANDLER(Ability, SlowStart, onModifyAtk) {
  if (c.effect_state->counter) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Ability, SlowStart, onModifySpe) {
  if (c.effect_state->counter) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Ability, SlowStart, onEnd) {
  if (mon(c, t.pokemon).being_called_back || !c.effect_state->counter) return relay::undefined;
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Slow Start"), part::text("[silent]")});
  return relay::undefined;
}

// --- slushrush ---
SV_HANDLER(Ability, SlushRush, onModifySpe) {
  if (is_weather(c, {Condition::Hail, Condition::Snowscape})) chain_modify(c, 2);
  return relay::undefined;
}

// --- sniper ---
SV_HANDLER(Ability, Sniper, onModifyDamage) {
  // onModifyDamage(damage, source, target, move): the target is the event's source.
  if (c.event.move->hit_data_of(source).crit) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- snowcloak ---
SV_HANDLER(Ability, SnowCloak, onImmunity) {
  if (value.effect().is(Condition::Hail)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Ability, SnowCloak, onModifyAccuracy) {
  if (!value.is_number()) return relay::undefined;
  if (is_weather(c, {Condition::Hail, Condition::Snowscape})) chain_modify(c, 3277, 4096);
  return relay::undefined;
}

// --- snowwarning ---
SV_HANDLER(Ability, SnowWarning, onStart) {
  set_weather(c, Condition::Snowscape);
  return relay::undefined;
}

// --- solarpower ---
SV_HANDLER(Ability, SolarPower, onModifySpA) {
  const Condition weather = effective_weather(c, t.pokemon);
  if (weather == Condition::Sunnyday || weather == Condition::Desolateland) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Ability, SolarPower, onWeather) {
  const Ref target = t.pokemon;
  if (effective_weather(c, target) != source_effect.condition()) return relay::undefined;
  if (source_effect.is(Condition::Sunnyday) || source_effect.is(Condition::Desolateland)) {
    damage(c, double(mon(c, target).base_maxhp) / 8, target, target);
  }
  return relay::undefined;
}

// --- solidrock ---
SV_HANDLER(Ability, SolidRock, onSourceModifyDamage) {
  if (c.event.move->hit_data_of(source).type_mod > 0) chain_modify(c, 0.75);
  return relay::undefined;
}

// --- soulheart ---
SV_HANDLER(Ability, SoulHeart, onAnyFaint) {
  boost(c, sparse({{SPA, 1}}), holder(c));
  return relay::undefined;
}

// --- soundproof ---
SV_HANDLER(Ability, Soundproof, onTryHit) {
  if (t.pokemon != source && c.event.move->has_flag(MoveFlag::Sound)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Soundproof")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Soundproof, onAllyTryHitSide) {
  if (c.event.move->has_flag(MoveFlag::Sound)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, holder(c)), part::text("[from] ability: Soundproof")});
  }
  return relay::undefined;
}

// --- speedboost ---
SV_HANDLER(Ability, SpeedBoost, onResidual) {
  if (mon(c, t.pokemon).active_turns) boost(c, sparse({{SPE, 1}}));
  return relay::undefined;
}

// --- stakeout ---
SV_HANDLER(Ability, Stakeout, onModifyAtk) {
  // onModifyAtk(atk, attacker, defender). Showdown reads the defender
  // whether or not there is one.
  if (!source) unported("Stakeout asked of an Attack with no defender");
  if (!mon(c, source).active_turns) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Ability, Stakeout, onModifySpA) {
  if (!source) unported("Stakeout asked of a Special Attack with no defender");
  if (!mon(c, source).active_turns) chain_modify(c, 2);
  return relay::undefined;
}

// --- stall ---
SV_HANDLER(Ability, Stall, onFractionalPriority) { return relay::number(-0.1); }

// --- stalwart ---
SV_HANDLER(Ability, Stalwart, onModifyMove) {
  c.event.move->tracks_target = c.event.move->target != Target::Scripted;
  return relay::undefined;
}

// --- stamina ---
SV_HANDLER(Ability, Stamina, onDamagingHit) {
  boost(c, sparse({{DEF, 1}}));
  return relay::undefined;
}

// --- stancechange ---
// Aegislash is not a species of Gen 9, so `attacker.species.baseSpecies !==
// 'Aegislash'` is true of every holder.
SV_HANDLER(Ability, StanceChange, onModifyMove) { return relay::undefined; }

// --- static ---
SV_HANDLER(Ability, Static, onDamagingHit) {
  if (check_move_makes_contact(c, *c.event.move, source, t.pokemon)) {
    if (random_chance(c, 3, 10)) try_set_status(c, source, Condition::Par, t.pokemon);
  }
  return relay::undefined;
}

// --- steadfast ---
SV_HANDLER(Ability, Steadfast, onFlinch) {
  boost(c, sparse({{SPE, 1}}));
  return relay::undefined;
}

// --- steamengine ---
SV_HANDLER(Ability, SteamEngine, onDamagingHit) {
  const Type type = c.event.move->type;
  if (type == Type::Water || type == Type::Fire) boost(c, sparse({{SPE, 6}}));
  return relay::undefined;
}

// --- steelworker ---
SV_HANDLER(Ability, Steelworker, onModifyAtk) {
  if (c.event.move->type == Type::Steel) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Ability, Steelworker, onModifySpA) {
  if (c.event.move->type == Type::Steel) chain_modify(c, 1.5);
  return relay::undefined;
}

} // namespace sv
