// The battle's flow, function for function as Showdown's (battle.ts and
// battle-queue.ts): events over the field, boosts, damage and healing,
// faints, the action queue, the turn loop, the end of a turn and the
// requests.

#pragma once

#include <cstring>

#include "pokemon.hpp"

namespace sv {

// Battle.getAllActive: the active Pokémon, p1's first.
inline int all_active(const Battle& b, std::array<Ref, 2>& out, bool include_fainted = false) {
  int n = 0;
  for (int s = 0; s < 2; s++) {
    const Ref r = active_of(b, s);
    if (r && (include_fainted || !b.at(r).fainted)) out[size_t(n++)] = r;
  }
  return n;
}

// Battle.eachEvent (battle.ts:462): the event on each active Pokémon, the
// faster first, with a tie drawn for.
inline void each_event(Ctx& c, const EventNames& e, SourceEffect effect, bool effect_given) {
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  if (!effect_given || !effect) effect = SourceEffect(c.effect);
  speed_sort(c, std::span<Ref>(actives.data(), size_t(n)),
             [&](Ref a, Ref b) { return double(c.b.at(b).speed) - double(c.b.at(a).speed); });
  for (int i = 0; i < n; i++) run_event(c, e, on(actives[size_t(i)]), {}, effect);
  if (e.weather) each_event(c, event_of<"Update">());
}

// Whether a gathered handler's state is still the state of its effect
// (fieldEvent's expectedStateLocation).
[[gnu::always_inline]] inline bool still_there(Ctx& c, const Listener& h) {
  if (!h.state) return true;
  const Effect e = h.callback.effect;
  switch (h.state->target) {
  case HolderKind::Pokemon: {
    Pokemon& p = c.b.at(h.state->target_pokemon);
    switch (type_of(e)) {
    case EffectType::Ability: return p.ability_state.stamp == h.stamp;
    case EffectType::Item: return p.item_state.stamp == h.stamp;
    case EffectType::Status: return p.status_state.stamp == h.stamp;
    case EffectType::Pokemon: return p.species_state.stamp == h.stamp;
    default: break;
    }
    const Volatile* v = e.kind == EffectKind::Condition ? find_volatile(p, e.condition()) : nullptr;
    return v && v->state.stamp == h.stamp;
  }
  case HolderKind::Side: {
    if (h.state->is_slot_condition) return true;
    const EffectState* now = e.kind == EffectKind::Condition ? side_condition_state(c.b, h.state->target_side, e.condition()) : nullptr;
    return now && now->stamp == h.stamp;
  }
  case HolderKind::Field: {
    if (type_of(e) == EffectType::Weather) return c.b.field.weather_state.stamp == h.stamp;
    if (type_of(e) == EffectType::Terrain) return c.b.field.terrain_state.stamp == h.stamp;
    const EffectState* now = pseudo_weather_state(c.b, e);
    return now && now->stamp == h.stamp;
  }
  case HolderKind::Battle:
  case HolderKind::None: break;
  }
  return true;
}

// Battle.fieldEvent (battle.ts:489) for SwitchIn, with the Pokémon that
// switched in, and for Residual. For Residual an effect with a duration is
// gathered whether or not it has a handler, and counted down.
inline void field_event(Ctx& c, const EventNames& e, std::span<const Ref> targets) {
  const bool residual = e.residual;
  Listeners handlers;
  // What is in play tells where there is nothing to gather, but for what
  // Residual gathers by its duration.
  const Present* const known = &present(c);
  find_field_event_handlers(c, e.field, handlers, residual, {}, known);
  for (int s = 0; s < 2; s++) {
    find_side_event_handlers(c, s, e.side, handlers, residual, {}, known);
    const Ref active = active_of(c.b, s);
    if (!active) continue;
    if (e.switch_in) find_pokemon_event_handlers(c, active, e.any, handlers, false, known);
    if (!targets.empty() && std::find(targets.begin(), targets.end(), active) == targets.end()) continue;
    find_pokemon_event_handlers(c, active, e.on, handlers, residual, known);
    find_side_event_handlers(c, s, e.on, handlers, false, on(active), known);
    find_field_event_handlers(c, e.on, handlers, false, on(active), known);
    find_battle_event_handlers(c, e.on, handlers, on(active));
  }
  if (handlers.n >= 2) {
    resolve_priorities(c, handlers);
    speed_sort(c, handlers);
  }
  const EventNames& side_event = e.residual ? event_of<"SideResidual">() : e.switch_in ? event_of<"SideSwitchIn">() : e;
  const EventNames& field_event_names = e.residual ? event_of<"FieldResidual">() : e.switch_in ? event_of<"FieldSwitchIn">() : e;
  for (int i = 0; i < handlers.n; i++) {
    const Listener h = handlers.list[size_t(i)];
    const Effect he = h.callback.effect;
    if (h.holder.kind == HolderKind::Pokemon && c.b.at(h.holder.pokemon).fainted) {
      if (!(h.state && h.state->is_slot_condition)) continue;
    }
    // The state counted down is the object that was gathered. Where its place
    // has been given a new state since (a terrain set while this very step
    // runs, by a Future Sight that lands on Seed Sower), Showdown still
    // counts the old object down, and ends whatever is there now if that
    // runs out.
    int16_t gone = h.duration;
    int16_t* const duration = !h.state ? nullptr : h.state->stamp == h.stamp ? &h.state->duration : &gone;
    if (residual && h.ends && duration && *duration) {
      --*duration;
      if (!*duration) {
        // The effect ends.
        switch (h.where) {
        case Where::Status: clear_status(c, h.owner); break;
        case Where::Volatile: remove_volatile(c, h.owner, he.condition()); break;
        case Where::SlotCondition: remove_slot_condition(c, h.side, he.condition()); break;
        case Where::SideCondition: remove_side_condition(c, h.side, he.condition()); break;
        case Where::PseudoWeather: remove_pseudo_weather(c, he); break;
        case Where::Weather: clear_weather(c); break;
        case Where::Terrain: clear_terrain(c); break;
        case Where::Ability:
        case Where::Item:
        case Where::Species:
        case Where::Format:
        case Where::None: unported("an ability or item running out"); break;
        }
        if (c.b.ended) return;
        continue;
      }
    }
    if (!still_there(c, h)) continue;
    const EventNames* names = &e;
    Callback name = e.on;
    if (h.holder.kind == HolderKind::Side) names = &side_event, name = e.side;
    if (h.holder.kind == HolderKind::Field) names = &field_event_names, name = e.field;
    if (h.callback) single_event(c, *names, name, he, h.state, h.holder, {}, {}, relay::undefined, h.callback);
    resolve_faints(c);
    if (c.b.ended) return;
  }
}

// ---------------------------------------------------------------------------
// Boosts, damage and healing.
// ---------------------------------------------------------------------------
// An effect's ActiveMove, when the effect given is the move in use.
inline void default_event_args(Ctx& c, Ref& target, Ref& source, SourceEffect& effect) {
  if (!target && c.event.target.is_pokemon()) target = c.event.target.pokemon;
  if (!source) source = c.event.source;
  if (!effect) {
    effect = SourceEffect(c.effect);
    if (c.effect.is_move() && c.active_move && c.active_move->id == c.effect.move()) effect.move = c.active_move;
  }
}

// Battle.boost (battle.ts): null when nothing changed, true when something
// did; 0 or false when it could not be tried.
inline Relay boost(Ctx& c, const SparseBoosts& given, Ref target, Ref source, SourceEffect effect, bool is_secondary, bool is_self) {
  default_event_args(c, target, source, effect);
  if (!target || !c.b.at(target).hp) return relay::number(0);
  Pokemon& p = c.b.at(target);
  if (!p.is_active) return relay::no;
  if (!foe_pokemon_left(c.b, target.side)) return relay::no;
  SparseBoosts boosts = SV_EVENT(c, "ChangeBoost", on(target), source, effect, relay::boosts(given)).boosts();
  boosts = get_capped_boost(c, target, boosts);
  boosts = SV_EVENT(c, "TryBoost", on(target), source, effect, relay::boosts(boosts)).boosts();
  bool success = false;
  bool boosted = is_secondary;
  const Effect e = effect.effect;
  const std::string_view id = e ? id_of(e) : std::string_view();
  for (int i = 0; i < boosts.n; i++) {
    const int stat = boosts.order[size_t(i)];
    SparseBoosts current;
    current.set(stat, boosts.get(stat));
    int boost_by_ = boost_by(c, target, current);
    std::string_view msg = "-boost";
    if (boosts.get(stat) < 0 || p.boosts[stat] == -6) {
      msg = "-unboost";
      boost_by_ = -boost_by_;
    }
    const auto line = [&](std::initializer_list<Part> extra) {
      if (c.out.quiet) return;
      Line l = make_line({part::text(msg), part::pokemon(c.b, target), part::stat(stat), part::number(boost_by_)});
      for (const Part& x : extra) l.parts[l.n++] = x;
      c.out.log.push_back(l);
      c.out.log_lines++;
    };
    if (boost_by_) {
      success = true;
      if (id == "bellydrum" || id == "angerpoint") {
        SV_ADD(c, {part::text("-setboost"), part::pokemon(c.b, target), part::text("atk"), part::number(p.boosts.atk), part::from(e)});
      } else if (id == "zpower") {
        line({part::text("[zeffect]")});
      } else if (e.kind == EffectKind::Move && e) {
        line({});
      } else if (e.kind == EffectKind::Item && e) {
        line({part::tagged("[from] item: ", part::item(e.item()))});
      } else {
        if (e.kind == EffectKind::Ability && e && !boosted) {
          SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, target), part::ability(e.ability()), part::text("boost")});
          boosted = true;
        }
        line({});
      }
      SV_EVENT(c, "AfterEachBoost", on(target), source, effect, relay::boosts(current));
    } else if (e.kind == EffectKind::Ability && e) {
      if (is_secondary || is_self) line({});
    } else if (!is_secondary && !is_self) {
      line({});
    }
  }
  SV_EVENT(c, "AfterBoost", on(target), source, effect, relay::boosts(boosts));
  if (success) {
    for (int i = 0; i < boosts.n; i++) {
      const int v = boosts.get(boosts.order[size_t(i)]);
      if (v > 0) p.stats_raised_this_turn = true;
      if (v < 0) p.stats_lowered_this_turn = true;
    }
  }
  return success ? relay::yes : relay::null;
}

