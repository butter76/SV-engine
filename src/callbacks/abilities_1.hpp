// Handlers of the abilities (data/abilities.ts), from `adaptability` to `emergencyexit`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect.effectType === 'Move' && !effect.multihit`, of an event's effect:
// the move in use when there is one (its `multihit` may have been changed),
// else the move's data.
inline bool a1_is_single_hit_move(Ctx& c, Effect e) {
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return !c.event.move->multihit[0];
  return !data(e.move()).multihit[0];
}
// The `healingItems` of Anger Shell and Berserk. Berry Juice is not in Gen 9.
inline bool a1_is_healing_item(Item item) {
  for (const std::string_view id : {"aguavberry", "enigmaberry", "figyberry", "iapapaberry", "magoberry", "sitrusberry", "wikiberry",
                                    "oranberry", "berryjuice"}) {
    if (id_of(item) == id) return true;
  }
  return false;
}

// --- adaptability ---
SV_HANDLER(Ability, Adaptability, onModifySTAB) {
  // onModifySTAB(stab, source, target, move): the event's target is the user.
  const ActiveMove& move = *c.event.move;
  if (move.force_stab || has_type(c, t.pokemon, move.type)) {
    if (value.number == 2) return relay::number(2.25);
    return relay::number(2);
  }
  return relay::undefined;
}

// --- aerilate ---
SV_HANDLER(Ability, Aerilate, onModifyType) {
  // onModifyType(move, pokemon). Max and Z moves are not in Gen 9.
  ActiveMove& move = *c.event.move;
  bool no_modify_type = false;
  for (const std::string_view id : {"judgment", "multiattack", "naturalgift", "revelationdance", "technoblast", "terrainpulse", "weatherball"}) {
    no_modify_type |= id_of(move.id) == id;
  }
  if (move.type == Type::Normal && !no_modify_type && !(move.id == Move::TeraBlast && mon(c, t.pokemon).terastallized != Type::None)) {
    move.type = Type::Flying;
    move.type_changer_boosted = c.effect;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Aerilate, onBasePower) {
  if (c.event.move->type_changer_boosted == c.effect) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- aftermath ---
SV_HANDLER(Ability, Aftermath, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (!mon(c, target).hp && check_move_makes_contact(c, *c.event.move, source, target, true)) {
    damage(c, double(mon(c, source).base_maxhp) / 4, source, target);
  }
  return relay::undefined;
}

// --- airlock ---
SV_HANDLER(Ability, AirLock, onStart) {
  mon(c, t.pokemon).ability_state.ending = false; // Clear the ending flag
  each_event(c, event_of<"WeatherChange">(), c.effect, true);
  return relay::undefined;
}
SV_HANDLER(Ability, AirLock, onSwitchIn) {
  // Air Lock does not activate when Skill Swapped or when Neutralizing Gas leaves the field
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Air Lock")});
  // this.effect.onStart.call(this, pokemon)
  call(c, {c.effect, Callback::onStart}, value, t, source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Ability, AirLock, onEnd) {
  mon(c, t.pokemon).ability_state.ending = true;
  each_event(c, event_of<"WeatherChange">(), c.effect, true);
  return relay::undefined;
}

// --- analytic ---
SV_HANDLER(Ability, Analytic, onBasePower) {
  // onBasePower(basePower, pokemon)
  bool boosted = true;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref target = actives[size_t(i)];
    if (target == t.pokemon) continue;
    if (will_move(c.b, target)) {
      boosted = false;
      break;
    }
  }
  if (boosted) chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- angerpoint ---
SV_HANDLER(Ability, AngerPoint, onHit) {
  // onHit(target, source, move)
  const Ref target = t.pokemon;
  if (!mon(c, target).hp) return relay::undefined;
  if (c.event.move && c.event.move->hit_data_of(target).crit) boost(c, sparse({{ATK, 12}}), target, target);
  return relay::undefined;
}

// --- angershell ---
SV_HANDLER(Ability, AngerShell, onDamage) {
  c.effect_state->checked_anger_shell = !(a1_is_single_hit_move(c, source_effect) && !suppressing_secondaries(c));
  c.effect_state->checked_anger_shell_defined = true;
  return relay::undefined;
}
SV_HANDLER(Ability, AngerShell, onTryEatItem) {
  if (a1_is_healing_item(value.effect().item())) {
    // `return this.effectState.checked...`, which is undefined until it is first set.
    if (!c.effect_state->checked_anger_shell_defined) return relay::undefined;
    return relay::boolean(c.effect_state->checked_anger_shell);
  }
  return relay::yes;
}
SV_HANDLER(Ability, AngerShell, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const Ref target = t.pokemon;
  const ActiveMove& move = *c.event.move;
  Pokemon& p = mon(c, target);
  c.effect_state->checked_anger_shell = true;
  c.effect_state->checked_anger_shell_defined = true;
  if (!source || source == target || !p.hp || !move.total_damage) return relay::undefined;
  const Attacker* last_attacked_by = get_last_attacked_by(c.b, target);
  if (!last_attacked_by) return relay::undefined;
  // A damage that is no number makes the sum no number, and the test false.
  if (!move.multihit[0] && !last_attacked_by->damage_is_number) return relay::undefined;
  const double dmg = move.multihit[0] ? move.total_damage : last_attacked_by->damage;
  if (p.hp <= double(p.maxhp) / 2 && p.hp + dmg > double(p.maxhp) / 2) {
    boost(c, sparse({{ATK, 1}, {SPA, 1}, {SPE, 1}, {DEF, -1}, {SPD, -1}}), target, target);
  }
  return relay::undefined;
}

// --- anticipation ---
SV_HANDLER(Ability, Anticipation, onStart) {
  const Ref pokemon = t.pokemon;
  if (const Ref target = ally_with_hp(c.b, pokemon.side ^ 1)) {
    const Pokemon& foe = mon(c, target);
    for (int i = 0; i < foe.moves; i++) {
      const MoveData& move = data(foe.move_slots[size_t(i)].id);
      if (move.category == Category::Status) continue;
      // Hidden Power, whose type would be the target's, is not in Gen 9.
      const Type move_type = move.type;
      // dex.getImmunity and dex.getEffectiveness of a type against the
      // Pokémon: each asks for its types.
      bool super_effective = false;
      if (types_not_immune(get_types(c, pokemon), move_type)) {
        const TypeList types = get_types(c, pokemon);
        int effectiveness = 0;
        for (int k = 0; k < types.n; k++) effectiveness += get_effectiveness(move_type, types.list[size_t(k)]);
        super_effective = effectiveness > 0;
      }
      if (super_effective || move.ohko != Ohko::None) {
        add(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("Anticipation")});
        return relay::undefined;
      }
    }
  }
  return relay::undefined;
}

// --- arenatrap ---
SV_HANDLER(Ability, ArenaTrap, onFoeTrapPokemon) {
  // pokemon.isAdjacent(holder): in singles, any two that have not fainted.
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).fainted || mon(c, holder(c)).fainted || pokemon == holder(c)) return relay::undefined;
  if (is_grounded(c, pokemon) > 0) try_trap(c, pokemon, true);
  return relay::undefined;
}
SV_HANDLER(Ability, ArenaTrap, onFoeMaybeTrapPokemon) {
  // onFoeMaybeTrapPokemon(pokemon, source). The turn's end also asks this
  // of every ability the foe's species could have, with no state of its own.
  const Ref pokemon = t.pokemon;
  const Ref src = source ? source : holder(c);
  if (!src || mon(c, pokemon).fainted || mon(c, src).fainted || pokemon == src) return relay::undefined;
  if (is_grounded(c, pokemon, !mon(c, pokemon).known_type) > 0) mon(c, pokemon).maybe_trapped = true;
  return relay::undefined;
}

