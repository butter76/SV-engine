// What every part of the engine and every handler calls: writing the log,
// and the declarations of the engine's functions, each named for the
// Showdown function it ports (`this.damage` is damage, `pokemon.addVolatile`
// is add_volatile). The definitions are in pokemon.hpp (pokemon.ts, side.ts,
// field.ts), engine.hpp (battle.ts, battle-queue.ts) and actions.hpp
// (battle-actions.ts).
//
// Showdown's functions take their target, source and effect from the event
// in progress when they are not given (`target ||= this.event.target`). So
// do these: an empty Ref or Effect means "not given".

#pragma once

#include <cmath>

#include "events.hpp"

namespace sv {

// ---------------------------------------------------------------------------
// The log (battle.ts: add, addSplit, addMove, attrLastMove, retargetLastMove,
// hint).
// ---------------------------------------------------------------------------
inline Line make_line(std::initializer_list<Part> parts) {
  Line line;
  if (parts.size() > size_t(LINE_PARTS)) unported("a log line of more than twelve parts");
  for (const Part& p : parts) line.parts[line.n++] = p;
  return line;
}
// Whether a line has a part that reads differently for each side: Showdown
// writes such a line as a `|split|` of three.
inline bool is_split(const Line& line) {
  for (int i = 0; i < line.n; i++) {
    const Part::Kind k = line.parts[size_t(i)].kind;
    if (k == Part::Kind::Details || k == Part::Kind::Health) return true;
  }
  return false;
}
// A new line of the log, written where it is kept.
inline Line& new_line(Ctx& c, std::initializer_list<Part> parts) {
  if (parts.size() > size_t(LINE_PARTS)) unported("a log line of more than twelve parts");
  Line& line = c.out.log.emplace_back();
  for (const Part& p : parts) line.parts[line.n++] = p;
  return line;
}
inline void add(Ctx& c, std::initializer_list<Part> parts) {
  // is_split, asked of the parts as they were given.
  bool split = false;
  for (const Part& p : parts) split |= p.kind == Part::Kind::Details || p.kind == Part::Kind::Health;
  new_line(c, parts);
  c.out.log_lines += split ? 3 : 1;
}
// addSplit(side, secret): the line for one side, and an empty one for the others.
inline void add_split(Ctx& c, int side, std::initializer_list<Part> parts) {
  new_line(c, parts).secret_side = int8_t(side);
  c.out.log_lines += 3;
}
// addMove: a line that later attributes are added to.
inline void add_move(Ctx& c, std::initializer_list<Part> parts) {
  c.out.last_move_line = int32_t(c.out.log.size());
  add(c, parts);
}
// A line of the log is written through these: with `Out::quiet` nothing is
// written, and what the line would have been made of is not made.
#define SV_ADD(c, ...) ((c).out.quiet ? void() : ::sv::add(c, __VA_ARGS__))
#define SV_ADD_SPLIT(c, ...) ((c).out.quiet ? void() : ::sv::add_split(c, __VA_ARGS__))
#define SV_ADD_MOVE(c, ...) ((c).out.quiet ? void() : ::sv::add_move(c, __VA_ARGS__))
// attrLastMove. `[still]` blanks the target of a `move` line, and takes an
// `-anim` line out altogether.
inline void attr_last_move(Ctx& c, std::string_view attribute) {
  if (c.out.last_move_line < 0) return;
  Line& line = c.out.log[size_t(c.out.last_move_line)];
  const bool still = attribute == "[still]";
  if (line.n && line.parts[0].kind == Part::Kind::Text && line.parts[0].text() == "-anim") {
    if (still) {
      line.removed = true;
      c.out.log_lines--;
      c.out.last_move_line = -1;
      return;
    }
  } else if (still) {
    // parts[4] = '': a line that had no target gets an empty one.
    while (line.n < 3) line.parts[line.n++] = part::text("");
    line.parts[3] = part::text("");
    if (line.n < 4) line.n = 4;
  }
  if (line.n == LINE_PARTS) unported("a move line with more than twelve parts");
  line.parts[line.n++] = part::text(attribute);
}
inline void attr_last_move(Ctx& c, Part attribute) {
  if (c.out.last_move_line < 0) return;
  Line& line = c.out.log[size_t(c.out.last_move_line)];
  if (line.n == LINE_PARTS) unported("a move line with more than twelve parts");
  line.parts[line.n++] = attribute;
}
// retargetLastMove.
inline void retarget_last_move(Ctx& c, Ref new_target) {
  if (c.out.last_move_line < 0) return;
  Line& line = c.out.log[size_t(c.out.last_move_line)];
  if (line.n > 3) line.parts[3] = part::pokemon(c.b, new_target);
}
// Battle.hint. A hint written `once` is not written again; each such hint
// has a bit.
inline constexpr int HINT_ILLUSION_LEVEL_MOD = 0;
inline void hint(Ctx& c, std::string_view text, int once_bit = -1, int side = -1) {
  if (once_bit >= 0) {
    const uint32_t bit = uint32_t{1} << (once_bit * 2 + (side < 0 ? 0 : side));
    if (c.b.hints & bit) return;
    c.b.hints |= bit;
  }
  if (side >= 0) SV_ADD_SPLIT(c, side, {part::text("-hint"), part::text(text)});
  else SV_ADD(c, {part::text("-hint"), part::text(text)});
}

// Battle.random and its kin, through the battle's generator.
inline uint32_t random(Ctx& c, uint32_t n) { return random(c.b, c.out, n); }
inline uint32_t random(Ctx& c, uint32_t from, uint32_t to) { return random(c.b, c.out, from, to); }
inline bool random_chance(Ctx& c, uint32_t numerator, uint32_t denominator) { return random(c, denominator) < numerator; }
template <typename T, size_t N> const T& sample(Ctx& c, const T (&items)[N]) { return items[random(c, uint32_t(N))]; }
template <typename T> const T& sample(Ctx& c, std::span<const T> items) { return items[random(c, uint32_t(items.size()))]; }

constexpr int clamp_int_range(double v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : int(v); }
constexpr double clamp_min(double v, double lo) { return v < lo ? lo : std::floor(v); }

// ---------------------------------------------------------------------------
// Pokémon (pokemon.ts).
// ---------------------------------------------------------------------------
inline Pokemon& mon(Ctx& c, Ref r) { return c.b.at(r); }
// A volatile's state, or null (pokemon.volatiles[id]).
inline EffectState* volatile_state(Battle& b, Ref r, Condition id);
inline bool has_volatile(const Battle& b, Ref r, Condition id);
inline bool has_ability(Ctx& c, Ref r, Ability a);
inline bool has_item(Ctx& c, Ref r, Item i);
inline TypeList get_types(Ctx& c, Ref r, bool exclude_added = false, bool preterastallized = false);
inline bool has_type(Ctx& c, Ref r, Type type);
inline bool set_type(Ctx& c, Ref r, const TypeList& types, bool enforce = false);
inline bool add_type(Ctx& c, Ref r, Type type);
// 1 grounded, 0 not, -1 for Showdown's null (not grounded because of Levitate).
inline int is_grounded(Ctx& c, Ref r, bool negate_immunity = false);
inline bool is_semi_invulnerable(Ctx& c, Ref r);
inline bool is_protected(Ctx& c, Ref r);
inline bool run_immunity(Ctx& c, Ref target, Type type, bool message = false);
inline bool run_immunity(Ctx& c, Ref target, ActiveMove& move, bool message = false);
inline bool run_status_immunity(Ctx& c, Ref target, Condition what, bool message = false);
inline int run_effectiveness(Ctx& c, Ref target, ActiveMove& move);
inline bool get_immunity(Ctx& c, Condition what, Ref target);
inline double calculate_stat(Ctx& c, Ref r, Stat stat, int boost, double modifier = 1, Ref stat_user = {});
inline uint32_t get_action_speed(Ctx& c, Ref r);
inline void update_speed(Ctx& c, Ref r);
inline Stat get_best_stat(Ctx& c, Ref r, bool unboosted = false, bool unmodified = false);
inline double get_weight(Ctx& c, Ref r);
inline bool set_species(Ctx& c, Ref r, Species raw, Effect source, bool is_transform = false);
inline bool forme_change(Ctx& c, Ref r, Species species, Effect source, bool is_permanent = false, int ability_slot = 0,
                         std::string_view message = {}, bool source_given = true);
inline void update_max_hp(Ctx& c, Ref r);
inline void clear_volatile(Ctx& c, Ref r, bool include_switch_flags = true);
inline void copy_volatile_from(Ctx& c, Ref r, Ref from, SelfSwitch cause);
inline bool transform_into(Ctx& c, Ref r, Ref into, Effect effect = {});
inline int faint(Ctx& c, Ref r, Ref source = {}, Effect effect = {});
inline bool try_trap(Ctx& c, Ref r, bool is_hidden = false);
inline bool has_move(const Battle& b, Ref r, Move move);
inline void disable_move(Ctx& c, Ref r, Move move, bool is_hidden = false, Effect source_effect = {});
inline int deduct_pp(Ctx& c, Ref r, Move move, int amount = 0);
inline MoveSlot* get_move_data(Battle& b, Ref r, Move move);
inline double set_hp(Ctx& c, Ref r, double d);
inline Relay set_status(Ctx& c, Ref r, Condition status, Ref source = {}, SourceEffect source_effect = {}, bool ignore_immunities = false);
inline Relay try_set_status(Ctx& c, Ref r, Condition status, Ref source = {}, SourceEffect source_effect = {});
inline bool cure_status(Ctx& c, Ref r, bool silent = false);
inline bool clear_status(Ctx& c, Ref r);
inline bool eat_item(Ctx& c, Ref r, bool force = false, Ref source = {}, Effect source_effect = {});
inline bool use_item(Ctx& c, Ref r, Ref source = {}, Effect source_effect = {});
// The item taken, Item::None for Showdown's false or undefined.
inline Item take_item(Ctx& c, Ref r, Ref source = {});
inline bool set_item(Ctx& c, Ref r, Item item, Ref source = {}, Effect effect = {});
// The old ability's id as a truthy Relay, or false or null.
inline Relay set_ability(Ctx& c, Ref r, Ability ability, Ref source = {}, Effect source_effect = {},
                         bool is_from_forme_change = false, bool is_transform = false);
inline Relay add_volatile(Ctx& c, Ref r, Condition status, Ref source = {}, SourceEffect source_effect = {},
                          Condition linked_status = Condition::None);
inline bool remove_volatile(Ctx& c, Ref r, Condition status);
inline Move get_locked_move(Ctx& c, Ref r);
inline Condition effective_weather(Ctx& c, Ref r);
inline const Attacker* get_last_attacked_by(const Battle& b, Ref r);
inline const Attacker* get_last_damaged_by(const Battle& b, Ref r, bool filter_out_same_side);
inline void got_attacked(Ctx& c, Ref r, Move move, Relay damage, Ref source);
inline bool is_ally(Ref a, Ref b) { return a && b && a.side == b.side; }
inline SparseBoosts get_capped_boost(Ctx& c, Ref r, const SparseBoosts& boosts);
inline int boost_by(Ctx& c, Ref r, const SparseBoosts& boosts);
inline void set_boost(Ctx& c, Ref r, const SparseBoosts& boosts);
inline int positive_boosts(const Battle& b, Ref r);

// ---------------------------------------------------------------------------
// Sides and the field (side.ts, field.ts).
// ---------------------------------------------------------------------------
inline Relay add_side_condition(Ctx& c, int side, Condition status, Ref source = {}, SourceEffect source_effect = {});
inline bool remove_side_condition(Ctx& c, int side, Condition status);
inline EffectState* side_condition_state(Battle& b, int side, Condition id);
inline Relay add_slot_condition(Ctx& c, int side, Condition status, Ref source = {}, SourceEffect source_effect = {});
inline bool remove_slot_condition(Ctx& c, int side, Condition status);
inline EffectState* slot_condition_state(Battle& b, int side, Condition id);
inline Relay set_weather(Ctx& c, Condition status, Ref source = {}, SourceEffect source_effect = {});
inline bool clear_weather(Ctx& c);
inline Condition effective_weather(Ctx& c);
inline bool is_weather(Ctx& c, Condition weather);
inline bool set_terrain(Ctx& c, Condition status, Ref source = {}, SourceEffect source_effect = {});
inline bool clear_terrain(Ctx& c);
inline Condition effective_terrain(Ctx& c, Subject target = {});
inline bool is_terrain(Ctx& c, Condition terrain, Subject target = {});
inline Relay add_pseudo_weather(Ctx& c, Effect status, Ref source = {}, SourceEffect source_effect = {});
inline bool remove_pseudo_weather(Ctx& c, Effect status);
inline EffectState* pseudo_weather_state(Battle& b, Effect id);
inline int can_switch(const Battle& b, int side);
inline int foe_pokemon_left(const Battle& b, int side) { return b.sides[size_t(side ^ 1)].pokemon_left; }

// ---------------------------------------------------------------------------
// The battle (battle.ts).
// ---------------------------------------------------------------------------
inline void each_event(Ctx& c, const EventNames& e, SourceEffect effect = {}, bool effect_given = false);
inline void field_event(Ctx& c, const EventNames& e, std::span<const Ref> targets = {});
// Showdown's results: a number, false, null or undefined.
inline Relay boost(Ctx& c, const SparseBoosts& boosts, Ref target = {}, Ref source = {}, SourceEffect effect = {},
                   bool is_secondary = false, bool is_self = false);
inline Relay damage(Ctx& c, double amount, Ref target = {}, Ref source = {}, SourceEffect effect = {}, bool instafaint = false);
inline Relay spread_damage(Ctx& c, Relay amount, bool has_target, Ref target, Ref source, SourceEffect effect, bool instafaint = false);
inline double direct_damage(Ctx& c, double amount, Ref target = {}, Ref source = {}, Effect effect = {});
inline Relay heal(Ctx& c, double amount, Ref target = {}, Ref source = {}, SourceEffect effect = {});
inline bool resolve_faints(Ctx& c, bool last_faint_first, bool check_win_if_no_faints, bool check_win);
inline bool check_win(Ctx& c);
inline void win(Ctx& c, int side);
inline bool check_move_makes_contact(Ctx& c, ActiveMove& move, Ref attacker, Ref defender, bool announce_pads = false);
inline bool check_move_bypasses_protect(Ctx& c, ActiveMove& move, Ref attacker, Ref defender, bool block_status = true);
inline double randomizer(Ctx& c, double base_damage);
inline Ref get_random_target(Ctx& c, Ref pokemon, Move move, Target target);
inline Ref get_random_switchable(Ctx& c, int side);
inline Relay skill_swap(Ctx& c, Ref source, Ref target);
// The queue.
inline Action* will_move(Battle& b, Ref r);
inline Action* will_act(Battle& b);
inline Action* will_switch(Battle& b, Ref r);
inline bool cancel_action(Battle& b, Ref r);
inline bool cancel_move(Battle& b, Ref r);
inline void insert_choice(Ctx& c, Action a, bool mid_turn = false);
inline void add_choice(Ctx& c, Action a);
inline void prioritize_action(Ctx& c, Action* action, Effect source_effect = {});

// ---------------------------------------------------------------------------
// Moves (battle-actions.ts).
// ---------------------------------------------------------------------------
struct UseMoveOptions {
  Ref target;
  bool target_given = false; // the options name a target, which may be null
  SourceEffect source_effect;
  bool source_effect_null = false; // the options name a null source effect
};
inline bool use_move(Ctx& c, Move move, Ref pokemon, UseMoveOptions options = {});
struct RunMoveOptions {
  SourceEffect source_effect;
  bool external_move = false;
  Ref original_target;
};
inline void run_move(Ctx& c, Move move, Ref pokemon, int target_loc, RunMoveOptions options = {});
inline bool switch_in(Ctx& c, Ref pokemon, Effect source_effect = {}, bool is_drag = false);
inline bool drag_in(Ctx& c, int side);
inline Relay get_damage(Ctx& c, Ref source, Ref target, ActiveMove& move, bool suppress_messages = false);
inline Relay get_damage(Ctx& c, Ref source, Ref target, int base_power);
inline double get_confusion_damage(Ctx& c, Ref pokemon, int base_power);
inline Relay move_hit(Ctx& c, Ref target, bool has_target, Ref pokemon, ActiveMove& move, const HitEffect* move_data = nullptr,
                      bool is_secondary = false, bool is_self = false);
inline void terastallize(Ctx& c, Ref pokemon);
inline Relay combine_results(Relay left, Relay right);

// Battle.setActiveMove and clearActiveMove.
inline void set_active_move(Ctx& c, ActiveMove* move = nullptr, Ref pokemon = {}, Ref target = {}) {
  c.active_move = move;
  c.active_pokemon = pokemon;
  c.active_target = target ? target : pokemon;
}
inline void clear_active_move(Ctx& c, bool failed = false) {
  if (!c.active_move) return;
  if (!failed) c.b.last_move = c.active_move->id;
  c.active_move = nullptr;
  c.active_pokemon = c.active_target = Ref{};
}

// The event's own Pokémon: `this.effectState.target` of a handler whose
// effect a Pokémon holds.
inline Ref holder(Ctx& c) { return c.effect_state->target_pokemon; }

} // namespace sv
