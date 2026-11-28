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

## Scope

- **The format is `[Gen 9] OU`** (`gen9ou`): Team Preview, HP Percentage Mod,
  Cancel Mod, the Endless Battle Clause, Terastallization. No team is
  validated: a battle takes any team, legal or not, as Showdown's simulator
  does once it is past the validator.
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
random-battle sets (`--teams randbats`), or files of exported teams.

A game that reaches something not ported stops, named by what stopped it,
after everything before it was compared; it is counted apart, never as a
match.

## Running it

```
cmake -S . -B build/release && cmake --build build/release -j && ctest --test-dir build/release
```

The Node tools need `SHOWDOWN`, a built checkout of the pinned commit:

| Tool | What it does |
|---|---|
| `tests/replay.cpp` (`replay FILE [--complete]`) | compares a recorded trace with the engine, line by line; `-` reads a pipe |
| `tools/trace.cjs` | records games (`--teams DIR`, `random` or `randbats`, `--only FILE`, `--focus FILE`, `--out FILE` or `-`, `--games`, `--first`, `--turns N`, `--choices switch` or `move`, `--opening 1`, `--brief 1`, `--sites 1`) |
| `tools/soak.cjs` | records and checks games through a pipe, in parallel |
| `tools/dump_dex.cjs` | the data as JSON and the checklist, to `build/dex/` |
| `tools/gen_tables.cjs` | writes `src/data/`; stops on a field it has no place for |
| `tools/unported.cjs` | what of the checklist is not ported; `--show ID` prints Showdown's source |
| `tools/prng_ref.cjs` | prints the line `tests/prng_test.cpp` must print |
| `tools/cc.sh` | builds the replay checker without CMake |
