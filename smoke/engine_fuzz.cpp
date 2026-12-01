// Games of random choices between teams read from files, played through the
// stream that writes Showdown's text; for each game, a hash of every line
// written. Built once from the engine at a known commit and once from the
// working tree, the two must print the same: what a change that is meant to
// change nothing is held to, without recording anything from Showdown.
//
// Usage: engine_fuzz FIRST COUNT FILE...
//
// A file is teams in Showdown's export text, or a trace (tools/trace.cjs),
// whose `T` lines are read. Odd games are on the Gen 5 generator and even
// ones on the sodium stream. FUZZ_NAMES=1 gives players and Pokémon names
// that need escaping and names far longer than any room first given;
// FUZZ_DUMP=1 prints every line; FUZZ_COPY=1 takes the battle out with
// copy_battle and puts it back, over the battle the game before ended with,
// before every choice. Built with SV_CHECK_MASKS it also holds each shortcut
// of the engine to the long way round.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include <sstream>

#include "showdown/export.hpp"
#include "showdown/stream.hpp"

using namespace sv;

static uint64_t mix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void hash(uint64_t& h, std::string_view s) {
  for (const char ch : s) h = (h ^ uint8_t(ch)) * 0x100000001B3ull;
  h = (h ^ 0xFF) * 0x100000001B3ull;
}

struct T {
  Team team;
  showdown::TeamNames text;
};

int main(int argc, char** argv) {
  const uint64_t first = std::stoull(argv[1]), count = std::stoull(argv[2]);
  std::vector<T> teams;
  for (int i = 3; i < argc; i++) {
    std::ifstream in(argv[i]);
    std::stringstream all;
    all << in.rdbuf();
    const std::string body = all.str();
    if (!body.starts_with("T p")) {
      // Showdown's export text.
      for (auto& e : showdown::parse_exports(body)) {
        if (e.team) teams.push_back({*e.team, e.text});
      }
      continue;
    }
    std::string line;
    while (std::getline(all, line)) {
      if (!line.starts_with("T p")) continue;
      T t;
      std::string error;
      const auto team = showdown::unpack(line.substr(5), t.text, error);
      if (!team) continue;
      t.team = *team;
      teams.push_back(t);
    }
  }
  uint64_t total = 0xCBF29CE484222325ull, lines = 0, turns = 0, stopped = 0, choices = 0;
  const bool through_copies = std::getenv("FUZZ_COPY") != nullptr;
  static Battle spare, other;
  for (uint64_t g = first; g < first + count; g++) {
    uint64_t s = g * 0x2545F4914F6CDD1Dull + 1;
    uint64_t h = 0xCBF29CE484222325ull;
    showdown::Stream stream;
    stream.names.players = {"A", "B"};
    const T& a = teams[mix(s) % teams.size()];
    const T& b = teams[mix(s) % teams.size()];
    stream.names.teams[0] = a.text;
    stream.names.teams[1] = b.text;
    if (std::getenv("FUZZ_NAMES")) {
      // Names that need escaping in JSON, and some far longer than any room first given.
      stream.names.players = {std::string("A \"quoted\" \\ name\twith\ncontrol\x01 characters ") + std::string(g % 7 * 700, 'x'), "B\\\""};
      for (int side = 0; side < 2; side++) {
        for (size_t i = 0; i < stream.names.teams[side].names.size(); i++) {
          std::string& name = stream.names.teams[side].names[i];
          if ((g + i) % 3 == 0) name += " \"" + std::string((g + i) % 5 * 300, 'n') + "\\\n";
        }
      }
    }
    const auto drain = [&] {
      for (const std::string& l : stream.lines) {
        hash(h, l);
        if (std::getenv("FUZZ_DUMP")) std::printf("%s\n", l.c_str());
      }
      lines += stream.lines.size();
      stream.lines.clear();
    };
    try {
      // Odd games on the Gen 5 generator, even ones on the sodium stream.
      if (g % 2) {
        stream.start(PRNG::gen5(mix(s)), a.team, b.team);
      } else {
        std::array<uint8_t, 32> key{};
        for (size_t i = 0; i < key.size(); i += 8) {
          const uint64_t word = mix(s);
          for (size_t k = 0; k < 8; k++) key[i + k] = uint8_t(word >> (8 * k));
        }
        stream.start(PRNG::from_sodium(key), a.team, b.team);
      }
      drain();
      for (int n = 0; n < 6000 && !stream.battle.ended; n++) {
        bool any = false;
        for (int side = 0; side < 2 && !stream.battle.ended; side++) {
          if (is_choice_done(stream.battle, side)) continue;
          any = true;
          const Request& r = stream.battle.requests[size_t(side)];
          const Side& sd = stream.battle.sides[size_t(side)];
          std::string choice = "default";
          int alive[6], n_alive = 0;
          for (int pos = 1; pos < sd.size; pos++) {
            if (!sd.pokemon[index_at(sd, pos)].fainted) alive[n_alive++] = pos;
          }
          const uint64_t roll = mix(s);
          if (r.kind == Request::Kind::TeamPreview) {
            choice = "team " + std::to_string(roll % uint64_t(sd.size) + 1);
          } else if (r.kind == Request::Kind::Switch) {
            if (n_alive && roll % 8) choice = "switch " + std::to_string(alive[(roll >> 8) % uint64_t(n_alive)] + 1);
          } else if (sd.choice.error && roll % 4 == 0) {
            // after a refusal, sometimes whatever the default is
          } else if (n_alive && !sd.choice.cant_undo && roll % 100 < 18) {
            choice = "switch " + std::to_string(alive[(roll >> 8) % uint64_t(n_alive)] + 1);
          } else if (r.n_moves) {
            choice = "move " + std::to_string((roll >> 8) % r.n_moves + 1);
            if (r.can_terastallize != Type::None && (roll >> 20) % 2) choice += " terastallize";
          }
          if (through_copies) {
            // Out through a spare and back over another game's battle.
            copy_battle(spare, stream.battle);
            stream.battle = other;
            copy_battle(stream.battle, spare);
          }
          stream.choose(side, choice);
          choices++;
          drain();
        }
        if (!any) break;
      }
    } catch (const Unported& u) {
      hash(h, "stopped: " + u.what);
      stopped++;
    }
    drain();
    hash(h, std::to_string(stream.battle.turn) + " " + std::to_string(stream.battle.winner) + " " + std::to_string(stream.battle.prng.seed));
    turns += stream.battle.turn;
    std::printf("%llu %016llx %u\n", static_cast<unsigned long long>(g), static_cast<unsigned long long>(h), unsigned(stream.battle.turn));
    if (through_copies) other = stream.battle;
    total = (total ^ h) * 0x100000001B3ull;
  }
  std::fprintf(stderr, "games %llu..%llu: hash %016llx, %llu lines, %llu turns, %llu choices, %llu stopped, %zu teams\n",
               static_cast<unsigned long long>(first), static_cast<unsigned long long>(first + count - 1),
               static_cast<unsigned long long>(total), static_cast<unsigned long long>(lines), static_cast<unsigned long long>(turns),
               static_cast<unsigned long long>(choices), static_cast<unsigned long long>(stopped), teams.size());
}