// Battle.spreadDamage (battle.ts) for the one target singles has. `amount`
// is damage[i]: a number, or true, false, null or undefined; `has_target`
// is false for a target that is null or false.
inline Relay spread_damage(Ctx& c, Relay amount, bool has_target, Ref target, Ref source, SourceEffect effect, bool instafaint) {
  if (!amount.truthy_or_zero()) return amount;
  if (!has_target || !target || !c.b.at(target).hp) return relay::number(0);
  Pokemon& p = c.b.at(target);
  if (!p.is_active) return relay::no;
  const bool was_true = amount.is_true();
  const auto as_number = [](Relay r) { return r.is_number() ? r.number : 0; }; // clampIntRange of what is no number is 0
  const Effect e = effect.effect;
  const std::string_view id = e ? id_of(e) : std::string_view();
  Relay d = amount;
  if (!(d.is_number() && d.number == 0)) d = relay::number(clamp_min(as_number(d), 1));
  if (id != "strugglerecoil") {
    if (e && type_of(e) == EffectType::Weather && !run_status_immunity(c, target, e.condition())) return relay::number(0);
    d = SV_EVENT(c, "Damage", on(target), source, effect, d, true);
    if (!d.truthy_or_zero()) return was_true ? relay::undefined : d;
  }
  if (!(d.is_number() && d.number == 0)) d = relay::number(clamp_min(as_number(d), 1));
  const double dealt = damage_pokemon(c, target, d.number, source, e);
  if (dealt != 0) p.hurt_this_turn = p.hp;
  if (source && e.is_move()) c.b.at(source).last_damage = uint16_t(dealt);
  const auto health = [&] { return part::health(c.b, target); };
  if (id == "partiallytrapped") {
    const EffectState* state = volatile_state(c.b, target, Condition::Partiallytrapped);
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), health(), part::from(state ? state->source_effect : Effect{}),
            part::text("[partiallytrapped]")});
  } else if (id == "powder") {
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), health(), part::text("[silent]")});
  } else if (id == "confused") {
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), health(), part::text("[from] confusion")});
  } else if (e.is_move() || !e) {
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), health()});
  } else {
    // `tox` is written as `psn`.
    const Part from = e.is(Condition::Tox) ? part::text("[from] psn") : part::from(e);
    if (source && (source != target || e.kind == EffectKind::Ability)) {
      SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), health(), from, part::of(c.b, source)});
    } else {
      SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), health(), from});
    }
  }
  if (dealt && e.is_move()) {
    const Fraction drain = effect.move ? effect.move->drain : data(e.move()).drain;
    if (drain && source) {
      const double healed = std::round(dealt * drain.num / drain.den);
      heal(c, healed, source, target, sv::effect(Condition::Drain));
    }
  }
  if (instafaint && dealt && c.b.at(target).hp == 0) resolve_faints(c, true, false, true);
  return relay::number(dealt);
}
// Battle.damage.
inline Relay damage(Ctx& c, double amount, Ref target, Ref source, SourceEffect effect, bool instafaint) {
  default_event_args(c, target, source, effect);
  return spread_damage(c, relay::number(amount), bool(target), target, source, effect, instafaint);
}
// Battle.directDamage.
inline double direct_damage(Ctx& c, double amount, Ref target, Ref source, Effect effect_) {
  SourceEffect effect(effect_);
  default_event_args(c, target, source, effect);
  if (!target || !c.b.at(target).hp) return 0;
  if (!amount) return 0;
  amount = clamp_min(amount, 1);
  amount = damage_pokemon(c, target, amount, source, effect.effect);
  const std::string_view id = effect.effect ? id_of(effect.effect) : std::string_view();
  if (id == "strugglerecoil") {
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), part::health(c.b, target), part::text("[from] recoil")});
  } else if (id == "confusion") {
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), part::health(c.b, target), part::text("[from] confusion")});
  } else {
    SV_ADD(c, {part::text("-damage"), part::pokemon(c.b, target), part::health(c.b, target)});
  }
  return amount;
}
// Battle.heal: the amount healed; or 0, false or null when nothing was.
inline Relay heal(Ctx& c, double amount, Ref target, Ref source, SourceEffect effect) {
  default_event_args(c, target, source, effect);
  if (amount && amount <= 1) amount = 1;
  amount = trunc(amount);
  const Relay tried = SV_EVENT(c, "TryHeal", on(target), source, effect, relay::number(amount));
  if (!tried.truthy()) return tried;
  amount = tried.is_number() ? tried.number : amount;
  if (!target || !c.b.at(target).hp) return relay::no;
  Pokemon& p = c.b.at(target);
  if (!p.is_active) return relay::no;
  if (p.hp >= p.maxhp) return relay::no;
  const double healed = heal_pokemon(c, target, amount);
  const Effect e = effect.effect;
  const std::string_view id = e ? id_of(e) : std::string_view();
  const auto health = [&] { return part::health(c.b, target); };
  if (id == "leechseed" || id == "rest") {
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health(), part::text("[silent]")});
  } else if (id == "drain") {
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health(), part::text("[from] drain"), part::of(c.b, source)});
  } else if (id == "wish") {
  } else if (id == "zpower") {
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health(), part::text("[zeffect]")});
  } else if (!e || e.is_move()) {
    // An effect with no id is no move, and has no full name to write.
    if (!e) SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health(), part::text("[from] undefined")});
    else SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health()});
  } else if (source && source != target) {
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health(), part::from(e), part::of(c.b, source)});
  } else {
    SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, target), health(), part::from(e)});
  }
  SV_EVENT(c, "Heal", on(target), source, effect, relay::number(healed));
  return healed < 0 ? relay::no : relay::number(healed);
}

