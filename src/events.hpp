// Showdown's event system (battle.ts): gathering the handlers of an event,
// ranking and sorting them, and calling them. The order handlers are
// gathered in, the sort and its shuffle of ties are all part of what a
// battle's draws depend on, so each function here follows the one it ports.

#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "active_move.hpp"
#include "log.hpp"

namespace sv {

// Something was reached that has not been ported: a handler, or a branch
// that needs what the engine does not have. This is how a replay stops,
// naming what it needs; it is never counted as a match.
struct Unported {
  std::string what;
};
[[noreturn]] inline void unported(std::string what) { throw Unported{std::move(what)}; }

// What handlers return and events pass along (Showdown's relayVar).
struct Relay {
  enum class Kind : uint8_t {
    Undefined,
    Null,
    False,
    True,
    NotFail, // Showdown's NOT_FAIL, the empty string: falsy, and not a failure
    Number,
    Boosts,  // a SparseBoostsTable
    Effect,  // a status, a condition, an ability or an item
    Type,    // a type's name
    Types,   // a list of types
    Pokemon, // a target
    Move,    // a move's id (LockMove, OverrideAction)
  } kind = Kind::Undefined;
  Ref pokemon;
  // Sixteen bytes, so that it is passed and given back in registers: an
  // effect or a list of types in four of them, and a number or a table of
  // boosts (packed, see pack_boosts) in eight.
  union {
    sv::Effect effect_value = {};
    TypeList type_list;
  };
  union {
    double number = 0;
    uint64_t stages;
  };

  // A table of boosts in 63 bits: for each stat its place in the order they
  // were set (from 1; 0 if it is not there) in three bits, and its stage,
  // from -32 to 31, in six. (Belly Drum's twelve, doubled by Simple, is the
  // most a battle asks for.)
  static constexpr uint64_t pack_boosts(const SparseBoosts& b) {
    uint64_t bits = 0;
    for (uint8_t i = 0; i < b.n; i++) {
      const int stat = b.order[i];
      const int value = b.value[size_t(stat)];
      if (value < -32 || value > 31) unported("a boost of more than thirty-one stages");
      bits |= uint64_t(i + 1) << (3 * stat) | uint64_t(uint8_t(value) & 63) << (21 + 6 * stat);
    }
    return bits;
  }
  static constexpr SparseBoosts unpack_boosts(uint64_t bits) {
    SparseBoosts b;
    for (int stat = 0; stat < BOOST_STATS; stat++) {
      const int place = int(bits >> (3 * stat) & 7);
      if (!place) continue;
      const int value = int(bits >> (21 + 6 * stat) & 63);
      b.order[size_t(place - 1)] = uint8_t(stat);
      b.value[size_t(stat)] = int8_t(value >= 32 ? value - 64 : value);
      b.present |= uint8_t(1 << stat);
      if (place > b.n) b.n = uint8_t(place);
    }
    return b;
  }

