// Showdown's Pokemon class (pokemon.ts), and the conditions of sides and of
// the field (side.ts, field.ts): each function is a port of the one whose
// name it has.

#pragma once

#include "core.hpp"

namespace sv {

// ---------------------------------------------------------------------------
// Volatiles.
// ---------------------------------------------------------------------------
inline Volatile* find_volatile(Pokemon& p, Condition id) {
  if (id == Condition::None) return nullptr;
  for (int i = 0; i < p.n_volatiles; i++) {
    if (p.volatiles[size_t(i)].id == id) return &p.volatiles[size_t(i)];
  }
  return nullptr;
}
inline EffectState* volatile_state(Battle& b, Ref r, Condition id) {
  Volatile* v = find_volatile(b.at(r), id);
  return v ? &v->state : nullptr;
}
inline bool has_volatile(const Battle& b, Ref r, Condition id) {
  const Pokemon& p = b.at(r);
  if (id == Condition::None) return false;
  for (int i = 0; i < p.n_volatiles; i++) {
    if (p.volatiles[size_t(i)].id == id) return true;
  }
  return false;
}
// Volatiles that were removed are taken out of the list. Done only when no
// event is running, since a handler may hold a state of the list.
[[gnu::always_inline]] inline void compact_volatiles(Pokemon& p) {
  int kept = 0;
  for (int i = 0; i < p.n_volatiles; i++) {
    if (p.volatiles[size_t(i)].id == Condition::None) continue;
    if (kept != i) p.volatiles[size_t(kept)] = p.volatiles[size_t(i)];
    kept++;
  }
  p.n_volatiles = uint8_t(kept);
}
[[gnu::always_inline]] inline EffectState& push_volatile(Ctx& c, Ref r, Condition id) {
  Pokemon& p = c.b.at(r);
  if (p.n_volatiles == MAX_VOLATILES) {
    if (c.event_depth == 0) compact_volatiles(p);
    if (p.n_volatiles == MAX_VOLATILES) unported("more volatiles than there is room for");
  }
  Volatile& v = p.volatiles[p.n_volatiles++];
  v.id = id;
  v.state = EffectState{};
  // Something new is in play: what was known of who hears which event
  // (Present) is to be made anew.
  c.b.stamps++;
  return v.state;
}

// ---------------------------------------------------------------------------
// Abilities and items in force.
// ---------------------------------------------------------------------------
// Pokemon.ignoringAbility (pokemon.ts).
inline bool ignoring_ability(Ctx& c, Ref r) {
  const Pokemon& p = c.b.at(r);
  if (!p.is_active) return true;
  if (has_flag(p.ability, AbilityFlag::Notransform) && p.transformed) return true;
  if (has_flag(p.ability, AbilityFlag::Cantsuppress)) return false;
  if (has_volatile(c.b, r, Condition::GastroAcid)) return true;
  if (has_item(c, r, Item::AbilityShield) || p.ability == Ability::NeutralizingGas) return false;
  for (int s = 0; s < 2; s++) {
    const Ref other = active_of(c.b, s);
    if (!other || c.b.at(other).fainted) continue;
    const Pokemon& o = c.b.at(other);
    if (o.ability == Ability::NeutralizingGas && !has_volatile(c.b, other, Condition::GastroAcid) && !o.transformed &&
        !o.ability_state.ending && !has_volatile(c.b, r, Condition::Commanding)) {
      return true;
    }
  }
  return false;
}
// Pokemon.ignoringItem.
inline bool ignoring_item(Ctx& c, Ref r, bool is_fling) {
  const Pokemon& p = c.b.at(r);
  if (!p.is_active) return true;
  if (has_volatile(c.b, r, Condition::Embargo) || pseudo_weather_state(c.b, effect(Condition::MagicRoom))) return true;
  if (is_fling) return has_ability(c, r, Ability::Klutz);
  return !data(p.item).ignore_klutz && has_ability(c, r, Ability::Klutz);
}
inline bool has_ability(Ctx& c, Ref r, Ability a) {
  if (c.b.at(r).ability != a) return false;
  return !ignoring_ability(c, r);
}
inline bool has_ability(Ctx& c, Ref r, std::initializer_list<Ability> list) {
  for (const Ability a : list) {
    if (c.b.at(r).ability == a) return !ignoring_ability(c, r);
  }
  return false;
}
inline bool has_item(Ctx& c, Ref r, Item i) {
  if (c.b.at(r).item != i) return false;
  return !ignoring_item(c, r);
}
inline bool has_item(Ctx& c, Ref r, std::initializer_list<Item> list) {
  for (const Item i : list) {
    if (c.b.at(r).item == i) return !ignoring_item(c, r);
  }
  return false;
}
// Battle.suppressingAbility: the move in use ignores abilities (Mold Breaker).
inline bool suppressing_ability(Ctx& c, Ref target) {
  if (!c.active_pokemon || !c.b.at(c.active_pokemon).is_active) return false;
  if (c.active_pokemon == target) return false;
  if (!c.active_move || !c.active_move->ignore_ability) return false;
  return !(target && has_item(c, target, Item::AbilityShield));
}
// Battle.suppressingSecondaries: Sheer Force.
inline bool suppressing_secondaries(Ctx& c) {
  return c.active_move && c.active_move->has_sheer_force && c.active_pokemon && has_ability(c, c.active_pokemon, Ability::SheerForce);
}
// Field.suppressingWeather: Cloud Nine or Air Lock is out.
inline bool suppressing_weather(Ctx& c) {
  for (int s = 0; s < 2; s++) {
    const Ref r = active_of(c.b, s);
    if (!r) continue;
    const Pokemon& p = c.b.at(r);
    if (!p.fainted && !ignoring_ability(c, r) && data(p.ability).suppress_weather && !p.ability_state.ending) return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Types.
// ---------------------------------------------------------------------------
// Pokemon.getTypes.
[[gnu::noinline]] inline TypeList heard_types(Ctx& c, Ref r) {
  return SV_EVENT(c, "Type", on(r), {}, {}, relay::types(c.b.at(r).types)).types();
}
inline TypeList get_types(Ctx& c, Ref r, bool exclude_added, bool preterastallized) {
  const Pokemon& p = c.b.at(r);
  if (!preterastallized && p.terastallized != Type::None && p.terastallized != Type::Stellar) return types_of({p.terastallized});
  // Unheard, the Type event gives the types back as they were.
  TypeList types = event_unheard(c, event_of<"Type">(), on(r)) ? p.types : heard_types(c, r);
  if (!types.n) types.push(Type::Normal);
  if (!exclude_added && p.added_type != Type::None) types.push(p.added_type);
  return types;
}
inline bool has_type(Ctx& c, Ref r, Type type) { return get_types(c, r).has(type); }
inline bool has_type(Ctx& c, Ref r, std::initializer_list<Type> list) {
  const TypeList types = get_types(c, r);
  for (const Type t : list) {
    if (types.has(t)) return true;
  }
  return false;
}
// Pokemon.setType.
inline bool set_type(Ctx& c, Ref r, const TypeList& types, bool enforce) {
  Pokemon& p = c.b.at(r);
  if (!enforce) {
    if (types.has(Type::Stellar)) return false;
    const int num = data(p.species).num;
    if (num == 493 || num == 773) return false;
    if (p.terastallized != Type::None) return false;
  }
  p.types = types;
  p.added_type = Type::None;
  p.known_type = true;
  p.apparent_type = types;
  return true;
}
inline bool add_type(Ctx& c, Ref r, Type type) {
  Pokemon& p = c.b.at(r);
  if (p.terastallized != Type::None) return false;
  p.added_type = type;
  return true;
}

// What a type can be immune to, of the things runStatusImmunity is asked.
// (Found by its name once for each condition, by the compiler.)
inline constexpr std::array<int8_t, CONDITIONS> IMMUNITY_OF = [] {
  std::array<int8_t, CONDITIONS> of{};
  for (int condition = 0; condition < CONDITIONS; condition++) {
    of[size_t(condition)] = -1;
    for (int i = 0; i < IMMUNITIES; i++) {
      if (IMMUNITY_NAMES[i] == CONDITION_NAMES[condition].id) of[size_t(condition)] = int8_t(i);
    }
  }
  return of;
}();
constexpr int immunity_of(Condition what) { return IMMUNITY_OF[uint16_t(what)]; }
// Dex.getImmunity of a type, against a list of types.
constexpr bool types_not_immune(const TypeList& types, Type attacking) {
  for (int i = 0; i < types.n; i++) {
    if (damage_taken(types.list[size_t(i)], attacking) == 3) return false;
  }
  return true;
}
// Dex.getImmunity(what, pokemon): no type of the Pokémon is immune to it.
inline bool get_immunity(Ctx& c, Condition what, Ref target) {
  const int which = immunity_of(what);
  if (which < 0) return true;
  const TypeList types = get_types(c, target);
  for (int i = 0; i < types.n; i++) {
    if (immune(types.list[size_t(i)], Immunity(which))) return false;
  }
  return true;
}
// Dex.getEffectiveness of a type against one type.
constexpr int get_effectiveness(Type attacking, Type defending) {
  switch (damage_taken(defending, attacking)) {
  case 1: return 1;
  case 2: return -1;
  default: return 0;
  }
}

// Pokemon.isGrounded: 1, 0, or -1 for Showdown's null (Levitate).
inline int is_grounded(Ctx& c, Ref r, bool negate_immunity) {
  const Pokemon& p = c.b.at(r);
  if (pseudo_weather_state(c.b, effect(Condition::Gravity))) return 1;
  if (has_volatile(c.b, r, Condition::Ingrain)) return 1;
  if (has_volatile(c.b, r, Condition::SmackDown)) return 1;
  const Item item = ignoring_item(c, r) ? Item::None : p.item;
  if (item == Item::IronBall) return 1;
  if (!negate_immunity && has_type(c, r, Type::Flying) && !(has_type(c, r, Type::Unknown) && has_volatile(c.b, r, Condition::Roost))) return 0;
  if (has_ability(c, r, Ability::Levitate) && !suppressing_ability(c, r)) return -1;
  if (has_volatile(c.b, r, Condition::MagnetRise)) return 0;
  if (has_volatile(c.b, r, Condition::Telekinesis)) return 0;
  return item != Item::AirBalloon ? 1 : 0;
}
// Pokemon.isSemiInvulnerable. (Sky Drop is not in Gen 9.)
inline bool is_semi_invulnerable(Ctx& c, Ref r) {
  for (const Condition v : {Condition::Fly, Condition::Bounce, Condition::Dive, Condition::Dig, Condition::PhantomForce, Condition::ShadowForce}) {
    if (has_volatile(c.b, r, v)) return true;
  }
  return false;
}
// Pokemon.isProtected.
inline bool is_protected(Ctx& c, Ref r) {
  for (const Condition v : {Condition::Protect, Condition::Detect, Condition::MaxGuard, Condition::KingsShield, Condition::SpikyShield,
                            Condition::BanefulBunker, Condition::Obstruct, Condition::SilkTrap, Condition::BurningBulwark}) {
    if (has_volatile(c.b, r, v)) return true;
  }
  return false;
}

// Pokemon.runImmunity for a type.
inline bool run_immunity(Ctx& c, Ref target, Type type, bool message) {
  if (type == Type::None || type == Type::Unknown) return true;
  // runEvent('NegateImmunity', this, type): the type is the event's value here.
  const Relay negate = SV_EVENT(c, "NegateImmunity", on(target), {}, {}, relay::type(type));
  const bool negate_immunity = !negate.truthy();
  int not_immune;
  if (type == Type::Ground) not_immune = is_grounded(c, target, negate_immunity);
  else not_immune = negate_immunity || types_not_immune(get_types(c, target), type) ? 1 : 0;
  if (not_immune > 0) return true;
  if (!message) return false;
  if (not_immune < 0 && has_ability(c, target, Ability::Levitate)) {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target), part::text("[from] ability: Levitate")});
  } else {
    SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
  }
  return false;
}
// Pokemon.runImmunity for a move.
inline bool run_immunity(Ctx& c, Ref target, ActiveMove& move, bool message) {
  if (move.ignores_immunity_to(move.type)) return true;
  return run_immunity(c, target, move.type, message);
}
// Pokemon.runStatusImmunity.
inline bool run_status_immunity(Ctx& c, Ref target, Condition what, bool message) {
  if (c.b.at(target).fainted) return false;
  if (what == Condition::None) return true;
  if (!get_immunity(c, what, target)) {
    if (message) SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
    return false;
  }
  const Relay immunity = SV_EVENT(c, "Immunity", on(target), {}, {}, relay::effect(effect(what)));
  if (!immunity.truthy()) {
    if (message && !immunity.is_null()) SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, target)});
    return false;
  }
  return true;
}