// Battle.randomizer.
inline double randomizer(Ctx& c, double base_damage) { return trunc(trunc(base_damage * (100 - random(c, 16))) / 100); }

// Battle.checkMoveMakesContact.
inline bool check_move_makes_contact(Ctx& c, ActiveMove& move, Ref attacker, Ref defender, bool announce_pads) {
  if (move.has_flag(MoveFlag::Contact) && has_item(c, attacker, Item::ProtectivePads)) {
    if (announce_pads) {
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, defender), part::fullname(c.effect)});
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, attacker), part::text("item: Protective Pads")});
    }
    return false;
  }
  return move.has_flag(MoveFlag::Contact);
}
// Battle.checkMoveBypassesProtect (battle.ts:1314). A move powered by a
// Z-Move or Dynamax, which would get past, is not in Gen 9.
inline bool check_move_bypasses_protect(Ctx& c, ActiveMove& move, Ref attacker, Ref defender, bool block_status) {
  if ((move.category != Category::Status || block_status) && move.has_flag(MoveFlag::Protect) &&
      SV_EVENT(c, "HitProtect", on(attacker), defender, move).truthy()) {
    return false;
  }
  return true;
}

// Battle.skillSwap (battle.ts:1325): false or null when it cannot be done,
// nothing when it was.
inline Relay skill_swap(Ctx& c, Ref source, Ref target) {
  Pokemon& s = c.b.at(source);
  Pokemon& t = c.b.at(target);
  if (s.fainted || t.fainted) return relay::no;
  if (has_volatile(c.b, source, Condition::Dynamax) || has_volatile(c.b, target, Condition::Dynamax)) return relay::no;
  const Ability source_ability = s.ability, target_ability = t.ability;
  if (has_flag(source_ability, AbilityFlag::Failskillswap) || has_flag(target_ability, AbilityFlag::Failskillswap)) return relay::no;
  const Effect source_effect = effect(Condition::SkillSwap);
  const Relay target_can_be_set = SV_EVENT(c, "SetAbility", on(target), source, source_effect, relay::effect(effect(source_ability)));
  if (!target_can_be_set.truthy()) return target_can_be_set;
  const Relay source_can_be_set = SV_EVENT(c, "SetAbility", on(source), source, source_effect, relay::effect(effect(target_ability)));
  if (!source_can_be_set.truthy()) return source_can_be_set;
  if (is_ally(source, target)) {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("Skill Swap"), part::text(""), part::text(""), part::of(c.b, target)});
    hint(c, "Skill Swap does not announce the abilities of the Pokémon when used between allies.");
  } else {
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("Skill Swap"), part::ability(target_ability),
            part::ability(source_ability), part::of(c.b, target)});
  }
  SV_SINGLE(c, "End", effect(source_ability), &s.ability_state, on(source));
  SV_SINGLE(c, "End", effect(target_ability), &t.ability_state, on(target));
  s.ability = target_ability;
  t.ability = source_ability;
  held_written(c);
  s.ability_state = init_effect_state(c.b, s.ability != Ability::None, HolderKind::Pokemon, source);
  t.ability_state = init_effect_state(c.b, t.ability != Ability::None, HolderKind::Pokemon, target);
  s.volatile_staleness = false;
  if (!is_ally(source, target)) t.volatile_staleness = true;
  SV_SINGLE(c, "Start", effect(source_ability), &t.ability_state, on(target));
  SV_SINGLE(c, "Start", effect(target_ability), &s.ability_state, on(source));
  return relay::undefined;
}

