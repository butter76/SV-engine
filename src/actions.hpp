// Showdown's BattleActions (battle-actions.ts): switching in, running and
// using a move, the steps of a hit, the damage formula and Terastallization.
// In singles a move has one target at most, so where Showdown keeps a list
// of targets and a list of results this keeps one of each; a target a step
// has dropped is `false`, and one behind a substitute `null`, as there.

#pragma once

#include "engine.hpp"

namespace sv {

// A handler called as Showdown calls it directly, not as an event: the
// context is the caller's, and the move it is given is the event's move
// while it runs.
inline Relay direct_call(Ctx& c, Effect e, Callback name, Subject t, Ref source, ActiveMove* move, Relay value = relay::undefined) {
  ActiveMove* const parent = c.event.move;
  c.event.move = move;
  const Relay result = call(c, {e, name}, value, t, source, move ? effect(move->id) : Effect{});
  c.event.move = parent;
  return result;
}

// ---------------------------------------------------------------------------
// Switching.
// ---------------------------------------------------------------------------
inline void run_switch(Ctx& c, Ref r);

// BattleActions.runPursuitActivation (battle-actions.ts:62).
inline void run_pursuit_activation(Ctx& c, Ref r) {
  Pokemon& p = c.b.at(r);
  if (p.skip_pursuit) return;
  SV_EVENT(c, "BeforeSwitchOut", on(r));
  clear_active_move(c);
  each_event(c, event_of<"Update">());
  if (p.pursuit_activated) resolve_faints(c, false, false, true);
  if (p.hp && !p.switch_flag) {
    p.pursuit_activated = false;
    p.skip_pursuit = false;
  } else {
    p.skip_pursuit = true; // not chased again
  }
}

// BattleActions.switchIn (battle-actions.ts:79): `r` comes in, in place of
// whatever is out. A Pokémon dragged in is not chased by Pursuit, is written
// as `drag`, and runs its switch-in at once.
inline bool switch_in(Ctx& c, Ref r, Effect source_effect, bool is_drag) {
  Side& side = c.b.sides[r.side];
  Pokemon& p = c.b.at(r);
  if (!r || p.is_active) {
    hint(c, "A switch failed because the Pokémon trying to switch in is already in.");
    return false;
  }
  const Ref old_ref = active_of(c.b, r.side);
  if (old_ref && c.b.at(old_ref).hp) {
    Pokemon& old = c.b.at(old_ref);
    old.being_called_back = true;
    SelfSwitch copy = SelfSwitch::None;
    if (source_effect.is_move()) {
      const SelfSwitch flag = data(source_effect.move()).self_switch;
      if (flag == SelfSwitch::Copyvolatile || flag == SelfSwitch::Shedtail) copy = flag;
    }
    if (!is_drag) run_pursuit_activation(c, old_ref);
    if (!SV_EVENT(c, "SwitchOut", on(old_ref)).truthy()) return false;
    if (!old.hp) {
      hint(c, "A Pokemon can't switch between when it runs out of HP and when it faints");
      return false;
    }
    SV_SINGLE(c, "End", effect(old.ability), &old.ability_state, on(old_ref));
    SV_SINGLE(c, "End", effect(old.item), &old.item_state, on(old_ref));
    cancel_action(c.b, old_ref);
    if (copy != SelfSwitch::None) copy_volatile_from(c, r, old_ref, copy);
    clear_volatile(c, old_ref);
  }
  if (old_ref) {
    Pokemon& old = c.b.at(old_ref);
    old.is_active = false;
    old.is_started = false;
    old.used_item_this_turn = false;
    old.stats_raised_this_turn = old.stats_lowered_this_turn = false;
    old.pursuit_activated = false;
    old.skip_pursuit = false;
    old.position = p.position;
    side.at_position[old.position] = old_ref.index;
    if (old.fainted) old.status = Condition::None, held_written(c);
    p.position = 0;
    side.at_position[0] = r.index;
  }
  p.is_active = true;
  side.active = r.index;
  p.active_turns = 0;
  p.active_move_actions = 0;
  for (MoveSlot& slot : p.move_slots) slot.used = false;
  p.ability_state = init_effect_state(c.b, p.ability != Ability::None, HolderKind::Pokemon, r);
  p.item_state = init_effect_state(c.b, p.item != Item::None, HolderKind::Pokemon, r);
  SV_EVENT(c, "BeforeSwitchIn", on(r));
  if (source_effect) {
    SV_ADD(c, {part::text(is_drag ? "drag" : "switch"), part::pokemon(c.b, r), part::details(c.b, r),
            part::tagged("[from] ", part::name(source_effect))});
  } else {
    SV_ADD(c, {part::text(is_drag ? "drag" : "switch"), part::pokemon(c.b, r), part::details(c.b, r)});
  }
  p.previously_switched_in++;
  if (is_drag) run_switch(c, r);
  else insert_choice(c, {.choice = Choice::RunSwitch, .pokemon = r});
  return p.hp != 0;
}

// BattleActions.dragIn.
inline bool drag_in(Ctx& c, int side) {
  const Ref in = get_random_switchable(c, side);
  if (!in || c.b.at(in).is_active) return false;
  const Ref old = active_of(c.b, side);
  if (!old) unported("nothing to drag out");
  if (!c.b.at(old).hp) return false;
  if (!SV_EVENT(c, "DragOut", on(old)).truthy()) return false;
  return switch_in(c, in, {}, true);
}

// BattleActions.runSwitch (battle-actions.ts:228): every Pokémon that came in
// together runs its switch-in handlers in one event, after the speeds of all
// the active Pokémon are put in order.
inline void run_switch(Ctx& c, Ref r) {
  std::array<Ref, 4> switchers{r};
  int n = 1;
  while (c.b.queue.size && c.b.queue.list[0].choice == Choice::RunSwitch) {
    if (n == int(switchers.size())) unported("more than four Pokémon switching in together");
    switchers[size_t(n++)] = shift(c.b.queue).pokemon;
  }
  std::array<Ref, 2> actives;
  const int count = all_active(c.b, actives, true);
  speed_sort(c, std::span<Ref>(actives.data(), size_t(count)), [&](Ref a, Ref b) {
    // comparePriority of two Pokémon: only their speeds differ.
    return double(c.b.at(b).speed) - double(c.b.at(a).speed);
  });
  c.b.speed_orders = uint8_t(count);
  for (int i = 0; i < count; i++) c.b.speed_order[size_t(i)] = actives[size_t(i)].side;
  field_event(c, event_of<"SwitchIn">(), std::span<const Ref>(switchers.data(), size_t(n)));
  for (int i = 0; i < n; i++) {
    if (c.b.at(switchers[size_t(i)]).hp) c.b.at(switchers[size_t(i)]).is_started = true;
  }
}

// ---------------------------------------------------------------------------
// Damage.
// ---------------------------------------------------------------------------
// BattleActions.combineResults.
inline Relay combine_results(Relay left, Relay right) {
  const auto rank = [](const Relay& r) {
    switch (r.kind) {
    case Relay::Kind::Undefined: return 0;
    case Relay::Kind::NotFail: return 1;
    case Relay::Kind::Null: return 2;
    case Relay::Kind::False:
    case Relay::Kind::True: return 3;
    default: return 4;
    }
  };
  if (rank(left) > rank(right)) return left;
  if (left.truthy() && !right.truthy() && !(right.is_number() && right.number == 0)) return left;
  if (left.is_number() && right.is_number()) return relay::number(left.number + right.number);
  return right;
}

// BattleActions.modifyDamage (battle-actions.ts:1778).
inline double modify_damage(Ctx& c, double base_damage, Ref pokemon, Ref target, ActiveMove& move, bool suppress_messages) {
  Pokemon& user = c.b.at(pokemon);
  if (move.type == Type::None) move.type = Type::Unknown;
  const Type type = move.type;
  base_damage += 2;
  if (move.multihit_type == MultihitType::ParentalBond && move.hit_number > 1) base_damage = modify(base_damage, 0.25);
  base_damage = priority_event(c, event_of<"WeatherModifyDamage">(), on(pokemon), target, move, relay::number(base_damage)).number;
  const bool is_crit = move.hit_data_of(target).crit;
  if (is_crit) base_damage = trunc(base_damage * 1.5);
  base_damage = randomizer(c, base_damage);
  if (type != Type::Unknown) {
    double stab = 1, stab_den = 1;
    const bool is_stab = move.force_stab || has_type(c, pokemon, type) || get_types(c, pokemon, false, true).has(type);
    if (is_stab) stab = 1.5;
    if (user.terastallized == Type::Stellar) {
      if (!(user.stellar_boosted_types >> uint8_t(type) & 1) || move.stellar_boosted) {
        if (is_stab) stab = 2;
        else stab = 4915, stab_den = 4096;
        move.stellar_boosted = true;
        if (user.species != Species::TerapagosStellar) user.stellar_boosted_types |= uint32_t{1} << uint8_t(type);
      }
    } else {
      if (user.terastallized == type && get_types(c, pokemon, false, true).has(type)) stab = 2;
      stab = SV_EVENT(c, "ModifySTAB", on(pokemon), target, move, relay::number(stab)).number;
    }
    base_damage = modify(base_damage, stab, stab_den);
  }
  int type_mod = run_effectiveness(c, target, move);
  type_mod = std::clamp(type_mod, -6, 6);
  move.hit_data_of(target).type_mod = int8_t(type_mod);
  if (type_mod > 0) {
    if (!suppress_messages) SV_ADD(c, {part::text("-supereffective"), part::pokemon(c.b, target)});
    for (int i = 0; i < type_mod; i++) base_damage *= 2;
  }
  if (type_mod < 0) {
    if (!suppress_messages) SV_ADD(c, {part::text("-resisted"), part::pokemon(c.b, target)});
    for (int i = 0; i > type_mod; i--) base_damage = trunc(base_damage / 2);
  }
  if (is_crit && !suppress_messages) SV_ADD(c, {part::text("-crit"), part::pokemon(c.b, target)});
  if (user.status == Condition::Brn && move.category == Category::Physical && !has_ability(c, pokemon, Ability::Guts)) {
    if (move.id != Move::Facade) base_damage = modify(base_damage, 0.5);
  }
  base_damage = SV_EVENT(c, "ModifyDamage", on(pokemon), target, move, relay::number(base_damage)).number;
  if (!base_damage) return 1;
  return trunc(base_damage, 16);
}

// BattleActions.getDamage (battle-actions.ts:1639): a number, false (it
// failed, and says so), null (it failed, silently) or undefined (no damage,
// and the move goes on).
inline Relay get_damage(Ctx& c, Ref source, Ref target, ActiveMove& move, bool suppress_messages) {
  Pokemon& user = c.b.at(source);
  Pokemon& foe = c.b.at(target);
  if (!run_immunity(c, target, move, !suppress_messages)) return relay::no;
  if (move.ohko != Ohko::None) return relay::number(foe.maxhp);
  const Effect own = move.own();
  if (has(own, Callback::damageCallback)) return direct_call(c, own, Callback::damageCallback, on(source), target, &move);
  if (move.damage_level) return relay::number(user.level);
  if (move.damage) return relay::number(move.damage);

  Relay power = relay::number(move.base_power);
  if (has(own, Callback::basePowerCallback)) power = direct_call(c, own, Callback::basePowerCallback, on(source), target, &move);
  if (!power.truthy()) return power.is_number() ? relay::undefined : power;
  double base_power = clamp_min(power.number, 1);

  double crit_ratio = SV_EVENT(c, "ModifyCritRatio", on(source), target, move, relay::number(move.crit_ratio)).number;
  const int ratio = clamp_int_range(crit_ratio, 0, 4);
  static constexpr uint32_t CRIT_MULT[] = {0, 24, 8, 2, 1};
  MoveHitData& hit = move.hit_data_of(target);
  hit.crit = move.will_crit == Tri::True;
  if (move.will_crit == Tri::Undefined && ratio) hit.crit = random_chance(c, 1, CRIT_MULT[ratio]);
  if (hit.crit) hit.crit = SV_EVENT(c, "CriticalHit", on(target), {}, move).truthy();

  const Relay powered = SV_EVENT(c, "BasePower", on(source), target, move, relay::number(base_power), true);
  if (!powered.truthy()) return relay::number(0);
  base_power = clamp_min(powered.number, 1);

  const MoveData& dex_move = data(move.id);
  if (user.terastallized != Type::None &&
      (user.terastallized == Type::Stellar ? !(user.stellar_boosted_types >> uint8_t(move.type) & 1) : has_type(c, source, move.type)) &&
      base_power < 60 && dex_move.priority <= 0 && !dex_move.multihit[0] &&
      !((move.base_power == 0 || move.base_power == 150) && has(own, Callback::basePowerCallback))) {
    base_power = 60;
  }

  const int level = user.level;
  const Ref attacker = move.override_offensive_target ? target : source;
  const Ref defender = target;
  const bool is_physical = move.category == Category::Physical;
  Stat attack_stat = move.override_offensive_stat != Stat::Hp ? move.override_offensive_stat : is_physical ? Stat::Atk : Stat::Spa;
  const Stat defense_stat = move.override_defensive_stat != Stat::Hp ? move.override_defensive_stat : is_physical ? Stat::Def : Stat::Spd;
  int atk_boosts = c.b.at(attacker).boosts[boost_id(attack_stat)];
  int def_boosts = c.b.at(defender).boosts[boost_id(defense_stat)];
  bool ignore_negative_offensive = move.ignore_negative_offensive;
  bool ignore_positive_defensive = move.ignore_positive_defensive;
  if (hit.crit) ignore_negative_offensive = ignore_positive_defensive = true;
  if (move.ignore_offensive || (ignore_negative_offensive && atk_boosts < 0)) atk_boosts = 0;
  if (move.ignore_defensive || (ignore_positive_defensive && def_boosts > 0)) def_boosts = 0;
  double attack = calculate_stat(c, attacker, attack_stat, atk_boosts, 1, source);
  double defense = calculate_stat(c, defender, defense_stat, def_boosts, 1, target);
  attack_stat = is_physical ? Stat::Atk : Stat::Spa;
  attack = run_event(c, modify_stat_event(attack_stat), on(source), target, move, relay::number(attack)).number;
  defense = run_event(c, modify_stat_event(defense_stat), on(target), source, move, relay::number(defense)).number;
  const double base_damage = trunc(trunc(trunc(trunc(2.0 * level / 5 + 2) * base_power * attack) / defense) / 50);
  return relay::number(modify_damage(c, base_damage, source, target, move, suppress_messages));
}
// getDamage with a number for a move: a typeless physical move of that power.
inline Relay get_damage(Ctx& c, Ref source, Ref target, int base_power) {
  ActiveMove move;
  move.base_power = base_power;
  move.type = Type::Unknown;
  move.category = Category::Physical;
  move.will_crit = Tri::False;
  return get_damage(c, source, target, move);
}

// BattleActions.getConfusionDamage.
inline double get_confusion_damage(Ctx& c, Ref pokemon, int base_power) {
  const Pokemon& p = c.b.at(pokemon);
  const double attack = calculate_stat(c, pokemon, Stat::Atk, p.boosts.atk);
  const double defense = calculate_stat(c, pokemon, Stat::Def, p.boosts.def);
  const double base_damage = trunc(trunc(trunc(trunc(2.0 * p.level / 5 + 2) * base_power * attack) / defense) / 50) + 2;
  double damage = trunc(base_damage, 16);
  damage = randomizer(c, damage);
  return std::max(1.0, damage);
}

// BattleActions.applyRecoilDamage.
inline void apply_recoil_damage(Ctx& c, double damage_dealt, ActiveMove& move, Ref pokemon) {
  Pokemon& p = c.b.at(pokemon);
  double recoil;
  if (move.struggle_recoil) recoil = clamp_min(std::round(double(p.base_maxhp) / 4), 1);
  else if (move.mind_blown_recoil || move.chloroblast_recoil) recoil = std::round(double(p.maxhp) / 2);
  else if (move.recoil) recoil = clamp_min(std::round(damage_dealt * move.recoil.num / move.recoil.den), 1);
  else return;
  const double hp_before = p.hp;
  if (move.struggle_recoil) {
    direct_damage(c, recoil, pokemon, pokemon, effect(Condition::Strugglerecoil));
  } else {
    // Mind Blown and Steel Beam: `conditions.get(move.name)`, a condition made up by the move's name.
    damage(c, recoil, pokemon, pokemon, effect(move.mind_blown_recoil ? condition_of(move.id) : Condition::Recoil));
  }
  SV_EVENT(c, "EmergencyExit", on(pokemon), pokemon, {}, relay::number(hp_before));
}

// ---------------------------------------------------------------------------
// The hit.
// ---------------------------------------------------------------------------
// A target as a step leaves it: there, `null` (behind a substitute), or `false`.
enum class TargetState : uint8_t { There, Null, False };
struct HitTarget {
  Ref pokemon;
  TargetState state = TargetState::There;
  constexpr explicit operator bool() const { return state == TargetState::There && bool(pokemon); }
};
constexpr bool is_field_target(Target t) { return t == Target::All || t == Target::FoeSide || t == Target::AllySide || t == Target::AllyTeam; }

inline Relay spread_move_hit(Ctx& c, HitTarget& target, Ref pokemon, ActiveMove& move, const HitEffect* hit_effect = nullptr,
                             bool is_secondary = false, bool is_self = false, int secondary_index = -1);

// BattleActions.moveHit.
inline Relay move_hit(Ctx& c, Ref target, bool has_target, Ref pokemon, ActiveMove& move, const HitEffect* move_data, bool is_secondary,
                      bool is_self) {
  HitTarget t{target, has_target && target ? TargetState::There : TargetState::Null};
  const Relay result = spread_move_hit(c, t, pokemon, move, move_data, is_secondary, is_self);
  return result.is_true() ? relay::undefined : result;
}

// BattleActions.runMoveEffects (battle-actions.ts:1241), for one target.
// `data` is moveData: the move, or one of its secondaries or its `self`.
inline Relay run_move_effects(Ctx& c, Relay damage, HitTarget& t, Ref source, ActiveMove& move, const HitEffect& data_, bool is_move,
                              bool is_secondary, bool is_self, Callback own_on_hit) {
  Relay did_anything = damage; // damage.reduce(combineResults) of one
  if (t.state != TargetState::False) {
    Relay hit_result;
    Relay did_something = relay::undefined;
    if (t) {
      const Ref target = t.pokemon;
      Pokemon& tp = c.b.at(target);
      if (data_.boosts && !tp.fainted) {
        hit_result = boost(c, data_.boosts, target, source, move, is_secondary, is_self);
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.heal && !tp.fainted) {
        if (tp.hp >= tp.maxhp) {
          SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, target), part::text("heal")});
          attr_last_move(c, "[still]");
          return combine_results(damage, relay::no);
        }
        const double amount = double(tp.base_maxhp) * data_.heal.num / data_.heal.den;
        const Relay d = heal(c, std::round(amount), target, source, move);
        if (!d.truthy() && !(d.is_number() && d.number == 0)) {
          if (!d.is_null()) {
            SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source)});
            attr_last_move(c, "[still]");
          }
          return combine_results(damage, relay::no);
        }
        did_something = relay::yes;
      }
      if (data_.status != Condition::None) {
        hit_result = try_set_status(c, target, data_.status, source,
                                    data_.ability != Ability::None ? SourceEffect(effect(data_.ability)) : SourceEffect(move));
        if (!hit_result.truthy() && move.hit.status != Condition::None) return combine_results(damage, relay::no);
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.volatile_status != Condition::None) {
        hit_result = add_volatile(c, target, data_.volatile_status, source, move);
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.side_condition != Condition::None) {
        hit_result = add_side_condition(c, target.side, data_.side_condition, source, move);
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.slot_condition != Condition::None) {
        hit_result = add_slot_condition(c, target.side, data_.slot_condition, source, move);
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.weather != Condition::None) {
        hit_result = set_weather(c, data_.weather, source, move);
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.terrain != Condition::None) {
        hit_result = relay::boolean(set_terrain(c, data_.terrain, source, move));
        did_something = combine_results(did_something, hit_result);
      }
      if (data_.pseudo_weather != Condition::None) {
        hit_result = add_pseudo_weather(c, effect(data_.pseudo_weather), source, move);
        did_something = combine_results(did_something, hit_result);
      }
      if (is_move && move.force_switch) {
        hit_result = relay::boolean(can_switch(c.b, target.side) > 0);
        did_something = combine_results(did_something, hit_result);
      }
      // Hit events.
      const Effect own = move.own();
      if (move.target == Target::All && !is_self) {
        if (is_move && has(own, Callback::onHitField)) {
          hit_result = SV_SINGLE(c, "HitField", own, nullptr, on(target), source, move);
          did_something = combine_results(did_something, hit_result);
        }
      } else if ((move.target == Target::FoeSide || move.target == Target::AllySide) && !is_self) {
        if (is_move && has(own, Callback::onHitSide)) {
          hit_result = SV_SINGLE(c, "HitSide", own, nullptr, on_side(target.side), source, move);
          did_something = combine_results(did_something, hit_result);
        }
      } else {
        if (is_move) {
          if (move.on_hit) {
            // singleEvent('Hit', move, ...) of an onHit a handler gave the move.
            const auto parent_effect = c.effect;
            const auto parent_state = c.effect_state;
            const auto parent_event = c.event;
            EffectState fresh;
            c.effect = own;
            c.effect_state = &fresh;
            c.event = {"Hit", on(target), source, own, &move, 1};
            c.event_depth++;
            hit_result = move.on_hit(c, relay::undefined, on(target), source, own);
            c.event_depth--;
            c.effect = parent_effect, c.effect_state = parent_state, c.event = parent_event;
            if (hit_result.undefined()) hit_result = relay::yes;
            did_something = combine_results(did_something, hit_result);
          } else if (has(own, Callback::onHit) && !move.no_on_hit) {
            hit_result = SV_SINGLE(c, "Hit", own, nullptr, on(target), source, move);
            did_something = combine_results(did_something, hit_result);
          }
        } else if (data_.on_hit) {
          // singleEvent('Hit', moveData, ...): the effect is the secondary or
          // the `self`, an object with no id.
          const auto parent_effect = c.effect;
          const auto parent_state = c.effect_state;
          const auto parent_event = c.event;
          EffectState fresh;
          c.effect = Effect{};
          c.effect_state = &fresh;
          c.event = {"Hit", on(target), source, own, &move, 1};
          c.event_depth++;
          hit_result = call(c, {own, own_on_hit}, relay::undefined, on(target), source, own);
          c.event_depth--;
          c.effect = parent_effect, c.effect_state = parent_state, c.event = parent_event;
          if (hit_result.undefined()) hit_result = relay::yes;
          did_something = combine_results(did_something, hit_result);
        }
        if (!is_self && !is_secondary) SV_EVENT(c, "Hit", on(target), source, move);
      }
    }
    if (is_move && move.selfdestruct == SelfDestruct::IfHit && !damage.is_false()) faint(c, source, source, effect(move.id));
    if (is_move && move.self_switch != SelfSwitch::None) {
      if (can_switch(c.b, source.side) && !has_volatile(c.b, source, Condition::Commanded)) did_something = relay::yes;
      else did_something = combine_results(did_something, relay::no);
    }
    // The move did not fail, because it did not try to do anything.
    if (did_something.undefined()) did_something = relay::yes;
    damage = combine_results(damage, did_something.is_null() ? relay::no : did_something);
    did_anything = combine_results(did_anything, did_something);
  }
  const bool has_self = is_move ? move.self.present : bool(data_.self_boosts);
  if (!did_anything.truthy() && !(did_anything.is_number() && did_anything.number == 0) && !has_self &&
      !(is_move && move.selfdestruct != SelfDestruct::None)) {
    if (!is_self && !is_secondary) {
      if (did_anything.is_false()) {
        SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source)});
        attr_last_move(c, "[still]");
      }
    }
  } else if (move.self_switch != SelfSwitch::None && c.b.at(source).hp && !has_volatile(c.b, source, Condition::Commanded) &&
             (can_switch(c.b, source.side) || move.id == Move::RevivalBlessing)) {
    c.b.at(source).switch_flag = true;
    c.b.at(source).switch_flag_move = move.id;
  }
  return damage;
}

