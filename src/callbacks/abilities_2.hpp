// Handlers of the abilities (data/abilities.ts), from `fairyaura` to `lightningrod`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect.secondaries` of an event's effect: a move's list, which is null
// when it has none; nothing else has one.
inline bool a2_has_secondaries(Ctx& c, Effect e) {
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move->has_secondaries();
  return data(e.move()).n_secondaries > 0;
}
// `effect.status` of an event's effect: the status a move gives.
inline bool a2_has_status(Ctx& c, Effect e) {
  // Synchronize passes a status on from an object made up with one.
  if (c.event.made_up_status != Condition::None) return true;
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move->hit.status != Condition::None;
  return data(e.move()).hit.status != Condition::None;
}
// `for (i in boost) if (boost[i] < 0) delete boost[i]`: whether any went.
inline bool a2_drop_negative(SparseBoosts& b) {
  bool dropped = false;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (b.has(stat) && b.get(stat) < 0) {
      b.remove(stat);
      dropped = true;
    }
  }
  return dropped;
}
inline bool a2_sunny(Ctx& c, Ref pokemon) {
  const Condition weather = effective_weather(c, pokemon);
  return weather == Condition::Sunnyday || weather == Condition::Desolateland;
}

// --- fairyaura ---
SV_HANDLER(Ability, FairyAura, onStart) {
  if (suppressing_ability(c, t.pokemon)) return relay::undefined;
  SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Fairy Aura")});
  return relay::undefined;
}
SV_HANDLER(Ability, FairyAura, onAnyBasePower) {
  // onAnyBasePower(basePower, source, target, move): the event's target is the user.
  const Ref user = t.pokemon, target = source;
  ActiveMove& move = *c.event.move;
  if (target == user || move.category == Category::Status || move.type != Type::Fairy) return relay::undefined;
  if (!(move.aura_booster && has_ability(c, move.aura_booster, Ability::FairyAura))) move.aura_booster = holder(c);
  if (move.aura_booster != holder(c)) return relay::undefined;
  chain_modify(c, move.has_aura_break ? 3072 : 5448, 4096);
  return relay::undefined;
}

// --- filter ---
SV_HANDLER(Ability, Filter, onSourceModifyDamage) {
  // onSourceModifyDamage(damage, source, target, move): the target is the event's source.
  if (c.event.move->hit_data_of(source).type_mod > 0) chain_modify(c, 0.75);
  return relay::undefined;
}

// --- flamebody ---
SV_HANDLER(Ability, FlameBody, onDamagingHit) {
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target)) {
    if (random_chance(c, 3, 10)) try_set_status(c, source, Condition::Brn, target);
  }
  return relay::undefined;
}

// --- flareboost ---
SV_HANDLER(Ability, FlareBoost, onBasePower) {
  if (mon(c, t.pokemon).status == Condition::Brn && c.event.move->category == Category::Special) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- flashfire ---
SV_HANDLER(Ability, FlashFire, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (target != source && move.type == Type::Fire) {
    move.accuracy = 0; // true
    if (!add_volatile(c, target, Condition::FlashFire).truthy()) {
      SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Flash Fire")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, FlashFire, onEnd) {
  remove_volatile(c, t.pokemon, Condition::FlashFire);
  return relay::undefined;
}
SV_HANDLER(Condition, FlashFire, onStart) {
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("ability: Flash Fire")});
  return relay::undefined;
}
SV_HANDLER(Condition, FlashFire, onModifyAtk) {
  // onModifyAtk(atk, attacker, defender, move). Asked with no move (getStat),
  // Showdown reads the type of nothing.
  if (!c.event.move) unported("Flash Fire asked for a stat with no move in use");
  if (c.event.move->type == Type::Fire && has_ability(c, t.pokemon, Ability::FlashFire)) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Condition, FlashFire, onModifySpA) {
  if (!c.event.move) unported("Flash Fire asked for a stat with no move in use");
  if (c.event.move->type == Type::Fire && has_ability(c, t.pokemon, Ability::FlashFire)) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Condition, FlashFire, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("ability: Flash Fire"), part::text("[silent]")});
  return relay::undefined;
}