  constexpr bool undefined() const { return kind == Kind::Undefined; }
  constexpr bool is_null() const { return kind == Kind::Null; }
  constexpr bool is_false() const { return kind == Kind::False; }
  constexpr bool is_true() const { return kind == Kind::True; }
  constexpr bool not_fail() const { return kind == Kind::NotFail; }
  constexpr bool is_number() const { return kind == Kind::Number; }
  constexpr SparseBoosts boosts() const { return kind == Kind::Boosts ? unpack_boosts(stages) : SparseBoosts{}; }
  constexpr sv::Effect effect() const { return kind == Kind::Effect ? effect_value : sv::Effect{}; }
  constexpr Type type() const { return kind == Kind::Type ? type_list.list[0] : Type::None; }
  constexpr TypeList types() const { return kind == Kind::Types ? type_list : TypeList{}; }
  constexpr sv::Move move() const { return kind == Kind::Move ? sv::Move(effect_value.id) : sv::Move::None; }
  constexpr bool truthy() const {
    switch (kind) {
    case Kind::Undefined:
    case Kind::Null:
    case Kind::False:
    case Kind::NotFail: return false;
    case Kind::Number: return number != 0;
    case Kind::Pokemon: return bool(pokemon);
    case Kind::True:
    case Kind::Boosts:
    case Kind::Effect:
    case Kind::Type:
    case Kind::Types:
    case Kind::Move: break;
    }
    return true;
  }
  // `x || x === 0`: what a hit step keeps a target for.
  constexpr bool truthy_or_zero() const { return truthy() || kind == Kind::Number; }
  constexpr bool operator==(const Relay& o) const {
    if (kind != o.kind) return false;
    switch (kind) {
    case Kind::Number: return number == o.number;
    case Kind::Boosts: return stages == o.stages;
    case Kind::Effect:
    case Kind::Move: return effect_value == o.effect_value;
    case Kind::Type:
    case Kind::Types: return type_list == o.type_list;
    case Kind::Pokemon: return pokemon == o.pokemon;
    default: break;
    }
    return true;
  }
};
static_assert(sizeof(Relay) == 16 && std::is_trivially_copyable_v<Relay>);
namespace relay {
constexpr Relay of(Relay::Kind kind) {
  Relay r;
  r.kind = kind;
  return r;
}
inline constexpr Relay undefined{};
inline constexpr Relay yes = of(Relay::Kind::True);
inline constexpr Relay no = of(Relay::Kind::False);
inline constexpr Relay null = of(Relay::Kind::Null);
inline constexpr Relay not_fail = of(Relay::Kind::NotFail);
constexpr Relay number(double v) {
  Relay r = of(Relay::Kind::Number);
  r.number = v;
  return r;
}
constexpr Relay boolean(bool v) { return v ? yes : no; }
constexpr Relay boosts(const SparseBoosts& b) {
  Relay r = of(Relay::Kind::Boosts);
  r.stages = Relay::pack_boosts(b);
  return r;
}
constexpr Relay effect(Effect e) {
  Relay r = of(Relay::Kind::Effect);
  r.effect_value = e;
  return r;
}
constexpr Relay type(Type t) {
  Relay r = of(Relay::Kind::Type);
  TypeList one;
  one.push(t);
  r.type_list = one;
  return r;
}
constexpr Relay types(const TypeList& t) {
  Relay r = of(Relay::Kind::Types);
  r.type_list = t;
  return r;
}
constexpr Relay pokemon(Ref p) {
  Relay r = of(Relay::Kind::Pokemon);
  r.pokemon = p;
  return r;
}
constexpr Relay move(Move m) {
  Relay r = of(Relay::Kind::Move);
  r.effect_value = sv::effect(m);
  return r;
}
} // namespace relay

// What an event is run on, and what holds a handler's effect.
struct Subject {
  HolderKind kind = HolderKind::None;
  Ref pokemon;      // kind Pokemon
  uint8_t side = 0; // kind Side
  constexpr bool operator==(const Subject&) const = default;
  constexpr bool is_pokemon() const { return kind == HolderKind::Pokemon; }
};
constexpr Subject on(Ref r) { return r ? Subject{HolderKind::Pokemon, r, r.side} : Subject{}; }
constexpr Subject on_side(int side) { return {HolderKind::Side, {}, uint8_t(side)}; }
inline constexpr Subject FIELD{HolderKind::Field, {}, 0};
inline constexpr Subject BATTLE{HolderKind::Battle, {}, 0};

// An event's source effect: an effect, and the move in use when it is one.
struct SourceEffect {
  Effect effect;
  ActiveMove* move = nullptr;
  // An object made up of an id and a status alone (Synchronize's
  // `{status, id: 'synchronize'}`): `effect` is the id's, and it has no type.
  Condition made_up_status = Condition::None;
  constexpr SourceEffect() = default;
  constexpr SourceEffect(Effect e) : effect(e) {}
  constexpr SourceEffect(Move m) : effect(sv::effect(m)) {}
  constexpr SourceEffect(Ability a) : effect(sv::effect(a)) {}
  constexpr SourceEffect(Item i) : effect(sv::effect(i)) {}
  constexpr SourceEffect(Condition c) : effect(sv::effect(c)) {}
  SourceEffect(ActiveMove& m) : effect(sv::effect(m.id)), move(&m) {}
  SourceEffect(ActiveMove* m) : effect(m ? sv::effect(m->id) : Effect{}), move(m) {}
  constexpr explicit operator bool() const { return bool(effect); }
};

// The engine's working state while it runs: Showdown's `this.effect`,
// `this.effectState`, `this.event`, `this.eventDepth`, and the move in use
// with its user and target (`activeMove`, `activePokemon`, `activeTarget`).
struct Ctx {
  Ctx(Battle& battle, Out& output) : b(battle), out(output) {}
  Battle& b;
  Out& out;
  Effect effect;
  EffectState* effect_state = nullptr;
  struct Event {
    std::string_view id;
    Subject target;
    Ref source;
    Effect effect;
    ActiveMove* move = nullptr; // the event's effect, when it is a move in use
    double modifier = 1;
    Condition made_up_status = Condition::None; // SourceEffect::made_up_status of the event's effect
  } event;
  int event_depth = 0;
  ActiveMove* active_move = nullptr;
  Ref active_pokemon, active_target;
  // What an event passes that a Relay does not carry. ModifySecondaries: the
  // list of secondaries, which a handler filters in place. Effectiveness: the
  // defending type asked about (the event's `type` argument).
  struct Secondaries {
    std::array<HitEffect, MAX_SECONDARIES> list{};
    int n = 0;
  };
  Secondaries* secondaries = nullptr;
  Type event_type = Type::None;
  // The moves in use while one action runs. Showdown's ActiveMove objects
  // outlive the call that made them (battle.activeMove still points at a
  // called move after the call returns), so they are kept here until the
  // action is over.
  union {
    std::array<ActiveMove, 24> move_pool; // each is written whole as it is taken
  };
  int moves_in_use = 0;
  ActiveMove& new_move(Move id) {
    if (moves_in_use == int(move_pool.size())) unported("more than 24 moves in use in one action");
    ActiveMove& m = move_pool[size_t(moves_in_use++)];
    m = get_active_move(id);
    return m;
  }
  // What is in play that could answer an event: kept in the battle.
  using Present = sv::Present;
};

// A handler: (relay, target, source, sourceEffect), with the handler's own
// effect and state in c.effect and c.effect_state, and the move in use (when
// the event's effect is one) in c.event.move.
using Fn = Relay (*)(Ctx&, Relay, Subject, Ref source, Effect source_effect);

inline constexpr Callback NO_CALLBACK = Callback(0xFF);

// The callback named "on" + prefix + event, if Gen 9 has that name. Looked
// up by the compiler: a name is never matched while a battle runs.
consteval Callback callback(std::string_view prefix, std::string_view event) {
  for (int i = 0; i < CALLBACKS; i++) {
    const std::string_view name = CALLBACK_NAMES[i];
    if (name.size() == 2 + prefix.size() + event.size() && name.starts_with("on") &&
        name.substr(2, prefix.size()) == prefix && name.substr(2 + prefix.size()) == event) {
      return Callback(i);
    }
  }
  return NO_CALLBACK;
}

namespace detail {
inline constexpr int MASK_WORDS = (CALLBACKS + 63) / 64;
using Mask = std::array<uint64_t, MASK_WORDS>;
// Where each callback's bit lies in a mask. The names one event is looked
// for under (onX, onAllyX, onFoeX, onAnyX, onSourceX) lie in one word, so
// that whether anything in play hears the event is one word tested; onStart
// lies with the SwitchIn names, for which it can stand in.
struct Slots {
  std::array<uint8_t, 256> of{};
};
constexpr std::string_view event_of_name(std::string_view name) {
  if (!name.starts_with("on")) return name;
  std::string_view rest = name.substr(2);
  for (const std::string_view prefix : {"Source", "Ally", "Foe", "Any"}) {
    if (rest.starts_with(prefix) && rest.size() > prefix.size() && rest[prefix.size()] >= 'A' && rest[prefix.size()] <= 'Z') {
      return rest.substr(prefix.size());
    }
  }
  return rest == "Start" ? std::string_view("SwitchIn") : rest;
}
constexpr Slots make_slots() {
  // Each callback's group: the first callback of the same event.
  std::array<std::string_view, CALLBACKS> event{};
  std::array<int, CALLBACKS> group{};
  for (int i = 0; i < CALLBACKS; i++) {
    event[size_t(i)] = event_of_name(CALLBACK_NAMES[i]);
    group[size_t(i)] = i;
    for (int k = 0; k < i; k++) {
      if (event[size_t(k)].size() == event[size_t(i)].size() && event[size_t(k)] == event[size_t(i)]) {
        group[size_t(i)] = k;
        break;
      }
    }
  }
  Slots slots;
  int next = 0;
  for (int i = 0; i < CALLBACKS; i++) {
    if (group[size_t(i)] != i) continue;
    int size = 0;
    for (int k = i; k < CALLBACKS; k++) size += group[size_t(k)] == i;
    if (next % 64 + size > 64) next += 64 - next % 64; // the group whole, in the next word
    for (int k = i; k < CALLBACKS; k++) {
      if (group[size_t(k)] == i) slots.of[size_t(k)] = uint8_t(next++);
    }
  }
  if (next > MASK_WORDS * 64) throw "the callbacks do not fit the masks' words by event";
  return slots;
}
inline constexpr Slots SLOTS = make_slots();
constexpr unsigned slot(Callback c) { return SLOTS.of[uint8_t(c)]; }
constexpr bool test(const Mask& m, Callback c) { return m[slot(c) >> 6] >> (slot(c) & 63) & 1; }
constexpr void set(Mask& m, Callback c) { m[slot(c) >> 6] |= uint64_t{1} << (slot(c) & 63); }
constexpr int below(const Mask& m, Callback c) {
  int n = 0;
  const unsigned word = slot(c) >> 6;
  for (unsigned w = 0; w < word; w++) n += std::popcount(m[w]);
  return n + std::popcount(m[word] & ((uint64_t{1} << (slot(c) & 63)) - 1));
}
} // namespace detail

// The names an event is looked for under.
struct EventNames {
  std::string_view id;
  Callback on, ally, foe, any, source, side, field;
  // What runEvent asks of the event's name, answered once.
  bool prefixed = true;       // looked for under the Ally, Foe, Any and Source names too
  bool left_to_right = false; // sorted by order and priority alone, with no shuffle
  bool weather = false;       // the Weather event itself
  bool residual = false, end = false, start = false, switch_in = false, take_item = false, update = false;
  bool set_ability = false, damaging_hit = false;
  // The names runEvent looks under, a bit each: if nothing in play has a
  // handler under any of them, nobody hears the event.
  detail::Mask heard{};
  // The same names by where an event of a Pokémon out looks under them
  // (findEventHandlers): on that Pokémon, on the one across, on the source,
  // on its side, on the other side, on the field and the format.
  detail::Mask heard_own{}, heard_foe{}, heard_source{}, heard_side{}, heard_foe_side{}, heard_field{};
  // All of them lie in one word of a mask: which, and the bits there.
  uint8_t word = 0;
  uint64_t heard_bits = 0, own_bits = 0, foe_bits = 0, source_bits = 0, side_bits = 0, foe_side_bits = 0, field_bits = 0;
};
consteval EventNames event(std::string_view id) {
  EventNames e{id, callback("", id), callback("Ally", id), callback("Foe", id), callback("Any", id),
               callback("Source", id), callback("Side", id), callback("Field", id)};
  e.prefixed = id != "BeforeTurn" && id != "Update" && id != "Weather" && id != "WeatherChange" && id != "TerrainChange";
  e.left_to_right = id == "Invulnerability" || id == "TryHit" || id == "DamagingHit" || id == "EntryHazard";
  e.weather = id == "Weather";
  e.residual = id == "Residual", e.end = id == "End", e.start = id == "Start", e.switch_in = id == "SwitchIn";
  e.take_item = id == "TakeItem", e.update = id == "Update", e.set_ability = id == "SetAbility";
  e.damaging_hit = id == "DamagingHit";
  for (const Callback name : {e.on, e.ally, e.foe, e.any, e.source}) {
    if (name != NO_CALLBACK && (name == e.on || e.prefixed)) detail::set(e.heard, name);
  }
  // An ability's or an item's onStart can stand in for onSwitchIn.
  if (e.switch_in && callback("", "Start") != NO_CALLBACK) detail::set(e.heard, callback("", "Start"));
  const auto names = [&](detail::Mask& mask, std::initializer_list<Callback> list) {
    for (const Callback name : list) {
      if (name != NO_CALLBACK && (name == e.on || e.prefixed)) detail::set(mask, name);
    }
  };
  names(e.heard_own, {e.on, e.ally, e.any});
  if (e.switch_in && callback("", "Start") != NO_CALLBACK) detail::set(e.heard_own, callback("", "Start"));
  names(e.heard_foe, {e.foe, e.any});
  names(e.heard_source, {e.source});
  names(e.heard_side, {e.on, e.any});
  names(e.heard_foe_side, {e.foe, e.any});
  names(e.heard_field, {e.on});
  for (int w = 0; w < detail::MASK_WORDS; w++) {
    if (e.heard[size_t(w)]) e.word = uint8_t(w);
  }
  for (int w = 0; w < detail::MASK_WORDS; w++) {
    if (w != e.word && e.heard[size_t(w)]) throw "an event's names lie in more than one word of the masks";
  }
  e.heard_bits = e.heard[e.word], e.own_bits = e.heard_own[e.word], e.foe_bits = e.heard_foe[e.word];
  e.source_bits = e.heard_source[e.word], e.side_bits = e.heard_side[e.word], e.foe_side_bits = e.heard_foe_side[e.word];
  e.field_bits = e.heard_field[e.word];
  return e;
}

namespace detail {
// Every effect's rows of the handler table, found without hashing: for each
// effect a bit for each callback that has a row, and where its rows begin.
struct Index {
  static constexpr int SIZES[] = {MOVES, ABILITYS, ITEMS, CONDITIONS, RULES};
  static constexpr int BASE[] = {0, MOVES, MOVES + ABILITYS, MOVES + ABILITYS + ITEMS, MOVES + ABILITYS + ITEMS + CONDITIONS};
  static constexpr int EFFECTS = MOVES + ABILITYS + ITEMS + CONDITIONS + RULES;
  static constexpr int index(Effect e) { return BASE[uint8_t(e.kind)] + e.id; }
};
struct Of {
  Mask mask{};    // the callbacks that have a row
  Mask handled{}; // of those, the ones Showdown has a handler for
  uint16_t first = 0;
};
inline constexpr int ROWS = int(std::size(HANDLERS));
struct Table {
  std::array<Of, Index::EFFECTS> of{};
  std::array<uint16_t, ROWS> row{}; // an entry's row of HANDLERS
};
constexpr Table make_table() {
  Table out;
  for (const Handler& h : HANDLERS) {
    Of& o = out.of[size_t(Index::index({h.kind, h.id}))];
    set(o.mask, h.callback);
    if (h.handled) set(o.handled, h.callback);
  }
  int next = 0;
  for (Of& o : out.of) {
    o.first = uint16_t(next);
    for (const uint64_t word : o.mask) next += std::popcount(word);
  }
  for (int i = 0; i < ROWS; i++) {
    const Handler& h = HANDLERS[i];
    const Of& o = out.of[size_t(Index::index({h.kind, h.id}))];
    out.row[size_t(o.first + below(o.mask, h.callback))] = uint16_t(i);
  }
  return out;
}
inline constexpr Table TABLE = make_table();
// The entry of an effect's row under a callback's name, or -1.
constexpr int entry(Effect e, Callback c) {
  if (!e || c == NO_CALLBACK) return -1;
  const Of& o = TABLE.of[size_t(Index::index(e))];
  if (!test(o.mask, c)) return -1;
  return o.first + below(o.mask, c);
}
// The ports of the handlers, by entry: written here as each is defined
// (SV_HANDLER, callbacks/).
inline std::array<Fn, ROWS> FN{};
// How often each was called, for the tests' coverage (replay --coverage).
inline std::array<uint32_t, ROWS> CALLS{};
} // namespace detail

// Whether Showdown has a handler of the effect under the name.
constexpr bool has(Effect e, Callback c) {
  return e && c != NO_CALLBACK && detail::test(detail::TABLE.of[size_t(detail::Index::index(e))].handled, c);
}
// The ranks an effect gives under a name, whether or not it has a handler there.
constexpr const Handler* ranks(Effect e, Callback c) {
  const int at = detail::entry(e, c);
  return at < 0 ? nullptr : &HANDLERS[detail::TABLE.row[size_t(at)]];
}

// Registers the port of a handler. The effect must have that handler in
// Showdown: a name that is not in the handler table does not compile.
struct Registrar {
  Registrar(int entry, Fn fn) { detail::FN[size_t(entry)] = fn; }
};
consteval int handler_entry(Effect e, Callback c) {
  const int at = detail::entry(e, c);
  if (at < 0 || !has(e, c)) throw "Showdown has no such handler";
  return at;
}
#define SV_HANDLER(Kind, Ident, name)                                                                                \
  inline Relay h_##Kind##_##Ident##_##name(Ctx& c, Relay value, Subject t, Ref source, Effect source_effect);        \
  inline const Registrar r_##Kind##_##Ident##_##name{handler_entry(effect(Kind::Ident), Callback::name),             \
                                                     &h_##Kind##_##Ident##_##name};                                  \
  inline Relay h_##Kind##_##Ident##_##name([[maybe_unused]] Ctx& c, [[maybe_unused]] Relay value,                    \
                                           [[maybe_unused]] Subject t, [[maybe_unused]] Ref source,                  \
                                           [[maybe_unused]] Effect source_effect)
