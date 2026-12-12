// Records seeded Showdown games for the engine to replay: every draw, every
// choice, and everything Showdown sent.
//
// Usage: SHOWDOWN=... node tools/trace.cjs --teams DIR|random|randbats|seeded [--games N] [--first K]
//                                          [--only FILE] [--out FILE] [--sites 1] [--brief 1]
//
// --teams random gives each side six Pokémon of anything Gen 9 has, legal or
// not, in place of teams from files (--only FILE narrows that to the ids the
// file lists: tools/unported.cjs --ported writes one of what the engine has
// ported; --focus FILE gives every Pokémon two moves, and most an ability and
// an item, of those that file lists: tools/unported.cjs --batch writes one);
// --teams randbats gives each side one of Showdown's Gen 9 random-battle
// teams, which are legal.
// --teams seeded gives each side a seed and no team, and the battle makes the
// team of the seed, as `[Gen 9] Random Battle` does on the ladder: the trace
// has the seed (`S p1 <seed>`) and the team made, and the engine must make
// the same team of the seed (src/random_teams.hpp).
// --format gen9ou|gen9randombattle is the format (tools/lib.cjs lists them).
// --out - writes the trace to standard output, for tests/replay.cpp to read
// from a pipe, and the summary to standard error.
// --brief 1 writes the games, teams, draws and choices alone, without what
// Showdown sent: enough to replay the draws, and small enough to keep in git.
// The digest is of the full trace either way.
// --turns N stops each game after N turns. --choices switch has both players
// switch whenever they are offered a switch; --choices move has them never
// switch unless they must.
// --wild N makes one choice in N one a client would not send for its request
// (a move it lacks, a switch to nobody, the wrong kind of choice), lets the
// sides choose in either order and lets a side choose again before the other
// has. --shape 1 gives random teams any size from one to six, sets of one to
// four moves, a species twice and nicknames.
// --opening 1 writes each game up to its first choice: the teams, the battle's
// start and the first requests.
//
// Game k of a run is the same game whatever --first and --games are: its seed
// and its teams depend on k alone. Odd games have a `gen5,` seed and even
// ones a `sodium,` seed, which select Showdown's two generators. --list FILE records the games whose
// numbers the file has, one a line, in place of a range: the ones a soak
// reported, say.
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const {showdown, teamSource, lcg, record, gen5, sodium, COMMIT} = require('./lib.cjs');

const opts = {games: 100, first: 1, format: 'gen9ou', out: '', sites: '', brief: '', opening: '', turns: 0, choices: '', list: '', only: '', focus: '', wild: 0, shape: ''};
for (let i = 2; i < process.argv.length; i += 2) opts[process.argv[i].slice(2)] = process.argv[i + 1];
opts.games = +opts.games;
opts.first = +opts.first;

const S = showdown();
const pairOf = teamSource(S, opts.teams, opts.only, opts.focus, !!opts.shape);

// A draw's call site, for reading a trace by eye: the first frame above the PRNG.
const site = () => {
  const frames = new Error().stack.split('\n').slice(1)
    .filter(f => !/prng\.js|lib\.cjs|trace\.cjs/.test(f));
  const skip = /^Battle\.(random|randomChance|sample)$/;
  for (const f of frames) {
    const m = f.match(/at (?:(\S+) \()?.*?([^/]+)\.js:(\d+)/);
    if (!m) continue;
    const name = m[1] || '<anonymous>';
    if (skip.test(name)) continue;
    return /^(moves|abilities|items|conditions|scripts|rulesets)$/.test(m[2]) ? `${name}@${m[2]}:${m[3]}` : name;
  }
  return '?';
};

const digest = crypto.createHash('sha1');
let fd = null;
const piped = opts.out === '-';
if (piped) {
  fd = 1;
  fs.writeSync(fd, `# showdown ${COMMIT}\n`);
} else if (opts.out) {
  fs.mkdirSync(path.dirname(opts.out), {recursive: true});
  fd = fs.openSync(opts.out, 'w');
  fs.writeSync(fd, `# showdown ${COMMIT}\n`);
}
let updates = 0, turns = 0, lines = 0, bytes = 0, draws = 0;
const numbers = opts.list ? fs.readFileSync(opts.list, 'utf8').split(/\s+/).filter(Boolean).map(Number)
  : Array.from({length: opts.games}, (_, i) => opts.first + i);
for (const g of numbers) {
  // The seed of game g, and the generator its teams and choices come from.
  const rnd = lcg(Math.imul(g, 0x9E3779B1) ^ 0x2026);
  const pair = pairOf(rnd);
  const mixed = BigInt.asUintN(64, BigInt(g) * 0x9E3779B97F4A7C15n);
  const seed = g % 2 ? gen5(mixed) : sodium(mixed << 64n | BigInt.asUintN(64, mixed * 0xD1B54A32D192ED03n));
  const game = record(S, {format: opts.format, seed, teams: pair, rnd, site: opts.sites ? site : null, turns: +opts.turns, choices: opts.choices, wild: +opts.wild});
  const text = game.lines.join('\n') + '\n';
  digest.update(text);
  if (fd !== null) {
    let lines = game.lines;
    if (opts.opening) lines = lines.slice(0, lines.findIndex(l => l.startsWith('c '))).concat(['E']);
    if (opts.brief) lines = lines.filter(l => /^[GSTdcE]/.test(l));
    // The game's number, as a comment the checker reads to say which game
    // a difference is in.
    fs.writeSync(fd, `# game ${g}\n` + lines.join('\n') + '\n');
  }
  updates += game.updates;
  turns += game.turns;
  lines += game.lines.length;
  bytes += Buffer.byteLength(text);
  for (const line of game.lines) if (line.charCodeAt(0) === 100) draws++;
}
if (fd !== null && !piped) fs.closeSync(fd);
(piped ? console.error : console.log)(`${opts.format}: ${numbers.length} games from ${numbers[0]}, ${updates} updates, ${turns} turns, ` +
  `${draws} draws, ${lines} lines, ${(bytes / 1e6).toFixed(1)} MB, sha1 ${digest.digest('hex').slice(0, 16)}`);
