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
# 20 whole games with any choice at all: moves, Terastallization and switches.
add_test(NAME replay_plain_moves COMMAND replay ${CMAKE_SOURCE_DIR}/tests/fixtures/plain-20.trace --complete)

# Not a test: how fast the engine plays the choices of a recorded trace.
add_executable(engine_bench smoke/engine_bench.cpp)
target_link_libraries(engine_bench PRIVATE sv_strict)