// --- armortail, dazzling ---
// onFoeTryMove(target, source, move): the event's target is the move's user,
// and its source the move's target.
inline Relay a1_priority_move_block(Ctx& c, Ref target, Ref source, std::string_view ability) {
  const ActiveMove& move = *c.event.move;
  const std::string_view id = id_of(move.id);
  if (move.target == Target::FoeSide || (move.target == Target::All && id != "perishsong" && id != "flowershield" && id != "rototiller")) {
    return relay::undefined;
  }
  const Ref ability_holder = holder(c);
  if ((is_ally(source, ability_holder) || move.target == Target::All) && move.priority > 0.1) {
    attr_last_move(c, "[still]");
    add(c, {part::text("cant"), part::pokemon(c.b, ability_holder), part::text(ability), part::move(move.id), part::of(c.b, target)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, ArmorTail, onFoeTryMove) { return a1_priority_move_block(c, t.pokemon, source, "ability: Armor Tail"); }

// --- aromaveil ---
SV_HANDLER(Ability, AromaVeil, onAllyTryAddVolatile) {
  // onAllyTryAddVolatile(status, target, source, effect)
  const Condition status = value.effect().condition();
  for (const Condition blocked : {Condition::Attract, Condition::Disable, Condition::Encore, Condition::HealBlock, Condition::Taunt, Condition::Torment}) {
    if (status != blocked) continue;
    if (source_effect.is_move()) {
      add(c, {part::text("-block"), part::pokemon(c.b, t.pokemon), part::text("ability: Aroma Veil"), part::of(c.b, holder(c))});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- asoneglastrier, asonespectrier ---
inline Relay a1_as_one_start(Ctx& c, Ref pokemon) {
  if (c.effect_state->unnerved) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("As One")});
  add(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("Unnerve")});
  c.effect_state->unnerved = true;
  return relay::undefined;
}
SV_HANDLER(Ability, AsOneGlastrier, onStart) { return a1_as_one_start(c, t.pokemon); }
SV_HANDLER(Ability, AsOneGlastrier, onEnd) {
  c.effect_state->unnerved = false;
  return relay::undefined;
}
SV_HANDLER(Ability, AsOneGlastrier, onFoeTryEatItem) { return relay::boolean(!c.effect_state->unnerved); }
SV_HANDLER(Ability, AsOneGlastrier, onSourceAfterFaint) {
  // onSourceAfterFaint(length, target, source, effect)
  if (source_effect.is_move()) boost(c, sparse({{ATK, int(value.number)}}), source, source, effect(Ability::ChillingNeigh));
  return relay::undefined;
}
SV_HANDLER(Ability, AsOneSpectrier, onStart) { return a1_as_one_start(c, t.pokemon); }
SV_HANDLER(Ability, AsOneSpectrier, onEnd) {
  c.effect_state->unnerved = false;
  return relay::undefined;
}
SV_HANDLER(Ability, AsOneSpectrier, onFoeTryEatItem) { return relay::boolean(!c.effect_state->unnerved); }
SV_HANDLER(Ability, AsOneSpectrier, onSourceAfterFaint) {
  if (source_effect.is_move()) boost(c, sparse({{SPA, int(value.number)}}), source, source, effect(Ability::GrimNeigh));
  return relay::undefined;
}

// --- aurabreak ---
SV_HANDLER(Ability, AuraBreak, onStart) {
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Aura Break")});
  return relay::undefined;
}
SV_HANDLER(Ability, AuraBreak, onAnyTryPrimaryHit) {
  // onAnyTryPrimaryHit(target, source, move)
  if (!c.event.move) return relay::undefined; // what hits is no move: nothing reads the mark
  if (t.pokemon == source || c.event.move->category == Category::Status) return relay::undefined;
  c.event.move->has_aura_break = true;
  return relay::undefined;
}

// --- baddreams ---
SV_HANDLER(Ability, BadDreams, onResidual) {
  const Ref pokemon = t.pokemon;
  if (!mon(c, pokemon).hp) return relay::undefined;
  if (const Ref target = ally_with_hp(c.b, pokemon.side ^ 1)) {
    if (mon(c, target).status == Condition::Slp || has_ability(c, target, Ability::Comatose)) {
      damage(c, double(mon(c, target).base_maxhp) / 8, target, pokemon);
    }
  }
  return relay::undefined;
}

// --- battery ---
SV_HANDLER(Ability, Battery, onAllyBasePower) {
  // onAllyBasePower(basePower, attacker, defender, move): the holder's own
  // moves are not boosted, and singles has no other ally.
  if (t.pokemon != holder(c) && c.event.move->category == Category::Special) chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- battlearmor ---
SV_HANDLER(Ability, BattleArmor, onCriticalHit) { return relay::no; }

// --- battlebond ---
SV_HANDLER(Ability, BattleBond, onSourceAfterFaint) {
  // onSourceAfterFaint(length, target, source, effect)
  Pokemon& p = mon(c, source);
  if (p.bond_triggered) return relay::undefined;
  if (!source_effect.is_move()) return relay::undefined;
  if (p.species == Species::GreninjaBond && p.hp && !p.transformed && foe_pokemon_left(c.b, source.side)) {
    boost(c, sparse({{ATK, 1}, {SPA, 1}, {SPE, 1}}), source, source, c.effect);
    add(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("ability: Battle Bond")});
    p.bond_triggered = true;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, BattleBond, onModifyMove) {
  // onModifyMove(move, attacker): Water Shuriken hits three times for
  // Greninja-Ash, which is not in Gen 9.
  ActiveMove& move = *c.event.move;
  if (move.id == Move::WaterShuriken && id_of(mon(c, t.pokemon).species) == "greninjaash" && !mon(c, t.pokemon).transformed) {
    move.multihit = {3, 3};
  }
  return relay::undefined;
}

// --- beadsofruin ---
SV_HANDLER(Ability, BeadsOfRuin, onStart) {
  if (suppressing_ability(c, t.pokemon)) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Beads of Ruin")});
  return relay::undefined;
}
SV_HANDLER(Ability, BeadsOfRuin, onAnyModifySpD) {
  // onAnyModifySpD(spd, target, source, move)
  ActiveMove& move = *c.event.move;
  const Ref ability_holder = holder(c);
  if (has_ability(c, t.pokemon, Ability::BeadsOfRuin)) return relay::undefined;
  if (!(move.ruined_spd && has_ability(c, move.ruined_spd, Ability::BeadsOfRuin))) move.ruined_spd = ability_holder;
  if (move.ruined_spd != ability_holder) return relay::undefined;
  chain_modify(c, 0.75);
  return relay::undefined;
}

// --- beastboost ---
SV_HANDLER(Ability, BeastBoost, onSourceAfterFaint) {
  if (source_effect.is_move()) {
    const Stat best_stat = get_best_stat(c, source, true, true);
    boost(c, sparse({{boost_id(best_stat), int(value.number)}}), source);
  }
  return relay::undefined;
}

// --- berserk ---
SV_HANDLER(Ability, Berserk, onDamage) {
  c.effect_state->checked_berserk = !(a1_is_single_hit_move(c, source_effect) && !suppressing_secondaries(c));
  c.effect_state->checked_berserk_defined = true;
  return relay::undefined;
}
SV_HANDLER(Ability, Berserk, onTryEatItem) {
  if (a1_is_healing_item(value.effect().item())) {
    // `return this.effectState.checked...`, which is undefined until it is first set.
    if (!c.effect_state->checked_berserk_defined) return relay::undefined;
    return relay::boolean(c.effect_state->checked_berserk);
  }
  return relay::yes;
}
SV_HANDLER(Ability, Berserk, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const Ref target = t.pokemon;
  const ActiveMove& move = *c.event.move;
  Pokemon& p = mon(c, target);
  c.effect_state->checked_berserk = true;
  c.effect_state->checked_berserk_defined = true;
  if (!source || source == target || !p.hp || !move.total_damage) return relay::undefined;
  const Attacker* last_attacked_by = get_last_attacked_by(c.b, target);
  if (!last_attacked_by) return relay::undefined;
  const bool total = move.multihit[0] && move.smart_target != Tri::True;
  // A damage that is no number makes the sum no number, and the test false.
  if (!total && !last_attacked_by->damage_is_number) return relay::undefined;
  const double dmg = total ? move.total_damage : last_attacked_by->damage;
  if (p.hp <= double(p.maxhp) / 2 && p.hp + dmg > double(p.maxhp) / 2) boost(c, sparse({{SPA, 1}}), target, target);
  return relay::undefined;
}

// `!effect.secondaries && effect.id !== 'octolock'`, of the effect a boost
// came from: whether the ability that stopped the boost says so.
inline bool a1_boost_block_shown(Ctx& c, Effect e) {
  bool secondaries = false;
  if (e.is_move()) secondaries = c.event.move && c.event.move->id == e.move() ? c.event.move->n_secondaries != 0 : data(e.move()).n_secondaries != 0;
  return !secondaries && id_of(e) != "octolock";
}

// --- bigpecks ---
SV_HANDLER(Ability, BigPecks, onTryBoost) {
  // onTryBoost(boost, target, source, effect)
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  if (b.get(DEF) < 0) {
    b.remove(DEF);
    if (a1_boost_block_shown(c, source_effect)) {
      add(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("def"), part::text("[from] ability: Big Pecks"),
              part::of(c.b, target)});
    }
  }
  return relay::boosts(b);
}

// --- blaze ---
SV_HANDLER(Ability, Blaze, onModifyAtk) {
  // onModifyAtk(atk, attacker, defender, move)
  const Pokemon& attacker = mon(c, t.pokemon);
  if (c.event.move->type == Type::Fire && attacker.hp <= double(attacker.maxhp) / 3) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Ability, Blaze, onModifySpA) {
  const Pokemon& attacker = mon(c, t.pokemon);
  if (c.event.move->type == Type::Fire && attacker.hp <= double(attacker.maxhp) / 3) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- bulletproof ---
SV_HANDLER(Ability, Bulletproof, onTryHit) {
  // onTryHit(pokemon, target, move)
  if (c.event.move->has_flag(MoveFlag::Bullet)) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Bulletproof")});
    return relay::null;
  }
  return relay::undefined;
}

// --- cheekpouch ---
SV_HANDLER(Ability, CheekPouch, onEatItem) {
  // onEatItem(item, pokemon)
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 3);
  return relay::undefined;
}

// --- chillingneigh ---
SV_HANDLER(Ability, ChillingNeigh, onSourceAfterFaint) {
  if (source_effect.is_move()) boost(c, sparse({{ATK, int(value.number)}}), source);
  return relay::undefined;
}

// --- chlorophyll ---
SV_HANDLER(Ability, Chlorophyll, onModifySpe) {
  const Condition weather = effective_weather(c, t.pokemon);
  if (weather == Condition::Sunnyday || weather == Condition::Desolateland) chain_modify(c, 2);
  return relay::undefined;
}

// --- clearbody ---
SV_HANDLER(Ability, ClearBody, onTryBoost) {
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
  if (show_msg && a1_boost_block_shown(c, source_effect)) {
    add(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("[from] ability: Clear Body"), part::of(c.b, target)});
  }
  return relay::boosts(b);
}

// --- cloudnine ---
SV_HANDLER(Ability, CloudNine, onStart) {
  mon(c, t.pokemon).ability_state.ending = false; // Clear the ending flag
  each_event(c, event_of<"WeatherChange">(), c.effect, true);
  return relay::undefined;
}
SV_HANDLER(Ability, CloudNine, onSwitchIn) {
  // Cloud Nine does not activate when Skill Swapped or when Neutralizing Gas leaves the field
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Cloud Nine")});
  // this.effect.onStart.call(this, pokemon)
  call(c, {c.effect, Callback::onStart}, value, t, source, source_effect);
  return relay::undefined;
}
SV_HANDLER(Ability, CloudNine, onEnd) {
  mon(c, t.pokemon).ability_state.ending = true;
  each_event(c, event_of<"WeatherChange">(), c.effect, true);
  return relay::undefined;
}

// --- colorchange ---
SV_HANDLER(Ability, ColorChange, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const Ref target = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (!mon(c, target).hp) return relay::undefined;
  const Type type = move.type;
  if (mon(c, target).is_active && move.category != Category::Status && type != Type::Unknown && !has_type(c, target, type)) {
    if (!set_type(c, target, types_of({type}))) return relay::no;
    add(c, {part::text("-start"), part::pokemon(c.b, target), part::text("typechange"), part::type(type), part::text("[from] ability: Color Change")});
    // The Curse glitch needs a second active Pokémon on the side.
  }
  return relay::undefined;
}

// --- comatose ---
SV_HANDLER(Ability, Comatose, onStart) {
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Comatose")});
  return relay::undefined;
}
SV_HANDLER(Ability, Comatose, onSetStatus) {
  // onSetStatus(status, target, source, effect)
  SourceEffect effect_(source_effect);
  effect_.move = c.event.move;
  if (status_of(effect_) != Condition::None) {
    add(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Comatose")});
  }
  return relay::no;
}

// --- commander ---
SV_HANDLER(Ability, Commander, onUpdate) {
  // `if (this.gameType !== 'doubles') return;`: Tatsugiri commands a Dondozo
  // beside it, and singles has no such place.
  return relay::undefined;
}
SV_HANDLER(Ability, Commander, onAnySwitchIn) {
  // this.effect.onUpdate.call(this, this.effectState.target)
  call(c, {c.effect, Callback::onUpdate}, relay::undefined, on(holder(c)), {}, {});
  return relay::undefined;
}
SV_HANDLER(Ability, Commander, onStart) {
  // this.effect.onUpdate.call(this, pokemon)
  call(c, {c.effect, Callback::onUpdate}, relay::undefined, t, {}, {});
  return relay::undefined;
}

// --- competitive, defiant ---
// onAfterEachBoost(boost, target, source, effect)
inline Relay a1_boost_when_lowered(Ctx& c, Relay value, Ref target, Ref source, const SparseBoosts& raise) {
  if (!source || is_ally(target, source)) return relay::undefined;
  bool stats_lowered = false;
  const SparseBoosts b = value.boosts();
  for (int i = 0; i < b.n; i++) {
    if (b.get(b.order[size_t(i)]) < 0) stats_lowered = true;
  }
  if (stats_lowered) boost(c, raise, target, target, {}, false, true);
  return relay::undefined;
}
SV_HANDLER(Ability, Competitive, onAfterEachBoost) { return a1_boost_when_lowered(c, value, t.pokemon, source, sparse({{SPA, 2}})); }

// --- compoundeyes ---
SV_HANDLER(Ability, CompoundEyes, onSourceModifyAccuracy) {
  if (!value.is_number()) return relay::undefined;
  chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- contrary ---
SV_HANDLER(Ability, Contrary, onChangeBoost) {
  // onChangeBoost(boost, target, source, effect)
  if (source_effect && id_of(source_effect) == "zpower") return relay::undefined;
  SparseBoosts b = value.boosts();
  for (int i = 0; i < b.n; i++) b.set(b.order[size_t(i)], -b.get(b.order[size_t(i)]));
  return relay::boosts(b);
}

// --- costar ---
SV_HANDLER(Ability, Costar, onStart) {
  // `const ally = pokemon.allies()[0]; if (!ally) return;`: the boosts copied
  // are an ally's, and singles has none.
  return relay::undefined;
}

// --- cottondown ---
SV_HANDLER(Ability, CottonDown, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  bool activated = false;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref pokemon = actives[size_t(i)];
    if (pokemon == target || mon(c, pokemon).fainted) continue;
    if (!activated) {
      add(c, {part::text("-ability"), part::pokemon(c.b, target), part::text("Cotton Down")});
      activated = true;
    }
    boost(c, sparse({{SPE, -1}}), pokemon, target, {}, true);
  }
  return relay::undefined;
}

// --- cudchew ---
SV_HANDLER(Ability, CudChew, onEatItem) {
  // onEatItem(item, pokemon, source, effect)
  const Item item = value.effect().item();
  if (data(item).is_berry && (!source_effect || !(source_effect.is(Move::BugBite) || source_effect.is(Move::Pluck)))) {
    c.effect_state->berry = item;
    c.effect_state->counter = 2;
    // This is needed in case the berry was eaten during residuals, preventing the timer from decreasing this turn
    if (!c.b.queue.size) c.effect_state->counter--;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, CudChew, onResidual) {
  const Ref pokemon = t.pokemon;
  if (c.effect_state->berry == Item::None || !mon(c, pokemon).hp) return relay::undefined;
  if (--c.effect_state->counter <= 0) {
    const Item item = c.effect_state->berry;
    add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Cud Chew")});
    add(c, {part::text("-enditem"), part::pokemon(c.b, pokemon), part::item(item), part::text("[eat]")});
    if (SV_SINGLE(c, "Eat", effect(item), nullptr, on(pokemon)).truthy()) {
      SV_EVENT(c, "EatItem", on(pokemon), {}, {}, relay::effect(effect(item)));
    }
    if (has(effect(item), Callback::onEat)) mon(c, pokemon).ate_berry = true;
    c.effect_state->berry = Item::None;
    c.effect_state->counter = 0;
  }
  return relay::undefined;
}

// --- curiousmedicine ---
SV_HANDLER(Ability, CuriousMedicine, onStart) {
  // `for (const ally of pokemon.adjacentAllies())`: the boosts cleared are
  // the allies', and singles has none.
  return relay::undefined;
}

// --- cursedbody ---
SV_HANDLER(Ability, CursedBody, onDamagingHit) {
  // onDamagingHit(damage, target, source, move). Max moves are not in Gen 9.
  const ActiveMove& move = *c.event.move;
  if (has_volatile(c.b, source, Condition::Disable)) return relay::undefined;
  if (!move.has_flag(MoveFlag::Futuremove) && move.id != Move::Struggle) {
    if (random_chance(c, 3, 10)) add_volatile(c, source, Condition::Disable, holder(c));
  }
  return relay::undefined;
}

// --- cutecharm ---
SV_HANDLER(Ability, CuteCharm, onDamagingHit) {
  if (check_move_makes_contact(c, *c.event.move, source, t.pokemon)) {
    if (random_chance(c, 3, 10)) add_volatile(c, source, Condition::Attract, holder(c));
  }
  return relay::undefined;
}

// --- damp ---
SV_HANDLER(Ability, Damp, onAnyTryMove) {
  // onAnyTryMove(target, source, effect): the event's target is the move's user.
  const std::string_view id = id_of(source_effect);
  if (id == "explosion" || id == "mindblown" || id == "mistyexplosion" || id == "selfdestruct") {
    attr_last_move(c, "[still]");
    add(c, {part::text("cant"), part::pokemon(c.b, holder(c)), part::text("ability: Damp"), part::name(source_effect), part::of(c.b, t.pokemon)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Damp, onAnyDamage) {
  if (source_effect.is(Ability::Aftermath)) return relay::no;
  return relay::undefined;
}

// --- darkaura ---
SV_HANDLER(Ability, DarkAura, onStart) {
  if (suppressing_ability(c, t.pokemon)) return relay::undefined;
  add(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Dark Aura")});
  return relay::undefined;
}
SV_HANDLER(Ability, DarkAura, onAnyBasePower) {
  // onAnyBasePower(basePower, source, target, move): the event's target is the user.
  ActiveMove& move = *c.event.move;
  if (source == t.pokemon || move.category == Category::Status || move.type != Type::Dark) return relay::undefined;
  if (!(move.aura_booster && has_ability(c, move.aura_booster, Ability::DarkAura))) move.aura_booster = holder(c);
  if (move.aura_booster != holder(c)) return relay::undefined;
  chain_modify(c, move.has_aura_break ? 3072 : 5448, 4096);
  return relay::undefined;
}

// --- dauntlessshield ---
SV_HANDLER(Ability, DauntlessShield, onStart) {
  Pokemon& p = mon(c, t.pokemon);
  if (p.shield_boost) return relay::undefined;
  p.shield_boost = true;
  boost(c, sparse({{DEF, 1}}), t.pokemon);
  return relay::undefined;
}

// --- dazzling ---
SV_HANDLER(Ability, Dazzling, onFoeTryMove) { return a1_priority_move_block(c, t.pokemon, source, "ability: Dazzling"); }

// --- defeatist ---
SV_HANDLER(Ability, Defeatist, onModifyAtk) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.hp <= double(p.maxhp) / 2) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Ability, Defeatist, onModifySpA) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.hp <= double(p.maxhp) / 2) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- defiant ---
SV_HANDLER(Ability, Defiant, onAfterEachBoost) { return a1_boost_when_lowered(c, value, t.pokemon, source, sparse({{ATK, 2}})); }

// --- deltastream, desolateland ---
// onAnySetWeather(target, source, weather): the weather is the event's effect.
inline Relay a1_strong_weather_stays(Ctx& c, Condition own, Effect weather) {
  const bool strong = weather.is(Condition::Desolateland) || weather.is(Condition::Primordialsea) || weather.is(Condition::Deltastream);
  if (c.b.field.weather == own && !strong) return relay::no;
  return relay::undefined;
}
inline Relay a1_strong_weather_end(Ctx& c, Ref pokemon, Ability ability) {
  if (c.b.field.weather_state.source != pokemon) return relay::undefined;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref target = actives[size_t(i)];
    if (target == pokemon) continue;
    if (has_ability(c, target, ability)) {
      c.b.field.weather_state.source = target;
      return relay::undefined;
    }
  }
  clear_weather(c);
  return relay::undefined;
}
SV_HANDLER(Ability, DeltaStream, onStart) {
  set_weather(c, Condition::Deltastream);
  return relay::undefined;
}
SV_HANDLER(Ability, DeltaStream, onAnySetWeather) { return a1_strong_weather_stays(c, Condition::Deltastream, source_effect); }
SV_HANDLER(Ability, DeltaStream, onEnd) { return a1_strong_weather_end(c, t.pokemon, Ability::DeltaStream); }
SV_HANDLER(Ability, DesolateLand, onStart) {
  set_weather(c, Condition::Desolateland);
  return relay::undefined;
}
SV_HANDLER(Ability, DesolateLand, onAnySetWeather) { return a1_strong_weather_stays(c, Condition::Desolateland, source_effect); }
SV_HANDLER(Ability, DesolateLand, onEnd) { return a1_strong_weather_end(c, t.pokemon, Ability::DesolateLand); }

// --- disguise ---
// Mimikyu-Totem is not in Gen 9.
SV_HANDLER(Ability, Disguise, onDamage) {
  // onDamage(damage, target, source, effect)
  if (source_effect.is_move() && mon(c, t.pokemon).species == Species::Mimikyu) {
    add(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("ability: Disguise")});
    c.effect_state->busted = true;
    return relay::number(0);
  }
  return relay::undefined;
}
// Whether the disguise takes the hit: the move would reach Mimikyu itself.
inline bool a1_disguise_takes(Ctx& c, Ref target, ActiveMove& move) {
  if (mon(c, target).species != Species::Mimikyu) return false;
  const bool hit_sub = has_volatile(c.b, target, Condition::Substitute) && !move.has_flag(MoveFlag::Bypasssub) && !move.infiltrates;
  if (hit_sub) return false;
  if (!run_immunity(c, target, move)) return false;
  return true;
}
SV_HANDLER(Ability, Disguise, onCriticalHit) {
  // onCriticalHit(target, source, move)
  if (!t.is_pokemon()) return relay::undefined;
  if (!a1_disguise_takes(c, t.pokemon, *c.event.move)) return relay::undefined;
  return relay::no;
}
SV_HANDLER(Ability, Disguise, onEffectiveness) {
  // onEffectiveness(typeMod, target, type, move)
  if (!t.is_pokemon() || c.event.move->category == Category::Status) return relay::undefined;
  if (!a1_disguise_takes(c, t.pokemon, *c.event.move)) return relay::undefined;
  return relay::number(0);
}
SV_HANDLER(Ability, Disguise, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).species == Species::Mimikyu && c.effect_state->busted) {
    forme_change(c, pokemon, Species::MimikyuBusted, c.effect, true);
    // this.damage(pokemon.baseMaxhp / 8, pokemon, pokemon, this.dex.species.get(speciesid)):
    // Battle.spreadDamage with a species for its effect, which is no effect
    // here. It is no move, no weather and no ability, has no handler, and is
    // written by its full name.
    Pokemon& p = mon(c, pokemon);
    if (!p.hp || !p.is_active) return relay::undefined;
    Relay d = relay::number(clamp_min(double(p.base_maxhp) / 8, 1));
    d = SV_EVENT(c, "Damage", on(pokemon), pokemon, Effect{}, d, true);
    if (!d.truthy_or_zero()) return relay::undefined;
    if (!(d.is_number() && d.number == 0)) d = relay::number(clamp_min(d.is_number() ? d.number : 0, 1));
    const double dealt = damage_pokemon(c, pokemon, d.number, pokemon, Effect{});
    if (dealt != 0) p.hurt_this_turn = p.hp;
    add(c, {part::text("-damage"), part::pokemon(c.b, pokemon), part::health(c.b, pokemon),
            part::tagged("[from] pokemon: ", part::species(Species::MimikyuBusted))});
  }
  return relay::undefined;
}

