// Handlers of the abilities (data/abilities.ts), from `fairyaura` to `lightningrod`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect.secondaries` of an event's effect: a move's list, which is null
// when it has none; nothing else has one.
inline bool a2_has_secondaries(Ctx& c, Effect e) {
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move->n_secondaries > 0;
  return data(e.move()).n_secondaries > 0;
}
// `effect.status` of an event's effect: the status a move gives.
inline bool a2_has_status(Ctx& c, Effect e) {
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
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Fairy Aura")});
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
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Flash Fire")});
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
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("ability: Flash Fire")});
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
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("ability: Flash Fire"), part::text("[silent]")});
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
    add(c, {part::text("-block"), part::pokemon(c.b, target), part::text("ability: Flower Veil"), part::of(c.b, holder(c))});
  }
  return relay::boosts(b);
}
SV_HANDLER(Ability, FlowerVeil, onAllySetStatus) {
  const Ref target = t.pokemon;
  if (has_type(c, target, Type::Grass) && source && target != source && source_effect && id_of(source_effect) != "yawn") {
    if (source_effect.is(Ability::Synchronize) || (source_effect.is_move() && !a2_has_secondaries(c, source_effect))) {
      add(c, {part::text("-block"), part::pokemon(c.b, target), part::text("ability: Flower Veil"), part::of(c.b, holder(c))});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, FlowerVeil, onAllyTryAddVolatile) {
  const Ref target = t.pokemon;
  if (has_type(c, target, Type::Grass) && value.effect().is(Condition::Yawn)) {
    add(c, {part::text("-block"), part::pokemon(c.b, target), part::text("ability: Flower Veil"), part::of(c.b, holder(c))});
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
  add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Forewarn"), part::move(warned), part::of(c.b, target)});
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
    add(c, {part::text("-item"), part::pokemon(c.b, target), part::item(mon(c, target).item), part::text("[from] ability: Frisk"),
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
    add(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("[from] ability: Full Metal Body"),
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
    add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Good as Gold")});
    return relay::null;
  }
  return relay::undefined;
}

// --- gooey ---
SV_HANDLER(Ability, Gooey, onDamagingHit) {
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target, true)) {
    add(c, {part::text("-ability"), part::pokemon(c.b, target), part::text("Gooey")});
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
    add_move(c, {part::text("move"), part::pokemon(c.b, pokemon), part::move(move.id)});
    attr_last_move(c, "[still]");
    add(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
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

} // namespace sv