// Pokemon.runEffectiveness. The defending type a handler is asked about (the
// event's `type` argument) is in c.event_type.
inline int run_effectiveness(Ctx& c, Ref target, ActiveMove& move) {
  Pokemon& p = c.b.at(target);
  int total = 0;
  if (p.terastallized != Type::None && move.type == Type::Stellar) {
    total = 1;
  } else {
    const TypeList types = get_types(c, target);
    for (int i = 0; i < types.n; i++) {
      const Type type = types.list[size_t(i)];
      const Type parent = c.event_type;
      c.event_type = type;
      Relay mod = relay::number(get_effectiveness(move.type, type));
      mod = SV_SINGLE(c, "Effectiveness", effect(move.id), nullptr, on(target), {}, move, mod);
      total += int(SV_EVENT(c, "Effectiveness", on(target), {}, move, mod).number);
      c.event_type = parent;
    }
  }
  if (p.species == Species::TerapagosTerastal && has_ability(c, target, Ability::TeraShell) && !suppressing_ability(c, target)) {
    if (move.hit_number == 1) p.ability_state.resisted = false;
    if (p.ability_state.resisted) return -1;
    if (move.category == Category::Status || move.id == Move::Struggle || !run_immunity(c, target, move) || total < 0 || p.hp < p.maxhp) {
      return total;
    }
    SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, target), part::text("ability: Tera Shell")});
    p.ability_state.resisted = true;
    return -1;
  }
  return total;
}

// ---------------------------------------------------------------------------
// Stats.
// ---------------------------------------------------------------------------
constexpr const EventNames& modify_stat_event(Stat stat) {
  switch (stat) {
  case Stat::Atk: return event_of<"ModifyAtk">();
  case Stat::Def: return event_of<"ModifyDef">();
  case Stat::Spa: return event_of<"ModifySpA">();
  case Stat::Spd: return event_of<"ModifySpD">();
  default: return event_of<"ModifySpe">();
  }
}
constexpr int boost_id(Stat stat) { return int(stat) - 1; }
inline double apply_boost(double stat, int boost) {
  static constexpr double BOOST_TABLE[] = {1, 1.5, 2, 2.5, 3, 3.5, 4};
  boost = std::clamp(boost, -6, 6);
  return boost >= 0 ? std::floor(stat * BOOST_TABLE[boost]) : std::floor(stat / BOOST_TABLE[-boost]);
}
// Pokemon.calculateStat.
inline double calculate_stat(Ctx& c, Ref r, Stat stat, int boost, double modifier, Ref stat_user) {
  const Pokemon& p = c.b.at(r);
  double value = p.stored_stats[stat];
  if (pseudo_weather_state(c.b, effect(Condition::WonderRoom))) {
    if (stat == Stat::Def) value = p.stored_stats.spd;
    else if (stat == Stat::Spd) value = p.stored_stats.def;
  }
  // Unheard, ModifyBoost gives the boosts back as they were.
  if (!event_unheard(c, event_of<"ModifyBoost">(), on(stat_user ? stat_user : r))) {
    SparseBoosts boosts;
    boosts.set(boost_id(stat), boost);
    boosts = SV_EVENT(c, "ModifyBoost", on(stat_user ? stat_user : r), {}, {}, relay::boosts(boosts)).boosts();
    boost = boosts.get(boost_id(stat));
  }
  value = apply_boost(value, boost);
  return modify(value, modifier);
}
// Pokemon.getStat.
inline double get_stat(Ctx& c, Ref r, Stat stat, bool unboosted, bool unmodified) {
  const Pokemon& p = c.b.at(r);
  double value = p.stored_stats[stat];
  if (unmodified && pseudo_weather_state(c.b, effect(Condition::WonderRoom))) {
    if (stat == Stat::Def) stat = Stat::Spd;
    else if (stat == Stat::Spd) stat = Stat::Def;
  }
  if (!unboosted) {
    int boost = p.boosts[boost_id(stat)];
    // Unheard, ModifyBoost gives the boosts back as they were.
    if (!unmodified && !event_unheard(c, event_of<"ModifyBoost">(), on(r))) {
      boost = SV_EVENT(c, "ModifyBoost", on(r), {}, {}, relay::boosts(sparse(p.boosts))).boosts().get(boost_id(stat));
    }
    value = apply_boost(value, boost);
  }
  if (!unmodified) value = run_event(c, modify_stat_event(stat), on(r), {}, {}, relay::number(value)).number;
  if (stat == Stat::Spe && value > 10000) value = 10000;
  return value;
}
// Pokemon.getActionSpeed.
inline uint32_t get_action_speed(Ctx& c, Ref r) {
  double speed = get_stat(c, r, Stat::Spe, false, false);
  if (pseudo_weather_state(c.b, effect(Condition::TrickRoom))) speed = 10000 - speed;
  return uint32_t(trunc(speed, 13));
}
inline void update_speed(Ctx& c, Ref r) { c.b.at(r).speed = get_action_speed(c, r); }
// Battle.updateSpeed.
inline void update_all_speeds(Ctx& c) {
  for (int s = 0; s < 2; s++) {
    if (const Ref r = active_of(c.b, s); r && !c.b.at(r).fainted) update_speed(c, r);
  }
}
// Pokemon.getBestStat.
inline Stat get_best_stat(Ctx& c, Ref r, bool unboosted, bool unmodified) {
  Stat best = Stat::Atk;
  double best_value = 0;
  for (const Stat s : {Stat::Atk, Stat::Def, Stat::Spa, Stat::Spd, Stat::Spe}) {
    if (get_stat(c, r, s, unboosted, unmodified) > best_value) {
      best = s;
      best_value = get_stat(c, r, s, unboosted, unmodified);
    }
  }
  return best;
}
// Pokemon.getWeight.
inline double get_weight(Ctx& c, Ref r) {
  const double w = SV_EVENT(c, "ModifyWeight", on(r), {}, {}, relay::number(c.b.at(r).weight_hg)).number;
  return std::max(1.0, w);
}

