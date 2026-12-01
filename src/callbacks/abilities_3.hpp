// Handlers of the abilities (data/abilities.ts), from `limber` to `protosynthesis`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// `effect?.status`: the status a move in use gives of itself (not one of its
// secondaries), which an immunity then says it has blocked.
inline bool effect_gives_status(Ctx& c, Effect source_effect) {
  SourceEffect e(source_effect);
  e.move = c.event.move;
  e.made_up_status = c.event.made_up_status; // Synchronize's
  return status_of(e) != Condition::None;
}
// `effect.secondaries`: a move with secondaries; nothing else has any.
inline bool effect_has_secondaries(Ctx& c, Effect source_effect) {
  if (c.event.move) return c.event.move->has_secondaries();
  return source_effect.is_move() && data(source_effect.move()).n_secondaries > 0;
}
// Whether a move's id is one of a list of ids, some of which Gen 9 has no move for.
inline bool id_among(Move move, std::initializer_list<std::string_view> ids) {
  for (const std::string_view id : ids) {
    if (id_of(move) == id) return true;
  }
  return false;
}
// `move.category === 'Status'` of a move an action is ordered by. The turn
// spent recharging is the move `recharge`, which is no move of Showdown's
// data and so has no category there; the tables give it Status.
inline bool is_status_move(const ActiveMove& move) { return move.category == Category::Status && move.id != Move::Recharge; }
// Intimidate's drop of Attack, refused (Oblivious, Own Tempo and their kind).
inline Relay refuse_intimidate(Ctx& c, Relay value, Ref target, Effect source_effect, std::string_view from) {
  SparseBoosts b = value.boosts();
  if (source_effect.is(Ability::Intimidate) && b.get(ATK)) {
    b.remove(ATK);
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("atk"), part::text(from), part::of(c.b, target)});
    return relay::boosts(b);
  }
  return relay::undefined;
}

// --- limber ---
SV_HANDLER(Ability, Limber, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Par) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Limber")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Limber, onSetStatus) {
  if (!value.effect().is(Condition::Par)) return relay::undefined;
  if (effect_gives_status(c, source_effect)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Limber")});
  }
  return relay::no;
}

// --- lingeringaroma, mummy ---
inline Relay spread_ability(Ctx& c, Ref target, Ref source, Ability ability) {
  // onDamagingHit(damage, target, source, move)
  const Ability source_ability = mon(c, source).ability;
  if (has_flag(source_ability, AbilityFlag::Cantsuppress) || source_ability == ability) return relay::undefined;
  if (check_move_makes_contact(c, *c.event.move, source, target, !is_ally(source, target))) set_ability(c, source, ability, target);
  return relay::undefined;
}
SV_HANDLER(Ability, LingeringAroma, onDamagingHit) { return spread_ability(c, t.pokemon, source, Ability::LingeringAroma); }

// --- liquidooze ---
SV_HANDLER(Ability, LiquidOoze, onSourceTryHeal) {
  // onSourceTryHeal(damage, target, source, effect)
  const std::string_view id = id_of(source_effect);
  if (source_effect && (id == "drain" || id == "leechseed" || id == "strengthsap")) {
    damage(c, value.number);
    return relay::number(0);
  }
  return relay::undefined;
}

// --- liquidvoice ---
SV_HANDLER(Ability, LiquidVoice, onModifyType) {
  // onModifyType(move, pokemon)
  ActiveMove& move = *c.event.move;
  if (move.has_flag(MoveFlag::Sound) && !has_volatile(c.b, t.pokemon, Condition::Dynamax)) move.type = Type::Water;
  return relay::undefined;
}

// --- longreach ---
SV_HANDLER(Ability, LongReach, onModifyMove) {
  c.event.move->flags &= ~flag(MoveFlag::Contact);
  return relay::undefined;
}

// --- magicbounce ---
SV_HANDLER(Ability, MagicBounce, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (target == source || move.has_bounced || !move.has_flag(MoveFlag::Reflectable) || is_semi_invulnerable(c, target)) {
    return relay::undefined;
  }
  ActiveMove& new_move = c.new_move(move.id);
  new_move.has_bounced = true;
  new_move.prankster_boosted = false;
  use_move(c, new_move, target, {.target = source, .target_given = true});
  return relay::null;
}
SV_HANDLER(Ability, MagicBounce, onAllyTryHitSide) {
  // onAllyTryHitSide(target, source, move)
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (is_ally(target, source) || move.has_bounced || !move.has_flag(MoveFlag::Reflectable) || is_semi_invulnerable(c, target)) {
    return relay::undefined;
  }
  ActiveMove& new_move = c.new_move(move.id);
  new_move.has_bounced = true;
  new_move.prankster_boosted = false;
  use_move(c, new_move, holder(c), {.target = source, .target_given = true});
  move.has_bounced = true;
  return relay::null;
}

// --- magicguard ---
SV_HANDLER(Ability, MagicGuard, onDamage) {
  // onDamage(damage, target, source, effect)
  if (!source_effect) unported("damage with no effect, which Magic Guard asks the kind of");
  if (!source_effect.is_move()) {
    if (source_effect.is_ability()) {
      if (!source) unported("an ability's damage with no source");
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::tagged("ability: ", part::name(source_effect))});
    }
    return relay::no;
  }
  return relay::undefined;
}