// BattleActions.spreadMoveHit (battle-actions.ts:1080), for one target. The
// result is the target's damage: a number, true, false, null or undefined.
inline Relay spread_move_hit(Ctx& c, HitTarget& t, Ref pokemon, ActiveMove& move, const HitEffect* hit_effect, bool is_secondary,
                             bool is_self, int) {
  const bool is_move = hit_effect == nullptr;
  const HitEffect& data_ = is_move ? move.hit : *hit_effect;
  const Effect own = move.own();
  const Subject subject = t ? on(t.pokemon) : Subject{};
  Relay dmg = relay::yes;
  Relay hit_result = relay::yes;
  // singleEvent('TryHit...', moveData, ...): only the move itself has such a handler.
  if (is_move) {
    if (move.target == Target::All && !is_self) {
      hit_result = SV_SINGLE(c, "TryHitField", own, nullptr, subject, pokemon, move);
    } else if ((move.target == Target::FoeSide || move.target == Target::AllySide || move.target == Target::AllyTeam) && !is_self) {
      hit_result = SV_SINGLE(c, "TryHitSide", own, nullptr, subject, pokemon, move);
    } else if (t) {
      hit_result = SV_SINGLE(c, "TryHit", own, nullptr, subject, pokemon, move);
    }
  }
  if (!hit_result.truthy()) {
    if (hit_result.is_false()) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
      attr_last_move(c, "[still]");
    }
    return relay::no;
  }
  // 0. check for substitute
  if (!is_secondary && !is_self) {
    if (!is_field_target(move.target) && t) {
      SourceEffect as_data = is_move ? SourceEffect(move) : SourceEffect();
      dmg = SV_EVENT(c, "TryPrimaryHit", on(t.pokemon), pokemon, as_data);
    }
  }
  if (dmg.is_number() && dmg.number == 0) { // HIT_SUBSTITUTE
    dmg = relay::yes;
    t.state = TargetState::Null;
  }
  const bool has_self = is_move ? move.self.present : bool(data_.self_boosts);
  if (t && is_secondary && !has_self) dmg = relay::yes;
  if (!dmg.truthy()) t.state = TargetState::False;
  // 1. call to getDamage
  if (t) {
    c.active_target = t.pokemon;
    Relay cur = relay::undefined;
    // A secondary or a `self` is no move: it has no power.
    if (is_move) cur = get_damage(c, pokemon, t.pokemon, move);
    dmg = cur.is_false() || cur.is_null() ? relay::no : cur;
  }
  if (dmg.is_false()) t.state = TargetState::False;
  // 2. call to spreadDamage
  dmg = spread_damage(c, dmg, bool(t), t.pokemon, pokemon, move);
  if (dmg.is_false()) t.state = TargetState::False;
  // 3. onHit event happens here
  dmg = run_move_effects(c, dmg, t, pokemon, move, data_, is_move, is_secondary, is_self,
                         is_self ? Callback::selfOnHit : Callback::secondaryOnHit);
  if (!dmg.truthy_or_zero()) t.state = TargetState::False;
  // Steps 4 and 5 can change the active target, which Dancer needs kept.
  const Ref active_target = c.active_target;
  // 4. self drops
  if (t.state != TargetState::False) {
    if (is_move && move.self.present && !move.self_dropped) {
      if (!is_secondary && move.self.boosts) {
        const uint32_t roll = random(c, 100);
        if (!move.self.chance || roll < move.self.chance) move_hit(c, pokemon, true, pokemon, move, &move.self, is_secondary, true);
        if (!move.multihit[0]) move.self_dropped = true;
      } else {
        move_hit(c, pokemon, true, pokemon, move, &move.self, is_secondary, true);
      }
    } else if (!is_move && data_.self_boosts && !move.self_dropped) {
      // A secondary's `self` is its boosts alone.
      HitEffect self;
      self.present = true;
      self.boosts = data_.self_boosts;
      move_hit(c, pokemon, true, pokemon, move, &self, is_secondary, true);
    }
  }
  // 5. secondary effects
  if (is_move && move.n_secondaries && t.state != TargetState::False) {
    Ctx::Secondaries list;
    for (int i = 0; i < move.n_secondaries; i++) list.list[size_t(i)] = move.secondaries[size_t(i)];
    list.n = move.n_secondaries;
    Ctx::Secondaries* const parent = c.secondaries;
    c.secondaries = &list;
    SV_EVENT(c, "ModifySecondaries", t ? on(t.pokemon) : Subject{}, pokemon, move, relay::yes);
    c.secondaries = parent;
    for (int i = 0; i < list.n; i++) {
      const HitEffect& secondary = list.list[size_t(i)];
      const uint32_t roll = random(c, 100);
      if (!secondary.chance || roll < secondary.chance) {
        HitTarget st{t.pokemon, t ? TargetState::There : TargetState::Null};
        const Relay r = spread_move_hit(c, st, pokemon, move, &secondary, true, is_self);
        (void)r;
      }
    }
  }
  c.active_target = active_target;
  // 6. force switch
  if (is_move && move.force_switch) {
    if (t && c.b.at(t.pokemon).hp > 0 && c.b.at(pokemon).hp > 0 && can_switch(c.b, t.pokemon.side)) {
      const Relay drag = SV_EVENT(c, "DragOut", on(t.pokemon), pokemon, move);
      if (drag.truthy()) {
        c.b.at(t.pokemon).force_switch_flag = true;
      } else if (drag.is_false() && move.category == Category::Status) {
        SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
        attr_last_move(c, "[still]");
        dmg = relay::no;
      }
    }
  }
  if (!dmg.truthy_or_zero()) t.state = TargetState::False;
  const double original_hp = c.b.at(pokemon).hp;
  if (dmg.is_number() && t && !is_secondary && !is_self) {
    SV_EVENT(c, "DamagingHit", on(t.pokemon), pokemon, move, dmg, false, false, true);
    if (is_move && has(own, Callback::onAfterHit) && c.b.at(pokemon).hp) SV_SINGLE(c, "AfterHit", own, nullptr, on(t.pokemon), pokemon, move);
    SV_EVENT(c, "EmergencyExit", on(pokemon), {}, {}, relay::number(original_hp));
  }
  return dmg;
}