// Battle.statModify.
inline int stat_modify(const SpeciesData& species, const Set& set, Stat stat) {
  const int i = int(stat);
  double value = species.base[size_t(i)];
  if (stat == Stat::Hp) {
    return int(trunc(trunc(2 * value + set.ivs[0] + trunc(double(set.evs[0]) / 4) + 100) * set.level / 100 + 10));
  }
  value = trunc(trunc(2 * value + set.ivs[size_t(i)] + trunc(double(set.evs[size_t(i)]) / 4)) * set.level / 100 + 5);
  const NatureData& nature = data(set.nature);
  if (nature.plus != nature.minus) {
    if (nature.plus == stat) value = trunc(trunc(value * 110, 16) / 100);
    else if (nature.minus == stat) value = trunc(trunc(value * 90, 16) / 100);
  }
  return int(value);
}
// Battle.calculatePP.
constexpr int calculate_pp(Move move, int pp_ups = 3) {
  const MoveData& d = data(move);
  if (d.no_pp_boosts) return d.pp;
  return d.pp * (5 + pp_ups) / 5;
}

// Pokemon.setSpecies. Nothing in Gen 9 listens for ModifySpecies.
inline bool set_species(Ctx& c, Ref r, Species raw, Effect, bool is_transform) {
  Pokemon& p = c.b.at(r);
  const SpeciesData& species = data(raw);
  p.species = raw;
  set_type(c, r, types_of({species.types[0], species.types[1]}), true);
  p.added_type = Type::None;
  p.known_type = true;
  p.weight_hg = species.weight_hg;
  // setSpecies works the stats out of the set at every call, and it is
  // called at every switch (clearVolatile) for the species the Pokémon had:
  // the set does not change, and what it last gave that species is kept.
  if (p.spread_of != raw) {
    p.spread_hp = uint16_t(stat_modify(species, p.set, Stat::Hp));
    for (const Stat s : {Stat::Atk, Stat::Def, Stat::Spa, Stat::Spd, Stat::Spe}) p.spread[s] = uint16_t(stat_modify(species, p.set, s));
    p.spread_of = raw;
  }
  const uint16_t hp = p.spread_hp;
  const Stats stats = p.spread;
  if (!p.maxhp) p.base_maxhp = p.maxhp = p.hp = hp;
  if (!is_transform) p.base_stored_stats = stats;
  p.stored_stats = stats;
  p.speed = p.stored_stats.spe;
  return true;
}
// Pokemon.updateMaxHp.
inline void update_max_hp(Ctx& c, Ref r) {
  Pokemon& p = c.b.at(r);
  const uint16_t now = uint16_t(stat_modify(data(p.species), p.set, Stat::Hp));
  if (now == p.base_maxhp) return;
  p.base_maxhp = now;
  p.hp = p.hp <= 0 ? 0 : uint16_t(std::max(1, int(now) - (int(p.maxhp) - int(p.hp))));
  p.maxhp = now;
  if (p.hp) SV_ADD(c, {part::text("-heal"), part::pokemon(c.b, r), part::health(c.b, r), part::text("[silent]")});
}
// A species' ability in a slot (0, 1, H or S), or its first.
constexpr Ability ability_in_slot(Species s, int slot) {
  const Ability a = data(s).abilities[size_t(slot)];
  return a != Ability::None ? a : data(s).abilities[0];
}
// Pokemon.formeChange. An empty `source` is Showdown's null; a caller that
// leaves the source out in Showdown passes c.effect.
inline bool forme_change(Ctx& c, Ref r, Species species, Effect source, bool is_permanent, int ability_slot, std::string_view message, bool) {
  Pokemon& p = c.b.at(r);
  if (!set_species(c, r, species, source)) return false;
  const Species shown = p.illusion ? c.b.at(p.illusion).species : species;
  if (is_permanent) {
    p.base_species = species;
    c.b.stamps++; // a species can answer events (Present)
    p.details_species = species;
    SV_ADD(c, {part::text("detailschange"), part::pokemon(c.b, r), part::details_only(c.b, r)});
    update_max_hp(c, r);
    if (!source) {
      p.forme_regression = true;
    } else if (source.kind == EffectKind::Item) {
      unported("a forme changed for good by an item");
    } else if (type_of(source) == EffectType::Status) {
      SV_ADD(c, {part::text("-formechange"), part::pokemon(c.b, r), part::species(species), part::text(message)});
    }
  } else {
    if (source && source.kind == EffectKind::Ability) {
      SV_ADD(c, {part::text("-formechange"), part::pokemon(c.b, r), part::species(species), part::text(message), part::from(source)});
    } else {
      SV_ADD(c, {part::text("-formechange"), part::pokemon(c.b, r), part::species(shown), part::text(message)});
    }
  }
  if (is_permanent && (!source || !(source.is(Ability::Disguise) || source.is(Ability::IceFace)))) {
    if (p.illusion && source) p.ability = Ability::None, held_written(c); // Illusion is not to wear off
    const Ability ability = ability_in_slot(species, ability_slot);
    if (source || !has_flag(p.ability, AbilityFlag::Cantsuppress)) set_ability(c, r, ability, {}, {}, true);
    p.base_ability = ability;
  }
  if (p.terastallized != Type::None) {
    p.known_type = true;
    p.apparent_type = types_of({p.terastallized});
  }
  return true;
}

// ---------------------------------------------------------------------------
// Move slots.
// ---------------------------------------------------------------------------
// Pokemon.baseMoveSlots[i]: a slot Transform or Mimic covered is kept aside,
// and every other slot is the one in use.
inline MoveSlot& base_slot(Pokemon& p, int i) { return p.move_slots[size_t(i)].is_virtual ? p.base_move_slots[size_t(i)] : p.move_slots[size_t(i)]; }
inline const MoveSlot& base_slot(const Pokemon& p, int i) {
  return p.move_slots[size_t(i)].is_virtual ? p.base_move_slots[size_t(i)] : p.move_slots[size_t(i)];
}
inline MoveSlot* get_move_data(Battle& b, Ref r, Move move) {
  Pokemon& p = b.at(r);
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].id == move) return &p.move_slots[size_t(i)];
  }
  return nullptr;
}
inline bool has_move(const Battle& b, Ref r, Move move) {
  const Pokemon& p = b.at(r);
  for (int i = 0; i < p.moves; i++) {
    if (p.move_slots[size_t(i)].id == move) return true;
  }
  return false;
}
// Pokemon.disableMove. With no source effect given, the effect in progress.
inline void disable_move(Ctx& c, Ref r, Move move, bool is_hidden, Effect source_effect) {
  if (!source_effect) source_effect = c.effect;
  Pokemon& p = c.b.at(r);
  for (int i = 0; i < p.moves; i++) {
    MoveSlot& slot = p.move_slots[size_t(i)];
    if (slot.id == move && slot.disabled != Disabled::Yes) {
      slot.disabled = is_hidden ? Disabled::Hidden : Disabled::Yes;
      slot.disabled_source = source_effect;
    }
  }
}
// Pokemon.deductPP.
inline int deduct_pp(Ctx& c, Ref r, Move move, int amount) {
  MoveSlot* slot = get_move_data(c.b, r, move);
  if (!slot) return 0;
  slot->used = true;
  if (!slot->pp) return 0;
  if (!amount) amount = 1;
  if (slot->pp < amount) {
    amount = slot->pp;
    slot->pp = 0;
  } else {
    slot->pp = uint8_t(slot->pp - amount);
  }
  return amount;
}
// Pokemon.moveUsed.
inline void move_used(Ctx& c, Ref r, const ActiveMove& move, int target_loc) {
  Pokemon& p = c.b.at(r);
  p.last_move = move.id;
  p.last_move_target = move.target;
  p.last_move_target_loc = int8_t(target_loc);
  p.move_this_turn = move.id;
}
// Pokemon.gotAttacked.
inline void got_attacked(Ctx& c, Ref r, Move move, Relay damage, Ref source) {
  Pokemon& p = c.b.at(r);
  if (p.n_attacked_by == p.attacked_by.size()) {
    // The oldest goes, unless it is the last that did damage.
    int last_damaging = -1;
    for (int i = 0; i < p.n_attacked_by; i++) {
      if (p.attacked_by[size_t(i)].damage_is_number) last_damaging = i;
    }
    const int drop = last_damaging == 0 ? 1 : 0;
    for (int i = drop + 1; i < p.n_attacked_by; i++) p.attacked_by[size_t(i - 1)] = p.attacked_by[size_t(i)];
    p.n_attacked_by--;
  }
  p.attacked_by[p.n_attacked_by++] = {source, move, damage.is_number() ? int32_t(damage.number) : 0, damage.is_number(), true, source.side};
}
inline const Attacker* get_last_attacked_by(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  return p.n_attacked_by ? &p.attacked_by[size_t(p.n_attacked_by - 1)] : nullptr;
}
inline const Attacker* get_last_damaged_by(const Battle& b, Ref r, bool) {
  // filterOutSameSide is tested against undefined, so given at all it filters.
  const Pokemon& p = b.at(r);
  for (int i = p.n_attacked_by - 1; i >= 0; i--) {
    const Attacker& a = p.attacked_by[size_t(i)];
    if (a.damage_is_number && !is_ally(r, a.source)) return &a;
  }
  return nullptr;
}
// Pokemon.getLockedMove: the move a Pokémon is locked into, or none.
// Move::Recharge is the turn spent recharging.
inline Move get_locked_move(Ctx& c, Ref r) {
  const Relay locked = priority_event(c, event_of<"LockMove">(), on(r));
  return locked.is_true() ? Move::None : locked.move();
}

