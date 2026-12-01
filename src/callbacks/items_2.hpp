// Handlers of the items (data/items.ts), from `griseouscore` to `pixieplate`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// What several items of this batch share, written once.
namespace items_2 {

// onBasePower(basePower, user, target, move) of an item that strengthens
// moves of one type: `if (move.type === type) return this.chainModify([4915, 4096])`.
inline Relay type_boost(Ctx& c, Type type) {
  if (c.event.move && c.event.move->type == type) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
// onBasePower of an item of one legendary species (by its number) and two types.
inline Relay species_boost(Ctx& c, Ref user, int num, Type first, Type second) {
  const ActiveMove& move = *c.event.move;
  if (data(mon(c, user).base_species).num == num && (move.type == first || move.type == second)) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
// onTakeItem(item, pokemon, source) of an item its species cannot lose:
// `source?.baseSpecies.num === num || pokemon.baseSpecies.num === num`.
inline Relay species_keeps(Ctx& c, Ref pokemon, Ref source, int num) {
  if ((source && data(mon(c, source).base_species).num == num) || data(mon(c, pokemon).base_species).num == num) return relay::no;
  return relay::yes;
}
// The onUpdate of a berry eaten at a quarter of its holder's HP, or at half
// with Gluttony.
inline bool pinch(Ctx& c, Ref pokemon) {
  const Pokemon& p = mon(c, pokemon);
  return p.hp <= double(p.maxhp) / 4 ||
         (p.hp <= double(p.maxhp) / 2 && has_ability(c, pokemon, Ability::Gluttony) && p.ability_state.gluttony);
}
// onSourceModifyDamage(damage, source, target, move) of a berry that halves
// one super-effective hit of a type. The event's target is the attacker and
// its source the defender, which holds the berry.
inline Relay resist_berry(Ctx& c, Ref target, Type type) {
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
// The onTryEatItem of a berry that heals: `if (!this.runEvent('TryHeal',
// pokemon, null, this.effect, amount)) return false`.
inline Relay try_heal(Ctx& c, Ref pokemon, double amount) {
  if (!SV_EVENT(c, "TryHeal", on(pokemon), {}, c.effect, relay::number(amount)).truthy()) return relay::no;
  return relay::undefined;
}
// The onEat of a berry that heals a third and confuses a nature that dislikes
// its taste.
inline Relay heal_third(Ctx& c, Ref pokemon, Stat disliked) {
  heal(c, double(mon(c, pokemon).base_maxhp) / 3);
  if (data(mon(c, pokemon).set.nature).minus == disliked) add_volatile(c, pokemon, Condition::Confusion);
  return relay::undefined;
}

} // namespace items_2

// --- griseouscore ---
SV_HANDLER(Item, GriseousCore, onBasePower) { return items_2::species_boost(c, t.pokemon, 487, Type::Ghost, Type::Dragon); }
SV_HANDLER(Item, GriseousCore, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 487); }

// --- griseousorb ---
SV_HANDLER(Item, GriseousOrb, onBasePower) { return items_2::species_boost(c, t.pokemon, 487, Type::Ghost, Type::Dragon); }

// --- habanberry ---
SV_HANDLER(Item, HabanBerry, onSourceModifyDamage) { return items_2::resist_berry(c, source, Type::Dragon); }
SV_HANDLER(Item, HabanBerry, onEat) { return relay::undefined; }

// --- hardstone ---
SV_HANDLER(Item, HardStone, onBasePower) { return items_2::type_boost(c, Type::Rock); }

// --- hearthflamemask ---
SV_HANDLER(Item, HearthflameMask, onBasePower) {
  // user.baseSpecies.name.startsWith('Ogerpon-Hearthflame')
  const Species base = mon(c, t.pokemon).base_species;
  if (base == Species::OgerponHearthflame || base == Species::OgerponHearthflameTera) chain_modify(c, 4915, 4096);
  return relay::undefined;
}
SV_HANDLER(Item, HearthflameMask, onTakeItem) {
  // onTakeItem(item, source): Showdown's `source` is the event's target.
  if (data(mon(c, t.pokemon).base_species).base_species == Species::Ogerpon) return relay::no;
  return relay::yes;
}

// --- hondewberry ---
SV_HANDLER(Item, HondewBerry, onEat) { return relay::no; }

// --- iapapaberry ---
SV_HANDLER(Item, IapapaBerry, onUpdate) {
  if (items_2::pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, IapapaBerry, onTryEatItem) { return items_2::try_heal(c, t.pokemon, double(mon(c, t.pokemon).base_maxhp) / 3); }
SV_HANDLER(Item, IapapaBerry, onEat) { return items_2::heal_third(c, t.pokemon, Stat::Def); }

// --- icicleplate ---
SV_HANDLER(Item, IciclePlate, onPlate) { return relay::type(Type::Ice); }
SV_HANDLER(Item, IciclePlate, onBasePower) { return items_2::type_boost(c, Type::Ice); }
SV_HANDLER(Item, IciclePlate, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 493); }

// --- insectplate ---
SV_HANDLER(Item, InsectPlate, onPlate) { return relay::type(Type::Bug); }
SV_HANDLER(Item, InsectPlate, onBasePower) { return items_2::type_boost(c, Type::Bug); }
SV_HANDLER(Item, InsectPlate, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 493); }

// --- ironball ---
SV_HANDLER(Item, IronBall, onEffectiveness) {
  // onEffectiveness(typeMod, target, type, move)
  const Ref target = t.pokemon;
  if (!target) return relay::undefined;
  if (has_volatile(c.b, target, Condition::Ingrain) || has_volatile(c.b, target, Condition::SmackDown) ||
      pseudo_weather_state(c.b, effect(Condition::Gravity))) {
    return relay::undefined;
  }
  if (c.event.move->type == Type::Ground && has_type(c, target, Type::Flying)) return relay::number(0);
  return relay::undefined;
}
SV_HANDLER(Item, IronBall, onModifySpe) {
  chain_modify(c, 0.5);
  return relay::undefined;
}

// --- ironplate ---
SV_HANDLER(Item, IronPlate, onPlate) { return relay::type(Type::Steel); }
SV_HANDLER(Item, IronPlate, onBasePower) { return items_2::type_boost(c, Type::Steel); }
SV_HANDLER(Item, IronPlate, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 493); }