// --- download ---
SV_HANDLER(Ability, Download, onStart) {
  double totaldef = 0, totalspd = 0;
  if (const Ref target = ally_with_hp(c.b, t.pokemon.side ^ 1)) {
    totaldef += get_stat(c, target, Stat::Def, false, true);
    totalspd += get_stat(c, target, Stat::Spd, false, true);
  }
  if (totaldef && totaldef >= totalspd) boost(c, sparse({{SPA, 1}}));
  else if (totalspd) boost(c, sparse({{ATK, 1}}));
  return relay::undefined;
}

// --- dragonsmaw ---
SV_HANDLER(Ability, DragonsMaw, onModifyAtk) {
  if (c.event.move->type == Type::Dragon) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_HANDLER(Ability, DragonsMaw, onModifySpA) {
  if (c.event.move->type == Type::Dragon) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- drizzle, drought ---
SV_HANDLER(Ability, Drizzle, onStart) {
  // Kyogre holding the Blue Orb does not: the orb is not in Gen 9.
  if (mon(c, t.pokemon).species == Species::Kyogre && id_of(mon(c, t.pokemon).item) == "blueorb") return relay::undefined;
  set_weather(c, Condition::Raindance);
  return relay::undefined;
}
SV_HANDLER(Ability, Drought, onStart) {
  // Groudon holding the Red Orb does not: the orb is not in Gen 9.
  if (mon(c, t.pokemon).species == Species::Groudon && id_of(mon(c, t.pokemon).item) == "redorb") return relay::undefined;
  set_weather(c, Condition::Sunnyday);
  return relay::undefined;
}

// --- dryskin ---
SV_HANDLER(Ability, DrySkin, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Water) {
    if (!heal(c, double(mon(c, target).base_maxhp) / 4).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Dry Skin")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, DrySkin, onSourceBasePower) {
  if (c.event.move->type == Type::Fire) chain_modify(c, 1.25);
  return relay::undefined;
}
SV_HANDLER(Ability, DrySkin, onWeather) {
  // onWeather(target, source, effect)
  const Ref target = t.pokemon;
  const Condition weather = source_effect.condition();
  if (effective_weather(c, target) != weather || weather == Condition::None) return relay::undefined;
  if (weather == Condition::Raindance || weather == Condition::Primordialsea) {
    heal(c, double(mon(c, target).base_maxhp) / 8);
  } else if (weather == Condition::Sunnyday || weather == Condition::Desolateland) {
    damage(c, double(mon(c, target).base_maxhp) / 8, target, target);
  }
  return relay::undefined;
}

// --- eartheater ---
SV_HANDLER(Ability, EarthEater, onTryHit) {
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Ground) {
    if (!heal(c, double(mon(c, target).base_maxhp) / 4).truthy()) {
      add(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Earth Eater")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- effectspore ---
SV_HANDLER(Ability, EffectSpore, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target) && run_status_immunity(c, source, Condition::Powder)) {
    const uint32_t r = random(c, 100);
    if (r < 11) try_set_status(c, source, Condition::Slp, target);
    else if (r < 21) try_set_status(c, source, Condition::Par, target);
    else if (r < 30) try_set_status(c, source, Condition::Psn, target);
  }
  return relay::undefined;
}

// --- electricsurge ---
SV_HANDLER(Ability, ElectricSurge, onStart) {
  set_terrain(c, Condition::ElectricTerrain);
  return relay::undefined;
}

// --- electromorphosis ---
SV_HANDLER(Ability, Electromorphosis, onDamagingHit) {
  add_volatile(c, t.pokemon, Condition::Charge);
  return relay::undefined;
}

// --- embodyaspect ---
inline Relay a1_embody_aspect(Ctx& c, Ref pokemon, Species tera, int stat) {
  if (mon(c, pokemon).base_species == tera && mon(c, pokemon).terastallized != Type::None && !c.effect_state->embodied) {
    c.effect_state->embodied = true;
    boost(c, sparse({{stat, 1}}), pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, EmbodyAspectCornerstone, onStart) { return a1_embody_aspect(c, t.pokemon, Species::OgerponCornerstoneTera, DEF); }
SV_HANDLER(Ability, EmbodyAspectHearthflame, onStart) { return a1_embody_aspect(c, t.pokemon, Species::OgerponHearthflameTera, ATK); }
SV_HANDLER(Ability, EmbodyAspectTeal, onStart) { return a1_embody_aspect(c, t.pokemon, Species::OgerponTealTera, SPE); }
SV_HANDLER(Ability, EmbodyAspectWellspring, onStart) { return a1_embody_aspect(c, t.pokemon, Species::OgerponWellspringTera, SPD); }

// --- emergencyexit ---
SV_HANDLER(Ability, EmergencyExit, onEmergencyExit) {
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
  add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Emergency Exit")});
  return relay::undefined;
}

} // namespace sv
