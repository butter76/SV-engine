# Porting a handler

Every callback of Showdown's data that a Gen 9 singles battle can run is a
function in `src/callbacks/`, written with `SV_HANDLER`. This says how one
reads against the Showdown function it ports. The bar is the project's: the
same draws in the same order, the same log lines, the same requests, bugs
included. **Read the source; do not write from memory of how the game works.**

## Finding the work

```
export SHOWDOWN=/path/to/pokemon-showdown   # a built checkout of the pinned commit
node tools/dump_dex.cjs                     # build/dex/: the data and the checklist
node tools/gen_tables.cjs                   # src/data/ (already committed) and build/dex/idents.json
node tools/unported.cjs                     # what is left, by kind
node tools/unported.cjs --batch ability adaptability emergencyexit   # one batch, with what is left of each
node tools/unported.cjs --show intimidate stealthrock                # Showdown's source, and the SV_HANDLER line for each
```

`--show` prints, for each callback, the exact `SV_HANDLER(Kind, Ident, name)`
to write it under. A condition that a move, an ability or an item carries
(`condition: {...}` in Showdown's data) is `SV_HANDLER(Condition, Ident, name)`
with the carrier's name: Reflect's `condition.onAnyModifyDamage` is
`SV_HANDLER(Condition, Reflect, onAnyModifyDamage)`. A handler nested in a
move's `secondary` or `self` is the move's `secondaryOnHit` or `selfOnHit`; an
item's `fling.effect` is its `flingEffect`. A name Showdown has no handler
under does not compile.

The sim itself is in `$SHOWDOWN/sim/*.ts` and the data in `$SHOWDOWN/data/`.
`src/core.hpp` declares every engine function, named for the Showdown
function it ports; `src/callbacks/conditions.hpp` has about a hundred ported
handlers to read as examples.

## The shape of a handler

```cpp
SV_HANDLER(Ability, Intimidate, onStart) {
  ...
  return relay::undefined;
}
```

It is `Relay (Ctx& c, Relay value, Subject t, Ref source, Effect source_effect)`.

| Showdown | Here |
|---|---|
| the relay variable (first parameter, when the event has one) | `value` |
| the event's target (the first parameter after it) | `t` — `t.pokemon` (a `Ref`), or `t.side` for a side |
| the event's source | `source` (a `Ref`; empty for none) |
| the event's effect | `source_effect` (an `Effect`), and `*c.event.move` when it is a move in use |
| `this.effect`, `this.effectState` | `c.effect`, `*c.effect_state` |
| `this.effectState.target` | `holder(c)` |
| `this.activeMove`, `activePokemon`, `activeTarget` | `c.active_move` (may be null), `c.active_pokemon`, `c.active_target` |
| `pokemon.x` | `mon(c, ref).x`, in snake_case (`src/battle.hpp`) |
| `this.field`, `side` | `c.b.field`, `c.b.sides[ref.side]` |

**Showdown's parameter names lie about position.** `onBasePower(basePower,
attacker, defender, move)` is `(value, t.pokemon, source, *c.event.move)`.
`onModifyMove(move, pokemon, target)` is `(*c.event.move, t.pokemon, source)`.
`onSourceModifyDamage(damage, source, target, move)` has the same order as
`onModifyDamage`: the `Source` prefix says who *holds* the handler (use
`holder(c)`), not who the arguments are. When in doubt, find the `runEvent` or
`singleEvent` call in `sim/` and read its arguments: target, source, effect,
relay.

A few events carry what a `Relay` cannot:

- `onEffectiveness(typeMod, target, type, move)`: the type is `c.event_type`.
- `onNegateImmunity(pokemon, type)`: the type is `value.type()`.
- `onModifySecondaries(secondaries)`: the list is `*c.secondaries`; filter it
  in place (set `n`) and return `relay::undefined`.
- `onType(types, pokemon)`: `value.types()`; return `relay::types(...)`.
- `onImmunity(type, pokemon)`, `onSetStatus(status, ...)`,
  `onTryAddVolatile(status, ...)`: `value.effect().condition()`.
- `onTakeItem(item, ...)`, `onTryEatItem`, `onEatItem`, `onAfterUseItem`,
  `onSetAbility(ability, ...)`: `value.effect().item()` / `.ability()`.
- `onSetWeather(target, source, weather)`: the weather is `source_effect`.
- `onLockMove`, `onOverrideAction`: return `relay::move(m)`.

Callbacks Showdown calls directly, not as events, keep the caller's context:

| Showdown | `t.pokemon` | `source` | returns |
|---|---|---|---|
| `basePowerCallback(pokemon, target, move)` | the user | the target | `relay::number(bp)` |
| `damageCallback(pokemon, target)` | the user | the target | a number, or `relay::no` / `relay::null` |
| `beforeMoveCallback(pokemon, target, move)` | the user | the target | truthy to stop the move |
| `beforeTurnCallback(pokemon, target)`, `priorityChargeCallback(pokemon)` | the user | the target | nothing |
| `durationCallback(target, source, effect)` | the target | the source | `relay::number(turns)` |

## What a handler returns

| Showdown | Here |
|---|---|
| nothing, `return;` | `relay::undefined` |
| `false`, `true`, `null` | `relay::no`, `relay::yes`, `relay::null` |
| `this.NOT_FAIL` (`''`) | `relay::not_fail` |
| `this.HIT_SUBSTITUTE` (`0`), a number | `relay::number(n)` |
| `return this.chainModify(x)` | `chain_modify(c, x); return relay::undefined;` |
| `return this.chainModify([n, d])` | `chain_modify(c, n, d); ...` |
| a boosts table, a list of types, a move's id | `relay::boosts(b)`, `relay::types(l)`, `relay::move(m)` |

A constant handler (`onTryHit: false`, `onFractionalPriority: -0.1`,
`onLockMove: 'rollout'`) is a handler that returns the constant.

**An object the handler changes in place has to be returned.** Showdown's
`onTryBoost(boost, ...) { delete boost.atk; }` changes the caller's table;
here `value` is a copy, so: `SparseBoosts b = value.boosts(); b.remove(ATK);
return relay::boosts(b);`. The move is the exception: `*c.event.move` is the
move itself, and changing it changes it.

## Engine functions

Named for Showdown's, in snake_case, with the context first: `this.damage(x)`
is `damage(c, x)`, `pokemon.addVolatile('confusion')` is `add_volatile(c,
pokemon, Condition::Confusion)`, `target.side.addSideCondition(...)` is
`add_side_condition(c, target.side, ...)`. As in Showdown, a target, source or
effect left out is taken from the event in progress; an empty `Ref{}` or
`Effect{}` means "left out".

- Results that Showdown tests for more than truth come back as a `Relay`
  (`.truthy()`, `.is_false()`, `.is_null()`, `.is_number()`, `.number`).
- `this.random(n)`, `this.random(a, b)`, `this.randomChance(a, b)`,
  `this.sample(list)` are `random(c, n)`, `random(c, a, b)`,
  `random_chance(c, a, b)`, `sample(c, array)`. **Every one draws**, a sample
  of one item included; make each draw Showdown makes, in its order, and no
  other.
- `this.debug(...)` writes nothing in this format. Leave it out.
- Numbers are JavaScript's: `double`, `std::floor`, `std::round`, and
  `trunc(x)` for `this.trunc` (`trunc(x, 16)` for sixteen bits). `this.modify(v,
  n)` is `modify(v, n)`; `this.modify(v, [n, d])` is `modify(v, n, d)`;
  `this.clampIntRange(v, 1)` is `clamp_min(v, 1)`.
- `this.effectState.x` is `c.effect_state->x` with the name in snake_case.
  `EffectState` (`src/battle.hpp`) has a field for every name Gen 9 uses; if
  one is missing, add it at the end of the struct's handler section.
- `pokemon.volatiles['x']` is `volatile_state(c.b, pokemon, Condition::X)`
  (null if absent), `has_volatile(c.b, pokemon, Condition::X)`;
  `delete pokemon.volatiles['x']` is `delete_volatile(c, pokemon, ...)`, which
  runs no End event, unlike `remove_volatile`.
- Ids: `Move::`, `Ability::`, `Item::`, `Species::`, `Type::` are named from
  Showdown's display names (`Move::StealthRock`); `Condition::` from the
  carrier's display name (`Condition::StealthRock`), or for a standalone
  condition from its id (`Condition::Twoturnmove`, `Condition::Sunnyday`).
  `condition_of(move)` gives the condition with a move's id. Something not in
  Gen 9 has no name here: compare ids as text (`id_of(move.id) == "skydrop"`)
  or leave the branch out with a comment saying why it cannot be reached.
- The data is `data(Move::X)`, `data(Item::X)` and so on (`src/data.hpp`).
- In singles `pokemon.side.foe.active[0]` is `foe_active(c.b, pokemon)`;
  `pokemon.foes()` and `pokemon.adjacentFoes()` are that Pokémon if it has HP
  (`ally_with_hp(c.b, pokemon.side ^ 1)`); `pokemon.allies()` and
  `adjacentAllies()` are empty; `pokemon.alliesAndSelf()` is the Pokémon
  itself if it has HP; `this.getAllActive()` is `all_active(c.b, array)`,
  p1's first, without the fainted.
- `side.pokemon` in its order is `index_at(side, position)` for each position.

## The log

`this.add(a, b, c)` is `add(c, {part, part, part})`, each part typed
(`src/log.hpp`):

| Showdown writes | Part |
|---|---|
| a literal | `part::text("-activate")` |
| a Pokémon (`pokemon`, `` `${pokemon}` ``) | `part::pokemon(c.b, ref)` |
| `pokemon.getHealth`, `pokemon.getFullDetails` | `part::health(c.b, ref)`, `part::details(c.b, ref)` |
| a number | `part::number(n)` |
| `move.name`, `ability.name`, `item.name`, a species' or type's name | `part::move(m)`, `part::ability(a)`, `part::item(i)`, `part::species(s)`, `part::type(t)` |
| `effect.fullname` (`move: X`, `ability: X`, `item: X`, or a condition's name) | `part::fullname(e)` |
| `effect.name`, `effect.id` | `part::name(e)`, `part::id(e)` |
| `'[from] ' + effect.fullname` | `part::from(e)` |
| `` `[of] ${pokemon}` `` | `part::of(c.b, ref)` |
| `'[move] ' + move.name` and the like | `part::tagged("[move] ", part::move(m))` |
| text around a name in one field | `part::between("before ", part::move(m), " after")` |

A part is one `|`-separated field. An effect or a move passed to `add` as an
object is written as its **name**. Literals that happen to name an effect
(`'ability: Static'`) can stay literals. `this.addMove`, `this.attrLastMove`
and `this.hint` are `add_move`, `attr_last_move` and `hint`.

## Not everything can happen

Singles has no ally, no redirection and no spread. Port a handler whole all
the same when it is simple; where a branch needs what singles never has (a
second active Pokémon), say so in a comment and leave it out, or call
`unported("what")` if you are not sure it cannot be reached: a stop is
counted and found, a silent wrong answer is not.

Megas, Z-Moves, Dynamax and anything Showdown marks nonstandard in Gen 9 are
not in the tables; a branch for them is left out the same way.

## Testing

```
tools/cc.sh                                           # build/replay, from the working tree
node tools/unported.cjs --ported build/ported.json    # what teams can now be made of
node tools/unported.cjs --batch item abilityshield grepaberry build/focus.json
node tools/trace.cjs --teams random --only build/ported.json --focus build/focus.json --games 300 --out build/t.trace
REPLAY_CONTEXT=1 REPLAY_COVERAGE=build/cov.txt ./build/replay build/t.trace
```

`replay` compares every draw (arguments, result, and how many log lines had
been written), every choice, every log line and every request with what
Showdown recorded, and prints the first difference of each game; with
`REPLAY_CONTEXT` it prints what each side has next. `--sites 1` on the
recorder names the Showdown function behind each draw. `--first K --games 1`
records game K alone. A game that reaches something not ported **stops**,
named by what stopped it; that is not a failure, and not a match either.

Done means: no game differs, and every handler of the batch ran at least once
in games that matched (`build/cov.txt` lists `kind id callback count`;
`node tools/unported.cjs --uncovered build/cov.txt item abilityshield grepaberry`
lists the batch's handlers that did not run). A
handler the random games do not reach needs a game made to reach it: a team
file under `tests/teams/` (Showdown's export text, teams separated by
`=== name ===` lines) and `--teams tests/teams/DIR`.
