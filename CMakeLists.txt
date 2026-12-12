cmake_minimum_required(VERSION 3.24)
project(sv_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The engine is headers. -ffp-contract=off: where Showdown multiplies by a
# fraction the engine does the same arithmetic in doubles, and a fused
# multiply-add would round differently. Whatever includes the engine must be
# built with it, so it goes with the target.
add_library(sv INTERFACE)
target_include_directories(sv INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(sv INTERFACE -ffp-contract=off)

# A project that takes the engine in (add_subdirectory, FetchContent) wants
# the target and none of what follows.
if(NOT PROJECT_IS_TOP_LEVEL)
  return()
endif()

# The engine's own warnings, for its tests and tools.
add_library(sv_strict INTERFACE)
target_link_libraries(sv_strict INTERFACE sv)
target_compile_options(sv_strict INTERFACE -Wall -Wextra -Wpedantic -Werror)

enable_testing()

# Both of the PRNG's generators on a fixed script of calls; the line is what
# tools/prng_ref.cjs prints from Showdown's own PRNG.
add_executable(prng_test tests/prng_test.cpp)
target_link_libraries(prng_test PRIVATE sv_strict)
add_test(NAME prng COMMAND prng_test "gen5 fbe4a2961f514ce3 sodium 9b5c166617d39971")

# The generated tables against the facts tools/tables_ref.cjs read from Showdown.
add_executable(data_test tests/data_test.cpp)
target_link_libraries(data_test PRIVATE sv_strict)
add_test(NAME data COMMAND data_test ${CMAKE_SOURCE_DIR}/tests/fixtures/tables.txt)

# Teams in Showdown's export text against what Showdown packs of the same
# text (tools/teams_ref.cjs).
add_executable(export_test tests/export_test.cpp)
target_link_libraries(export_test PRIVATE sv_strict)
add_test(NAME export COMMAND export_test ${CMAKE_SOURCE_DIR}/tests/teams/ou/sample-teams.txt
         ${CMAKE_SOURCE_DIR}/tests/fixtures/sample-teams.packed)

# The recorded games below are between teams of any species with four of the
# moves tests/fixtures/plain.json lists and no ability or item, which the
# engine could play before any handler of a move, an ability or an item was
# ported (tools/trace.cjs --teams random --only tests/fixtures/plain.json).

# Every draw of 40 recorded Showdown games, replayed from the seed: half of
# them have a `gen5,` seed and half a `sodium,` one.
add_executable(trace_draws tests/trace_draws.cpp)
target_link_libraries(trace_draws PRIVATE sv_strict)
add_test(NAME trace_draws COMMAND trace_draws ${CMAKE_SOURCE_DIR}/tests/fixtures/plain-40.brief.trace)

# The engine on recorded games, line by line: every draw, choice, log line
# and request, and each player's view of the log. A game that reaches
# something not yet ported stops there, which --complete counts as a failure.
add_executable(replay tests/replay.cpp)
target_link_libraries(replay PRIVATE sv_strict)
# 200 games up to the first choice: the teams, the preview and the first requests.
add_test(NAME replay_openings COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/plain-200.opening.trace --complete)
# 6 games of 30 turns in which both players switch whenever they can.
add_test(NAME replay_switches COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/plain-switch-30.trace --complete)
# Whole games with any choice at all (moves, Terastallization and switches),
# between teams of anything Gen 9 has, legal or not; between Showdown's own
# random-battle teams; and between the sample OU teams, for 40 turns.
add_test(NAME replay_random COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/random-8.trace --complete)
add_test(NAME replay_randbats COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/randbats-6.trace --complete)
add_test(NAME replay_ou COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/ou-4.trace --complete)
# Two games of 25 turns from each directory of teams written to reach what
# random games seldom do (tests/teams/*).
add_test(NAME replay_targeted COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/targeted-40.trace --complete)
# Two games of 20 turns from each directory of tests/teams/blocks: teams
# written for branches of Showdown's handlers that no other recorded game
# had run (tools/blocks.cjs), and for forme-changing species met by
# Transform, Illusion, Skill Swap and Terastallization.
add_test(NAME replay_scenarios COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/scenarios-32.trace --complete)
# Games in which one choice in four is one a client would not send for its
# request, or sends another way (a move by its id or aimed at a slot, a
# Pokémon by its name, `pass`, `undo`, an order of the team of any length,
# words Showdown does not know), the sides choose in either order and change
# their minds; between teams of one to six Pokémon with one to four moves,
# nicknames and a species twice. 25 turns of each.
add_test(NAME replay_wild COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/wild-16.trace --complete)
# Three of those games that are ended from outside: `>forcewin`, `>forcetie`
# and `>forcelose`.
add_test(NAME replay_forced COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/forced-3.trace --complete)
# Berry-cycling teams (tests/teams/endless) past turn 100: the Endless Battle
# Clause ending the game for one side, for the other, and as a tie.
add_test(NAME replay_endless COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/endless-4.trace --complete)
# Whole games that once differed: Synchronize passing a status to Comatose,
# a terrain set while the turn's end was counting the last one down, Flower
# Veil stopping what Synchronize passes on (twice) and what Dire Claw's
# secondary gives, Stalwart following a locked Petal Dance back to its user,
# and Safeguard silent on what Gulp Missile gives after a Fling.
add_test(NAME replay_regressions COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/regressions.trace --complete)

# `[Gen 9] Random Battle`, the engine's other format: no Team Preview, Sleep
# Clause Mod and Illusion Level Mod. Whole games between Showdown's own
# random-battle teams; 40 turns between teams written for the two rules
# (tests/teams/randombattle: sleep from moves, abilities and Rest, and
# Illusions at other levels than what they are disguised as); and 25 turns
# of the wild choices above, where `team` is now always refused.
add_test(NAME replay_randombattle COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-5.trace --complete)
add_test(NAME replay_randombattle_rules COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-rules-10.trace --complete)
add_test(NAME replay_randombattle_wild COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-wild-12.trace --complete)
# Four whole games in which the players bring a seed and no team: Showdown
# makes the teams of the seeds, and the engine must make the same ones
# (src/random_teams.hpp) and play the same game.
add_test(NAME replay_randombattle_seeded COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-seeded-4.trace --complete)

# An event that nothing in play has a handler for ends on one test of a mask
# (Ctx::Present). Built with SV_CHECK_MASKS the handlers are looked for all
# the same, and finding one where the mask says there is none aborts.
add_executable(replay_masks tests/replay.cpp)
target_link_libraries(replay_masks PRIVATE sv_strict)
target_compile_definitions(replay_masks PRIVATE SV_CHECK_MASKS)
add_test(NAME masks_random COMMAND replay_masks ${CMAKE_SOURCE_DIR}/tests/fixtures/random-8.trace --complete)
add_test(NAME masks_targeted COMMAND replay_masks ${CMAKE_SOURCE_DIR}/tests/fixtures/targeted-40.trace --complete)
add_test(NAME masks_wild COMMAND replay_masks ${CMAKE_SOURCE_DIR}/tests/fixtures/wild-16.trace --complete)
add_test(NAME masks_regressions COMMAND replay_masks ${CMAKE_SOURCE_DIR}/tests/fixtures/regressions.trace --complete)
add_test(NAME masks_randombattle_rules COMMAND replay_masks ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-rules-10.trace --complete)
add_test(NAME masks_randombattle_wild COMMAND replay_masks ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-wild-12.trace --complete)

# copy_battle, which copies a battle without the places that are not in use:
# games played with the battle taken out and put back before every choice,
# through a battle that held another game, write the same text.
add_executable(copy_test tests/copy_test.cpp)
target_link_libraries(copy_test PRIVATE sv_strict)
add_test(NAME copy_random COMMAND copy_test ${CMAKE_SOURCE_DIR}/tests/fixtures/random-8.trace)
add_test(NAME copy_targeted COMMAND copy_test ${CMAKE_SOURCE_DIR}/tests/fixtures/targeted-40.trace)
add_test(NAME copy_scenarios COMMAND copy_test ${CMAKE_SOURCE_DIR}/tests/fixtures/scenarios-32.trace)
add_test(NAME copy_randombattle COMMAND copy_test ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-rules-10.trace)

# Out::quiet, with which no log is kept: the games played with the log and
# without are at the same place after every choice (the generator, the
# requests, every Pokémon's HP, status, item, boosts, volatiles and PP).
add_executable(quiet_test tests/quiet_test.cpp)
target_link_libraries(quiet_test PRIVATE sv_strict)
add_test(NAME quiet_random COMMAND quiet_test ${CMAKE_SOURCE_DIR}/tests/fixtures/random-8.trace)
add_test(NAME quiet_targeted COMMAND quiet_test ${CMAKE_SOURCE_DIR}/tests/fixtures/targeted-40.trace)
add_test(NAME quiet_scenarios COMMAND quiet_test ${CMAKE_SOURCE_DIR}/tests/fixtures/scenarios-32.trace)
add_test(NAME quiet_randombattle COMMAND quiet_test ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-rules-10.trace)

# Stream::joined, with which the text is written into one string and not a
# string a line: the one string is the lines, each ended by a newline.
add_executable(joined_test tests/joined_test.cpp)
target_link_libraries(joined_test PRIVATE sv_strict)
add_test(NAME joined_random COMMAND joined_test ${CMAKE_SOURCE_DIR}/tests/fixtures/random-8.trace)
add_test(NAME joined_wild COMMAND joined_test ${CMAKE_SOURCE_DIR}/tests/fixtures/wild-16.trace)
add_test(NAME joined_forced COMMAND joined_test ${CMAKE_SOURCE_DIR}/tests/fixtures/forced-3.trace)
add_test(NAME joined_randombattle COMMAND joined_test ${CMAKE_SOURCE_DIR}/tests/fixtures/randombattle-5.trace)

# The random-battle team generator (src/random_teams.hpp): 1,000 seeds, half
# `gen5,` and half `sodium,`, each with the team and the roles Showdown's
# generator makes of it (tools/random_teams_ref.cjs).
add_executable(random_teams_test tests/random_teams_test.cpp)
target_link_libraries(random_teams_test PRIVATE sv_strict)
add_test(NAME random_teams COMMAND random_teams_test ${CMAKE_SOURCE_DIR}/tests/fixtures/random-teams-1000.txt)

# Not a test: how fast the engine plays the choices of a recorded trace.
add_executable(engine_bench smoke/engine_bench.cpp)
target_link_libraries(engine_bench PRIVATE sv_strict)

# Not a test by itself: a hash of all the text of games of random choices,
# to compare between two builds of the engine (see the file).
add_executable(engine_fuzz smoke/engine_fuzz.cpp)
target_link_libraries(engine_fuzz PRIVATE sv_strict)