// ---------------------------------------------------------------------------
// Switching: who can come in.
// ---------------------------------------------------------------------------
// Battle.possibleSwitches: the Pokémon behind the active one that have not
// fainted and are not already queued to come in, by position.
[[gnu::always_inline]] inline int possible_switches(const Battle& b, int s, std::array<uint8_t, TEAM_SIZE>* out = nullptr) {
  const Side& side = b.sides[size_t(s)];
  if (!side.pokemon_left) return 0;
  int n = 0;
  for (int position = 1; position < side.size; position++) {
    const uint8_t index = index_at(side, position);
    if (side.pokemon[index].fainted) continue;
    bool queued = false;
    for (int i = 0; i < b.queue.size; i++) {
      const Action& a = b.queue.list[size_t(i)];
      queued |= (a.choice == Choice::Switch || a.choice == Choice::InstaSwitch) && a.pokemon.side == s && a.target == Ref{uint8_t(s), index};
    }
    if (queued) continue;
    if (out) (*out)[size_t(n)] = index;
    n++;
  }
  return n;
}
inline int can_switch(const Battle& b, int side) { return possible_switches(b, side); }
// Battle.getRandomSwitchable: drawn even when there is only one.
inline Ref get_random_switchable(Ctx& c, int side) {
  std::array<uint8_t, TEAM_SIZE> list{};
  const int n = possible_switches(c.b, side, &list);
  if (!n) return {};
  return {uint8_t(side), list[random(c, uint32_t(n))]};
}

// ---------------------------------------------------------------------------
// Faints and the end of the battle.
// ---------------------------------------------------------------------------
// Battle.win: -1 is a tie.
inline void win(Ctx& c, int side) {
  if (c.b.ended) return;
  c.b.winner = side < 0 ? int8_t(2) : int8_t(side);
  SV_ADD(c, {part::text("")});
  if (side < 0) SV_ADD(c, {part::text("tie")});
  else SV_ADD(c, {part::text("win"), part::player(side)});
  c.b.ended = true;
  c.b.request_state = RequestState::None;
  for (Request& r : c.b.requests) r = Request{};
}
// Battle.checkWin (battle.ts:2660). With both sides out of Pokémon the side
// of the last to faint wins.
inline bool check_win(Ctx& c, Ref last_fainted) {
  Battle& b = c.b;
  if (!b.sides[0].pokemon_left && !b.sides[1].pokemon_left) return win(c, last_fainted ? last_fainted.side : -1), true;
  for (int s = 0; s < 2; s++) {
    if (!b.sides[size_t(s ^ 1)].pokemon_left) return win(c, s), true;
  }
  return false;
}
inline bool check_win(Ctx& c) { return check_win(c, Ref{}); }