// --- magician ---
SV_HANDLER(Ability, Magician, onAfterMoveSecondarySelf) {
  // onAfterMoveSecondarySelf(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const ActiveMove* move = c.event.move;
  Pokemon& p = mon(c, user);
  // `switchFlag === true`: flagged to switch, and not by a move of its own.
  if (!move || (p.switch_flag && p.switch_flag_move == Move::None) || !move->has_hit_targets || p.item != Item::None ||
      has_volatile(c.b, user, Condition::Gem) || move->id == Move::Fling || move->category == Category::Status) {
    return relay::undefined;
  }
  // speedSort(hitTargets): one target at most, so nothing is drawn.
  const Ref pokemon = move->hit_target;
  if (pokemon && pokemon != user) {
    const Item your_item = take_item(c, pokemon, user);
    if (your_item == Item::None) return relay::undefined;
    if (!set_item(c, user, your_item)) {
      mon(c, pokemon).item = your_item; // bypass setItem so we don't break choicelock or anything
      held_written(c);
      return relay::undefined;
    }
    SV_ADD(c, {part::text("-item"), part::pokemon(c.b, user), part::item(your_item), part::text("[from] ability: Magician"), part::of(c.b, pokemon)});
  }
  return relay::undefined;
}

// --- magmaarmor ---
SV_HANDLER(Ability, MagmaArmor, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status == Condition::Frz) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Magma Armor")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, MagmaArmor, onImmunity) {
  if (value.effect().is(Condition::Frz)) return relay::no;
  return relay::undefined;
}

// --- magnetpull ---
SV_HANDLER(Ability, MagnetPull, onFoeTrapPokemon) {
  // pokemon.isAdjacent(holder): in singles, any two that have not fainted.
  const Ref pokemon = t.pokemon;
  if (has_type(c, pokemon, Type::Steel) && !mon(c, pokemon).fainted && !mon(c, holder(c)).fainted) try_trap(c, pokemon, true);
  return relay::undefined;
}
SV_HANDLER(Ability, MagnetPull, onFoeMaybeTrapPokemon) {
  // onFoeMaybeTrapPokemon(pokemon, source). The turn's end also asks this
  // of every ability the foe's species could have, with no state of its own.
  const Ref pokemon = t.pokemon;
  const Ref src = source ? source : holder(c);
  if (!src || mon(c, pokemon).fainted || mon(c, src).fainted) return relay::undefined;
  if (!mon(c, pokemon).known_type || has_type(c, pokemon, Type::Steel)) mon(c, pokemon).maybe_trapped = true;
  return relay::undefined;
}

// --- marvelscale ---
SV_HANDLER(Ability, MarvelScale, onModifyDef) {
  if (mon(c, t.pokemon).status != Condition::None) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- megalauncher ---
SV_HANDLER(Ability, MegaLauncher, onBasePower) {
  if (c.event.move->has_flag(MoveFlag::Pulse)) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- merciless ---
SV_HANDLER(Ability, Merciless, onModifyCritRatio) {
  // onModifyCritRatio(critRatio, source, target): the event's source is the target.
  if (source && (mon(c, source).status == Condition::Psn || mon(c, source).status == Condition::Tox)) return relay::number(5);
  return relay::undefined;
}

// --- mimicry ---
SV_HANDLER(Ability, Mimicry, onStart) {
  SV_SINGLE(c, "TerrainChange", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Ability, Mimicry, onTerrainChange) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  TypeList types;
  switch (c.b.field.terrain) {
  case Condition::ElectricTerrain: types = types_of({Type::Electric}); break;
  case Condition::GrassyTerrain: types = types_of({Type::Grass}); break;
  case Condition::MistyTerrain: types = types_of({Type::Fairy}); break;
  case Condition::PsychicTerrain: types = types_of({Type::Psychic}); break;
  default: types = types_of({data(p.base_species).types[0], data(p.base_species).types[1]}); break;
  }
  const TypeList old_types = get_types(c, pokemon);
  if (old_types == types || !set_type(c, pokemon, types)) return relay::undefined;
  if (c.b.field.terrain != Condition::None || p.transformed) {
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("typechange"), part::types(types), part::text("[from] ability: Mimicry")});
    if (c.b.field.terrain == Condition::None) hint(c, "Transform Mimicry changes you to your original un-transformed types.");
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Mimicry")});
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text("typechange"), part::text("[silent]")});
  }
  return relay::undefined;
}

// --- mindseye ---
SV_HANDLER(Ability, MindsEye, onTryBoost) {
  // onTryBoost(boost, target, source, effect)
  const Ref target = t.pokemon;
  if (source && target == source) return relay::undefined;
  SparseBoosts b = value.boosts();
  if (b.get(ACCURACY) < 0) {
    b.remove(ACCURACY);
    if (!effect_has_secondaries(c, source_effect)) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("unboost"), part::text("accuracy"),
              part::text("[from] ability: Mind's Eye"), part::of(c.b, target)});
    }
    return relay::boosts(b);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, MindsEye, onModifyMove) {
  ActiveMove& move = *c.event.move;
  move.ignore_evasion = true;
  if (!move.ignore_immunity) move.ignore_immunity_types |= (uint32_t{1} << uint8_t(Type::Fighting)) | (uint32_t{1} << uint8_t(Type::Normal));
  return relay::undefined;
}