// --- flowergift: Cherrim's, which Gen 9 does not have ---
SV_HANDLER(Ability, FlowerGift, onStart) {
  SV_SINGLE(c, "WeatherChange", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Ability, FlowerGift, onWeatherChange) {
  // `pokemon.baseSpecies.baseSpecies !== 'Cherrim'`: always, with no Cherrim
  // in the tables.
  return relay::undefined;
}
SV_HANDLER(Ability, FlowerGift, onAllyModifyAtk) {
  // `this.effectState.target.baseSpecies.baseSpecies !== 'Cherrim'`: always.
  return relay::undefined;
}
SV_HANDLER(Ability, FlowerGift, onAllyModifySpD) { return relay::undefined; }

// --- flowerveil ---
SV_HANDLER(Ability, FlowerVeil, onAllyTryBoost) {
  const Ref target = t.pokemon;
  if ((source && target == source) || !has_type(c, target, Type::Grass)) return relay::undefined;
  SparseBoosts b = value.boosts();
  const bool show_msg = a2_drop_negative(b);
  if (show_msg && !a2_has_secondaries(c, source_effect)) {
    SV_ADD(c, {part::text("-block"), part::pokemon(c.b, target), part::text("ability: Flower Veil"), part::of(c.b, holder(c))});
  }
  return relay::boosts(b);
}
SV_HANDLER(Ability, FlowerVeil, onAllySetStatus) {
  const Ref target = t.pokemon;
  // `effect &&` is always so: for want of an effect setStatus gives the event
  // the effect in progress, which is an object even when it has no id (a
  // secondary's onHit: Dire Claw, Tri Attack).
  if (has_type(c, target, Type::Grass) && source && target != source && id_of(source_effect) != "yawn") {
    // `effect.name === 'Synchronize'` is never so: Synchronize passes its
    // status on from an object made up with an id and no name (Safeguard asks
    // for the id, and does write its line).
    if (source_effect.is_move() && !a2_has_secondaries(c, source_effect)) {
      SV_ADD(c, {part::text("-block"), part::pokemon(c.b, target), part::text("ability: Flower Veil"), part::of(c.b, holder(c))});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, FlowerVeil, onAllyTryAddVolatile) {
  const Ref target = t.pokemon;
  if (has_type(c, target, Type::Grass) && value.effect().is(Condition::Yawn)) {
    SV_ADD(c, {part::text("-block"), part::pokemon(c.b, target), part::text("ability: Flower Veil"), part::of(c.b, holder(c))});
    return relay::null;
  }
  return relay::undefined;
}

// --- fluffy ---
SV_HANDLER(Ability, Fluffy, onSourceModifyDamage) {
  const ActiveMove& move = *c.event.move;
  double mod = 1;
  if (move.type == Type::Fire) mod *= 2;
  if (move.has_flag(MoveFlag::Contact)) mod /= 2;
  chain_modify(c, mod);
  return relay::undefined;
}

// --- forecast: Castform's, which Gen 9 does not have ---
SV_HANDLER(Ability, Forecast, onStart) {
  SV_SINGLE(c, "WeatherChange", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Ability, Forecast, onWeatherChange) {
  // `pokemon.baseSpecies.baseSpecies !== 'Castform'`: always, with no
  // Castform in the tables.
  return relay::undefined;
}

// --- forewarn ---
SV_HANDLER(Ability, Forewarn, onStart) {
  const Ref pokemon = t.pokemon;
  std::array<Move, MOVE_SLOTS> warn_moves{};
  uint32_t n = 0;
  int warn_bp = 1;
  // pokemon.foes(): the one foe, if it has HP.
  const Ref target = ally_with_hp(c.b, pokemon.side ^ 1);
  if (target) {
    const Pokemon& foe = mon(c, target);
    for (int i = 0; i < foe.moves; i++) {
      const Move id = foe.move_slots[size_t(i)].id;
      const MoveData& move = data(id);
      int bp = move.base_power;
      if (move.ohko != Ohko::None) bp = 150;
      if (id == Move::Counter || id == Move::MetalBurst || id == Move::MirrorCoat) bp = 120;
      if (bp == 1) bp = 80;
      if (!bp && move.category != Category::Status) bp = 80;
      if (bp > warn_bp) {
        warn_moves[0] = id, n = 1;
        warn_bp = bp;
      } else if (bp == warn_bp) {
        warn_moves[n++] = id;
      }
    }
  }
  if (!n) return relay::undefined;
  const Move warned = warn_moves[random(c, n)];
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Forewarn"), part::move(warned), part::of(c.b, target)});
  return relay::undefined;
}

// --- friendguard ---
SV_HANDLER(Ability, FriendGuard, onAnyModifyDamage) {
  // onAnyModifyDamage(damage, source, target, move): an ally of the holder
  // that is not the holder, which singles never has.
  const Ref target = source;
  if (target != holder(c) && is_ally(target, holder(c))) chain_modify(c, 0.75);
  return relay::undefined;
}

// --- frisk ---
SV_HANDLER(Ability, Frisk, onStart) {
  const Ref pokemon = t.pokemon;
  if (const Ref target = ally_with_hp(c.b, pokemon.side ^ 1); target && mon(c, target).item != Item::None) {
    SV_ADD(c, {part::text("-item"), part::pokemon(c.b, target), part::item(mon(c, target).item), part::text("[from] ability: Frisk"),
            part::of(c.b, pokemon)});
  }
  return relay::undefined;
}

// --- fullmetalbody ---
SV_HANDLER(Ability, FullMetalBody, onTryBoost) {
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  const bool show_msg = a2_drop_negative(b);
  if (show_msg && !a2_has_secondaries(c, source_effect) && id_of(source_effect) != "octolock") {
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("[from] ability: Full Metal Body"),
            part::of(c.b, target)});
  }
  return relay::boosts(b);
}

// --- furcoat ---
SV_HANDLER(Ability, FurCoat, onModifyDef) {
  chain_modify(c, 2);
  return relay::undefined;
}

// --- galewings ---
SV_HANDLER(Ability, GaleWings, onModifyPriority) {
  const Pokemon& p = mon(c, t.pokemon);
  if (c.event.move && c.event.move->type == Type::Flying && p.hp == p.maxhp) return relay::number(value.number + 1);
  return relay::undefined;
}

// --- galvanize ---
SV_HANDLER(Ability, Galvanize, onModifyType) {
  // onModifyType(move, pokemon). Max and Z moves are not in Gen 9.
  ActiveMove& move = *c.event.move;
  const std::string_view id = id_of(move.id);
  const bool no_modify_type = id == "judgment" || id == "multiattack" || id == "naturalgift" || id == "revelationdance" ||
                              id == "technoblast" || id == "terrainpulse" || id == "weatherball";
  if (move.type == Type::Normal && !no_modify_type && !(move.id == Move::TeraBlast && mon(c, t.pokemon).terastallized != Type::None)) {
    move.type = Type::Electric;
    move.type_changer_boosted = c.effect;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Galvanize, onBasePower) {
  if (c.event.move->type_changer_boosted == c.effect) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- gluttony ---
SV_HANDLER(Ability, Gluttony, onStart) {
  mon(c, t.pokemon).ability_state.gluttony = true;
  return relay::undefined;
}
SV_HANDLER(Ability, Gluttony, onDamage) {
  // onDamage(item, pokemon): the damage, and the Pokémon that takes it.
  mon(c, t.pokemon).ability_state.gluttony = true;
  return relay::undefined;
}

// --- goodasgold ---
SV_HANDLER(Ability, GoodAsGold, onTryHit) {
  const Ref target = t.pokemon;
  if (c.event.move->category == Category::Status && target != source) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Good as Gold")});
    return relay::null;
  }
  return relay::undefined;
}

// --- gooey ---
SV_HANDLER(Ability, Gooey, onDamagingHit) {
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target, true)) {
    SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, target), part::text("Gooey")});
    boost(c, sparse({{SPE, -1}}), source, target, {}, true);
  }
  return relay::undefined;
}