// --- jabocaberry ---
SV_HANDLER(Item, JabocaBerry, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (c.event.move->category == Category::Physical && mon(c, source).hp && mon(c, source).is_active &&
      !has_ability(c, source, Ability::MagicGuard)) {
    if (eat_item(c, target)) {
      damage(c, double(mon(c, source).base_maxhp) / (has_ability(c, target, Ability::Ripen) ? 4 : 8), source, target);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, JabocaBerry, onEat) { return relay::undefined; }

// --- kasibberry ---
SV_HANDLER(Item, KasibBerry, onSourceModifyDamage) { return items_2::resist_berry(c, source, Type::Ghost); }
SV_HANDLER(Item, KasibBerry, onEat) { return relay::undefined; }

// --- kebiaberry ---
SV_HANDLER(Item, KebiaBerry, onSourceModifyDamage) { return items_2::resist_berry(c, source, Type::Poison); }
SV_HANDLER(Item, KebiaBerry, onEat) { return relay::undefined; }

// --- keeberry ---
SV_HANDLER(Item, KeeBerry, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const ActiveMove& move = *c.event.move;
  if (move.category == Category::Physical) {
    if (move.id == Move::Present && move.hit.heal) return relay::undefined;
    eat_item(c, t.pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Item, KeeBerry, onEat) {
  boost(c, sparse({{DEF, 1}}));
  return relay::undefined;
}

// --- kelpsyberry ---
SV_HANDLER(Item, KelpsyBerry, onEat) { return relay::no; }

// --- kingsrock ---
SV_HANDLER(Item, KingsRock, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.category != Category::Status) {
    for (int i = 0; i < move.n_secondaries; i++) {
      if (move.secondaries[size_t(i)].volatile_status == Condition::Flinch) return relay::undefined;
    }
    if (move.n_secondaries == MAX_SECONDARIES) unported("a move with more secondaries than there is room for");
    HitEffect flinch;
    flinch.present = true;
    flinch.chance = 10;
    flinch.volatile_status = Condition::Flinch;
    flinch.kings_rock = true;
    move.secondaries[move.n_secondaries++] = flinch;
  }
  return relay::undefined;
}

// --- laggingtail ---
SV_HANDLER(Item, LaggingTail, onFractionalPriority) { return relay::number(-0.1); }

// --- lansatberry ---
SV_HANDLER(Item, LansatBerry, onUpdate) {
  if (items_2::pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, LansatBerry, onEat) {
  add_volatile(c, t.pokemon, Condition::FocusEnergy);
  return relay::undefined;
}

// --- leftovers ---
SV_HANDLER(Item, Leftovers, onResidual) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}

// --- leppaberry ---
SV_HANDLER(Item, LeppaBerry, onUpdate) {
  const Pokemon& p = mon(c, t.pokemon);
  if (!p.hp) return relay::undefined;
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].pp == 0) {
      eat_item(c, t.pokemon);
      break;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, LeppaBerry, onEat) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  // The first move with no PP, or else the first that is short of its most.
  MoveSlot* slot = nullptr;
  for (int i = 0; i < p.moves && !slot; i++) {
    if (p.move_slots[size_t(i)].pp == 0) slot = &p.move_slots[size_t(i)];
  }
  for (int i = 0; i < p.moves && !slot; i++) {
    if (p.move_slots[size_t(i)].pp < p.move_slots[size_t(i)].maxpp) slot = &p.move_slots[size_t(i)];
  }
  if (!slot) return relay::undefined;
  const int added_pp = has_ability(c, pokemon, Ability::Ripen) ? 20 : 10;
  slot->pp = uint8_t(std::min<int>(slot->pp + added_pp, slot->maxpp));
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("item: Leppa Berry"), part::move(slot->id), part::text("[consumed]")});
  return relay::undefined;
}

