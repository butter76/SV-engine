// Replays recorded Showdown games (tools/trace.cjs) on the engine and
// compares the two line by line: every draw with its arguments, its result
// and where in the log it fell, every choice and what refusing it sent,
// every log line, and every request.
//
// A game whose teams the engine cannot hold is skipped. A game that reaches
// something not yet ported stops there, after everything before it was
// compared; both are counted by reason. The battle's closing `e` line, which
// repeats the teams and the input, is not compared.
//
// Usage: replay FILE [--complete]
//
// FILE may be `-`, to read a trace that tools/trace.cjs is writing to a pipe.
//
// With --complete every game must run to its end: one that is skipped or
// stops fails the run, as a line that differs does.

#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

#include "random_teams.hpp"
#include "showdown/stream.hpp"
#include "view.hpp"

using namespace sv;

namespace {

struct Game {
  std::string format; // `gen9ou`
  std::string seed;
  std::string teams[2];
  std::string team_seeds[2]; // `S p1 <seed>`: the player brought a seed and no team
  std::vector<std::string> lines; // everything after the teams
  uint64_t line = 0;
  std::string number; // from the `# game K` comment before it, if there was one
};

struct Tally {
  uint64_t games = 0, skipped = 0, stopped = 0, matched = 0, failures = 0;
  uint64_t lines = 0, draws = 0, choices = 0, requests = 0, views = 0;
  std::map<std::string, int> skips, stops;
};

void fail(const Game& g, Tally& t, size_t at, const std::string& want, const std::string& have) {
  size_t byte = 0;
  while (byte < want.size() && byte < have.size() && want[byte] == have[byte]) byte++;
  const size_t from = byte > 70 ? byte - 70 : 0;
  std::fprintf(stderr, "game %sat line %llu, its line %zu, byte %zu\n  Showdown: %s\n  engine:   %s\n",
               g.number.empty() ? "" : (g.number + " ").c_str(), static_cast<unsigned long long>(g.line), at, byte,
               want.substr(from, 170).c_str(), have.substr(from, 170).c_str());
  t.failures++;
}

void check(const Game& g, Tally& t) {
  t.games++;
  showdown::Stream stream;
  stream.names.players = {"A", "B"}; // as tools/lib.cjs names them
  PRNG seed;
  if (!showdown::parse_seed(g.seed, seed)) return fail(g, t, 0, "a seed", g.seed);
  const int format = format_index(g.format);
  if (format < 0) return fail(g, t, 0, "a format the engine runs", g.format);
  Team teams[2];
  for (int side = 0; side < 2; side++) {
    std::string error;
    const auto team = showdown::unpack(g.teams[side], stream.names.teams[side], error);
    if (!team) {
      t.skipped++;
      t.skips[error]++;
      return;
    }
    teams[side] = *team;
    // A player who brought a seed and no team: the team is the engine's to
    // make, and must be the one Showdown made, which the trace has.
    if (!g.team_seeds[side].empty()) {
      PRNG own;
      if (!showdown::parse_seed(g.team_seeds[side], own)) return fail(g, t, 0, "a seed", g.team_seeds[side]);
      const Team made = random_battle::random_team(own).team;
      const showdown::TeamNames names = showdown::names_of(made);
      bool same = made.size == team->size;
      for (int i = 0; same && i < made.size; i++) {
        const Set& a = made.sets[size_t(i)];
        const Set& b = team->sets[size_t(i)];
        same = a.species == b.species && a.level == b.level && a.gender == b.gender && a.happiness == b.happiness && a.item == b.item &&
               a.ability == b.ability && a.moves == b.moves && a.nature == b.nature && a.evs == b.evs && a.ivs == b.ivs &&
               a.tera_type == b.tera_type && a.shiny == b.shiny && names.names[size_t(i)] == stream.names.teams[side].names[size_t(i)] &&
               names.pokeballs[size_t(i)] == stream.names.teams[side].pokeballs[size_t(i)];
      }
      if (!same) return fail(g, t, 0, "the team of the seed " + g.team_seeds[side], g.teams[side]);
      teams[side] = made;
      stream.names.teams[side] = names;
    }
  }

  // The engine's lines are compared as they come; where it has no more, the
  // trace's next line must be a choice, which is then made.
  size_t want = 0, have = 0;
  std::string stop;
  const auto compare = [&] {
    for (; have < stream.lines.size(); have++, want++) {
      const std::string& mine = stream.lines[have];
      if (want >= g.lines.size()) return fail(g, t, want, "<the end>", mine), false;
      if (g.lines[want] != mine) {
        fail(g, t, want, g.lines[want], mine);
        // With REPLAY_CONTEXT set, what each side has next.
        if (std::getenv("REPLAY_CONTEXT")) {
          for (size_t i = 0; i < 40 && (want + i < g.lines.size() || have + i < stream.lines.size()); i++) {
            const std::string a = want + i < g.lines.size() ? g.lines[want + i].substr(0, 100) : "";
            const std::string b = have + i < stream.lines.size() ? stream.lines[have + i].substr(0, 100) : "";
            std::fprintf(stderr, "    %-100s | %s\n", a.c_str(), b.c_str());
          }
        }
        return false;
      }
      t.lines++;
      t.draws += mine[0] == 'd';
      t.choices += mine[0] == 'c';
      t.requests += mine.find("|request|") != std::string::npos;
    }
    return true;
  };
  try {
    stream.start(seed, teams[0], teams[1], uint8_t(format));
    while (compare() && want < g.lines.size()) {
      const std::string& next = g.lines[want];
      if (next.starts_with("x ")) {
        stream.force(std::string_view(next).substr(2));
        continue;
      }
      if (!next.starts_with("c p")) return fail(g, t, want, next, "<nothing>");
      stream.choose(next[3] - '1', std::string_view(next).substr(5));
    }
  } catch (const Unported& u) {
    stop = u.what;
  }
  // A failure was reported where it was found. What the engine wrote before
  // it stopped is compared too.
  const uint64_t failures = t.failures;
  if (have < stream.lines.size() && !stop.empty()) compare();
  if (t.failures != failures || have < stream.lines.size()) return;
  if (!stop.empty()) {
    t.stopped++;
    t.stops[stop]++;
    return;
  }
  // Each player's channel of the log (view.hpp) must be what Showdown's
  // stream sends that player: of a split line its own side's half, and of a
  // line for the other side alone, nothing.
  for (int side = 0; side < 2; side++) {
    View view(side);
    showdown::Names shown = stream.names;
    std::vector<std::string> all;
    for (const Line& line : stream.out.log) {
      if (line.removed) continue;
      all.clear();
      showdown::write(line, stream.battle, stream.names, all);
      const std::string& sent = all.size() == 1 ? all[0] : all[0] == (side == 0 ? "|split|p1" : "|split|p2") ? all[1] : all[2];
      Line mine;
      std::string text;
      if (view.line(line, mine)) {
        for (int k = 0; k < view.seen; k++) {
          shown.teams[size_t(1 - side)].names[size_t(k)] = stream.names.teams[size_t(1 - side)].names[view.index[size_t(k)]];
        }
        text = showdown::line_text(mine, stream.battle, shown, true);
      }
      if (text != sent) return fail(g, t, 0, sent, text);
      t.views++;
    }
  }
  t.matched++;
}

} // namespace

