// Handlers of the moves, and the conditions they carry (data/moves.ts), from `suckerpunch` to `the last`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// Sucker Punch and Thunderclap: the target has yet to move this turn, and
// with a move that does damage.
inline Relay target_is_about_to_attack(Ctx& c, Ref target) {
  const Action* action = will_move(c.b, target);
  // action.move: the move as it was chosen.
  if (!action || (data(action->move).category == Category::Status && id_of(action->move) != "mefirst") ||
      has_volatile(c.b, target, Condition::Mustrecharge)) {
    return relay::no;
  }
  return relay::undefined;
}

// --- suckerpunch ---
SV_HANDLER(Move, SuckerPunch, onTry) {
  // onTry(source, target): the event's target is the user.
  return target_is_about_to_attack(c, source);
}

// --- supercellslam ---
SV_HANDLER(Move, SupercellSlam, onMoveFail) {
  // onMoveFail(target, source, move): the event's source is the user.
  // `this.dex.conditions.get('Supercell Slam')` is no condition of the data:
  // Showdown makes one up with the id and the name `supercellslam`, as it
  // does `mindblown` for Mind Blown's recoil. The tables have no condition of
  // that id (tools/gen_tables.cjs lists the made-up ones by hand), so the
  // damage is dealt as `mindblown`, which no handler tells from it, and the
  // line it wrote is then named as Showdown names it.
  const size_t before = c.out.log.size();
  damage(c, double(mon(c, source).base_maxhp) / 2, source, source, effect(Condition::Mindblown));
  for (size_t i = before; i < c.out.log.size(); i++) {
    Line& line = c.out.log[i];
    if (line.n != 4 || line.parts[0].kind != Part::Kind::Text || line.parts[0].text() != "-damage") continue;
    const Part& from = line.parts[3];
    if (from.kind == Part::Kind::Fullname && Effect{from.effect_kind, from.id()}.is(Condition::Mindblown)) {
      line.parts[3] = part::text("[from] supercellslam");
    }
  }
  return relay::undefined;
}

// --- superfang ---
SV_HANDLER(Move, SuperFang, damageCallback) {
  // damageCallback(pokemon, target). getUndynamaxedHP: nothing is Dynamaxed.
  return relay::number(clamp_min(double(mon(c, source).hp) / 2, 1));
}

// --- swallow ---
SV_HANDLER(Move, Swallow, onTry) {
  // onTry(source, target, move)
  if (id_of(c.event.move->source_effect) == "snatch") return relay::undefined;
  return relay::boolean(has_volatile(c.b, t.pokemon, Condition::Stockpile));
}
SV_HANDLER(Move, Swallow, onHit) {
  const Ref pokemon = t.pokemon;
  const EffectState* stockpile = volatile_state(c.b, pokemon, Condition::Stockpile);
  const int layers = stockpile && stockpile->layers ? stockpile->layers : 1;
  static constexpr double HEAL_AMOUNT[] = {0.25, 0.5, 1};
  if (layers > 3) unported("more than three layers of Stockpile");
  const bool success = heal(c, modify(mon(c, pokemon).maxhp, HEAL_AMOUNT[layers - 1])).truthy();
  if (!success) add(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("heal")});
  remove_volatile(c, pokemon, Condition::Stockpile);
  return success ? relay::yes : relay::not_fail;
}