// ---------------------------------------------------------------------------
// HP.
// ---------------------------------------------------------------------------
// Pokemon.faint: the HP it had.
inline int faint(Ctx& c, Ref r, Ref source, Effect effect) {
  Pokemon& p = c.b.at(r);
  if (p.fainted || p.faint_queued) return 0;
  const int d = p.hp;
  p.hp = 0;
  p.switch_flag = false;
  p.switch_flag_move = Move::None;
  p.faint_queued = true;
  if (c.b.faints == c.b.faint_queue.size()) unported("more than six queued faints");
  c.b.faint_queue[c.b.faints++] = {r, source, effect};
  return d;
}
// Pokemon.damage.
inline double damage_pokemon(Ctx& c, Ref r, double d, Ref source = {}, Effect effect = {}) {
  Pokemon& p = c.b.at(r);
  if (!p.hp || std::isnan(d) || d <= 0) return 0;
  if (d < 1 && d > 0) d = 1;
  d = trunc(d);
  if (d >= p.hp) {
    d = p.hp;
    faint(c, r, source, effect); // sets hp to 0
    return d;
  }
  p.hp = uint16_t(p.hp - d);
  return d;
}
// Pokemon.heal: the amount healed, or -1 for Showdown's false.
inline double heal_pokemon(Ctx& c, Ref r, double d) {
  Pokemon& p = c.b.at(r);
  if (!p.hp) return -1;
  d = trunc(d);
  if (std::isnan(d) || d <= 0) return -1;
  if (p.hp >= p.maxhp) return -1;
  if (p.hp + d > p.maxhp) d = p.maxhp - p.hp;
  p.hp = uint16_t(p.hp + d);
  return d;
}
// Pokemon.sethp.
inline double set_hp(Ctx& c, Ref r, double d) {
  Pokemon& p = c.b.at(r);
  if (!p.hp) return 0;
  d = trunc(d);
  if (d < 1) d = 1;
  d -= p.hp;
  double hp = p.hp + d;
  if (hp > p.maxhp) {
    d -= hp - p.maxhp;
    hp = p.maxhp;
  }
  p.hp = uint16_t(hp);
  return d;
}
// Pokemon.tryTrap.
inline bool try_trap(Ctx& c, Ref r, bool is_hidden) {
  if (!run_status_immunity(c, r, Condition::Trapped)) return false;
  Pokemon& p = c.b.at(r);
  if (p.trapped != Trapped::No && is_hidden) return true;
  p.trapped = is_hidden ? Trapped::Hidden : Trapped::Yes;
  return true;
}

// ---------------------------------------------------------------------------
// Status.
// ---------------------------------------------------------------------------
// The `status` of an event's source effect, when it is a move.
inline Condition status_of(const SourceEffect& e) {
  if (e.made_up_status != Condition::None) return e.made_up_status;
  if (e.move) return e.move->hit.status;
  if (e.effect.is_move()) return data(e.effect.move()).hit.status;
  return Condition::None;
}
// A condition's durationCallback, called as Showdown calls it: not as an event.
inline int duration_callback(Ctx& c, Effect e, Subject target, Ref source, Effect source_effect) {
  return int(call(c, {e, Callback::durationCallback}, relay::undefined, target, source, source_effect).number);
}
// Pokemon.setStatus.
inline Relay set_status(Ctx& c, Ref r, Condition status, Ref source, SourceEffect source_effect, bool ignore_immunities) {
  Pokemon& p = c.b.at(r);
  if (!p.hp) return relay::no;
  if (!p.is_active && status != Condition::None) return relay::no;
  if (!source) source = c.event.source;
  if (!source_effect) source_effect = SourceEffect(c.effect), source_effect.move = c.effect.is_move() ? c.active_move : nullptr;
  if (!source) source = r;
  if (p.status == status) {
    const Condition of_effect = status_of(source_effect);
    if (of_effect != Condition::None && of_effect == p.status) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, r), part::status(p.status)});
    } else if (of_effect != Condition::None) {
      SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source)});
      attr_last_move(c, "[still]");
    }
    return relay::no;
  }
  if (!ignore_immunities && status != Condition::None &&
      !(has_ability(c, source, Ability::Corrosion) && (status == Condition::Tox || status == Condition::Psn))) {
    if (!run_status_immunity(c, r, status == Condition::Tox ? Condition::Psn : status)) {
      if (status_of(source_effect) != Condition::None) SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, r)});
      return relay::no;
    }
  }
  const Condition prev_status = p.status;
  const EffectState prev_state = p.status_state;
  if (status != Condition::None) {
    const Relay result = SV_EVENT(c, "SetStatus", on(r), source, source_effect, relay::effect(effect(status)));
    if (!result.truthy()) return result;
  }
  p.status = status;
  held_written(c);
  p.status_state = init_effect_state(c.b, status != Condition::None, HolderKind::Pokemon, r);
  p.status_state.source = source;
  if (status != Condition::None) {
    if (data(status).duration) p.status_state.duration = data(status).duration;
    if (has(effect(status), Callback::durationCallback)) {
      p.status_state.duration = int16_t(duration_callback(c, effect(status), on(r), source, source_effect.effect));
    }
    if (!SV_SINGLE(c, "Start", effect(status), &p.status_state, on(r), source, source_effect).truthy()) {
      p.status = prev_status;
      held_written(c);
      p.status_state = prev_state;
      return relay::no;
    }
    if (!SV_EVENT(c, "AfterSetStatus", on(r), source, source_effect, relay::effect(effect(status))).truthy()) return relay::no;
  }
  return relay::yes;
}
// Pokemon.trySetStatus.
inline Relay try_set_status(Ctx& c, Ref r, Condition status, Ref source, SourceEffect source_effect) {
  const Pokemon& p = c.b.at(r);
  return set_status(c, r, p.status != Condition::None ? p.status : status, source, source_effect);
}
// Pokemon.cureStatus.
inline bool cure_status(Ctx& c, Ref r, bool silent) {
  Pokemon& p = c.b.at(r);
  if (!p.hp || p.status == Condition::None) return false;
  SV_ADD(c, {part::text("-curestatus"), part::pokemon(c.b, r), part::status(p.status), part::text(silent ? "[silent]" : "[msg]")});
  if (p.status == Condition::Slp && remove_volatile(c, r, Condition::Nightmare)) {
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, r), part::text("Nightmare"), part::text("[silent]")});
  }
  set_status(c, r, Condition::None);
  return true;
}
// Pokemon.clearStatus.
inline bool clear_status(Ctx& c, Ref r) {
  Pokemon& p = c.b.at(r);
  if (!p.hp || p.status == Condition::None) return false;
  if (p.status == Condition::Slp && remove_volatile(c, r, Condition::Nightmare)) {
    SV_ADD(c, {part::text("-end"), part::pokemon(c.b, r), part::text("Nightmare"), part::text("[silent]")});
  }
  set_status(c, r, Condition::None);
  return true;
}

