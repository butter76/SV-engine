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
// (The side is new: set_player has just made it.)
inline void make_pokemon(Ctx& c, Ref r, const Set& set) {
  Pokemon& p = c.b.at(r);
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
  c.b.sides[r.side].at_position[r.index] = r.index;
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
  // A new side, made where it lies: made apart and copied in, its 30 KB
  // would be written twice. In a battle that has had no player set, the side
  // is new as it is.
  if (side.was_set) {
    std::destroy_at(&side);
    std::construct_at(&side);
  }
  side.was_set = true;
  side.size = team.size;
  for (uint8_t i = 0; i < team.size; i++) make_pokemon(c, {uint8_t(s), i}, team.sets[i]);
  side.pokemon_left = team.size;
  SV_ADD(c, {part::text("player"), part::side(s), part::player(s), part::text(""), part::text("")});
}

// Battle's constructor (battle.ts): the game type's line. No rule of the
// format has a handler that would put it on the field.
// The names under which a rule is heard only before the battle, or not by
// the battle at all: a rule with no handler but under these is not put on
// the field.
inline constexpr detail::Mask NOT_ON_THE_FIELD = [] {
  detail::Mask mask{};
  for (int cb = 0; cb < CALLBACKS; cb++) {
    const std::string_view name = CALLBACK_NAMES[cb];
    if (name == "onBegin" || name == "onTeamPreview" || name == "onBattleStart" || name == "onValidateRule" ||
        name == "onValidateTeam" || name == "onChangeSet" || name == "onValidateSet") {
      detail::set(mask, Callback(cb));
    }
  }
  return mask;
}();
inline void construct(Ctx& c) {
  forget_present(c);
  SV_ADD(c, {part::text("gametype"), part::text("singles")});
  const FormatData& format = c.b.format_data();
  for (int i = 0; i < format.n_rules; i++) {
    const Effect rule = effect(format.rules[size_t(i)]);
    const detail::Mask& handled = detail::TABLE.of[size_t(detail::Index::index(rule))].handled;
    uint64_t on_the_field = 0;
    for (size_t w = 0; w < handled.size(); w++) on_the_field |= handled[w] & ~NOT_ON_THE_FIELD[w];
    if (on_the_field) add_pseudo_weather(c, rule);
  }
}

inline void turn_loop(Ctx& c);

