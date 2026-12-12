// The battle's log: one Line for each call of Showdown's `add`, holding the
// parts it was called with, typed. Text is made from it elsewhere
// (showdown/log.hpp); a reader that wants ids reads the parts themselves.
//
// A Pokémon, its details and its health are kept as they were when the line
// was written, since Showdown turns them to text then.

#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include <cstring>
#include <type_traits>

#include "battle.hpp"

namespace sv {

struct Part {
  enum class Kind : uint8_t {
    Text,       // a literal of Showdown's source
    Number,
    Side,       // `p1`
    SideName,   // a side as text: `p1: Name`
    Player,     // the player's name
    PlayerSays, // the player's name and then a literal, in one field
    Pokemon,    // `p1a: Name` when active, `p1: Name` when not
    Slot,       // `p1a`
    Details,    // getFullDetails: details and health, split by viewer
    DetailsOnly, // Pokemon.details with `, tera:Type`, as detailschange writes it
    PokeDetails, // the details a team preview shows
    Health,     // getHealth: split by viewer
    Ability,    // an ability's name
    Move,       // a move's name
    Item,       // an item's name
    Species,    // a species' name
    Type,       // a type's name
    Types,      // types joined with `/`
    Stat,       // a boost's id: `atk`
    Status,     // a status's id: `brn`
    Fullname,   // an effect's full name: `move: Wrap`, `ability: Static`, `Wrap`
    Name,       // an effect's name: `Wrap`
    Id,         // an effect's id: `wrap`
    Nickname,   // a Pokémon's name alone (`pokemon.name`): `Name`
  } kind = Kind::Text;
  // What is written before the part, in the same field: `[from] `, `[of] `,
  // `[move] ` and so on. A literal of the source.
  uint8_t prefix_length = 0, suffix_length = 0;
  const char* prefix = nullptr;
  const char* suffix = nullptr; // and after it
  bool active = false;                // Pokemon; the side of PlayerSays
  bool shiny = false;                 // Details
  Condition status = Condition::None; // Details, Health
  uint8_t level = 0;                  // Details
  Gender gender = Gender::None;       // Details
  EffectKind effect_kind = EffectKind::Move; // Fullname, Name, Id
  Type tera = Type::None;             // Details: the type it has terastallized into
  uint32_t length = 0;                // Text, PlayerSays: of the text
  union Big {
    const char* chars = nullptr; // Text, PlayerSays
    int32_t number;              // Number, Side, SideName, Player
    struct Who {
      Ref pokemon;  // the Pokémon itself: its side and slot, and whose health it is
      Ref shown;    // the Pokémon whose name is written (its Illusion, or itself)
      Species species;
      uint16_t hp, maxhp;
    } who;       // Pokemon, Slot, Details, Health
    uint16_t id; // an ability, move, item, species, type, stat, status or effect
    TypeList types;
  } big;

