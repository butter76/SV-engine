// Handlers of the items (data/items.ts), from `abilityshield` to `grepaberry`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// What many of these items share, each written once.

// `pokemon.hp <= pokemon.maxhp / 4 || (pokemon.hp <= pokemon.maxhp / 2 &&
// pokemon.hasAbility('gluttony') && pokemon.abilityState.gluttony)`: when a
// berry eaten in a pinch is eaten.
inline bool in_a_pinch(Ctx& c, Ref pokemon) {
  const Pokemon& p = mon(c, pokemon);
  return p.hp <= double(p.maxhp) / 4 ||
         (p.hp <= double(p.maxhp) / 2 && has_ability(c, pokemon, Ability::Gluttony) && p.ability_state.gluttony);
}
// onBasePower(basePower, user, target, move) of an item that strengthens the
// moves of one type: `if (move?.type === type) return this.chainModify([4915, 4096])`.
inline Relay type_boost(Ctx& c, Type type) {
  if (c.event.move && c.event.move->type == type) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
// onTakeItem(item, pokemon, source) of something only one species uses:
// neither it nor the one taking it may be that species.
inline Relay take_from_species(Ctx& c, Ref pokemon, Ref source, int num) {
  if ((source && data(mon(c, source).base_species).num == num) || data(mon(c, pokemon).base_species).num == num) return relay::no;
  return relay::yes;
}
// onSourceModifyDamage(damage, source, target, move) of a berry that halves
// one hit of a type: the holder is the event's source, the one being hit.
inline Relay resist_berry(Ctx& c, Ref target, Type type, bool super_effective_only) {
  ActiveMove& move = *c.event.move;
  if (move.type != type) return relay::undefined;
  if (super_effective_only && !(move.hit_data_of(target).type_mod > 0)) return relay::undefined;
  const bool hit_sub = has_volatile(c.b, target, Condition::Substitute) && !move.has_flag(MoveFlag::Bypasssub) && !move.infiltrates;
  if (hit_sub) return relay::undefined;
  if (eat_item(c, target)) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, target), part::name(c.effect), part::text("[weaken]")});
    chain_modify(c, 0.5);
  }
  return relay::undefined;
}
// A Choice item's onStart and onModifyMove.
inline Relay choice_start(Ctx& c, Ref pokemon) {
  remove_volatile(c, pokemon, Condition::Choicelock);
  return relay::undefined;
}
inline Relay choice_modify_move(Ctx& c, Ref pokemon) {
  add_volatile(c, pokemon, Condition::Choicelock);
  return relay::undefined;
}
// A seed's onStart and onTerrainChange.
inline Relay seed_start(Ctx& c, Ref pokemon, Condition terrain) {
  if (!ignoring_item(c, pokemon) && is_terrain(c, terrain)) use_item(c, pokemon);
  return relay::undefined;
}
inline Relay seed_terrain_change(Ctx& c, Ref pokemon, Condition terrain) {
  if (is_terrain(c, terrain)) use_item(c, pokemon);
  return relay::undefined;
}
// `pokemon.switchFlag === true` of some active Pokémon: a switch flagged by
// no move.
inline bool some_switch_flag_is_true(Ctx& c) {
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Pokemon& p = mon(c, actives[size_t(i)]);
    if (p.switch_flag && p.switch_flag_move == Move::None) return true;
  }
  return false;
}

// --- abilityshield ---
SV_HANDLER(Item, AbilityShield, onSetAbility) {
  // onSetAbility(ability, target, source, effect)
  if (source_effect.is_ability() && !source_effect.is(Ability::Trace)) {
    SV_ADD(c, {part::text("-ability"), source ? part::pokemon(c.b, source) : part::text(""), part::name(source_effect)});
  }
  SV_ADD(c, {part::text("-block"), part::pokemon(c.b, t.pokemon), part::text("item: Ability Shield")});
  return relay::null;
}

