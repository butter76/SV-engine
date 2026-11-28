#!/bin/sh
# tools/cc.sh [flags]: compile the replay checker (tests/replay.cpp) from the
# working tree to build/replay, and print the errors and warnings.
cd "$(dirname "$0")/.." && mkdir -p build && clang++ -std=c++23 ${1:--O1} -Wall -Wextra -Wpedantic -Werror -ffp-contract=off -Isrc tests/replay.cpp -o build/replay 2>&1 | grep -E "error|warning" -A3 | head -${2:-40}