// --- gorillatactics ---
SV_HANDLER(Ability, GorillaTactics, onStart) {
  mon(c, t.pokemon).ability_state.choice_lock = Move::None;
  return relay::undefined;
}
SV_HANDLER(Ability, GorillaTactics, onBeforeMove) {
  const Ref pokemon = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (move.id == Move::Struggle) return relay::undefined;
  const Move lock = mon(c, pokemon).ability_state.choice_lock;
  if (lock != Move::None && lock != move.id) {
    // Fails unless ability is being ignored (these events will not run), no PP lost.
    SV_ADD_MOVE(c, {part::text("move"), part::pokemon(c.b, pokemon), part::move(move.id)});
    attr_last_move(c, "[still]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, GorillaTactics, onModifyMove) {
  Pokemon& p = mon(c, t.pokemon);
  const ActiveMove& move = *c.event.move;
  if (p.ability_state.choice_lock != Move::None || move.id == Move::Struggle) return relay::undefined;
  p.ability_state.choice_lock = move.id;
  return relay::undefined;
}
SV_HANDLER(Ability, GorillaTactics, onModifyAtk) {
  if (has_volatile(c.b, t.pokemon, Condition::Dynamax)) return relay::undefined;
  chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Ability, GorillaTactics, onDisableMove) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.ability_state.choice_lock == Move::None) return relay::undefined;
  if (has_volatile(c.b, pokemon, Condition::Dynamax)) return relay::undefined;
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].id != p.ability_state.choice_lock) {
      disable_move(c, pokemon, p.move_slots[size_t(i)].id, false, c.effect_state->source_effect);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Ability, GorillaTactics, onEnd) {
  mon(c, t.pokemon).ability_state.choice_lock = Move::None;
  return relay::undefined;
}

