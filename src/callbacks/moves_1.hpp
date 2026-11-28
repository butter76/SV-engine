// Handlers of the moves, and the conditions they carry (data/moves.ts), from `acrobatics` to `dig`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// --- acrobatics ---
SV_HANDLER(Move, Acrobatics, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  if (mon(c, t.pokemon).item == Item::None) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- acupressure ---
SV_HANDLER(Move, Acupressure, onHit) {
  const Pokemon& target = mon(c, t.pokemon);
  std::array<int, BOOST_STATS> stats{};
  uint32_t n = 0;
  for (int stat = 0; stat < BOOST_STATS; stat++) {
    if (target.boosts[stat] < 6) stats[n++] = stat;
  }
  if (!n) return relay::no;
  const int random_stat = stats[random(c, n)];
  boost(c, sparse({{random_stat, 2}}));
  return relay::undefined;
}

// --- afteryou ---
SV_HANDLER(Move, AfterYou, onHit) {
  // `if (this.activePerHalf === 1) return false;`: singles. What follows
  // (the target's action goes first) needs a second active Pokémon.
  return relay::no;
}

// --- alluringvoice ---
SV_HANDLER(Move, AlluringVoice, secondaryOnHit) {
  if (t.pokemon && mon(c, t.pokemon).stats_raised_this_turn) add_volatile(c, t.pokemon, Condition::Confusion, source, *c.event.move);
  return relay::undefined;
}

// --- allyswitch ---
SV_HANDLER(Move, AllySwitch, onPrepareHit) { return add_volatile(c, t.pokemon, Condition::AllySwitch); }
SV_HANDLER(Move, AllySwitch, onHit) {
  // In singles `success` is false at once: there is no ally to change places
  // with, and so no swapPosition.
  add(c, {part::text("-fail"), part::pokemon(c.b, t.pokemon), part::text("move: Ally Switch")});
  attr_last_move(c, "[still]");
  return relay::not_fail;
}
SV_HANDLER(Condition, AllySwitch, onStart) {
  c.effect_state->counter = 3;
  return relay::undefined;
}
SV_HANDLER(Condition, AllySwitch, onRestart) {
  const int counter = c.effect_state->counter ? c.effect_state->counter : 1;
  const bool success = random_chance(c, 1, uint32_t(counter));
  if (!success) {
    delete_volatile(c, t.pokemon, Condition::AllySwitch);
    return relay::no;
  }
  if (c.effect_state->counter < data(c.effect.condition()).counter_max) c.effect_state->counter *= 3;
  c.effect_state->duration = 2;
  return relay::undefined;
}

// --- aquaring ---
SV_HANDLER(Condition, AquaRing, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Aqua Ring")});
  return relay::undefined;
}
SV_HANDLER(Condition, AquaRing, onResidual) {
  heal(c, double(mon(c, t.pokemon).base_maxhp) / 16);
  return relay::undefined;
}

// --- assurance ---
SV_HANDLER(Move, Assurance, basePowerCallback) {
  // basePowerCallback(pokemon, target, move). hurtThisTurn is null, or the HP
  // the target was left with, which is falsy at 0.
  const ActiveMove& move = *c.event.move;
  if (mon(c, source).hurt_this_turn > 0) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- attract ---
inline bool opposite_genders(Ctx& c, Ref a, Ref b) {
  const Gender ga = mon(c, a).gender, gb = mon(c, b).gender;
  return (ga == Gender::Male && gb == Gender::Female) || (ga == Gender::Female && gb == Gender::Male);
}
SV_HANDLER(Condition, Attract, onStart) {
  const Ref pokemon = t.pokemon;
  if (!opposite_genders(c, pokemon, source)) return relay::no;
  if (!SV_EVENT(c, "Attract", on(pokemon), source).truthy()) return relay::no;
  if (source_effect.is(Ability::CuteCharm)) {
    add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Attract"), part::text("[from] ability: Cute Charm"), part::of(c.b, source)});
  } else if (source_effect.is(Item::DestinyKnot)) {
    add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Attract"), part::text("[from] item: Destiny Knot"), part::of(c.b, source)});
  } else {
    add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Attract")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Attract, onUpdate) {
  const Ref src = c.effect_state->source;
  if (src && !mon(c, src).is_active && has_volatile(c.b, t.pokemon, Condition::Attract)) remove_volatile(c, t.pokemon, Condition::Attract);
  return relay::undefined;
}
SV_HANDLER(Condition, Attract, onBeforeMove) {
  add(c, {part::text("-activate"), part::pokemon(c.b, t.pokemon), part::text("move: Attract"), part::of(c.b, c.effect_state->source)});
  if (random_chance(c, 1, 2)) {
    add(c, {part::text("cant"), part::pokemon(c.b, t.pokemon), part::text("Attract")});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Attract, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Attract"), part::text("[silent]")});
  return relay::undefined;
}
SV_HANDLER(Move, Attract, onTryImmunity) { return relay::boolean(opposite_genders(c, t.pokemon, source)); }

// --- aurawheel ---
SV_HANDLER(Move, AuraWheel, onTry) {
  // onTry(source): the event's target is the user.
  const Ref user = t.pokemon;
  if (data(mon(c, user).species).base_species == Species::Morpeko) return relay::undefined;
  attr_last_move(c, "[still]");
  add(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("move: Aura Wheel")});
  hint(c, "Only a Pokemon whose form is Morpeko or Morpeko-Hangry can use this move.");
  return relay::null;
}
SV_HANDLER(Move, AuraWheel, onModifyType) {
  ActiveMove& move = *c.event.move;
  if (mon(c, t.pokemon).species == Species::MorpekoHangry) move.type = Type::Dark;
  else move.type = Type::Electric;
  return relay::undefined;
}

// --- auroraveil ---
SV_HANDLER(Move, AuroraVeil, onTry) { return relay::boolean(is_weather(c, {Condition::Hail, Condition::Snowscape})); }
SV_HANDLER(Condition, AuroraVeil, durationCallback) {
  if (source && has_item(c, source, Item::LightClay)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, AuroraVeil, onAnyModifyDamage) {
  // onAnyModifyDamage(damage, source, target, move): the event's target is
  // the attacker and its source the defender.
  const Ref attacker = t.pokemon, defender = source;
  const ActiveMove& move = *c.event.move;
  if (defender != attacker && defender.side == c.effect_state->target_side) {
    if ((side_condition_state(c.b, defender.side, Condition::Reflect) && move.category == Category::Physical) ||
        (side_condition_state(c.b, defender.side, Condition::LightScreen) && move.category == Category::Special)) {
      return relay::undefined;
    }
    if (!c.event.move->hit_data_of(defender).crit && !move.infiltrates) {
      // activePerHalf is 1.
      chain_modify(c, 0.5);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Condition, AuroraVeil, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("move: Aurora Veil")});
  return relay::undefined;
}
SV_HANDLER(Condition, AuroraVeil, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("move: Aurora Veil")});
  return relay::undefined;
}

// --- avalanche ---
SV_HANDLER(Move, Avalanche, basePowerCallback) {
  const ActiveMove& move = *c.event.move;
  const Pokemon& user = mon(c, t.pokemon);
  bool damaged_by_target = false;
  for (int i = 0; i < user.n_attacked_by; i++) {
    const Attacker& p = user.attacked_by[size_t(i)];
    if (p.source == source && p.damage > 0 && p.this_turn) damaged_by_target = true;
  }
  if (damaged_by_target) return relay::number(move.base_power * 2);
  return relay::number(move.base_power);
}

// --- axekick ---
SV_HANDLER(Move, AxeKick, onMoveFail) {
  // this.damage(source.baseMaxhp / 2, source, source, this.dex.conditions.get('Axe Kick')).
  // Showdown has no condition of that name and makes an empty one, named for
  // its id: `axekick`. The tables have no such condition (it is not in
  // tools/gen_tables.cjs's MADE_UP), so the damage is dealt as by another of
  // the made-up ones, which nothing tells apart from it, and the line that
  // names it is then written as Showdown writes it.
  const size_t lines = c.out.log.size();
  damage(c, double(mon(c, source).base_maxhp) / 2, source, source, effect(Condition::Mindblown));
  for (size_t i = lines; i < c.out.log.size(); i++) {
    Line& line = c.out.log[i];
    for (int k = 0; k < line.n; k++) {
      Part& p = line.parts[size_t(k)];
      if (p.kind == Part::Kind::Fullname && p.effect_kind == EffectKind::Condition && p.id() == uint16_t(Condition::Mindblown)) {
        p = part::text("[from] axekick");
      }
    }
  }
  return relay::undefined;
}

// --- banefulbunker, burningbulwark ---
// The two conditions' onTryHit: Protect, and a status for whoever made contact.
inline Relay protect_and_punish(Ctx& c, Ref target, Ref source, ActiveMove& move, bool block_status, Condition status, Move punisher) {
  if (check_move_bypasses_protect(c, move, source, target, block_status)) return relay::undefined;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  if (const EffectState* lockedmove = volatile_state(c.b, source, Condition::Lockedmove)) {
    // Outrage counter is reset
    if (lockedmove->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
  // this.dex.getActiveMove(...): the status is from a move that is not in use.
  if (check_move_makes_contact(c, move, source, target)) try_set_status(c, source, status, target, SourceEffect(punisher));
  return relay::not_fail;
}
SV_HANDLER(Move, BanefulBunker, onPrepareHit) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(t.pokemon));
}
SV_HANDLER(Move, BanefulBunker, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, BanefulBunker, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, BanefulBunker, onTryHit) {
  return protect_and_punish(c, t.pokemon, source, *c.event.move, true, Condition::Psn, Move::BanefulBunker);
}
SV_HANDLER(Condition, BanefulBunker, onHit) {
  // `if (move.isZOrMaxPowered && ...)`: no move of Gen 9 is.
  return relay::undefined;
}

// --- barbbarrage ---
SV_HANDLER(Move, BarbBarrage, onBasePower) {
  // onBasePower(basePower, pokemon, target)
  const Condition status = mon(c, source).status;
  if (status == Condition::Psn || status == Condition::Tox) chain_modify(c, 2);
  return relay::undefined;
}

// --- batonpass ---
SV_HANDLER(Move, BatonPass, onHit) {
  const Ref target = t.pokemon;
  if (!can_switch(c.b, target.side) || has_volatile(c.b, target, Condition::Commanded)) {
    attr_last_move(c, "[still]");
    add(c, {part::text("-fail"), part::pokemon(c.b, target)});
    return relay::not_fail;
  }
  return relay::undefined;
}
SV_HANDLER(Move, BatonPass, selfOnHit) {
  mon(c, t.pokemon).skip_pursuit = true;
  return relay::undefined;
}

} // namespace sv
