// Out::quiet against the engine as it is: the games of a trace are played
// twice, with the log and without, and after every choice the two battles
// must be at the same place: the generator, the turn, the requests as they
// would be sent, and of every Pokémon its HP, status, item, ability, boosts,
// volatiles and the PP of its moves. Without the log nothing is written.
//
// Usage: quiet_test FILE

#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "showdown/stream.hpp"

using namespace sv;

namespace {

struct Game {
  uint8_t format = FORMAT_OU;
  PRNG seed;
  Team teams[2];
  showdown::TeamNames text[2];
  std::vector<std::string> choices;
};

// Where a battle is, as text.
std::string place(const Battle& b, const showdown::Names& names) {
  std::string out;
  char buffer[64];
  const auto number = [&](long long v) {
    std::snprintf(buffer, sizeof buffer, "%lld,", v);
    out += buffer;
  };
  number(b.prng.sodium), number(static_cast<long long>(b.prng.seed));
  for (const uint8_t byte : b.prng.key) number(byte);
  number(b.turn), number(b.ended), number(b.winner), number(int(b.request_state)), number(b.effect_order), number(b.hints);
  number(int(b.field.weather)), number(int(b.field.terrain)), number(b.field.pseudo_weathers), number(b.queue.size);
  for (int s = 0; s < 2; s++) {
    const Side& side = b.sides[size_t(s)];
    number(side.active), number(side.pokemon_left), number(side.n_side_conditions), number(side.n_slot_conditions);
    for (int i = 0; i < side.n_side_conditions; i++) number(int(side.side_conditions[size_t(i)].id));
    for (int i = 0; i < side.size; i++) {
      const Pokemon& p = side.pokemon[size_t(i)];
      number(p.hp), number(int(p.status)), number(int(p.item)), number(int(p.ability)), number(int(p.species)), number(p.position);
      for (int k = 0; k < BOOST_STATS; k++) number(p.boosts[k]);
      for (int k = 0; k < p.n_volatiles; k++) number(int(p.volatiles[size_t(k)].id)), number(p.volatiles[size_t(k)].state.duration);
      for (int k = 0; k < p.moves; k++) number(p.move_slots[size_t(k)].pp);
    }
    out += showdown::request_json(b, s, names);
  }
  return out;
}

std::vector<std::string> play(const Game& g, bool quiet, size_t& lines) {
  auto stream = std::make_unique<showdown::Stream>();
  showdown::Stream& s = *stream;
  s.out.draws = nullptr;
  s.out.quiet = quiet;
  for (int i = 0; i < 2; i++) s.names.teams[size_t(i)] = g.text[i];
  s.battle.prng = g.seed;
  s.battle.format = g.format;
  construct(s.ctx);
  set_player(s.ctx, 0, g.teams[0]);
  set_player(s.ctx, 1, g.teams[1]);
  start(s.ctx);
  std::vector<std::string> places{place(s.battle, s.names)};
  for (const std::string& c : g.choices) {
    choose(s.ctx, c[1] - '1', std::string_view(c).substr(3));
    places.push_back(place(s.battle, s.names));
  }
  lines = s.out.log.size();
  return places;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: quiet_test FILE\n");
    return 2;
  }
  std::ifstream in(argv[1]);
  if (!in) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  std::vector<Game> games;
  std::string line;
  while (std::getline(in, line)) {
    if (line.starts_with("G ")) {
      games.push_back({});
      if (!showdown::parse_game(line, games.back().format, games.back().seed)) return 2;
    } else if (line.starts_with("T p1 ") || line.starts_with("T p2 ")) {
      const int side = line[3] - '1';
      std::string error;
      const auto team = showdown::unpack(std::string_view(line).substr(5), games.back().text[side], error);
      if (!team) {
        std::fprintf(stderr, "a team the engine cannot hold: %s\n", error.c_str());
        return 2;
      }
      games.back().teams[side] = *team;
    } else if (line.starts_with("c p")) {
      games.back().choices.push_back(line.substr(2));
    }
  }
  int failures = 0;
  size_t choices = 0;
  for (size_t i = 0; i < games.size(); i++) {
    std::vector<std::string> with_log, without;
    size_t lines = 0, quiet_lines = 0;
    try {
      with_log = play(games[i], false, lines);
      without = play(games[i], true, quiet_lines);
    } catch (const Unported& stopped) {
      std::printf("game %zu stopped: %s\n", i + 1, stopped.what.c_str());
      failures++;
      continue;
    }
    choices += games[i].choices.size();
    if (quiet_lines) {
      std::printf("game %zu: %zu lines were written with no log kept\n", i + 1, quiet_lines);
      failures++;
    }
    if (with_log != without) {
      size_t at = 0;
      while (at < with_log.size() && at < without.size() && with_log[at] == without[at]) at++;
      std::printf("game %zu is elsewhere after choice %zu with no log kept\n", i + 1, at);
      failures++;
    }
  }
  std::printf("%zu games, %zu choices, %d failures\n", games.size(), choices, failures);
  return failures ? 1 : 0;
}