int main(int argc, char** argv) {
  const bool complete = argc == 3 && std::string(argv[2]) == "--complete";
  if (argc != 2 && !complete) {
    std::fprintf(stderr, "usage: replay FILE [--complete]\n");
    return 2;
  }
  std::ifstream file;
  if (std::string(argv[1]) != "-") {
    file.open(argv[1]);
    if (!file) {
      std::fprintf(stderr, "cannot open %s\n", argv[1]);
      return 2;
    }
  }
  std::istream& in = file.is_open() ? static_cast<std::istream&>(file) : std::cin;
  Tally t;
  Game g;
  std::string line, number;
  uint64_t n = 0;
  while (std::getline(in, line)) {
    n++;
    if (line.starts_with("# game ")) {
      number = line.substr(7);
    } else if (line.starts_with("G ")) {
      g = Game{};
      g.line = n;
      g.number = number;
      g.seed = line.substr(line.rfind(' ') + 1);
      g.format = line.substr(2, line.rfind(' ') - 2);
    } else if (line.starts_with("T p1 ")) {
      g.teams[0] = line.substr(5);
    } else if (line.starts_with("T p2 ")) {
      g.teams[1] = line.substr(5);
    } else if (line.starts_with("S p1 ") || line.starts_with("S p2 ")) {
      g.team_seeds[line[3] - '1'] = line.substr(5);
    } else if (line == "E") {
      check(g, t);
    } else if (line.starts_with("d ")) {
      // d <from> <to> <result> <log lines> [<call site>]
      size_t end = 0;
      for (int spaces = 0; end < line.size(); end++) {
        if (line[end] == ' ' && ++spaces == 5) break;
      }
      g.lines.push_back(line.substr(0, end));
    } else if (!line.starts_with("e ") && !line.starts_with("#")) {
      g.lines.push_back(line);
    }
  }
  std::printf("%llu games: %llu matched to the end, %llu stopped at something not ported, %llu skipped, %llu failures\n",
              static_cast<unsigned long long>(t.games), static_cast<unsigned long long>(t.matched),
              static_cast<unsigned long long>(t.stopped), static_cast<unsigned long long>(t.skipped),
              static_cast<unsigned long long>(t.failures));
  std::printf("lines compared and equal: %llu, of them %llu draws, %llu choices, %llu requests\n",
              static_cast<unsigned long long>(t.lines), static_cast<unsigned long long>(t.draws),
              static_cast<unsigned long long>(t.choices), static_cast<unsigned long long>(t.requests));
  std::printf("lines of the players' views equal: %llu\n", static_cast<unsigned long long>(t.views));
  for (const auto& [why, count] : t.stops) std::printf("  stopped %d: %s\n", count, why.c_str());
  for (const auto& [why, count] : t.skips) std::printf("  skipped %d: %s\n", count, why.c_str());
  // With REPLAY_COVERAGE=FILE, how often each handler ran: `kind id callback count`.
  if (const char* coverage = std::getenv("REPLAY_COVERAGE")) {
    std::ofstream out(coverage);
    for (int i = 0; i < detail::ROWS; i++) {
      const uint32_t calls = detail::CALLS[size_t(i)];
      if (!calls) continue;
      const Handler& h = HANDLERS[detail::TABLE.row[size_t(i)]];
      out << describe(Effect{h.kind, h.id}, h.callback) << ' ' << calls << '\n';
    }
  }
  if (complete && (t.stopped || t.skipped)) return 1;
  return t.failures || !(t.matched + t.stopped) ? 1 : 0;
}
