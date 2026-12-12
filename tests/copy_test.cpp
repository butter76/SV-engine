// copy_battle against assignment: the games of a trace are played twice, once
// as they are, and once with the battle taken out and put back before every
// choice. It is copied to a spare that held another battle, the battle of
// another game is written over it, and the spare is copied back; so whatever
// copy_battle leaves out is, after it, another game's. Every line of text of
// the two must be the same.
//
// Usage: copy_test FILE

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

std::vector<std::string> play(const Game& g, Battle* other, Battle* spare) {
  auto stream = std::make_unique<showdown::Stream>();
  showdown::Stream& s = *stream;
  for (int i = 0; i < 2; i++) s.names.teams[size_t(i)] = g.text[i];
  s.start(g.seed, g.teams[0], g.teams[1], g.format);
  for (const std::string& c : g.choices) {
    if (other) {
      copy_battle(*spare, s.battle);
      s.battle = *other;
      copy_battle(s.battle, *spare);
    }
    s.choose(c[1] - '1', std::string_view(c).substr(3));
  }
  // What the next game is written over with: this one, as it ended.
  if (other) *other = s.battle;
  return s.lines;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: copy_test FILE\n");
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
  auto other = std::make_unique<Battle>(), spare = std::make_unique<Battle>();
  int failures = 0;
  size_t lines = 0;
  for (size_t i = 0; i < games.size(); i++) {
    std::vector<std::string> plain, copied;
    try {
      plain = play(games[i], nullptr, nullptr);
      copied = play(games[i], other.get(), spare.get());
    } catch (const Unported& stopped) {
      std::printf("game %zu stopped: %s\n", i + 1, stopped.what.c_str());
      failures++;
      continue;
    }
    lines += plain.size();
    if (plain != copied) {
      size_t at = 0;
      while (at < plain.size() && at < copied.size() && plain[at] == copied[at]) at++;
      std::printf("game %zu differs at line %zu:\n  as played: %s\n  copied:    %s\n", i + 1, at + 1,
                  at < plain.size() ? plain[at].c_str() : "(no line)", at < copied.size() ? copied[at].c_str() : "(no line)");
      failures++;
    }
  }
  std::printf("%zu games, %zu lines, %d failures\n", games.size(), lines, failures);
  return failures ? 1 : 0;
}
