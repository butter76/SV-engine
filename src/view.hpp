// The log as one player is sent it.
//
// The engine's log is omniscient: a Line names a Pokémon by its place in its
// team and holds its HP as it is. Showdown sends each player their own
// channel of it (Battle.addSplit, and extractChannelMessages in
// sim/battle.ts): their own Pokémon's HP as numbers and the other side's as a
// share, and of a line written for one side alone, an empty line to the other.
//
// A View makes that channel, as Lines. One of them holds only what its player
// is shown, so that whatever reads it cannot learn more:
//
//   - a Pokémon of the other side is its number, the order in which the log
//     first named that side's Pokémon to this player, in place of its index
//     in its team. One under an Illusion is the Pokémon it is shown as;
//   - the other side's health is what the text would say: out of 100, which
//     from Gen 7 on Showdown writes with or without the HP Percentage Mod;
//   - of the other side's team preview, a species whose forms the preview
//     does not tell apart is its base species, and none has a number: a
//     `poke` line names nobody.
//
// The player's own Pokémon are as the engine has them. showdown/text.hpp's
// `line_text` writes a View's line as Showdown's text when it is asked for
// the secret half: every number in the line is by then the one to write.

#pragma once

#include <array>
#include <cstdint>

#include "battle.hpp"
#include "log.hpp"

namespace sv {

struct View {
  uint8_t side = 0;
  // Of the other side's Pokémon, by its index in its team: its number, or -1
  // while the log has not named it. And the index of each number.
  std::array<int8_t, TEAM_SIZE> number{-1, -1, -1, -1, -1, -1};
  std::array<uint8_t, TEAM_SIZE> index{};
  uint8_t seen = 0;

  explicit constexpr View(int s) : side(uint8_t(s)) {}

  // The other side's Pokémon as this player knows it.
  constexpr Ref shown(Ref r) {
    if (r.side == side || !r) return r;
    if (number[r.index] < 0) {
      number[r.index] = int8_t(seen);
      index[seen++] = r.index;
    }
    return {r.side, uint8_t(number[r.index])};
  }

  // getHealth (pokemon.ts:2082) for a side that is not the Pokémon's own: a
  // percentage rounded up, and 99 when not full.
  static constexpr void shown_health(Part::Big::Who& who) {
    if (who.hp) {
      int percentage = (100 * who.hp + who.maxhp - 1) / who.maxhp;
      if (percentage == 100 && who.hp < who.maxhp) percentage = 99;
      who.hp = uint16_t(percentage);
    }
    who.maxhp = 100;
  }

  // What a team preview shows of a species (the Team Preview rule's
  // onTeamPreview, data/rulesets.ts:644): of those whose forms it writes as
  // `-*`, Gen 9 has these with more than one.
  static constexpr Species previewed(Species s) {
    const Species base = data(s).base_species;
    return base == Species::Greninja || base == Species::Urshifu || base == Species::Dudunsparce ? base : s;
  }

  // `in` as this player is sent it. False for a line the player is not sent:
  // one written for the other side alone, in whose place Showdown sends an
  // empty line, and one that was taken out of the log again.
  bool line(const Line& in, Line& out) {
    if (in.removed || (in.secret_side >= 0 && in.secret_side != side)) return false;
    out = in;
    out.secret_side = -1;
    // Who the line shows a Pokémon as: a part that names it or gives its
    // details knows of its Illusion, and one that gives its health does not.
    const auto disguise = [&](Ref r) {
      for (int i = 0; i < in.n; i++) {
        const Part& p = in.parts[size_t(i)];
        if ((p.kind == Part::Kind::Pokemon || p.kind == Part::Kind::Details) && p.big.who.pokemon == r) return p.big.who.shown;
      }
      return r;
    };
    for (int i = 0; i < out.n; i++) {
      Part& p = out.parts[size_t(i)];
      switch (p.kind) {
      case Part::Kind::Pokemon:
      case Part::Kind::Details:
      case Part::Kind::DetailsOnly:
      case Part::Kind::Health: {
        Part::Big::Who& who = p.big.who;
        if (who.pokemon.side == side) break;
        if (p.kind == Part::Kind::Details || p.kind == Part::Kind::Health) shown_health(who);
        who.pokemon = who.shown = shown(disguise(who.pokemon));
        break;
      }
      case Part::Kind::Nickname: {
        // A name alone (Wish's `[wisher]`): of a Pokémon the log has named.
        Part::Big::Who& who = p.big.who;
        if (who.pokemon.side != side) who.pokemon = who.shown = shown(who.pokemon);
        break;
      }
      case Part::Kind::Slot:
      case Part::Kind::PokeDetails: {
        Part::Big::Who& who = p.big.who;
        if (who.pokemon.side == side) break;
        if (p.kind == Part::Kind::PokeDetails) who.species = previewed(who.species);
        who.pokemon = who.shown = Ref{who.pokemon.side};
        break;
      }
      default: break;
      }
    }
    return true;
  }
};

} // namespace sv