// --- minus, plus ---
// for (const allyActive of pokemon.allies()): singles has no ally.
SV_HANDLER(Ability, Minus, onModifySpA) { return relay::undefined; }

// --- mirrorarmor ---
SV_HANDLER(Ability, MirrorArmor, onTryBoost) {
  // onTryBoost(boost, target, source, effect)
  const Ref target = t.pokemon;
  if (!source || target == source || source_effect.is(Ability::MirrorArmor)) return relay::undefined;
  const SparseBoosts given = value.boosts();
  SparseBoosts b = given;
  for (int i = 0; i < given.n; i++) {
    const int stat = given.order[size_t(i)];
    if (given.get(stat) >= 0) continue;
    if (mon(c, target).boosts[stat] == -6) continue;
    SparseBoosts negative_boost;
    negative_boost.set(stat, given.get(stat));
    b.remove(stat);
    if (mon(c, source).hp) {
      SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, target), part::text("Mirror Armor")});
      boost(c, negative_boost, source, target, {}, true);
    }
  }
  return relay::boosts(b);
}

// --- mistysurge ---
SV_HANDLER(Ability, MistySurge, onStart) {
  set_terrain(c, Condition::MistyTerrain);
  return relay::undefined;
}

// --- moldbreaker ---
SV_HANDLER(Ability, MoldBreaker, onStart) {
  SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Mold Breaker")});
  return relay::undefined;
}
SV_HANDLER(Ability, MoldBreaker, onModifyMove) {
  c.event.move->ignore_ability = true;
  return relay::undefined;
}

// --- moody ---
SV_HANDLER(Ability, Moody, onResidual) {
  const Ref pokemon = t.pokemon;
  const Boosts& boosts = mon(c, pokemon).boosts;
  std::array<int, BOOST_STATS> stats{};
  size_t n = 0;
  SparseBoosts change;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (stat == ACCURACY || stat == EVASION) continue;
    if (boosts[stat] < 6) stats[n++] = stat;
  }
  int random_stat = -1;
  if (n) random_stat = sample(c, std::span<const int>(stats.data(), n));
  if (random_stat >= 0) change.set(random_stat, 2);
  n = 0;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (stat == ACCURACY || stat == EVASION) continue;
    if (boosts[stat] > -6 && stat != random_stat) stats[n++] = stat;
  }
  random_stat = -1;
  if (n) random_stat = sample(c, std::span<const int>(stats.data(), n));
  if (random_stat >= 0) change.set(random_stat, -1);
  boost(c, change, pokemon, pokemon);
  return relay::undefined;
}

