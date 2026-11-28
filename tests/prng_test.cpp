// The PRNG against Showdown's: tools/prng_ref.cjs prints the same line.
#include <cstdio>
#include <cstring>

#include "prng.hpp"

static uint64_t run(sv::PRNG prng, int calls) {
  uint64_t hash = 0xcbf29ce484222325;
  const auto mix = [&](uint64_t v) { hash = (hash ^ v) * 0x100000001b3; };
  for (int i = 0; i < calls; i++) {
    switch (i % 5) {
    case 0: mix(prng.random(16)); break;
    case 1: mix(prng.random(1, 101)); break;
    case 2: mix(prng.chance(1, 24) ? 1 : 0); break;
    case 3: {
      static constexpr int ITEMS[] = {2, 2, 2, 3, 3, 3, 4, 5};
      mix(uint64_t(prng.sample(std::span<const int>(ITEMS))));
      break;
    }
    case 4: {
      int list[] = {0, 1, 2, 3, 4, 5};
      prng.shuffle(std::span<int>(list), 1, 5);
      for (const int v : list) mix(uint64_t(v));
      break;
    }
    }
  }
  return hash;
}

int main(int argc, char** argv) {
  std::array<uint8_t, 32> key{};
  for (int i = 0; i < 16; i++) key[size_t(i)] = uint8_t(i * 0x11);
  char line[128];
  std::snprintf(line, sizeof line, "gen5 %016llx sodium %016llx",
                static_cast<unsigned long long>(run(sv::PRNG::gen5(0x0123456789abcdef), 2000000)),
                static_cast<unsigned long long>(run(sv::PRNG::from_sodium(key), 200000)));
  std::puts(line);
  // With an argument, the line must be the one given (what the reference printed).
  return argc > 1 && std::strcmp(argv[1], line) != 0;
}
