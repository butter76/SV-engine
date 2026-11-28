// Handlers of the moves, and the conditions they carry (data/moves.ts), from `magneticflux` to `reversal`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

namespace m4 {
// `effect.secondaries` of an event's effect: the move in use's, or the
// move's own when the effect is a move by name; nothing else has any.
inline bool effect_has_secondaries(Ctx& c, Effect e) {
  if (!e.is_move()) return false;
  if (c.event.move && c.event.move->id == e.move()) return c.event.move->n_secondaries > 0;
  return data(e.move()).n_secondaries > 0;
}

// What a protecting volatile does to the user of the move it blocked: a
// move it was locked into for one more turn (Outrage) is over.
inline void protect_ends_locked_move(Ctx& c, Ref source) {
  if (const EffectState* lockedmove = volatile_state(c.b, source, Condition::Lockedmove)) {
    if (lockedmove->duration == 2) delete_volatile(c, source, Condition::Lockedmove);
  }
}

// `item.onEat` as a truth: the handler is there, and is not the constant
// `false` (the berries that only lower EVs).
constexpr bool berry_has_on_eat(Item item) {
  if (!has(effect(item), Callback::onEat)) return false;
  for (const Item none : {Item::GrepaBerry, Item::HondewBerry, Item::KelpsyBerry, Item::PomegBerry, Item::QualotBerry, Item::TamatoBerry}) {
    if (item == none) return false;
  }
  return true;
}
} // namespace m4

// --- magneticflux ---
SV_HANDLER(Move, MagneticFlux, onHitSide) {
  // side.allies(): in singles the side's active Pokémon, if it has HP.
  const Ref ally = ally_with_hp(c.b, t.side);
  ActiveMove& move = *c.event.move;
  const bool targeted = ally && has_ability(c, ally, {Ability::Plus, Ability::Minus}) &&
                        (!has_volatile(c.b, ally, Condition::MaxGuard) || SV_EVENT(c, "TryHit", on(ally), source, move).truthy());
  if (!targeted) return relay::no;
  bool did_something = false;
  did_something = boost(c, sparse({{DEF, 1}, {SPD, 1}}), ally, source, move, false, true).truthy() || did_something;
  return relay::boolean(did_something);
}

// --- magnetrise ---
SV_HANDLER(Move, MagnetRise, onTry) {
  // onTry(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const Ref target = source;
  if (has_volatile(c.b, target, Condition::SmackDown) || has_volatile(c.b, target, Condition::Ingrain)) return relay::no;
  if (pseudo_weather_state(c.b, effect(Condition::Gravity))) {
    add(c, {part::text("cant"), part::pokemon(c.b, user), part::text("move: Gravity"), part::move(c.event.move->id)});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MagnetRise, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Magnet Rise")});
  return relay::undefined;
}
SV_HANDLER(Condition, MagnetRise, onImmunity) {
  // The Immunity event is run for statuses and the like, never for a type
  // of move, so this is never true.
  if (value.type() == Type::Ground) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, MagnetRise, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Magnet Rise")});
  return relay::undefined;
}

// --- maxguard: a volatile of Dynamax, which nothing in Gen 9 gives ---
SV_HANDLER(Condition, MaxGuard, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Max Guard")});
  return relay::undefined;
}
SV_HANDLER(Condition, MaxGuard, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  static constexpr std::string_view BYPASSES[] = {
      "acupressure", "afteryou",   "allyswitch",    "aromatherapy", "aromaticmist", "coaching",  "confide",
      "copycat",     "curse",      "decorate",      "doomdesire",   "feint",        "futuresight", "gmaxoneblow",
      "gmaxrapidflow", "healbell", "holdhands",     "howl",         "junglehealing", "lifedew",  "meanlook",
      "perishsong",  "playnice",   "powertrick",    "roar",         "roleplay",     "tearfullook"};
  for (const std::string_view id : BYPASSES) {
    if (id_of(move.id) == id) return relay::undefined;
  }
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Max Guard")});
  }
  m4::protect_ends_locked_move(c, source);
  return relay::not_fail;
}

// --- meanlook ---
SV_HANDLER(Move, MeanLook, onHit) { return add_volatile(c, t.pokemon, Condition::Trapped, source, *c.event.move, Condition::Trapper); }

// --- metalburst ---
SV_HANDLER(Move, MetalBurst, damageCallback) {
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (last_damaged_by) {
    const double dmg = last_damaged_by->damage * 1.5;
    return relay::number(dmg ? dmg : 1);
  }
  return relay::number(0);
}
SV_HANDLER(Move, MetalBurst, onTry) {
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (!last_damaged_by || !last_damaged_by->this_turn) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Move, MetalBurst, onModifyTarget) {
  // onModifyTarget(targetRelayVar, source, target, move): the new target is
  // returned, as the relay variable cannot be changed in place.
  const Attacker* last_damaged_by = get_last_damaged_by(c.b, t.pokemon, true);
  if (last_damaged_by) return relay::pokemon(active_of(c.b, last_damaged_by->slot));
  return relay::undefined;
}

