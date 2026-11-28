// The battle from its teams to its end: building it (battle.ts and
// pokemon.ts constructors), its start, the turn loop (runAction, turnLoop,
// endTurn) and the players' choices (side.ts).

#pragma once

#include "actions.hpp"
#include "callbacks.hpp"

namespace sv {

// ---------------------------------------------------------------------------
// The beginning.
// ---------------------------------------------------------------------------
// Pokemon's constructor (pokemon.ts) for the Pokémon at `r`, from its set.
inline void make_pokemon(Ctx& c, Ref r, const Set& set) {
  Pokemon& p = c.b.at(r);
  p = Pokemon{};
  p.set = set;
  p.base_species = p.species = p.details_species = set.species;
  p.level = uint8_t(std::clamp<int>(set.level, 1, MAX_LEVEL));
  p.set.level = p.level;
  const SpeciesData& species = data(set.species);
  // The set's gender, else the species' one gender, else one drawn.
  Gender gender = set.gender != Gender::Either ? set.gender : species.gender;
  if (gender == Gender::Either) gender = random(c, 2) == 0 ? Gender::Male : Gender::Female;
  p.gender = gender;
  p.happiness = set.happiness;
  for (const Move move : set.moves) {
    if (move == Move::None) continue;
    const int pp_ups = data(move).no_pp_boosts ? 0 : 3;
    const uint8_t pp = uint8_t(calculate_pp(move, pp_ups));
    p.pp_ups[p.moves] = uint8_t(pp_ups);
    p.move_slots[p.moves++] = {.id = move, .pp = pp, .maxpp = pp, .target = data(move).target};
  }
  p.base_moves = p.moves;
  p.position = r.index;
  p.base_ability = p.ability = set.ability;
  p.ability_state = init_effect_state(c.b, set.ability != Ability::None, HolderKind::Pokemon, r);
  p.item = set.item;
  p.item_state = init_effect_state(c.b, set.item != Item::None, HolderKind::Pokemon, r);
  p.status_state = init_effect_state(c.b, false);
  p.species_state = init_effect_state(c.b, true);
  p.types = types_of({species.types[0], species.types[1]});
  p.apparent_type = p.types;
  p.tera_type = set.tera_type != Type::None ? set.tera_type : species.types[0];
  p.can_terastallize = CanTera::Yes;
  clear_volatile(c, r);
  p.hp = p.maxhp;
}

// Battle.setPlayer: the side and its line. The battle starts when both are set.
inline void set_player(Ctx& c, int s, const Team& team) {
  forget_present(c);
  Side& side = c.b.sides[size_t(s)];
  side = Side{};
  side.size = team.size;
  for (uint8_t i = 0; i < team.size; i++) make_pokemon(c, {uint8_t(s), i}, team.sets[i]);
  side.pokemon_left = team.size;
  add(c, {part::text("player"), part::side(s), part::player(s), part::text(""), part::text("")});
}

// Battle's constructor (battle.ts): the game type's line. No rule of the
// format has a handler that would put it on the field.
inline void construct(Ctx& c) {
  forget_present(c);
  add(c, {part::text("gametype"), part::text("singles")});
  const FormatData& format = c.b.format_data();
  for (int i = 0; i < format.n_rules; i++) {
    const Effect rule = effect(format.rules[size_t(i)]);
    const detail::Mask& handled = detail::TABLE.of[size_t(detail::Index::index(rule))].handled;
    for (int cb = 0; cb < CALLBACKS; cb++) {
      if (!detail::test(handled, Callback(cb))) continue;
      const std::string_view name = CALLBACK_NAMES[cb];
      if (name != "onBegin" && name != "onTeamPreview" && name != "onBattleStart" && name != "onValidateRule" &&
          name != "onValidateTeam" && name != "onChangeSet" && name != "onValidateSet") {
        add_pseudo_weather(c, rule);
        break;
      }
    }
  }
}

inline void turn_loop(Ctx& c);

// Battle.start (battle.ts:1922), once both players are set.
inline void start(Ctx& c) {
  forget_present(c);
  Battle& b = c.b;
  b.started = true;
  const FormatData& format = b.format_data();
  add(c, {part::text("gen"), part::number(9)});
  add(c, {part::text("tier"), part::text(RULE_NAMES[uint8_t(format.format)].name)});
  SV_SINGLE(c, "Begin", effect(format.format), nullptr, BATTLE);
  for (int i = 0; i < format.n_rules; i++) SV_SINGLE(c, "Begin", effect(format.rules[size_t(i)]), nullptr, BATTLE);
  // runPickTeam.
  SV_SINGLE(c, "TeamPreview", effect(format.format), nullptr, BATTLE);
  for (int i = 0; i < format.n_rules; i++) SV_SINGLE(c, "TeamPreview", effect(format.rules[size_t(i)]), nullptr, BATTLE);
  add_choice(c, {.choice = Choice::Start});
  b.mid_turn = true;
  if (b.request_state == RequestState::None) turn_loop(c);
}

// ---------------------------------------------------------------------------
// The turn.
// ---------------------------------------------------------------------------
// Battle.maybeTriggerEndlessBattleClause (battle.ts:1820).
inline bool maybe_trigger_endless_battle_clause(Ctx& c, const std::array<bool, 2>& trapped, const std::array<Staleness, 2>& stale) {
  Battle& b = c.b;
  if (b.turn <= 100) return false;
  // The turn limit, which is not part of the clause, and its warnings.
  if (b.turn > 1000) {
    add(c, {part::text("message"), part::text("It is turn 1000. You have hit the turn limit!")});
    win(c, -1);
    return true;
  }
  if ((b.turn >= 500 && b.turn % 100 == 0) || (b.turn >= 900 && b.turn % 10 == 0) || b.turn >= 990) {
    const int left = 1000 - b.turn;
    if (left == 1) {
      add(c, {part::text("bigerror"), part::text("You will auto-tie if the battle doesn't end in 1 turn (on turn 1000).")});
    } else {
      add(c, {part::text("bigerror"), part::between("You will auto-tie if the battle doesn't end in ", part::number(left), " turns (on turn 1000).")});
    }
  }
  if (!b.format_data().endless_battle_clause) return false;
  if (stale[0] == Staleness::None || stale[1] == Staleness::None) return false;
  if (stale[0] != Staleness::External && stale[1] != Staleness::External) return false;
  // Whether each side can switch to one that is not stale. A trapped side
  // ends the look, so the sides after it count as unable too.
  std::array<bool, 2> can_switch_{};
  for (int s = 0; s < 2; s++) {
    if (trapped[size_t(s)]) break;
    const Side& side = b.sides[size_t(s)];
    for (int i = 0; i < side.size; i++) {
      const Pokemon& p = side.pokemon[size_t(i)];
      if (!p.fainted && !p.volatile_staleness && p.staleness == Staleness::None) can_switch_[size_t(s)] = true;
    }
  }
  if (can_switch_[0] && can_switch_[1]) return false;
  // The loser is a side whose team came with a healing berry and a way to
  // get it back. `berry` is that of the last Pokémon looked at.
  std::array<bool, 2> loses{};
  for (int s = 0; s < 2; s++) {
    const Side& side = b.sides[size_t(s)];
    bool berry = false, cycle = false;
    for (int position = 0; position < side.size && !(berry && cycle); position++) {
      const Pokemon& p = side.pokemon[index_at(side, position)];
      berry = restorative(p.set.item);
      if (p.set.ability == Ability::Harvest || p.set.ability == Ability::Pickup) cycle = true;
      for (const Move m : p.set.moves) cycle |= m == Move::Recycle;
    }
    loses[size_t(s)] = berry && cycle;
  }
  if (loses[0] != loses[1]) {
    const int loser = loses[0] ? 0 : 1;
    add(c, {part::text("-message"),
            part::player_says(loser, "'s team started with the rudimentary means to perform restorative berry-cycling and thus loses.")});
    win(c, loser ^ 1);
    return true;
  }
  if (loses[0]) {
    add(c, {part::text("-message"), part::text("Each side's team started with the rudimentary means to perform restorative berry-cycling.")});
  }
  win(c, -1);
  return true;
}

// Battle.endTurn (battle.ts:1640).
inline void end_turn(Ctx& c) {
  Battle& b = c.b;
  b.turn++;
  b.last_successful_move_this_turn = Move::None;
  std::array<bool, 2> trapped{true, true};
  std::array<Staleness, 2> stale{};
  const FormatData& format = b.format_data();
  for (uint8_t s = 0; s < 2; s++) {
    Side& side = b.sides[s];
    const Ref r = active_of(b, s);
    if (r) {
      Pokemon& p = b.at(r);
      p.move_this_turn = Move::None;
      p.newly_switched = false;
      p.move_last_turn_result = p.move_this_turn_result;
      p.move_this_turn_result = MoveResult::Undefined;
      if (b.turn != 1) {
        p.used_item_this_turn = false;
        p.stats_raised_this_turn = p.stats_lowered_this_turn = false;
        p.hurt_this_turn = -1;
      }
      p.maybe_disabled = false;
      p.maybe_locked = false;
      for (MoveSlot& slot : p.move_slots) {
        slot.disabled = Disabled::No;
        slot.disabled_source = Effect{};
      }
      SV_EVENT(c, "DisableMove", on(r));
      for (int i = 0; i < p.moves; i++) {
        const Move id = p.move_slots[size_t(i)].id;
        SV_SINGLE(c, "DisableMove", effect(id), nullptr, on(r));
        if (has_flag(id, MoveFlag::Cantusetwice) && p.last_move == id) disable_move(c, r, p.last_move);
      }
      if (get_last_attacked_by(b, r)) p.known_type = true;
      // A hit is forgotten once the Pokémon that dealt it has left.
      int kept = 0;
      for (int i = 0; i < p.n_attacked_by; i++) {
        Attacker a = p.attacked_by[size_t(i)];
        if (!b.at(a.source).is_active) continue;
        a.this_turn = false;
        p.attacked_by[size_t(kept++)] = a;
      }
      p.n_attacked_by = uint8_t(kept);
      if (p.terastallized == Type::None) {
        const Ref seen = p.illusion ? p.illusion : r;
        const TypeList real = get_types(c, seen, true);
        if (!(real == b.at(seen).apparent_type)) {
          add(c, {part::text("-start"), part::pokemon(b, r), part::text("typechange"), part::types(real), part::text("[silent]")});
          b.at(seen).apparent_type = real;
          if (p.added_type != Type::None) {
            add(c, {part::text("-start"), part::pokemon(b, r), part::text("typeadd"), part::type(p.added_type), part::text("[silent]")});
          }
        }
      }
      p.trapped = Trapped::No;
      p.maybe_trapped = false;
      SV_EVENT(c, "TrapPokemon", on(r));
      if (!p.known_type || get_immunity(c, Condition::Trapped, r)) SV_EVENT(c, "MaybeTrapPokemon", on(r));
      // Every ability the foe's species can have is asked whether it might
      // trap. Showdown means to skip the foe's real ability, but compares a
      // name with an id, which are never equal; so that one is asked too.
      if (const Ref foe = ally_with_hp(b, s ^ 1)) {
        const Pokemon& source = b.at(foe);
        const Species species = source.illusion ? b.at(source.illusion).species : source.species;
        for (int slot = 0; slot < 4; slot++) {
          const Ability ability = data(species).abilities[size_t(slot)];
          if (ability == Ability::None) continue;
          if (!format.obtainable_abilities) continue;
          if (slot == 2 && data(species).unreleased_hidden) continue;
          bool banned = false;
          for (int k = 0; k < format.n_banned_abilities; k++) banned |= format.banned_abilities[size_t(k)] == ability;
          if (banned) continue;
          if (p.known_type && !get_immunity(c, Condition::Trapped, r)) continue;
          SV_SINGLE(c, "FoeMaybeTrapPokemon", effect(ability), nullptr, on(r), foe);
        }
      }
      if (!p.fainted) {
        trapped[s] = p.trapped != Trapped::No;
        const Staleness staleness = p.volatile_staleness ? Staleness::External : p.staleness;
        if (staleness != Staleness::None) stale[s] = stale[s] == Staleness::External ? stale[s] : staleness;
        p.active_turns++;
      }
    }
    side.fainted_last_turn = side.fainted_this_turn;
    side.fainted_this_turn = Ref{};
  }
  // Nothing is running: what was removed is forgotten.
  for (Side& side : b.sides) {
    for (int i = 0; i < side.size; i++) compact_volatiles(side.pokemon[size_t(i)]);
    compact_conditions(side.side_conditions, side.n_side_conditions);
    compact_conditions(side.slot_conditions, side.n_slot_conditions);
  }
  {
    int kept = 0;
    for (int i = 0; i < b.field.pseudo_weathers; i++) {
      if (b.field.pseudo_weather[size_t(i)].effect) b.field.pseudo_weather[size_t(kept++)] = b.field.pseudo_weather[size_t(i)];
    }
    b.field.pseudo_weathers = uint8_t(kept);
  }
  if (maybe_trigger_endless_battle_clause(c, trapped, stale)) return;
  add(c, {part::text("turn"), part::number(b.turn)});
  make_request(c, RequestState::Move);
}

// Battle.checkFainted: a fainted Pokémon whose side can replace it is
// flagged to be switched.
inline void check_fainted(Ctx& c) {
  for (int s = 0; s < 2; s++) {
    if (!can_switch(c.b, s)) continue;
    const Ref r = active_of(c.b, s);
    if (!r || !c.b.at(r).fainted) continue;
    c.b.at(r).status = Condition::Fnt;
    c.b.at(r).switch_flag = true;
  }
}

// Battle.runAction (battle.ts:2719). True when the turn stops for a request
// or the battle's end.
inline bool run_action(Ctx& c, const Action& action) {
  Battle& b = c.b;
  c.moves_in_use = 0;
  const double original_hp = action.pokemon ? b.at(action.pokemon).hp : 0;
  std::array<Ref, 2> residual_pokemon{};
  std::array<double, 2> residual_hp{};
  int n_residual = 0;
  switch (action.choice) {
  case Choice::Start: {
    for (int s = 0; s < 2; s++) {
      Side& side = b.sides[size_t(s)];
      if (side.pokemon_left) side.pokemon_left = side.size;
      add(c, {part::text("teamsize"), part::side(s), part::number(side.size)});
    }
    add(c, {part::text("start")});
    // BattleStart on the condition each Pokémon's species has, if any.
    for (uint8_t s = 0; s < 2; s++) {
      for (int position = 0; position < b.sides[s].size; position++) {
        const Ref r{s, index_at(b.sides[s], position)};
        Pokemon& p = b.at(r);
        const Condition own = p.species == Species::Zacian ? Condition::Zacian : p.species == Species::Zamazenta ? Condition::Zamazenta : Condition::None;
        if (own != Condition::None) SV_SINGLE(c, "BattleStart", effect(own), &p.species_state, on(r));
      }
    }
    for (uint8_t s = 0; s < 2; s++) {
      if (!b.sides[s].pokemon_left) unported("a side with no Pokémon");
      switch_in(c, {s, index_at(b.sides[s], 0)});
    }
    b.mid_turn = true;
    break;
  }
  case Choice::Move:
    if (!b.at(action.pokemon).is_active) return false;
    if (b.at(action.pokemon).fainted) return false;
    {
      ActiveMove& move = c.new_move(action.move);
      move.priority = action.move_priority;
      move.prankster_boosted = action.prankster_boosted;
      run_move_object(c, move, action.pokemon, action.target_loc,
                      {.source_effect = action.source_effect, .original_target = action.original_target});
    }
    break;
  case Choice::Terastallize: terastallize(c, action.pokemon); break;
  case Choice::BeforeTurnMove: {
    if (!b.at(action.pokemon).is_active) return false;
    if (b.at(action.pokemon).fainted) return false;
    const Ref target = get_target(c, action.pokemon, action.move, data(action.move).target, action.target_loc);
    if (!target) return false;
    ActiveMove& move = c.new_move(action.move);
    direct_call(c, effect(action.move), Callback::beforeTurnCallback, on(action.pokemon), target, &move);
    break;
  }
  case Choice::PriorityChargeMove: {
    if (!b.at(action.pokemon).is_active) return false;
    if (b.at(action.pokemon).fainted) return false;
    ActiveMove& move = c.new_move(action.move);
    direct_call(c, effect(action.move), Callback::priorityChargeCallback, on(action.pokemon), {}, &move);
    break;
  }
  case Choice::Event: unported("a queued event"); break;
  case Choice::Team: {
    // The Pokémon takes its place in the order the player chose.
    Side& side = b.sides[action.pokemon.side];
    if (action.index == 0) {
      for (int i = 0; i < side.size; i++) side.pokemon[size_t(i)].position = 0xFF;
    }
    b.at(action.pokemon).position = action.index;
    return false;
  }
  case Choice::InstaSwitch:
  case Choice::Switch:
    if (action.choice == Choice::Switch && b.at(action.pokemon).status != Condition::None) {
      SV_SINGLE(c, "CheckShow", effect(Ability::NaturalCure), nullptr, on(action.pokemon));
    }
    switch_in(c, action.target, action.source_effect);
    break;
  case Choice::RevivalBlessing: {
    Side& side = b.sides[action.pokemon.side];
    side.pokemon_left++;
    Pokemon& target = b.at(action.target);
    if (target.position < 1) add_choice(c, {.choice = Choice::InstaSwitch, .pokemon = action.target, .target = action.target});
    target.fainted = false;
    target.faint_queued = false;
    target.status = Condition::None;
    target.hp = 1; // so that sethp works
    set_hp(c, action.target, double(target.maxhp) / 2);
    add(c, {part::text("-heal"), part::pokemon(b, action.target), part::health(b, action.target), part::text("[from] move: Revival Blessing")});
    remove_slot_condition(c, action.pokemon.side, Condition::RevivalBlessing);
    break;
  }
  case Choice::RunSwitch: run_switch(c, action.pokemon); break;
  case Choice::BeforeTurn: each_event(c, event_of<"BeforeTurn">()); break;
  case Choice::Residual: {
    add(c, {part::text("")});
    clear_active_move(c, true);
    update_all_speeds(c);
    std::array<Ref, 2> actives;
    n_residual = all_active(b, actives);
    for (int i = 0; i < n_residual; i++) residual_pokemon[size_t(i)] = actives[size_t(i)], residual_hp[size_t(i)] = b.at(actives[size_t(i)]).hp;
    field_event(c, event_of<"Residual">());
    if (!b.ended) add(c, {part::text("upkeep")});
    break;
  }
  }

  // Phazing (Roar and the like).
  for (int s = 0; s < 2; s++) {
    const Ref r = active_of(b, s);
    if (!r || !b.at(r).force_switch_flag) continue;
    if (b.at(r).hp) drag_in(c, s);
    b.at(r).force_switch_flag = false;
  }
  clear_active_move(c);

  resolve_faints(c, false, true, true);
  if (b.ended) return true;

  if (!b.queue.size) check_fainted(c);
  const bool next_is_instaswitch = b.queue.size && b.queue.list[0].choice == Choice::InstaSwitch;
  if (action.choice != Choice::Start && !next_is_instaswitch) {
    each_event(c, event_of<"Update">());
    for (int i = 0; i < n_residual; i++) {
      SV_EVENT(c, "EmergencyExit", on(residual_pokemon[size_t(i)]), {}, {}, relay::number(residual_hp[size_t(i)]));
    }
  }
  if (action.choice == Choice::RunSwitch) SV_EVENT(c, "EmergencyExit", on(action.pokemon), {}, {}, relay::number(original_hp));

  std::array<bool, 2> switches{};
  for (int s = 0; s < 2; s++) {
    const Ref r = active_of(b, s);
    switches[size_t(s)] = r && b.at(r).switch_flag;
  }
  for (int s = 0; s < 2; s++) {
    const Ref r = active_of(b, s);
    if (switches[size_t(s)] && !can_switch(b, s)) {
      // Revival Blessing's switch is no switch: it is kept.
      if (slot_condition_state(b, s, Condition::RevivalBlessing)) continue;
      b.at(r).switch_flag = false;
      b.at(r).switch_flag_move = Move::None;
      switches[size_t(s)] = false;
    } else if (switches[size_t(s)]) {
      Pokemon& p = b.at(r);
      if (p.hp && p.switch_flag && p.switch_flag_move != Move::RevivalBlessing) {
        run_pursuit_activation(c, r);
        if (b.ended) return true;
        if (p.fainted) switches[size_t(s)] = p.switch_flag;
      }
    }
  }
  if (switches[0] || switches[1]) {
    make_request(c, RequestState::Switch);
    return true;
  }

  // Before a move, the order of what is queued is settled again.
  if (b.queue.size && b.queue.list[0].choice == Choice::Move) {
    update_all_speeds(c);
    for (int i = 0; i < b.queue.size; i++) {
      if (b.queue.list[size_t(i)].pokemon) get_action_speed(c, b.queue.list[size_t(i)]);
    }
    sort_queue(c);
  }
  return false;
}

// Battle.turnLoop (battle.ts:2997). The clock's line is not written.
inline void turn_loop(Ctx& c) {
  Battle& b = c.b;
  add(c, {part::text("")});
  b.request_state = RequestState::None;
  if (!b.mid_turn) {
    insert_choice(c, {.choice = Choice::BeforeTurn});
    add_choice(c, {.choice = Choice::Residual});
    b.mid_turn = true;
  }
  while (b.queue.size) {
    run_action(c, shift(b.queue));
    if (b.request_state != RequestState::None || b.ended) return;
  }
  end_turn(c);
  b.mid_turn = false;
  b.queue.size = 0;
}

// ---------------------------------------------------------------------------
// Choices (side.ts, battle.ts).
// ---------------------------------------------------------------------------
// Side.getChoiceIndex and isChoiceDone in singles. A side whose one Pokémon
// has nothing to do passes by itself.
inline bool is_choice_done(Battle& b, int s) {
  Side& side = b.sides[size_t(s)];
  const RequestState state = request_state(b, s);
  if (state == RequestState::None) return true;
  if (side.choice.forced_switches_left) return false;
  if (state == RequestState::TeamPreview) return side.choice.action == ChoiceState::Kind::Team && side.choice.n_team >= side.size;
  if (side.choice.action == ChoiceState::Kind::None) {
    const Pokemon& p = side.pokemon[side.active];
    bool commanding = false;
    for (int i = 0; i < p.n_volatiles; i++) commanding |= p.volatiles[size_t(i)].id == Condition::Commanding;
    const bool idle = state == RequestState::Move ? (p.fainted || commanding) : !p.switch_flag;
    if (idle) side.choice.action = ChoiceState::Kind::Pass;
  }
  return side.choice.action != ChoiceState::Kind::None;
}

// Battle.commitChoices (battle.ts): the chosen actions are queued and sorted,
// ahead of whatever the turn still had queued, and the turn goes on.
inline void commit_choices(Ctx& c) {
  forget_present(c);
  Battle& b = c.b;
  update_all_speeds(c);
  const Queue old = b.queue;
  b.queue.size = 0;
  for (uint8_t s = 0; s < 2; s++) {
    Side& side = b.sides[s];
    const ChoiceState choice = side.choice;
    const Ref active = active_of(b, s);
    switch (choice.action) {
    case ChoiceState::Kind::Team:
      for (uint8_t i = 0; i < choice.n_team; i++) {
        add_choice(c, {.choice = Choice::Team, .priority = -double(i), .pokemon = {s, choice.team[i]}, .index = i});
      }
      break;
    case ChoiceState::Kind::Switch:
    case ChoiceState::Kind::InstaSwitch:
      add_choice(c, {.choice = choice.action == ChoiceState::Kind::Switch ? Choice::Switch : Choice::InstaSwitch,
                     .pokemon = active, .target = {s, choice.target}});
      break;
    case ChoiceState::Kind::RevivalBlessing:
      add_choice(c, {.choice = Choice::RevivalBlessing, .pokemon = active, .target = {s, choice.target}});
      break;
    case ChoiceState::Kind::Move:
      add_choice(c, {.choice = Choice::Move, .pokemon = active, .move = choice.move, .target_loc = choice.target_loc,
                     .terastallize = choice.terastallize});
      break;
    case ChoiceState::Kind::Pass:
    case ChoiceState::Kind::None: break;
    }
  }
  // clearRequest.
  b.request_state = RequestState::None;
  for (int s = 0; s < 2; s++) {
    b.requests[size_t(s)] = Request{};
    clear_choice(c, s);
  }
  sort_queue(c);
  if (b.queue.size + old.size > int(b.queue.list.size())) unported("more queued actions than there is room for");
  for (int i = 0; i < old.size; i++) b.queue.list[b.queue.size++] = old.list[size_t(i)];
  turn_loop(c);
}

// What became of a choice: accepted, or refused and why. A refusal that
// changed the request has the request sent again (`[Unavailable choice]`).
struct ChoiceResult {
  enum class Error : uint8_t {
    None,
    NotYourTurn,       // Can't do anything: It's not your turn
    GameOver,          // Can't do anything: The game is over
    CantUndo,          // Can't undo: A trapping/disabling effect would cause undo to leak information
    NeedResponse,      // Can't move/switch: You need a <state> response
    NoSuchMove,        // Can't move: Your <name> doesn't have a move <n>
    MoveDisabled,      // Can't move: <name>'s <move> is disabled
    CantTerastallize,  // Can't move: <name> can't Terastallize.
    NoSuchSlot,        // Can't switch: You do not have a Pokémon in slot <n> to switch to
    SwitchToActive,    // Can't switch: You can't switch to an active Pokémon
    SwitchToFainted,   // Can't switch: You can't switch to a fainted Pokémon
    Trapped,           // Can't switch: The active Pokémon is trapped
    MustSwitch,        // Can't pass: You need to switch in a Pokémon to replace <name>
    NotFainted,        // Can't switch: You have to pass to a fainted Pokémon
    NotTeamPreview,    // Can't choose for Team Preview: You're not in a Team Preview phase
    SwitchInOnce,      // Can't switch: The Pokémon in slot <n> can only switch in once
  } error = Error::None;
  bool updated = false; // the request changed, and is sent again
  Ref pokemon;
  Move move = Move::None;
  int number = 0;
  RequestState state = RequestState::None; // what the side was asked for
  bool for_move = false;                   // NeedResponse: the choice was a move
  constexpr explicit operator bool() const { return error == Error::None; }
};

inline ChoiceResult refuse(Ctx& c, int s, ChoiceResult result) {
  c.b.sides[size_t(s)].choice.error = true;
  if (result.updated) c.b.requests[size_t(s)].update = true;
  return result;
}

// Side.chooseMove (side.ts) for the move in a place of the request's list
// (from 1; 0 is a default choice), with no target given, as singles needs none.
inline ChoiceResult choose_move(Ctx& c, int s, int number, bool terastallize_) {
  forget_present(c);
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  if (request_state(b, s) != RequestState::Move) {
    return refuse(c, s, {.error = Error::NeedResponse, .state = request_state(b, s), .for_move = true});
  }
  const Ref r = active_of(b, s);
  Pokemon& p = b.at(r);
  const bool auto_choose = number == 0;
  // chooseMove makes the request's data again.
  const Request request = get_move_request_data(c, r);
  int slot = auto_choose ? 0 : number - 1;
  if (slot < 0 || slot >= request.n_moves) return refuse(c, s, {.error = Error::NoSuchMove, .pokemon = r, .number = slot + 1});
  Move chosen = request.moves[size_t(slot)].id;
  std::array<ListedMove, MOVE_SLOTS> moves;
  const int n_moves = get_moves(c, r, moves);
  if (auto_choose) {
    for (int i = 0; i < request.n_moves; i++) {
      if (request.moves[size_t(i)].disabled) continue;
      if (i < n_moves && request.moves[size_t(i)].id == moves[size_t(i)].id && moves[size_t(i)].disabled) continue;
      chosen = request.moves[size_t(i)].id;
      slot = i;
      break;
    }
  }
  // getLockedMove() || getSemiLockedMove(): nothing in Gen 9 semi-locks.
  const Move locked = get_locked_move(c, r);
  if (locked != Move::None) {
    if (p.maybe_locked) side.choice.cant_undo = true;
    side.choice.action = ChoiceState::Kind::Move;
    side.choice.move = locked;
    // `pokemon.lastMoveTargetLoc || 0`, or the slot the volatile named after
    // the move remembers (a two-turn move's). In singles the slot only shows
    // when it is the Pokémon's own, left by a move that aims at its user
    // (Metronome calling Petal Dance): Stalwart and Propeller Tail then follow
    // the "original target" there and the Pokémon hits itself.
    side.choice.target_loc = p.last_move_target_loc;
    if (const EffectState* state = volatile_state(c.b, r, condition_of(locked)); state && state->target_loc) {
      side.choice.target_loc = state->target_loc;
    }
    return {};
  }
  if (!n_moves) {
    if (p.maybe_locked) side.choice.cant_undo = true;
    side.choice.action = ChoiceState::Kind::Move;
    side.choice.move = Move::Struggle;
    return {};
  }
  bool enabled = false;
  for (int i = 0; i < n_moves; i++) {
    if (moves[size_t(i)].id == chosen && !moves[size_t(i)].disabled) {
      enabled = true;
      break;
    }
  }
  if (!enabled) {
    // The request is corrected (updateDisabledRequest, and the first of its
    // moves with that id), and sent again if that changed anything.
    Request& sent = b.requests[size_t(s)];
    bool updated = false;
    if (p.maybe_locked) p.maybe_locked = sent.maybe_locked = false, updated = true;
    bool all_disabled = true;
    for (int i = 0; i < sent.n_moves; i++) all_disabled &= sent.moves[size_t(i)].disabled || sent.moves[size_t(i)].id == Move::Struggle;
    if (all_disabled && sent.can_terastallize != Type::None) sent.can_terastallize = Type::None, updated = true;
    for (int i = 0; i < sent.n_moves; i++) {
      RequestMove& m = sent.moves[size_t(i)];
      if (m.id != chosen) continue;
      if (!m.disabled) m.disabled = true, updated = true;
      if (!m.has_disabled_source) m.has_disabled_source = true, updated = true;
      break;
    }
    return refuse(c, s, {.error = Error::MoveDisabled, .updated = updated, .pokemon = r, .move = chosen});
  }
  if (terastallize_ && p.can_terastallize != CanTera::Yes) return refuse(c, s, {.error = Error::CantTerastallize, .pokemon = r});
  side.choice.action = ChoiceState::Kind::Move;
  side.choice.move = chosen;
  side.choice.terastallize = terastallize_;
  if (p.maybe_disabled) side.choice.cant_undo = true;
  return {};
}

// Side.chooseSwitch (side.ts) to the Pokémon at a place of the side's list
// (from 1; 0 is a default choice).
inline ChoiceResult choose_switch(Ctx& c, int s, int number) {
  forget_present(c);
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  const RequestState state = request_state(b, s);
  if (state != RequestState::Move && state != RequestState::Switch) {
    return refuse(c, s, {.error = Error::NeedResponse, .state = state});
  }
  const Ref r = active_of(b, s);
  Pokemon& active = b.at(r);
  const bool reviving = slot_condition_state(b, s, Condition::RevivalBlessing) != nullptr;
  int position;
  if (number == 0) {
    if (state != RequestState::Switch) unported("a default switch for a move request");
    if (reviving) {
      position = 0;
      while (!side.pokemon[index_at(side, position)].fainted) position++;
    } else {
      if (!side.choice.forced_switches_left) {
        // choosePass
        if (active.switch_flag) {
          if (!side.choice.forced_passes_left) return refuse(c, s, {.error = Error::MustSwitch, .pokemon = r});
          side.choice.forced_passes_left--;
        }
        side.choice.action = ChoiceState::Kind::Pass;
        return {};
      }
      position = 1;
      while ((side.choice.switch_ins >> position & 1) || side.pokemon[index_at(side, position)].fainted) position++;
    }
  } else {
    position = number - 1;
  }
  if (position >= side.size) return refuse(c, s, {.error = Error::NoSuchSlot, .number = position + 1});
  if (position < 1 && !reviving) return refuse(c, s, {.error = Error::SwitchToActive});
  if (side.choice.switch_ins >> position & 1) return refuse(c, s, {.error = Error::SwitchInOnce, .number = position + 1});
  const uint8_t target = index_at(side, position);
  if (reviving) {
    if (!side.pokemon[target].fainted) return refuse(c, s, {.error = Error::NotFainted});
    if (side.choice.forced_switches_left) side.choice.forced_switches_left--;
    active.switch_flag = false;
    active.switch_flag_move = Move::None;
    side.choice.action = ChoiceState::Kind::RevivalBlessing;
    side.choice.target = target;
    return {};
  }
  if (side.pokemon[target].fainted) return refuse(c, s, {.error = Error::SwitchToFainted});
  if (state == RequestState::Move) {
    if (active.trapped != Trapped::No) {
      Request& sent = b.requests[size_t(s)];
      bool updated = false;
      if (sent.maybe_trapped) sent.maybe_trapped = false, updated = true;
      if (!sent.trapped) sent.trapped = sent.trapped_added = true, updated = true;
      return refuse(c, s, {.error = Error::Trapped, .updated = updated});
    }
    if (active.maybe_trapped) side.choice.cant_undo = true;
    side.choice.action = ChoiceState::Kind::Switch;
  } else {
    if (!side.choice.forced_switches_left) unported("a switch too many");
    side.choice.forced_switches_left--;
    side.choice.action = ChoiceState::Kind::InstaSwitch;
  }
  side.choice.switch_ins |= uint8_t(1u << position);
  side.choice.target = target;
  return {};
}

// Side.chooseTeam (side.ts): the order of the team, as the places of the
// side's list (from 1) to come first; the rest follow in their order. An
// empty list is a default choice.
inline ChoiceResult choose_team(Ctx& c, int s, std::span<const int> numbers) {
  forget_present(c);
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  if (request_state(b, s) != RequestState::TeamPreview) return refuse(c, s, {.error = Error::NotTeamPreview});
  std::array<int, TEAM_SIZE> positions{};
  int n = 0;
  for (const int number : numbers) {
    if (n == side.size) break;
    positions[size_t(n++)] = number - 1;
  }
  for (int i = 0; i < side.size && n < side.size; i++) {
    bool there = false;
    for (int k = 0; k < n; k++) there |= positions[size_t(k)] == i;
    if (!there) positions[size_t(n++)] = i;
  }
  for (int i = 0; i < n; i++) {
    if (positions[size_t(i)] < 0 || positions[size_t(i)] >= side.size) return refuse(c, s, {.error = Error::NoSuchSlot, .number = positions[size_t(i)] + 1});
    for (int k = 0; k < i; k++) {
      if (positions[size_t(k)] == positions[size_t(i)]) unported("a team order that names a Pokémon twice");
    }
  }
  side.choice.action = ChoiceState::Kind::Team;
  side.choice.n_team = uint8_t(n);
  for (int i = 0; i < n; i++) side.choice.team[size_t(i)] = index_at(side, positions[size_t(i)]);
  return {};
}

// A choice as a player sends it: `move 2`, `move 1 terastallize`, `switch 3`,
// `team 312456`, `default`. Battle.choose and Side.choose: once every side
// is done the turn runs.
inline ChoiceResult choose(Ctx& c, int s, std::string_view input) {
  forget_present(c);
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  const RequestState state = request_state(b, s);
  if (state == RequestState::None) return refuse(c, s, {.error = b.ended ? Error::GameOver : Error::NotYourTurn});
  if (side.choice.cant_undo) return refuse(c, s, {.error = Error::CantUndo});
  clear_choice(c, s);
  const auto number_of = [](std::string_view text) {
    int n = 0;
    for (const char ch : text) {
      if (ch < '0' || ch > '9') unported("a choice that names its move or Pokémon");
      n = n * 10 + (ch - '0');
    }
    return n;
  };
  ChoiceResult result;
  if (input == "default" || input == "auto") {
    if (state == RequestState::TeamPreview) result = choose_team(c, s, {});
    else if (state == RequestState::Switch) result = choose_switch(c, s, 0);
    else result = choose_move(c, s, 0, false);
  } else if (input.starts_with("move ")) {
    std::string_view rest = input.substr(5);
    bool tera = false;
    for (const std::string_view suffix : {std::string_view(" terastallize"), std::string_view(" terastal")}) {
      if (rest.ends_with(suffix)) tera = true, rest.remove_suffix(suffix.size());
    }
    result = choose_move(c, s, number_of(rest), tera);
  } else if (input.starts_with("switch ")) {
    result = choose_switch(c, s, number_of(input.substr(7)));
  } else if (input.starts_with("team ")) {
    std::array<int, TEAM_SIZE> numbers{};
    int n = 0;
    for (const char ch : input.substr(5)) {
      if (ch == ',' || ch == ' ') continue;
      if (ch < '1' || ch > '9' || n == TEAM_SIZE) unported("a team order that is not digits");
      numbers[size_t(n++)] = ch - '0';
    }
    result = choose_team(c, s, std::span<const int>(numbers.data(), size_t(n)));
  } else {
    unported("a choice the engine does not read: " + std::string(input));
  }
  if (!result) return result;
  if (!is_choice_done(b, s)) unported("an incomplete choice");
  // allChoicesDone: without Cancel Mod a choice made cannot be undone.
  int done = 0;
  for (int i = 0; i < 2; i++) {
    if (is_choice_done(b, i)) {
      if (!b.support_cancel) b.sides[size_t(i)].choice.cant_undo = true;
      done++;
    }
  }
  if (done == 2) commit_choices(c);
  return result;
}

} // namespace sv
