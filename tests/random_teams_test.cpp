// The random-battle team generator (src/random_teams.hpp) against Showdown's:
// each line of FILE (tools/random_teams_ref.cjs) is a seed, the roles and the
// packed team Showdown's generator made of it, or the error it threw. The
// engine must make the same team, set for set, with the same roles, and
// throw where Showdown throws.
//
// Usage: random_teams_test FILE

#include <cstdio>
#include <fstream>
#include <string>

#include "random_teams.hpp"
#include "showdown/stream.hpp"

using namespace sv;

namespace {

std::string describe(const Set& s) {
  std::string out = std::string(SPECIES_NAMES[uint16_t(s.species)].name) + " L" + std::to_string(s.level) + " @ " +
                    std::string(ITEM_NAMES[uint16_t(s.item)].name) + " [" + std::string(ABILITY_NAMES[uint16_t(s.ability)].name) + "]";
  for (const Move m : s.moves) out += " " + std::string(MOVE_NAMES[uint16_t(m)].id);
  out += " evs";
  for (const uint8_t v : s.evs) out += " " + std::to_string(v);
  out += " ivs";
  for (const uint8_t v : s.ivs) out += " " + std::to_string(v);
  out += " tera " + std::string(TYPE_NAMES[uint8_t(s.tera_type)].name) + " gender " + std::to_string(int(s.gender)) + (s.shiny ? " shiny" : "");
  return out;
}

bool same(const Set& a, const Set& b) {
  return a.species == b.species && a.level == b.level && a.gender == b.gender && a.happiness == b.happiness && a.item == b.item &&
         a.ability == b.ability && a.moves == b.moves && a.nature == b.nature && a.evs == b.evs && a.ivs == b.ivs &&
         a.tera_type == b.tera_type && a.shiny == b.shiny;
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: random_teams_test FILE\n");
    return 2;
  }
  std::ifstream file(argv[1]);
  if (!file) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  uint64_t teams = 0, thrown = 0, failures = 0, n = 0;
  std::string line;
  while (std::getline(file, line)) {
    n++;
    if (line.empty() || line[0] == '#') continue;
    const size_t tab = line.find('\t'), tab2 = line.find('\t', tab + 1);
    if (tab == std::string::npos || tab2 == std::string::npos) {
      std::fprintf(stderr, "line %llu: not a seed, roles and a team\n", static_cast<unsigned long long>(n));
      return 2;
    }
    const std::string seed = line.substr(0, tab), roles = line.substr(tab + 1, tab2 - tab - 1), packed = line.substr(tab2 + 1);
    PRNG prng;
    if (!showdown::parse_seed(seed, prng)) {
      std::fprintf(stderr, "line %llu: no seed in %s\n", static_cast<unsigned long long>(n), seed.c_str());
      return 2;
    }
    teams++;
    const auto fail = [&](const std::string& what) {
      if (failures++ < 20) std::fprintf(stderr, "line %llu, seed %s: %s\n", static_cast<unsigned long long>(n), seed.c_str(), what.c_str());
    };
    random_battle::RandomTeam made;
    try {
      made = random_battle::random_team(prng);
    } catch (const random_battle::Failure& f) {
      if (roles != "!") fail(std::string("the engine threw: ") + f.what());
      else thrown++;
      continue;
    }
    if (roles == "!") {
      fail("Showdown threw: " + packed);
      continue;
    }
    showdown::TeamNames names;
    std::string error;
    const auto want = showdown::unpack(packed, names, error);
    if (!want) {
      fail("a team the engine cannot hold: " + error);
      continue;
    }
    std::string my_roles;
    for (int i = 0; i < made.team.size; i++) my_roles += (i ? "," : "") + std::string(random_battle::ROLE_NAMES[size_t(made.roles[size_t(i)])]);
    if (my_roles != roles) fail("roles\n  Showdown: " + roles + "\n  engine:   " + my_roles);
    if (want->size != made.team.size) {
      fail("a team of " + std::to_string(made.team.size) + ", not " + std::to_string(want->size));
      continue;
    }
    const showdown::TeamNames mine = showdown::names_of(made.team);
    for (int i = 0; i < want->size; i++) {
      const Set& a = want->sets[size_t(i)];
      const Set& b = made.team.sets[size_t(i)];
      // The name Showdown gives a set is its base species' name.
      if (!same(a, b) || names.names[size_t(i)] != mine.names[size_t(i)] || names.pokeballs[size_t(i)] != mine.pokeballs[size_t(i)]) {
        fail("set " + std::to_string(i + 1) + "\n  Showdown: " + describe(a) + " (" + names.names[size_t(i)] + ")\n  engine:   " + describe(b));
        break;
      }
    }
  }
  std::printf("%llu teams: %llu the same, %llu thrown by both, %llu failures\n", static_cast<unsigned long long>(teams),
              static_cast<unsigned long long>(teams - failures - thrown), static_cast<unsigned long long>(thrown),
              static_cast<unsigned long long>(failures));
  return failures || !teams ? 1 : 0;
}