// --- grasspelt ---
SV_HANDLER(Ability, GrassPelt, onModifyDef) {
  if (is_terrain(c, Condition::GrassyTerrain)) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- grassysurge ---
SV_HANDLER(Ability, GrassySurge, onStart) {
  set_terrain(c, Condition::GrassyTerrain);
  return relay::undefined;
}

// --- grimneigh ---
SV_HANDLER(Ability, GrimNeigh, onSourceAfterFaint) {
  // onSourceAfterFaint(length, target, source, effect)
  if (source_effect.is_move()) boost(c, sparse({{SPA, int(value.number)}}), source);
  return relay::undefined;
}

// --- guarddog ---
SV_HANDLER(Ability, GuardDog, onDragOut) {
  SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Guard Dog")});
  return relay::null;
}
SV_HANDLER(Ability, GuardDog, onTryBoost) {
  const Ref target = t.pokemon;
  SparseBoosts b = value.boosts();
  if (source_effect.is(Ability::Intimidate) && b.get(ATK)) {
    b.remove(ATK);
    boost(c, sparse({{ATK, 1}}), target, target, {}, false, true);
    return relay::boosts(b);
  }
  return relay::undefined;
}

// --- gulpmissile ---
SV_HANDLER(Ability, GulpMissile, onDamagingHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (!mon(c, source).hp || !mon(c, source).is_active || is_semi_invulnerable(c, target)) return relay::undefined;
  const Species species = mon(c, target).species;
  if (species == Species::CramorantGulping || species == Species::CramorantGorging) {
    damage(c, double(mon(c, source).base_maxhp) / 4, source, target);
    if (mon(c, target).species == Species::CramorantGulping) {
      boost(c, sparse({{DEF, -1}}), source, target, {}, true);
    } else {
      try_set_status(c, source, Condition::Par, target, move);
    }
    forme_change(c, target, Species::Cramorant, effect(move.id));
  }
  return relay::undefined;
}
SV_HANDLER(Ability, GulpMissile, onSourceTryPrimaryHit) {
  // onSourceTryPrimaryHit(target, source, effect)
  if (source_effect.is(Move::Surf) && has_ability(c, source, Ability::GulpMissile) && mon(c, source).species == Species::Cramorant) {
    const Pokemon& p = mon(c, source);
    const Species forme = p.hp <= double(p.maxhp) / 2 ? Species::CramorantGorging : Species::CramorantGulping;
    forme_change(c, source, forme, source_effect);
  }
  return relay::undefined;
}

// --- guts ---
SV_HANDLER(Ability, Guts, onModifyAtk) {
  if (mon(c, t.pokemon).status != Condition::None) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- hadronengine ---
SV_HANDLER(Ability, HadronEngine, onStart) {
  if (!set_terrain(c, Condition::ElectricTerrain) && is_terrain(c, Condition::ElectricTerrain)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Hadron Engine")});
  }
  return relay::undefined;
}
SV_HANDLER(Ability, HadronEngine, onModifySpA) {
  if (is_terrain(c, Condition::ElectricTerrain)) chain_modify(c, 5461, 4096);
  return relay::undefined;
}

// --- harvest ---
SV_HANDLER(Ability, Harvest, onResidual) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (is_weather(c, {Condition::Sunnyday, Condition::Desolateland}) || random_chance(c, 1, 2)) {
    if (p.hp && p.item == Item::None && data(p.last_item).is_berry) {
      set_item(c, pokemon, p.last_item);
      p.last_item = Item::None;
      SV_ADD(c, {part::text("-item"), part::pokemon(c.b, pokemon), part::item(p.item), part::text("[from] ability: Harvest")});
    }
  }
  return relay::undefined;
}

// --- healer ---
SV_HANDLER(Ability, Healer, onResidual) {
  // pokemon.adjacentAllies(): none in singles.
  return relay::undefined;
}

// --- heatproof ---
SV_HANDLER(Ability, Heatproof, onSourceModifyAtk) {
  if (!c.event.move) unported("Heatproof asked for a stat with no move in use");
  if (c.event.move->type == Type::Fire) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Ability, Heatproof, onSourceModifySpA) {
  if (!c.event.move) unported("Heatproof asked for a stat with no move in use");
  if (c.event.move->type == Type::Fire) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Ability, Heatproof, onDamage) {
  if (source_effect.is(Condition::Brn)) return relay::number(value.number / 2);
  return relay::undefined;
}

// --- heavymetal ---
SV_HANDLER(Ability, HeavyMetal, onModifyWeight) { return relay::number(value.number * 2); }

// --- hospitality ---
SV_HANDLER(Ability, Hospitality, onStart) {
  // pokemon.adjacentAllies(): none in singles.
  return relay::undefined;
}

// --- hugepower ---
SV_HANDLER(Ability, HugePower, onModifyAtk) {
  chain_modify(c, 2);
  return relay::undefined;
}

// --- hungerswitch ---
SV_HANDLER(Ability, HungerSwitch, onResidual) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  if (data(p.species).base_species != Species::Morpeko || p.terastallized != Type::None) return relay::undefined;
  const Species target_forme = p.species == Species::Morpeko ? Species::MorpekoHangry : Species::Morpeko;
  forme_change(c, pokemon, target_forme, c.effect);
  return relay::undefined;
}