// --- switcheroo, trick ---
// Trick's onHit, which is Switcheroo's but for the move it names at the end
// (the `-activate` line says Trick for both).
inline Relay swap_items(Ctx& c, Ref target, Ref source, Move named) {
  ActiveMove& move = *c.event.move;
  // takeItem: undefined with no item, false when it cannot be taken.
  const bool you_had = mon(c, target).item != Item::None;
  const Item your_item = take_item(c, target, source);
  const bool i_had = mon(c, source).item != Item::None;
  const Item my_item = take_item(c, source);
  const bool yours_refused = you_had && your_item == Item::None;
  const bool mine_refused = i_had && my_item == Item::None;
  if (yours_refused || mine_refused || (your_item == Item::None && my_item == Item::None)) {
    if (your_item != Item::None) mon(c, target).item = your_item;
    if (my_item != Item::None) mon(c, source).item = my_item;
    return relay::no;
  }
  if ((my_item != Item::None &&
       !SV_SINGLE(c, "TakeItem", effect(my_item), &mon(c, source).item_state, on(target), source, move, relay::effect(effect(my_item))).truthy()) ||
      (your_item != Item::None &&
       !SV_SINGLE(c, "TakeItem", effect(your_item), &mon(c, target).item_state, on(source), target, move, relay::effect(effect(your_item)))
            .truthy())) {
    if (your_item != Item::None) mon(c, target).item = your_item;
    if (my_item != Item::None) mon(c, source).item = my_item;
    return relay::no;
  }
  add(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Trick"), part::of(c.b, target)});
  if (my_item != Item::None) {
    set_item(c, target, my_item);
    add(c, {part::text("-item"), part::pokemon(c.b, target), part::item(my_item), part::from(named)});
  } else {
    add(c, {part::text("-enditem"), part::pokemon(c.b, target), part::item(your_item), part::text("[silent]"), part::from(named)});
  }
  if (your_item != Item::None) {
    set_item(c, source, your_item);
    add(c, {part::text("-item"), part::pokemon(c.b, source), part::item(your_item), part::from(named)});
  } else {
    add(c, {part::text("-enditem"), part::pokemon(c.b, source), part::item(my_item), part::text("[silent]"), part::from(named)});
  }
  return relay::undefined;
}
SV_HANDLER(Move, Switcheroo, onTryImmunity) { return relay::boolean(!has_ability(c, t.pokemon, Ability::StickyHold)); }
SV_HANDLER(Move, Switcheroo, onHit) { return swap_items(c, t.pokemon, source, Move::Switcheroo); }

// --- synthesis ---
SV_HANDLER(Move, Synthesis, onHit) {
  const Ref pokemon = t.pokemon;
  double factor = 0.5;
  switch (effective_weather(c, pokemon)) {
  case Condition::Sunnyday:
  case Condition::Desolateland: factor = 0.667; break;
  case Condition::Raindance:
  case Condition::Primordialsea:
  case Condition::Sandstorm:
  case Condition::Hail:
  case Condition::Snowscape: factor = 0.25; break;
  default: break;
  }
  const bool success = heal(c, modify(mon(c, pokemon).maxhp, factor)).truthy();
  if (!success) {
    add(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("heal")});
    return relay::not_fail;
  }
  return relay::yes;
}

// --- syrupbomb ---
SV_HANDLER(Condition, SyrupBomb, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Syrup Bomb")});
  return relay::undefined;
}
SV_HANDLER(Condition, SyrupBomb, onUpdate) {
  const Ref src = c.effect_state->source;
  if (src && !mon(c, src).is_active) remove_volatile(c, t.pokemon, Condition::SyrupBomb);
  return relay::undefined;
}
SV_HANDLER(Condition, SyrupBomb, onResidual) {
  boost(c, sparse({{SPE, -1}}), t.pokemon, c.effect_state->source);
  return relay::undefined;
}
SV_HANDLER(Condition, SyrupBomb, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Syrup Bomb"), part::text("[silent]")});
  return relay::undefined;
}

// --- tailwind ---
SV_HANDLER(Condition, Tailwind, durationCallback) {
  // The ability Persistent is not in Gen 9.
  return relay::number(4);
}
SV_HANDLER(Condition, Tailwind, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Tailwind")});
  return relay::undefined;
}
SV_HANDLER(Condition, Tailwind, onModifySpe) {
  chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Condition, Tailwind, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("move: Tailwind")});
  return relay::undefined;
}

// --- takeheart ---
SV_HANDLER(Move, TakeHeart, onHit) {
  const bool success = boost(c, sparse({{SPA, 1}, {SPD, 1}})).truthy();
  return relay::boolean(cure_status(c, t.pokemon) || success);
}

// --- tarshot ---
SV_HANDLER(Condition, TarShot, onStart) {
  if (mon(c, t.pokemon).terastallized != Type::None) return relay::no;
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Tar Shot")});
  return relay::undefined;
}
SV_HANDLER(Condition, TarShot, onEffectiveness) {
  // onEffectiveness(typeMod, target, type, move): the type is c.event_type.
  if (c.event.move->type != Type::Fire) return relay::undefined;
  if (!t.pokemon) return relay::undefined;
  if (c.event_type != get_types(c, t.pokemon).list[0]) return relay::undefined;
  return relay::number(value.number + 1);
}