// BattleActions.tryMoveHit (battle-actions.ts:879): a move that targets a
// side or the field.
inline Relay try_move_hit(Ctx& c, Ref target, bool has_target, Ref pokemon, ActiveMove& move) {
  set_active_move(c, &move, pokemon, target);
  const Effect own = move.own();
  const Subject subject = has_target ? on(target) : Subject{};
  Relay hit_result = SV_SINGLE(c, "Try", own, nullptr, on(pokemon), target, move);
  if (hit_result.truthy()) hit_result = SV_SINGLE(c, "PrepareHit", own, nullptr, subject, pokemon, move);
  if (hit_result.truthy()) hit_result = SV_EVENT(c, "PrepareHit", on(pokemon), target, move);
  if (!hit_result.truthy()) {
    if (hit_result.is_false()) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
      attr_last_move(c, "[still]");
    }
    return relay::no;
  }
  if (move.target == Target::All) hit_result = SV_EVENT(c, "TryHitField", subject, pokemon, move);
  else hit_result = SV_EVENT(c, "TryHitSide", subject, pokemon, move);
  if (!hit_result.truthy()) {
    if (hit_result.is_false()) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
      attr_last_move(c, "[still]");
    }
    return relay::no;
  }
  return move_hit(c, target, has_target, pokemon, move);
}

