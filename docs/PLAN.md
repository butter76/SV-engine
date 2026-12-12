# Plan

A Gen 9 singles battle engine in C++ that is a port of Pokémon Showdown at
commit `a78551b070769eb22e5261bb220d21153bf5788c` (2026-11-09, the commit
ADV-engine follows for Gen 3). Given the same seed, teams and choices it must
make the same random draws in the same order and write the same log and the
same requests, bugs included.

It is the sibling of ADV-engine and keeps that project's shape: Showdown's
structure function for function, data generated from Showdown, callbacks
written by hand against a checklist, and recorded Showdown games replayed
line by line as the test.

Status (2026-11-28): every callback a Gen 9 singles battle can run is ported
(1,573 of the checklist's 1,583; the ten left belong to Dynamax, a Z-Move's
effect and Silvally). Of 1,266,000 fresh games recorded from Showdown and
checked against the last commit of the engine, every one matched to the end:
each draw, each log line, each request, each refused choice. The runs before
them found one game in about 300,000 that differed, each of which is fixed
and kept as a test.

2026-12-12: `[Gen 9] Random Battle` is the engine's second format, and
Showdown's generator of its teams is ported (`src/random_teams.hpp`): of
2,620,000 seeds it made the team Showdown made of every one, and 233,000
fresh games under the format matched to the end, 40,000 of them from the
players' seeds alone.

## What has to be ported

From the pinned Showdown (`tools/dump_dex.cjs`, the checklist in
`build/dex/callbacks.json`):

| | Entries | With handlers | Handlers | Distinct lines |
|---|---|---|---|---|
| Moves | 689 | 287 | 597 | 3,711 |
| Abilities | 311 | 300 | 502 | 3,276 |
| Items | 249 | 170 | 317 | 1,233 |
| Conditions | 45 | 44 | 152 | 942 |
| Formats and rules (`gen9ou`, `gen9randombattle`) | 24 | 16 | 19 | 161 |
| The simulator's core (all generations, doubles included) | | | | about 10,000 |

- **Gen 9 is Showdown's base data.** No mod is resolved, as Gen 3's had to
  be; what `sim/` and `data/` say is what runs.
- **A constant can stand where a function does** (`onTryHit: false`,
  `onFractionalPriority: -0.1`, `onLockMove: 'rollout'`): 35 of the handlers.
  Two events' names end in `Priority`, so `onFractionalPriority` and
  `onModifyPriority` are handlers, not ranks of handlers named `onFractional`
  and `onModify`.
- **Scope leaks, and the tables follow it.** Things outside "what Showdown
  does not mark nonstandard" that a Gen 9 battle still reaches:
  - conditions that moves in scope bring about though the move that carries
    them is not (Psychic Noise gives the volatile of Heal Block): ten, found
    by looking up every id the sources use as a volatile or the like;
  - the four moves marked Unobtainable that Metronome still calls (Cut, Hold
    Back, Burn Up, Corrosive Gas);
  - conditions Showdown makes up by name where it needs an effect (the
    crash of High Jump Kick is from `highjumpkick`, Steel Beam's recoil from
    `steelbeam`, a confused Pokémon's hit from a move `confused`);
  - `recharge`, the move a Pokémon is locked into the turn after Hyper Beam,
    which is in no table of Showdown's;
  - the ability `No Ability`.

## Scope

- **Two formats** (`FORMATS`, picked by `Battle::format` before the battle
  is made; `Stream::start` takes it, and `FORMAT_OU` is what it is given no
  other):
  - **`[Gen 9] OU`** (`gen9ou`): Team Preview, HP Percentage Mod, Cancel Mod,
    the Endless Battle Clause, Terastallization. It has no Sleep Clause Mod:
    its Sleep Moves Clause is the validator's.
  - **`[Gen 9] Random Battle`** (`gen9randombattle`): no Team Preview (the
    first Pokémon of each team leads), HP Percentage Mod, Cancel Mod, Sleep
    Clause Mod (a second foe is not put to sleep while one sleeps by the
    side's doing) and Illusion Level Mod (an Illusion shows the level of what
    it is disguised as), and no Endless Battle Clause.

  No team is validated: a battle takes any team, legal or not, under either
  format, as Showdown's simulator does once it is past the validator.
- **Random Battle's teams are made here** (`random_battle::random_team`,
  `src/random_teams.hpp`): Showdown's `RandomTeams.randomTeam` for Gen 9
  singles, function for function, drawing from a generator of its own as
  Showdown's does (the player's seed), so that a seed gives the team it
  gives there. The sets (`sets.json`, 509 species) and the generator's own
  lists of moves and species are generated into `src/data/random_sets.inc`.
  What the generator has for doubles, for Monotype and the like, and for
  other generations is left out.