// --- motordrive ---
SV_HANDLER(Ability, MotorDrive, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  if (target != source && c.event.move->type == Type::Electric) {
    if (!boost(c, sparse({{SPE, 1}})).truthy()) {
      SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Motor Drive")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- moxie ---
SV_HANDLER(Ability, Moxie, onSourceAfterFaint) {
  // onSourceAfterFaint(length, target, source, effect)
  if (source_effect.is_move()) boost(c, sparse({{ATK, int(value.number)}}), source);
  return relay::undefined;
}

// --- multiscale ---
SV_HANDLER(Ability, Multiscale, onSourceModifyDamage) {
  // onSourceModifyDamage(damage, source, target, move): the event's source is the target.
  if (mon(c, source).hp >= mon(c, source).maxhp) chain_modify(c, 0.5);
  return relay::undefined;
}

// --- mummy ---
SV_HANDLER(Ability, Mummy, onDamagingHit) { return spread_ability(c, t.pokemon, source, Ability::Mummy); }

// --- myceliummight ---
SV_HANDLER(Ability, MyceliumMight, onFractionalPriority) {
  if (is_status_move(*c.event.move)) return relay::number(-0.1);
  return relay::undefined;
}
SV_HANDLER(Ability, MyceliumMight, onModifyMove) {
  if (c.event.move->category == Category::Status) c.event.move->ignore_ability = true;
  return relay::undefined;
}

// --- naturalcure ---
SV_HANDLER(Ability, NaturalCure, onCheckShow) {
  // With one Pokémon a side there is nothing to hide: `side.active.length === 1`.
  return relay::undefined;
}
SV_HANDLER(Ability, NaturalCure, onSwitchOut) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.status == Condition::None) return relay::undefined;
  if (p.show_cure < 0) p.show_cure = 1;
  if (p.show_cure > 0) {
    SV_ADD(c, {part::text("-curestatus"), part::pokemon(c.b, pokemon), part::status(p.status), part::text("[from] ability: Natural Cure"),
            part::text("[silent]")});
  }
  clear_status(c, pokemon);
  if (p.show_cure <= 0) p.show_cure = -1;
  return relay::undefined;
}

// --- neuroforce ---
SV_HANDLER(Ability, Neuroforce, onModifyDamage) {
  // onModifyDamage(damage, source, target, move): the event's source is the target.
  if (c.event.move && c.event.move->hit_data_of(source).type_mod > 0) chain_modify(c, 5120, 4096);
  return relay::undefined;
}

// --- neutralizinggas ---
SV_HANDLER(Ability, NeutralizingGas, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, pokemon), part::text("Neutralizing Gas")});
  mon(c, pokemon).ability_state.ending = false; // Clear the ending flag
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref target = actives[size_t(i)];
    if (has_item(c, target, Item::AbilityShield)) {
      SV_ADD(c, {part::text("-block"), part::pokemon(c.b, target), part::text("item: Ability Shield")});
      continue;
    }
    // Can't suppress a Tatsugiri inside of Dondozo already
    if (has_volatile(c.b, target, Condition::Commanding)) continue;
    if (mon(c, target).illusion) {
      SV_SINGLE(c, "End", effect(Ability::Illusion), &mon(c, target).ability_state, on(target), pokemon, effect(Ability::NeutralizingGas));
    }
    if (has_volatile(c.b, target, Condition::SlowStart)) {
      delete_volatile(c, target, Condition::SlowStart);
      SV_ADD(c, {part::text("-end"), part::pokemon(c.b, target), part::text("Slow Start"), part::text("[silent]")});
    }
    const Ability ability = mon(c, target).ability;
    if (ability == Ability::DesolateLand || ability == Ability::PrimordialSea || ability == Ability::DeltaStream) {
      SV_SINGLE(c, "End", effect(ability), &mon(c, target).ability_state, on(target), pokemon, effect(Ability::NeutralizingGas));
    }
  }
  return relay::undefined;
}
SV_HANDLER(Ability, NeutralizingGas, onEnd) {
  const Ref src = t.pokemon;
  if (mon(c, src).transformed) return relay::undefined;
  std::array<Ref, 2> actives;
  int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    if (actives[size_t(i)] != src && has_ability(c, actives[size_t(i)], Ability::NeutralizingGas)) return relay::undefined;
  }
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, src), part::text("ability: Neutralizing Gas")});
  // Mark this pokemon's ability as ending so Pokemon#ignoringAbility skips it
  if (mon(c, src).ability_state.ending) return relay::undefined;
  mon(c, src).ability_state.ending = true;
  n = all_active(c.b, actives);
  speed_sort(c, std::span<Ref>(actives.data(), size_t(n)), [&](Ref a, Ref b) { return double(mon(c, b).speed) - double(mon(c, a).speed); });
  for (int i = 0; i < n; i++) {
    const Ref pokemon = actives[size_t(i)];
    if (pokemon == src) continue;
    Pokemon& p = mon(c, pokemon);
    if (has_flag(p.ability, AbilityFlag::Cantsuppress)) continue; // does not interact with e.g Ice Face, Zen Mode
    if (has_item(c, pokemon, Item::AbilityShield)) continue; // don't restart abilities that weren't suppressed
    // Will be suppressed by Pokemon#ignoringAbility if needed
    SV_SINGLE(c, "Start", effect(p.ability), &p.ability_state, on(pokemon));
    if (p.ability == Ability::Gluttony) p.ability_state.gluttony = false;
  }
  return relay::undefined;
}

// --- noguard ---
SV_HANDLER(Ability, NoGuard, onAnyInvulnerability) {
  // onAnyInvulnerability(target, source, move)
  if (c.event.move && (source == holder(c) || t.pokemon == holder(c))) return relay::number(0);
  return relay::undefined;
}
SV_HANDLER(Ability, NoGuard, onAnyAccuracy) {
  // onAnyAccuracy(accuracy, target, source, move)
  if (c.event.move && (source == holder(c) || t.pokemon == holder(c))) return relay::yes;
  return value;
}