// --- meteorbeam ---
SV_HANDLER(Move, MeteorBeam, onTryMove) {
  // onTryMove(attacker, defender, move)
  const Ref attacker = t.pokemon;
  const Ref defender = source;
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  add(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  boost(c, sparse({{SPA, 1}}), attacker, attacker, move);
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}

// --- metronome ---
namespace m4 {
// The moves Metronome can call: every move that is standard in Gen 9 or
// marked Unobtainable and has the `metronome` flag, by number. The tables
// leave out what Showdown marks nonstandard, the four Unobtainable moves
// among them; each still has its place in the list, so that the draw and
// every other move's place are Showdown's, and is Move::None here.
struct MetronomeMoves {
  std::array<Move, MOVES + 4> list{};
  int n = 0;
};
inline constexpr MetronomeMoves METRONOME_MOVES = [] {
  struct Entry {
    uint16_t num;
    Move move;
  };
  std::array<Entry, MOVES + 4> all{};
  int n = 0;
  for (int i = 1; i < MOVES; i++) {
    if (has_flag(Move(i), MoveFlag::Metronome)) all[size_t(n++)] = {MOVE_DATA[i].num, Move(i)};
  }
  // Cut, Hold Back, Burn Up and Corrosive Gas.
  for (const uint16_t num : {15, 610, 682, 810}) all[size_t(n++)] = {num, Move::None};
  std::sort(all.begin(), all.begin() + n, [](const Entry& a, const Entry& b) { return a.num < b.num; });
  MetronomeMoves out;
  for (int i = 0; i < n; i++) out.list[size_t(i)] = all[size_t(i)].move;
  out.n = n;
  return out;
}();
static_assert(METRONOME_MOVES.n == 581);
} // namespace m4
SV_HANDLER(Move, Metronome, onHit) {
  const Move random_move = m4::METRONOME_MOVES.list[random(c, uint32_t(m4::METRONOME_MOVES.n))];
  if (random_move == Move::None) unported("Metronome calling a move Gen 9 marks Unobtainable (Cut, Hold Back, Burn Up, Corrosive Gas)");
  use_move(c, random_move, t.pokemon);
  return relay::undefined;
}

// --- mimic ---
SV_HANDLER(Move, Mimic, onHit) {
  const Ref target = t.pokemon;
  Pokemon& user = mon(c, source);
  const Move move = mon(c, target).last_move;
  if (user.transformed || move == Move::None || has_flag(move, MoveFlag::Failmimic) || has_move(c.b, source, move)) return relay::no;
  // Gen 9 has no Z or Max move to refuse.
  int mimic_index = -1;
  for (int i = 0; i < user.moves && mimic_index < 0; i++) {
    if (user.move_slots[size_t(i)].id == Move::Mimic) mimic_index = i;
  }
  if (mimic_index < 0) return relay::no;
  MoveSlot& slot = user.move_slots[size_t(mimic_index)];
  // The slot Mimic covers is kept aside, to come back when the user leaves.
  if (!slot.is_virtual) user.base_move_slots[size_t(mimic_index)] = slot;
  const uint8_t pp = data(move).pp;
  slot = {.id = move, .pp = pp, .maxpp = pp, .target = mon(c, target).last_move_target, .is_virtual = true};
  add(c, {part::text("-start"), part::pokemon(c.b, source), part::text("Mimic"), part::move(move)});
  return relay::undefined;
}

// --- minimize ---
SV_HANDLER(Condition, Minimize, onRestart) { return relay::null; }
SV_HANDLER(Condition, Minimize, onSourceModifyDamage) {
  if (c.event.move->has_flag(MoveFlag::Minimize)) chain_modify(c, 2);
  return relay::undefined;
}
SV_HANDLER(Condition, Minimize, onAccuracy) {
  if (c.event.move->has_flag(MoveFlag::Minimize)) return relay::yes;
  return value;
}

// --- mirrorcoat ---
SV_HANDLER(Move, MirrorCoat, damageCallback) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::MirrorCoat);
  if (!state) return relay::number(0);
  return relay::number(state->damage ? state->damage : 1);
}
SV_HANDLER(Move, MirrorCoat, beforeTurnCallback) {
  add_volatile(c, t.pokemon, Condition::MirrorCoat);
  return relay::undefined;
}
SV_HANDLER(Move, MirrorCoat, onTry) {
  const EffectState* state = volatile_state(c.b, t.pokemon, Condition::MirrorCoat);
  if (!state) return relay::no;
  if (state->slot < 0) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, MirrorCoat, onStart) {
  c.effect_state->slot = -1;
  c.effect_state->damage = 0;
  return relay::undefined;
}
SV_HANDLER(Condition, MirrorCoat, onRedirectTarget) {
  // onRedirectTarget(target, source, source2, move): the relay variable is
  // the target, and the event's target the user. Singles never redirects.
  if (c.event.move->id != Move::MirrorCoat) return relay::undefined;
  if (t.pokemon != holder(c) || c.effect_state->slot < 0) return relay::undefined;
  return relay::pokemon(active_of(c.b, c.effect_state->slot));
}
SV_HANDLER(Condition, MirrorCoat, onDamagingHit) {
  // getCategory(move) of a move in use is that move's category.
  if (!is_ally(source, t.pokemon) && c.event.move->category == Category::Special) {
    c.effect_state->slot = int8_t(source.side);
    c.effect_state->damage = int32_t(2 * value.number);
  }
  return relay::undefined;
}