// --- hustle ---
SV_HANDLER(Ability, Hustle, onModifyAtk) {
  // This should be applied directly to the stat as opposed to chaining with the others.
  return relay::number(modify(value.number, 1.5));
}
SV_HANDLER(Ability, Hustle, onSourceModifyAccuracy) {
  if (c.event.move->category == Category::Physical && value.is_number()) chain_modify(c, 3277, 4096);
  return relay::undefined;
}

// --- hydration ---
SV_HANDLER(Ability, Hydration, onResidual) {
  const Ref pokemon = t.pokemon;
  const Condition weather = effective_weather(c, pokemon);
  if (mon(c, pokemon).status != Condition::None && (weather == Condition::Raindance || weather == Condition::Primordialsea)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Hydration")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}

// --- hypercutter ---
SV_HANDLER(Ability, HyperCutter, onTryBoost) {
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  if (b.get(ATK) < 0) {
    b.remove(ATK);
    if (!a2_has_secondaries(c, source_effect)) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("atk"),
              part::text("[from] ability: Hyper Cutter"), part::of(c.b, target)});
    }
    return relay::boosts(b);
  }
  return relay::undefined;
}

// --- icebody ---
SV_HANDLER(Ability, IceBody, onWeather) {
  if (source_effect.is(Condition::Hail) || source_effect.is(Condition::Snowscape)) heal(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}
SV_HANDLER(Ability, IceBody, onImmunity) {
  if (value.effect().is(Condition::Hail)) return relay::no;
  return relay::undefined;
}

// --- iceface ---
SV_HANDLER(Ability, IceFace, onStart) {
  const Ref pokemon = t.pokemon;
  if (is_weather(c, {Condition::Hail, Condition::Snowscape}) && mon(c, pokemon).species == Species::EiscueNoice) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Ice Face")});
    c.effect_state->busted = false;
    forme_change(c, pokemon, Species::Eiscue, c.effect, true);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, IceFace, onDamage) {
  // `effect.category`: of a move in use; the `confused` of confusion has none.
  const Ref target = t.pokemon;
  if (source_effect.is_move() && c.event.move && c.event.move->category == Category::Physical && mon(c, target).species == Species::Eiscue) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Ice Face")});
    c.effect_state->busted = true;
    return relay::number(0);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, IceFace, onCriticalHit) {
  // onCriticalHit(target, type, move)
  const Ref target = t.pokemon;
  if (!target) return relay::undefined;
  ActiveMove& move = *c.event.move;
  if (move.category != Category::Physical || mon(c, target).species != Species::Eiscue) return relay::undefined;
  if (has_volatile(c.b, target, Condition::Substitute) && !(move.has_flag(MoveFlag::Bypasssub) || move.infiltrates)) return relay::undefined;
  if (!run_immunity(c, target, move)) return relay::undefined;
  return relay::no;
}
SV_HANDLER(Ability, IceFace, onEffectiveness) {
  // onEffectiveness(typeMod, target, type, move)
  const Ref target = t.pokemon;
  if (!target) return relay::undefined;
  ActiveMove& move = *c.event.move;
  if (move.category != Category::Physical || mon(c, target).species != Species::Eiscue) return relay::undefined;
  const bool hit_sub = has_volatile(c.b, target, Condition::Substitute) && !move.has_flag(MoveFlag::Bypasssub) && !move.infiltrates;
  if (hit_sub) return relay::undefined;
  if (!run_immunity(c, target, move)) return relay::undefined;
  return relay::number(0);
}
SV_HANDLER(Ability, IceFace, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).species == Species::Eiscue && c.effect_state->busted) {
    forme_change(c, pokemon, Species::EiscueNoice, c.effect, true);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, IceFace, onWeatherChange) {
  // onWeatherChange(pokemon, source, sourceEffect)
  const Ref pokemon = t.pokemon;
  // snow/hail resuming because Cloud Nine/Air Lock ended does not trigger Ice Face
  if (source_effect.is_ability() && data(source_effect.ability()).suppress_weather) return relay::undefined;
  if (!mon(c, pokemon).hp) return relay::undefined;
  if (is_weather(c, {Condition::Hail, Condition::Snowscape}) && mon(c, pokemon).species == Species::EiscueNoice) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Ice Face")});
    c.effect_state->busted = false;
    forme_change(c, pokemon, Species::Eiscue, c.effect, true);
  }
  return relay::undefined;
}