// --- taunt ---
SV_HANDLER(Condition, Taunt, onStart) {
  const Ref target = t.pokemon;
  if (mon(c, target).active_turns && !will_move(c.b, target)) c.effect_state->duration++;
  add(c, {part::text("-start"), part::pokemon(c.b, target), part::text("move: Taunt")});
  return relay::undefined;
}
SV_HANDLER(Condition, Taunt, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("move: Taunt")});
  return relay::undefined;
}
SV_HANDLER(Condition, Taunt, onDisableMove) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  for (int i = 0; i < p.moves; i++) {
    const Move id = p.move_slots[size_t(i)].id;
    if (data(id).category == Category::Status && id_of(id) != "mefirst") disable_move(c, pokemon, id);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Taunt, onBeforeMove) {
  // onBeforeMove(attacker, defender, move). No move is a Z-Move.
  const ActiveMove& move = *c.event.move;
  if (move.category == Category::Status && id_of(move.id) != "mefirst") {
    add(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Taunt"), part::move(move.id)});
    return relay::no;
  }
  return relay::undefined;
}

// --- teatime ---
SV_HANDLER(Move, Teatime, onHitField) {
  // onHitField(target, source, move)
  ActiveMove& move = *c.event.move;
  std::array<Ref, 2> actives, targets;
  const int n = all_active(c.b, actives);
  int n_targets = 0;
  for (int i = 0; i < n; i++) {
    const Ref pokemon = actives[size_t(i)];
    if (SV_EVENT(c, "Invulnerability", on(pokemon), source, move).is_false()) {
      add(c, {part::text("-miss"), part::pokemon(c.b, source), part::pokemon(c.b, pokemon)});
    } else if (SV_EVENT(c, "TryHit", on(pokemon), source, move).truthy() && data(mon(c, pokemon).item).is_berry) {
      targets[size_t(n_targets++)] = pokemon;
    }
  }
  add(c, {part::text("-fieldactivate"), part::text("move: Teatime")});
  if (!n_targets) {
    add(c, {part::text("-fail"), part::pokemon(c.b, source), part::text("move: Teatime")});
    attr_last_move(c, "[still]");
    return relay::not_fail;
  }
  for (int i = 0; i < n_targets; i++) eat_item(c, targets[size_t(i)], true);
  return relay::undefined;
}

// --- teleport ---
SV_HANDLER(Move, Teleport, onTry) { return relay::boolean(can_switch(c.b, t.pokemon.side) > 0); }

// --- temperflare ---
SV_HANDLER(Move, TemperFlare, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  if (mon(c, t.pokemon).move_last_turn_result == MoveResult::False) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- terablast ---
SV_HANDLER(Move, TeraBlast, basePowerCallback) {
  if (mon(c, t.pokemon).terastallized == Type::Stellar) return relay::number(100);
  return relay::number(c.event.move->base_power);
}
SV_HANDLER(Move, TeraBlast, onPrepareHit) {
  // onPrepareHit(target, source, move): the event's source is the user.
  const Pokemon& user = mon(c, source);
  if (user.terastallized != Type::None) attr_last_move(c, part::tagged("[anim] Tera Blast ", part::type(user.tera_type)));
  return relay::undefined;
}
SV_HANDLER(Move, TeraBlast, onModifyType) {
  // onModifyType(move, pokemon, target): the event's target is the user.
  const Pokemon& user = mon(c, t.pokemon);
  if (user.terastallized != Type::None) c.event.move->type = user.tera_type;
  return relay::undefined;
}
SV_HANDLER(Move, TeraBlast, onModifyMove) {
  const Ref pokemon = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (mon(c, pokemon).terastallized != Type::None &&
      get_stat(c, pokemon, Stat::Atk, false, true) > get_stat(c, pokemon, Stat::Spa, false, true)) {
    move.category = Category::Physical;
  }
  if (mon(c, pokemon).terastallized == Type::Stellar) {
    move.self = HitEffect{};
    move.self.present = true;
    move.self.boosts = sparse({{ATK, -1}, {SPA, -1}});
  }
  return relay::undefined;
}

// --- terastarstorm ---
SV_HANDLER(Move, TeraStarstorm, onModifyType) {
  const Ref pokemon = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (mon(c, pokemon).species == Species::TerapagosStellar) {
    move.type = Type::Stellar;
    if (mon(c, pokemon).terastallized != Type::None &&
        get_stat(c, pokemon, Stat::Atk, false, true) > get_stat(c, pokemon, Stat::Spa, false, true)) {
      move.category = Category::Physical;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Move, TeraStarstorm, onModifyMove) {
  if (mon(c, t.pokemon).species == Species::TerapagosStellar) c.event.move->target = Target::AllAdjacentFoes;
  return relay::undefined;
}

// --- terrainpulse ---
SV_HANDLER(Move, TerrainPulse, onModifyType) {
  ActiveMove& move = *c.event.move;
  if (is_grounded(c, t.pokemon) <= 0) return relay::undefined;
  switch (c.b.field.terrain) {
  case Condition::ElectricTerrain: move.type = Type::Electric; break;
  case Condition::GrassyTerrain: move.type = Type::Grass; break;
  case Condition::MistyTerrain: move.type = Type::Fairy; break;
  case Condition::PsychicTerrain: move.type = Type::Psychic; break;
  default: break;
  }
  return relay::undefined;
}
SV_HANDLER(Move, TerrainPulse, onModifyMove) {
  if (c.b.field.terrain != Condition::None && is_grounded(c, t.pokemon) > 0) c.event.move->base_power *= 2;
  return relay::undefined;
}

// --- thief ---
SV_HANDLER(Move, Thief, onAfterHit) {
  // onAfterHit(target, source, move)
  const Ref target = t.pokemon;
  if (mon(c, source).item != Item::None || has_volatile(c.b, source, Condition::Gem)) return relay::undefined;
  const Item your_item = take_item(c, target, source);
  if (your_item == Item::None) return relay::undefined;
  if (!SV_SINGLE(c, "TakeItem", effect(your_item), &mon(c, target).item_state, on(source), target, *c.event.move,
                 relay::effect(effect(your_item)))
           .truthy() ||
      !set_item(c, source, your_item)) {
    mon(c, target).item = your_item;
    return relay::undefined;
  }
  add(c, {part::text("-enditem"), part::pokemon(c.b, target), part::item(your_item), part::text("[silent]"), part::text("[from] move: Thief"),
          part::of(c.b, source)});
  add(c, {part::text("-item"), part::pokemon(c.b, source), part::item(your_item), part::text("[from] move: Thief"), part::of(c.b, target)});
  return relay::undefined;
}

// --- throatchop ---
SV_HANDLER(Move, ThroatChop, secondaryOnHit) {
  add_volatile(c, t.pokemon, Condition::ThroatChop);
  return relay::undefined;
}
SV_HANDLER(Condition, ThroatChop, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Throat Chop"), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Condition, ThroatChop, onDisableMove) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  for (int i = 0; i < p.moves; i++) {
    const Move id = p.move_slots[size_t(i)].id;
    if (has_flag(id, MoveFlag::Sound)) disable_move(c, pokemon, id);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ThroatChop, onBeforeMove) {
  // No move is Z- or Max-powered.
  if (c.event.move->has_flag(MoveFlag::Sound)) {
    add(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Throat Chop")});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ThroatChop, onModifyMove) {
  // onModifyMove(move, pokemon, target)
  if (c.event.move->has_flag(MoveFlag::Sound)) {
    add(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("move: Throat Chop")});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, ThroatChop, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Throat Chop"), part::text("[silent]")});
  return relay::undefined;
}

// --- thunder ---
SV_HANDLER(Move, Thunder, onModifyMove) {
  // onModifyMove(move, pokemon, target): the event's source is the target.
  if (!source) return relay::undefined;
  switch (effective_weather(c, source)) {
  case Condition::Raindance:
  case Condition::Primordialsea: c.event.move->accuracy = 0; break; // true
  case Condition::Sunnyday:
  case Condition::Desolateland: c.event.move->accuracy = 50; break;
  default: break;
  }
  return relay::undefined;
}

// --- thunderclap ---
SV_HANDLER(Move, Thunderclap, onTry) { return target_is_about_to_attack(c, source); }

// --- tidyup ---
SV_HANDLER(Move, TidyUp, onHit) {
  const Ref pokemon = t.pokemon;
  bool success = false;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    if (remove_volatile(c, actives[size_t(i)], Condition::Substitute)) success = true;
  }
  // (G-Max Steelsurge is not in Gen 9.)
  static constexpr Condition REMOVE_ALL[] = {Condition::Spikes, Condition::ToxicSpikes, Condition::StealthRock, Condition::StickyWeb};
  // [pokemon.side, ...pokemon.side.foeSidesWithConditions()]
  for (const int side : {int(pokemon.side), int(pokemon.side ^ 1)}) {
    for (const Condition side_condition : REMOVE_ALL) {
      if (remove_side_condition(c, side, side_condition)) {
        add(c, {part::text("-sideend"), part::side_name(side), part::name(effect(side_condition))});
        success = true;
      }
    }
  }
  if (success) add(c, {part::text("-activate"), part::pokemon(c.b, pokemon), part::text("move: Tidy Up")});
  return relay::boolean(boost(c, sparse({{ATK, 1}, {SPE, 1}}), pokemon, pokemon, {}, false, true).truthy() || success);
}

// --- topsyturvy ---
SV_HANDLER(Move, TopsyTurvy, onHit) {
  Pokemon& target = mon(c, t.pokemon);
  bool success = false;
  for (int i = 0; i < BOOST_STATS; i++) {
    if (target.boosts[i] == 0) continue;
    target.boosts[i] = int8_t(-target.boosts[i]);
    success = true;
  }
  if (!success) return relay::no;
  add(c, {part::text("-invertboost"), part::pokemon(c.b, t.pokemon), part::text("[from] move: Topsy-Turvy")});
  return relay::undefined;
}

// --- torment ---
SV_HANDLER(Condition, Torment, onStart) {
  // onStart(pokemon, source, effect). Nothing is Dynamaxed, and G-Max
  // Meltdown is not in Gen 9.
  const Ref pokemon = t.pokemon;
  if (has_volatile(c.b, pokemon, Condition::Dynamax)) {
    delete_volatile(c, pokemon, Condition::Torment);
    return relay::no;
  }
  add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Torment")});
  return relay::undefined;
}
SV_HANDLER(Condition, Torment, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Torment")});
  return relay::undefined;
}
SV_HANDLER(Condition, Torment, onDisableMove) {
  const Pokemon& p = mon(c, t.pokemon);
  if (p.last_move != Move::None && p.last_move != Move::Struggle) disable_move(c, t.pokemon, p.last_move);
  return relay::undefined;
}

// --- toxicspikes ---
SV_HANDLER(Condition, ToxicSpikes, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Toxic Spikes")});
  c.effect_state->layers = 1;
  return relay::undefined;
}
SV_HANDLER(Condition, ToxicSpikes, onSideRestart) {
  if (c.effect_state->layers >= 2) return relay::no;
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Toxic Spikes")});
  c.effect_state->layers++;
  return relay::undefined;
}
SV_HANDLER(Condition, ToxicSpikes, onSwitchIn) {
  const Ref pokemon = t.pokemon;
  if (is_grounded(c, pokemon) <= 0) return relay::undefined;
  if (has_type(c, pokemon, Type::Poison)) {
    add(c, {part::text("-sideend"), part::side_name(pokemon.side), part::text("move: Toxic Spikes"), part::of(c.b, pokemon)});
    remove_side_condition(c, pokemon.side, Condition::ToxicSpikes);
  } else if (has_type(c, pokemon, Type::Steel) || has_item(c, pokemon, Item::HeavyDutyBoots)) {
    // do nothing
  } else if (c.effect_state->layers >= 2) {
    try_set_status(c, pokemon, Condition::Tox, foe_active(c.b, pokemon));
  } else {
    try_set_status(c, pokemon, Condition::Psn, foe_active(c.b, pokemon));
  }
  return relay::undefined;
}

// --- transform ---
SV_HANDLER(Move, Transform, onHit) {
  // onHit(target, pokemon)
  return relay::boolean(transform_into(c, source, t.pokemon));
}

// --- triattack ---
SV_HANDLER(Move, TriAttack, secondaryOnHit) {
  static constexpr Condition STATUSES[] = {Condition::Brn, Condition::Par, Condition::Frz};
  const Condition status = sample(c, STATUSES);
  try_set_status(c, t.pokemon, status, source);
  return relay::undefined;
}

// --- trick ---
SV_HANDLER(Move, Trick, onTryImmunity) { return relay::boolean(!has_ability(c, t.pokemon, Ability::StickyHold)); }
SV_HANDLER(Move, Trick, onHit) { return swap_items(c, t.pokemon, source, Move::Trick); }

// --- trickroom ---
SV_HANDLER(Condition, TrickRoom, durationCallback) {
  // The ability Persistent is not in Gen 9.
  return relay::number(5);
}
SV_HANDLER(Condition, TrickRoom, onFieldStart) {
  // onFieldStart(target, source)
  add(c, {part::text("-fieldstart"), part::text("move: Trick Room"), part::of(c.b, source)});
  return relay::undefined;
}
SV_HANDLER(Condition, TrickRoom, onFieldRestart) {
  remove_pseudo_weather(c, effect(Condition::TrickRoom));
  return relay::undefined;
}
SV_HANDLER(Condition, TrickRoom, onFieldEnd) {
  add(c, {part::text("-fieldend"), part::text("move: Trick Room")});
  return relay::undefined;
}

// --- tripleaxel, triplekick ---
SV_HANDLER(Move, TripleAxel, basePowerCallback) { return relay::number(20 * c.event.move->hit_number); }
SV_HANDLER(Move, TripleKick, basePowerCallback) { return relay::number(10 * c.event.move->hit_number); }

// --- upperhand ---
SV_HANDLER(Move, UpperHand, onTry) {
  // onTry(source, target)
  const Action* action = will_move(c.b, source);
  // action.move.priority: what getActionSpeed last wrote on the action's move.
  if (!action || action->move_priority <= 0.1 || data(action->move).category == Category::Status) return relay::no;
  return relay::undefined;
}

// --- uproar ---
SV_HANDLER(Move, Uproar, onTryHit) {
  // The active Pokémon of the target's side, and then the foe's.
  const Ref target = t.pokemon;
  for (const int side : {int(target.side), int(target.side ^ 1)}) {
    const Ref active = active_of(c.b, side);
    if (active && mon(c, active).status == Condition::Slp) cure_status(c, active);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Uproar, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Uproar")});
  return relay::undefined;
}
SV_HANDLER(Condition, Uproar, onResidual) {
  const Ref target = t.pokemon;
  if (has_volatile(c.b, target, Condition::ThroatChop)) {
    remove_volatile(c, target, Condition::Uproar);
    return relay::undefined;
  }
  if (mon(c, target).last_move == Move::Struggle) delete_volatile(c, target, Condition::Uproar);
  add(c, {part::text("-start"), part::pokemon(c.b, target), part::text("Uproar"), part::text("[upkeep]")});
  return relay::undefined;
}
SV_HANDLER(Condition, Uproar, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Uproar")});
  return relay::undefined;
}
SV_HANDLER(Condition, Uproar, onLockMove) { return relay::move(Move::Uproar); }
SV_HANDLER(Condition, Uproar, onAnySetStatus) {
  // onAnySetStatus(status, pokemon)
  const Ref pokemon = t.pokemon;
  if (value.effect().is(Condition::Slp)) {
    if (pokemon == holder(c)) {
      add(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("slp"), part::text("[from] Uproar"), part::text("[msg]")});
    } else {
      add(c, {part::text("-fail"), part::pokemon(c.b, pokemon), part::text("slp"), part::text("[from] Uproar")});
    }
    return relay::null;
  }
  return relay::undefined;
}

// --- venoshock ---
SV_HANDLER(Move, Venoshock, onBasePower) {
  // onBasePower(basePower, pokemon, target): the event's source is the target.
  const Condition status = mon(c, source).status;
  if (status == Condition::Psn || status == Condition::Tox) chain_modify(c, 2);
  return relay::undefined;
}

// --- waterpledge ---
SV_HANDLER(Move, WaterPledge, basePowerCallback) {
  // basePowerCallback(target, source, move)
  const ActiveMove& move = *c.event.move;
  if (move.source_effect.is(Move::FirePledge) || move.source_effect.is(Move::GrassPledge)) {
    add(c, {part::text("-combine")});
    return relay::number(150);
  }
  return relay::number(move.base_power);
}
SV_HANDLER(Move, WaterPledge, onPrepareHit) {
  // onPrepareHit(target, source, move): the event's source is the user. An
  // ally about to use another Pledge goes next; singles has no ally, and the
  // user's own action is no longer queued.
  Queue& q = c.b.queue;
  for (int i = 0; i < q.size; i++) {
    Action& action = q.list[size_t(i)];
    if (action.choice != Choice::Move) continue;
    const Ref other_move_user = action.pokemon;
    if (action.move == Move::None || !other_move_user || !mon(c, other_move_user).is_active || mon(c, other_move_user).fainted) continue;
    if (is_ally(other_move_user, source) && (action.move == Move::FirePledge || action.move == Move::GrassPledge)) {
      prioritize_action(c, &action, effect(c.event.move->id));
      add(c, {part::text("-waiting"), part::pokemon(c.b, source), part::pokemon(c.b, other_move_user)});
      return relay::null;
    }
  }
  return relay::undefined;
}
SV_HANDLER(Move, WaterPledge, onModifyMove) {
  ActiveMove& move = *c.event.move;
  if (move.source_effect.is(Move::GrassPledge)) {
    move.type = Type::Grass;
    move.force_stab = true;
    move.hit.side_condition = Condition::GrassPledge;
  }
  if (move.source_effect.is(Move::FirePledge)) {
    move.type = Type::Water;
    move.force_stab = true;
    move.self = HitEffect{};
    move.self.present = true;
    move.self.side_condition = Condition::WaterPledge;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, WaterPledge, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Water Pledge")});
  return relay::undefined;
}
SV_HANDLER(Condition, WaterPledge, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("Water Pledge")});
  return relay::undefined;
}
SV_HANDLER(Condition, WaterPledge, onModifyMove) {
  // onModifyMove(move, pokemon). (Secret Power is not in Gen 9.) A chance is
  // only ever compared with a roll below 100, so one past 255 is kept at 255.
  ActiveMove& move = *c.event.move;
  const auto doubled = [](uint8_t chance) { return uint8_t(std::min(255, chance * 2)); };
  if (move.n_secondaries && id_of(move.id) != "secretpower") {
    for (int i = 0; i < move.n_secondaries; i++) {
      HitEffect& secondary = move.secondaries[size_t(i)];
      if (has_ability(c, t.pokemon, Ability::SereneGrace) && secondary.volatile_status == Condition::Flinch) continue;
      if (secondary.chance) secondary.chance = doubled(secondary.chance);
    }
    if (move.self.present && move.self.chance) move.self.chance = doubled(move.self.chance);
  }
  return relay::undefined;
}

// --- watershuriken ---
SV_HANDLER(Move, WaterShuriken, basePowerCallback) {
  // Greninja-Ash is not in Gen 9.
  return relay::number(c.event.move->base_power);
}

// --- waterspout ---
SV_HANDLER(Move, WaterSpout, basePowerCallback) {
  const Pokemon& p = mon(c, t.pokemon);
  return relay::number(double(c.event.move->base_power) * p.hp / p.maxhp);
}

// --- weatherball ---
SV_HANDLER(Move, WeatherBall, onModifyType) {
  ActiveMove& move = *c.event.move;
  switch (effective_weather(c, t.pokemon)) {
  case Condition::Sunnyday:
  case Condition::Desolateland: move.type = Type::Fire; break;
  case Condition::Raindance:
  case Condition::Primordialsea: move.type = Type::Water; break;
  case Condition::Sandstorm: move.type = Type::Rock; break;
  case Condition::Hail:
  case Condition::Snowscape: move.type = Type::Ice; break;
  default: break;
  }
  return relay::undefined;
}
SV_HANDLER(Move, WeatherBall, onModifyMove) {
  ActiveMove& move = *c.event.move;
  switch (effective_weather(c, t.pokemon)) {
  case Condition::Sunnyday:
  case Condition::Desolateland:
  case Condition::Raindance:
  case Condition::Primordialsea:
  case Condition::Sandstorm:
  case Condition::Hail:
  case Condition::Snowscape: move.base_power *= 2; break;
  default: break;
  }
  return relay::undefined;
}

// --- wideguard ---
SV_HANDLER(Move, WideGuard, onTry) { return relay::boolean(will_act(c.b) != nullptr); }
SV_HANDLER(Move, WideGuard, onHitSide) {
  // onHitSide(side, source)
  add_volatile(c, source, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, WideGuard, onSideStart) {
  // onSideStart(target, source)
  add(c, {part::text("-singleturn"), part::pokemon(c.b, source), part::text("Wide Guard")});
  return relay::undefined;
}
SV_HANDLER(Condition, WideGuard, onTryHit) {
  // onTryHit(target, source, move)
  ActiveMove& move = *c.event.move;
  if (move.target != Target::AllAdjacent && move.target != Target::AllAdjacentFoes) return relay::undefined;
  if (check_move_bypasses_protect(c, move, source, t.pokemon)) return relay::undefined;
  add(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Wide Guard")});
  if (const EffectState* lockedmove = volatile_state(c.b, source, Condition::Lockedmove)) {
    // Outrage counter is reset
    if (lockedmove->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
  return relay::not_fail;
}

// --- wildboltstorm ---
SV_HANDLER(Move, WildboltStorm, onModifyMove) {
  // onModifyMove(move, pokemon, target): the event's source is the target.
  if (!source) return relay::undefined;
  const Condition weather = effective_weather(c, source);
  if (weather == Condition::Raindance || weather == Condition::Primordialsea) c.event.move->accuracy = 0; // true
  return relay::undefined;
}

// --- wish ---
SV_HANDLER(Condition, Wish, onStart) {
  // onStart(pokemon, source). `hp` is source.maxhp / 2, which is only ever
  // healed: heal() makes what is 1 or less 1 and drops the half of the rest.
  c.effect_state->hp = std::max(1, mon(c, source).maxhp / 2);
  c.effect_state->starting_turn = (c.b.turn - 1) & 0xFF; // getOverflowedTurnCount
  if (c.effect_state->starting_turn == 255) {
    add(c, {part::text("-hint"), part::between("In Gen 8+, Wish will never resolve when used on the ", part::number(c.b.turn), "th turn.")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Wish, onRestart) {
  if (c.effect_state->starting_turn == 255) hint(c, "A previous Wish is stuck on this slot and will never resolve.");
  return relay::no;
}
SV_HANDLER(Condition, Wish, onResidual) {
  if (((c.b.turn - 1) & 0xFF) <= c.effect_state->starting_turn) return relay::undefined;
  // getAtSlot(sourceSlot): the side has one slot.
  remove_slot_condition(c, t.pokemon.side, Condition::Wish);
  return relay::undefined;
}
SV_HANDLER(Condition, Wish, onEnd) {
  const Ref target = t.pokemon;
  const double hp = c.effect_state->hp;
  const Ref wisher = c.effect_state->source;
  if (target && !mon(c, target).fainted) {
    const Relay healed = heal(c, hp, target, target);
    if (healed.truthy()) {
      add(c, {part::text("-heal"), part::pokemon(c.b, target), part::health(c.b, target), part::text("[from] move: Wish"),
              part::tagged("[wisher] ", part::nickname(wisher))});
    }
  }
  return relay::undefined;
}

// --- wonderroom ---
SV_HANDLER(Condition, WonderRoom, durationCallback) {
  // The ability Persistent is not in Gen 9.
  return relay::number(5);
}
SV_HANDLER(Condition, WonderRoom, onModifyMove) {
  // onModifyMove(move, source, target)
  ActiveMove& move = *c.event.move;
  const Stat stat_and_boosts = move.override_offensive_stat;
  if (stat_and_boosts != Stat::Def && stat_and_boosts != Stat::Spd) return relay::undefined; // none (Hp) too
  move.override_offensive_stat = stat_and_boosts == Stat::Def ? Stat::Spd : Stat::Def;
  add(c, {part::text("-hint"), part::between("", part::move(move.id),
                                             stat_and_boosts == Stat::Def ? " uses Def boosts when Wonder Room is active."
                                                                          : " uses Sp. Def boosts when Wonder Room is active.")});
  return relay::undefined;
}
SV_HANDLER(Condition, WonderRoom, onFieldStart) {
  // onFieldStart(field, source)
  add(c, {part::text("-fieldstart"), part::text("move: Wonder Room"), part::of(c.b, source)});
  return relay::undefined;
}
SV_HANDLER(Condition, WonderRoom, onFieldRestart) {
  remove_pseudo_weather(c, effect(Condition::WonderRoom));
  return relay::undefined;
}
SV_HANDLER(Condition, WonderRoom, onFieldEnd) {
  add(c, {part::text("-fieldend"), part::text("move: Wonder Room")});
  return relay::undefined;
}

// --- worryseed ---
SV_HANDLER(Move, WorrySeed, onTryImmunity) {
  // Truant and Insomnia
  const Ability ability = mon(c, t.pokemon).ability;
  if (ability == Ability::Truant || ability == Ability::Insomnia) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, WorrySeed, onTryHit) {
  if (has_flag(mon(c, t.pokemon).ability, AbilityFlag::Cantsuppress)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, WorrySeed, onHit) {
  const Ref target = t.pokemon;
  const Relay old_ability = set_ability(c, target, Ability::Insomnia);
  if (!old_ability.truthy()) return old_ability;
  if (mon(c, target).status == Condition::Slp) cure_status(c, target);
  return relay::undefined;
}

// --- yawn ---
SV_HANDLER(Move, Yawn, onTryHit) {
  const Ref target = t.pokemon;
  if (mon(c, target).status != Condition::None || !run_status_immunity(c, target, Condition::Slp)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, Yawn, onStart) {
  // onStart(target, source)
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("move: Yawn"), part::of(c.b, source)});
  return relay::undefined;
}
SV_HANDLER(Condition, Yawn, onEnd) {
  const Ref target = t.pokemon;
  const Ref src = c.effect_state->source;
  add(c, {part::text("-end"), part::pokemon(c.b, target), part::text("move: Yawn"), part::text("[silent]")});
  try_set_status(c, target, Condition::Slp, src);
  return relay::undefined;
}

// --- telekinesis: the move is not in Gen 9, and nothing else brings it about ---
SV_HANDLER(Condition, Telekinesis, onStart) {
  const Ref target = t.pokemon;
  const Species base = data(mon(c, target).base_species).base_species;
  // (Gengar-Mega is not in Gen 9.)
  if (base == Species::Diglett || base == Species::Dugtrio || base == Species::Palossand || base == Species::Sandygast) {
    add(c, {part::text("-immune"), part::pokemon(c.b, target)});
    return relay::null;
  }
  if (has_volatile(c.b, target, Condition::SmackDown) || has_volatile(c.b, target, Condition::Ingrain)) return relay::no;
  add(c, {part::text("-start"), part::pokemon(c.b, target), part::text("Telekinesis")});
  return relay::undefined;
}
SV_HANDLER(Condition, Telekinesis, onAccuracy) {
  // onAccuracy(accuracy, target, source, move)
  if (c.event.move && c.event.move->ohko == Ohko::None) return relay::yes;
  return relay::undefined;
}
SV_HANDLER(Condition, Telekinesis, onImmunity) {
  // onImmunity(type): false for 'Ground'. The Immunity event is run for
  // statuses and the like (runStatusImmunity), never for a type, so this
  // answers nothing; being ungrounded is isGrounded's.
  return relay::undefined;
}
SV_HANDLER(Condition, Telekinesis, onUpdate) {
  // Ends for Gengar-Mega, which is not in Gen 9.
  return relay::undefined;
}
SV_HANDLER(Condition, Telekinesis, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Telekinesis")});
  return relay::undefined;
}

} // namespace sv