// --- mist ---
SV_HANDLER(Condition, Mist, onTryBoost) {
  const Ref target = t.pokemon;
  if (source_effect.is_move() && c.event.move && c.event.move->infiltrates && !is_ally(target, source)) return relay::undefined;
  if (source && target != source) {
    bool show_msg = false;
    SparseBoosts b = value.boosts();
    for (int i = 0; i < BOOST_STATS; i++) {
      if (b.has(i) && b.get(i) < 0) {
        b.remove(i);
        show_msg = true;
      }
    }
    if (show_msg && !m4::effect_has_secondaries(c, source_effect)) {
      add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Mist")});
    }
    return relay::boosts(b);
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Mist, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Mist")});
  return relay::undefined;
}
SV_HANDLER(Condition, Mist, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("Mist")});
  return relay::undefined;
}

// --- mistyexplosion ---
SV_HANDLER(Move, MistyExplosion, onBasePower) {
  // onBasePower(basePower, source): the event's target is the user.
  if (is_terrain(c, Condition::MistyTerrain) && is_grounded(c, t.pokemon) > 0) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- mistyterrain ---
SV_HANDLER(Condition, MistyTerrain, durationCallback) {
  // durationCallback(source, effect): setTerrain gives the source first.
  if (t.pokemon && has_item(c, t.pokemon, Item::TerrainExtender)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, MistyTerrain, onSetStatus) {
  const Ref target = t.pokemon;
  if (is_grounded(c, target) <= 0 || is_semi_invulnerable(c, target)) return relay::undefined;
  // `effect.status`: of the move in use or the move by name, or of the
  // object Synchronize makes up to pass a status on.
  SourceEffect effect_(source_effect);
  effect_.move = c.event.move;
  effect_.made_up_status = c.event.made_up_status;
  if (source_effect && (status_of(effect_) != Condition::None || id_of(source_effect) == "yawn")) {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Misty Terrain")});
  }
  return relay::no;
}
SV_HANDLER(Condition, MistyTerrain, onTryAddVolatile) {
  const Ref target = t.pokemon;
  if (is_grounded(c, target) <= 0 || is_semi_invulnerable(c, target)) return relay::undefined;
  if (value.effect().is(Condition::Confusion)) {
    if (source_effect.is_move() && !m4::effect_has_secondaries(c, source_effect)) {
      add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Misty Terrain")});
    }
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MistyTerrain, onBasePower) {
  // onBasePower(basePower, attacker, defender, move)
  const Ref defender = source;
  if (c.event.move->type == Type::Dragon && is_grounded(c, defender) > 0 && !is_semi_invulnerable(c, defender)) chain_modify(c, 0.5);
  return relay::undefined;
}
SV_HANDLER(Condition, MistyTerrain, onFieldStart) {
  if (source_effect.is_ability()) {
    add(c, {part::text("-fieldstart"), part::text("move: Misty Terrain"), part::from(source_effect), part::of(c.b, source)});
  } else {
    add(c, {part::text("-fieldstart"), part::text("move: Misty Terrain")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, MistyTerrain, onFieldEnd) {
  add(c, {part::text("-fieldend"), part::text("Misty Terrain")});
  return relay::undefined;
}

// --- moonlight, morningsun ---
namespace m4 {
inline Relay heal_by_weather(Ctx& c, Ref pokemon) {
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
} // namespace m4
SV_HANDLER(Move, Moonlight, onHit) { return m4::heal_by_weather(c, t.pokemon); }
SV_HANDLER(Move, MorningSun, onHit) { return m4::heal_by_weather(c, t.pokemon); }

// --- mortalspin, rapidspin ---
namespace m4 {
// onAfterHit(target, pokemon, move) and onAfterSubDamage(damage, target,
// pokemon, move): the user is the event's source. After a substitute took
// the hit, each step also asks that the user has HP.
inline void spin_away(Ctx& c, Ref pokemon, const ActiveMove& move, bool needs_hp, std::string_view from) {
  if (move.has_sheer_force) return;
  Pokemon& p = mon(c, pokemon);
  if ((!needs_hp || p.hp) && remove_volatile(c, pokemon, Condition::LeechSeed)) {
    add(c, {part::text("-end"), part::pokemon(c.b, pokemon), part::text("Leech Seed"), part::text(from), part::of(c.b, pokemon)});
  }
  // G-Max Steelsurge is not in Gen 9.
  for (const Condition condition : {Condition::Spikes, Condition::ToxicSpikes, Condition::StealthRock, Condition::StickyWeb}) {
    if ((!needs_hp || p.hp) && remove_side_condition(c, pokemon.side, condition)) {
      add(c, {part::text("-sideend"), part::side_name(pokemon.side), part::name(effect(condition)), part::text(from), part::of(c.b, pokemon)});
    }
  }
  if ((!needs_hp || p.hp) && has_volatile(c.b, pokemon, Condition::Partiallytrapped)) {
    remove_volatile(c, pokemon, Condition::Partiallytrapped);
  }
}
} // namespace m4
SV_HANDLER(Move, MortalSpin, onAfterHit) {
  m4::spin_away(c, source, *c.event.move, false, "[from] move: Mortal Spin");
  return relay::undefined;
}
SV_HANDLER(Move, MortalSpin, onAfterSubDamage) {
  m4::spin_away(c, source, *c.event.move, true, "[from] move: Mortal Spin");
  return relay::undefined;
}
SV_HANDLER(Move, RapidSpin, onAfterHit) {
  m4::spin_away(c, source, *c.event.move, false, "[from] move: Rapid Spin");
  return relay::undefined;
}
SV_HANDLER(Move, RapidSpin, onAfterSubDamage) {
  m4::spin_away(c, source, *c.event.move, true, "[from] move: Rapid Spin");
  return relay::undefined;
}

// --- nightmare: the volatile of a move Gen 9 lacks ---
SV_HANDLER(Condition, Nightmare, onStart) {
  const Ref pokemon = t.pokemon;
  if (mon(c, pokemon).status != Condition::Slp && !has_ability(c, pokemon, Ability::Comatose)) return relay::no;
  add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("Nightmare")});
  return relay::undefined;
}
SV_HANDLER(Condition, Nightmare, onResidual) {
  damage(c, double(mon(c, t.pokemon).base_maxhp) / 4);
  return relay::undefined;
}

// --- noretreat ---
SV_HANDLER(Move, NoRetreat, onTry) {
  if (has_volatile(c.b, t.pokemon, Condition::NoRetreat)) return relay::no;
  return relay::undefined;
}
SV_HANDLER(Condition, NoRetreat, onStart) {
  const Ref pokemon = t.pokemon;
  if (!add_volatile(c, pokemon, Condition::Trapped).truthy()) return relay::no;
  add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("move: No Retreat")});
  return relay::undefined;
}

// --- obstruct: the volatile of a move Gen 9 lacks ---
SV_HANDLER(Condition, Obstruct, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, Obstruct, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (check_move_bypasses_protect(c, move, source, target, false)) return relay::undefined;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  m4::protect_ends_locked_move(c, source);
  if (check_move_makes_contact(c, move, source, target)) {
    // this.boost({def: -2}, source, target, this.dex.getActiveMove("Obstruct")):
    // the effect is a move the tables do not have.
    unported("Obstruct lowering Defense: the move is not in Gen 9");
  }
  return relay::not_fail;
}
SV_HANDLER(Condition, Obstruct, onHit) {
  // Only a Z or Max move gets through to lower Defense here.
  return relay::undefined;
}

// --- orderup ---
SV_HANDLER(Move, OrderUp, onAfterMoveSecondarySelf) {
  // Only doubles gives the `commanded` volatile.
  const Ref pokemon = t.pokemon;
  const EffectState* commanded = volatile_state(c.b, pokemon, Condition::Commanded);
  if (!commanded) return relay::undefined;
  const Species tatsugiri = mon(c, commanded->source).base_species;
  if (data(tatsugiri).base_species != Species::Tatsugiri) return relay::undefined;
  switch (tatsugiri) {
  case Species::TatsugiriDroopy: boost(c, sparse({{DEF, 1}}), pokemon, pokemon); break;
  case Species::TatsugiriStretchy: boost(c, sparse({{SPE, 1}}), pokemon, pokemon); break;
  default: boost(c, sparse({{ATK, 1}}), pokemon, pokemon); break;
  }
  return relay::undefined;
}

// --- painsplit ---
SV_HANDLER(Move, PainSplit, onHit) {
  // onHit(target, pokemon). getUndynamaxedHP is the HP: nothing is Dynamaxed.
  const Ref target = t.pokemon;
  const Ref pokemon = source;
  const double target_hp = mon(c, target).hp;
  double average_hp = std::floor((target_hp + mon(c, pokemon).hp) / 2);
  if (!average_hp) average_hp = 1;
  const double target_change = target_hp - average_hp;
  set_hp(c, target, mon(c, target).hp - target_change);
  add(c, {part::text("-sethp"), part::pokemon(c.b, target), part::health(c.b, target), part::text("[from] move: Pain Split"),
          part::text("[silent]")});
  set_hp(c, pokemon, average_hp);
  add(c, {part::text("-sethp"), part::pokemon(c.b, pokemon), part::health(c.b, pokemon), part::text("[from] move: Pain Split")});
  return relay::undefined;
}

// --- partingshot ---
SV_HANDLER(Move, PartingShot, onHit) {
  const Ref target = t.pokemon;
  const bool success = boost(c, sparse({{ATK, -1}, {SPA, -1}}), target, source).truthy();
  if (!success && !has_ability(c, target, Ability::MirrorArmor)) c.event.move->self_switch = SelfSwitch::None;
  return relay::undefined;
}

// --- payback ---
SV_HANDLER(Move, Payback, basePowerCallback) {
  const Ref target = source;
  const ActiveMove& move = *c.event.move;
  if (mon(c, target).newly_switched || will_move(c.b, target)) return relay::number(move.base_power);
  return relay::number(move.base_power * 2);
}

// --- perishsong ---
SV_HANDLER(Move, PerishSong, onHitField) {
  ActiveMove& move = *c.event.move;
  bool result = false;
  bool message = false;
  std::array<Ref, 2> actives;
  const int n = all_active(c.b, actives);
  for (int i = 0; i < n; i++) {
    const Ref pokemon = actives[size_t(i)];
    if (SV_EVENT(c, "Invulnerability", on(pokemon), source, move).is_false()) {
      add(c, {part::text("-miss"), part::pokemon(c.b, source), part::pokemon(c.b, pokemon)});
      result = true;
    } else if (SV_EVENT(c, "TryHit", on(pokemon), source, move).is_null()) {
      result = true;
    } else if (!has_volatile(c.b, pokemon, Condition::PerishSong)) {
      add_volatile(c, pokemon, Condition::PerishSong);
      add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::text("perish3"), part::text("[silent]")});
      result = true;
      message = true;
    }
  }
  if (!result) return relay::no;
  if (message) add(c, {part::text("-fieldactivate"), part::text("move: Perish Song")});
  return relay::undefined;
}
SV_HANDLER(Condition, PerishSong, onEnd) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("perish0")});
  faint(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Condition, PerishSong, onResidual) {
  const Ref pokemon = t.pokemon;
  const int duration = volatile_state(c.b, pokemon, Condition::PerishSong)->duration;
  add(c, {part::text("-start"), part::pokemon(c.b, pokemon), part::tagged("perish", part::number(duration))});
  return relay::undefined;
}