// Battle.resolveFaints (battle.ts:2561).
[[gnu::noinline]] inline bool resolve_queued_faints(Ctx& c, bool last_faint_first, bool check_win_);
// (Asked after every handler of a field event and every step of a move,
// and most often nobody has fainted: that much is answered where it is
// asked.)
inline bool resolve_faints(Ctx& c, bool last_faint_first, bool check_win_if_no_faints, bool check_win_) {
  if (c.b.ended) return false;
  if (!c.b.faints) return check_win_if_no_faints && check_win(c);
  return resolve_queued_faints(c, last_faint_first, check_win_);
}
inline bool resolve_queued_faints(Ctx& c, bool last_faint_first, bool check_win_) {
  Battle& b = c.b;
  const int length = b.faints;
  if (last_faint_first) {
    const Battle::Faint last = b.faint_queue[size_t(b.faints - 1)];
    for (int i = b.faints - 1; i > 0; i--) b.faint_queue[size_t(i)] = b.faint_queue[size_t(i - 1)];
    b.faint_queue[0] = last;
  }
  Battle::Faint f{};
  while (b.faints) {
    const int left = b.faints;
    f = b.faint_queue[0];
    for (int i = 1; i < b.faints; i++) b.faint_queue[size_t(i - 1)] = b.faint_queue[size_t(i)];
    b.faints--;
    Pokemon& p = b.at(f.target);
    if (!p.fainted && SV_EVENT(c, "BeforeFaint", on(f.target), f.source, f.effect).truthy()) {
      const Ref illusion = p.illusion;
      SV_ADD(c, {part::text("faint"), part::pokemon(b, f.target)});
      Side& side = b.sides[f.target.side];
      if (side.pokemon_left) side.pokemon_left--;
      if (side.total_fainted < 100) side.total_fainted++;
      if (!f.faint_event_done) SV_EVENT(c, "Faint", on(f.target), f.source, f.effect);
      SV_SINGLE(c, "End", effect(p.ability), &p.ability_state, on(f.target));
      SV_SINGLE(c, "End", effect(p.item), &p.item_state, on(f.target));
      if (p.forme_regression && !p.transformed) {
        p.base_species = p.set.species;
        b.stamps++; // a species can answer events (Present)
        p.base_ability = p.set.ability;
      }
      clear_volatile(c, f.target, false);
      p.fainted = true;
      p.illusion = Ref{};
      p.is_active = false;
      p.is_started = false;
      p.terastallized = Type::None;
      if (p.forme_regression) {
        p.details_species = p.species;
        if (!illusion) SV_ADD(c, {part::text("detailschange"), part::pokemon(b, f.target), part::details_only(b, f.target), part::text("[silent]")});
        update_max_hp(c, f.target);
        p.forme_regression = false;
      }
      side.fainted_this_turn = f.target;
      if (b.faints >= left) check_win_ = true;
    }
  }
  if (check_win_ && check_win(c, f.target)) return true;
  if (f.target && length) SV_EVENT(c, "AfterFaint", on(f.target), f.source, f.effect, relay::number(length));
  return false;
}
inline bool resolve_faints(Ctx& c) { return resolve_faints(c, false, false, true); }

// ---------------------------------------------------------------------------
// Targets (battle.ts).
// ---------------------------------------------------------------------------
// Pokemon.getAtLoc in singles: 1 is the foe's slot, -1 one's own.
inline Ref get_at_loc(const Battle& b, Ref pokemon, int target_loc) {
  if (target_loc == 1) return active_of(b, pokemon.side ^ 1);
  if (target_loc == -1) return active_of(b, pokemon.side);
  return {};
}
inline int get_loc_of(Ref pokemon, Ref target) { return pokemon.side == target.side ? -1 : 1; }
// Battle.validTargetLoc in singles.
constexpr bool valid_target_loc(int target_loc, Target type) {
  if (target_loc == 0) return true;
  if (target_loc != 1 && target_loc != -1) return false;
  const bool is_self = target_loc == -1, is_foe = target_loc > 0, is_adjacent = target_loc > 0;
  switch (type) {
  case Target::RandomNormal:
  case Target::Scripted:
  case Target::Normal: return is_adjacent;
  case Target::AdjacentAlly: return is_adjacent && !is_foe;
  case Target::AdjacentAllyOrSelf: return (is_adjacent && !is_foe) || is_self;
  case Target::AdjacentFoe: return is_adjacent && is_foe;
  case Target::Any: return !is_self;
  default: return false;
  }
}
// Battle.getRandomTarget in singles: nothing is drawn.
inline Ref get_random_target(Ctx& c, Ref pokemon, Move, Target target) {
  switch (target) {
  case Target::Self:
  case Target::All:
  case Target::AllySide:
  case Target::AllyTeam:
  case Target::AdjacentAllyOrSelf: return pokemon;
  case Target::AdjacentAlly: return {};
  default: return active_of(c.b, pokemon.side ^ 1);
  }
}
// Battle.getTarget.
inline Ref get_target(Ctx& c, Ref pokemon, Move move, Target target_type, int target_loc, Ref original_target = {}) {
  const MoveData& d = data(move);
  bool tracks = d.tracks_target;
  if (has_ability(c, pokemon, {Ability::Stalwart, Ability::PropellerTail})) tracks = true;
  if (tracks && original_target && c.b.at(original_target).is_active) return original_target;
  if (d.smart_target) {
    const Ref current = get_at_loc(c.b, pokemon, target_loc);
    return current && !c.b.at(current).fainted ? current : get_random_target(c, pokemon, move, target_type);
  }
  if ((target_type == Target::AdjacentAlly || target_type == Target::Any || target_type == Target::Normal) && target_loc == -1 &&
      !has_volatile(c.b, pokemon, Condition::Twoturnmove) && !has_volatile(c.b, pokemon, Condition::IceBall) &&
      !has_volatile(c.b, pokemon, Condition::Rollout)) {
    return has_flag(move, MoveFlag::Futuremove) ? pokemon : Ref{};
  }
  if (target_type != Target::RandomNormal && valid_target_loc(target_loc, target_type)) {
    const Ref target = get_at_loc(c.b, pokemon, target_loc);
    if (target && c.b.at(target).fainted && is_ally(target, pokemon)) {
      if (target_type == Target::AdjacentAllyOrSelf) return pokemon;
      return target;
    }
    if (target && !c.b.at(target).fainted) return target;
  }
  return get_random_target(c, pokemon, move, target_type);
}