// --- icescales ---
SV_HANDLER(Ability, IceScales, onSourceModifyDamage) {
  if (c.event.move->category == Category::Special) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- illuminate ---
SV_HANDLER(Ability, Illuminate, onTryBoost) {
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  if (b.get(ACCURACY) < 0) {
    b.remove(ACCURACY);
    if (!a2_has_secondaries(c, source_effect)) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("accuracy"),
              part::text("[from] ability: Illuminate"), part::of(c.b, target)});
    }
    return relay::boosts(b);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Illuminate, onModifyMove) {
  c.event.move->ignore_evasion = true;
  return relay::undefined;
}

// --- illusion ---
// Pokemon.getUpdatedDetails, as a line's part: the species as it is now, the
// level, the gender and whether shiny, with no Tera type.
inline Part a2_updated_details(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  Part out;
  out.kind = Part::Kind::DetailsOnly, out.shiny = p.set.shiny;
  out.level = p.level, out.gender = p.gender, out.tera = Type::None;
  out.big.who = {r, r, p.species, 0, 0};
  return out;
}
SV_HANDLER(Ability, Illusion, onBeforeSwitchIn) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  const Side& side = c.b.sides[pokemon.side];
  p.illusion = Ref{};
  // yes, you can Illusion an active pokemon but only if it's to your right
  for (int i = side.size - 1; i > p.position; i--) {
    const Ref possible_target{pokemon.side, index_at(side, i)};
    const Pokemon& other = mon(c, possible_target);
    if (!other.fainted) {
      // If Ogerpon is in the last slot while the Illusion Pokemon is Terastallized
      // Illusion will not disguise as anything
      const Species base = data(other.species).base_species;
      if (p.terastallized == Type::None || !(base == Species::Ogerpon || base == Species::Terapagos)) p.illusion = possible_target;
      break;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Illusion, onDamagingHit) {
  const Ref target = t.pokemon;
  if (mon(c, target).illusion) {
    SV_SINGLE(c, "End", effect(Ability::Illusion), &mon(c, target).ability_state, on(target), source, c.event.move);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Illusion, onEnd) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.illusion && !p.being_called_back) {
    p.illusion = Ref{};
    SV_ADD(c, {part::text("replace"), part::pokemon(c.b, pokemon), a2_updated_details(c.b, pokemon)});
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text("Illusion")});
    if (c.b.format_data().illusion_level_mod) {
      hint(c, "Illusion Level Mod is active, so this Pokémon's true level was hidden.", HINT_ILLUSION_LEVEL_MOD);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Illusion, onFaint) {
  mon(c, t.pokemon).illusion = Ref{};
  return relay::undefined;
}