// --- liechiberry ---
SV_HANDLER(Item, LiechiBerry, onUpdate) {
  if (items_2::pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, LiechiBerry, onEat) {
  boost(c, sparse({{ATK, 1}}));
  return relay::undefined;
}

// --- lifeorb ---
SV_HANDLER(Item, LifeOrb, onModifyDamage) {
  chain_modify(c, 5324, 4096);
  return relay::undefined;
}
SV_HANDLER(Item, LifeOrb, onAfterMoveSecondarySelf) {
  // onAfterMoveSecondarySelf(source, target, move): the event's target is the
  // user. A Future Sight landing passes the item itself as the move, which
  // has no category.
  const Ref user = t.pokemon;
  const Ref target = source;
  const bool status_move = c.event.move && c.event.move->category == Category::Status;
  if (user && user != target && source_effect && !status_move && !mon(c, user).force_switch_flag) {
    damage(c, double(mon(c, user).base_maxhp) / 10, user, user, effect(Item::LifeOrb));
  }
  return relay::undefined;
}

// --- lightball ---
SV_HANDLER(Item, LightBall, onModifyAtk) {
  if (data(mon(c, t.pokemon).base_species).base_species == Species::Pikachu) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Item, LightBall, onModifySpA) {
  if (data(mon(c, t.pokemon).base_species).base_species == Species::Pikachu) chain_modify(c, 2);
  return relay::undefined;
}

// --- loadeddice ---
SV_HANDLER(Item, LoadedDice, onModifyMove) {
  c.event.move->multiaccuracy = false;
  return relay::undefined;
}

// --- lumberry ---
SV_HANDLER(Item, LumBerry, onAfterSetStatus) {
  eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, LumBerry, onUpdate) {
  if (mon(c, t.pokemon).status != Condition::None || has_volatile(c.b, t.pokemon, Condition::Confusion)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, LumBerry, onEat) {
  cure_status(c, t.pokemon);
  remove_volatile(c, t.pokemon, Condition::Confusion);
  return relay::undefined;
}

// --- luminousmoss ---
SV_HANDLER(Item, LuminousMoss, onDamagingHit) {
  if (c.event.move->type == Type::Water) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- lustrousglobe ---
SV_HANDLER(Item, LustrousGlobe, onBasePower) { return items_2::species_boost(c, t.pokemon, 484, Type::Water, Type::Dragon); }
SV_HANDLER(Item, LustrousGlobe, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 484); }

// --- lustrousorb ---
SV_HANDLER(Item, LustrousOrb, onBasePower) { return items_2::species_boost(c, t.pokemon, 484, Type::Water, Type::Dragon); }

// --- magnet ---
SV_HANDLER(Item, Magnet, onBasePower) { return items_2::type_boost(c, Type::Electric); }

// --- magoberry ---
SV_HANDLER(Item, MagoBerry, onUpdate) {
  if (items_2::pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, MagoBerry, onTryEatItem) { return items_2::try_heal(c, t.pokemon, double(mon(c, t.pokemon).base_maxhp) / 3); }
SV_HANDLER(Item, MagoBerry, onEat) { return items_2::heal_third(c, t.pokemon, Stat::Spe); }

// --- marangaberry ---
SV_HANDLER(Item, MarangaBerry, onAfterMoveSecondary) {
  if (c.event.move->category == Category::Special) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, MarangaBerry, onEat) {
  boost(c, sparse({{SPD, 1}}));
  return relay::undefined;
}

// --- meadowplate ---
SV_HANDLER(Item, MeadowPlate, onPlate) { return relay::type(Type::Grass); }
SV_HANDLER(Item, MeadowPlate, onBasePower) { return items_2::type_boost(c, Type::Grass); }
SV_HANDLER(Item, MeadowPlate, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 493); }

// --- mentalherb ---
namespace items_2 {
inline constexpr Condition MENTAL[] = {Condition::Attract, Condition::Taunt, Condition::Encore,
                                       Condition::Torment, Condition::Disable, Condition::HealBlock};
// What Mental Herb does once it is used or has hit: every condition of the
// list goes, and Attract's end is written when Attract was the first found.
inline void mental_herb(Ctx& c, Ref pokemon, bool attract_first) {
  for (const Condition second : MENTAL) {
    remove_volatile(c, pokemon, second);
    if (attract_first && second == Condition::Attract) {
      SV_ADD(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text("move: Attract"), part::text("[from] item: Mental Herb")});
    }
  }
}
} // namespace items_2
SV_HANDLER(Item, MentalHerb, flingEffect) {
  // fling.effect(pokemon): Fling's onHit, so the event's target, which it hit.
  const Ref pokemon = t.pokemon;
  for (const Condition first : items_2::MENTAL) {
    if (has_volatile(c.b, pokemon, first)) {
      items_2::mental_herb(c, pokemon, first == Condition::Attract);
      return relay::undefined;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, MentalHerb, onUpdate) {
  const Ref pokemon = t.pokemon;
  for (const Condition first : items_2::MENTAL) {
    if (has_volatile(c.b, pokemon, first)) {
      if (!use_item(c, pokemon)) return relay::undefined;
      items_2::mental_herb(c, pokemon, first == Condition::Attract);
      return relay::undefined;
    }
  }
  return relay::undefined;
}

// --- metalcoat ---
SV_HANDLER(Item, MetalCoat, onBasePower) { return items_2::type_boost(c, Type::Steel); }

// --- metronome ---
SV_HANDLER(Item, Metronome, onStart) {
  add_volatile(c, t.pokemon, Condition::Metronome);
  return relay::undefined;
}
SV_HANDLER(Condition, Metronome, onStart) {
  c.effect_state->last_move = Move::None;
  c.effect_state->num_consecutive = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, Metronome, onTryMove) {
  // onTryMove(pokemon, target, move)
  const Ref pokemon = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (!has_item(c, pokemon, Item::Metronome)) {
    remove_volatile(c, pokemon, Condition::Metronome);
    return relay::undefined;
  }
  if (move.calls_move) return relay::undefined;
  EffectState& state = *c.effect_state;
  if (state.last_move == move.id && mon(c, pokemon).move_last_turn_result == MoveResult::True) {
    state.num_consecutive++;
  } else if (has_volatile(c.b, pokemon, Condition::Twoturnmove)) {
    if (state.last_move != move.id) state.num_consecutive = 1;
    else state.num_consecutive++;
  } else {
    state.num_consecutive = 0;
  }
  state.last_move = move.id;
  return relay::undefined;
}
SV_HANDLER(Condition, Metronome, onModifyDamage) {
  static constexpr int DMG_MOD[] = {4096, 4915, 5734, 6553, 7372, 8192};
  const int num_consecutive = c.effect_state->num_consecutive > 5 ? 5 : c.effect_state->num_consecutive;
  chain_modify(c, DMG_MOD[num_consecutive], 4096);
  return relay::undefined;
}

// --- micleberry ---
SV_HANDLER(Item, MicleBerry, onResidual) {
  if (items_2::pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, MicleBerry, onEat) {
  add_volatile(c, t.pokemon, Condition::MicleBerry);
  return relay::undefined;
}
SV_HANDLER(Condition, MicleBerry, onSourceAccuracy) {
  // onSourceAccuracy(accuracy, target, source, move): the source is the user.
  if (c.event.move->ohko == Ohko::None) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, source), part::text("Micle Berry")});
    remove_volatile(c, source, Condition::MicleBerry);
    if (value.is_number()) chain_modify(c, 4915, 4096);
  }
  return relay::undefined;
}

