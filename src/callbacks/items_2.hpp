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
      add(c, {part::text("-enditem"), part::pokemon(c.b, target), part::name(c.effect), part::text("[weaken]")});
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

} // namespace sv