// --- immunity ---
SV_HANDLER(Ability, Immunity, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Psn || mon(c, pokemon).status == Condition::Tox) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Immunity")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Immunity, onSetStatus) {
  const Condition status = value.effect().condition();
  if (status != Condition::Psn && status != Condition::Tox) return relay::undefined;
  if (a2_has_status(c, source_effect)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Immunity")});
  }
  return relay::no;
}

// --- imposter ---
SV_HANDLER(Ability, Imposter, onSwitchIn) {
  // Imposter does not activate when Skill Swapped or when Neutralizing Gas leaves the field
  const Ref pokemon = t.pokemon;
  // pokemon.side.foe.active[0]: whatever is in the foe's slot, fainted or not.
  if (const Ref target = active_of(c.b, pokemon.side ^ 1)) transform_into(c, pokemon, target, effect(Ability::Imposter));
  return relay::undefined;
}

// --- infiltrator ---
SV_HANDLER(Ability, Infiltrator, onModifyMove) {
  c.event.move->infiltrates = true;
  return relay::undefined;
}

// --- innardsout ---
SV_HANDLER(Ability, InnardsOut, onDamagingHit) {
  const Ref target = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (!mon(c, target).hp) {
    double dmg = value.number;
    if (move.smart_target != Tri::True) dmg += move.total_damage;
    // target.getUndynamaxedHP(damage): the damage, or the target's HP, which is 0.
    damage(c, dmg, source, target);
  }
  return relay::undefined;
}

// --- innerfocus ---
SV_HANDLER(Ability, InnerFocus, onTryAddVolatile) {
  if (value.effect().is(Condition::Flinch)) return relay::null;
  return relay::undefined;
}
SV_HANDLER(Ability, InnerFocus, onTryBoost) {
  const Ref target = t.pokemon;
  SparseBoosts b = value.boosts();
  if (source_effect.is(Ability::Intimidate) && b.get(ATK)) {
    b.remove(ATK);
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("atk"),
            part::text("[from] ability: Inner Focus"), part::of(c.b, target)});
    return relay::boosts(b);
  }
  return relay::undefined;
}

// --- insomnia ---
SV_HANDLER(Ability, Insomnia, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Slp) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Insomnia")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Insomnia, onSetStatus) {
  if (!value.effect().is(Condition::Slp)) return relay::undefined;
  if (a2_has_status(c, source_effect)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Insomnia")});
  }
  return relay::no;
}
SV_HANDLER(Ability, Insomnia, onTryAddVolatile) {
  if (value.effect().is(Condition::Yawn)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Insomnia")});
    return relay::null;
  }
  return relay::undefined;
}

