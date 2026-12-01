// The battle's state. Fields carry Showdown's names in snake_case
// (`baseStoredStats` is `base_stored_stats`), so that a function here reads
// against the Showdown function it is a port of. Citations are to the pinned
// commit: `battle.ts`, `pokemon.ts`, `side.ts` and so on are under sim/.
//
// The battle is a plain struct that can be copied: no pointers, no
// allocation. What only lives while a turn runs (the move in use, the event
// stack) is in Ctx (events.hpp), not here.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <algorithm>
#include <vector>

#include "data.hpp"
#include "prng.hpp"

namespace sv {

inline constexpr int TEAM_SIZE = 6;
inline constexpr int MOVE_SLOTS = 4;
inline constexpr int MAX_LEVEL = 100; // Showdown allows 9999; HP then passes 65535
inline constexpr int MAX_VOLATILES = 28;
inline constexpr int MAX_TYPES = 3;

// A Pokémon as its team gives it (Showdown's PokemonSet), without the text:
// the nickname and the ball are the formatter's (showdown/team.hpp).
struct Set {
  Species species = Species::None;
  uint8_t level = 100;
  Gender gender = Gender::Either; // Either: the set names none
  uint8_t happiness = 255;
  Item item = Item::None;
  Ability ability = Ability::None;
  std::array<Move, MOVE_SLOTS> moves{};
  Nature nature = Nature::None; // None: neutral
  std::array<uint8_t, 6> evs{};
  std::array<uint8_t, 6> ivs{31, 31, 31, 31, 31, 31};
  Type tera_type = Type::None; // None: the set names none
  bool shiny = false;
};

struct Team {
  std::array<Set, TEAM_SIZE> sets{};
  uint8_t size = 0;
};

// Showdown's stats other than HP, in its order.
struct Stats {
  uint16_t atk = 0, def = 0, spa = 0, spd = 0, spe = 0;
  constexpr uint16_t& operator[](Stat s) { return (&atk)[int(s) - 1]; }
  constexpr uint16_t operator[](Stat s) const { return (&atk)[int(s) - 1]; }
};

// A Pokémon: its side and its index in the team as given. The index never
// changes; `position` is where Showdown's `side.pokemon` has it now.
struct Ref {
  uint8_t side = 0, index = 0xFF;
  constexpr explicit operator bool() const { return index != 0xFF; }
  constexpr bool operator==(const Ref&) const = default;
};

// Any effect: which table, and its id there. id 0 is no effect.
struct Effect {
  EffectKind kind = EffectKind::Move;
  uint16_t id = 0; // 0: none
  constexpr explicit operator bool() const { return id != 0; }
  constexpr bool operator==(const Effect&) const = default;
  constexpr bool is(Move m) const { return kind == EffectKind::Move && id == uint16_t(m) && id; }
  constexpr bool is(Ability a) const { return kind == EffectKind::Ability && id == uint16_t(a) && id; }
  constexpr bool is(Item i) const { return kind == EffectKind::Item && id == uint16_t(i) && id; }
  constexpr bool is(Condition c) const { return kind == EffectKind::Condition && id == uint16_t(c) && id; }
  constexpr bool is_move() const { return kind == EffectKind::Move && id; }
  constexpr bool is_ability() const { return kind == EffectKind::Ability && id; }
  constexpr bool is_item() const { return kind == EffectKind::Item && id; }
  constexpr Move move() const { return kind == EffectKind::Move ? Move(id) : Move::None; }
  constexpr Ability ability() const { return kind == EffectKind::Ability ? Ability(id) : Ability::None; }
  constexpr Item item() const { return kind == EffectKind::Item ? Item(id) : Item::None; }
  constexpr Condition condition() const { return kind == EffectKind::Condition ? Condition(id) : Condition::None; }
};
constexpr Effect effect(Move m) { return {EffectKind::Move, uint16_t(m)}; }
constexpr Effect effect(Ability a) { return {EffectKind::Ability, uint16_t(a)}; }
constexpr Effect effect(Item i) { return {EffectKind::Item, uint16_t(i)}; }
constexpr Effect effect(Condition c) { return {EffectKind::Condition, uint16_t(c)}; }
constexpr Effect effect(Rule r) { return {EffectKind::Rule, uint16_t(r)}; }

// Showdown's id of an effect: a condition a move carries has the move's id,
// so `effect.id === 'reflect'` is true of both.
constexpr std::string_view id_of(Effect e) {
  switch (e.kind) {
  case EffectKind::Move: return MOVE_NAMES[e.id].id;
  case EffectKind::Ability: return ABILITY_NAMES[e.id].id;
  case EffectKind::Item: return ITEM_NAMES[e.id].id;
  case EffectKind::Condition: return CONDITION_NAMES[e.id].id;
  case EffectKind::Rule: return RULE_NAMES[e.id].id;
  }
  return {};
}

// What an effect's state is the state of, once it has run a handler
// (runEvent sets `effectState.target` to the handler's holder).
enum class HolderKind : uint8_t { None, Pokemon, Side, Field, Battle };

// A list of types (Pokemon.types, a volatile's `typeWas`).
struct TypeList {
  std::array<Type, MAX_TYPES> list{};
  uint8_t n = 0;
  constexpr bool has(Type t) const {
    for (int i = 0; i < n; i++) {
      if (list[size_t(i)] == t) return true;
    }
    return false;
  }
  constexpr void push(Type t) {
    if (n < MAX_TYPES) list[n++] = t;
  }
  constexpr bool operator==(const TypeList&) const = default;
};
constexpr TypeList types_of(std::initializer_list<Type> ts) {
  TypeList out;
  for (const Type t : ts) {
    if (t != Type::None) out.push(t);
  }
  return out;
}

// Showdown's EffectState: whatever a handler keeps between its calls. Every
// field any Gen 9 effect uses is here under its own name.
struct EffectState {
  // Set by the simulator.
  uint32_t effect_order = 0;
  // Showdown tells one state object from another by identity; a state made
  // anew has a new stamp.
  uint32_t stamp = 0;
  HolderKind target = HolderKind::None;
  Ref target_pokemon;      // the target, when it is a Pokémon
  uint8_t target_side = 0; // the target, when it is a side
  Ref source;
  int8_t source_slot = -1; // sourceSlot: the side whose slot the source was in
  Effect source_effect;
  int16_t duration = 0;
  bool is_slot_condition = false;
  // A volatile tied to ones on other Pokémon (Mean Look's `trapped` and its
  // user's `trapper`): when the others leave, this one goes.
  std::array<Ref, 2> linked_pokemon{};
  uint8_t n_linked = 0;
  Condition linked_status = Condition::None;