// The accuracy of a later hit of a move that checks each (Triple Kick),
// before the events (hitStepMoveHitLoop).
inline Relay multi_accuracy(Ctx& c, Ref target, Ref pokemon, ActiveMove& move) {
  if (!move.accuracy) return relay::yes;
  double accuracy = move.accuracy;
  static constexpr double BOOST_TABLE[] = {1, 4.0 / 3, 5.0 / 3, 2, 7.0 / 3, 8.0 / 3, 3};
  if (!move.ignore_accuracy) {
    const SparseBoosts boosts = SV_EVENT(c, "ModifyBoost", on(pokemon), {}, {}, relay::boosts(sparse(c.b.at(pokemon).boosts))).boosts();
    const int boost = std::clamp(boosts.get(ACCURACY), -6, 6);
    if (boost > 0) accuracy *= BOOST_TABLE[boost];
    else accuracy /= BOOST_TABLE[-boost];
  }
  if (!move.ignore_evasion) {
    const SparseBoosts boosts = SV_EVENT(c, "ModifyBoost", on(target), {}, {}, relay::boosts(sparse(c.b.at(target).boosts))).boosts();
    const int boost = std::clamp(boosts.get(EVASION), -6, 6);
    if (boost > 0) accuracy /= BOOST_TABLE[boost];
    else if (boost < 0) accuracy *= BOOST_TABLE[-boost];
  }
  return relay::number(accuracy);
}
// randomChance(accuracy, 100) of an Accuracy event's answer.
inline bool accuracy_roll(Ctx& c, Relay accuracy) {
  const double value = accuracy.is_number() ? accuracy.number : 0;
  return double(random(c, 100)) < value;
}