// A handler that is another's, as Showdown has two names for one function.
#define SV_SAME_HANDLER(Kind, Ident, name, OtherKind, OtherIdent, other_name)                                        \
  inline const Registrar r_##Kind##_##Ident##_##name{handler_entry(effect(Kind::Ident), Callback::name),             \
                                                     &h_##OtherKind##_##OtherIdent##_##other_name};

// A handler found for a name: which of the effect's handlers answers.
struct Found {
  Effect effect;
  Callback actual = NO_CALLBACK; // the handler that runs; NO_CALLBACK: none
  constexpr explicit operator bool() const { return actual != NO_CALLBACK; }
};

inline constexpr Callback ON_SWITCH_IN = callback("", "SwitchIn");
inline constexpr Callback ON_ANY_SWITCH_IN = callback("Any", "SwitchIn");
inline constexpr Callback ON_START = callback("", "Start");

// Battle.getCallback (battle.ts:1025). For a Pokémon's `onSwitchIn` an
// ability's or an item's `onStart` stands in.
constexpr Found get_callback(bool on_pokemon, Effect e, Callback name) {
  Found found{e, has(e, name) ? name : NO_CALLBACK};
  if (on_pokemon && name == ON_SWITCH_IN && (e.kind == EffectKind::Ability || e.kind == EffectKind::Item)) {
    if (!found && !has(e, ON_ANY_SWITCH_IN) && has(e, ON_START)) found.actual = ON_START;
  }
  return found;
}

inline std::string describe(Effect e, Callback name) {
  static constexpr const char* KIND[] = {"move", "ability", "item", "condition", "rule"};
  return std::string(KIND[uint8_t(e.kind)]) + " " + std::string(id_of(e)) + " " + std::string(CALLBACK_NAMES[uint8_t(name)]);
}

// Calls a found handler.
inline Relay call(Ctx& c, Found f, Relay value, Subject t, Ref source, Effect source_effect) {
  const int at = detail::entry(f.effect, f.actual);
  if (at < 0 || !detail::FN[size_t(at)]) unported(describe(f.effect, f.actual));
  detail::CALLS[size_t(at)]++;
  return detail::FN[size_t(at)](c, value, t, source, source_effect);
}
// Whether a handler has been ported.
inline bool ported(Effect e, Callback name) {
  const int at = detail::entry(e, name);
  return at >= 0 && detail::FN[size_t(at)];
}

// Showdown's effectType, as far as events tell them apart.
enum class EffectType : uint8_t { Move, Ability, Item, Condition, Status, Weather, Terrain, Rule, Pokemon };
[[gnu::always_inline]] constexpr EffectType type_of(Effect e) {
  switch (e.kind) {
  case EffectKind::Move: return EffectType::Move;
  case EffectKind::Ability: return EffectType::Ability;
  case EffectKind::Item: return EffectType::Item;
  case EffectKind::Rule: return EffectType::Rule;
  case EffectKind::Condition: break;
  }
  // A species answers through the condition of its id.
  if (e.is(Condition::Arceus) || e.is(Condition::Silvally)) return EffectType::Pokemon;
  switch (CONDITION_DATA[e.id].kind) {
  case ConditionKind::Status: return EffectType::Status;
  case ConditionKind::Weather: return EffectType::Weather;
  case ConditionKind::Terrain: return EffectType::Terrain;
  case ConditionKind::Condition: break;
  }
  return EffectType::Condition;
}