// Battle.start (battle.ts:1922), once both players are set.
inline void start(Ctx& c) {
  forget_present(c);
  Battle& b = c.b;
  b.started = true;
  const FormatData& format = b.format_data();
  SV_ADD(c, {part::text("gen"), part::number(9)});
  SV_ADD(c, {part::text("tier"), part::text(RULE_NAMES[uint8_t(format.format)].name)});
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
    SV_ADD(c, {part::text("message"), part::text("It is turn 1000. You have hit the turn limit!")});
    win(c, -1);
    return true;
  }
  if ((b.turn >= 500 && b.turn % 100 == 0) || (b.turn >= 900 && b.turn % 10 == 0) || b.turn >= 990) {
    const int left = 1000 - b.turn;
    if (left == 1) {
      SV_ADD(c, {part::text("bigerror"), part::text("You will auto-tie if the battle doesn't end in 1 turn (on turn 1000).")});
    } else {
      SV_ADD(c, {part::text("bigerror"), part::between("You will auto-tie if the battle doesn't end in ", part::number(left), " turns (on turn 1000).")});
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
    SV_ADD(c, {part::text("-message"),
            part::player_says(loser, "'s team started with the rudimentary means to perform restorative berry-cycling and thus loses.")});
    win(c, loser ^ 1);
    return true;
  }
  if (loses[0]) {
    SV_ADD(c, {part::text("-message"), part::text("Each side's team started with the rudimentary means to perform restorative berry-cycling.")});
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
          SV_ADD(c, {part::text("-start"), part::pokemon(b, r), part::text("typechange"), part::types(real), part::text("[silent]")});
          b.at(seen).apparent_type = real;
          if (p.added_type != Type::None) {
            SV_ADD(c, {part::text("-start"), part::pokemon(b, r), part::text("typeadd"), part::type(p.added_type), part::text("[silent]")});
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
          // An ability with no such handler is asked nothing, and all that
          // is left of its turn is the Type event that getImmunity runs: with
          // nobody to hear that, nothing at all.
          if (!has(effect(ability), event_of<"FoeMaybeTrapPokemon">().on) && event_unheard(c, event_of<"Type">(), on(r))) continue;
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
  SV_ADD(c, {part::text("turn"), part::number(b.turn)});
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
    held_written(c);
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
      SV_ADD(c, {part::text("teamsize"), part::side(s), part::number(side.size)});
    }
    SV_ADD(c, {part::text("start")});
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
      side.at_position.fill(0xFF);
    }
    b.at(action.pokemon).position = action.index;
    side.at_position[action.index] = action.pokemon.index;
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
    held_written(c);
    target.hp = 1; // so that sethp works
    set_hp(c, action.target, double(target.maxhp) / 2);
    SV_ADD(c, {part::text("-heal"), part::pokemon(b, action.target), part::health(b, action.target), part::text("[from] move: Revival Blessing")});
    remove_slot_condition(c, action.pokemon.side, Condition::RevivalBlessing);
    break;
  }
  case Choice::RunSwitch: run_switch(c, action.pokemon); break;
  case Choice::BeforeTurn: each_event(c, event_of<"BeforeTurn">()); break;
  case Choice::Residual: {
    SV_ADD(c, {part::text("")});
    clear_active_move(c, true);
    update_all_speeds(c);
    std::array<Ref, 2> actives;
    n_residual = all_active(b, actives);
    for (int i = 0; i < n_residual; i++) residual_pokemon[size_t(i)] = actives[size_t(i)], residual_hp[size_t(i)] = b.at(actives[size_t(i)]).hp;
    field_event(c, event_of<"Residual">());
    if (!b.ended) SV_ADD(c, {part::text("upkeep")});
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
  SV_ADD(c, {part::text("")});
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
  Battle& b = c.b;
  update_all_speeds(c);
  // What the turn still had queued (most often nothing) is set aside.
  ResolvedQueue old;
  const int n_old = b.queue.size;
  std::copy_n(b.queue.list.begin(), n_old, old.list.begin());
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
  if (b.queue.size + n_old > int(b.queue.list.size())) unported("more queued actions than there is room for");
  for (int i = 0; i < n_old; i++) b.queue.list[b.queue.size++] = old.list[size_t(i)];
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
    NoSuchName,        // Can't switch: You do not have a Pokémon named "<text>" to switch to
    NeedSelect,        // Can't switch: You need to select a Pokémon to switch in
    TeamNoSuchSlot,    // Can't choose for Team Preview: You do not have a Pokémon in slot <n>
    TeamSwitchInOnce,  // Can't choose for Team Preview: The Pokémon in slot <n> can only switch in once
    MustMove,          // Can't pass: Your <name> must make a move (or switch)
    PassNotAsked,      // Can't pass: Not a move or switch request
    PassData,          // Unrecognized data after "pass": <text>
    ShiftNotMove,      // Can't shift: You can only shift during a move phase
    ShiftNotTriples,   // Can't shift: You can only shift to the center in triples
    TooManyChoices,    // Can't make choices: You sent choices for <n> Pokémon, but this is a singles game!
    Unrecognized,      // Unrecognized choice: <text>
    NoMoveMatching,    // Can't move: Your <name> doesn't have a move matching <id>
    InvalidTarget,     // Can't move: Invalid target for <move>
    NoTargetToChoose,  // Can't move: You can't choose a target for <move>
    Conflicting,       // Conflicting arguments for "move": <text>
    FightSafe,         // Can't move: <name>'s Fight button is known to be safe
    TestFight,         // the test fight button of a Pokémon that may be locked: no message, and the request again
  } error = Error::None;
  bool updated = false; // the request changed, and is sent again
  Ref pokemon;
  Move move = Move::None;
  int number = 0;
  bool nan = false; // the number is JavaScript's NaN (a team order with something that is no digit)
  bool silent = false; // no error is sent (TestFight)
  RequestState state = RequestState::None; // what the side was asked for
  bool for_move = false;                   // NeedResponse: the choice was a move
  constexpr explicit operator bool() const { return error == Error::None; }
};

inline ChoiceResult refuse(Ctx& c, int s, ChoiceResult result) {
  c.b.sides[size_t(s)].choice.error = true;
  if (result.updated) c.b.requests[size_t(s)].update = true;
  return result;
}

