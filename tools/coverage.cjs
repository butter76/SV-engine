// How often each handler of the checklist (build/dex/callbacks.json) runs in
// recorded games, so that "zero differences" can be read against what the
// games exercised. Functions are counted by wrapping them in Showdown's data
// before any battle is built; a constant handler cannot be wrapped and is
// reported apart.
//
// The games are those of tools/trace.cjs with the same arguments, and the
// digest printed must equal its digest: the wrapping changes nothing.
//
// Usage: SHOWDOWN=... node tools/coverage.cjs --teams DIR|random|randbats [--games N] [--first K] [--list FILE]
//                                             [--only FILE] [--focus FILE] [--turns N] [--choices switch|move]
//                                             [--format ID] [--out FILE]
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const {showdown, teamSource, lcg, record, gen5, sodium} = require('./lib.cjs');

const opts = {games: 100, first: 1, format: 'gen9ou', out: 'build/coverage.json', checklist: 'build/dex/callbacks.json',
  turns: 0, choices: '', list: '', only: '', focus: ''};
for (let i = 2; i < process.argv.length; i += 2) opts[process.argv[i].slice(2)] = process.argv[i + 1];
opts.games = +opts.games;
opts.first = +opts.first;

const S = showdown();
// A species' handlers are those of the condition of its base species' id,
// the same functions, and are counted there.
const checklist = JSON.parse(fs.readFileSync(opts.checklist, 'utf8')).callbacks.filter(c => c.kind !== 'species');

// Wrap in the raw tables, which every Move, Ability, Item, Condition and
// Format object is later built from. A condition the checklist has from a
// move outside Gen 9 (Heal Block's) is under that move, or an ability or an
// item, as Showdown itself looks for it.
const data = S.Dex.data;
const RAW = {move: 'Moves', ability: 'Abilities', item: 'Items', condition: 'Conditions', rule: 'Rulesets'};
const entryOf = c => {
  const entry = data[RAW[c.kind]][c.id];
  if (entry || c.kind !== 'condition') return entry;
  for (const table of [data.Moves, data.Abilities, data.Items]) {
    if (Object.prototype.hasOwnProperty.call(table, c.id) && table[c.id].condition) return table[c.id].condition;
  }
  return undefined;
};
const counts = new Map();
const wrapped = new WeakSet();
const missing = [];
const key = c => `${c.kind}:${c.id}:${c.path}`;
for (const c of checklist) {
  if (c.constant) continue;
  const keys = c.path.split('.');
  const holder = keys.slice(0, -1).reduce((o, k) => (o == null ? o : o[k]), entryOf(c));
  const fn = holder && holder[keys[keys.length - 1]];
  if (typeof fn !== 'function') {
    missing.push(key(c));
    continue;
  }
  const k = key(c);
  counts.set(k, 0);
  // Two entries can share one function (an entry that inherits another's):
  // each then counts the runs of both.
  if (wrapped.has(fn)) continue;
  const wrapper = function (...args) {
    counts.set(k, counts.get(k) + 1);
    return fn.apply(this, args);
  };
  wrapped.add(wrapper);
  holder[keys[keys.length - 1]] = wrapper;
}

// The games of tools/trace.cjs: the same seeds, teams and choices.
const pairOf = teamSource(S, opts.teams, opts.only, opts.focus);
const digest = crypto.createHash('sha1');
const numbers = opts.list ? fs.readFileSync(opts.list, 'utf8').split(/\s+/).filter(Boolean).map(Number)
  : Array.from({length: opts.games}, (_, i) => opts.first + i);
let updates = 0;
for (const g of numbers) {
  const rnd = lcg(Math.imul(g, 0x9E3779B1) ^ 0x2026);
  const pair = pairOf(rnd);
  const mixed = BigInt.asUintN(64, BigInt(g) * 0x9E3779B97F4A7C15n);
  const seed = g % 2 ? gen5(mixed) : sodium(mixed << 64n | BigInt.asUintN(64, mixed * 0xD1B54A32D192ED03n));
  const game = record(S, {format: opts.format, seed, teams: pair, rnd, turns: +opts.turns, choices: opts.choices});
  digest.update(game.lines.join('\n') + '\n');
  updates += game.updates;
}

const functions = checklist.filter(c => !c.constant);
const rows = functions.map(c => ({kind: c.kind, id: c.id, path: c.path, runs: counts.get(key(c)) || 0, wrapped: counts.has(key(c))}));
const hit = rows.filter(r => r.runs > 0);
console.log(`${opts.format}: ${numbers.length} games from ${numbers[0]}, ${updates} updates, sha1 ${digest.digest('hex').slice(0, 16)}`);
console.log(`${functions.length} functions in the checklist, ${rows.filter(r => r.wrapped).length} wrapped, ` +
  `${hit.length} ran (${(100 * hit.length / functions.length).toFixed(1)}%), ${checklist.length - functions.length} constants not counted`);
if (missing.length) console.log(`not found in Showdown's raw data (${missing.length}): ${missing.slice(0, 12).join(' ')}`);
for (const kind of ['move', 'ability', 'item', 'condition', 'rule']) {
  const mine = rows.filter(r => r.kind === kind);
  const never = mine.filter(r => !r.runs);
  console.log(`${kind.padEnd(10)} ${String(mine.length - never.length).padStart(4)} of ${String(mine.length).padStart(4)} ran; never: ` +
    never.slice(0, 10).map(r => `${r.id}.${r.path}`).join(' ') + (never.length > 10 ? ` +${never.length - 10}` : ''));
}
const top = [...hit].sort((a, b) => b.runs - a.runs).slice(0, 12);
console.log('most run, per update: ' + top.map(r => `${r.id}.${r.path} ${(r.runs / updates).toFixed(2)}`).join(', '));

fs.mkdirSync(path.dirname(opts.out), {recursive: true});
fs.writeFileSync(opts.out, JSON.stringify({opts, updates, rows}, null, 1));