// --- phantomforce ---
SV_HANDLER(Move, PhantomForce, onTryMove) {
  // onTryMove(attacker, defender, move)
  const Ref attacker = t.pokemon;
  const Ref defender = source;
  ActiveMove& move = *c.event.move;
  if (remove_volatile(c, attacker, condition_of(move.id))) return relay::undefined;
  add(c, {part::text("-prepare"), part::pokemon(c.b, attacker), part::move(move.id)});
  if (!SV_EVENT(c, "ChargeMove", on(attacker), defender, move).truthy()) return relay::undefined;
  add_volatile(c, attacker, Condition::Twoturnmove, defender);
  return relay::null;
}
SV_HANDLER(Condition, PhantomForce, onInvulnerability) { return relay::no; }

// --- photongeyser ---
SV_HANDLER(Move, PhotonGeyser, onModifyMove) {
  // onModifyMove(move, pokemon)
  const Ref pokemon = t.pokemon;
  if (get_stat(c, pokemon, Stat::Atk, false, true) > get_stat(c, pokemon, Stat::Spa, false, true)) c.event.move->category = Category::Physical;
  return relay::undefined;
}

// --- pluck ---
SV_HANDLER(Move, Pluck, onHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  const Item item = mon(c, target).item;
  if (mon(c, source).hp && data(item).is_berry && take_item(c, target, source) != Item::None) {
    add(c, {part::text("-enditem"), part::pokemon(c.b, target), part::item(item), part::text("[from] stealeat"), part::text("[move] Pluck"),
            part::of(c.b, source)});
    if (SV_SINGLE(c, "Eat", effect(item), &mon(c, target).item_state, on(source), source, move).truthy()) {
      SV_EVENT(c, "EatItem", on(source), source, move, relay::effect(effect(item)));
      if (item == Item::LeppaBerry) mon(c, target).staleness = Staleness::External;
    }
    // `item.onEat`: a berry whose onEat is `false` has none.
    if (m4::berry_has_on_eat(item)) mon(c, source).ate_berry = true;
  }
  return relay::undefined;
}