// ---------------------------------------------------------------------------
// Items.
// ---------------------------------------------------------------------------
// RESTORATIVE_BERRIES (pokemon.ts).
constexpr bool restorative(Item item) {
  for (const Item berry : {Item::LeppaBerry, Item::AguavBerry, Item::EnigmaBerry, Item::FigyBerry, Item::IapapaBerry,
                           Item::MagoBerry, Item::SitrusBerry, Item::WikiBerry, Item::OranBerry}) {
    if (item == berry) return true;
  }
  return false;
}
// Pokemon.eatItem.
inline bool eat_item(Ctx& c, Ref r, bool force, Ref source, Effect source_effect) {
  Pokemon& p = c.b.at(r);
  if (p.item == Item::None) return false;
  if ((!p.hp && p.item != Item::JabocaBerry && p.item != Item::RowapBerry) || !p.is_active) return false;
  if (!source_effect) source_effect = c.effect;
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  const Item item = p.item;
  if (source_effect.kind == EffectKind::Item && source_effect.id && p.item != source_effect.item() && source == r) return false;
  if (SV_EVENT(c, "UseItem", on(r), {}, {}, relay::effect(effect(item))).truthy() &&
      (force || SV_EVENT(c, "TryEatItem", on(r), {}, {}, relay::effect(effect(item))).truthy())) {
    SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, r), part::item(item), part::text("[eat]")});
    SV_SINGLE(c, "Eat", effect(item), &p.item_state, on(r), source, source_effect);
    SV_EVENT(c, "EatItem", on(r), source, source_effect, relay::effect(effect(item)));
    if (restorative(item)) {
      switch (p.pending_staleness) {
      case Staleness::Internal:
        if (p.staleness != Staleness::External) p.staleness = Staleness::Internal;
        break;
      case Staleness::External: p.staleness = Staleness::External; break;
      case Staleness::None: break;
      }
      p.pending_staleness = Staleness::None;
    }
    p.last_item = p.item;
    p.item = Item::None;
    held_written(c);
    clear_effect_state(p.item_state);
    p.used_item_this_turn = true;
    p.ate_berry = true;
    SV_EVENT(c, "AfterUseItem", on(r), {}, {}, relay::effect(effect(item)));
    return true;
  }
  return false;
}
// Pokemon.useItem.
inline bool use_item(Ctx& c, Ref r, Ref source, Effect source_effect) {
  Pokemon& p = c.b.at(r);
  if ((!p.hp && !data(p.item).is_gem) || !p.is_active) return false;
  if (p.item == Item::None) return false;
  if (!source_effect) source_effect = c.effect;
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  const Item item = p.item;
  if (source_effect.kind == EffectKind::Item && source_effect.id && p.item != source_effect.item() && source == r) return false;
  if (SV_EVENT(c, "UseItem", on(r), {}, {}, relay::effect(effect(item))).truthy()) {
    if (item == Item::RedCard) {
      SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, r), part::item(item), part::of(c.b, source)});
    } else if (data(item).is_gem) {
      SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, r), part::item(item), part::text("[from] gem"),
              part::tagged("[move] ", part::move(c.active_move ? c.active_move->id : Move::None))});
    } else {
      SV_ADD(c, {part::text("-enditem"), part::pokemon(c.b, r), part::item(item)});
    }
    if (data(item).boosts) boost(c, data(item).boosts, r, source, effect(item));
    SV_SINGLE(c, "Use", effect(item), &p.item_state, on(r), source, source_effect);
    p.last_item = p.item;
    p.item = Item::None;
    held_written(c);
    clear_effect_state(p.item_state);
    p.used_item_this_turn = true;
    SV_EVENT(c, "AfterUseItem", on(r), {}, {}, relay::effect(effect(item)));
    return true;
  }
  return false;
}
// Pokemon.takeItem.
inline Item take_item(Ctx& c, Ref r, Ref source) {
  Pokemon& p = c.b.at(r);
  if (!source) source = r;
  if (p.item == Item::None) return Item::None;
  const Item item = p.item;
  if (SV_EVENT(c, "TakeItem", on(r), source, {}, relay::effect(effect(item))).truthy()) {
    p.item = Item::None;
    held_written(c);
    clear_effect_state(p.item_state);
    EffectState old_state = p.item_state;
    p.pending_staleness = Staleness::None;
    SV_SINGLE(c, "End", effect(item), &old_state, on(r));
    SV_EVENT(c, "AfterTakeItem", on(r), {}, {}, relay::effect(effect(item)));
    return item;
  }
  return Item::None;
}
// Pokemon.setItem.
inline bool set_item(Ctx& c, Ref r, Item item, Ref source, Effect effect_) {
  Pokemon& p = c.b.at(r);
  if (!p.hp || !p.is_active) return false;
  // RESTORATIVE_BERRIES has Leppa Berry, so the staleness is always pending.
  const bool inflicted = c.effect.is(Move::Trick) || c.effect.is(Move::Switcheroo);
  const bool external = inflicted && source && !is_ally(source, r);
  p.pending_staleness = external ? Staleness::External : Staleness::Internal;
  const Item old_item = p.item;
  EffectState old_state = p.item_state;
  p.item = item;
  held_written(c);
  p.item_state = init_effect_state(c.b, item != Item::None, HolderKind::Pokemon, r);
  if (old_item != Item::None) SV_SINGLE(c, "End", effect(old_item), &old_state, on(r));
  if (item != Item::None) SV_SINGLE(c, "Start", effect(item), &p.item_state, on(r), source, effect_);
  return true;
}

// ---------------------------------------------------------------------------
// Abilities.
// ---------------------------------------------------------------------------
// Pokemon.setAbility: the old ability (truthy), or false or null.
inline Relay set_ability(Ctx& c, Ref r, Ability ability, Ref source, Effect source_effect, bool is_from_forme_change, bool is_transform) {
  Pokemon& p = c.b.at(r);
  if (!p.hp) return relay::no;
  if (!source_effect) source_effect = c.effect;
  const Ability old_ability = p.ability;
  if (!is_from_forme_change) {
    if (has_flag(ability, AbilityFlag::Cantsuppress) || has_flag(p.ability, AbilityFlag::Cantsuppress)) return relay::no;
  }
  if (!is_from_forme_change && !is_transform) {
    const Relay result = SV_EVENT(c, "SetAbility", on(r), source, source_effect, relay::effect(effect(ability)));
    if (!result.truthy()) return result;
  }
  SV_SINGLE(c, "End", effect(old_ability), &p.ability_state, on(r), source);
  p.ability = ability;
  held_written(c);
  p.ability_state = init_effect_state(c.b, ability != Ability::None, HolderKind::Pokemon, r);
  if (source_effect && !is_from_forme_change && !is_transform) {
    if (source_effect.is(Ability::Mummy) || source_effect.is(Ability::LingeringAroma)) {
      SV_ADD(c, {part::text("-activate"), part::pokemon(c.b, source), part::fullname(source_effect), part::pokemon(c.b, r),
              part::tagged("[ability] ", part::ability(old_ability))});
    } else if (source) {
      SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, r), part::ability(ability), part::ability(old_ability),
              part::from(source_effect), part::of(c.b, source)});
    } else {
      SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, r), part::ability(ability), part::ability(old_ability), part::from(source_effect)});
    }
  }
  if (ability != Ability::None && (!is_transform || old_ability != ability)) {
    SV_SINGLE(c, "Start", effect(ability), &p.ability_state, on(r), source);
  }
  // The old ability's id; an empty id is falsy.
  return old_ability != Ability::None ? relay::effect(effect(old_ability)) : relay::not_fail;
}