// Engine functions the event system calls (pokemon.hpp, field.hpp).
inline bool ignoring_ability(Ctx& c, Ref r);
inline bool ignoring_item(Ctx& c, Ref r, bool is_fling = false);
inline bool suppressing_ability(Ctx& c, Ref target);
inline bool suppressing_weather(Ctx& c);
inline bool resolve_faints(Ctx& c);
inline EffectState* volatile_state(Battle& b, Ref r, Condition id);
inline bool remove_volatile(Ctx& c, Ref r, Condition id);
inline bool clear_status(Ctx& c, Ref r);
inline bool remove_side_condition(Ctx& c, int side, Condition id);
inline bool remove_slot_condition(Ctx& c, int side, Condition id);
inline bool remove_pseudo_weather(Ctx& c, Effect id);
inline bool clear_weather(Ctx& c);
inline bool clear_terrain(Ctx& c);
inline double get_stat(Ctx& c, Ref r, Stat stat, bool unboosted = false, bool unmodified = false);
inline EffectState* side_condition_state(Battle& b, int side, Condition id);
inline EffectState* slot_condition_state(Battle& b, int side, Condition id);
inline EffectState* pseudo_weather_state(Battle& b, Effect id);

// Battle.initEffectState (battle.ts): a new state, which has an effect order
// when it is the state of something with an id that is in play.
inline EffectState init_effect_state(Battle& b, bool has_id, HolderKind target = HolderKind::None, Ref pokemon = {},
                                     int side = 0) {
  EffectState state;
  state.stamp = ++b.stamps;
  state.target = target;
  state.target_pokemon = pokemon;
  state.target_side = uint8_t(side);
  const bool ordered = has_id && target != HolderKind::None && (target != HolderKind::Pokemon || b.at(pokemon).is_active);
  state.effect_order = ordered ? b.effect_order++ : 0;
  return state;
}
// Battle.clearEffectState: everything goes but the target, and it is still
// the same object.
inline void clear_effect_state(EffectState& state) {
  EffectState cleared;
  cleared.stamp = state.stamp;
  cleared.target = state.target, cleared.target_pokemon = state.target_pokemon, cleared.target_side = state.target_side;
  state = cleared;
}

// Where a gathered handler's state lives, to tell later whether it is still
// the state of that effect, and to end the effect when its duration runs out.
enum class Where : uint8_t { None, Status, Volatile, Ability, Item, Species, SlotCondition, SideCondition, PseudoWeather, Weather, Terrain, Format };

// A gathered handler (Showdown's EventListener).
struct Listener {
  Found callback;
  EffectState* state = nullptr;
  uint32_t stamp = 0;
  int16_t duration = 0; // the state's, when it was gathered
  Subject holder;
  Where where = Where::None;
  Ref owner;       // the Pokémon whose status, volatile, ability or item it is
  uint8_t side = 0; // of a side or slot condition
  bool ends = false; // Showdown's `end`: the effect can be ended when its duration runs out
  Callback name = NO_CALLBACK; // the name it was looked for under, which its ranks are those of
  // The ranks (resolve_priority), given only where there are handlers to put
  // in order: one alone is not ranked.
  double order = 0; // 0 sorts last
  double priority = 0;
  double speed = 0;
  double sub_order = 0;
  uint32_t effect_order = 0;
};
// The handlers gathered for one event. Most events gather none, so the 48
// places are left as they are until one is written.
struct Listeners {
  union {
    std::array<Listener, 48> list;
  };
  int n = 0;
  Listeners() {}
  Listener& push(const Listener& l) {
    if (n == int(list.size())) unported("more than 48 handlers of one event");
    return *std::construct_at(&list[size_t(n++)], l);
  }
};

// Battle.comparePriority (battle.ts:409): less than 0 when a goes first.
template <typename A, typename B> constexpr double compare_priority(const A& a, const B& b) {
  const double order = double(a.order ? a.order : 4294967296.0) - double(b.order ? b.order : 4294967296.0);
  if (order != 0) return order;
  if (b.priority != a.priority) return double(b.priority) - double(a.priority);
  if (b.speed != a.speed) return b.speed - a.speed;
  if constexpr (requires { a.sub_order; }) {
    if (a.sub_order != b.sub_order) return double(a.sub_order) - double(b.sub_order);
    if (a.effect_order != b.effect_order) return double(a.effect_order) - double(b.effect_order);
  }
  return 0;
}

// Battle.speedSort (battle.ts:434): a selection sort that shuffles each run
// of ties with the battle's PRNG.
template <typename T, typename Compare> void speed_sort(Ctx& c, std::span<T> list, Compare compare) {
  if (list.size() < 2) return;
  if (list.size() == 2) {
    // Two, as the two Pokémon out are at every Update: what the loop below
    // comes to, without the loop. A tie is one draw between the two places.
    //
    // Which of two Pokémon is the faster is as good as a coin's toss to the
    // processor: they change places, or do not, without a branch.
    const double delta = compare(list[0], list[1]);
    bool swap = delta > 0;
    if (delta == 0) [[unlikely]] swap = random(c.b, c.out, 0, 2) != 0;
    if constexpr (sizeof(T) <= 8) {
      const T first = list[0], second = list[1];
      list[0] = swap ? second : first;
      list[1] = swap ? first : second;
    } else if (swap) {
      std::swap(list[0], list[1]);
    }
    return;
  }
  size_t sorted = 0;
  std::array<size_t, 64> next;
  while (sorted + 1 < list.size()) {
    size_t ties = 1;
    next[0] = sorted;
    for (size_t i = sorted + 1; i < list.size(); i++) {
      const double delta = compare(list[next[0]], list[i]);
      if (delta < 0) continue;
      if (delta > 0) ties = 0;
      next[ties++] = i;
    }
    for (size_t i = 0; i < ties; i++) {
      if (next[i] != sorted + i) std::swap(list[sorted + i], list[next[i]]);
    }
    // PRNG.shuffle(list, sorted, sorted + ties).
    for (size_t start = sorted, end = sorted + ties; ties > 1 && start + 1 < end; start++) {
      const size_t at = random(c.b, c.out, uint32_t(start), uint32_t(end));
      if (at != start) std::swap(list[start], list[at]);
    }
    sorted += ties;
  }
}
inline void speed_sort(Ctx& c, Listeners& l) {
  speed_sort(c, std::span<Listener>(l.list.data(), size_t(l.n)),
             [](const Listener& a, const Listener& b) { return compare_priority(a, b); });
}

// Which callback names end in SwitchIn or in RedirectTarget.
struct NameFlags {
  std::array<bool, CALLBACKS> switch_in{}, redirect{};
};
inline constexpr NameFlags NAME_FLAGS = [] {
  NameFlags f;
  for (int i = 0; i < CALLBACKS; i++) {
    f.switch_in[size_t(i)] = CALLBACK_NAMES[i].ends_with("SwitchIn");
    f.redirect[size_t(i)] = CALLBACK_NAMES[i].ends_with("RedirectTarget");
  }
  return f;
}();
inline constexpr Callback ON_ALLY_TRY_HIT_SIDE = callback("Ally", "TryHitSide");

// Battle.resolvePriority (battle.ts:957): a handler's ranks. The ranks are
// the effect's under the name the handler was looked for, whichever of its
// handlers answers.
inline void resolve_priority(Ctx& c, Listener& l, Callback name) {
  const Effect e = l.callback.effect;
  if (const Handler* row = ranks(e, name)) {
    l.order = row->order;
    l.priority = row->priority;
    l.sub_order = row->sub_order;
  }
  if (!l.sub_order) {
    switch (type_of(e)) {
    case EffectType::Condition:
      l.sub_order = 2;
      if (l.state && l.state->target == HolderKind::Side) l.sub_order = l.state->is_slot_condition ? 3 : 4;
      else if (l.state && l.state->target == HolderKind::Field) l.sub_order = 5;
      break;
    case EffectType::Weather:
    case EffectType::Rule: l.sub_order = 5; break;
    case EffectType::Ability:
      l.sub_order = 7;
      if (e.is(Ability::PoisonTouch) || e.is(Ability::PerishBody)) l.sub_order = 6;
      else if (e.is(Ability::Stall)) l.sub_order = 9;
      break;
    case EffectType::Item: l.sub_order = 8; break;
    case EffectType::Move:
    case EffectType::Status:
    case EffectType::Terrain:
    case EffectType::Pokemon: break;
    }
  }
  const bool switch_in = NAME_FLAGS.switch_in[uint8_t(name)];
  if ((switch_in || NAME_FLAGS.redirect[uint8_t(name)]) && l.state) l.effect_order = l.state->effect_order;
  if (l.holder.kind == HolderKind::Pokemon) {
    const Pokemon& p = c.b.at(l.holder.pokemon);
    l.speed = p.speed;
    if (e.is(Ability::MagicBounce) && name == ON_ALLY_TRY_HIT_SIDE) l.speed = get_stat(c, l.holder.pokemon, Stat::Spe, true, true);
    if (switch_in) {
      // Speeds were settled before the handlers: a Pokémon's place in that
      // order lowers its handlers' speed by a fraction.
      int place = -1;
      for (int i = 0; i < c.b.speed_orders; i++) {
        if (c.b.speed_order[size_t(i)] == l.holder.pokemon.side) place = i;
      }
      l.speed -= double(place) / 2;
    }
  }
}
inline Listener& gather(Listeners& out, Found f, EffectState* state, Subject holder, Callback name) {
  return out.push({.callback = f, .state = state, .stamp = state ? state->stamp : 0,
                   .duration = state ? state->duration : int16_t(0), .holder = holder, .name = name});
}
// The ranks of all that was gathered, before it is put in order. Showdown
// ranks each handler as it finds it; nothing is changed between the finding
// and the sorting, and what one handler alone would be ranked is never read.
inline void resolve_priorities(Ctx& c, Listeners& l) {
  for (int i = 0; i < l.n; i++) resolve_priority(c, l.list[size_t(i)], l.list[size_t(i)].name);
}