// --- pollenpuff ---
SV_HANDLER(Move, PollenPuff, onTryHit) {
  if (is_ally(source, t.pokemon)) {
    c.event.move->base_power = 0;
    c.event.move->infiltrates = true;
  }
  return relay::undefined;
}
SV_HANDLER(Move, PollenPuff, onTryMove) {
  // onTryMove(source, target, move): the event's target is the user.
  const Ref user = t.pokemon;
  const Ref target = source;
  if (is_ally(user, target) && has_volatile(c.b, user, Condition::HealBlock)) {
    attr_last_move(c, "[still]");
    add(c, {part::text("cant"), part::pokemon(c.b, user), part::text("move: Heal Block"), part::move(c.event.move->id)});
    return relay::no;
  }
  return relay::undefined;
}
SV_HANDLER(Move, PollenPuff, onHit) {
  const Ref target = t.pokemon;
  if (is_ally(source, target)) {
    if (!heal(c, std::floor(mon(c, target).base_maxhp * 0.5)).truthy()) return relay::not_fail;
  }
  return relay::undefined;
}

// --- poltergeist ---
SV_HANDLER(Move, Poltergeist, onTry) {
  // onTry(source, target)
  return relay::boolean(mon(c, source).item != Item::None);
}
SV_HANDLER(Move, Poltergeist, onTryHit) {
  const Ref target = t.pokemon;
  add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Poltergeist"), part::item(mon(c, target).item)});
  return relay::undefined;
}

// --- powersplit ---
SV_HANDLER(Move, PowerSplit, onHit) {
  Pokemon& target = mon(c, t.pokemon);
  Pokemon& user = mon(c, source);
  const uint16_t newatk = uint16_t((target.stored_stats.atk + user.stored_stats.atk) / 2);
  target.stored_stats.atk = newatk;
  user.stored_stats.atk = newatk;
  const uint16_t newspa = uint16_t((target.stored_stats.spa + user.stored_stats.spa) / 2);
  target.stored_stats.spa = newspa;
  user.stored_stats.spa = newspa;
  add(c, {part::text("-activate"), part::pokemon(c.b, source), part::text("move: Power Split"), part::of(c.b, t.pokemon)});
  return relay::undefined;
}

