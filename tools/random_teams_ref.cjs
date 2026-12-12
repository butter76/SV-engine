// What Showdown's Gen 9 random-battle generator makes of a seed: a line a
// team, `<seed>\t<roles>\t<packed team>`, or `<seed>\t!\t<error>` where it
// throws. tests/random_teams_test.cpp makes the same teams with
// src/random_teams.hpp. Odd teams have a `gen5,` seed and even ones a
// `sodium,` seed.
//
// Usage: SHOWDOWN=... node tools/random_teams_ref.cjs [--teams N] [--first K] > FILE
'use strict';
const {showdown, gen5, sodium} = require('./lib.cjs');

const opts = {teams: 1000, first: 1};
for (let i = 2; i < process.argv.length; i += 2) opts[process.argv[i].slice(2)] = +process.argv[i + 1];

const {Teams} = showdown();
const generator = Teams.getGenerator('gen9randombattle', gen5(1n));
const out = [];
for (let k = opts.first; k < opts.first + opts.teams; k++) {
  const mixed = BigInt.asUintN(64, BigInt(k) * 0x9E3779B97F4A7C15n);
  const seed = k % 2 ? gen5(mixed) : sodium(mixed << 64n | BigInt.asUintN(64, mixed * 0xD1B54A32D192ED03n));
  generator.setSeed(seed);
  try {
    const team = generator.getTeam();
    out.push(`${seed}\t${team.map(set => set.role).join(',')}\t${Teams.pack(team)}`);
  } catch (e) {
    out.push(`${seed}\t!\t${String(e.message).split('\n')[0]}`);
  }
  if (out.length >= 4096) process.stdout.write(out.splice(0).join('\n') + '\n');
}
if (out.length) process.stdout.write(out.join('\n') + '\n');