// --- normalize ---
SV_HANDLER(Ability, Normalize, onModifyType) {
  // onModifyType(move, pokemon). Neither Z-Moves nor Max Moves are of Gen 9.
  ActiveMove& move = *c.event.move;
  if (!id_among(move.id, {"hiddenpower", "judgment", "multiattack", "naturalgift", "revelationdance", "struggle", "technoblast",
                          "terrainpulse", "weatherball"}) &&
      !(move.id == Move::TeraBlast && mon(c, t.pokemon).terastallized != Type::None)) {
    move.type = Type::Normal;
    move.type_changer_boosted = c.effect;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Normalize, onBasePower) {
  if (c.event.move->type_changer_boosted == c.effect) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- oblivious ---
SV_HANDLER(Ability, Oblivious, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (has_volatile(c.b, pokemon, Condition::Attract)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Oblivious")});
    remove_volatile(c, pokemon, Condition::Attract);
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text("move: Attract"), part::text("[from] ability: Oblivious")});
  }
  if (has_volatile(c.b, pokemon, Condition::Taunt)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Oblivious")});
    remove_volatile(c, pokemon, Condition::Taunt);
    // Taunt's volatile already sends the -end message when removed
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Oblivious, onImmunity) {
  if (value.effect().is(Condition::Attract)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Ability, Oblivious, onTryHit) {
  // onTryHit(pokemon, target, move)
  if (id_among(c.event.move->id, {"attract", "captivate", "taunt"})) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Oblivious")});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Oblivious, onTryBoost) { return refuse_intimidate(c, value, t.pokemon, source_effect, "[from] ability: Oblivious"); }

// --- opportunist ---
SV_HANDLER(Ability, Opportunist, onFoeAfterBoost) {
  // onFoeAfterBoost(boost, target, source, effect)
  if (source_effect.is(Ability::Opportunist) || source_effect.is(Item::MirrorHerb)) return relay::undefined;
  EffectState& state = *c.effect_state;
  if (!state.has_boosts) state.boosts = SparseBoosts{}, state.has_boosts = true;
  const SparseBoosts b = value.boosts();
  for (int i = 0; i < b.n; i++) {
    const int stat = b.order[size_t(i)];
    if (b.get(stat) > 0) state.boosts.set(stat, state.boosts.get(stat) + b.get(stat));
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Opportunist, onAnySwitchIn) {
  EffectState& state = *c.effect_state;
  if (!state.has_boosts) return relay::undefined;
  const SparseBoosts b = state.boosts;
  boost(c, b, holder(c));
  state.boosts = SparseBoosts{}, state.has_boosts = false;
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, Opportunist, onAnyAfterMega, Ability, Opportunist, onAnySwitchIn)
SV_SAME_HANDLER(Ability, Opportunist, onAnyAfterTerastallization, Ability, Opportunist, onAnySwitchIn)
SV_SAME_HANDLER(Ability, Opportunist, onAnyAfterMove, Ability, Opportunist, onAnySwitchIn)
SV_SAME_HANDLER(Ability, Opportunist, onResidual, Ability, Opportunist, onAnySwitchIn)
SV_HANDLER(Ability, Opportunist, onEnd) {
  c.effect_state->boosts = SparseBoosts{}, c.effect_state->has_boosts = false;
  return relay::undefined;
}

// --- orichalcumpulse ---
SV_HANDLER(Ability, OrichalcumPulse, onStart) {
  const Ref pokemon = t.pokemon;
  if (set_weather(c, Condition::Sunnyday).truthy()) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("Orichalcum Pulse"), part::text("[source]")});
  } else if (is_weather(c, Condition::Sunnyday)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Orichalcum Pulse")});
  }
  return relay::undefined;
}
SV_HANDLER(Ability, OrichalcumPulse, onModifyAtk) {
  const Condition weather = effective_weather(c, t.pokemon);
  if (weather == Condition::Sunnyday || weather == Condition::Desolateland) chain_modify(c, 5461, 4096);
  return relay::undefined;
}

// --- overcoat ---
SV_HANDLER(Ability, Overcoat, onImmunity) {
  const Effect type = value.effect();
  if (type.is(Condition::Sandstorm) || type.is(Condition::Hail) || type.is(Condition::Powder)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Ability, Overcoat, onTryHit) {
  // onTryHit(target, source, move)
  const Ref target = t.pokemon;
  if (c.event.move->has_flag(MoveFlag::Powder) && target != source && get_immunity(c, Condition::Powder, target)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Overcoat")});
    return relay::null;
  }
  return relay::undefined;
}

// --- overgrow ---
SV_HANDLER(Ability, Overgrow, onModifyAtk) {
  // onModifyAtk(atk, attacker, defender, move)
  const Pokemon& attacker = mon(c, t.pokemon);
  if (!c.event.move) unported("a stat asked for with no move, which Overgrow asks the type of");
  if (c.event.move->type == Type::Grass && attacker.hp <= double(attacker.maxhp) / 3) chain_modify(c, 1.5);
  return relay::undefined;
}
SV_SAME_HANDLER(Ability, Overgrow, onModifySpA, Ability, Overgrow, onModifyAtk)

// --- owntempo ---
SV_HANDLER(Ability, OwnTempo, onUpdate) {
  const Ref pokemon = t.pokemon;
  if (has_volatile(c.b, pokemon, Condition::Confusion)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Own Tempo")});
    remove_volatile(c, pokemon, Condition::Confusion);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, OwnTempo, onTryAddVolatile) {
  if (value.effect().is(Condition::Confusion)) return relay::null;
  return relay::undefined;
}
SV_HANDLER(Ability, OwnTempo, onHit) {
  // onHit(target, source, move)
  if (c.event.move && c.event.move->hit.volatile_status == Condition::Confusion) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("confusion"), part::text("[from] ability: Own Tempo")});
  }
  return relay::undefined;
}
SV_HANDLER(Ability, OwnTempo, onTryBoost) { return refuse_intimidate(c, value, t.pokemon, source_effect, "[from] ability: Own Tempo"); }