// BattleActions.hitStepMoveHitLoop (battle-actions.ts:916).
inline Relay hit_step_move_hit_loop(Ctx& c, Ref target, Ref pokemon, ActiveMove& move) {
  Pokemon& user = c.b.at(pokemon);
  Relay dmg = relay::number(0);
  move.total_damage = 0;
  user.last_damage = 0;
  int target_hits = 1;
  if (move.multihit[0]) {
    if (move.multihit[0] != move.multihit[1]) {
      if (move.multihit[0] == 2 && move.multihit[1] == 5) {
        static constexpr int HITS[] = {2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5};
        target_hits = sample(c, HITS);
        if (target_hits < 4 && has_item(c, pokemon, Item::LoadedDice)) target_hits = 5 - int(random(c, 2));
      } else {
        target_hits = int(random(c, move.multihit[0], uint32_t(move.multihit[1]) + 1));
      }
    } else {
      target_hits = move.multihit[0];
    }
  }
  if (target_hits == 10 && has_item(c, pokemon, Item::LoadedDice)) target_hits -= int(random(c, 7));
  bool null_damage = true;
  Relay move_damage = relay::undefined;
  bool has_move_damage = false;
  const bool is_sleep_usable = move.sleep_usable || (move.source_effect.is_move() && data(move.source_effect.move()).sleep_usable);
  HitTarget copy{target, TargetState::There};
  int hit;
  for (hit = 1; hit <= target_hits; hit++) {
    if (dmg.is_false()) break;
    if (hit > 1 && user.status == Condition::Slp && !is_sleep_usable) break;
    if (!c.b.at(target).hp) break;
    move.hit_number = uint8_t(hit);
    move.last_hit = hit == target_hits;
    copy = {target, TargetState::There};
    if (move.smart_target != Tri::Undefined) {
      if (hit > 1) SV_ADD_MOVE(c, {part::text("-anim"), part::pokemon(c.b, pokemon), part::move(move.id), part::pokemon(c.b, target)});
      else retarget_last_move(c, target);
    }
    // like this (Triple Kick)
    if (move.multiaccuracy && hit > 1) {
      Relay accuracy = multi_accuracy(c, target, pokemon, move);
      accuracy = SV_EVENT(c, "ModifyAccuracy", on(target), pokemon, move, accuracy);
      if (!move.always_hit) {
        accuracy = SV_EVENT(c, "Accuracy", on(target), pokemon, move, accuracy);
        if (!accuracy.is_true() && !accuracy_roll(c, accuracy)) break;
      }
    }
    move_damage = spread_move_hit(c, copy, pokemon, move);
    has_move_damage = true;
    if (move_damage.is_false()) break;
    null_damage = false;
    // Each hit's damage is counted alone for Counter and its kind.
    dmg = relay::number(move_damage.is_true() || !move_damage.truthy() ? 0 : move_damage.number);
    move.total_damage += int32_t(dmg.number);
    each_event(c, event_of<"Update">());
    if (!user.hp) {
      hit++; // report the correct number of hits for multihit moves
      break;
    }
  }
  // hit is 1 higher than the actual hit count
  if (hit == 1) return relay::no;
  if (null_damage) dmg = relay::no;
  resolve_faints(c, false, false, !user.hp);
  if (move.multihit[0] && move.smart_target == Tri::Undefined) {
    SV_ADD(c, {part::text("-hitcount"), part::pokemon(c.b, target), part::number(hit - 1)});
  }
  if (move.total_damage || (move.struggle_recoil && dmg.is_number() && dmg.number == 0 && bool(copy))) {
    apply_recoil_damage(c, move.total_damage, move, pokemon);
  }
  if (copy && pokemon != copy.pokemon) {
    got_attacked(c, copy.pokemon, move.id, has_move_damage ? move_damage : relay::undefined, pokemon);
    if (move_damage.is_number()) {
      Pokemon& tp = c.b.at(copy.pokemon);
      tp.times_attacked = uint16_t(tp.times_attacked + (move.smart_target == Tri::True ? 1 : hit - 1));
    }
  }
  if (move.ohko != Ohko::None && !c.b.at(target).hp) SV_ADD(c, {part::text("-ohko")});
  if (!dmg.truthy_or_zero()) return dmg;
  each_event(c, event_of<"Update">());
  if (!suppressing_secondaries(c)) {
    // afterMoveSecondaryEvent
    const Effect own = move.own();
    SV_SINGLE(c, "AfterMoveSecondary", own, nullptr, copy ? on(copy.pokemon) : Subject{}, pokemon, move);
    if (copy) SV_EVENT(c, "AfterMoveSecondary", on(copy.pokemon), pokemon, move, relay::undefined, false, false, true);
    // One target, so the damage is the move's total.
    Pokemon& tp = c.b.at(target);
    if (tp.hp) {
      const double before = (tp.hurt_this_turn > 0 ? tp.hurt_this_turn : 0) + move.total_damage;
      SV_EVENT(c, "EmergencyExit", on(target), pokemon, {}, relay::number(before));
    }
  }
  return dmg;
}