// --- powerswap ---
SV_HANDLER(Move, PowerSwap, onHit) {
  const Ref target = t.pokemon;
  SparseBoosts target_boosts, source_boosts;
  for (const int stat : {ATK, SPA}) {
    target_boosts.set(stat, mon(c, target).boosts[stat]);
    source_boosts.set(stat, mon(c, source).boosts[stat]);
  }
  set_boost(c, source, target_boosts);
  set_boost(c, target, source_boosts);
  add(c, {part::text("-swapboost"), part::pokemon(c.b, source), part::pokemon(c.b, target), part::text("atk, spa"),
          part::text("[from] move: Power Swap")});
  return relay::undefined;
}

// --- powertrick ---
namespace m4 {
inline void power_trick_swap(Pokemon& p) {
  const uint16_t newatk = p.stored_stats.def;
  const uint16_t newdef = p.stored_stats.atk;
  p.stored_stats.atk = newatk;
  p.stored_stats.def = newdef;
}
} // namespace m4
SV_HANDLER(Condition, PowerTrick, onStart) {
  add(c, {part::text("-start"), part::pokemon(c.b, t.pokemon), part::text("Power Trick")});
  m4::power_trick_swap(mon(c, t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Condition, PowerTrick, onCopy) {
  m4::power_trick_swap(mon(c, t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Condition, PowerTrick, onEnd) {
  add(c, {part::text("-end"), part::pokemon(c.b, t.pokemon), part::text("Power Trick")});
  m4::power_trick_swap(mon(c, t.pokemon));
  return relay::undefined;
}
SV_HANDLER(Condition, PowerTrick, onRestart) {
  remove_volatile(c, t.pokemon, Condition::PowerTrick);
  return relay::undefined;
}

// --- powertrip ---
SV_HANDLER(Move, PowerTrip, basePowerCallback) {
  return relay::number(c.event.move->base_power + 20 * positive_boosts(c.b, t.pokemon));
}

// --- present ---
SV_HANDLER(Move, Present, onModifyMove) {
  ActiveMove& move = *c.event.move;
  const uint32_t rand = random(c, 10);
  if (rand < 2) {
    move.hit.heal = Fraction{1, 4};
    move.infiltrates = true;
  } else if (rand < 6) {
    move.base_power = 40;
  } else if (rand < 9) {
    move.base_power = 80;
  } else {
    move.base_power = 120;
  }
  return relay::undefined;
}

// --- protect ---
SV_HANDLER(Move, Protect, onPrepareHit) {
  if (!will_act(c.b)) return relay::no;
  return SV_EVENT(c, "StallMove", on(t.pokemon));
}
SV_HANDLER(Move, Protect, onHit) {
  add_volatile(c, t.pokemon, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, Protect, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("Protect")});
  return relay::undefined;
}
SV_HANDLER(Condition, Protect, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (check_move_bypasses_protect(c, move, source, target)) return relay::undefined;
  if (move.smart_target == Tri::True) {
    move.smart_target = Tri::False;
  } else {
    add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Protect")});
  }
  m4::protect_ends_locked_move(c, source);
  return relay::not_fail;
}

// --- psyblade ---
SV_HANDLER(Move, Psyblade, onBasePower) {
  if (is_terrain(c, Condition::ElectricTerrain)) chain_modify(c, 1.5);
  return relay::undefined;
}

// --- psychicfangs, ragingbull ---
namespace m4 {
inline void break_screens(Ctx& c, Ref pokemon) {
  remove_side_condition(c, pokemon.side, Condition::Reflect);
  remove_side_condition(c, pokemon.side, Condition::LightScreen);
  remove_side_condition(c, pokemon.side, Condition::AuroraVeil);
}
} // namespace m4
SV_HANDLER(Move, PsychicFangs, onTryHit) {
  m4::break_screens(c, t.pokemon);
  return relay::undefined;
}

// --- psychicterrain ---
SV_HANDLER(Condition, PsychicTerrain, durationCallback) {
  // durationCallback(source, effect): setTerrain gives the source first.
  if (t.pokemon && has_item(c, t.pokemon, Item::TerrainExtender)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, PsychicTerrain, onTryHit) {
  // onTryHit(target, source, effect): the effect is the move in use.
  const Ref target = t.pokemon;
  const ActiveMove* move = c.event.move;
  if (move && (move->priority <= 0.1 || move->target == Target::Self)) return relay::undefined;
  if (!move) unported("Psychic Terrain asked about something that is no move in use");
  if (is_semi_invulnerable(c, target) || is_ally(target, source)) return relay::undefined;
  if (is_grounded(c, target) <= 0) {
    if (data(move->id).priority > 0) hint(c, "Psychic Terrain doesn't affect airborne Pokémon.");
    return relay::undefined;
  }
  add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Psychic Terrain")});
  return relay::null;
}
SV_HANDLER(Condition, PsychicTerrain, onBasePower) {
  // onBasePower(basePower, attacker, defender, move)
  const Ref attacker = t.pokemon;
  if (c.event.move->type == Type::Psychic && is_grounded(c, attacker) > 0 && !is_semi_invulnerable(c, attacker)) chain_modify(c, 5325, 4096);
  return relay::undefined;
}
SV_HANDLER(Condition, PsychicTerrain, onFieldStart) {
  if (source_effect.is_ability()) {
    add(c, {part::text("-fieldstart"), part::text("move: Psychic Terrain"), part::from(source_effect), part::of(c.b, source)});
  } else {
    add(c, {part::text("-fieldstart"), part::text("move: Psychic Terrain")});
  }
  return relay::undefined;
}
SV_HANDLER(Condition, PsychicTerrain, onFieldEnd) {
  add(c, {part::text("-fieldend"), part::text("move: Psychic Terrain")});
  return relay::undefined;
}

// --- psychup ---
SV_HANDLER(Move, PsychUp, onHit) {
  const Ref target = t.pokemon;
  mon(c, source).boosts = mon(c, target).boosts;
  // G-Max Chi Strike and Laser Focus are not in Gen 9.
  static constexpr Condition VOLATILES_TO_COPY[] = {Condition::DragonCheer, Condition::FocusEnergy};
  for (const Condition v : VOLATILES_TO_COPY) remove_volatile(c, source, v);
  for (const Condition v : VOLATILES_TO_COPY) {
    if (const EffectState* theirs = volatile_state(c.b, target, v)) {
      add_volatile(c, source, v);
      if (v == Condition::DragonCheer) {
        const bool has_dragon_type = theirs->has_dragon_type;
        if (EffectState* mine = volatile_state(c.b, source, v)) mine->has_dragon_type = has_dragon_type;
      }
    }
  }
  add(c, {part::text("-copyboost"), part::pokemon(c.b, source), part::pokemon(c.b, target), part::text("[from] move: Psych Up")});
  return relay::undefined;
}

// --- quash ---
SV_HANDLER(Move, Quash, onHit) {
  // `if (this.activePerHalf === 1) return false;`: always, in singles. What
  // follows moves the target's action to the end of the turn.
  return relay::no;
}

// --- quickguard ---
SV_HANDLER(Move, QuickGuard, onTry) { return relay::boolean(will_act(c.b) != nullptr); }
SV_HANDLER(Move, QuickGuard, onHitSide) {
  add_volatile(c, source, Condition::Stall);
  return relay::undefined;
}
SV_HANDLER(Condition, QuickGuard, onSideStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, source), part::text("Quick Guard")});
  return relay::undefined;
}
SV_HANDLER(Condition, QuickGuard, onTryHit) {
  const Ref target = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (move.priority <= 0.1) return relay::undefined;
  if (check_move_bypasses_protect(c, move, source, target)) return relay::undefined;
  add(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("move: Quick Guard")});
  m4::protect_ends_locked_move(c, source);
  return relay::not_fail;
}