// ---------------------------------------------------------------------------
// The queue (battle-queue.ts).
// ---------------------------------------------------------------------------
[[gnu::always_inline]] inline void push(Queue& q, const Action& a, int at) {
  if (q.size == q.list.size()) unported("more queued actions than there is room for");
  for (int i = q.size; i > at; i--) q.list[size_t(i)] = q.list[size_t(i - 1)];
  q.list[size_t(at)] = a;
  q.size++;
}
inline Action shift(Queue& q) {
  const Action a = q.list[0];
  for (int i = 1; i < q.size; i++) q.list[size_t(i - 1)] = q.list[size_t(i)];
  q.size--;
  return a;
}
inline Action* will_move(Battle& b, Ref r) {
  if (b.at(r).fainted) return nullptr;
  for (int i = 0; i < b.queue.size; i++) {
    if (b.queue.list[size_t(i)].choice == Choice::Move && b.queue.list[size_t(i)].pokemon == r) return &b.queue.list[size_t(i)];
  }
  return nullptr;
}
inline Action* will_act(Battle& b) {
  for (int i = 0; i < b.queue.size; i++) {
    const Choice ch = b.queue.list[size_t(i)].choice;
    if (ch == Choice::Move || ch == Choice::Switch || ch == Choice::InstaSwitch) return &b.queue.list[size_t(i)];
  }
  return nullptr;
}
inline Action* will_switch(Battle& b, Ref r) {
  for (int i = 0; i < b.queue.size; i++) {
    const Action& a = b.queue.list[size_t(i)];
    if ((a.choice == Choice::Switch || a.choice == Choice::InstaSwitch) && a.pokemon == r) return &b.queue.list[size_t(i)];
  }
  return nullptr;
}
// BattleQueue.cancelAction: a Pokémon's queued actions, but for a runSwitch.
inline bool cancel_action(Battle& b, Ref r) {
  Queue& q = b.queue;
  int kept = 0;
  for (int i = 0; i < q.size; i++) {
    if (q.list[size_t(i)].pokemon == r && q.list[size_t(i)].choice != Choice::RunSwitch) continue;
    q.list[size_t(kept++)] = q.list[size_t(i)];
  }
  const bool changed = kept != q.size;
  q.size = uint8_t(kept);
  return changed;
}
// BattleQueue.cancelMove: a Pokémon's first queued move.
inline bool cancel_move(Battle& b, Ref r) {
  Queue& q = b.queue;
  for (int i = 0; i < q.size; i++) {
    if (q.list[size_t(i)].choice == Choice::Move && q.list[size_t(i)].pokemon == r) {
      for (int k = i + 1; k < q.size; k++) q.list[size_t(k - 1)] = q.list[size_t(k)];
      q.size--;
      return true;
    }
  }
  return false;
}
// BattleQueue.prioritizeAction: the action goes to the front.
inline void prioritize_action(Ctx& c, Action* action, Effect source_effect) {
  Queue& q = c.b.queue;
  Action a = *action;
  const int at = int(action - q.list.data());
  for (int k = at + 1; k < q.size; k++) q.list[size_t(k - 1)] = q.list[size_t(k)];
  q.size--;
  a.source_effect = source_effect;
  a.order = 3;
  push(q, a, 0);
}

// An action's move as the ActiveMove Showdown keeps on it: the move's data,
// with the priority and the Prankster mark that getActionSpeed wrote.
inline ActiveMove action_move(const Action& a) {
  ActiveMove move = get_active_move(a.move);
  move.priority = a.move_priority;
  move.prankster_boosted = a.prankster_boosted;
  return move;
}

// Battle.getActionSpeed (battle.ts:2673).
// (A Pokémon's speed is worked out again here though updateSpeed has just
// worked it out, and that cannot be spared: the handlers of ModifySpe and
// ModifyBoost are put in order by their holders' speeds, the other Pokémon's
// has been written since, and a tie that was not one before is shuffled.)
inline void get_action_speed(Ctx& c, Action& a) {
  if (a.choice == Choice::Move) {
    const MoveData& d = data(a.move);
    const Ref target = get_target(c, a.pokemon, a.move, d.target, a.target_loc);
    if (!has(effect(a.move), event_of<"ModifyPriority">().on) && event_unheard(c, event_of<"ModifyPriority">(), on(a.pokemon), target)) {
      // Nothing changes the move's priority: the move as Showdown keeps it
      // on the action (action_move) need not be made to ask.
      const Relay priority = unheard(relay::number(d.priority), false);
      a.priority = priority.number + a.fractional_priority;
      a.move_priority = int8_t(priority.number);
    } else {
      ActiveMove move = action_move(a);
      Relay priority = relay::number(d.priority);
      priority = SV_SINGLE(c, "ModifyPriority", effect(a.move), nullptr, on(a.pokemon), target, {}, priority);
      priority = SV_EVENT(c, "ModifyPriority", on(a.pokemon), target, move, priority);
      a.priority = priority.number + a.fractional_priority;
      a.move_priority = int8_t(priority.number);
      a.prankster_boosted = move.prankster_boosted;
    }
  }
  if (!a.pokemon) a.speed = 1;
  else a.speed = double(get_action_speed(c, a.pokemon));
}