// ---------------------------------------------------------------------------
// Volatiles.
// ---------------------------------------------------------------------------
inline void remove_linked_volatiles(Ctx& c, Ref r, Condition linked_status, const std::array<Ref, 2>& linked, int n) {
  for (int i = 0; i < n; i++) {
    const Ref other = linked[size_t(i)];
    EffectState* state = volatile_state(c.b, other, linked_status);
    if (!state) continue;
    int kept = 0;
    for (int k = 0; k < state->n_linked; k++) {
      if (state->linked_pokemon[size_t(k)] != r) state->linked_pokemon[size_t(kept++)] = state->linked_pokemon[size_t(k)];
    }
    state->n_linked = uint8_t(kept);
    if (!state->n_linked) remove_volatile(c, other, linked_status);
  }
}
// Pokemon.addVolatile.
inline Relay add_volatile(Ctx& c, Ref r, Condition status, Ref source, SourceEffect source_effect, Condition linked_status) {
  Pokemon& p = c.b.at(r);
  if (status == Condition::None) unported("a volatile with no id");
  if (!p.hp && !data(status).affects_fainted) return relay::no;
  if (linked_status != Condition::None && source && !c.b.at(source).hp) return relay::no;
  if (!source) source = c.event.source;
  if (!source_effect) source_effect = SourceEffect(c.effect), source_effect.move = c.effect.is_move() ? c.active_move : nullptr;
  if (!source) source = r;
  if (EffectState* state = volatile_state(c.b, r, status)) {
    if (!has(effect(status), Callback::onRestart)) return relay::no;
    return SV_SINGLE(c, "Restart", effect(status), state, on(r), source, source_effect);
  }
  if (!run_status_immunity(c, r, status)) {
    if (status_of(source_effect) != Condition::None) SV_ADD(c, {part::text("-immune"), part::pokemon(c.b, r)});
    return relay::no;
  }
  Relay result = SV_EVENT(c, "TryAddVolatile", on(r), source, source_effect, relay::effect(effect(status)));
  if (!result.truthy()) return result;
  const bool known = present_is_current(c);
  EffectState& state = push_volatile(c, r, status);
  state = init_effect_state(c.b, true, HolderKind::Pokemon, r);
  came_into_play(c, known, effect(status), c.b.present.pokemon[r.side]);
  state.source = source;
  state.source_slot = int8_t(source.side);
  state.source_effect = source_effect.effect;
  if (data(status).duration) state.duration = data(status).duration;
  if (has(effect(status), Callback::durationCallback)) {
    state.duration = int16_t(duration_callback(c, effect(status), on(r), source, source_effect.effect));
  }
  const uint32_t stamp = state.stamp;
  result = SV_SINGLE(c, "Start", effect(status), &state, on(r), source, source_effect);
  if (!result.truthy()) {
    // delete this.volatiles[status.id]
    if (Volatile* v = find_volatile(c.b.at(r), status); v && v->state.stamp == stamp) v->id = Condition::None;
    return result;
  }
  if (linked_status != Condition::None && source) {
    EffectState* theirs = volatile_state(c.b, source, linked_status);
    if (!theirs) {
      add_volatile(c, source, linked_status, r, source_effect);
      theirs = volatile_state(c.b, source, linked_status);
      if (!theirs) unported("a linked volatile that could not be added");
      theirs->linked_pokemon[0] = r, theirs->n_linked = 1;
      theirs->linked_status = status;
    } else {
      if (theirs->n_linked == theirs->linked_pokemon.size()) unported("more than two Pokémon linked to one volatile");
      theirs->linked_pokemon[theirs->n_linked++] = r;
    }
    EffectState* mine = volatile_state(c.b, r, status);
    mine->linked_pokemon[0] = source, mine->n_linked = 1;
    mine->linked_status = linked_status;
  }
  return relay::yes;
}
// Pokemon.removeVolatile.
inline bool remove_volatile(Ctx& c, Ref r, Condition status) {
  Pokemon& p = c.b.at(r);
  if (!p.hp) return false;
  Volatile* v = find_volatile(p, status);
  if (!v) return false;
  const auto linked = v->state.linked_pokemon;
  const int n_linked = v->state.n_linked;
  const Condition linked_status = v->state.linked_status;
  const uint32_t stamp = v->state.stamp;
  SV_SINGLE(c, "End", effect(status), &v->state, on(r));
  // delete this.volatiles[status.id]: whatever has that id now.
  (void)stamp;
  if (Volatile* now = find_volatile(c.b.at(r), status)) now->id = Condition::None;
  if (n_linked) remove_linked_volatiles(c, r, linked_status, linked, n_linked);
  return true;
}
// `delete pokemon.volatiles[id]`: gone, with no End event.
inline bool delete_volatile(Ctx& c, Ref r, Condition status) {
  Volatile* v = find_volatile(c.b.at(r), status);
  if (!v) return false;
  v->id = Condition::None;
  return true;
}

// Pokemon.clearVolatile. Setting the species again puts the stored stats
// back and the speed to the stored Speed.
inline void clear_volatile(Ctx& c, Ref r, bool include_switch_flags) {
  Pokemon& p = c.b.at(r);
  p.boosts = Boosts{};
  // moveSlots = baseMoveSlots.slice(): the moves Mimic or Transform gave go.
  for (int i = 0; i < p.base_moves; i++) {
    if (p.move_slots[size_t(i)].is_virtual) p.move_slots[size_t(i)] = p.base_move_slots[size_t(i)];
  }
  p.moves = p.base_moves;
  p.transformed = false;
  p.ability = p.base_ability;
  held_written(c);
  if (p.can_terastallize == CanTera::NotNow) p.can_terastallize = CanTera::Yes;
  for (int i = 0; i < p.n_volatiles; i++) {
    const Volatile& v = p.volatiles[size_t(i)];
    if (v.id != Condition::None && v.state.linked_status != Condition::None) {
      remove_linked_volatiles(c, r, v.state.linked_status, v.state.linked_pokemon, v.state.n_linked);
    }
  }
  p.n_volatiles = 0;
  if (include_switch_flags) {
    p.switch_flag = p.force_switch_flag = false;
    p.switch_flag_move = Move::None;
  }
  p.last_move = p.last_move_used = Move::None;
  p.move_this_turn = Move::None;
  p.move_last_turn_result = p.move_this_turn_result = MoveResult::Undefined;
  p.last_damage = 0;
  p.n_attacked_by = 0;
  p.hurt_this_turn = -1;
  p.newly_switched = true;
  p.being_called_back = false;
  p.volatile_staleness = false;
  p.ability_state.started = false;
  p.item_state.started = false;
  set_species(c, r, p.base_species, c.effect);
  p.apparent_type = types_of({data(p.base_species).types[0], data(p.base_species).types[1]});
}

// Pokemon.copyVolatileFrom.
inline void copy_volatile_from(Ctx& c, Ref r, Ref from, SelfSwitch cause) {
  Pokemon& p = c.b.at(r);
  Pokemon& old = c.b.at(from);
  clear_volatile(c, r);
  if (cause != SelfSwitch::Shedtail) p.boosts = old.boosts;
  for (int i = 0; i < old.n_volatiles; i++) {
    Volatile& v = old.volatiles[size_t(i)];
    if (v.id == Condition::None) continue;
    if (cause == SelfSwitch::Shedtail && v.id != Condition::Substitute) continue;
    if (data(v.id).no_copy) continue;
    EffectState& copy = push_volatile(c, r, v.id);
    copy = v.state;
    // initEffectState({...state, target: this}): a new object, with no effect
    // order since the Pokémon it is made for is not active yet.
    copy.stamp = ++c.b.stamps;
    copy.target = HolderKind::Pokemon, copy.target_pokemon = r;
    copy.effect_order = 0;
    if (copy.n_linked) {
      v.state.n_linked = 0;
      v.state.linked_status = Condition::None;
      for (int k = 0; k < copy.n_linked; k++) {
        EffectState* theirs = volatile_state(c.b, copy.linked_pokemon[size_t(k)], copy.linked_status);
        if (!theirs) continue;
        for (int m = 0; m < theirs->n_linked; m++) {
          if (theirs->linked_pokemon[size_t(m)] == from) theirs->linked_pokemon[size_t(m)] = r;
        }
      }
    }
  }
  clear_volatile(c, from);
  for (int i = 0; i < p.n_volatiles; i++) {
    if (p.volatiles[size_t(i)].id == Condition::None) continue;
    SV_SINGLE(c, "Copy", effect(p.volatiles[size_t(i)].id), &p.volatiles[size_t(i)].state, on(r));
  }
}