// --- absorbbulb ---
SV_HANDLER(Item, AbsorbBulb, onDamagingHit) {
  if (c.event.move->type == Type::Water) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- adamantcrystal, adamantorb ---
SV_HANDLER(Item, AdamantCrystal, onBasePower) {
  // onBasePower(basePower, user, target, move)
  const ActiveMove& move = *c.event.move;
  if (data(mon(c, t.pokemon).base_species).num == 483 && (move.type == Type::Steel || move.type == Type::Dragon)) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
SV_HANDLER(Item, AdamantCrystal, onTakeItem) { return take_from_species(c, t.pokemon, source, 483); }
SV_HANDLER(Item, AdamantOrb, onBasePower) {
  const ActiveMove& move = *c.event.move;
  if (data(mon(c, t.pokemon).base_species).num == 483 && (move.type == Type::Steel || move.type == Type::Dragon)) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- adrenalineorb ---
SV_HANDLER(Item, AdrenalineOrb, onAfterBoost) {
  // onAfterBoost(boost, target, source, effect)
  const SparseBoosts boost_ = value.boosts();
  if (mon(c, t.pokemon).boosts.spe == 6 || (boost_.has(ATK) && boost_.get(ATK) == 0)) return relay::undefined;
  if (source_effect.is(Ability::Intimidate)) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- aguavberry ---
SV_HANDLER(Item, AguavBerry, onUpdate) {
  if (in_a_pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, AguavBerry, onTryEatItem) {
  // onTryEatItem(item, pokemon)
  if (!SV_EVENT(c, "TryHeal", on(t.pokemon), {}, c.effect, relay::number(double(mon(c, t.pokemon).base_maxhp) / 3)).truthy()) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Item, AguavBerry, onEat) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 3);
  if (data(mon(c, t.pokemon).set.nature).minus == Stat::Spd) add_volatile(c, t.pokemon, Condition::Confusion);
  return relay::undefined;
}

// --- airballoon ---
SV_HANDLER(Item, AirBalloon, onStart) {
  if (!ignoring_item(c, t.pokemon) && !pseudo_weather_state(c.b, effect(Condition::Gravity))) {
    SV_ADD(c, {part::text("-item"), part::pokemon(c.b, t.pokemon), part::text("Air Balloon")});
  }
  return relay::undefined;
}
// The balloon pops: it is gone without having been used.
inline void pop_air_balloon(Ctx& c, Ref target) {
  SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, target), part::text("Air Balloon")});
  Pokemon& p = mon(c, target);
  p.item = Item::None;
  held_written(c);
  clear_effect_state(p.item_state);
  SV_EVENT(c, "AfterUseItem", on(target), {}, {}, relay::effect(effect(Item::AirBalloon)));
}
SV_HANDLER(Item, AirBalloon, onDamagingHit) {
  pop_air_balloon(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, AirBalloon, onAfterSubDamage) {
  // onAfterSubDamage(damage, target, source, effect)
  if (source_effect.is_move()) pop_air_balloon(c, t.pokemon);
  return relay::undefined;
}

// --- apicotberry ---
SV_HANDLER(Item, ApicotBerry, onUpdate) {
  if (in_a_pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, ApicotBerry, onEat) {
  boost(c, sparse({{SPD, 1}}));
  return relay::undefined;
}

// --- aspearberry ---
SV_HANDLER(Item, AspearBerry, onUpdate) {
  if (mon(c, t.pokemon).status == Condition::Frz) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, AspearBerry, onEat) {
  if (mon(c, t.pokemon).status == Condition::Frz) cure_status(c, t.pokemon);
  return relay::undefined;
}

// --- assaultvest ---
SV_HANDLER(Item, AssaultVest, onModifySpD) {
  chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Item, AssaultVest, onDisableMove) {
  const Pokemon& p = mon(c, t.pokemon);
  for (int i = 0; i < p.moves; i++) {
    const Move id = p.move_slots[size_t(i)].id;
    // `move.id !== 'mefirst'`: Me First is not a move of Gen 9, and is no status move.
    if (data(id).category == Category::Status) disable_move(c, t.pokemon, id);
  }
  return relay::undefined;
}

// --- babiriberry ---
SV_HANDLER(Item, BabiriBerry, onSourceModifyDamage) { return resist_berry(c, source, Type::Steel, true); }
SV_HANDLER(Item, BabiriBerry, onEat) { return relay::undefined; }

// --- bigroot ---
SV_HANDLER(Item, BigRoot, onTryHeal) {
  // onTryHeal(damage, target, source, effect)
  const std::string_view id = source_effect ? id_of(source_effect) : std::string_view();
  for (const std::string_view heals : {"drain", "leechseed", "ingrain", "aquaring", "strengthsap"}) {
    if (id == heals) {
      chain_modify(c, 5324, 4096);
      break;
    }
  }
  return relay::undefined;
}

// --- blackbelt, blackglasses ---
SV_HANDLER(Item, BlackBelt, onBasePower) { return type_boost(c, Type::Fighting); }
SV_HANDLER(Item, BlackGlasses, onBasePower) { return type_boost(c, Type::Dark); }

// --- blacksludge ---
SV_HANDLER(Item, BlackSludge, onResidual) {
  if (has_type(c, t.pokemon, Type::Poison)) heal(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  else damage(c, double(mon(c, t.pokemon).base_maxhp) / 8);
  return relay::undefined;
}

// --- boosterenergy ---
SV_HANDLER(Item, BoosterEnergy, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (!c.effect_state->started || mon(c, pokemon).transformed) return relay::undefined;
  if (has_ability(c, pokemon, Ability::Protosynthesis) && !is_weather(c, Condition::Sunnyday) && use_item(c, pokemon)) {
    add_volatile(c, pokemon, Condition::Protosynthesis);
  }
  if (has_ability(c, pokemon, Ability::QuarkDrive) && !is_terrain(c, Condition::ElectricTerrain) && use_item(c, pokemon)) {
    add_volatile(c, pokemon, Condition::QuarkDrive);
  }
  return relay::undefined;
}
SV_HANDLER(Item, BoosterEnergy, onStart) {
  c.effect_state->started = true;
  // this.effect.onUpdate.call(this, pokemon)
  h_Item_BoosterEnergy_onUpdate(c, value, t, source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Item, BoosterEnergy, onTakeItem) {
  // onTakeItem(item, source): the Pokémon holding it.
  if (data(mon(c, t.pokemon).base_species).paradox) return relay::no;
  return relay::yes;
}

// --- brightpowder ---
SV_HANDLER(Item, BrightPowder, onModifyAccuracy) {
  if (!value.is_number()) return relay::undefined;
  chain_modify(c, 3686, 4096);
  return relay::undefined;
}

// --- cellbattery ---
SV_HANDLER(Item, CellBattery, onDamagingHit) {
  if (c.event.move->type == Type::Electric) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- charcoal ---
SV_HANDLER(Item, Charcoal, onBasePower) { return type_boost(c, Type::Fire); }

// --- chartiberry ---
SV_HANDLER(Item, ChartiBerry, onSourceModifyDamage) { return resist_berry(c, source, Type::Rock, true); }
SV_HANDLER(Item, ChartiBerry, onEat) { return relay::undefined; }

// --- cheriberry ---
SV_HANDLER(Item, CheriBerry, onUpdate) {
  if (mon(c, t.pokemon).status == Condition::Par) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, CheriBerry, onEat) {
  if (mon(c, t.pokemon).status == Condition::Par) cure_status(c, t.pokemon);
  return relay::undefined;
}

// --- chestoberry ---
SV_HANDLER(Item, ChestoBerry, onUpdate) {
  if (mon(c, t.pokemon).status == Condition::Slp) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, ChestoBerry, onEat) {
  if (mon(c, t.pokemon).status == Condition::Slp) cure_status(c, t.pokemon);
  return relay::undefined;
}

// --- chilanberry: any Normal hit, super effective or not ---
SV_HANDLER(Item, ChilanBerry, onSourceModifyDamage) { return resist_berry(c, source, Type::Normal, false); }
SV_HANDLER(Item, ChilanBerry, onEat) { return relay::undefined; }

// --- choiceband, choicescarf, choicespecs ---
SV_HANDLER(Item, ChoiceBand, onStart) { return choice_start(c, t.pokemon); }
SV_HANDLER(Item, ChoiceBand, onModifyMove) { return choice_modify_move(c, t.pokemon); }
SV_HANDLER(Item, ChoiceBand, onModifyAtk) {
  if (has_volatile(c.b, t.pokemon, Condition::Dynamax)) return relay::undefined;
  chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Item, ChoiceScarf, onStart) { return choice_start(c, t.pokemon); }
SV_HANDLER(Item, ChoiceScarf, onModifyMove) { return choice_modify_move(c, t.pokemon); }
SV_HANDLER(Item, ChoiceScarf, onModifySpe) {
  if (has_volatile(c.b, t.pokemon, Condition::Dynamax)) return relay::undefined;
  chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Item, ChoiceSpecs, onStart) { return choice_start(c, t.pokemon); }
SV_HANDLER(Item, ChoiceSpecs, onModifyMove) { return choice_modify_move(c, t.pokemon); }
SV_HANDLER(Item, ChoiceSpecs, onModifySpA) {
  if (has_volatile(c.b, t.pokemon, Condition::Dynamax)) return relay::undefined;
  chain_modify(c, 1.5);
  return relay::undefined;
}

// --- chopleberry ---
SV_HANDLER(Item, ChopleBerry, onSourceModifyDamage) { return resist_berry(c, source, Type::Fighting, true); }
SV_HANDLER(Item, ChopleBerry, onEat) { return relay::undefined; }

// --- clearamulet ---
SV_HANDLER(Item, ClearAmulet, onTryBoost) {
  // onTryBoost(boost, target, source, effect)
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  bool show_msg = false;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (b.has(stat) && b.get(stat) < 0) {
      b.remove(stat);
      show_msg = true;
    }
  }
  // `effect.secondaries`: only a move has any.
  const bool secondaries = c.event.move ? c.event.move->has_secondaries() : source_effect.is_move() && data(source_effect.move()).n_secondaries > 0;
  if (show_msg && !secondaries && !(source_effect && id_of(source_effect) == "octolock")) {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("[from] item: Clear Amulet"), part::of(c.b, target)});
  }
  return relay::boosts(b);
}

// --- cobaberry, colburberry ---
SV_HANDLER(Item, CobaBerry, onSourceModifyDamage) { return resist_berry(c, source, Type::Flying, true); }
SV_HANDLER(Item, CobaBerry, onEat) { return relay::undefined; }
SV_HANDLER(Item, ColburBerry, onSourceModifyDamage) { return resist_berry(c, source, Type::Dark, true); }
SV_HANDLER(Item, ColburBerry, onEat) { return relay::undefined; }

// --- cornerstonemask ---
SV_HANDLER(Item, CornerstoneMask, onBasePower) {
  // user.baseSpecies.name.startsWith('Ogerpon-Cornerstone')
  const Species base = mon(c, t.pokemon).base_species;
  if (base == Species::OgerponCornerstone || base == Species::OgerponCornerstoneTera) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
SV_HANDLER(Item, CornerstoneMask, onTakeItem) {
  // onTakeItem(item, source): the Pokémon holding it.
  if (data(mon(c, t.pokemon).base_species).base_species == Species::Ogerpon) return relay::no;
  return relay::yes;
}

// --- covertcloak ---
SV_HANDLER(Item, CovertCloak, onModifySecondaries) {
  // secondaries.filter(effect => !!effect.self): a secondary's `self` is its
  // boosts.
  Ctx::Secondaries& list = *c.secondaries;
  int kept = 0;
  for (int i = 0; i < list.n; i++) {
    if (list.list[size_t(i)].self_boosts) list.list[size_t(kept++)] = list.list[size_t(i)];
  }
  list.n = kept;
  return relay::undefined;
}

// --- custapberry ---
SV_HANDLER(Item, CustapBerry, onFractionalPriority) {
  // onFractionalPriority(priority, pokemon, target, move)
  const Ref pokemon = t.pokemon;
  if (c.event.move->category == Category::Status && has_ability(c, pokemon, Ability::MyceliumMight)) return relay::undefined;
  if (value.number <= 0 && in_a_pinch(c, pokemon)) {
    if (eat_item(c, pokemon)) {
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("item: Custap Berry"), part::text("[consumed]")});
      return relay::number(0.1);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, CustapBerry, onEat) { return relay::undefined; }

// --- destinyknot ---
SV_HANDLER(Item, DestinyKnot, onAttract) {
  // onAttract(target, source)
  if (!source || source == t.pokemon) return relay::undefined;
  if (!has_volatile(c.b, source, Condition::Attract)) add_volatile(c, source, Condition::Attract, t.pokemon);
  return relay::undefined;
}

// --- dracoplate ---
SV_HANDLER(Item, DracoPlate, onPlate) { return relay::type(Type::Dragon); }
SV_HANDLER(Item, DracoPlate, onBasePower) { return type_boost(c, Type::Dragon); }
SV_HANDLER(Item, DracoPlate, onTakeItem) { return take_from_species(c, t.pokemon, source, 493); }

// --- dragonfang ---
SV_HANDLER(Item, DragonFang, onBasePower) { return type_boost(c, Type::Dragon); }

// --- dreadplate ---
SV_HANDLER(Item, DreadPlate, onPlate) { return relay::type(Type::Dark); }
SV_HANDLER(Item, DreadPlate, onBasePower) { return type_boost(c, Type::Dark); }
SV_HANDLER(Item, DreadPlate, onTakeItem) { return take_from_species(c, t.pokemon, source, 493); }

// --- earthplate ---
SV_HANDLER(Item, EarthPlate, onPlate) { return relay::type(Type::Ground); }
SV_HANDLER(Item, EarthPlate, onBasePower) { return type_boost(c, Type::Ground); }
SV_HANDLER(Item, EarthPlate, onTakeItem) { return take_from_species(c, t.pokemon, source, 493); }

// --- ejectbutton ---
SV_HANDLER(Item, EjectButton, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const Ref target = t.pokemon;
  const ActiveMove* move = c.event.move;
  Pokemon& p = mon(c, target);
  if (source && source != target && p.hp && move && move->category != Category::Status && !move->has_flag(MoveFlag::Futuremove)) {
    // target.isSkyDropped(): Sky Drop is not in Gen 9.
    if (!can_switch(c.b, target.side) || p.force_switch_flag || p.being_called_back) return relay::undefined;
    if (has_volatile(c.b, target, Condition::Commanding) || has_volatile(c.b, target, Condition::Commanded)) return relay::undefined;
    if (some_switch_flag_is_true(c)) return relay::undefined;
    p.switch_flag = true;
    p.switch_flag_move = Move::None;
    if (use_item(c, target)) {
      mon(c, source).switch_flag = false;
      mon(c, source).switch_flag_move = Move::None;
    } else {
      p.switch_flag = false;
    }
  }
  return relay::undefined;
}

// --- ejectpack ---
SV_HANDLER(Item, EjectPack, onAfterBoost) {
  // onAfterBoost(boost, pokemon)
  if (c.effect_state->eject || (c.active_move && c.active_move->id == Move::PartingShot)) return relay::undefined;
  const SparseBoosts boost_ = value.boosts();
  for (int i = 0; i < boost_.n; i++) {
    if (boost_.get(boost_.order[size_t(i)]) < 0) {
      c.effect_state->eject = true;
      break;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, EjectPack, onAnySwitchIn) {
  if (!c.effect_state->eject) return relay::undefined;
  use_item(c, holder(c));
  c.effect_state->eject = false;
  return relay::undefined;
}
// Nothing Mega Evolves in Gen 9, so nothing runs this one.
SV_SAME_HANDLER(Item, EjectPack, onAnyAfterMega, Item, EjectPack, onAnySwitchIn)
SV_SAME_HANDLER(Item, EjectPack, onAnyAfterMove, Item, EjectPack, onAnySwitchIn)
SV_SAME_HANDLER(Item, EjectPack, onResidual, Item, EjectPack, onAnySwitchIn)
SV_HANDLER(Item, EjectPack, onUseItem) {
  // onUseItem(item, pokemon)
  const Ref pokemon = t.pokemon;
  if (!can_switch(c.b, pokemon.side)) return relay::no;
  if (has_volatile(c.b, pokemon, Condition::Commanding) || has_volatile(c.b, pokemon, Condition::Commanded)) return relay::no;
  if (some_switch_flag_is_true(c)) return relay::no;
  return relay::yes;
}
SV_HANDLER(Item, EjectPack, onUse) {
  mon(c, t.pokemon).switch_flag = true;
  mon(c, t.pokemon).switch_flag_move = Move::None;
  return relay::undefined;
}
SV_HANDLER(Item, EjectPack, onEnd) {
  c.effect_state->eject = false;
  return relay::undefined;
}

// --- electricseed ---
SV_HANDLER(Item, ElectricSeed, onStart) { return seed_start(c, t.pokemon, Condition::ElectricTerrain); }
SV_HANDLER(Item, ElectricSeed, onTerrainChange) { return seed_terrain_change(c, t.pokemon, Condition::ElectricTerrain); }

// --- enigmaberry ---
SV_HANDLER(Item, EnigmaBerry, onHit) {
  // onHit(target, source, move)
  const Ref target = t.pokemon;
  if (c.event.move && c.event.move->hit_data_of(target).type_mod > 0) {
    if (eat_item(c, target)) heal(c, double(mon(c, target).base_maxhp) / 4);
  }
  return relay::undefined;
}
SV_HANDLER(Item, EnigmaBerry, onTryEatItem) {
  if (!SV_EVENT(c, "TryHeal", on(t.pokemon), {}, c.effect, relay::number(double(mon(c, t.pokemon).base_maxhp) / 4)).truthy()) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Item, EnigmaBerry, onEat) { return relay::undefined; }

// --- eviolite ---
SV_HANDLER(Item, Eviolite, onModifyDef) {
  if (data(mon(c, t.pokemon).base_species).nfe) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Item, Eviolite, onModifySpD) {
  if (data(mon(c, t.pokemon).base_species).nfe) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- expertbelt ---
SV_HANDLER(Item, ExpertBelt, onModifyDamage) {
  // onModifyDamage(damage, source, target, move): the event's source is the one hit.
  if (c.event.move && c.event.move->hit_data_of(source).type_mod > 0) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- fairyfeather ---
SV_HANDLER(Item, FairyFeather, onBasePower) { return type_boost(c, Type::Fairy); }

// --- figyberry ---
SV_HANDLER(Item, FigyBerry, onUpdate) {
  if (in_a_pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, FigyBerry, onTryEatItem) {
  if (!SV_EVENT(c, "TryHeal", on(t.pokemon), {}, c.effect, relay::number(double(mon(c, t.pokemon).base_maxhp) / 3)).truthy()) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Item, FigyBerry, onEat) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 3);
  if (data(mon(c, t.pokemon).set.nature).minus == Stat::Atk) add_volatile(c, t.pokemon, Condition::Confusion);
  return relay::undefined;
}

// --- fistplate ---
SV_HANDLER(Item, FistPlate, onPlate) { return relay::type(Type::Fighting); }
SV_HANDLER(Item, FistPlate, onBasePower) { return type_boost(c, Type::Fighting); }
SV_HANDLER(Item, FistPlate, onTakeItem) { return take_from_species(c, t.pokemon, source, 493); }

// --- flameorb ---
SV_HANDLER(Item, FlameOrb, onResidual) {
  try_set_status(c, t.pokemon, Condition::Brn, t.pokemon);
  return relay::undefined;
}

// --- flameplate ---
SV_HANDLER(Item, FlamePlate, onPlate) { return relay::type(Type::Fire); }
SV_HANDLER(Item, FlamePlate, onBasePower) { return type_boost(c, Type::Fire); }
SV_HANDLER(Item, FlamePlate, onTakeItem) { return take_from_species(c, t.pokemon, source, 493); }

// --- floatstone ---
SV_HANDLER(Item, FloatStone, onModifyWeight) { return relay::number(trunc(value.number / 2)); }

// --- focusband ---
SV_HANDLER(Item, FocusBand, onDamage) {
  // onDamage(damage, target, source, effect). The chance is drawn first,
  // whatever the damage.
  const Pokemon& p = mon(c, t.pokemon);
  if (random_chance(c, 1, 10) && value.number >= p.hp && source_effect.is_move()) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("item: Focus Band")});
    return relay::number(p.hp - 1);
  }
  return relay::undefined;
}

// --- focussash ---
SV_HANDLER(Item, FocusSash, onDamage) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.hp == p.maxhp && value.number >= p.hp && source_effect.is_move()) {
    if (use_item(c, t.pokemon)) return relay::number(p.hp - 1);
  }
  return relay::undefined;
}

// --- ganlonberry ---
SV_HANDLER(Item, GanlonBerry, onUpdate) {
  if (in_a_pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, GanlonBerry, onEat) {
  boost(c, sparse({{DEF, 1}}));
  return relay::undefined;
}

// --- grassyseed ---
SV_HANDLER(Item, GrassySeed, onStart) { return seed_start(c, t.pokemon, Condition::GrassyTerrain); }
SV_HANDLER(Item, GrassySeed, onTerrainChange) { return seed_terrain_change(c, t.pokemon, Condition::GrassyTerrain); }

// --- grepaberry: `onEat: false` ---
SV_HANDLER(Item, GrepaBerry, onEat) { return relay::no; }

} // namespace sv
