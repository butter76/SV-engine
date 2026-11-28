// Showdown's handlers, ported one for one: a function is the callback of the
// same effect and name in Showdown's data (the checklist of
// tools/dump_dex.cjs), written with SV_HANDLER, which also registers it. A
// handler not yet ported, or a branch that needs something the engine does
// not have, stops the battle with Unported and says what.
//
// How a handler reads against Showdown's:
//   - `t` is the event's target (t.pokemon, or t.side), `source` its source
//     and `source_effect` its effect; `value` is the relay variable, when the
//     event has one. Showdown's parameter names vary (an onBasePower takes
//     `(basePower, attacker, defender, move)`: value, t.pokemon, source).
//   - `c.effect` and `c.effect_state` are `this.effect` and
//     `this.effectState`; `holder(c)` is `this.effectState.target`.
//   - `*c.event.move` is the move in use, when the event's effect is a move.
//   - Returning relay::undefined is returning nothing.

#pragma once

#include "actions.hpp"

#include "callbacks/rules.hpp"
#include "callbacks/conditions.hpp"