// BattleQueue.resolveAction (battle-queue.ts:166): the action, and before it
// the actions it brings with it.
// (The action is the caller's own, changed where it is: a copy made here
// would be read back out of the pieces it had just been written in.)
struct ResolvedActions {
  union {
    std::array<Action, 4> list; // nothing is read of it past what was written
  };
  ResolvedActions() {}
  Action& operator[](size_t i) { return list[i]; }
};
// A queue set aside, of which as much is written as was queued.
struct ResolvedQueue {
  union {
    std::array<Action, 24> list;
  };
  ResolvedQueue() {}
};
inline int resolve_action(Ctx& c, Action& a, ResolvedActions& out, bool mid_turn = false) {
  int n = 0;
  const auto prepend = [&](Action first) {
    ResolvedActions inner;
    const int k = resolve_action(c, first, inner);
    for (int i = n - 1; i >= 0; i--) out[size_t(i + k)] = out[size_t(i)];
    for (int i = 0; i < k; i++) out[size_t(i)] = inner[size_t(i)];
    n += k;
  };
  if (!a.order) {
    switch (a.choice) {
    case Choice::Team: a.order = 1; break;
    case Choice::Start: a.order = 2; break;
    case Choice::InstaSwitch: a.order = 3; break;
    case Choice::BeforeTurn: a.order = 4; break;
    case Choice::BeforeTurnMove: a.order = 5; break;
    case Choice::RevivalBlessing: a.order = 6; break;
    case Choice::RunSwitch: a.order = 101; break;
    case Choice::Switch: a.order = 103; break;
    case Choice::Terastallize: a.order = 106; break;
    case Choice::PriorityChargeMove: a.order = 107; break;
    case Choice::Residual: a.order = 300; break;
    case Choice::Move:
    case Choice::Event: a.order = 200; break;
    }
  }
  if (!mid_turn) {
    if (a.choice == Choice::Move) {
      if (has(effect(a.move), Callback::beforeTurnCallback)) {
        prepend({.choice = Choice::BeforeTurnMove, .pokemon = a.pokemon, .move = a.move, .target_loc = a.target_loc});
      }
      if (a.terastallize && c.b.at(a.pokemon).terastallized == Type::None) prepend({.choice = Choice::Terastallize, .pokemon = a.pokemon});
      if (has(effect(a.move), Callback::priorityChargeCallback)) {
        prepend({.choice = Choice::PriorityChargeMove, .pokemon = a.pokemon, .move = a.move});
      }
      // Unheard, the fractional priority stays the 0 the event is given.
      if (event_unheard(c, event_of<"FractionalPriority">(), on(a.pokemon))) {
        a.fractional_priority = unheard(relay::number(0), false).number;
      } else {
        ActiveMove move = action_move(a);
        a.fractional_priority = SV_EVENT(c, "FractionalPriority", on(a.pokemon), {}, move, relay::number(0)).number;
      }
    } else if (a.choice == Choice::Switch || a.choice == Choice::InstaSwitch) {
      Pokemon& p = c.b.at(a.pokemon);
      if (p.switch_flag_move != Move::None) a.source_effect = effect(p.switch_flag_move);
      p.switch_flag = false;
      p.switch_flag_move = Move::None;
    }
  }
  if (a.move != Move::None) {
    if (!a.target_loc) {
      const Ref target = get_random_target(c, a.pokemon, a.move, data(a.move).target);
      if (target) a.target_loc = int8_t(get_loc_of(a.pokemon, target));
    }
    a.original_target = get_at_loc(c.b, a.pokemon, a.target_loc);
  }
  get_action_speed(c, a);
  out[size_t(n++)] = a;
  return n;
}
// BattleQueue.addChoice.
inline void add_choice(Ctx& c, Action a) {
  ResolvedActions resolved;
  const int n = resolve_action(c, a, resolved);
  for (int i = 0; i < n; i++) push(c.b.queue, resolved[size_t(i)], c.b.queue.size);
}
// BattleQueue.insertChoice (battle-queue.ts:375): among the queued actions it
// ties with, the place is drawn.
inline void insert_choice(Ctx& c, Action a, bool mid_turn) {
  if (a.pokemon) update_speed(c, a.pokemon);
  ResolvedActions resolved;
  const int n = resolve_action(c, a, resolved, mid_turn);
  Queue& q = c.b.queue;
  int first = -1, last = -1;
  for (int i = 0; i < q.size; i++) {
    const double compared = compare_priority(resolved[0], q.list[size_t(i)]);
    if (compared <= 0 && first < 0) first = i;
    if (compared < 0) {
      last = i;
      break;
    }
  }
  int at = q.size;
  if (first >= 0) {
    if (last < 0) last = q.size;
    at = first == last ? first : int(random(c, uint32_t(first), uint32_t(last + 1)));
  }
  for (int i = 0; i < n; i++) push(q, resolved[size_t(i)], at + i);
}
// BattleQueue.sort.
inline void sort_queue(Ctx& c) {
  speed_sort(c, std::span<Action>(c.b.queue.list.data(), c.b.queue.size),
             [](const Action& a, const Action& b) { return compare_priority(a, b); });
}