// Pokemon.transformInto.
inline bool transform_into(Ctx& c, Ref r, Ref into, Effect effect_) {
  Pokemon& p = c.b.at(r);
  Pokemon& other = c.b.at(into);
  const Species species = other.species;
  const Species base = data(species).base_species;
  if (other.fainted || p.illusion || other.illusion || has_volatile(c.b, into, Condition::Substitute) || other.transformed ||
      p.transformed || ((base == Species::Ogerpon || base == Species::Terapagos) && (p.terastallized != Type::None || other.terastallized != Type::None)) ||
      p.terastallized == Type::Stellar) {
    return false;
  }
  if (!set_species(c, r, species, effect_, true)) return false;
  p.transformed = true;
  p.weight_hg = other.weight_hg;
  const TypeList types = get_types(c, into, true, true);
  const EffectState* roost = volatile_state(c.b, into, Condition::Roost);
  set_type(c, r, roost ? roost->type_was : types, true);
  p.added_type = other.added_type;
  p.known_type = is_ally(r, into) && other.known_type;
  p.apparent_type = other.apparent_type;
  p.stored_stats = other.stored_stats;
  for (int i = 0; i < p.base_moves; i++) {
    if (!p.move_slots[size_t(i)].is_virtual) p.base_move_slots[size_t(i)] = p.move_slots[size_t(i)];
  }
  p.times_attacked = other.times_attacked;
  for (int i = 0; i < other.moves; i++) {
    const MoveSlot& theirs = other.move_slots[size_t(i)];
    const uint8_t pp = uint8_t(std::min<int>(5, data(theirs.id).pp));
    p.move_slots[size_t(i)] = {.id = theirs.id, .pp = pp, .maxpp = pp, .target = theirs.target, .is_virtual = true};
  }
  // A slot the other has none for is empty, and still covered.
  for (int i = other.moves; i < p.base_moves; i++) p.move_slots[size_t(i)] = {.is_virtual = true};
  p.moves = other.moves;
  p.boosts = other.boosts;
  static constexpr Condition COPIED[] = {Condition::DragonCheer, Condition::FocusEnergy};
  for (const Condition v : COPIED) remove_volatile(c, r, v);
  for (const Condition v : COPIED) {
    if (const EffectState* theirs = volatile_state(c.b, into, v)) {
      add_volatile(c, r, v);
      if (v == Condition::DragonCheer) {
        if (EffectState* mine = volatile_state(c.b, r, v)) mine->has_dragon_type = theirs->has_dragon_type;
      }
    }
  }
  if (effect_) SV_ADD(c, {part::text("-transform"), part::pokemon(c.b, r), part::pokemon(c.b, into), part::from(effect_)});
  else SV_ADD(c, {part::text("-transform"), part::pokemon(c.b, r), part::pokemon(c.b, into)});
  if (p.terastallized != Type::None) {
    p.known_type = true;
    p.apparent_type = types_of({p.terastallized});
  }
  set_ability(c, r, other.ability, r, {}, true, true);
  if ((base == Species::Ogerpon || base == Species::Terapagos) && p.can_terastallize == CanTera::Yes) p.can_terastallize = CanTera::NotNow;
  return true;
}

// Pokemon.getCappedBoost.
inline SparseBoosts get_capped_boost(Ctx& c, Ref r, const SparseBoosts& boosts) {
  const Pokemon& p = c.b.at(r);
  SparseBoosts capped;
  for (int i = 0; i < boosts.n; i++) {
    const int stat = boosts.order[size_t(i)];
    const int boost = boosts.get(stat);
    if (!boost) continue;
    capped.set(stat, std::clamp(p.boosts[stat] + boost, -6, 6) - p.boosts[stat]);
  }
  return capped;
}
// Pokemon.boostBy: the last stat's change.
inline int boost_by(Ctx& c, Ref r, const SparseBoosts& boosts) {
  Pokemon& p = c.b.at(r);
  const SparseBoosts capped = get_capped_boost(c, r, boosts);
  int delta = 0;
  for (int i = 0; i < capped.n; i++) {
    const int stat = capped.order[size_t(i)];
    delta = capped.get(stat);
    p.boosts[stat] = int8_t(p.boosts[stat] + delta);
  }
  return delta;
}
// Pokemon.setBoost.
inline void set_boost(Ctx& c, Ref r, const SparseBoosts& boosts) {
  Pokemon& p = c.b.at(r);
  for (int i = 0; i < boosts.n; i++) p.boosts[boosts.order[size_t(i)]] = int8_t(boosts.get(boosts.order[size_t(i)]));
}
inline void clear_boosts(Ctx& c, Ref r) { c.b.at(r).boosts = Boosts{}; }
inline int positive_boosts(const Battle& b, Ref r) {
  int total = 0;
  for (int i = 0; i < BOOST_STATS; i++) {
    if (b.at(r).boosts[i] > 0) total += b.at(r).boosts[i];
  }
  return total;
}

// Pokemon.effectiveWeather: the weather as this Pokémon feels it.
inline Condition effective_weather(Ctx& c, Ref r) {
  const Condition weather = effective_weather(c);
  switch (weather) {
  case Condition::Sunnyday:
  case Condition::Raindance:
  case Condition::Desolateland:
  case Condition::Primordialsea:
    if (has_item(c, r, Item::UtilityUmbrella)) return Condition::None;
    break;
  default: break;
  }
  return weather;
}

// ---------------------------------------------------------------------------
// Side conditions (side.ts).
// ---------------------------------------------------------------------------
inline SideCondition* find_condition(std::span<SideCondition> list, Condition id) {
  if (id == Condition::None) return nullptr;
  for (SideCondition& sc : list) {
    if (sc.id == id) return &sc;
  }
  return nullptr;
}
inline EffectState* side_condition_state(Battle& b, int side, Condition id) {
  Side& s = b.sides[size_t(side)];
  SideCondition* sc = find_condition({s.side_conditions.data(), s.n_side_conditions}, id);
  return sc ? &sc->state : nullptr;
}
inline EffectState* slot_condition_state(Battle& b, int side, Condition id) {
  Side& s = b.sides[size_t(side)];
  SideCondition* sc = find_condition({s.slot_conditions.data(), s.n_slot_conditions}, id);
  return sc ? &sc->state : nullptr;
}
template <size_t N> void compact_conditions(std::array<SideCondition, N>& list, uint8_t& n) {
  int kept = 0;
  for (int i = 0; i < n; i++) {
    if (list[size_t(i)].id == Condition::None) continue;
    if (kept != i) list[size_t(kept)] = list[size_t(i)];
    kept++;
  }
  n = uint8_t(kept);
}
template <size_t N> EffectState& push_condition(Ctx& c, std::array<SideCondition, N>& list, uint8_t& n, Condition id) {
  if (n == N) {
    if (c.event_depth == 0) compact_conditions(list, n);
    if (n == N) unported("more conditions on a side than there is room for");
  }
  list[n].id = id;
  list[n].state = EffectState{};
  c.b.stamps++; // as push_volatile
  return list[n++].state;
}
// Side.addSideCondition.
inline Relay add_side_condition(Ctx& c, int side, Condition status, Ref source, SourceEffect source_effect) {
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  if (!source) unported("a side condition with no source");
  Side& s = c.b.sides[size_t(side)];
  if (EffectState* state = side_condition_state(c.b, side, status)) {
    if (!has(effect(status), Callback::onSideRestart)) return relay::no;
    return SV_SINGLE(c, "SideRestart", effect(status), state, on_side(side), source, source_effect);
  }
  const bool known = present_is_current(c);
  EffectState& state = push_condition(c, s.side_conditions, s.n_side_conditions, status);
  state = init_effect_state(c.b, true, HolderKind::Side, {}, side);
  came_into_play(c, known, effect(status), c.b.present.side[size_t(side)]);
  state.source = source;
  state.source_slot = int8_t(source.side);
  state.duration = data(status).duration;
  if (has(effect(status), Callback::durationCallback)) {
    state.duration = int16_t(duration_callback(c, effect(status), on(active_of(c.b, side)), source, source_effect.effect));
  }
  if (!SV_SINGLE(c, "SideStart", effect(status), &state, on_side(side), source, source_effect).truthy()) {
    if (SideCondition* sc = find_condition({s.side_conditions.data(), s.n_side_conditions}, status)) sc->id = Condition::None;
    return relay::no;
  }
  SV_EVENT(c, "SideConditionStart", on_side(side), source, effect(status));
  return relay::yes;
}
// Side.removeSideCondition.
inline bool remove_side_condition(Ctx& c, int side, Condition status) {
  Side& s = c.b.sides[size_t(side)];
  SideCondition* sc = find_condition({s.side_conditions.data(), s.n_side_conditions}, status);
  if (!sc) return false;
  SV_SINGLE(c, "SideEnd", effect(status), &sc->state, on_side(side));
  if (SideCondition* now = find_condition({s.side_conditions.data(), s.n_side_conditions}, status)) now->id = Condition::None;
  return true;
}
// Side.addSlotCondition, for the side's one slot.
inline Relay add_slot_condition(Ctx& c, int side, Condition status, Ref source, SourceEffect source_effect) {
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  if (!source) unported("a slot condition with no source");
  Side& s = c.b.sides[size_t(side)];
  if (EffectState* state = slot_condition_state(c.b, side, status)) {
    if (!has(effect(status), Callback::onRestart)) return relay::no;
    return SV_SINGLE(c, "Restart", effect(status), state, on_side(side), source, source_effect);
  }
  const bool known = present_is_current(c);
  EffectState& state = push_condition(c, s.slot_conditions, s.n_slot_conditions, status);
  state = init_effect_state(c.b, true, HolderKind::Side, {}, side);
  came_into_play(c, known, effect(status), c.b.present.pokemon[size_t(side)]);
  state.source = source;
  state.source_slot = int8_t(source.side);
  state.is_slot_condition = true;
  state.duration = data(status).duration;
  if (has(effect(status), Callback::durationCallback)) {
    state.duration = int16_t(duration_callback(c, effect(status), on(active_of(c.b, side)), source, source_effect.effect));
  }
  if (!SV_SINGLE(c, "Start", effect(status), &state, on(active_of(c.b, side)), source, source_effect).truthy()) {
    if (SideCondition* sc = find_condition({s.slot_conditions.data(), s.n_slot_conditions}, status)) sc->id = Condition::None;
    return relay::no;
  }
  return relay::yes;
}
// Side.removeSlotCondition.
inline bool remove_slot_condition(Ctx& c, int side, Condition status) {
  Side& s = c.b.sides[size_t(side)];
  SideCondition* sc = find_condition({s.slot_conditions.data(), s.n_slot_conditions}, status);
  if (!sc) return false;
  SV_SINGLE(c, "End", effect(status), &sc->state, on(active_of(c.b, side)));
  if (SideCondition* now = find_condition({s.slot_conditions.data(), s.n_slot_conditions}, status)) now->id = Condition::None;
  return true;
}