  constexpr std::string_view text() const { return {big.chars, length}; }
  constexpr std::string_view prefix_text() const { return {prefix, prefix_length}; }
  constexpr std::string_view suffix_text() const { return {suffix, suffix_length}; }
  constexpr int32_t number() const { return big.number; }
  constexpr Ref pokemon() const { return big.who.pokemon; }
  constexpr Ref shown() const { return big.who.shown; }
  constexpr Species species() const { return big.who.species; }
  constexpr uint16_t hp() const { return big.who.hp; }
  constexpr uint16_t maxhp() const { return big.who.maxhp; }
  constexpr uint16_t id() const { return big.id; }
};

// A line's parts. The most Showdown writes is a `move` line that every
// attribute was added to. More than this is refused, not written past the end.
inline constexpr int LINE_PARTS = 12;

struct Line {
  // Only the first `n` are written, and only they are copied: a line has
  // room for twelve parts and most have three or four.
  union {
    std::array<Part, LINE_PARTS> parts;
  };
  uint8_t n = 0;
  // addSplit(side, secret) with no shared line: this side is sent the line
  // and the others an empty one. -1: an ordinary line.
  int8_t secret_side = -1;
  bool removed = false; // attrLastMove('[still]') took an `-anim` line out
  Line() {}
  Line(const Line& o) : n(o.n), secret_side(o.secret_side), removed(o.removed) {
    std::memcpy(static_cast<void*>(&parts), &o.parts, size_t(n) * sizeof(Part));
  }
  Line& operator=(const Line& o) {
    n = o.n, secret_side = o.secret_side, removed = o.removed;
    std::memcpy(static_cast<void*>(&parts), &o.parts, size_t(n) * sizeof(Part));
    return *this;
  }
};
static_assert(std::is_trivially_copyable_v<Part>);

namespace part {
constexpr Part text(std::string_view t) {
  Part p;
  p.kind = Part::Kind::Text, p.length = uint32_t(t.size()), p.big.chars = t.data();
  return p;
}
constexpr Part of_number(Part::Kind kind, int32_t v) {
  Part p;
  p.kind = kind, p.big.number = v;
  return p;
}
constexpr Part of_id(Part::Kind kind, uint16_t id, EffectKind effect_kind = EffectKind::Move) {
  Part p;
  p.kind = kind, p.effect_kind = effect_kind, p.big.id = id;
  return p;
}
// A part with a literal written before it in the same field.
constexpr Part tagged(std::string_view prefix, Part p) {
  p.prefix = prefix.data(), p.prefix_length = uint8_t(prefix.size());
  return p;
}
// A part between two literals, in one field: a hint that names a move.
constexpr Part between(std::string_view prefix, Part p, std::string_view suffix) {
  p.prefix = prefix.data(), p.prefix_length = uint8_t(prefix.size());
  p.suffix = suffix.data(), p.suffix_length = uint8_t(suffix.size());
  return p;
}
constexpr Part number(int32_t v) { return of_number(Part::Kind::Number, v); }
constexpr Part side(int s) { return of_number(Part::Kind::Side, s); }
constexpr Part player(int s) { return of_number(Part::Kind::Player, s); }
constexpr Part player_says(int s, std::string_view t) {
  Part p = text(t);
  p.kind = Part::Kind::PlayerSays;
  p.active = s != 0;
  return p;
}
constexpr Part side_name(int s) { return of_number(Part::Kind::SideName, s); }
constexpr Part ability(Ability a) { return of_id(Part::Kind::Ability, uint16_t(a)); }
constexpr Part move(sv::Move m) { return of_id(Part::Kind::Move, uint16_t(m)); }
constexpr Part item(sv::Item i) { return of_id(Part::Kind::Item, uint16_t(i)); }
constexpr Part species(sv::Species s) { return of_id(Part::Kind::Species, uint16_t(s)); }
constexpr Part type(sv::Type t) { return of_id(Part::Kind::Type, uint16_t(t)); }
constexpr Part types(const TypeList& t) {
  Part p;
  p.kind = Part::Kind::Types, p.big.types = t;
  return p;
}
constexpr Part stat(int boost_id) { return of_id(Part::Kind::Stat, uint16_t(boost_id)); }
constexpr Part status(Condition c) { return of_id(Part::Kind::Status, uint16_t(c)); }
constexpr Part fullname(Effect e) { return of_id(Part::Kind::Fullname, e.id, e.kind); }
constexpr Part name(Effect e) { return of_id(Part::Kind::Name, e.id, e.kind); }
constexpr Part id(Effect e) { return of_id(Part::Kind::Id, e.id, e.kind); }
// `[from] ${effect.fullname}`.
constexpr Part from(Effect e) { return tagged("[from] ", fullname(e)); }
constexpr Part from(Ability a) { return from(effect(a)); }
constexpr Part from(sv::Item i) { return from(effect(i)); }
constexpr Part from(sv::Move m) { return from(effect(m)); }
constexpr Part from(Condition c) { return from(effect(c)); }
// `ability: Name`, `item: Name`, `move: Name`.
constexpr Part ability_fullname(Ability a) { return fullname(effect(a)); }
constexpr Part item_fullname(sv::Item i) { return fullname(effect(i)); }
constexpr Part move_fullname(sv::Move m) { return fullname(effect(m)); }

// Showdown's `${pokemon}`.
inline Part pokemon(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  Part out;
  out.kind = Part::Kind::Pokemon, out.active = p.is_active;
  out.big.who = {r, p.illusion ? p.illusion : r, Species::None, 0, 0};
  return out;
}
// `pokemon.name`: the Pokémon's own name, whatever it is disguised as.
inline Part nickname(Ref r) {
  Part out;
  out.kind = Part::Kind::Nickname;
  out.big.who = {r, r, Species::None, 0, 0};
  return out;
}
// `[of] ${pokemon}`.
inline Part of(const Battle& b, Ref r) { return tagged("[of] ", pokemon(b, r)); }
// A Pokémon's slot: `p1a`.
inline Part slot(Ref r) {
  Part out;
  out.kind = Part::Kind::Slot;
  out.big.who = {r, r, Species::None, 0, 0};
  return out;
}
inline Part health(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  Part out;
  out.kind = Part::Kind::Health, out.status = p.status;
  out.big.who = {r, r, Species::None, p.hp, p.maxhp};
  return out;
}
// Pokemon.getFullDetails: the details (those of its Illusion, if it has one,
// at its own level) and the health.
inline Part details(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  const Pokemon& seen = p.illusion ? b.at(p.illusion) : p;
  Part out;
  out.kind = Part::Kind::Details, out.shiny = seen.set.shiny, out.status = p.status;
  // Under Illusion Level Mod the level shown is that of the disguise.
  out.level = p.illusion && b.format_data().illusion_level_mod ? seen.level : p.level;
  out.gender = seen.gender, out.tera = p.terastallized;
  // An Illusion's details are made anew from its species as it is now.
  out.big.who = {r, p.illusion ? p.illusion : r, p.illusion ? seen.species : p.details_species, p.hp, p.maxhp};
  return out;
}
// Pokemon.details as a team preview shows it.
inline Part poke_details(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  Part out;
  out.kind = Part::Kind::PokeDetails, out.shiny = p.set.shiny;
  out.level = p.level, out.gender = p.gender;
  out.big.who = {r, r, p.details_species, 0, 0};
  return out;
}
// `(this.illusion || this).details`, with the Tera type: what detailschange writes.
inline Part details_only(const Battle& b, Ref r) {
  const Pokemon& p = b.at(r);
  const Pokemon& seen = p.illusion ? b.at(p.illusion) : p;
  Part out;
  out.kind = Part::Kind::DetailsOnly, out.shiny = seen.set.shiny;
  out.level = seen.level, out.gender = seen.gender, out.tera = p.terastallized;
  out.big.who = {r, r, seen.details_species, 0, 0};
  return out;
}
} // namespace part

// A draw as tools/trace.cjs records it: random(from, to), -1 for an argument
// not given.
struct Draw {
  int32_t from, to;
  uint32_t result;
  uint32_t log_lines; // how many lines Showdown's log held when it was made
};

// What the engine writes besides the state. `draws` is for the tests, which
// compare every draw with Showdown's; it is null otherwise.
struct Out {
  std::vector<Line> log;
  uint32_t log_lines = 0;      // as Showdown counts them: a split line is three
  int32_t last_move_line = -1; // Battle.lastMoveLine: the `move` line a later attribute is added to
  std::vector<Draw>* draws = nullptr;
  // The log is not kept: nothing is written to it, and what its lines would
  // have been made of is not made. The battle is played the same, draw for
  // draw; a search that plays games out and reads only the battle sets this.
  // (The count of lines a draw is recorded with is then not kept either.)
  bool quiet = false;
};

// Battle.random(n) and Battle.random(m, n) (battle.ts:347), which
// randomChance, sample and shuffle draw through.
inline uint32_t random(Battle& b, Out& out, uint32_t n) {
  const uint32_t result = b.prng.random(n);
  if (out.draws) out.draws->push_back({int32_t(n), -1, result, out.log_lines});
  return result;
}
inline uint32_t random(Battle& b, Out& out, uint32_t from, uint32_t to) {
  const uint32_t result = b.prng.random(from, to);
  if (out.draws) out.draws->push_back({int32_t(from), int32_t(to), result, out.log_lines});
  return result;
}

} // namespace sv