// --- parentalbond ---
SV_HANDLER(Ability, ParentalBond, onPrepareHit) {
  // onPrepareHit(source, target, move). Neither Z-Moves nor Max Moves are of Gen 9.
  ActiveMove& move = *c.event.move;
  if (move.category == Category::Status || move.multihit[0] || move.has_flag(MoveFlag::Noparentalbond) || move.has_flag(MoveFlag::Charge) ||
      move.has_flag(MoveFlag::Futuremove) || move.spread_hit) {
    return relay::undefined;
  }
  move.multihit = {2, 2};
  move.multihit_type = MultihitType::ParentalBond;
  return relay::undefined;
}
SV_HANDLER(Ability, ParentalBond, onSourceModifySecondaries) {
  // onSourceModifySecondaries(secondaries, target, source, move). Secret Power is not a move of Gen 9.
  const ActiveMove& move = *c.event.move;
  if (move.multihit_type == MultihitType::ParentalBond && id_of(move.id) == "secretpower" && move.hit_number < 2) {
    int kept = 0;
    for (int i = 0; i < c.secondaries->n; i++) {
      if (c.secondaries->list[size_t(i)].volatile_status == Condition::Flinch) c.secondaries->list[size_t(kept++)] = c.secondaries->list[size_t(i)];
    }
    c.secondaries->n = kept;
  }
  return relay::undefined;
}

// --- pastelveil ---
SV_HANDLER(Ability, PastelVeil, onStart) {
  // for (const ally of pokemon.alliesAndSelf()): the Pokémon itself, if it has HP.
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.hp && (p.status == Condition::Psn || p.status == Condition::Tox)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Pastel Veil")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, PastelVeil, onUpdate) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.status == Condition::Psn || p.status == Condition::Tox) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Pastel Veil")});
    cure_status(c, pokemon);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, PastelVeil, onAnySwitchIn) {
  // this.effect.onStart.call(this, this.effectState.target)
  return h_Ability_PastelVeil_onStart(c, value, on(holder(c)), source, source_effect);
}
SV_HANDLER(Ability, PastelVeil, onSetStatus) {
  if (!value.effect().is(Condition::Psn) && !value.effect().is(Condition::Tox)) return relay::undefined;
  if (effect_gives_status(c, source_effect)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, t.pokemon), part::text("[from] ability: Pastel Veil")});
  }
  return relay::no;
}
SV_HANDLER(Ability, PastelVeil, onAllySetStatus) {
  if (!value.effect().is(Condition::Psn) && !value.effect().is(Condition::Tox)) return relay::undefined;
  if (effect_gives_status(c, source_effect)) {
    SV_ADD(c, {part::text("-block"), part::pokemon(c.b, t.pokemon), part::text("ability: Pastel Veil"), part::of(c.b, holder(c))});
  }
  return relay::no;
}

// --- perishbody ---
SV_HANDLER(Ability, PerishBody, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (!check_move_makes_contact(c, *c.event.move, source, target) || has_volatile(c.b, source, Condition::PerishSong)) return relay::undefined;
  SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, target), part::text("Perish Body")});
  add_volatile(c, source, Condition::PerishSong);
  add_volatile(c, target, Condition::PerishSong);
  return relay::undefined;
}

// --- pickpocket ---
SV_HANDLER(Ability, Pickpocket, onAfterMoveSecondary) {
  // onAfterMoveSecondary(target, source, move)
  const Ref target = t.pokemon;
  const ActiveMove* move = c.event.move;
  if (source && source != target && move && move->has_flag(MoveFlag::Contact)) {
    Pokemon& tp = mon(c, target);
    Pokemon& sp = mon(c, source);
    if (tp.item != Item::None || tp.switch_flag || tp.force_switch_flag || (sp.switch_flag && sp.switch_flag_move == Move::None)) {
      return relay::undefined;
    }
    const Item your_item = take_item(c, source, target);
    if (your_item == Item::None) return relay::undefined;
    if (!set_item(c, target, your_item)) {
      sp.item = your_item;
      held_written(c);
      return relay::undefined;
    }
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, source), part::item(your_item), part::text("[silent]"),
            part::text("[from] ability: Pickpocket"), part::of(c.b, source)});
    SV_ADD(c, {part::text("-item"), part::pokemon(c.b, target), part::item(your_item), part::text("[from] ability: Pickpocket"), part::of(c.b, source)});
  }
  return relay::undefined;
}

// --- pickup ---
SV_HANDLER(Ability, Pickup, onResidual) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).item != Item::None) return relay::undefined;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  std::array<Ref, 2> pickup_targets;
  size_t targets = 0;
  for (int i = 0; i < n; i++) {
    const Ref target = actives[size_t(i)];
    const Pokemon& tp = mon(c, target);
    // pokemon.isAdjacent(target): another Pokémon, neither of them fainted.
    const bool adjacent = !mon(c, pokemon).fainted && !tp.fainted && target != pokemon;
    if (tp.last_item != Item::None && tp.used_item_this_turn && adjacent) pickup_targets[targets++] = target;
  }
  if (!targets) return relay::undefined;
  const Ref random_target = sample(c, std::span<const Ref>(pickup_targets.data(), targets));
  const Item item = mon(c, random_target).last_item;
  mon(c, random_target).last_item = Item::None;
  SV_ADD(c, {part::text("-item"), part::pokemon(c.b, pokemon), part::item(item), part::text("[from] ability: Pickup")});
  set_item(c, pokemon, item);
  return relay::undefined;
}