// The condition through which a species answers events (Arceus's onType).
constexpr Condition species_condition(Species base_species) {
  return data(base_species).base_species == Species::Arceus ? Condition::Arceus : Condition::None;
}

#ifdef SV_CHECK_MASKS
inline constexpr bool CHECK_MASKS = true;
#else
inline constexpr bool CHECK_MASKS = false;
#endif
// What is in play that could answer an event (Present), made anew if
// anything it was made from has changed. Nothing comes into play without
// changing the key, which is one number. A new state raises `stamps`
// (init_effect_state), and a Pokémon sent out, a weather and a terrain are
// each given one; so does a volatile, a side condition and a slot condition
// (push_volatile, push_condition), a base species changed, a weather or
// terrain put back when the one that replaced it would not start. An
// ability, an item or a status is written in some two dozen places, by the
// engine and by handlers that go around setItem as Showdown's do, and each
// says so (`held_written`). What has gone out of play may still be counted,
// which costs a look and nothing else.
//
// That each of those places does say so is held to with SV_CHECK_MASKS: the
// key keeps the four fields of each Pokémon out (they lie together, and are
// read as one word), and a word that has changed under a key that has not is
// a place that did not.
static_assert(std::is_standard_layout_v<Pokemon> && sizeof(Ability) == 2 && sizeof(Item) == 2 && sizeof(Condition) == 2 &&
              offsetof(Pokemon, item) == offsetof(Pokemon, ability) + 2 && offsetof(Pokemon, last_item) == offsetof(Pokemon, ability) + 4 &&
              offsetof(Pokemon, status) == offsetof(Pokemon, ability) + 6);
inline uint64_t held_word(const Battle& b, uint32_t at) {
  uint64_t word;
  std::memcpy(&word, reinterpret_cast<const char*>(&b) + at, sizeof word);
  // The last item is no part of what is in play.
  Item none = Item::None;
  std::memcpy(reinterpret_cast<char*>(&word) + 4, &none, sizeof none);
  return word;
}
inline uint32_t place_in(const Battle& b, const void* at) {
  return uint32_t(static_cast<const char*>(at) - reinterpret_cast<const char*>(&b));
}
inline bool present_is_current(const Battle& b) {
  const Present::Key& key = b.present.key;
  if (key.stamps != b.stamps) return false;
  if (CHECK_MASKS && (key.held[0] != held_word(b, key.held_at[0]) || key.held[1] != held_word(b, key.held_at[1]))) {
    std::fputs("an ability, an item or a status was written, and the masks were not told\n", stderr);
    std::abort();
  }
  return true;
}
inline bool present_is_current(const Ctx& c) { return present_is_current(c.b); }
// The ability, the item or the status of a Pokémon has been written: the
// masks are to be made anew.
inline void held_written(Ctx& c) { c.b.present.key.stamps = Present::Key::NEVER; }
// The masks of what is in play now.
inline void make_present(const Battle& b, Present& known) {
  const auto add = [](Present::Mask& mask, Effect e) {
    if (!e) return;
    const detail::Mask& handled = detail::TABLE.of[size_t(detail::Index::index(e))].handled;
    for (size_t w = 0; w < mask.size(); w++) mask[w] |= handled[w];
  };
  known.key.stamps = b.stamps;
  for (int s = 0; s < 2; s++) {
    const Side& side = b.sides[size_t(s)];
    known.key.active[size_t(s)] = side.active;
    // A side with no Pokémon out: the word is held against itself.
    known.key.held[size_t(s)] = 0, known.key.held_at[size_t(s)] = place_in(b, &b.present.key.held[size_t(s)]);
    Present::Mask& own = known.side[size_t(s)];
    own = {};
    for (int i = 0; i < side.n_side_conditions; i++) add(own, effect(side.side_conditions[size_t(i)].id));
    Present::Mask& mask = known.pokemon[size_t(s)];
    mask = {};
    if (side.active == 0xFF) continue;
    const Pokemon& p = side.pokemon[side.active];
    known.key.held_at[size_t(s)] = place_in(b, &p.ability);
    known.key.held[size_t(s)] = held_word(b, known.key.held_at[size_t(s)]);
    add(mask, effect(p.status));
    for (int i = 0; i < p.n_volatiles; i++) add(mask, effect(p.volatiles[size_t(i)].id));
    add(mask, effect(p.ability));
    add(mask, effect(p.item));
    add(mask, effect(species_condition(p.base_species)));
    for (int i = 0; i < side.n_slot_conditions; i++) add(mask, effect(side.slot_conditions[size_t(i)].id));
  }
  known.field = {};
  const Field& field = b.field;
  for (int i = 0; i < field.pseudo_weathers; i++) add(known.field, field.pseudo_weather[size_t(i)].effect);
  add(known.field, effect(field.weather));
  add(known.field, effect(field.terrain));
  known.format = {};
  add(known.format, effect(b.format_data().format));
  for (size_t w = 0; w < known.any.size(); w++) {
    known.any[w] = known.pokemon[0][w] | known.pokemon[1][w] | known.side[0][w] | known.side[1][w] | known.field[w] | known.format[w];
  }
}
[[gnu::noinline]] inline void remake_present(Ctx& c) { make_present(c.b, c.b.present); }
// With SV_CHECK_MASKS: what is kept must have every bit that masks made now
// would have, or the key let something into play unseen.
[[gnu::noinline]] inline void check_present(const Ctx& c) {
  Present now;
  make_present(c.b, now);
  const auto within = [](const Present::Mask& a, const Present::Mask& b) {
    for (size_t w = 0; w < a.size(); w++) {
      if (a[w] & ~b[w]) return false;
    }
    return true;
  };
  const Present& kept = c.b.present;
  if (now.key.active != kept.key.active || !within(now.pokemon[0], kept.pokemon[0]) || !within(now.pokemon[1], kept.pokemon[1]) || !within(now.side[0], kept.side[0]) ||
      !within(now.side[1], kept.side[1]) || !within(now.field, kept.field) || !within(now.format, kept.format) || !within(now.any, kept.any)) {
    std::fputs("something came into play that the masks' key did not see\n", stderr);
    std::abort();
  }
}
inline const Present& present(Ctx& c) {
  if (!present_is_current(c)) [[unlikely]] remake_present(c);
  else if (CHECK_MASKS) check_present(c);
  return c.b.present;
}
// An effect has just come into play, and what was known was current until
// it did (`was_current`, asked before it was added): the masks are brought
// up to date where they are, in place of being made anew at the next event.
// `mask` is the part it is heard on: a Pokémon's, a side's or the field's.
inline void came_into_play(Ctx& c, bool was_current, Effect e, Present::Mask& mask) {
  if (!was_current) return;
  const detail::Mask& handled = detail::TABLE.of[size_t(detail::Index::index(e))].handled;
  for (size_t w = 0; w < mask.size(); w++) mask[w] |= handled[w], c.b.present.any[w] |= handled[w];
  c.b.present.key.stamps = c.b.stamps;
}
// What is known lies in the battle, and a battle copied takes it along: a
// search may put another battle in the place of the one a context plays, and
// nothing need be forgotten. Whoever writes into a battle by hand, between
// two calls of the engine, what brings a handler into play (a volatile, a
// condition of a side or of the field) has the masks made anew with this.
inline void forget_present(Battle& b) { b.present.key.stamps = Present::Key::NEVER; }
inline void forget_present(Ctx& c) { forget_present(c.b); }
// Whether nothing in play has a handler under any name runEvent would look
// under for this event. It is only known when the Pokémon the event is of
// and the one it is from are ones out, which `known` was made from.
//
// Asked in two steps. The first (`nobody_hears`) is one test of all that is
// in play against all the event's names, and ends nine events in ten. For
// what is left, the second (`heard_where`) asks of an event of a Pokémon out
// whether the handler is where the event looks under that name: paralysis
// has an onModifySpe, and the speed of the Pokémon across from the paralysed
// one does not ask it. The handlers are then gathered only where it says.
inline bool nobody_hears(const Present& known, Subject t, const EventNames& e, Ref source) {
  if (t.kind == HolderKind::Pokemon && known.key.active[t.pokemon.side] != t.pokemon.index) return false;
  if (source && known.key.active[source.side] != source.index) return false;
  return !(known.any[e.word] & e.heard_bits);
}
// Where: a bit for each place the event looks. All of them when it is not
// known (an event of a side, or of a Pokémon that is not out).
enum : uint8_t { HEARD_OWN = 1, HEARD_FOE = 2, HEARD_SOURCE = 4, HEARD_SIDE = 8, HEARD_FOE_SIDE = 16, HEARD_FIELD = 32, HEARD_ANYWHERE = 63 };
inline uint8_t heard_where(const Present& known, Subject t, const EventNames& e, Ref source) {
  if (t.kind != HolderKind::Pokemon || known.key.active[t.pokemon.side] != t.pokemon.index) return HEARD_ANYWHERE;
  if (source && known.key.active[source.side] != source.index) return HEARD_ANYWHERE;
  const Ref target = t.pokemon;
  const Present::Mask& own = known.pokemon[target.side];
  const Present::Mask& foe = known.pokemon[target.side ^ 1];
  const Present::Mask& side = known.side[target.side];
  const Present::Mask& foe_side = known.side[target.side ^ 1];
  const size_t w = e.word;
  const uint64_t on_own = own[w] & e.own_bits, on_foe = foe[w] & e.foe_bits, on_side = side[w] & e.side_bits;
  const uint64_t on_foe_side = foe_side[w] & e.foe_side_bits, on_field = (known.field[w] | known.format[w]) & e.field_bits;
  const uint64_t on_source = source ? known.pokemon[source.side][w] & e.source_bits : 0;
  return uint8_t((on_own ? HEARD_OWN : 0) | (on_foe ? HEARD_FOE : 0) | (on_source ? HEARD_SOURCE : 0) | (on_side ? HEARD_SIDE : 0) |
                 (on_foe_side ? HEARD_FOE_SIDE : 0) | (on_field ? HEARD_FIELD : 0));
}
// Whether run_event would end on its test of the masks, with nothing to call:
// what it would then give back is what it was given (`unheard`), and a
// caller that knows so can spare itself making what it would have passed.
inline bool event_unheard(Ctx& c, const EventNames& e, Subject t, Ref source = {}) {
  return !CHECK_MASKS && nobody_hears(present(c), t, e, source);
}
// Whether a gathering that `known` says finds nothing is to be left out. With
// SV_CHECK_MASKS it is made all the same, and must find nothing.
inline void check_nothing_gathered(bool expected_nothing, int before, const Listeners& out) {
  if (CHECK_MASKS && expected_nothing && out.n != before) {
    std::fputs("a handler was gathered where the masks say there is none\n", stderr);
    std::abort();
  }
}

