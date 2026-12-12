// Stream::joined against the lines: the games of a trace are played twice,
// once with each line a string and once with all of them written into one,
// each ended by a newline. The one string must be the lines, joined.
//
// Usage: joined_test FILE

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

std::string play(const Game& g, bool joined) {
  auto stream = std::make_unique<showdown::Stream>();
  showdown::Stream& s = *stream;
  s.joined = joined;
  for (int i = 0; i < 2; i++) s.names.teams[size_t(i)] = g.text[i];
  s.start(g.seed, g.teams[0], g.teams[1], g.format);
  for (const std::string& c : g.choices) {
    if (c.starts_with("x ")) s.force(std::string_view(c).substr(2));
    else s.choose(c[1] - '1', std::string_view(c).substr(3));
  }
  if (joined) return s.text;
  std::string all;
  for (const std::string& line : s.lines) all += line, all += '\n';
  return all;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: joined_test FILE\n");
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
    } else if (line.starts_with("x ")) {
      games.back().choices.push_back(line);
    }
  }
  int failures = 0;
  size_t characters = 0;
  for (size_t i = 0; i < games.size(); i++) {
    std::string lines, joined;
    try {
      lines = play(games[i], false);
      joined = play(games[i], true);
    } catch (const Unported& stopped) {
      std::printf("game %zu stopped: %s\n", i + 1, stopped.what.c_str());
      failures++;
      continue;
    }
    characters += lines.size();
    if (lines != joined) {
      size_t at = 0;
      while (at < lines.size() && at < joined.size() && lines[at] == joined[at]) at++;
      std::printf("game %zu differs at character %zu\n", i + 1, at);
      failures++;
    }
  }
  std::printf("%zu games, %zu characters, %d failures\n", games.size(), characters, failures);
  return failures ? 1 : 0;
}