// --- ragefist ---
SV_HANDLER(Move, RageFist, basePowerCallback) { return relay::number(std::min(350, 50 + 50 * int(mon(c, t.pokemon).times_attacked))); }

// --- ragepowder ---
SV_HANDLER(Move, RagePowder, onTry) {
  // `return this.activePerHalf > 1;`
  return relay::no;
}
SV_HANDLER(Condition, RagePowder, onStart) {
  add(c, {part::text("-singleturn"), part::pokemon(c.b, t.pokemon), part::text("move: Rage Powder")});
  return relay::undefined;
}
SV_HANDLER(Condition, RagePowder, onFoeRedirectTarget) {
  // onFoeRedirectTarget(target, source, source2, move): the event's target
  // is the user of the move. Singles never redirects, and has no Sky Drop.
  const Ref rage_powder_user = holder(c);
  const Ref user = t.pokemon;
  ActiveMove& move = *c.event.move;
  if (run_status_immunity(c, user, Condition::Powder) && valid_target_loc(get_loc_of(user, rage_powder_user), move.target)) {
    if (move.smart_target == Tri::True) move.smart_target = Tri::False;
    return relay::pokemon(rage_powder_user);
  }
  return relay::undefined;
}

// --- ragingbull ---
SV_HANDLER(Move, RagingBull, onTryHit) {
  m4::break_screens(c, t.pokemon);
  return relay::undefined;
}
SV_HANDLER(Move, RagingBull, onModifyType) {
  // onModifyType(move, pokemon)
  ActiveMove& move = *c.event.move;
  switch (mon(c, t.pokemon).species) {
  case Species::TaurosPaldeaCombat: move.type = Type::Fighting; break;
  case Species::TaurosPaldeaBlaze: move.type = Type::Fire; break;
  case Species::TaurosPaldeaAqua: move.type = Type::Water; break;
  default: break;
  }
  return relay::undefined;
}

// --- recycle ---
SV_HANDLER(Move, Recycle, onHit) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.item != Item::None || p.last_item == Item::None) return relay::no;
  const Item item = p.last_item;
  p.last_item = Item::None;
  add(c, {part::text("-item"), part::pokemon(c.b, pokemon), part::item(item), part::text("[from] move: Recycle")});
  set_item(c, pokemon, item, source, effect(c.event.move->id));
  return relay::undefined;
}