  // Kept by handlers. The numbers are counts of turns, hits and layers, a
  // Substitute's HP, a stat, damage taken: none comes near what sixteen bits
  // hold, and there are some 350 of these states in a battle.
  Move move = Move::None;      // choicelock, lockedmove, encore, disable, twoturnmove...
  Move last_move = Move::None; // lastMove (metronome the item)
  Item berry = Item::None;     // Cud Chew
  SparseBoosts boosts;         // Opportunist, Mirror Herb
  TypeList type_was;           // Roost
  int16_t time = 0, start_time = 0, stage = 0, layers = 0, counter = 0, hp = 0, damage = 0;
  int16_t multiplier = 0, num_consecutive = 0, turns = 0, hit_count = 0, contact_hit_count = 0;
  int16_t true_duration = 0, starting_turn = 0, ending_turn = 0, bound_divisor = 0, fallen = 0;
  int16_t def = 0, spd = 0; // Power Trick and the like keep stats under these names
  int8_t slot = -1, target_slot = -1, target_loc = 0;
  Stat best_stat = Stat::Hp;
  Move choice_lock = Move::None;
  Ref locked, counterpart;
  bool gluttony : 1 = false, unnerved : 1 = false, eject : 1 = false, embodied : 1 = false, choice_lock_set : 1 = false;
  bool ending : 1 = false, ready : 1 = false, has_dragon_type : 1 = false, busted : 1 = false, seek : 1 = false;
  bool from_booster : 1 = false, checked_anger_shell : 1 = false, checked_berserk : 1 = false, berry_weaken : 1 = false;
  bool inactive : 1 = false, lost_focus : 1 = false, libero : 1 = false, protean : 1 = false, started : 1 = false, resisted : 1 = false;
  bool has_boosts : 1 = false; // `boosts` is there, even with nothing in it (Opportunist, Mirror Herb)
  // checkedAngerShell and checkedBerserk are undefined until a handler first
  // sets them, and onTryEatItem returns them as they are: undefined lets the
  // item be eaten, false does not.
  bool checked_anger_shell_defined : 1 = false, checked_berserk_defined : 1 = false;
  bool got_hit : 1 = false; // Shell Trap
  double multiplier_real = 0; // `multiplier` when it is no whole number (Helping Hand's 1.5)
};

// A volatile of a Pokémon (Pokemon.volatiles), kept in the order they were
// added, which is the order their handlers are gathered in. One that was
// removed stays as Condition::None until the list is next compacted, so that
// a state in use does not move.
struct Volatile {
  Condition id = Condition::None;
  EffectState state;
};

enum class Disabled : uint8_t { No, Yes, Hidden };
// Pokemon.trapped: false, true, or 'hidden' (a trap the player is not told of
// until a switch is refused).
enum class Trapped : uint8_t { No, Yes, Hidden };
// Pokemon.staleness, for the Endless Battle Clause.
enum class Staleness : uint8_t { None, Internal, External };
// moveThisTurnResult: undefined, null, false or true.
enum class MoveResult : uint8_t { Undefined, Null, False, True };
// canTerastallize: the Tera type, `false` (not while transformed into this;
// it comes back) or `null` (used up).
enum class CanTera : uint8_t { Yes, NotNow, No };

struct MoveSlot {
  Move id = Move::None;
  uint8_t pp = 0, maxpp = 0;
  Target target = Target::Normal;
  Disabled disabled = Disabled::No;
  Effect disabled_source; // disabledSource: the effect that disabled it; none: the move itself
  bool used = false;
  bool is_virtual = false; // Showdown's `virtual`: Transform or Mimic made it
};

// One hit a Pokémon took (Pokemon.attackedBy).
struct Attacker {
  Ref source;
  Move move = Move::None;
  int32_t damage = 0;
  bool damage_is_number = false; // damageValue was a number, not false or undefined
  bool this_turn = false;
  uint8_t slot = 0; // the side of the slot the source was in
};

struct Pokemon {
  Set set;
  Species base_species = Species::None;
  Species species = Species::None;
  // Pokemon.details, as far as it changes: the species it names.
  Species details_species = Species::None;
  uint8_t level = 0;
  Gender gender = Gender::None; // Male, Female or None
  uint8_t happiness = 0;
  std::array<MoveSlot, MOVE_SLOTS> move_slots{};
  uint8_t moves = 0; // how many slots are filled
  std::array<MoveSlot, MOVE_SLOTS> base_move_slots{};
  uint8_t base_moves = 0;
  std::array<uint8_t, MOVE_SLOTS> pp_ups{};
  Stats base_stored_stats, stored_stats;
  // The stats the set gives a species, as last worked out (set_species).
  Species spread_of = Species::None;
  uint16_t spread_hp = 0;
  Stats spread;
  Boosts boosts;
  TypeList types;
  Type added_type = Type::None;
  bool known_type = true;
  TypeList apparent_type; // apparentType, which the log last showed
  Type tera_type = Type::None;
  Type terastallized = Type::None;
  CanTera can_terastallize = CanTera::Yes;
  uint32_t stellar_boosted_types = 0; // a bit for each type
  uint16_t hp = 0, maxhp = 0, base_maxhp = 0;
  Ability base_ability = Ability::None, ability = Ability::None;
  Item item = Item::None, last_item = Item::None;
  Condition status = Condition::None;
  EffectState ability_state, item_state, status_state, species_state;
  std::array<Volatile, MAX_VOLATILES> volatiles{};
  uint8_t n_volatiles = 0;
  uint8_t position = 0;
  uint32_t speed = 0;
  uint16_t weight_hg = 1;
  Ref illusion; // the Pokémon it is disguised as
  bool is_active = false, is_started = false, fainted = false, faint_queued = false;
  bool being_called_back = false, newly_switched = false, transformed = false, forme_regression = false;
  Trapped trapped = Trapped::No;
  bool maybe_trapped = false, maybe_disabled = false, maybe_locked = false;
  bool stats_raised_this_turn = false, stats_lowered_this_turn = false;
  bool used_item_this_turn = false, ate_berry = false, item_knocked_off = false;
  bool switch_flag = false, force_switch_flag = false;
  // The move that flagged the switch (Showdown's switchFlag as a string).
  Move switch_flag_move = Move::None;
  bool skip_pursuit = false, pursuit_activated = false;
  bool truant_turn = false, bond_triggered = false, hero_message_displayed = false;
  bool sword_boost = false, shield_boost = false, syrup_triggered = false;
  bool during_move = false;
  // showCure: undefined, false or true (Natural Cure and the like).
  int8_t show_cure = -1;
  Staleness staleness = Staleness::None, pending_staleness = Staleness::None;
  bool volatile_staleness = false;
  // Pokemon.lastMove and lastMoveUsed (the move objects, as far as they are
  // read later: the id).
  Move last_move = Move::None, last_move_used = Move::None;
  int8_t last_move_target_loc = 0;
  // moveThisTurn: '' or the move's id.
  Move move_this_turn = Move::None;
  MoveResult move_this_turn_result = MoveResult::Undefined, move_last_turn_result = MoveResult::Undefined;
  // hurtThisTurn: null, or the HP it was left with.
  int32_t hurt_this_turn = -1;
  uint16_t last_damage = 0;
  // Pokemon.attackedBy. Showdown's list has no end; at the end of each turn
  // it drops the hits of Pokémon that have left, and what is read of older
  // hits is only the last and the last that did damage.
  std::array<Attacker, 12> attacked_by{};
  uint8_t n_attacked_by = 0;
  uint16_t times_attacked = 0;
  uint16_t active_turns = 0, previously_switched_in = 0, active_move_actions = 0;
  // Pokemon.lastMoveUsed.type: the type that move had as it was used, which
  // its own data may not give (Conversion 2 reads it).
  Type last_move_used_type = Type::None;
  // Pokemon.lastMove.target: the target of the last move as its use left it
  // (a handler may have changed it), which Mimic gives the slot it makes.
  Target last_move_target = Target::Normal;
};

// What a side has chosen so far (Side.choice, side.ts). In singles a side
// chooses one action.
struct ChoiceState {
  bool cant_undo = false, error = false;
  uint8_t forced_switches_left = 0, forced_passes_left = 0;
  enum class Kind : uint8_t { None, Pass, Switch, InstaSwitch, RevivalBlessing, Move, Team } action = Kind::None;
  uint8_t target = 0xFF; // the team index of the Pokémon to switch to
  Move move = Move::None;
  // The slot a move is aimed at. Nothing chosen in singles names one; a move
  // the Pokémon is locked into takes the slot its last move was aimed at.
  int8_t target_loc = 0;
  bool terastallize = false;
  // A team choice: the team indexes in the order chosen.
  std::array<uint8_t, TEAM_SIZE> team{};
  uint8_t n_team = 0;
  // Choice.switchIns: the places in `side.pokemon` of the Pokémon chosen or
  // already queued to switch in, a bit each. None of them can be chosen again.
  uint8_t switch_ins = 0;
};

// A condition of a side (Side.sideConditions), in the order they were added.
struct SideCondition {
  Condition id = Condition::None;
  EffectState state;
};

struct Side {
  std::array<Pokemon, TEAM_SIZE> pokemon{};
  // The team index of the Pokémon at each position (`Pokemon::position` the
  // other way round), or 0xFF: kept wherever a position is written.
  std::array<uint8_t, TEAM_SIZE> at_position{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  std::array<SideCondition, 16> side_conditions{};
  uint8_t n_side_conditions = 0;
  // Side.slotConditions[0]: conditions of the side's one slot (Wish, Healing
  // Wish), gathered with the active Pokémon's handlers.
  std::array<SideCondition, 6> slot_conditions{};
  uint8_t n_slot_conditions = 0;
  uint8_t size = 0;
  uint8_t pokemon_left = 0;
  uint8_t total_fainted = 0;
  uint8_t active = 0xFF; // the team index of the Pokémon out, or none
  Ref fainted_last_turn, fainted_this_turn;
  ChoiceState choice;
  // A player was set on it (set_player): until then it is as it was made.
  bool was_set = false;
};

// A rule or a condition on the field (Field.pseudoWeather), in the order
// they were added.
struct PseudoWeather {
  Effect effect;
  EffectState state;
};

struct Field {
  std::array<PseudoWeather, 12> pseudo_weather{};
  uint8_t pseudo_weathers = 0;
  Condition weather = Condition::None;
  EffectState weather_state;
  Condition terrain = Condition::None;
  EffectState terrain_state;
};

enum class Choice : uint8_t {
  Team, Start, InstaSwitch, BeforeTurn, BeforeTurnMove, RevivalBlessing, RunSwitch, Switch, Terastallize,
  PriorityChargeMove, Move, Event, Residual,
};

// An action of the queue (battle-queue.ts). A missing order sorts last, as
// Showdown's `order || 4294967296`.
struct Action {
  Choice choice = Choice::Start;
  uint32_t order = 0;
  double priority = 0;
  double fractional_priority = 0;
  double speed = 0;
  Ref pokemon;
  Ref target; // a switch: the Pokémon coming in
  Move move = Move::None;
  int8_t move_priority = 0; // action.move.priority, which getActionSpeed writes
  bool prankster_boosted = false; // action.move.pranksterBoosted
  int8_t target_loc = 0;
  Ref original_target;
  Effect source_effect;
  bool terastallize = false;
  uint8_t index = 0; // a team action: the place the Pokémon takes
  Callback event = Callback(0xFF);
};

struct Queue {
  std::array<Action, 24> list{};
  uint8_t size = 0;
};

enum class RequestState : uint8_t { None, TeamPreview, Move, Switch };

// One listed move of a request (Pokemon.getMoves).
struct RequestMove {
  Move id = Move::None;
  uint8_t pp = 0, maxpp = 0;
  Target target = Target::Normal;
  bool disabled = false;
  bool bare = false; // listed with its name and id alone (a locked move)
  bool has_disabled_source = false; // a refused choice wrote disabledSource on it
  Effect disabled_source;
};

// What a side was asked (Battle.getRequests), kept because making it changes
// the state and the text is written later.
struct Request {
  enum class Kind : uint8_t { None, TeamPreview, Move, Switch, Wait } kind = Kind::None;
  std::array<RequestMove, MOVE_SLOTS> moves{};
  uint8_t n_moves = 0;
  bool trapped = false, maybe_trapped = false, maybe_disabled = false, maybe_locked = false;
  bool trapped_added = false; // `trapped` was written by a refused switch, after everything else
  bool no_cancel = false;
  bool recharge = false; // the one move listed is `recharge`
  Type can_terastallize = Type::None;
  bool update = false; // sent again after a refused choice changed it
};

// The names that anything now in play has a handler under: for each Pokémon
// out, each side and the field, a bit a callback. Most events find no handler
// anywhere, and with this they find that out by a test each (`present`,
// `find_event_handlers`, events.hpp). It is made anew when what it was made
// from has changed, which the key tells. It is no part of the game's state,
// only of what is known of it; it lies in the battle so that it is the
// battle's own wherever the battle is copied to.
struct Present {
  // What the masks were made from, as far as it can change without a new
  // state being made (see `present`).
  struct Key {
    // The battle's count of states made, or NEVER: nothing is known.
    static constexpr uint32_t NEVER = 0xFFFFFFFF;
    uint32_t stamps = NEVER;
    std::array<uint8_t, 2> active{0xFF, 0xFF};
    // The ability, item and status of each Pokémon out, as they lie in the
    // Pokémon, and where in the battle they lie: read only with
    // SV_CHECK_MASKS, which holds every write of one to having said so.
    std::array<uint64_t, 2> held{};
    std::array<uint32_t, 2> held_at{};
  } key;
  using Mask = std::array<uint64_t, (CALLBACKS + 63) / 64>;
  std::array<Mask, 2> pokemon{}, side{};
  Mask field{};
  Mask format{}; // the format's own
  Mask any{}; // all of them
};

struct Battle {
  PRNG prng{};
  std::array<Side, 2> sides{};
  Field field;
  Queue queue;
  std::array<Request, 2> requests{};
  uint8_t format = 0; // an index of FORMATS
  uint16_t turn = 0;
  uint32_t effect_order = 0;
  uint32_t stamps = 0;
  RequestState request_state = RequestState::None;
  bool started = false, ended = false, mid_turn = false;
  bool report_percentages = false, support_cancel = false;
  // Battle.faintQueue: who fainted, and from what.
  struct Faint {
    Ref target, source;
    Effect effect;
    bool faint_event_done = false;
  };
  std::array<Faint, 6> faint_queue{};
  uint8_t faints = 0;
  bool sent_requests = true;
  // Battle.lastMove (the move object, as far as it is read later) and
  // lastSuccessfulMoveThisTurn.
  Move last_move = Move::None;
  Move last_successful_move_this_turn = Move::None;
  // Battle.hints: the hints written once and not again, a bit each.
  uint32_t hints = 0;
  int8_t winner = -1; // 0 or 1 once the battle ends with one; 2: a tie
  // Battle.speedOrder: the active Pokémon's field positions (0 for p1's, 1
  // for p2's) as the last runSwitch sorted them.
  std::array<uint8_t, 2> speed_order{0, 1};
  uint8_t speed_orders = 2;
  // What a refused choice left for the formatter to say.
  std::array<Move, 2> refused_move{};
  std::array<int8_t, 2> struggle_notice{-1, -1};
  Present present;