// ---------------------------------------------------------------------------
// The field (field.ts).
// ---------------------------------------------------------------------------
inline EffectState* pseudo_weather_state(Battle& b, Effect id) {
  for (int i = 0; i < b.field.pseudo_weathers; i++) {
    if (b.field.pseudo_weather[size_t(i)].effect == id && id) return &b.field.pseudo_weather[size_t(i)].state;
  }
  return nullptr;
}
inline Condition effective_weather(Ctx& c) { return suppressing_weather(c) ? Condition::None : c.b.field.weather; }
inline bool is_weather(Ctx& c, Condition weather) { return effective_weather(c) == weather; }
inline bool is_weather(Ctx& c, std::initializer_list<Condition> list) {
  const Condition ours = effective_weather(c);
  for (const Condition w : list) {
    if (ours == w) return true;
  }
  return false;
}
// Field.setWeather: true, false, or null when something forbade it.
inline Relay set_weather(Ctx& c, Condition status, Ref source, SourceEffect source_effect) {
  Field& f = c.b.field;
  if (!source_effect) source_effect = c.effect;
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  if (f.weather == status) return relay::no; // Gen 9: whatever set it
  if (source) {
    const Relay result = SV_EVENT(c, "SetWeather", on(source), source, effect(status));
    if (!result.truthy()) {
      if (result.is_false()) {
        const bool move_sets_weather = source_effect.effect.is_move() && data(source_effect.effect.move()).hit.weather != Condition::None;
        if (move_sets_weather) {
          SV_ADD(c, {part::text("-fail"), part::pokemon(c.b, source), part::name(source_effect.effect), part::tagged("[from] ", part::id(effect(f.weather)))});
        } else if (source_effect.effect.kind == EffectKind::Ability && source_effect.effect) {
          SV_ADD(c, {part::text("-ability"), part::pokemon(c.b, source), part::name(source_effect.effect),
                  part::tagged("[from] ", part::id(effect(f.weather))), part::text("[fail]")});
        }
      }
      return relay::null;
    }
  }
  const Condition prev = f.weather;
  const EffectState prev_state = f.weather_state;
  f.weather = status;
  f.weather_state = init_effect_state(c.b, true);
  if (source) {
    f.weather_state.source = source;
    f.weather_state.source_slot = int8_t(source.side);
  }
  if (data(status).duration) f.weather_state.duration = data(status).duration;
  if (has(effect(status), Callback::durationCallback)) {
    if (!source) unported("setting weather without a source");
    f.weather_state.duration = int16_t(duration_callback(c, effect(status), on(source), source, source_effect.effect));
  }
  if (!SV_SINGLE(c, "FieldStart", effect(status), &f.weather_state, FIELD, source, source_effect).truthy()) {
    f.weather = prev;
    f.weather_state = prev_state;
    c.b.stamps++; // back in play (Present)
    return relay::no;
  }
  each_event(c, event_of<"WeatherChange">(), source_effect, true);
  return relay::yes;
}
// Field.clearWeather.
inline bool clear_weather(Ctx& c) {
  Field& f = c.b.field;
  if (f.weather == Condition::None) return false;
  SV_SINGLE(c, "FieldEnd", effect(f.weather), &f.weather_state, FIELD);
  f.weather = Condition::None;
  clear_effect_state(f.weather_state);
  each_event(c, event_of<"WeatherChange">());
  return true;
}
// Field.setTerrain.
inline bool set_terrain(Ctx& c, Condition status, Ref source, SourceEffect source_effect) {
  Field& f = c.b.field;
  if (!source_effect) source_effect = c.effect;
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  if (!source) unported("setting terrain without a source");
  if (f.terrain == status) return false;
  const Condition prev = f.terrain;
  const EffectState prev_state = f.terrain_state;
  f.terrain = status;
  f.terrain_state = init_effect_state(c.b, true);
  f.terrain_state.source = source;
  f.terrain_state.source_slot = int8_t(source.side);
  f.terrain_state.duration = data(status).duration;
  if (has(effect(status), Callback::durationCallback)) {
    f.terrain_state.duration = int16_t(duration_callback(c, effect(status), on(source), source, source_effect.effect));
  }
  if (!SV_SINGLE(c, "FieldStart", effect(status), &f.terrain_state, FIELD, source, source_effect).truthy()) {
    f.terrain = prev;
    f.terrain_state = prev_state;
    c.b.stamps++; // back in play (Present)
    return false;
  }
  each_event(c, event_of<"TerrainChange">(), source_effect, true);
  return true;
}
// Field.clearTerrain.
inline bool clear_terrain(Ctx& c) {
  Field& f = c.b.field;
  if (f.terrain == Condition::None) return false;
  SV_SINGLE(c, "FieldEnd", effect(f.terrain), &f.terrain_state, FIELD);
  f.terrain = Condition::None;
  clear_effect_state(f.terrain_state);
  each_event(c, event_of<"TerrainChange">());
  return true;
}
// Field.effectiveTerrain and isTerrain. Nothing in Gen 9 listens for
// TryTerrain, which would hide a terrain from a target.
inline Condition effective_terrain(Ctx& c, Subject) { return c.b.field.terrain; }
inline bool is_terrain(Ctx& c, Condition terrain, Subject target) { return effective_terrain(c, target) == terrain; }
// Field.addPseudoWeather.
inline Relay add_pseudo_weather(Ctx& c, Effect status, Ref source, SourceEffect source_effect) {
  Field& f = c.b.field;
  if (!source && c.event.target.is_pokemon()) source = c.event.target.pokemon;
  if (EffectState* state = pseudo_weather_state(c.b, status)) {
    if (!has(status, Callback::onFieldRestart)) return relay::no;
    return SV_SINGLE(c, "FieldRestart", status, state, FIELD, source, source_effect);
  }
  if (f.pseudo_weathers == f.pseudo_weather.size()) {
    // Those that were removed are taken out.
    int kept = 0;
    for (int i = 0; i < f.pseudo_weathers; i++) {
      if (f.pseudo_weather[size_t(i)].effect) f.pseudo_weather[size_t(kept++)] = f.pseudo_weather[size_t(i)];
    }
    if (c.event_depth != 0 || kept == f.pseudo_weathers) unported("more pseudo-weathers than there is room for");
    f.pseudo_weathers = uint8_t(kept);
  }
  PseudoWeather& pw = f.pseudo_weather[f.pseudo_weathers++];
  pw.effect = status;
  pw.state = init_effect_state(c.b, true);
  pw.state.source = source;
  pw.state.source_slot = source ? int8_t(source.side) : int8_t(-1);
  if (status.kind == EffectKind::Condition) pw.state.duration = data(status.condition()).duration;
  if (has(status, Callback::durationCallback)) {
    if (!source) unported("setting a field condition without a source");
    pw.state.duration = int16_t(duration_callback(c, status, on(source), source, source_effect.effect));
  }
  if (!SV_SINGLE(c, "FieldStart", status, &pw.state, FIELD, source, source_effect).truthy()) {
    for (int i = 0; i < f.pseudo_weathers; i++) {
      if (f.pseudo_weather[size_t(i)].effect == status) f.pseudo_weather[size_t(i)].effect = Effect{};
    }
    return relay::no;
  }
  SV_EVENT(c, "PseudoWeatherChange", on(source), source, status);
  return relay::yes;
}
// Field.removePseudoWeather.
inline bool remove_pseudo_weather(Ctx& c, Effect status) {
  Field& f = c.b.field;
  EffectState* state = pseudo_weather_state(c.b, status);
  if (!state) return false;
  SV_SINGLE(c, "FieldEnd", status, state, FIELD);
  for (int i = 0; i < f.pseudo_weathers; i++) {
    if (f.pseudo_weather[size_t(i)].effect == status) f.pseudo_weather[size_t(i)].effect = Effect{};
  }
  return true;
}

} // namespace sv