// --- intimidate ---
SV_HANDLER(Ability, Intimidate, onStart) {
  const Ref pokemon = t.pokemon;
  // pokemon.adjacentFoes(): the one foe, if it has HP.
  if (const Ref target = ally_with_hp(c.b, pokemon.side ^ 1)) {
    SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("Intimidate"), part::text("boost")});
    if (has_volatile(c.b, target, Condition::Substitute)) {
      SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
    } else {
      boost(c, sparse({{ATK, -1}}), target, pokemon, {}, true);
    }
  }
  return relay::undefined;
}

// --- intrepidsword ---
SV_HANDLER(Ability, IntrepidSword, onStart) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).sword_boost) return relay::undefined;
  mon(c, pokemon).sword_boost = true;
  boost(c, sparse({{ATK, 1}}), pokemon);
  return relay::undefined;
}

// --- ironbarbs ---
SV_HANDLER(Ability, IronBarbs, onDamagingHit) {
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target, true)) {
    damage(c, double(mon(c, source).base_maxhp) / 8, source, target);
  }
  return relay::undefined;
}

// --- ironfist ---
SV_HANDLER(Ability, IronFist, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Punch)) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- justified ---
SV_HANDLER(Ability, Justified, onDamagingHit) {
  if (c.event.move->type == Type::Dark) boost(c, sparse({{ATK, 1}}));
  return relay::undefined;
}

// --- keeneye ---
SV_HANDLER(Ability, KeenEye, onTryBoost) {
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  if (b.get(ACCURACY) < 0) {
    b.remove(ACCURACY);
    if (!a2_has_secondaries(c, source_effect)) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("accuracy"),
              part::text("[from] ability: Keen Eye"), part::of(c.b, target)});
    }
    return relay::boosts(b);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, KeenEye, onModifyMove) {
  c.event.move->ignore_evasion = true;
  return relay::undefined;
}

// --- klutz ---
SV_HANDLER(Ability, Klutz, onStart) {
  // Klutz isn't actually suppressed by Neutralizing Gas or Gastro Acid.
  Pokemon& p = mon(c, t.pokemon);
  SV_SINGLE(c, "End", effect(p.item), &p.item_state, on(t.pokemon));
  return relay::undefined;
}

// --- leafguard ---
SV_HANDLER(Ability, LeafGuard, onSetStatus) {
  const Ref target = t.pokemon;
  if (a2_sunny(c, target)) {
    if (a2_has_status(c, source_effect)) {
      SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Leaf Guard")});
    }
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, LeafGuard, onTryAddVolatile) {
  const Ref target = t.pokemon;
  if (value.effect().is(Condition::Yawn) && a2_sunny(c, target)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Leaf Guard")});
    return relay::null;
  }
  return relay::undefined;
}

// --- libero ---
SV_HANDLER(Ability, Libero, onPrepareHit) {
  // onPrepareHit(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (c.effect_state->libero) return relay::undefined;
  if (move.has_bounced || move.has_flag(MoveFlag::Futuremove) || id_of(move.source_effect) == "snatch" || move.calls_move) return relay::undefined;
  const Type type = move.type;
  if (type != Type::None && type != Type::Unknown && !(get_types(c, user) == types_of({type}))) {
    if (!set_type(c, user, types_of({type}))) return relay::undefined;
    c.effect_state->libero = true;
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, user), part::text("typechange"), part::type(type), part::text("[from] ability: Libero")});
  }
  return relay::undefined;
}

// --- lightmetal ---
SV_HANDLER(Ability, LightMetal, onModifyWeight) { return relay::number(trunc(value.number / 2)); }

// --- lightningrod ---
SV_HANDLER(Ability, LightningRod, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Electric) {
    if (!boost(c, sparse({{SPA, 1}})).truthy()) {
      SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Lightning Rod")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, LightningRod, onAnyRedirectTarget) {
  // RedirectTarget is run only with more than one active Pokémon a side
  // (Pokemon.getMoveTargets), which singles never has.
  unported("Lightning Rod redirecting a move");
}

} // namespace sv