// --- mindplate ---
SV_HANDLER(Item, MindPlate, onPlate) { return relay::type(Type::Psychic); }
SV_HANDLER(Item, MindPlate, onBasePower) { return items_2::type_boost(c, Type::Psychic); }
SV_HANDLER(Item, MindPlate, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 493); }

// --- miracleseed ---
SV_HANDLER(Item, MiracleSeed, onBasePower) { return items_2::type_boost(c, Type::Grass); }

// --- mirrorherb ---
namespace items_2 {
// `if (!this.effectState.ready) return; this.effectState.target.useItem();`
inline Relay mirror_herb(Ctx& c) {
  if (!c.effect_state->ready) return relay::undefined;
  use_item(c, holder(c));
  return relay::undefined;
}
} // namespace items_2
SV_HANDLER(Item, MirrorHerb, onFoeAfterBoost) {
  // onFoeAfterBoost(boost, target, source, effect)
  if (source_effect.is(Ability::Opportunist) || source_effect.is(Item::MirrorHerb)) return relay::undefined;
  const SparseBoosts boost = value.boosts();
  SparseBoosts& boost_plus = c.effect_state->boosts;
  for (int k = 0; k < boost.n; k++) {
    const int i = boost.order[size_t(k)];
    if (boost.get(i) > 0) {
      boost_plus.set(i, boost_plus.get(i) + boost.get(i));
      c.effect_state->ready = true;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Item, MirrorHerb, onAnySwitchIn) { return items_2::mirror_herb(c); }
// Gen 9 has no Mega Evolution: nothing runs this.
SV_HANDLER(Item, MirrorHerb, onAnyAfterMega) { return items_2::mirror_herb(c); }
SV_HANDLER(Item, MirrorHerb, onAnyAfterTerastallization) { return items_2::mirror_herb(c); }
SV_HANDLER(Item, MirrorHerb, onAnyAfterMove) { return items_2::mirror_herb(c); }
SV_HANDLER(Item, MirrorHerb, onResidual) { return items_2::mirror_herb(c); }
SV_HANDLER(Item, MirrorHerb, onUse) {
  boost(c, c.effect_state->boosts, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, MirrorHerb, onEnd) {
  c.effect_state->boosts = SparseBoosts{};
  c.effect_state->ready = false;
  return relay::undefined;
}

// --- mistyseed ---
SV_HANDLER(Item, MistySeed, onStart) {
  if (!ignoring_item(c, t.pokemon) && is_terrain(c, Condition::MistyTerrain)) use_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, MistySeed, onTerrainChange) {
  if (is_terrain(c, Condition::MistyTerrain)) use_item(c, t.pokemon);
  return relay::undefined;
}

// --- muscleband ---
SV_HANDLER(Item, MuscleBand, onBasePower) {
  if (c.event.move->category == Category::Physical) chain_modify(c, 4505, 4096);
  return relay::undefined;
}

// --- mysticwater ---
SV_HANDLER(Item, MysticWater, onBasePower) { return items_2::type_boost(c, Type::Water); }

// --- nevermeltice ---
SV_HANDLER(Item, NeverMeltIce, onBasePower) { return items_2::type_boost(c, Type::Ice); }

// --- normalgem ---
SV_HANDLER(Item, NormalGem, onSourceTryPrimaryHit) {
  // onSourceTryPrimaryHit(target, source, move): the source is the user.
  const Ref target = t.pokemon;
  if (!c.event.move) unported("a hit that is no move's, on the holder of a gem");
  const ActiveMove& move = *c.event.move;
  if (target == source || move.category == Category::Status || move.has_flag(MoveFlag::Pledgecombo)) return relay::undefined;
  if (move.type == Type::Normal && use_item(c, source)) add_volatile(c, source, Condition::Gem);
  return relay::undefined;
}

// --- occaberry ---
SV_HANDLER(Item, OccaBerry, onSourceModifyDamage) { return items_2::resist_berry(c, source, Type::Fire); }
SV_HANDLER(Item, OccaBerry, onEat) { return relay::undefined; }

// --- oranberry ---
SV_HANDLER(Item, OranBerry, onUpdate) {
  if (mon(c, t.pokemon).hp <= double(mon(c, t.pokemon).maxhp) / 2) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, OranBerry, onTryEatItem) { return items_2::try_heal(c, t.pokemon, 10); }
SV_HANDLER(Item, OranBerry, onEat) {
  heal(c, 10);
  return relay::undefined;
}

// --- passhoberry ---
SV_HANDLER(Item, PasshoBerry, onSourceModifyDamage) { return items_2::resist_berry(c, source, Type::Water); }
SV_HANDLER(Item, PasshoBerry, onEat) { return relay::undefined; }

// --- payapaberry ---
SV_HANDLER(Item, PayapaBerry, onSourceModifyDamage) { return items_2::resist_berry(c, source, Type::Psychic); }
SV_HANDLER(Item, PayapaBerry, onEat) { return relay::undefined; }

// --- pechaberry ---
SV_HANDLER(Item, PechaBerry, onUpdate) {
  const Condition status = mon(c, t.pokemon).status;
  if (status == Condition::Psn || status == Condition::Tox) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, PechaBerry, onEat) {
  const Condition status = mon(c, t.pokemon).status;
  if (status == Condition::Psn || status == Condition::Tox) cure_status(c, t.pokemon);
  return relay::undefined;
}

// --- persimberry ---
SV_HANDLER(Item, PersimBerry, onUpdate) {
  if (has_volatile(c.b, t.pokemon, Condition::Confusion)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, PersimBerry, onEat) {
  remove_volatile(c, t.pokemon, Condition::Confusion);
  return relay::undefined;
}

// --- petayaberry ---
SV_HANDLER(Item, PetayaBerry, onUpdate) {
  if (items_2::pinch(c, t.pokemon)) eat_item(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Item, PetayaBerry, onEat) {
  boost(c, sparse({{SPA, 1}}));
  return relay::undefined;
}

// --- pixieplate ---
SV_HANDLER(Item, PixiePlate, onPlate) { return relay::type(Type::Fairy); }
SV_HANDLER(Item, PixiePlate, onBasePower) { return items_2::type_boost(c, Type::Fairy); }
SV_HANDLER(Item, PixiePlate, onTakeItem) { return items_2::species_keeps(c, t.pokemon, source, 493); }

} // namespace sv