  Pokemon& at(Ref r) { return sides[r.side].pokemon[r.index]; }
  const Pokemon& at(Ref r) const { return sides[r.side].pokemon[r.index]; }
  const FormatData& format_data() const { return FORMATS[format]; }
};

// The team index of the Pokémon at a position of `side.pokemon`.
constexpr uint8_t index_at(const Side& s, int position) {
#ifdef SV_CHECK_MASKS
  // What is kept must be what a look through the team finds.
  uint8_t found = 0xFF;
  for (uint8_t i = 0; i < s.size && found == 0xFF; i++) {
    if (s.pokemon[i].position == position) found = i;
  }
  if (found != (position >= 0 && position < TEAM_SIZE ? s.at_position[size_t(position)] : uint8_t(0xFF))) std::abort();
#endif
  return position >= 0 && position < TEAM_SIZE ? s.at_position[size_t(position)] : uint8_t(0xFF);
}
// A side's active Pokémon, or none.
constexpr Ref active_of(const Battle& b, int side) {
  const uint8_t index = b.sides[size_t(side)].active;
  return index == 0xFF ? Ref{} : Ref{uint8_t(side), index};
}
constexpr Ref foe_active(const Battle& b, Ref r) { return active_of(b, r.side ^ 1); }

// A battle copied without what is not in use. Three quarters of a battle is
// room for volatiles and conditions that are not there (28 places for each
// Pokémon's volatiles, most of them empty and all of them empty behind the
// two that are out), and nothing reads a place past the count of what is in
// it. `to` may hold anything a battle has held; afterwards it plays as `from`
// would, and differs from it only in those places, so two battles copied
// this way are not to be compared byte for byte. A search that copies a
// battle at every step copies some 14 KB so, where assignment copies 63.
namespace detail {
template <typename T> void copy_bytes(T& to, const T& from, size_t begin, size_t end) {
  std::memcpy(reinterpret_cast<char*>(&to) + begin, reinterpret_cast<const char*>(&from) + begin, end - begin);
}
} // namespace detail
static_assert(std::is_trivially_copyable_v<Battle> && std::is_standard_layout_v<Battle> && std::is_standard_layout_v<Side> &&
              std::is_standard_layout_v<Pokemon> && std::is_standard_layout_v<Field> && std::is_standard_layout_v<Queue>);
inline void copy_battle(Battle& to, const Battle& from) {
  using detail::copy_bytes;
  copy_bytes(to, from, 0, offsetof(Battle, sides));
  for (size_t s = 0; s < 2; s++) {
    Side& side = to.sides[s];
    const Side& other = from.sides[s];
    for (size_t i = 0; i < TEAM_SIZE; i++) {
      Pokemon& p = side.pokemon[i];
      const Pokemon& q = other.pokemon[i];
      copy_bytes(p, q, 0, offsetof(Pokemon, volatiles));
      std::copy_n(q.volatiles.begin(), q.n_volatiles, p.volatiles.begin());
      copy_bytes(p, q, offsetof(Pokemon, n_volatiles), sizeof(Pokemon));
    }
    copy_bytes(side, other, offsetof(Side, at_position), offsetof(Side, side_conditions));
    std::copy_n(other.side_conditions.begin(), other.n_side_conditions, side.side_conditions.begin());
    copy_bytes(side, other, offsetof(Side, n_side_conditions), offsetof(Side, slot_conditions));
    std::copy_n(other.slot_conditions.begin(), other.n_slot_conditions, side.slot_conditions.begin());
    copy_bytes(side, other, offsetof(Side, n_slot_conditions), sizeof(Side));
  }
  std::copy_n(from.field.pseudo_weather.begin(), from.field.pseudo_weathers, to.field.pseudo_weather.begin());
  copy_bytes(to.field, from.field, offsetof(Field, pseudo_weathers), sizeof(Field));
  std::copy_n(from.queue.list.begin(), from.queue.size, to.queue.list.begin());
  to.queue.size = from.queue.size;
  copy_bytes(to, from, offsetof(Battle, requests), sizeof(Battle));
}

} // namespace sv