// Battle.findPokemonEventHandlers (battle.ts:1111): the status, the
// volatiles in the order they were added, the ability, the item, the
// species, the slot conditions.
// With `by_duration` (fieldEvent's Residual) an effect that has a duration is
// gathered whether or not it has the handler.
// `known`, when given, is what `present` says is in play now.
inline void find_pokemon_event_handlers(Ctx& c, Ref r, Callback name, Listeners& out, bool by_duration = false,
                                        const Present* known = nullptr) {
  if (name == NO_CALLBACK && !by_duration) return;
  // An ability's or an item's onStart can stand in for onSwitchIn.
  const bool nothing = known && !by_duration && known->key.active[r.side] == r.index &&
                       !detail::test(known->pokemon[r.side], name) &&
                       !(name == ON_SWITCH_IN && detail::test(known->pokemon[r.side], ON_START));
  if (nothing && !CHECK_MASKS) return;
  const int before = out.n;
  Pokemon& p = c.b.at(r);
  const Subject holder = on(r);
  const auto add = [&] [[gnu::always_inline]] (Effect e, EffectState* state, Where where) -> Listener* {
    if (!e) return nullptr; // none, or a volatile that was removed
    const Found f = name == NO_CALLBACK ? Found{e} : get_callback(true, e, name);
    if (!f && !(by_duration && state->duration)) return nullptr;
    Listener& l = gather(out, {e, f.actual}, state, holder, name);
    l.ends = true, l.where = where, l.owner = r;
    return &l;
  };
  add(effect(p.status), &p.status_state, Where::Status);
  for (int i = 0; i < p.n_volatiles; i++) add(effect(p.volatiles[size_t(i)].id), &p.volatiles[size_t(i)].state, Where::Volatile);
  add(effect(p.ability), &p.ability_state, Where::Ability);
  add(effect(p.item), &p.item_state, Where::Item);
  if (const Condition species = species_condition(p.base_species); species != Condition::None) {
    // A species' handlers have no duration to gather them by.
    if (name != NO_CALLBACK && has(effect(species), name)) {
      Listener& l = gather(out, {effect(species), name}, &p.species_state, holder, name);
      l.where = Where::Species, l.owner = r;
    }
  }
  // The conditions of the Pokémon's slot, held by the Pokémon.
  Side& side = c.b.sides[r.side];
  for (int i = 0; p.position == 0 && i < side.n_slot_conditions; i++) {
    SideCondition& sc = side.slot_conditions[size_t(i)];
    if (Listener* l = add(effect(sc.id), &sc.state, Where::SlotCondition)) l->side = r.side;
  }
  check_nothing_gathered(nothing, before, out);
}

// Battle.findSideEventHandlers (battle.ts:1230): the side's conditions, in
// the order they were added.
inline void find_side_event_handlers(Ctx& c, int side, Callback name, Listeners& out, bool by_duration = false,
                                     Subject custom_holder = {}, const Present* known = nullptr) {
  if (name == NO_CALLBACK && !by_duration) return;
  const bool nothing = known && !by_duration && !detail::test(known->side[size_t(side)], name);
  if (nothing && !CHECK_MASKS) return;
  const int before = out.n;
  const bool own = custom_holder.kind == HolderKind::None;
  const Subject holder = own ? on_side(side) : custom_holder;
  Side& s = c.b.sides[size_t(side)];
  for (int i = 0; i < s.n_side_conditions; i++) {
    SideCondition& sc = s.side_conditions[size_t(i)];
    if (sc.id == Condition::None) continue; // removed
    const Found f = name == NO_CALLBACK ? Found{effect(sc.id)} : get_callback(false, effect(sc.id), name);
    if (!f && !(by_duration && sc.state.duration)) continue;
    Listener& l = gather(out, {effect(sc.id), f.actual}, &sc.state, holder, name);
    l.ends = own, l.where = Where::SideCondition, l.side = uint8_t(side);
  }
  check_nothing_gathered(nothing, before, out);
}

// Battle.findFieldEventHandlers (battle.ts:1195): the pseudo-weathers, the
// weather, the terrain.
inline void find_field_event_handlers(Ctx& c, Callback name, Listeners& out, bool by_duration = false, Subject custom_holder = {},
                                      const Present* known = nullptr) {
  if (name == NO_CALLBACK && !by_duration) return;
  const bool nothing = known && !by_duration && !detail::test(known->field, name);
  if (nothing && !CHECK_MASKS) return;
  const int before = out.n;
  const bool own = custom_holder.kind == HolderKind::None;
  const Subject holder = own ? FIELD : custom_holder;
  const auto add = [&] [[gnu::always_inline]] (Effect e, EffectState* state, Where where) {
    if (!e) return;
    const Found f = name == NO_CALLBACK ? Found{e} : get_callback(false, e, name);
    if (!f && !(by_duration && state->duration)) return;
    Listener& l = gather(out, {e, f.actual}, state, holder, name);
    l.ends = own, l.where = where;
  };
  Field& field = c.b.field;
  for (int i = 0; i < field.pseudo_weathers; i++) add(field.pseudo_weather[size_t(i)].effect, &field.pseudo_weather[size_t(i)].state, Where::PseudoWeather);
  add(effect(field.weather), &field.weather_state, Where::Weather);
  add(effect(field.terrain), &field.terrain_state, Where::Terrain);
  check_nothing_gathered(nothing, before, out);
}