- **Singles.** One active Pokémon a side. Where Showdown keeps a list of
  targets the engine keeps one; redirection, spread damage and allies do not
  exist.
- **What Gen 9 has.** Every species, move, ability and item that Showdown
  does not mark nonstandard in Gen 9, the cosmetic forms, and every condition
  those can bring about. So no Mega Evolution, no Z-Moves and no Dynamax,
  which Scarlet and Violet lack: their data is not in the tables.
- **Not `[Gen 9] Custom Game`.** That format is a debug format: it writes a
  log line for every `debug()` call in Showdown's source and replaces
  `trunc` with `Math.trunc`. Teams of anything are played under `gen9ou`
  instead, as ADV-engine plays them under `gen3ou`.
- **Levels stop at 100**, teams at six Pokémon and sets at four moves.

## Design

1. **The structure is Showdown's.** A queue of actions, `runEvent`,
   `singleEvent`, `fieldEvent` and `eachEvent`, the hit steps of
   `trySpreadMoveHit`, and one function per Showdown callback. Each function
   is named for the one it ports (`src/core.hpp` lists them).
2. **Data is generated, callbacks are written by hand.** The tables in
   `src/data/` come from `tools/gen_tables.cjs`, which stops on a field it
   has no place for. The checklist (`tools/dump_dex.cjs`,
   `tools/unported.cjs`) names every callback a battle can run; each is a
   `SV_HANDLER` under `src/callbacks/`, and a name Showdown has no handler
   under does not compile. `docs/PORTING.md` says how one is written.
3. **Gathering is in Showdown's order**: status, volatiles in the order they
   were added, ability, item, species, slot conditions; then the prefixed
   names, the sides, the field, the format. Volatiles and side conditions
   live in ordered lists, and effects carry Showdown's `effectOrder`.
4. **Sorting is Showdown's.** `speedSort` with its selection sort and its
   shuffle of ties; a stable sort without draws for the four left-to-right
   events and for priority events.
5. **Showdown tells state objects apart by identity; the engine by a
   stamp.** A state made anew has a new stamp, so a handler gathered for a
   volatile that was removed and given again is skipped as Showdown skips it.
6. **Ability and item suppression are where Showdown has them**: in
   `runEvent` and `singleEvent`, by `ignoringAbility`, `ignoringItem` and the
   move in use (`suppressingAbility`).
7. **A move in use is an object that outlives the call that made it**
   (`battle.activeMove` still names a called move after the call returns).
   They are kept in the context of the update, until the action is over.
8. **Numbers are JavaScript's.** `double` where Showdown multiplies by a
   fraction, 32-bit truncation where it calls `trunc`, compiled with
   `-ffp-contract=off`.
9. **Both of Showdown's generators** (`src/prng.hpp`): the Gen 5 LCG that a
   `gen5,` seed selects, and the ChaCha20 stream of a `sodium,` seed, which
   is what Showdown gives a battle with no seed of its own.
10. **The battle is a plain copyable struct**: no pointers, no allocation.
    What only lives while an update runs (the event stack, the moves in use)
    is in `Ctx`.
11. **The log is typed; text is a separate formatter.** A `Line` is one call
    of Showdown's `add`, its parts kept as what they were. `src/showdown/`
    turns it, the requests and packed teams into Showdown's text, and is what
    the tests compare.