// ---------------------------------------------------------------------------
// Requests (battle.ts, pokemon.ts).
// ---------------------------------------------------------------------------
// The target a move slot is listed with (Pokemon.getMoves).
inline Target listed_target(Ctx& c, Ref r, const MoveSlot& slot) {
  switch (slot.id) {
  case Move::Curse: return has_type(c, r, Type::Ghost) ? slot.target : Target::Self;
  case Move::PollenPuff: return has_volatile(c.b, r, Condition::HealBlock) ? Target::AdjacentFoe : slot.target;
  case Move::TeraStarstorm: return c.b.at(r).species == Species::TerapagosStellar ? Target::AllAdjacentFoes : slot.target;
  default: return slot.target;
  }
}
// Pokemon.getMoves() with nothing given: each slot, and whether it can be
// used. A move disabled in secret is disabled here.
struct ListedMove {
  Move id = Move::None;
  bool disabled = false;
};
inline int get_moves(Ctx& c, Ref r, std::array<ListedMove, MOVE_SLOTS>& out) {
  const Pokemon& p = c.b.at(r);
  bool valid = false;
  for (int i = 0; i < p.moves; i++) {
    const MoveSlot& slot = p.move_slots[size_t(i)];
    listed_target(c, r, slot);
    const bool disabled = slot.disabled != Disabled::No || slot.pp <= 0;
    valid |= !disabled;
    out[size_t(i)] = {slot.id, disabled};
  }
  return valid ? p.moves : 0;
}
// Pokemon.getMoveRequestData (pokemon.ts:1104) with getMoves. It settles the
// Pokémon's maybe flags, so it runs when the request is made.
inline Request get_move_request_data(Ctx& c, Ref r) {
  Pokemon& p = c.b.at(r);
  Request request{.kind = Request::Kind::Move};
  Move locked = get_locked_move(c, r);
  const bool hard_locked = locked != Move::None;
  if (hard_locked) p.trapped = Trapped::Yes;
  const bool can_switch_in = can_switch(c.b, r.side) > 0;
  if (hard_locked) {
    request.n_moves = 1;
    request.moves[0] = {.id = locked, .bare = true};
    request.recharge = locked == Move::Recharge;
  } else {
    bool has_valid_move = false;
    for (int i = 0; i < p.moves; i++) {
      const MoveSlot& slot = p.move_slots[size_t(i)];
      const Target target = listed_target(c, r, slot);
      // A hidden disable is not shown to the last active Pokémon of its
      // side, which in singles is every Pokémon.
      const bool disabled = slot.disabled == Disabled::Yes || slot.pp <= 0;
      has_valid_move |= !disabled;
      request.moves[request.n_moves++] = {.id = slot.id, .pp = slot.pp, .maxpp = slot.maxpp, .target = target, .disabled = disabled};
    }
    if (!has_valid_move) {
      // With nothing to use, the one move listed is Struggle.
      request.n_moves = 1;
      request.moves[0] = {.id = Move::Struggle, .target = Target::RandomNormal};
      locked = Move::Struggle;
    }
  }
  if (hard_locked) {
    p.maybe_disabled = p.maybe_locked = p.maybe_trapped = false;
    if (p.trapped != Trapped::No) request.trapped = true;
  } else {
    p.maybe_locked = p.maybe_locked || p.maybe_disabled;
    request.maybe_disabled = p.maybe_disabled;
    request.maybe_locked = p.maybe_locked;
    if (can_switch_in) {
      if (p.trapped == Trapped::Yes) request.trapped = true;
      else if (p.maybe_trapped) request.maybe_trapped = true;
    }
  }
  if (locked == Move::None && p.can_terastallize == CanTera::Yes) request.can_terastallize = p.tera_type;
  return request;
}

// Side.clearChoice (side.ts).
inline void clear_choice(Ctx& c, int s) {
  Side& side = c.b.sides[size_t(s)];
  side.choice = ChoiceState{};
  if (c.b.request_state == RequestState::Switch) {
    const Ref active = active_of(c.b, s);
    const int out = active && c.b.at(active).switch_flag ? 1 : 0;
    const int forced = std::min(out, can_switch(c.b, s));
    side.choice.forced_switches_left = uint8_t(forced);
    side.choice.forced_passes_left = uint8_t(out - forced);
  }
  // `this.battle.queue.getSwitches(this)`: the switches of the side still
  // queued, whose Pokémon cannot be chosen to switch in again.
  for (int i = 0; i < c.b.queue.size; i++) {
    const Action& a = c.b.queue.list[size_t(i)];
    if ((a.choice == Choice::Switch || a.choice == Choice::InstaSwitch) && a.pokemon.side == s) {
      side.choice.switch_ins |= uint8_t(1u << c.b.at(a.target).position);
    }
  }
}

// Battle.makeRequest (battle.ts:1391) with getRequests (battle.ts:1432).
inline void make_request(Ctx& c, RequestState type) {
  Battle& b = c.b;
  b.request_state = type;
  for (int s = 0; s < 2; s++) clear_choice(c, s);
  if (type == RequestState::TeamPreview) SV_ADD(c, {part::text("teampreview")});
  int asked = 0;
  for (uint8_t s = 0; s < 2; s++) {
    const Side& side = b.sides[s];
    b.requests[s] = Request{.kind = Request::Kind::Wait};
    if (type == RequestState::TeamPreview) {
      b.requests[s] = Request{.kind = Request::Kind::TeamPreview};
    } else if (!side.pokemon_left) {
      continue;
    } else if (type == RequestState::Move) {
      b.requests[s] = get_move_request_data(c, active_of(b, s));
    } else if (const Ref active = active_of(b, s); active && b.at(active).switch_flag) {
      b.requests[s] = Request{.kind = Request::Kind::Switch};
    }
    asked += b.requests[s].kind != Request::Kind::Wait;
  }
  // A request can be cancelled only under Cancel Mod, and only when more
  // than one side was asked.
  for (Request& r : b.requests) {
    if (r.kind != Request::Kind::Wait && (!b.support_cancel || asked < 2)) r.no_cancel = true;
  }
  b.sent_requests = false;
}

// Side.requestState (side.ts): what the side was asked for.
inline RequestState request_state(const Battle& b, int s) {
  switch (b.requests[size_t(s)].kind) {
  case Request::Kind::TeamPreview: return RequestState::TeamPreview;
  case Request::Kind::Move: return RequestState::Move;
  case Request::Kind::Switch: return RequestState::Switch;
  case Request::Kind::None:
  case Request::Kind::Wait: break;
  }
  return RequestState::None;
}

} // namespace sv