// --- pixilate ---
SV_HANDLER(Ability, Pixilate, onModifyType) {
  // onModifyType(move, pokemon). Neither Z-Moves nor Max Moves are of Gen 9.
  ActiveMove& move = *c.event.move;
  if (move.type == Type::Normal &&
      !id_among(move.id, {"judgment", "multiattack", "naturalgift", "revelationdance", "technoblast", "terrainpulse", "weatherball"}) &&
      !(move.id == Move::TeraBlast && mon(c, t.pokemon).terastallized != Type::None)) {
    move.type = Type::Fairy;
    move.type_changer_boosted = c.effect;
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Pixilate, onBasePower) {
  if (c.event.move->type_changer_boosted == c.effect) chain_modify(c, 4915, 4096);
  return relay::undefined;
}

// --- plus ---
// for (const allyActive of pokemon.allies()): singles has no ally.
SV_HANDLER(Ability, Plus, onModifySpA) { return relay::undefined; }

// --- poisonheal ---
SV_HANDLER(Ability, PoisonHeal, onDamage) {
  // onDamage(damage, target, source, effect)
  if (source_effect.is(Condition::Psn) || source_effect.is(Condition::Tox)) {
    heal(c, double(mon(c, t.pokemon).base_maxhp) / 8);
    return relay::no;
  }
  return relay::undefined;
}

// --- poisonpoint ---
SV_HANDLER(Ability, PoisonPoint, onDamagingHit) {
  // onDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  if (check_move_makes_contact(c, *c.event.move, source, target)) {
    if (random_chance(c, 3, 10)) try_set_status(c, source, Condition::Psn, target);
  }
  return relay::undefined;
}

// --- poisonpuppeteer ---
SV_HANDLER(Ability, PoisonPuppeteer, onAnyAfterSetStatus) {
  // onAnyAfterSetStatus(status, target, source, effect)
  const Ref target = t.pokemon;
  if (mon(c, source).base_species != Species::Pecharunt) return relay::undefined;
  if (source != holder(c) || target == source || !source_effect.is_move()) return relay::undefined;
  if (value.effect().is(Condition::Psn) || value.effect().is(Condition::Tox)) add_volatile(c, target, Condition::Confusion);
  return relay::undefined;
}

// --- poisontouch ---
SV_HANDLER(Ability, PoisonTouch, onSourceDamagingHit) {
  // onSourceDamagingHit(damage, target, source, move)
  const Ref target = t.pokemon;
  // Despite not being a secondary, Shield Dust / Covert Cloak block Poison Touch's effect
  if (has_ability(c, target, Ability::ShieldDust) || has_item(c, target, Item::CovertCloak)) return relay::undefined;
  // checkMoveMakesContact(move, target, source): the Pokémon hit is given as the attacker.
  if (check_move_makes_contact(c, *c.event.move, target, source)) {
    if (random_chance(c, 3, 10)) try_set_status(c, target, Condition::Psn, source);
  }
  return relay::undefined;
}

// --- powerconstruct ---
SV_HANDLER(Ability, PowerConstruct, onResidual) {
  // if (pokemon.baseSpecies.baseSpecies !== 'Zygarde' ...) return: Gen 9 has no Zygarde.
  return relay::undefined;
}

// --- powerofalchemy ---
SV_HANDLER(Ability, PowerOfAlchemy, onAllyFaint) {
  // An ally's faint, which singles never has: a Pokémon that fainted is no ally of itself.
  const Ref owner = holder(c);
  if (!mon(c, owner).hp) return relay::undefined;
  const Ability ability = mon(c, t.pokemon).ability;
  if (has_flag(ability, AbilityFlag::Noreceiver) || ability == Ability::NoAbility) return relay::undefined;
  set_ability(c, owner, ability, t.pokemon);
  return relay::undefined;
}

// --- powerspot ---
SV_HANDLER(Ability, PowerSpot, onAllyBasePower) {
  // onAllyBasePower(basePower, attacker, defender, move)
  if (t.pokemon != holder(c)) chain_modify(c, 5325, 4096);
  return relay::undefined;
}

// --- prankster ---
SV_HANDLER(Ability, Prankster, onModifyPriority) {
  // onModifyPriority(priority, pokemon, target, move)
  if (c.event.move && is_status_move(*c.event.move)) {
    c.event.move->prankster_boosted = true;
    return relay::number(value.number + 1);
  }
  return relay::undefined;
}

// --- pressure ---
SV_HANDLER(Ability, Pressure, onStart) {
  SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, t.pokemon), part::text("Pressure")});
  return relay::undefined;
}
SV_HANDLER(Ability, Pressure, onDeductPP) {
  // onDeductPP(target, source)
  if (is_ally(t.pokemon, source)) return relay::undefined;
  return relay::number(1);
}