// --- reflect ---
SV_HANDLER(Condition, Reflect, durationCallback) {
  // durationCallback(target, source, effect)
  if (source && has_item(c, source, Item::LightClay)) return relay::number(8);
  return relay::number(5);
}
SV_HANDLER(Condition, Reflect, onAnyModifyDamage) {
  // onAnyModifyDamage(damage, source, target, move): the event's target is
  // the attacker; the state's target is the side Reflect is on.
  const Ref attacker = t.pokemon;
  const Ref target = source;
  ActiveMove& move = *c.event.move;
  if (target != attacker && c.effect_state->target_side == target.side && move.category == Category::Physical) {
    if (!move.hit_data_of(target).crit && !move.infiltrates) {
      // activePerHalf is 1.
      chain_modify(c, 0.5);
    }
  }
  return relay::undefined;
}
SV_HANDLER(Condition, Reflect, onSideStart) {
  add(c, {part::text("-sidestart"), part::side_name(t.side), part::text("Reflect")});
  return relay::undefined;
}
SV_HANDLER(Condition, Reflect, onSideEnd) {
  add(c, {part::text("-sideend"), part::side_name(t.side), part::text("Reflect")});
  return relay::undefined;
}

// --- reflecttype ---
SV_HANDLER(Move, ReflectType, onHit) {
  const Ref target = t.pokemon;
  Pokemon& user = mon(c, source);
  const int num = data(user.species).num;
  if (num == 493 || num == 773) return relay::no;
  if (user.terastallized != Type::None) return relay::no;
  const TypeList old_apparent_type = user.apparent_type;
  TypeList new_base_types;
  const TypeList theirs = get_types(c, target, true);
  for (int i = 0; i < theirs.n; i++) {
    if (theirs.list[size_t(i)] != Type::Unknown) new_base_types.push(theirs.list[size_t(i)]);
  }
  if (!new_base_types.n) {
    if (mon(c, target).added_type != Type::None) new_base_types.push(Type::Normal);
    else return relay::no;
  }
  add(c, {part::text("-start"), part::pokemon(c.b, source), part::text("typechange"), part::text("[from] move: Reflect Type"),
          part::of(c.b, target)});
  set_type(c, source, new_base_types);
  user.added_type = mon(c, target).added_type;
  user.known_type = is_ally(target, source) && mon(c, target).known_type;
  if (!user.known_type) user.apparent_type = old_apparent_type;
  return relay::undefined;
}

// --- relicsong ---
SV_HANDLER(Move, RelicSong, onAfterMoveSecondarySelf) {
  const Ref pokemon = t.pokemon;
  const Pokemon& p = mon(c, pokemon);
  if (data(p.base_species).base_species == Species::Meloetta && !p.transformed) {
    const Species forme = p.species == Species::MeloettaPirouette ? Species::Meloetta : Species::MeloettaPirouette;
    forme_change(c, pokemon, forme, c.effect, false, 0, "[msg]");
  }
  return relay::undefined;
}

// --- rest ---
SV_HANDLER(Move, Rest, onTry) {
  const Ref user = t.pokemon;
  const Pokemon& p = mon(c, user);
  if (p.status == Condition::Slp || has_ability(c, user, Ability::Comatose)) return relay::no;
  if (p.hp == p.maxhp) {
    add(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("heal")});
    return relay::null;
  }
  if (has_ability(c, user, Ability::Insomnia)) {
    add(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("[from] ability: Insomnia"), part::of(c.b, user)});
    return relay::null;
  }
  if (has_ability(c, user, Ability::VitalSpirit)) {
    add(c, {part::text("-fail"), part::pokemon(c.b, user), part::text("[from] ability: Vital Spirit"), part::of(c.b, user)});
    return relay::null;
  }
  return relay::undefined;
}
SV_HANDLER(Move, Rest, onHit) {
  const Ref target = t.pokemon;
  const Relay result = set_status(c, target, Condition::Slp, source, *c.event.move);
  if (!result.truthy()) return result;
  mon(c, target).status_state.time = 3;
  mon(c, target).status_state.start_time = 3;
  heal(c, mon(c, target).maxhp);
  return relay::undefined;
}

// --- retaliate ---
SV_HANDLER(Move, Retaliate, onBasePower) {
  // onBasePower(basePower, pokemon): the event's target is the user.
  if (c.b.sides[t.pokemon.side].fainted_last_turn) chain_modify(c, 2);
  return relay::undefined;
}

// --- revelationdance ---
SV_HANDLER(Move, RevelationDance, onModifyType) {
  // onModifyType(move, pokemon). No Pokémon of Gen 9 has the Bird type.
  const TypeList types = get_types(c, t.pokemon);
  Type type = types.list[0];
  if (type == Type::Unknown && types.n > 1) type = types.list[1];
  c.event.move->type = type;
  return relay::undefined;
}

// --- reversal ---
SV_HANDLER(Move, Reversal, basePowerCallback) {
  const Pokemon& p = mon(c, t.pokemon);
  const double ratio = std::max(std::floor(double(p.hp) * 48 / p.maxhp), 1.0);
  int bp;
  if (ratio < 2) bp = 200;
  else if (ratio < 5) bp = 150;
  else if (ratio < 10) bp = 100;
  else if (ratio < 17) bp = 80;
  else if (ratio < 33) bp = 40;
  else bp = 20;
  return relay::number(bp);
}

} // namespace sv