// Side.updateDisabledRequest in singles: what a refusal or an undo lets the
// player know, written into the request that was sent. True if it changed.
inline bool update_disabled_request(Battle& b, int s) {
  Pokemon& p = b.at(active_of(b, s));
  Request& sent = b.requests[size_t(s)];
  bool updated = false;
  if (p.maybe_locked) p.maybe_locked = sent.maybe_locked = false, updated = true;
  bool all_disabled = true;
  for (int i = 0; i < sent.n_moves; i++) all_disabled &= sent.moves[size_t(i)].disabled || sent.moves[size_t(i)].id == Move::Struggle;
  if (all_disabled && sent.can_terastallize != Type::None) sent.can_terastallize = Type::None, updated = true;
  return updated;
}

// A move as a player chose it.
struct MoveChoice {
  int number = 0;        // its place in the request's list, from 1
  bool literal = false;  // the number is one a player wrote: a 0 is no default choice but a move the Pokémon lacks
  bool named = false;    // chosen by its id instead
  std::string_view id;
  int target_loc = 0;    // the slot it was aimed at, or 0
  bool terastallize = false;
};

// Side.chooseMove (side.ts). With nothing but `terastallize` set it is the
// default choice.
inline ChoiceResult choose_move(Ctx& c, int s, const MoveChoice& choice) {
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  const bool terastallize_ = choice.terastallize;
  if (request_state(b, s) != RequestState::Move) {
    return refuse(c, s, {.error = Error::NeedResponse, .state = request_state(b, s), .for_move = true});
  }
  const Ref r = active_of(b, s);
  Pokemon& p = b.at(r);
  const bool auto_choose = !choice.named && choice.number == 0 && !choice.literal;
  // chooseMove makes the request's data again.
  const Request request = get_move_request_data(c, r);
  int slot = -1;
  Move chosen = Move::None;
  bool test_fight = false;
  // The kind of target the request shows for the move; a move shown bare (one
  // the Pokémon is locked into) shows none, and one found by its id is then
  // taken for a `normal` move.
  Target target_type = Target::Normal;
  bool has_target_type = true;
  if (!choice.named) {
    slot = auto_choose ? 0 : choice.number - 1;
    if (slot < 0 || slot >= request.n_moves) return refuse(c, s, {.error = Error::NoSuchMove, .pokemon = r, .number = slot + 1});
    target_type = request.moves[size_t(slot)].target;
    has_target_type = !request.moves[size_t(slot)].bare;
  } else {
    for (int i = 0; i < request.n_moves && slot < 0; i++) {
      if (id_of(request.moves[size_t(i)].id) != choice.id) continue;
      slot = i;
      target_type = request.moves[size_t(i)].bare ? Target::Normal : request.moves[size_t(i)].target;
    }
    if (slot < 0) {
      if (choice.id != "testfight") return refuse(c, s, {.error = Error::NoMoveMatching, .pokemon = r});
      test_fight = true;
    }
  }
  if (slot >= 0) chosen = request.moves[size_t(slot)].id;
  std::array<ListedMove, MOVE_SLOTS> moves;
  const int n_moves = get_moves(c, r, moves);
  if (auto_choose) {
    for (int i = 0; i < request.n_moves; i++) {
      if (request.moves[size_t(i)].disabled) continue;
      if (i < n_moves && request.moves[size_t(i)].id == moves[size_t(i)].id && moves[size_t(i)].disabled) continue;
      chosen = request.moves[size_t(i)].id;
      slot = i;
      target_type = request.moves[size_t(i)].target;
      has_target_type = !request.moves[size_t(i)].bare;
      break;
    }
  }
  // A target is only for a move that can be aimed, and must be a slot it
  // can reach: in singles the foe's, or for a move that can be used on its
  // user, its own.
  int target_loc = choice.target_loc;
  if (auto_choose || test_fight) {
    target_loc = 0;
  } else if (has_target_type && (target_type == Target::Normal || target_type == Target::Any || target_type == Target::AdjacentAlly ||
                                 target_type == Target::AdjacentAllyOrSelf || target_type == Target::AdjacentFoe)) {
    if (!valid_target_loc(target_loc, target_type)) return refuse(c, s, {.error = Error::InvalidTarget, .move = chosen});
  } else if (target_loc) {
    return refuse(c, s, {.error = Error::NoTargetToChoose, .move = chosen});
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
  if (test_fight) {
    // The Fight button of a Pokémon that may be locked into a move: the
    // request is corrected and sent again, and nothing is chosen.
    if (!p.maybe_locked) return refuse(c, s, {.error = Error::FightSafe, .pokemon = r});
    update_disabled_request(b, s);
    return refuse(c, s, {.error = Error::TestFight, .updated = true, .silent = true});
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
    bool updated = update_disabled_request(b, s);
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
  side.choice.target_loc = int8_t(target_loc);
  side.choice.terastallize = terastallize_;
  if (p.maybe_disabled) side.choice.cant_undo = true;
  return {};
}
// The move in a place of the request's list (from 1; 0 is a default choice),
// with no target given, as singles needs none.
inline ChoiceResult choose_move(Ctx& c, int s, int number, bool terastallize_) {
  return choose_move(c, s, MoveChoice{.number = number, .terastallize = terastallize_});
}

// Side.choosePass (side.ts).
inline ChoiceResult choose_pass(Ctx& c, int s) {
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  const Ref r = active_of(b, s);
  switch (request_state(b, s)) {
  case RequestState::Switch:
    if (b.at(r).switch_flag) {
      if (!side.choice.forced_passes_left) return refuse(c, s, {.error = Error::MustSwitch, .pokemon = r});
      side.choice.forced_passes_left--;
    }
    break;
  case RequestState::Move:
    if (!b.at(r).fainted && !volatile_state(b, r, Condition::Commanding)) return refuse(c, s, {.error = Error::MustMove, .pokemon = r});
    break;
  default: return refuse(c, s, {.error = Error::PassNotAsked});
  }
  side.choice.action = ChoiceState::Kind::Pass;
  return {};
}

// Side.chooseSwitch (side.ts) to the Pokémon at a place of the side's list
// (from 1; 0 is a default choice). `literal`: the number is one a player
// wrote, and a 0 is not a default choice: Showdown takes what is no place for
// a name, and has no Pokémon of that name (but see Stream::choose).
inline ChoiceResult choose_switch(Ctx& c, int s, int number, bool literal = false) {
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
  if (number == 0 && !literal) {
    if (state != RequestState::Switch) return refuse(c, s, {.error = Error::NeedSelect});
    if (reviving) {
      position = 0;
      while (!side.pokemon[index_at(side, position)].fainted) position++;
    } else {
      if (!side.choice.forced_switches_left) return choose_pass(c, s);
      position = 1;
      while ((side.choice.switch_ins >> position & 1) || side.pokemon[index_at(side, position)].fainted) position++;
    }
  } else {
    position = number - 1;
  }
  if (position < 0) return refuse(c, s, {.error = Error::NoSuchName});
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
// empty list is a default choice. NOT_A_NUMBER stands for what JavaScript's
// parseInt made nothing of.
inline constexpr int NOT_A_NUMBER = INT32_MIN;
inline ChoiceResult choose_team(Ctx& c, int s, std::span<const int> numbers) {
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  if (request_state(b, s) != RequestState::TeamPreview) return refuse(c, s, {.error = Error::NotTeamPreview});
  std::array<int, TEAM_SIZE> positions{};
  int n = 0;
  for (const int number : numbers) {
    if (n == side.size) break;
    positions[size_t(n++)] = number == NOT_A_NUMBER ? NOT_A_NUMBER : number - 1;
  }
  for (int i = 0; i < side.size && n < side.size; i++) {
    bool there = false;
    for (int k = 0; k < n; k++) there |= positions[size_t(k)] == i;
    if (!there) positions[size_t(n++)] = i;
  }
  for (int i = 0; i < n; i++) {
    const int position = positions[size_t(i)];
    if (position == NOT_A_NUMBER) return refuse(c, s, {.error = Error::TeamNoSuchSlot, .nan = true});
    if (position < 0 || position >= side.size) return refuse(c, s, {.error = Error::TeamNoSuchSlot, .number = position + 1});
    for (int k = 0; k < i; k++) {
      if (positions[size_t(k)] == position) return refuse(c, s, {.error = Error::TeamSwitchInOnce, .number = position + 1});
    }
  }
  side.choice.action = ChoiceState::Kind::Team;
  side.choice.n_team = uint8_t(n);
  for (int i = 0; i < n; i++) side.choice.team[size_t(i)] = index_at(side, positions[size_t(i)]);
  return {};
}

// Battle.undoChoice (battle.ts): the side takes its choice back. `updated`
// says the request changed and is sent again; nothing is refused but an undo
// that would tell the player something.
inline ChoiceResult undo_choice(Ctx& c, int s) {
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  const RequestState state = request_state(b, s);
  if (state == RequestState::None) return {};
  if (side.choice.cant_undo) return refuse(c, s, {.error = ChoiceResult::Error::CantUndo});
  const bool updated = state == RequestState::Move && side.choice.action == ChoiceState::Kind::Move && update_disabled_request(b, s);
  clear_choice(c, s);
  return {.updated = updated};
}

// JavaScript's parseInt of a text: spaces, a sign, then digits, or hex digits
// after `0x`; whatever follows is left. False if there is no number in it.
inline bool parse_int(std::string_view text, int64_t& value) {
  size_t at = 0;
  while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r')) at++;
  bool negative = false;
  if (at < text.size() && (text[at] == '+' || text[at] == '-')) negative = text[at++] == '-';
  int base = 10;
  if (at + 1 < text.size() && text[at] == '0' && (text[at + 1] == 'x' || text[at + 1] == 'X')) base = 16, at += 2;
  const auto digit = [&](char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (base == 16 && ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (base == 16 && ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
  };
  size_t digits = 0;
  value = 0;
  for (; at < text.size() && digit(text[at]) >= 0; at++, digits++) {
    if (digits == 15) unported("a number of sixteen digits in a choice");
    value = value * base + digit(text[at]);
  }
  if (negative) value = -value;
  return digits > 0;
}
// Showdown's toID of plain text: its letters in lower case and its digits.
inline std::string choice_id(std::string_view text) {
  std::string id;
  // What is not ASCII is dropped, but for the two letters whose lower case
  // is an ASCII letter (a dotted capital I and the Kelvin sign).
  if (text.find("\xC4\xB0") != std::string_view::npos || text.find("\xE2\x84\xAA") != std::string_view::npos) {
    unported("a choice by a name with a letter whose lower case is ASCII");
  }
  for (const char ch : text) {
    if (ch >= 'A' && ch <= 'Z') id += char(ch - 'A' + 'a');
    else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) id += ch;
  }
  return id;
}

// A choice as a player sends it: `move 2`, `move 1 terastallize`, `switch 3`,
// `team 312456`, `default`, and the rest of what Side.choose reads: a move
// by its id, a move aimed (`move 1 +1`), a Pokémon by its species, `pass`.
// Battle.choose and Side.choose: once every side is done the turn runs.
// (A Pokémon chosen by its nickname is read by Stream::choose, which has the
// nicknames.)
inline ChoiceResult choose(Ctx& c, int s, std::string_view input) {
  using Error = ChoiceResult::Error;
  Battle& b = c.b;
  Side& side = b.sides[size_t(s)];
  const RequestState state = request_state(b, s);
  if (state == RequestState::None) return refuse(c, s, {.error = b.ended ? Error::GameOver : Error::NotYourTurn});
  if (side.choice.cant_undo) return refuse(c, s, {.error = Error::CantUndo});
  clear_choice(c, s);
  // Several choices, one for each Pokémon out (a team order is one choice,
  // commas and all).
  if (!input.starts_with("team ")) {
    const int pieces = 1 + int(std::count(input.begin(), input.end(), ','));
    if (pieces > 1) return refuse(c, s, {.error = Error::TooManyChoices, .number = pieces});
  }
  const auto trim = [](std::string_view text) {
    const auto space = [](char ch) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    while (!text.empty() && space(text.back())) text.remove_suffix(1);
    return text;
  };
  const auto digits = [](std::string_view text) {
    if (text.empty()) return false;
    for (const char ch : text) {
      if (ch < '0' || ch > '9') return false;
    }
    return true;
  };
  // Utils.splitFirst(choiceString.trim(), ' '), and the data trimmed.
  const std::string_view piece = trim(input);
  const size_t space = piece.find(' ');
  const std::string_view type = piece.substr(0, space);
  std::string_view data = space == std::string_view::npos ? std::string_view() : trim(piece.substr(space + 1));
  ChoiceResult result;
  if (type == "default" || type == "auto") {
    // Side.autoChoose, whatever follows the word.
    if (state == RequestState::TeamPreview) result = choose_team(c, s, {});
    else if (state == RequestState::Switch) result = choose_switch(c, s, 0);
    else result = choose_move(c, s, 0, false);
  } else if (type == "move") {
    bool tera = false, aimed = false;
    int target_loc = 0;
    std::string id;
    while (true) {
      // A slot at the end is the target: a space, a sign or none, and 1 to 3
      // (`Conversion 2` is a move, not Conversion aimed at slot 2).
      const size_t n = data.size();
      const bool digit = n >= 2 && data[n - 1] >= '1' && data[n - 1] <= '3';
      const auto blank = [](char ch) { return ch == ' ' || ch == '\t'; };
      const bool signed_ = digit && n >= 3 && (data[n - 2] == '+' || data[n - 2] == '-') && blank(data[n - 3]);
      if (digit && (blank(data[n - 2]) || signed_) && (id = choice_id(data)) != "conversion2") {
        if (aimed) return refuse(c, s, {.error = Error::Conflicting});
        aimed = true;
        target_loc = (data[n - 1] - '0') * (data[n - 2] == '-' ? -1 : 1);
        data = trim(data.substr(0, n - 2));
      } else if (data.ends_with(" terastal") || data.ends_with(" terastallize")) {
        if (tera) return refuse(c, s, {.error = Error::Conflicting});
        tera = true;
        data.remove_suffix(data.ends_with(" terastal") ? 9 : 13);
      } else {
        break;
      }
    }
    for (const std::string_view event : {" mega", " megax", " megay", " zmove", " ultra", " dynamax", " gigantamax", " max"}) {
      if (data.ends_with(event)) unported("a move chosen with what Gen 9 lacks:" + std::string(event));
    }
    if (data.empty()) {
      result = choose_move(c, s, MoveChoice{.terastallize = tera});
    } else if (digits(data)) {
      if (data.size() > 9) unported("a number of ten digits in a choice");
      int number = 0;
      for (const char ch : data) number = number * 10 + (ch - '0');
      result = choose_move(c, s, MoveChoice{.number = number, .literal = true, .target_loc = target_loc, .terastallize = tera});
    } else {
      id = choice_id(data);
      if (id.starts_with("hiddenpower")) id = "hiddenpower";
      result = choose_move(c, s, MoveChoice{.named = true, .id = id, .target_loc = target_loc, .terastallize = tera});
    }
  } else if (type == "switch") {
    // parseInt, and failing a place a Pokémon of that species.
    int64_t number = 0;
    if (data.empty()) {
      result = choose_switch(c, s, 0);
    } else if (parse_int(data, number) && number >= 1) {
      result = choose_switch(c, s, int(std::min<int64_t>(number, 1 << 20)), true);
    } else {
      int place = 0;
      const std::string id = choice_id(data);
      for (int position = 0; position < side.size && !place; position++) {
        if (id_of(side.pokemon[index_at(side, position)].species) == id) place = position + 1;
      }
      result = choose_switch(c, s, place, true);
    }
  } else if (type == "team") {
    // parseInt of each character, or of each piece between commas.
    std::array<int, TEAM_SIZE> numbers{};
    int n = 0;
    if (data.starts_with("[")) unported("a team order in brackets");
    const auto number_of = [&](std::string_view text) {
      int64_t value = 0;
      if (!parse_int(text, value)) return NOT_A_NUMBER;
      return int(std::clamp<int64_t>(value, -(1 << 20), 1 << 20));
    };
    if (data.find(',') != std::string_view::npos) {
      for (size_t at = 0; at <= data.size() && n < TEAM_SIZE;) {
        const size_t comma = std::min(data.find(',', at), data.size());
        numbers[size_t(n++)] = number_of(data.substr(at, comma - at));
        at = comma + 1;
      }
    } else {
      for (size_t i = 0; i < data.size() && n < TEAM_SIZE; i++) {
        if (uint8_t(data[i]) >= 0x80) unported("a team order that is not ASCII");
        numbers[size_t(n++)] = data[i] >= '0' && data[i] <= '9' ? data[i] - '0' : NOT_A_NUMBER;
      }
    }
    result = choose_team(c, s, std::span<const int>(numbers.data(), size_t(n)));
  } else if (type == "pass" || type == "skip") {
    if (!data.empty()) return refuse(c, s, {.error = Error::PassData});
    result = choose_pass(c, s);
  } else if (type == "shift") {
    if (!data.empty()) unported("a shift with something after it");
    return refuse(c, s, {.error = state == RequestState::Move ? Error::ShiftNotTriples : Error::ShiftNotMove});
  } else if (type == "testfight") {
    // The word alone is `move testfight`, whatever follows it.
    result = choose_move(c, s, MoveChoice{.named = true, .id = "testfight"});
  } else {
    return refuse(c, s, {.error = Error::Unrecognized});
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