// Battle.findBattleEventHandlers (battle.ts:1172): the format.
inline void find_battle_event_handlers(Ctx& c, Callback name, Listeners& out, Subject custom_holder = {}) {
  if (name == NO_CALLBACK) return;
  const Effect format = effect(c.b.format_data().format);
  if (!has(format, name)) return;
  Listener& l = gather(out, {format, name}, nullptr, custom_holder.kind == HolderKind::None ? BATTLE : custom_holder, name);
  l.where = Where::Format;
}

// Side.allies() and Side.foes() (side.ts) in singles: the side's active
// Pokémon, if it has HP.
inline Ref ally_with_hp(const Battle& b, int side) {
  const Ref r = active_of(b, side);
  return r && b.at(r).hp ? r : Ref{};
}

// Battle.findEventHandlers (battle.ts:1049).
inline void find_event_handlers(Ctx& c, Subject t, const EventNames& e, Ref source, Listeners& out, const Present* known,
                                uint8_t where = HEARD_ANYWHERE) {
  const bool prefixed = e.prefixed;
  const bool bubble_down = t.kind == HolderKind::Side;
  int target_side = t.kind == HolderKind::Side ? t.side : -1;
  // The masks are asked here, before the call, which most of these end on.
  const auto pokemon = [&](Ref r, Callback name) {
    if (name == NO_CALLBACK) return;
    if (!CHECK_MASKS && known->key.active[r.side] == r.index && !detail::test(known->pokemon[r.side], name) &&
        !(name == ON_SWITCH_IN && detail::test(known->pokemon[r.side], ON_START))) {
      return;
    }
    find_pokemon_event_handlers(c, r, name, out, false, known);
  };
  const auto side_handlers = [&](int side, Callback name) {
    if (name == NO_CALLBACK || (!CHECK_MASKS && !detail::test(known->side[size_t(side)], name))) return;
    find_side_event_handlers(c, side, name, out, false, {}, known);
  };
  if (t.kind == HolderKind::Pokemon && (c.b.at(t.pokemon).is_active || (source && c.b.at(source).is_active))) {
    const Ref self = t.pokemon;
    if (where & HEARD_OWN) {
      pokemon(self, e.on);
      if (const Ref ally = ally_with_hp(c.b, self.side); ally && prefixed) {
        pokemon(ally, e.ally);
        pokemon(ally, e.any);
      }
    }
    if (prefixed && (where & HEARD_FOE)) {
      if (const Ref foe = ally_with_hp(c.b, self.side ^ 1)) {
        pokemon(foe, e.foe);
        pokemon(foe, e.any);
      }
    }
    target_side = self.side;
  }
  if (source && prefixed && (where & HEARD_SOURCE)) pokemon(source, e.source);
  for (int side = 0; target_side >= 0 && side < 2; side++) {
    if (bubble_down) {
      if (const Ref active = active_of(c.b, side)) {
        if (side == target_side) pokemon(active, e.on);
        else if (prefixed) pokemon(active, e.foe);
        if (prefixed) pokemon(active, e.any);
      }
    }
    if (!(where & (side == target_side ? HEARD_SIDE : HEARD_FOE_SIDE))) continue;
    if (side == target_side) side_handlers(side, e.on);
    else if (prefixed) side_handlers(side, e.foe);
    if (prefixed) side_handlers(side, e.any);
  }
  if (!(where & HEARD_FIELD)) return;
  if (e.on != NO_CALLBACK && (CHECK_MASKS || detail::test(known->field, e.on))) find_field_event_handlers(c, e.on, out, false, {}, known);
  find_battle_event_handlers(c, e.on, out);
}

// Battle.trunc: JavaScript's `>>> 0`, which keeps the low 32 bits.
constexpr double trunc(double v) { return double(uint32_t(int64_t(v))); }
constexpr double trunc(double v, int bits) { return double(uint32_t(int64_t(v)) % (uint64_t{1} << bits)); }

// Battle.modify (battle.ts:2348).
constexpr double modify(double value, double numerator, double denominator = 1) {
  const double modifier = trunc(numerator * 4096 / denominator);
  return trunc((trunc(value * modifier) + 2048 - 1) / 4096);
}
// Battle.chainModify (battle.ts:2337).
inline void chain_modify(Ctx& c, double numerator, double denominator = 1) {
  const double previous = trunc(c.event.modifier * 4096);
  const double next = trunc(numerator * 4096 / denominator);
  c.event.modifier = double((int64_t(previous * next + 2048)) >> 12) / 4096;
}
// Battle.chain (battle.ts): two modifiers as one.
constexpr double chain(double previous, double next) {
  const double p = trunc(previous * 4096), n = trunc(next * 4096);
  return double((int64_t(p * n + 2048)) >> 12) / 4096;
}
// Battle.finalModify.
inline double final_modify(Ctx& c, double value) {
  value = modify(value, c.event.modifier);
  c.event.modifier = 1;
  return value;
}

// Battle.singleEvent (battle.ts:578): one effect's handler for a name.
// `t` is the event's target; a handler `custom` runs in place of the
// effect's own under the name.
[[gnu::noinline]] inline Relay single_event_found(Ctx& c, const EventNames& e, Found f, EffectState* state, Subject t, Ref source,
                                                  const SourceEffect& source_effect, Relay value, bool has_relay);
[[gnu::always_inline]] inline Relay single_event(Ctx& c, const EventNames& e, Callback name, Effect effect, EffectState* state, Subject t,
                          Ref source = {}, SourceEffect source_effect = {}, Relay value = relay::undefined, Found custom = {}) {
  const bool has_relay = !value.undefined();
  if (!has_relay) value = relay::yes;
  if (!effect) return value;
  // An effect with no handler under the name gives the value back whatever
  // else is so: asked first and where the event is asked for, since nine in
  // ten have none.
  const Found f = custom ? custom : Found{effect, has(effect, name) ? name : NO_CALLBACK};
  if (!f) return value;
  return single_event_found(c, e, f, state, t, source, source_effect, value, has_relay);
}
inline Relay single_event_found(Ctx& c, const EventNames& e, Found f, EffectState* state, Subject t, Ref source,
                                const SourceEffect& source_effect, Relay value, bool has_relay) {
  const Effect effect = f.effect;
  if (c.event_depth >= 8) unported("an event stack eight deep");
  const EffectType type = type_of(effect);
  const bool on_pokemon = t.kind == HolderKind::Pokemon;
  if (type == EffectType::Status && on_pokemon && c.b.at(t.pokemon).status != Condition(effect.id)) return value;
  if (e.switch_in && type == EffectType::Ability && has_flag(Ability(effect.id), AbilityFlag::Breakable) && on_pokemon &&
      suppressing_ability(c, t.pokemon)) {
    return value;
  }
  if (!e.start && !e.take_item && !e.set_ability && type == EffectType::Item && on_pokemon && ignoring_item(c, t.pokemon)) return value;
  if (!e.end && type == EffectType::Ability && on_pokemon && ignoring_ability(c, t.pokemon)) return value;
  if (type == EffectType::Weather && e.id != "FieldStart" && e.id != "FieldResidual" && e.id != "FieldEnd" && suppressing_weather(c)) {
    return value;
  }

  const auto parent_effect = c.effect;
  const auto parent_state = c.effect_state;
  const auto parent_event = c.event;
  EffectState fresh;
  c.effect = effect;
  c.effect_state = state ? state : &fresh;
  c.event = {e.id, t, source, source_effect.effect, source_effect.move, 1, source_effect.made_up_status};
  c.event_depth++;
  const Relay returned = call(c, f, has_relay ? value : relay::undefined, t, source, source_effect.effect);
  c.event_depth--;
  c.effect = parent_effect;
  c.effect_state = parent_state;
  c.event = parent_event;
  return returned.undefined() ? value : returned;
}
// A single event by name: SINGLE(c, "TryHit", effect, state, target, ...).
#define SV_SINGLE(c, id, ...) ::sv::single_event(c, ::sv::event_of<id>(), ::sv::event_of<id>().on, __VA_ARGS__)