// --- primordialsea ---
SV_HANDLER(Ability, PrimordialSea, onStart) {
  set_weather(c, Condition::Primordialsea);
  return relay::undefined;
}
SV_HANDLER(Ability, PrimordialSea, onAnySetWeather) {
  // onAnySetWeather(target, source, weather): the weather is the event's effect.
  const bool strong = source_effect.is(Condition::Desolateland) || source_effect.is(Condition::Primordialsea) || source_effect.is(Condition::Deltastream);
  if (c.b.field.weather == Condition::Primordialsea && !strong) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Ability, PrimordialSea, onEnd) {
  const Ref pokemon = t.pokemon;
  if (c.b.field.weather_state.source != pokemon) return relay::undefined;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref target = actives[size_t(i)];
    if (target == pokemon) continue;
    if (has_ability(c, target, Ability::PrimordialSea)) {
      c.b.field.weather_state.source = target;
      return relay::undefined;
    }
  }
  clear_weather(c);
  return relay::undefined;
}

// --- prismarmor ---
SV_HANDLER(Ability, PrismArmor, onSourceModifyDamage) {
  // onSourceModifyDamage(damage, source, target, move): the event's source is the target.
  if (c.event.move->hit_data_of(source).type_mod > 0) chain_modify(c, 0.75);
  return relay::undefined;
}

// --- propellertail ---
SV_HANDLER(Ability, PropellerTail, onModifyMove) {
  // The target is always redirected back to the original target
  c.event.move->tracks_target = c.event.move->target != Target::Scripted;
  return relay::undefined;
}

// --- protean ---
SV_HANDLER(Ability, Protean, onPrepareHit) {
  // onPrepareHit(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const ActiveMove& move = *c.event.move;
  if (c.effect_state->protean) return relay::undefined;
  if (move.has_bounced || move.has_flag(MoveFlag::Futuremove) || id_of(move.source_effect) == "snatch" || move.calls_move) return relay::undefined;
  const Type type = move.type;
  const TypeList types = get_types(c, user);
  if (type != Type::None && type != Type::Unknown && !(types.n == 1 && types.list[0] == type)) {
    if (!set_type(c, user, types_of({type}))) return relay::undefined;
    c.effect_state->protean = true;
    SV_ADD(c, {part::text("-start"), part::pokemon(c.b, user), part::text("typechange"), part::type(type), part::text("[from] ability: Protean")});
  }
  return relay::undefined;
}

// --- protosynthesis ---
SV_HANDLER(Ability, Protosynthesis, onStart) {
  SV_SINGLE(c, "WeatherChange", c.effect, c.effect_state, on(t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Ability, Protosynthesis, onWeatherChange) {
  const Ref pokemon = t.pokemon;
  // Protosynthesis is not affected by Utility Umbrella
  if (is_weather(c, Condition::Sunnyday)) {
    add_volatile(c, pokemon, Condition::Protosynthesis);
  } else {
    const EffectState* state = volatile_state(c.b, pokemon, Condition::Protosynthesis);
    if (!(state && state->from_booster) && !is_weather(c, Condition::Sunnyday)) remove_volatile(c, pokemon, Condition::Protosynthesis);
  }
  return relay::undefined;
}
SV_HANDLER(Ability, Protosynthesis, onEnd) {
  delete_volatile(c, t.pokemon, Condition::Protosynthesis);
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Protosynthesis"), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Condition, Protosynthesis, onStart) {
  // onStart(pokemon, source, effect)
  const Ref pokemon = t.pokemon;
  if (source_effect.is(Item::BoosterEnergy)) {
    c.effect_state->from_booster = true;
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Protosynthesis"), part::text("[fromitem]")});
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("ability: Protosynthesis")});
  }
  c.effect_state->best_stat = get_best_stat(c, pokemon, false, true);
  std::string_view started = "protosynthesisatk";
  switch (c.effect_state->best_stat) {
  case Stat::Def: started = "protosynthesisdef"; break;
  case Stat::Spa: started = "protosynthesisspa"; break;
  case Stat::Spd: started = "protosynthesisspd"; break;
  case Stat::Spe: started = "protosynthesisspe"; break;
  default: break;
  }
  SV_ADD(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text(started)});
  return relay::undefined;
}
inline Relay protosynthesis_boost(Ctx& c, Ref pokemon, Stat stat) {
  if (c.effect_state->best_stat != stat || ignoring_ability(c, pokemon)) return relay::undefined;
  if (stat == Stat::Spe) chain_modify(c, 1.5);
  else chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, Protosynthesis, onModifyAtk) { return protosynthesis_boost(c, t.pokemon, Stat::Atk); }
SV_HANDLER(Condition, Protosynthesis, onModifyDef) { return protosynthesis_boost(c, t.pokemon, Stat::Def); }
SV_HANDLER(Condition, Protosynthesis, onModifySpA) { return protosynthesis_boost(c, t.pokemon, Stat::Spa); }
SV_HANDLER(Condition, Protosynthesis, onModifySpD) { return protosynthesis_boost(c, t.pokemon, Stat::Spd); }
SV_HANDLER(Condition, Protosynthesis, onModifySpe) { return protosynthesis_boost(c, t.pokemon, Stat::Spe); }
SV_HANDLER(Condition, Protosynthesis, onEnd) {
  SV_ADD(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Protosynthesis")});
  return relay::undefined;
}

} // namespace sv
