// Handlers of the abilities (data/abilities.ts), from `limber` to `protosynthesis`
// by id. docs/PORTING.md says how a handler here reads against Showdown's.

#pragma once

#include "../actions.hpp"

namespace sv {

// --- magnetpull ---
SV_HANDLER(Ability, MagnetPull, onFoeTrapPokemon) {
  // pokemon.isAdjacent(holder): in singles, any two that have not fainted.
  const Ref pokemon = t.pokemon;
  if (has_type(c, pokemon, Type::Steel) && !mon(c, pokemon).fainted && !mon(c, holder(c)).fainted) try_trap(c, pokemon, true);
  return relay::undefined;
}
SV_HANDLER(Ability, MagnetPull, onFoeMaybeTrapPokemon) {
  // onFoeMaybeTrapPokemon(pokemon, source). The turn's end also asks this
  // of every ability the foe's species could have, with no state of its own.
  const Ref pokemon = t.pokemon;
  const Ref src = source ? source : holder(c);
  if (!src || mon(c, pokemon).fainted || mon(c, src).fainted) return relay::undefined;
  if (!mon(c, pokemon).known_type || has_type(c, pokemon, Type::Steel)) mon(c, pokemon).maybe_trapped = true;
  return relay::undefined;
}

// --- naturalcure ---
SV_HANDLER(Ability, NaturalCure, onCheckShow) {
  // With one Pokémon a side there is nothing to hide: `side.active.length === 1`.
  return relay::undefined;
}
SV_HANDLER(Ability, NaturalCure, onSwitchOut) {
  const Ref pokemon = t.pokemon;
  Pokemon& p = mon(c, pokemon);
  if (p.status == Condition::None) return relay::undefined;
  if (p.show_cure < 0) p.show_cure = 1;
  if (p.show_cure > 0) {
    add(c, {part::text("-curestatus"), part::pokemon(c.b, pokemon), part::status(p.status), part::text("[from] ability: Natural Cure"),
            part::text("[silent]")});
  }
  clear_status(c, pokemon);
  if (p.show_cure <= 0) p.show_cure = -1;
  return relay::undefined;
}

} // namespace sv