// BattleActions.trySpreadMoveHit (battle-actions.ts:612), with its steps.
// `target` is the move's one target.
inline bool try_spread_move_hit(Ctx& c, Ref target, Ref pokemon, ActiveMove& move, bool not_active = false) {
  if (not_active) set_active_move(c, &move, pokemon, target);
  const Effect own = move.own();
  Relay hit_result = SV_SINGLE(c, "Try", own, nullptr, on(pokemon), target, move);
  if (hit_result.truthy()) hit_result = SV_SINGLE(c, "PrepareHit", own, nullptr, on(target), pokemon, move);
  if (hit_result.truthy()) hit_result = SV_EVENT(c, "PrepareHit", on(pokemon), target, move);
  if (!hit_result.truthy()) {
    if (hit_result.is_false()) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
      attr_last_move(c, "[still]");
    }
    return hit_result.not_fail();
  }
  Pokemon& user = c.b.at(pokemon);
  bool at_least_one_failure = false;
  bool hit_target = true;
  // A step's answer: whether the target stays, and whether it was a failure.
  const auto step = [&](Relay result) {
    if (!result.truthy_or_zero()) hit_target = false;
    at_least_one_failure = at_least_one_failure || result.is_false();
    if (move.smart_target == Tri::True && at_least_one_failure) move.smart_target = Tri::False;
    return hit_target;
  };
  do {
    // 0. check for semi invulnerability
    if (move.id != Move::HelpingHand) {
      Relay result;
      if (has_volatile(c.b, target, Condition::Commanding)) result = relay::no;
      else if (move.id == Move::Toxic && has_type(c, pokemon, Type::Poison)) result = relay::yes;
      else result = SV_EVENT(c, "Invulnerability", on(target), pokemon, move);
      if (result.is_false()) {
        if (move.smart_target == Tri::True) {
          move.smart_target = Tri::False;
        } else {
          if (!move.spread_hit) attr_last_move(c, "[miss]");
          SV_ADD(c, {part::text("-miss"), part::pokemon(c.b, pokemon), part::pokemon(c.b, target)});
        }
      }
      if (!step(result)) break;
    }
    // 1. run the 'TryHit' event (Protect, Magic Bounce, Volt Absorb, etc.)
    {
      Relay result = SV_EVENT(c, "TryHit", on(target), pokemon, move, relay::undefined, false, false, true);
      if (!result.is_true() && result.is_false()) {
        SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
        attr_last_move(c, "[still]");
      }
      if (!result.not_fail() && !result.truthy()) result = relay::no;
      if (!step(result)) break;
    }
    // 2. check for type immunity
    if (!step(relay::boolean(run_immunity(c, target, move, move.smart_target != Tri::True)))) break;
    // 3. check for various move-specific immunities
    {
      bool ok = true;
      if (move.has_flag(MoveFlag::Powder) && target != pokemon && !get_immunity(c, Condition::Powder, target)) {
        SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
        ok = false;
      } else if (!SV_SINGLE(c, "TryImmunity", own, nullptr, on(target), pokemon, move).truthy()) {
        SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
        ok = false;
      } else if (move.prankster_boosted && has_ability(c, pokemon, Ability::Prankster) && !is_ally(target, pokemon) &&
                 !get_immunity(c, Condition::Prankster, target)) {
        if (c.b.at(target).illusion || !(move.hit.status != Condition::None && !get_immunity(c, move.hit.status, target))) {
          hint(c, "Since gen 7, Dark is immune to Prankster moves.");
        }
        SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
        ok = false;
      }
      if (!step(relay::boolean(ok))) break;
    }
    // 4. check accuracy
    {
      c.active_target = target;
      bool hit = true;
      bool immune = false;
      Relay accuracy = move.accuracy ? relay::number(move.accuracy) : relay::yes;
      if (move.ohko != Ohko::None) { // bypasses accuracy modifiers
        if (!is_semi_invulnerable(c, target)) {
          double value = 30;
          if (move.ohko == Ohko::Ice && !has_type(c, pokemon, Type::Ice)) value = 20;
          if (!has_volatile(c.b, target, Condition::Dynamax) && user.level >= c.b.at(target).level &&
              (move.ohko == Ohko::Yes || !has_type(c, target, Type::Ice))) {
            value += user.level - c.b.at(target).level;
            accuracy = relay::number(value);
          } else {
            SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[ohko]")});
            immune = true;
          }
        }
      } else {
        accuracy = SV_EVENT(c, "ModifyAccuracy", on(target), pokemon, move, accuracy);
        if (!accuracy.is_true()) {
          int boost = 0;
          if (!move.ignore_accuracy) {
            const SparseBoosts boosts = SV_EVENT(c, "ModifyBoost", on(pokemon), {}, {}, relay::boosts(sparse(user.boosts))).boosts();
            boost = std::clamp(boosts.get(ACCURACY), -6, 6);
          }
          if (!move.ignore_evasion) {
            const SparseBoosts boosts = SV_EVENT(c, "ModifyBoost", on(target), {}, {}, relay::boosts(sparse(c.b.at(target).boosts))).boosts();
            boost = std::clamp(boost - boosts.get(EVASION), -6, 6);
          }
          double value = accuracy.is_number() ? accuracy.number : 0;
          if (boost > 0) value = trunc(value * (3 + boost) / 3);
          else if (boost < 0) value = trunc(value * 3 / (3 - boost));
          accuracy = relay::number(value);
        }
      }
      if (!immune) {
        if (move.always_hit || (move.id == Move::Toxic && has_type(c, pokemon, Type::Poison)) ||
            (move.target == Target::Self && move.category == Category::Status && !is_semi_invulnerable(c, target))) {
          accuracy = relay::yes; // bypasses ohko accuracy modifiers
        } else {
          accuracy = SV_EVENT(c, "Accuracy", on(target), pokemon, move, accuracy);
        }
        if (!accuracy.is_true() && !accuracy_roll(c, accuracy)) {
          if (move.smart_target == Tri::True) {
            move.smart_target = Tri::False;
          } else {
            if (!move.spread_hit) attr_last_move(c, "[miss]");
            SV_ADD(c, {part::text("-miss"), part::pokemon(c.b, pokemon), part::pokemon(c.b, target)});
          }
          if (move.ohko == Ohko::None && has_item(c, pokemon, Item::BlunderPolicy) && use_item(c, pokemon)) {
            boost(c, sparse({{SPE, 2}}), pokemon);
          }
          hit = false;
        }
      }
      if (!step(relay::boolean(hit && !immune))) break;
    }
    // 5. break protection effects
    if (move.breaks_protect) {
      bool broke = false;
      for (const Condition v : {Condition::BanefulBunker, Condition::BurningBulwark, Condition::KingsShield, Condition::Obstruct,
                                Condition::Protect, Condition::SilkTrap, Condition::SpikyShield}) {
        if (remove_volatile(c, target, v)) broke = true;
      }
      for (const Condition sc : {Condition::QuickGuard, Condition::WideGuard}) {
        if (remove_side_condition(c, target.side, sc)) broke = true;
      }
      if (broke) {
        if (move.id == Move::Feint) {
          SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Feint")});
        } else {
          SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::move_fullname(move.id), part::text("[broken]")});
        }
        delete_volatile(c, target, Condition::Stall);
      }
    }
    // 6. steal positive boosts (Spectral Thief): not a move of Gen 9.
    if (move.steals_boosts) unported("a move that steals boosts");
    // 7. loop that processes each hit of the move
    step(hit_step_move_hit_loop(c, target, pokemon, move));
  } while (false);
  move.hit_target = hit_target ? target : Ref{};
  move.has_hit_targets = true;
  if (!hit_target && !at_least_one_failure) user.move_this_turn_result = MoveResult::Null;
  return hit_target;
}

// ---------------------------------------------------------------------------
// Using a move.
// ---------------------------------------------------------------------------
// Pokemon.getMoveTargets (pokemon.ts) in singles: the targets (two at most:
// for a move that targets everything, the user and then the foe) and those
// whose Pressure counts.
struct MoveTargets {
  std::array<Ref, 2> targets{}, pressure{};
  int n = 0, n_pressure = 0;
};
inline MoveTargets get_move_targets(Ctx& c, Ref pokemon, ActiveMove& move, Ref target) {
  MoveTargets out;
  const Ref self = ally_with_hp(c.b, pokemon.side);
  const Ref foe_any = active_of(c.b, pokemon.side ^ 1);
  const Ref foe = ally_with_hp(c.b, pokemon.side ^ 1);
  const auto includes = [&](Ref r) { return (out.n > 0 && out.targets[0] == r) || (out.n > 1 && out.targets[1] == r); };
  bool simple = false;
  switch (move.target) {
  case Target::All:
  case Target::FoeSide:
  case Target::AllySide:
  case Target::AllyTeam:
    if (move.target != Target::FoeSide && self) out.targets[size_t(out.n++)] = self;
    if (move.target != Target::AllySide && move.target != Target::AllyTeam && foe_any) out.targets[size_t(out.n++)] = foe_any;
    if (out.n && !includes(target)) retarget_last_move(c, out.targets[size_t(out.n - 1)]);
    break;
  case Target::AllAdjacent:
  case Target::AllAdjacentFoes:
    if (foe) out.targets[size_t(out.n++)] = foe;
    if (out.n && !includes(target)) retarget_last_move(c, out.targets[size_t(out.n - 1)]);
    break;
  case Target::Allies:
    if (self) out.targets[size_t(out.n++)] = self;
    break;
  default: {
    simple = true;
    const Ref selected = target;
    if (!target || (c.b.at(target).fainted && !is_ally(target, pokemon))) {
      const Ref possible = get_random_target(c, pokemon, move.id, move.target);
      if (!possible) return out;
      target = possible;
    }
    if (move.smart_target == Tri::True) move.smart_target = Tri::False; // getSmartTargets: no second target
    out.targets[size_t(out.n++)] = target;
    if (c.b.at(target).fainted && !move.has_flag(MoveFlag::Futuremove)) return MoveTargets{};
    if (selected != target) retarget_last_move(c, target);
    break;
  }
  }
  (void)simple;
  out.pressure = out.targets;
  out.n_pressure = out.n;
  if (move.target == Target::FoeSide) out.n_pressure = 0;
  if (move.has_flag(MoveFlag::Mustpressure)) {
    out.n_pressure = 0;
    if (foe) out.pressure[size_t(out.n_pressure++)] = foe;
  }
  return out;
}

