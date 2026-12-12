// How fast the engine plays recorded games: the choices of a trace
// (tools/trace.cjs, any form of it: only the G, T and c lines are read) are
// made again, first on the engine alone, which keeps its log as typed lines,
// and then through the stream that also writes Showdown's text and requests.
//
// An update is counted as the recorder counts one: a choice after which the
// log or the turn had changed. Times are of the process's CPU, so that a busy
// machine changes them little.
//
// More ways are played only when asked for by name. For what a search does:
// `assigned`, the engine alone with the battle assigned to a spare before
// each choice; `copied`, the same with copy_battle; and `quiet`, the engine
// alone with no log kept (Out::quiet), whose updates are counted as those of
// the same games played with one. And `joined`, the text written into one
// string (Stream::joined) and not a string a line.
//
// Usage: engine_bench FILE [REPEATS] [alone|text|assigned|copied|quiet|joined]

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

#include "showdown/stream.hpp"

using namespace sv;

namespace {

struct Game {
  uint8_t format = FORMAT_OU;
  PRNG seed;
  // The teams as the engine takes them, made before the clock starts: turning
  // Showdown's packed text into sets is not the engine's work.
  Team teams[2];
  showdown::TeamNames text[2];
  std::vector<std::string> choices; // `p1 move 2`
  uint64_t updates = 0;             // as the game played with its log counts them
};

struct Count {
  uint64_t games = 0, updates = 0, choices = 0, turns = 0, lines = 0, stopped = 0;
};

// The engine alone: Stream::start and Stream::choose without what they write.
// `keep`: 1 assigns the battle to a spare before each choice, 2 copies it there.
void play_alone(const Game& g, Count& n, int keep = 0, bool quiet = false) {
  static Battle spare;
  showdown::Stream s;
  s.out.draws = nullptr;
  s.out.quiet = quiet;
  s.battle.prng = g.seed;
  s.battle.format = g.format;
  construct(s.ctx);
  set_player(s.ctx, 0, g.teams[0]);
  set_player(s.ctx, 1, g.teams[1]);
  start(s.ctx);
  for (const std::string& c : g.choices) {
    const size_t lines = s.out.log.size();
    const uint16_t turn = s.battle.turn;
    if (keep == 1) spare = s.battle;
    if (keep == 2) copy_battle(spare, s.battle);
    choose(s.ctx, c[1] - '1', std::string_view(c).substr(3));
    if (!quiet) n.updates += s.out.log.size() != lines || s.battle.turn != turn;
  }
  if (quiet) n.updates += g.updates;
  n.choices += g.choices.size();
  n.lines += s.out.log.size();
  n.turns += s.battle.turn;
}

void play_text(const Game& g, Count& n, bool joined = false) {
  showdown::Stream s;
  s.joined = joined;
  for (int i = 0; i < 2; i++) s.names.teams[size_t(i)] = g.text[i];
  s.start(g.seed, g.teams[0], g.teams[1], g.format);
  for (const std::string& c : g.choices) {
    const size_t lines = s.out.log.size();
    const uint16_t turn = s.battle.turn;
    s.choose(c[1] - '1', std::string_view(c).substr(3));
    s.lines.clear();
    s.text.clear();
    n.updates += s.out.log.size() != lines || s.battle.turn != turn;
  }
  n.choices += g.choices.size();
  n.lines += s.out.log.size();
  n.turns += s.battle.turn;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: engine_bench FILE [REPEATS] [alone|text]\n");
    return 2;
  }
  std::ifstream in(argv[1]);
  if (!in) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  const int repeats = argc > 2 ? std::atoi(argv[2]) : 1;
  const std::string only = argc > 3 ? argv[3] : "";
  std::vector<Game> games;
  std::string line;
  while (std::getline(in, line)) {
    if (line.starts_with("G ")) {
      games.push_back({});
      if (!showdown::parse_game(line, games.back().format, games.back().seed)) {
        std::fprintf(stderr, "not a seed: %s\n", line.c_str());
        return 2;
      }
    } else if (line.starts_with("T p1 ") || line.starts_with("T p2 ")) {
      const int side = line[3] - '1';
      Game& g = games.back();
      std::string error;
      const auto team = showdown::unpack(std::string_view(line).substr(5), g.text[side], error);
      if (!team) {
        std::fprintf(stderr, "a team the engine cannot hold: %s\n", error.c_str());
        return 2;
      }
      g.teams[side] = *team;
    } else if (line.starts_with("c p")) {
      games.back().choices.push_back(line.substr(2));
    }
  }
  if (only == "quiet") {
    // What each game counts as its updates, from a first playing with the log.
    for (Game& g : games) {
      Count counted;
      try {
        play_alone(g, counted);
      } catch (const Unported&) {
      }
      g.updates = counted.updates;
    }
  }
  for (const char* mode : {"alone", "text", "assigned", "copied", "quiet", "joined"}) {
    if (only.empty() ? mode[0] != 'a' || mode[1] != 'l' ? mode[0] != 't' : false : only != mode) continue;
    Count n;
    const std::clock_t start = std::clock();
    for (int r = 0; r < repeats; r++) {
      for (const Game& g : games) {
        try {
          if (mode[0] == 't' || mode[0] == 'j') play_text(g, n, mode[0] == 'j');
          else play_alone(g, n, mode[0] == 'c' ? 2 : mode[1] == 's' ? 1 : 0, mode[0] == 'q');
        } catch (const Unported&) {
          n.stopped++;
        }
        n.games++;
      }
    }
    const double seconds = double(std::clock() - start) / CLOCKS_PER_SEC;
    std::printf("%-8s %8.0f updates/s %7.0f games/s %8.0f turns/s %9.0f log lines/s  (%llu games, %llu updates, %.2f s of CPU%s)\n",
                mode, double(n.updates) / seconds, double(n.games) / seconds, double(n.turns) / seconds, double(n.lines) / seconds,
                static_cast<unsigned long long>(n.games), static_cast<unsigned long long>(n.updates), seconds,
                n.stopped ? ", SOME GAMES STOPPED" : "");
  }
}