// An event's names, made once for each name used.
template <size_t N> struct EventId {
  char text[N];
  consteval EventId(const char (&t)[N]) { std::copy_n(t, N, text); }
};
template <EventId Id> inline constexpr EventNames EVENT = event(std::string_view(Id.text, sizeof(Id.text) - 1));
template <EventId Id> constexpr const EventNames& event_of() { return EVENT<Id>; }

// Battle.runEvent (battle.ts:765). A falsy return ends the event; with
// fast_exit (priorityEvent) any return does. With `as_array` the event is
// run as Showdown runs one whose target is a list of one Pokémon: a handler's
// answer is kept only if it is falsy, and the result is not modified.
// What runEvent comes to with no handler to call.
// (A whole number modified by 1 is itself, until 4096 times it no longer
// fits in the 32 bits that `trunc` keeps; and a zero comes out without its
// sign.)
inline Relay unheard(Relay value, bool as_array) {
  if (value.undefined() || value.is_null()) return relay::yes;
  if (!as_array && value.is_number() && value.number >= 0 && value.number == std::floor(value.number)) {
    if (value.number < 1048576) value.number += 0.0;
    else value.number = modify(value.number, 1);
  }
  return value;
}
[[gnu::noinline]] inline Relay run_event_heard(Ctx& c, const EventNames& e, Subject t, Ref source, const SourceEffect& source_effect,
                                               Relay value, bool on_effect, bool fast_exit, bool as_array, bool nobody);
// Most events are heard by nobody, and end here on a test of the masks.
[[gnu::always_inline]] inline Relay run_event(Ctx& c, const EventNames& e, Subject t, Ref source = {}, SourceEffect source_effect = {},
                       Relay value = relay::undefined, bool on_effect = false, bool fast_exit = false, bool as_array = false) {
  if (t.kind == HolderKind::None) t = BATTLE;
  const bool nobody = nobody_hears(present(c), t, e, source);
  if (nobody && !CHECK_MASKS && !(on_effect && has(source_effect.effect, e.on))) return unheard(value, as_array);
  return run_event_heard(c, e, t, source, source_effect, value, on_effect, fast_exit, as_array, nobody);
}
inline Relay run_event_heard(Ctx& c, const EventNames& e, Subject t, Ref source, const SourceEffect& source_effect, Relay value,
                             bool on_effect, bool fast_exit, bool as_array, bool nobody) {
  // (The masks are current: run_event has just asked for them.)
  const uint8_t where = nobody ? uint8_t(0) : heard_where(c.b.present, t, e, source);
  if (!where) {
    nobody = true;
    if (!CHECK_MASKS && !(on_effect && has(source_effect.effect, e.on))) return unheard(value, as_array);
  }
  if (c.event_depth >= 8) unported("an event stack eight deep");
  Listeners handlers;
  if (on_effect && !(source_effect.move && source_effect.move->detached) && has(source_effect.effect, e.on)) {
    gather(handlers, {source_effect.effect, e.on}, nullptr, t, e.on);
  }
  if (!nobody || CHECK_MASKS) {
    const int before = handlers.n;
    find_event_handlers(c, t, e, source, handlers, &c.b.present, CHECK_MASKS ? uint8_t(HEARD_ANYWHERE) : where);
    check_nothing_gathered(nobody, before, handlers);
    if (CHECK_MASKS && !nobody) {
      // Gathered only where the masks say, the handlers must be the same.
      Listeners there;
      find_event_handlers(c, t, e, source, there, &c.b.present, where);
      bool same = there.n == handlers.n - before;
      for (int i = 0; same && i < there.n; i++) {
        const Listener& a = there.list[size_t(i)];
        const Listener& b = handlers.list[size_t(before + i)];
        same = a.callback.effect == b.callback.effect && a.callback.actual == b.callback.actual && a.state == b.state;
      }
      if (!same) {
        std::fputs("a handler is somewhere the masks say the event does not look\n", stderr);
        std::abort();
      }
    }
  }
  if (!handlers.n) return unheard(value, as_array);

  // Four events are sorted left to right, and a priority event by its own
  // order; neither shuffles ties, and JavaScript's sort keeps their order.
  const auto stable_sort = [&](auto less) {
    for (int i = 1; i < handlers.n; i++) {
      for (int k = i; k > 0 && less(handlers.list[size_t(k)], handlers.list[size_t(k - 1)]); k--) {
        std::swap(handlers.list[size_t(k)], handlers.list[size_t(k - 1)]);
      }
    }
  };
  if (handlers.n >= 2) resolve_priorities(c, handlers);
  if (handlers.n < 2) {
    // Nothing to put in order, and so nothing drawn.
  } else if (e.left_to_right) {
    // Battle.compareLeftToRightOrder: order, then priority; one target, so
    // no index to tell them apart.
    stable_sort([](const Listener& a, const Listener& b) {
      const double oa = a.order ? a.order : 4294967296.0, ob = b.order ? b.order : 4294967296.0;
      return oa != ob ? oa < ob : a.priority > b.priority;
    });
  } else if (fast_exit) {
    // Battle.compareRedirectOrder: priority, speed, then the holders'
    // abilities in the order they came into effect.
    stable_sort([&](const Listener& a, const Listener& b) {
      if (a.priority != b.priority) return a.priority > b.priority;
      if (a.speed != b.speed) return a.speed > b.speed;
      if (a.holder.kind != HolderKind::Pokemon || b.holder.kind != HolderKind::Pokemon) return false;
      return c.b.at(a.holder.pokemon).ability_state.effect_order < c.b.at(b.holder.pokemon).ability_state.effect_order;
    });
  } else {
    speed_sort(c, handlers);
  }

  const bool has_relay = !value.undefined() && !value.is_null();
  if (!has_relay) value = relay::yes;
  Relay kept = value; // the list's one value (targetRelayVars[0])
  const auto parent_event = c.event;
  c.event = {e.id, t, source, source_effect.effect, source_effect.move, 1, source_effect.made_up_status};
  c.event_depth++;
  for (int i = 0; i < handlers.n; i++) {
    const Listener& h = handlers.list[size_t(i)];
    if (as_array) {
      if (!kept.truthy() && !(kept.is_number() && e.damaging_hit)) continue;
      value = kept;
    }
    const Effect he = h.callback.effect;
    const EffectType type = type_of(he);
    const bool on_pokemon = h.holder.kind == HolderKind::Pokemon;
    if (type == EffectType::Status && on_pokemon && c.b.at(h.holder.pokemon).status != Condition(he.id)) continue;
    if (type == EffectType::Ability && has_flag(Ability(he.id), AbilityFlag::Breakable) && on_pokemon &&
        suppressing_ability(c, h.holder.pokemon)) {
      continue;
    }
    if (!e.start && !e.switch_in && !e.take_item && type == EffectType::Item && on_pokemon && ignoring_item(c, h.holder.pokemon)) {
      continue;
    } else if (!e.end && type == EffectType::Ability && on_pokemon && ignoring_ability(c, h.holder.pokemon)) {
      continue;
    }
    if ((type == EffectType::Weather || e.weather) && !e.residual && !e.end && suppressing_weather(c)) continue;
    const auto parent_effect = c.effect;
    const auto parent_state = c.effect_state;
    EffectState fresh;
    c.effect = he;
    c.effect_state = h.state ? h.state : &fresh;
    c.effect_state->target = h.holder.kind;
    c.effect_state->target_pokemon = h.holder.pokemon;
    if (h.holder.kind == HolderKind::Side) c.effect_state->target_side = h.holder.side;
    const Relay returned = call(c, h.callback, has_relay ? value : relay::undefined, t, source, source_effect.effect);
    c.effect = parent_effect;
    c.effect_state = parent_state;
    if (!returned.undefined()) {
      value = returned;
      if (!value.truthy() || fast_exit) {
        if (as_array) kept = value;
        break;
      }
    }
  }
  c.event_depth--;
  if (as_array) {
    c.event = parent_event;
    return kept;
  }
  if (value.is_number() && value.number >= 0 && value.number == std::floor(value.number)) {
    value.number = modify(value.number, c.event.modifier);
  }
  c.event = parent_event;
  return value;
}
// Battle.priorityEvent.
inline Relay priority_event(Ctx& c, const EventNames& e, Subject t, Ref source = {}, SourceEffect source_effect = {},
                            Relay value = relay::undefined, bool on_effect = false) {
  return run_event(c, e, t, source, source_effect, value, on_effect, true);
}
#define SV_EVENT(c, id, ...) ::sv::run_event(c, ::sv::event_of<id>(), __VA_ARGS__)

} // namespace sv