constexpr MoveResult as_move_result(const Relay& r) {
  if (r.is_true()) return MoveResult::True;
  if (r.is_false()) return MoveResult::False;
  if (r.undefined()) return MoveResult::Undefined;
  return r.truthy() ? MoveResult::True : MoveResult::Null;
}

// The move an effect is, as the object it is while in use: the handler's
// own move when the effect in progress is a move.
inline ActiveMove* effect_move(Ctx& c, Effect e) {
  if (!e.is_move()) return nullptr;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move;
  if (c.active_move && c.active_move->id == e.move()) return c.active_move;
  return nullptr;
}

// BattleActions.useMoveInner (battle-actions.ts:441).
inline Relay use_move_inner(Ctx& c, ActiveMove& move, Ref pokemon, UseMoveOptions options) {
  Pokemon& user = c.b.at(pokemon);
  Ref target = options.target;
  bool target_defined = options.target_given;
  SourceEffect source_effect = options.source_effect;
  if (!source_effect && !options.source_effect_null && c.effect) {
    source_effect = SourceEffect(c.effect);
    source_effect.move = effect_move(c, c.effect);
  }
  if (source_effect && (source_effect.effect.is(Item::CustapBerry) || id_of(source_effect.effect) == "instruct")) source_effect = SourceEffect();
  user.last_move_used = move.id;
  user.last_move_used_type = move.type;
  if (c.active_move) {
    move.priority = c.active_move->priority;
    if (!move.has_bounced) move.prankster_boosted = c.active_move->prankster_boosted;
  }
  const Target base_target = move.target;
  const Relay modified = SV_EVENT(c, "ModifyTarget", on(pokemon), target, move, relay::pokemon(target), true);
  if (modified.kind == Relay::Kind::Pokemon && modified.pokemon != target) target = modified.pokemon, target_defined = true;
  if (!target_defined) target = get_random_target(c, pokemon, move.id, move.target);
  if (move.target == Target::Self || move.target == Target::Allies) target = pokemon;
  if (source_effect) {
    move.source_effect = source_effect.effect;
    move.ignore_ability = source_effect.move ? source_effect.move->ignore_ability : false;
  }
  set_active_move(c, &move, pokemon, target);

  const Effect own = move.own();
  SV_SINGLE(c, "ModifyType", own, nullptr, on(pokemon), target, move, relay::yes);
  SV_SINGLE(c, "ModifyMove", own, nullptr, on(pokemon), target, move, relay::yes);
  if (base_target != move.target) target = get_random_target(c, pokemon, move.id, move.target);
  SV_EVENT(c, "ModifyType", on(pokemon), target, move, relay::yes);
  const Relay still_a_move = SV_EVENT(c, "ModifyMove", on(pokemon), target, move, relay::yes);
  user.last_move_used_type = move.type; // lastMoveUsed is this move, as the events have left it
  if (base_target != move.target) target = get_random_target(c, pokemon, move.id, move.target);
  if (!still_a_move.truthy() || user.fainted) return relay::no;

  if (!c.out.quiet) {
    Line line = make_line({part::text("move"), part::pokemon(c.b, pokemon), part::move(move.id),
                           target ? part::pokemon(c.b, target) : part::text("null")});
    if (source_effect) line.parts[line.n++] = part::from(source_effect.effect);
    c.out.last_move_line = int32_t(c.out.log.size());
    c.out.log.push_back(line);
    c.out.log_lines++;
  }
  if (!target) {
    attr_last_move(c, "[notarget]");
    SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
    return relay::no;
  }
  const MoveTargets targets = get_move_targets(c, pokemon, move, target);
  if (targets.n) target = targets.targets[size_t(targets.n - 1)]; // in case of redirection

  const bool caller_is_move = source_effect && source_effect.effect.is_move() && data(source_effect.effect.move()).pp;
  if (!source_effect || caller_is_move) {
    double extra_pp = 0;
    for (int i = 0; i < targets.n_pressure; i++) {
      const Relay drop = SV_EVENT(c, "DeductPP", on(targets.pressure[size_t(i)]), pokemon, move);
      if (!drop.is_true()) extra_pp += drop.is_number() ? drop.number : 0;
    }
    if (extra_pp > 0) deduct_pp(c, pokemon, caller_is_move ? source_effect.effect.move() : move.id, int(extra_pp));
  }

  Relay try_move = SV_SINGLE(c, "TryMove", own, nullptr, on(pokemon), target, move);
  if (try_move.truthy()) try_move = SV_EVENT(c, "TryMove", on(pokemon), target, move);
  if (!try_move.truthy()) return try_move;

  if (move.selfdestruct == SelfDestruct::Always) faint(c, pokemon, pokemon, own);

  bool move_result = false;
  if (is_field_target(move.target)) {
    const Relay damage_ = try_move_hit(c, targets.n ? targets.targets[0] : Ref{}, targets.n > 0, pokemon, move);
    if (damage_.not_fail()) user.move_this_turn_result = MoveResult::Null;
    if (damage_.truthy_or_zero() || damage_.undefined()) move_result = true;
  } else {
    if (!targets.n) {
      attr_last_move(c, "[notarget]");
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, pokemon)});
      return relay::no;
    }
    move_result = try_spread_move_hit(c, targets.targets[0], pokemon, move);
  }
  if (move.self_boost && move_result) {
    HitEffect self;
    self.present = true;
    self.boosts = move.self_boost;
    move_hit(c, pokemon, true, pokemon, move, &self, false, true);
  }
  if (!user.hp) faint(c, pokemon, pokemon, own);

  if (!move_result) {
    const double original_hp = user.hp;
    SV_SINGLE(c, "MoveFail", own, nullptr, on(target), pokemon, move);
    if (pokemon != target && move.category != Category::Status) {
      SV_EVENT(c, "EmergencyExit", on(pokemon), pokemon, {}, relay::number(original_hp));
    }
    return relay::no;
  }
  if (!suppressing_secondaries(c) && !move.has_flag(MoveFlag::Futuremove)) {
    const double original_hp = user.hp;
    SV_SINGLE(c, "AfterMoveSecondarySelf", own, nullptr, on(pokemon), target, move);
    SV_EVENT(c, "AfterMoveSecondarySelf", on(pokemon), target, move);
    if (pokemon != target && move.category != Category::Status) {
      SV_EVENT(c, "EmergencyExit", on(pokemon), pokemon, {}, relay::number(original_hp));
    }
  }
  return relay::yes;
}

// BattleActions.useMove (battle-actions.ts:429), of a move object.
inline Relay use_move_object(Ctx& c, ActiveMove& move, Ref pokemon, UseMoveOptions options) {
  Pokemon& user = c.b.at(pokemon);
  user.move_this_turn_result = MoveResult::Undefined;
  const Relay result = use_move_inner(c, move, pokemon, options);
  if (user.move_this_turn_result == MoveResult::Undefined) user.move_this_turn_result = as_move_result(result);
  return result;
}
// useMove of a move by name: a fresh object. True when the move did something.
inline bool use_move(Ctx& c, Move move, Ref pokemon, UseMoveOptions options) {
  return use_move_object(c, c.new_move(move), pokemon, options).truthy();
}
// useMove of a move object a handler made (Magic Bounce's bounced move).
inline bool use_move(Ctx& c, ActiveMove& move, Ref pokemon, UseMoveOptions options = {}) {
  return use_move_object(c, move, pokemon, options).truthy();
}