12. **An event nobody hears ends on one test.** Most of the events of a
    battle (some 60 of 67 in an update) find no handler anywhere. `Present`
    keeps, for the two Pokémon out, the sides, the field and the format, a
    bit for each callback name that something there has a handler under, and
    `run_event` first asks, in line, whether any name it would look under is
    among them: one word of the masks, whose bits are laid out so that the
    names of one event lie together (`detail::SLOTS`; the compiler refuses
    an event whose names do not). What is left is asked again where the
    event looks under each
    name (`heard_where`): paralysis has an `onModifySpe`, and the speed of
    the Pokémon across from the paralysed one does not ask it; that ends
    four in ten of the rest, and the others gather their handlers only at
    the places it names. Whether the masks still hold is one number
    compared, the count of states made. Whatever comes into play raises it
    as it comes (a Pokémon sent out, a weather, a terrain, a volatile, a
    side or slot condition, a base species changed) or says so
    (`held_written`: an ability, an item or a status, written in some two
    dozen places). What has gone out of play may still be counted, which
    costs a look and nothing else. The masks lie in the battle, so that a
    battle copied takes them along and a search that puts one battle in the
    place of another has nothing to forget; whoever writes into a battle by
    hand what brings a handler into play calls `forget_present`. A caller
    that would only make something to ask an unheard event (the 504 bytes of
    a queued move, a table of boosts, a list of types) asks `event_unheard`
    first.
13. **Every shortcut has a long way round, and a build that takes both.**
    With `SV_CHECK_MASKS` the handlers are looked for whatever the masks say
    and must not be found where they say none, nor anywhere but at the
    places they name; the masks are made anew at every event and what is
    kept must hold every bit of them; the ability, item and status of each
    Pokémon out are kept beside the key, and one that has changed under a
    key that has not is a place that wrote and did not say; the team index
    kept for each position must be the one a look through the team finds.
    The `masks_*` tests run the fixtures that way.
14. **What a handler is passed and gives back is sixteen bytes** (`Relay`),
    so it goes in registers: a number, or a table of boosts packed into a
    word, or an effect, or a list of types. A state of an effect is 120
    bytes and a battle 63 KB, three quarters of it room for volatiles and
    conditions that are not there. A search that copies battles need not
    copy that: `copy_battle` copies what is in use, some 14 KB, into a
    battle that may hold anything, and nothing reads a place past the count
    of what is in it.
15. **Text is written through a cursor** (`showdown::Cursor`) at the end of
    the string it is given, with room asked for ahead: a request is some
    hundreds of bytes stored, not as many small strings joined. A request
    lists all six Pokémon of a side, and between two requests most of them
    are as they were but in their HP and status: each one's JSON is kept
    with what it was written from (`RequestCache`), as what comes before its
    `condition` and what comes after, and copied when none of that has
    changed. The lines are each a string (`Stream::lines`), which is a
    block asked for and given back for nearly every line; with
    `Stream::joined` they go into one string that keeps its room, each ended
    by a newline.
16. **What is asked often and seldom has work to do is answered where it is
    asked.** A function that an event is in is too large for the compiler to
    put in line, and pays for its whole frame even when it returns at once.
    `run_event`, `single_event`, `resolve_faints` and `get_types` each test
    in line for the case with nothing to do (nobody hears, the effect has no
    such handler, nobody has fainted, no Type event) and call the rest. The
    stats a set gives a species are kept (`Pokemon::spread`), since
    `setSpecies` works them out again at every switch; a handler's ranks are
    worked out only where two handlers are to be put in order. Some small
    functions the compiler left out of line at its usual threshold (the
    lambda that looks at each part of a Pokémon for a handler, the making of
    a move in use, the fronts of `run_event` and `single_event` at some
    callers) are marked to be put in whatever the threshold; a build with a
    higher threshold gains nothing more.
17. **The log can be left unwritten.** A search that plays games out reads
    the battle and not the log. With `Out::quiet` no line is written, and
    since every line is written through a guard at the place it is made
    (`SV_ADD`), what the line would have been made of is not made either.
    The battle is played the same, draw for draw: no line's parts do
    anything but read, and the two that ran an event to be written run it
    before the guard.

## Testing

`tools/trace.cjs` plays seeded Showdown games through `battle.choose`, as a
client would, and records in order every draw (arguments, result, and how
many log lines were written before it), every choice as tried, and everything
Showdown sent. The engine replays a trace through `src/showdown/stream.hpp`,
which drives it as Showdown's stream is driven and writes the same lines;
`tests/replay.cpp` compares the two line by line. One comparison covers the
draws, the log text, and the requests and errors, refused choices included.

