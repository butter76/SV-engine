// Showdown's PRNG (sim/prng.ts at a78551b), with both of its generators: the
// Gen 5 games' 64-bit LCG, which a `gen5,` seed or four numbers select, and
// the ChaCha20 stream that a `sodium,` seed selects and that Showdown gives a
// battle with no seed of its own. Every helper makes the same number of draws
// with the same arguments as Showdown's, and returns the same value.

#pragma once

#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <span>
#include <utility>

namespace sv {

struct PRNG {
  bool sodium = false;
  uint64_t seed = 0;              // Gen5RNG: the seed, high word first
  std::array<uint8_t, 32> key{};  // SodiumRNG: the seed

  // Whether two are at the same place of the same stream.
  constexpr bool operator==(const PRNG& o) const { return sodium == o.sodium && seed == o.seed && key == o.key; }

  static constexpr PRNG gen5(uint64_t seed) {
    PRNG p;
    p.seed = seed;
    return p;
  }
  // `sodium,<hex>`: the hex digits, padded with zeros to 32 bytes.
  static constexpr PRNG from_sodium(const std::array<uint8_t, 32>& key) {
    PRNG p;
    p.sodium = true;
    p.key = key;
    return p;
  }

  // SodiumRNG.next: 36 bytes of the ChaCha20 (IETF) stream keyed by the seed,
  // with the nonce `LibsodiumDRG` and the counter at 0. The first 32 are the
  // next seed, the last four the number, big-endian.
  constexpr uint32_t next_sodium() {
    constexpr auto word = [](const uint8_t* p) {
      return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    };
    constexpr uint8_t NONCE[12] = {'L', 'i', 'b', 's', 'o', 'd', 'i', 'u', 'm', 'D', 'R', 'G'};
    std::array<uint32_t, 16> init{0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    for (int i = 0; i < 8; i++) init[size_t(4 + i)] = word(key.data() + 4 * i);
    init[12] = 0;
    for (int i = 0; i < 3; i++) init[size_t(13 + i)] = word(NONCE + 4 * i);
    // The 36 bytes asked for are the first of the stream's first block: its
    // first eight words are the next key, and its ninth, high byte first as
    // Showdown reads it, the number.
    std::array<uint32_t, 16> x = init;
    const auto quarter = [&](int a, int b, int c, int d) {
      x[size_t(a)] += x[size_t(b)], x[size_t(d)] = std::rotl(x[size_t(d)] ^ x[size_t(a)], 16);
      x[size_t(c)] += x[size_t(d)], x[size_t(b)] = std::rotl(x[size_t(b)] ^ x[size_t(c)], 12);
      x[size_t(a)] += x[size_t(b)], x[size_t(d)] = std::rotl(x[size_t(d)] ^ x[size_t(a)], 8);
      x[size_t(c)] += x[size_t(d)], x[size_t(b)] = std::rotl(x[size_t(b)] ^ x[size_t(c)], 7);
    };
    for (int round = 0; round < 10; round++) {
      quarter(0, 4, 8, 12), quarter(1, 5, 9, 13), quarter(2, 6, 10, 14), quarter(3, 7, 11, 15);
      quarter(0, 5, 10, 15), quarter(1, 6, 11, 12), quarter(2, 7, 8, 13), quarter(3, 4, 9, 14);
    }
    for (size_t i = 0; i < 8; i++) {
      const uint32_t v = x[i] + init[i];
      for (size_t k = 0; k < 4; k++) key[i * 4 + k] = uint8_t(v >> (8 * k));
    }
    const uint32_t v = x[8] + init[8];
    return (v & 0xFF) << 24 | (v >> 8 & 0xFF) << 16 | (v >> 16 & 0xFF) << 8 | v >> 24;
  }

  // RNG.next: a 32-bit number. Gen5RNG advances, then gives the upper 32 bits.
  constexpr uint32_t next() {
    if (sodium) return next_sodium();
    seed = seed * 0x5D588B656C078965 + 0x00269EC3;
    return uint32_t(seed >> 32);
  }

  // random(n): Math.floor(result * n / 2 ** 32). In doubles that is exact
  // while result * n is below 2 ** 53, so n must be below 2 ** 21.
  constexpr uint32_t random(uint32_t n) {
    assert(n < (1u << 21));
    return uint32_t(uint64_t(next()) * n >> 32);
  }

  // random(m, n): an integer in [m, n). Showdown's `if (!to)` makes
  // random(m, 0) mean random(m), which no caller relies on.
  constexpr uint32_t random(uint32_t from, uint32_t to) {
    assert(to > from);
    return random(to - from) + from;
  }

  // randomChance(numerator, denominator).
  constexpr bool chance(uint32_t numerator, uint32_t denominator) { return random(denominator) < numerator; }

  // sample(items): one draw, even for a single item.
  template <typename T> constexpr const T& sample(std::span<const T> items) {
    assert(!items.empty());
    return items[random(uint32_t(items.size()))];
  }

  // shuffle(items, start, end): Fisher-Yates from the front, one draw for
  // every position but the last.
  template <typename T> constexpr void shuffle(std::span<T> items, uint32_t start, uint32_t end) {
    while (start + 1 < end) {
      const uint32_t next_index = random(start, end);
      if (start != next_index) std::swap(items[start], items[next_index]);
      start++;
    }
  }
};

} // namespace sv