// BattleActions.runMove (battle-actions.ts:267) of a move object: the action's.
inline void run_move_object(Ctx& c, ActiveMove& base, Ref pokemon, int target_loc, RunMoveOptions options) {
  Pokemon& user = c.b.at(pokemon);
  user.active_move_actions++;
  const bool external = options.external_move;
  SourceEffect source_effect = options.source_effect;
  Ref target = get_target(c, pokemon, base.id, base.target, target_loc, options.original_target);
  ActiveMove* base_move = &base;
  const int8_t priority = base.priority;
  const bool prankster_boosted = base.prankster_boosted;
  if (base.id != Move::Struggle && !external) {
    const Relay changed = SV_EVENT(c, "OverrideAction", on(pokemon), target, base);
    if (changed.kind == Relay::Kind::Move) {
      base_move = &c.new_move(changed.move());
      base_move->priority = priority;
      if (prankster_boosted) base_move->prankster_boosted = true;
      target = get_random_target(c, pokemon, base_move->id, base_move->target);
    }
  }
  ActiveMove* move = base_move;
  move->is_external = external;
  set_active_move(c, move, pokemon, target);

  const Relay will_try = SV_EVENT(c, "BeforeMove", on(pokemon), target, *move);
  if (!will_try.truthy()) {
    SV_EVENT(c, "MoveAborted", on(pokemon), target, *move);
    clear_active_move(c, true);
    // false counts as the move failing (for Stomping Tantrum); null does not.
    user.move_this_turn_result = will_try.is_false() ? MoveResult::False : MoveResult::Null;
    return;
  }
  // Used exclusively for a hint later.
  if (move->has_flag(MoveFlag::Cantusetwice) && user.last_move == move->id) add_volatile(c, pokemon, condition_of(move->id));
  const Effect own = move->own();
  if (has(own, Callback::beforeMoveCallback)) {
    if (direct_call(c, own, Callback::beforeMoveCallback, on(pokemon), target, move).truthy()) {
      clear_active_move(c, true);
      user.move_this_turn_result = MoveResult::False;
      return;
    }
  }
  user.last_damage = 0;
  if (!external) {
    const Move locked = get_locked_move(c, pokemon);
    if (locked == Move::None) {
      if (!deduct_pp(c, pokemon, base_move->id) && move->id != Move::Struggle) {
        // `recharge` is no move of Showdown's data: its name there is its id.
        SV_ADD(c, {part::text("cant"), part::pokemon(c.b, pokemon), part::text("nopp"),
                move->id == Move::Recharge ? part::text("recharge") : part::move(move->id)});
        clear_active_move(c, true);
        user.move_this_turn_result = MoveResult::False;
        return;
      }
    } else {
      source_effect = SourceEffect(effect(Condition::Lockedmove));
    }
    move_used(c, pokemon, *move, target_loc);
  }
  // Dancer Petal Dance hack.
  const bool no_lock = external && !has_volatile(c.b, pokemon, Condition::Lockedmove);

  UseMoveOptions use;
  use.target = target, use.target_given = true;
  use.source_effect = source_effect;
  // A move run with no source effect has none: the effect in progress is not it.
  use.source_effect_null = !source_effect && !c.effect;
  const bool did_something = use_move_object(c, *base_move, pokemon, use).truthy();
  // lastMove is the move object itself: what its use changed of it shows there.
  if (!external && user.last_move == base_move->id) user.last_move_target = base_move->target;
  c.b.last_successful_move_this_turn = did_something && c.active_move ? c.active_move->id : Move::None;
  if (c.active_move) move = c.active_move;
  SV_SINGLE(c, "AfterMove", move->own(), nullptr, on(pokemon), target, *move);
  SV_EVENT(c, "AfterMove", on(pokemon), target, *move);
  if (move->has_flag(MoveFlag::Cantusetwice) && remove_volatile(c, pokemon, condition_of(move->id))) {
    SV_ADD(c, {part::text("-hint"), part::between("Some effects can force a Pokemon to use ", part::move(move->id), " again in a row.")});
  }
  // Dancer's activation order is unlike any other event's, so it is handled apart.
  if (move->has_flag(MoveFlag::Dance) && did_something && !move->is_external) {
    const Ref other = active_of(c.b, pokemon.side ^ 1);
    if (other && !c.b.at(other).fainted && has_ability(c, other, Ability::Dancer) && !is_semi_invulnerable(c, other)) {
      const Ref target_of_first = c.active_target;
      if (!resolve_faints(c) && !c.b.at(other).fainted) {
        SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, other), part::text("ability: Dancer")});
        const Ref dancers_target = !is_ally(target_of_first, other) && is_ally(pokemon, other) ? target_of_first : pokemon;
        const Move danced = move->id;
        run_move(c, danced, other, get_loc_of(other, dancers_target), {.source_effect = effect(Ability::Dancer), .external_move = true});
      }
    }
  }
  if (no_lock) delete_volatile(c, pokemon, Condition::Lockedmove);
  resolve_faints(c);
  check_win(c);
}
inline void run_move(Ctx& c, Move move, Ref pokemon, int target_loc, RunMoveOptions options) {
  run_move_object(c, c.new_move(move), pokemon, target_loc, options);
}

// ---------------------------------------------------------------------------
// Terastallization.
// ---------------------------------------------------------------------------
// BattleActions.terastallize (battle-actions.ts:1985).
inline void terastallize(Ctx& c, Ref pokemon) {
  Pokemon& p = c.b.at(pokemon);
  const Species base = data(p.species).base_species;
  const Type type = p.tera_type;
  if (base == Species::Ogerpon && type != Type::Fire && type != Type::Grass && type != Type::Rock && type != Type::Water &&
      (!p.illusion || data(c.b.at(p.illusion).species).base_species == Species::Ogerpon)) {
    hint(c, "If Ogerpon Terastallizes into a type other than Fire, Grass, Rock, or Water, the game crashes.", -1, pokemon.side);
    return;
  }
  if (p.illusion) {
    const Species seen = data(c.b.at(p.illusion).species).base_species;
    if (seen == Species::Ogerpon || seen == Species::Terapagos) SV_SINGLE(c, "End", effect(Ability::Illusion), &p.ability_state, on(pokemon));
  }
  SV_ADD(c, {part::text("-terastallize"), part::pokemon(c.b, pokemon), part::type(type)});
  p.terastallized = type;
  for (Pokemon& ally : c.b.sides[pokemon.side].pokemon) ally.can_terastallize = CanTera::No;
  p.added_type = Type::None;
  p.known_type = true;
  p.apparent_type = types_of({type});
  if (base == Species::Ogerpon) {
    // The Tera form of the mask it wears: `ogerpon` + its form + `tera`.
    const Species plain = data(p.species).battle_only != Species::None ? data(p.species).battle_only : p.species;
    Species tera = Species::None;
    switch (plain) {
    case Species::Ogerpon: tera = Species::OgerponTealTera; break;
    case Species::OgerponWellspring: tera = Species::OgerponWellspringTera; break;
    case Species::OgerponHearthflame: tera = Species::OgerponHearthflameTera; break;
    case Species::OgerponCornerstone: tera = Species::OgerponCornerstoneTera; break;
    default: unported("an Ogerpon that is no Ogerpon"); break;
    }
    forme_change(c, pokemon, tera, {}, true);
  }
  if (p.species == Species::TerapagosTerastal) forme_change(c, pokemon, Species::TerapagosStellar, {}, true);
  if (data(p.species).base_species == Species::Morpeko && !p.transformed && p.base_species != p.species) {
    p.forme_regression = true;
    p.base_species = p.species;
    c.b.stamps++; // a species can answer events (Present)
    p.details_species = p.species;
  }
  SV_EVENT(c, "AfterTerastallization", on(pokemon));
}

} // namespace sv