Odd games have a `gen5,` seed and even ones a `sodium,` seed. Players pick
who leads at Team Preview, and Terastallize when offered about as often as
not. Teams are of anything Gen 9 has (`--teams random`), Showdown's own
random-battle sets (`--teams randbats`), or files of exported teams; or the
players bring a seed each and no team (`--teams seeded`), Showdown makes the
teams of the seeds, and the engine must make the same ones before it plays
the same game. `--format` picks the format, `gen9ou` unless given.

A game that reaches something not ported stops, named by what stopped it,
after everything before it was compared; it is counted apart, never as a
match.

What `ctest` runs, from fixtures kept in the repository:

| Test | What it holds |
|---|---|
| `prng` | both generators on a fixed script of calls, against Showdown's own |
| `data` | the generated tables, the random-battle sets among them, against 8,984 lines of facts read from Showdown (`tests/fixtures/tables.txt`) |
| `export` | exported team text against what Showdown packs of it |
| `trace_draws` | every draw of 40 games, replayed from the seed |
| `replay_openings` | 200 games up to the first choice |
| `replay_switches` | 6 games in which both players switch whenever they can |
| `replay_random`, `replay_randbats`, `replay_ou` | 8, 6 and 4 whole games of each source of teams |
| `replay_targeted` | 40 games between the teams of `tests/teams/`, two of each directory |
| `replay_scenarios` | 32 games between the teams of `tests/teams/blocks`, two of each directory |
| `replay_wild` | 16 games of 25 turns with choices a client would not send, or sends another way, between teams of odd shapes (see below) |
| `replay_forced` | 3 of those games that are ended from outside: a forced win, a tie, a loss |
| `replay_endless` | 4 games of berry-cycling teams that the Endless Battle Clause ends: for one side, for the other, as a tie |
| `replay_regressions` | the 7 whole games that once differed |
| `replay_randombattle`, `replay_randombattle_rules`, `replay_randombattle_wild` | under `gen9randombattle`: 5 whole games of Showdown's sets; 10 games of 40 turns between the teams of `tests/teams/randombattle`, written for Sleep Clause Mod and Illusion Level Mod; 12 games of 25 turns with wild choices and teams of odd shapes |
| `replay_randombattle_seeded` | 4 whole games in which the players bring seeds and no teams: the engine makes the teams Showdown made and plays the same game |
| `random_teams` | the team generator on 1,000 seeds, half of each kind: every set and its role as Showdown's generator made them (`tests/fixtures/random-teams-1000.txt`) |
| `masks_random`, `masks_targeted`, `masks_wild`, `masks_regressions`, `masks_randombattle_rules`, `masks_randombattle_wild` | the same games with `SV_CHECK_MASKS`: no event that the masks end early had a handler |
| `quiet_random`, `quiet_targeted`, `quiet_scenarios`, `quiet_randombattle` | `Out::quiet`: the games played with the log and without are at the same place after every choice (the generator, the requests, every Pokémon's HP, status, item, boosts, volatiles and PP) |
| `joined_random`, `joined_wild`, `joined_forced`, `joined_randombattle` | `Stream::joined`: the text written into one string is the lines, each ended by a newline |
| `copy_random`, `copy_targeted`, `copy_scenarios`, `copy_randombattle` | `copy_battle`: the games played again with the battle copied out and back before every choice, over the battle of another game; every line of text the same |

`tests/teams/` holds, beside the sample OU teams, a directory of teams for
each batch of handlers: sets written so that every handler of the batch has a
game that reaches it. `REPLAY_COVERAGE=FILE` makes the checker write how often
each handler ran in games that matched, and `tools/unported.cjs --uncovered`
lists the ones that never did.

A recorder that only sends what its request offers, between two teams of six
with four moves each, leaves most of `Side.choose` and some of the battle
untried. Two switches widen it:

- `--wild N`: one choice in N is one a client would not send for its request
  or sends another way: a move or a Pokémon it may not have, by number, by id
  or by name; a move aimed at a slot (`move 1 +1`, which takes the draw of a
  random target away); `pass`, `shift`, `testfight`; a team order of any
  length, with repeats, commas, or what is no number; several choices at
  once; words Showdown does not know. The sides choose in either order, and
  a side that has chosen may choose again or `undo` before the other has.
  Once in a long while the game is ended from outside (`>forcewin`).
- `--shape 1`: teams of one to six Pokémon, sets of one to four moves, a
  species twice, nicknames (another species' name, one too long, one with
  punctuation or outside ASCII) and Poké Balls.

**What Showdown's own code never ran.** `tools/blocks.cjs` merges V8's
block counts of recorder runs and prints the blocks of Showdown's handlers
and core that no recorded game executed: the branches the traces have not
put the engine to. After 90,000 games of every kind, 430 blocks in 200 of
the moves, abilities, items and conditions in scope had not run, nearly all
of them for doubles, for species and moves Gen 9 lacks, or guards that
cannot fail. `tests/teams/blocks` has teams for the ones a singles battle
can reach (a resist berry behind a Substitute, Metronome calling a two-turn
move at a fainted target, Normalize with a future move, Fusion Bolt after
Fusion Flare, an ability-changing move against Ability Shield, a locked move
into Baneful Bunker, a theft that fails) and for forme-changing species met
by Transform, Illusion, Skill Swap and Terastallization.

`tests/teams/endless` are teams that cycle berries and heal each other, for
the Endless Battle Clause; `--choices switch` plays to the turn limit.

Beyond the fixtures, `tools/soak.cjs` records fresh games and checks them
through a pipe. The last runs, every game whole and with any choice:

| Teams | Games | Lines compared | Differing |
|---|---|---|---|
| Anything Gen 9 has, legal or not (`--teams random`) | 800,000 | 1,000,004,354 | 0 |
| The same with `--wild 5 --shape 1` | 100,000 | 66,458,986 | 0 |
| The same with `--wild 6 --shape 1` and `SV_CHECK_MASKS` | 40,000 | 26,308,092 | 0 |
| Random teams, most sets from the entries with blocks that had never run (`--focus`) | 60,000 | 95,177,340 | 0 |
| Showdown's random-battle sets (`--teams randbats`) | 100,000 | 134,802,560 | 0 |
| The sample OU teams (`tests/teams/ou`) | 40,000 | 59,047,000 | 0 |
| The sixteen directories of `tests/teams/blocks`, a quarter of the games with `--wild 6` | 126,000 | 154,767,648 | 0 |

After those the engine was gone over for speed, each step held to the engine
before it (the stored sets line for line, and 72,000 games of random choices
by the hash of their text). The faster engine was then held to Showdown
again on 524,000 fresh games, none differing: 300,000 of random teams,
100,000 with `--wild` and `--shape` (40,000 of them with `SV_CHECK_MASKS`),
60,000 of random-battle sets, 30,000 of OU teams and 34,000 of the scenario
and berry-cycling teams.

It was gone over a second time (2026-11-30), held the same way at each step
(the stored sets, and 192,000 games of random choices, 48,000 of them with
`SV_CHECK_MASKS`), and then to Showdown on 514,000 more fresh games, none
differing: 200,000 of random teams and 60,000 with `--wild` and `--shape`;
120,000 of random teams with `SV_CHECK_MASKS`, 80,000 of them with `--wild`
and `--shape`; 70,000 of random-battle sets, 20,000 of them with
`SV_CHECK_MASKS`; 30,000 of OU teams; and 34,000 of the scenario and
berry-cycling teams, all with `SV_CHECK_MASKS`.

And a third time the same day (what the compiler left out of line, the
masks' bits laid out by event, `copy_battle`), held as before and with
192,000 games of random choices played through `copy_battle`, and then to
Showdown on 444,000 fresh games, none differing: 150,000 of random teams
and 60,000 with `--wild` and `--shape`; 100,000 of random teams with
`SV_CHECK_MASKS`, 60,000 of them with `--wild` and `--shape`; 70,000 of
random-battle sets, 20,000 of them with `SV_CHECK_MASKS`; 30,000 of OU
teams; and 34,000 of the scenario and berry-cycling teams, all with
`SV_CHECK_MASKS`.

After every line of the log was put behind its guard (`Out::quiet`, design
point 17), with the log kept: 200,000 more, none differing (80,000 of random
teams, 40,000 with `--wild`, `--shape` and `SV_CHECK_MASKS`, 30,000 of
random-battle sets, 16,000 of OU teams and 34,000 of the scenario and
berry-cycling teams with `SV_CHECK_MASKS`).

With `[Gen 9] Random Battle` added (2026-12-12), the stored sets and 60,000
games of random choices under OU were as before, and 20,000 fresh OU games
of random teams matched. Under the new format, every game whole:

| Teams, under `gen9randombattle` | Games | Lines compared | Differing |
|---|---|---|---|
| Showdown's random-battle sets (`--teams randbats`) | 60,000 | 79,292,854 | 0 |
| The players' seeds alone, the teams made on both sides (`--teams seeded`) | 40,000 | 52,763,097 | 0 |
| Anything Gen 9 has (`--teams random`) | 60,000 | 73,529,000 | 0 |
| The same with `--wild 6 --shape 1` and `SV_CHECK_MASKS` | 30,000 | 19,213,523 | 0 |
| Showdown's sets with `--wild 6` and `SV_CHECK_MASKS` | 20,000 | 27,121,470 | 0 |
| The teams of `tests/teams/randombattle` | 3,000 | 12,507,747 | 0 |

The team generator by itself (`tools/random_teams_ref.cjs`, which writes
what Showdown's generator makes of each seed, and `tests/random_teams_test.cpp`):
2,620,000 seeds, half `gen5,` and half `sodium,`, every team the same in
every set and role. Showdown's generator threw for none of them; where it
would (a species with no set that fits), `random_team` throws
`random_battle::Failure`.

Before them, on the engine as it then was: 2,200,000 games of random teams,
of which seven differed (see below); 275,000 of random-battle sets and
120,000 of OU teams with none; 110,000 with wild choices and 3,000
of the berry-cycling teams with none once the reading of choices was
Showdown's.

## What the games found

Each of these was a difference between recorded games and the engine, or
between two readings of Showdown; they are kept here because each is a way
to be wrong again.

- **A team is not the same team once packed.** A set whose name packs to its
  species' name (`Clodsire?`, `Great-Tusk`) comes out of `Teams.unpack` with
  name and species the same string, and the Pokémon is then named for its
  base species. A battle is given its teams as a stream gives them, packed;
  the recorder does the same.
- **A state counted down at the turn's end is the object that was gathered.**
  A Doom Desire landing in that step on Seed Sower sets a terrain while the
  step is still counting the last terrain's state: Showdown counts the old
  object down, and would end whatever is there now if it ran out. One game
  in 130,000 showed it.
- **Synchronize passes a status on from an object made up for it**
  (`{status, id: 'synchronize'}`): it has a status and an id and is no
  ability. Every immunity that says `[from] ability: ...` when the effect
  "has a status" has to see it (`Ctx::Event::made_up_status`).
- **`battle.effect` is always an object.** Inside a secondary's `onHit` it is
  the secondary, which has no id; `if (!effect) return` never returns there
  (Safeguard). An empty `Effect` here is that object, not "no effect".
- **`pokemon.lastMove` and `lastMoveUsed` are the move objects**, so what a
  handler changed of the move (its target, its type) is what Mimic, Sketch
  and Conversion 2 read later.
- **A Pokémon already queued to switch in cannot be chosen again**
  (`choice.switchIns` is seeded from the queue): an Eject Pack going off
  after the side chose its switch.
- **A check that a field "exists" is not a check that it is set.** Anger
  Shell and Berserk return `this.effectState.checkedBerserk`, which is
  `undefined` until first written, and that lets a berry be eaten.
  Opportunist's `boosts` can be there and empty.
- **Gen 9 has the Plates.** Arceus's type and Judgment's read `item.onPlate`.
- **`attrLastMove('[still]')` blanks the fifth field whether or not the line
  has one** (a Choice-locked move's line has no target).
- **`recharge` is named for its id** where a line names the move
  (`|cant|...|nopp|recharge`), and has no category: a handler that asks
  whether the move is a Status move is told no.
- **`onEat: false` is a handler here and falsy there.** Six berries have it;
  Bug Bite's `if (item.onEat)` is false for them.
- **An object made up for an effect has what it was made with and no more.**
  Flower Veil asks whether the effect's *name* is Synchronize before it
  writes its line, and the object Synchronize makes up has an id and no
  name: the status is stopped and nothing is written. Safeguard asks for the
  id and writes its line. Two games in 500,000.
- **`if (effect)` is always true where the effect was filled in.** For want
  of an effect `setStatus`, `addVolatile` and `boost` give their events the
  effect in progress, which is an object even when it is a secondary with no
  id. Flower Veil's `effect && effect.id !== 'yawn'` therefore stops the
  sleep of Dire Claw's secondary. One game in 400,000.
- **A move a Pokémon is locked into is aimed where its last move was.**
  Metronome is aimed at its user, so the Petal Dance it called is aimed there
  the turn after. A `randomNormal` move picks a foe whatever it is aimed at,
  except for a Pokémon with Stalwart or Propeller Tail, which follows the
  "original target" and hits itself. One game in 500,000.

- **An empty list is still a list.** Fling writes `move.secondaries = []`
  before it looks at what the item gives, and for most items puts nothing in
  it. `if (!effect.secondaries)` is then false, so Safeguard, the terrains
  and Flower Veil say nothing when they stop a status that names that Fling
  as its effect (Gulp Missile's paralysis). One game in 600,000.
- **A number in a choice is what `parseInt` makes of it, and a place that
  is none is a name.** `move 0` is a move the Pokémon lacks, not the default
  move; `switch 0` looks for a Pokémon *named* "0" (and finds one, if a
  nickname is "0"); `switch 2abc` is the second Pokémon and `switch 0x2` too;
  `team 1 2` has a Pokémon in slot NaN. Nothing but `--wild` sends these.
- **`default` is not `switch` or `move` with nothing after it everywhere.**
  A bare `switch` at a move request is refused ("You need to select a
  Pokémon"); `default` there is a move.
- **A Pokémon locked into a move takes any move choice**, with whatever
  event or target it was sent: the checks for those come after.

## Open

- **Ten handlers are not ported, none of which Gen 9 can run:** the
  `dynamax` condition's seven, `healreplacement`'s two (a Z-Move's effect)
  and Silvally's `onType`.
- **About 65 ported handlers have never run**, because nothing in Gen 9
  singles reaches them: redirection (Follow Me, Rage Powder, Lightning Rod,
  Storm Drain, Counter's), allies (Helping Hand, Dragon Cheer, Receiver,
  Power of Alchemy), Commander, conditions of moves Gen 9 lacks that nothing
  else gives (Sky Drop, Telekinesis, Nightmare, Embargo, Ice Ball, King's
  Shield, Obstruct, Max Guard, Shell Trap), Mega Evolution's event, Hail,
  Zen Mode, and Salt Cure's end. `REPLAY_COVERAGE` and
  `tools/unported.cjs --uncovered` list them.
- **Fixed limits**, each of which stops the battle rather than writing past
  its end: 24 queued actions, 28 volatiles, 16 side conditions, 48 handlers
  of one event, 12 parts of a log line, 24 moves in use within one action.
  No recorded game has reached one.
- **A few choices are not read**, and stop the battle rather than be taken
  for something else: a move chosen with what Gen 9 lacks (`mega`, `zmove`,
  `dynamax` and the like), a team order in brackets, and a Pokémon chosen by
  a name outside ASCII in another case than its own (JavaScript's
  `toLowerCase` knows more letters than the engine). Everything else
  `Side.choose` reads is read, and refused in Showdown's words where Showdown
  refuses it. `>forcewin`, `>forcelose` and `>forcetie` end a game from
  outside (`Stream::force`); `>tiebreak` is not there.
- **`[Gen 9] Custom Game`** would need every `debug()` line of Showdown's
  source and its other `trunc`.
- **Speed**: about 800,000 updates a second on one core, and 360,000 with
  Showdown's text and requests written out, where there were 282,000 and
  80,000 before the engine was gone over for speed (design points 12 to
  16). What is left is spread thin: the largest single part is the handlers
  of the events that are heard, and then the speeds, which Showdown works
  out some ten times a turn. With the battle kept at every choice, as a
  search keeps it, there are 440,000 by assignment and 675,000 by
  `copy_battle`; and with no log kept (`Out::quiet`), 850,000. With the
  text written into one string (`Stream::joined`) and not a string a line,
  there are 390,000 where the lines give 358,000. A build without the stack protector that macOS gives every
  function with an array is another hundredth faster; that is the builder's
  to choose, not the engine's. Things tried that were wrong or no better: A
  speed that `updateSpeed` has just worked out cannot stand for the one
  worked out again for each queued action: the handlers of `ModifySpe` are
  put in order by their holders' speeds, the other Pokémon's has been
  written in between, and a tie that was not one before draws (two games in
  48,000, both after a Transform; the checking build caught it). The ChaCha
  block of a sodium draw written with four-lane vectors was slower than the
  compiler's own. Masks for each part of a Pokémon (its status, volatiles,
  ability and item apart) saved nothing over going through the parts, and a
  gathered handler made where it lies, or with its ranks left unwritten,
  was no quicker than one made and copied. Nor was asking the masks before
  each gather of a field event, stopping the count of possible switches at
  the first, or putting the tests of an unheard event in line by force.
  `smoke/engine_bench.cpp` measures;
  `smoke/engine_fuzz.cpp` holds a change that should change nothing to the
  engine before it, by the hash of every line of text of games of random
  choices.
- **The handlers are in files by batch** (`moves_1.hpp` is `acrobatics` to
  `dig`): the order they were ported in, alphabetical by id.

## Conventions

- **Showdown's names, in snake_case.** `baseStoredStats` is
  `base_stored_stats`; a function is named for the one it ports and says
  which.
- **The battle holds no text.** Nicknames and balls belong to the formatter
  (`src/showdown/`), which also turns packed and exported teams into sets and
  the state into Showdown's text and JSON.
- **A handler is `SV_HANDLER(Kind, Ident, name)`**, which defines it and
  registers it. Reaching one that is not ported throws `Unported` with its
  name, and so does a branch that needs what the engine lacks. A replay that
  stops this way is counted by what stopped it, never as a match.
- **The log is typed parts.** A `Line` is one call of Showdown's `add`, its
  parts kept as what they were (a Pokémon, its details, its health, a
  number, a literal). Text is made from it in `src/showdown/text.hpp`.
- **A fix is replayed on the game that needs it** before a long run is
  started, and the game is kept (`tests/fixtures/regressions.trace`).

## Running it

```
cmake -S . -B build/release && cmake --build build/release -j && ctest --test-dir build/release
```

The Node tools need `SHOWDOWN`, a built checkout of the pinned commit:

| Tool | What it does |
|---|---|
| `tests/replay.cpp` (`replay FILE [--complete]`) | compares a recorded trace with the engine, line by line; `-` reads a pipe. `replay_masks` is the same built with `SV_CHECK_MASKS` |
| `tools/trace.cjs` | records games (`--format ID`, `--teams DIR`, `random`, `randbats` or `seeded`, `--only FILE`, `--focus FILE`, `--out FILE` or `-`, `--games`, `--first`, `--list FILE`, `--turns N`, `--choices switch` or `move`, `--wild N`, `--shape 1`, `--opening 1`, `--brief 1`, `--sites 1`) |
| `tools/soak.cjs` | records and checks games through a pipe, in parallel (`--replay PATH` picks the checker) |
| `tools/dump_dex.cjs` | the data as JSON and the checklist, to `build/dex/` |
| `tools/gen_tables.cjs` | writes `src/data/`; stops on a field it has no place for |
| `tools/unported.cjs` | what of the checklist is not ported; `--show ID` prints Showdown's source |
| `tools/blocks.cjs` | merges V8's block coverage of recorder runs (`NODE_V8_COVERAGE=DIR`) and prints the blocks of Showdown's code that never ran |
| `tools/coverage.cjs` | counts runs of each checklist function on Showdown's side over the same games |
| `tools/tables_ref.cjs` | writes `tests/fixtures/tables.txt`, the facts `tests/data_test.cpp` holds the tables to |
| `tools/random_teams_ref.cjs` | writes what Showdown's random-battle generator makes of seeds (`--teams N --first K`): what `tests/random_teams_test.cpp` compares with |
| `tools/teams_ref.cjs` | packs a file of exported teams as Showdown does: what `tests/export_test.cpp` compares with |
| `smoke/engine_bench.cpp` (`engine_bench FILE [REPEATS] [alone\|text\|assigned\|copied\|quiet\|joined]`) | how fast the engine plays the choices of a recorded trace: alone, with Showdown's text, alone with the battle kept at every choice by assignment or by `copy_battle`, alone with no log kept, and with the text written into one string |
| `smoke/engine_fuzz.cpp` (`engine_fuzz FIRST COUNT FILE...`) | a hash of all the text of games of random choices, to compare between two builds of the engine |
| `tools/prng_ref.cjs` | prints the line `tests/prng_test.cpp` must print |
| `tools/cc.sh` | builds the replay checker without CMake |
