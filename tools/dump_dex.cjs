// Gen 9 as the pinned Showdown has it: the data tables, and the list of
// callbacks a port has to carry.
//
// Usage: SHOWDOWN=... node tools/dump_dex.cjs [--format ID] [--out DIR]
'use strict';
const fs = require('fs');
const path = require('path');
const {showdown, COMMIT, FORMATS} = require('./lib.cjs');
const {build} = require('./dex.cjs');

const opts = {format: 'gen9ou', out: 'build/dex'};
for (let i = 2; i < process.argv.length; i += 2) opts[process.argv[i].slice(2)] = process.argv[i + 1];

const S = showdown();
const {dex, plain, callbacks} = build(S, FORMATS);

// ---------------------------------------------------------------------------
// Which standalone conditions Gen 9 can reach: named by the simulator's own
// source, or by the source or static fields of something already reachable.
// A coarse test (a string literal anywhere counts), so it only over-includes.
// ---------------------------------------------------------------------------
const conditionIds = new Set(plain.condition.map(c => c.id));
const core = ['battle', 'battle-actions', 'pokemon', 'side', 'field', 'battle-queue']
  .map(f => fs.readFileSync(path.join(S.root, 'dist', 'sim', f + '.js'), 'utf8')).join('\n');
const scripts = JSON.stringify(dex.data.Scripts, (k, v) => (typeof v === 'function' ? v.toString() : v));
const words = text => new Set(text.toLowerCase().match(/[a-z0-9]+/g) || []);
const reach = new Set();
const frontier = [];
const absorb = text => { for (const w of words(text)) if (conditionIds.has(w) && !reach.has(w)) { reach.add(w); frontier.push(w); } };
absorb(core);
absorb(scripts);
for (const kind of ['move', 'ability', 'item', 'rule']) absorb(JSON.stringify(plain[kind]));
for (const c of callbacks) if (c.kind !== 'condition') absorb(c.source);
while (frontier.length) {
  const id = frontier.pop();
  absorb(JSON.stringify(plain.condition.find(c => c.id === id)));
  for (const c of callbacks) if (c.kind === 'condition' && c.id === id) absorb(c.source);
}
const reachable = c => c.kind !== 'condition' || reach.has(c.id);

// ---------------------------------------------------------------------------
// Write and report.
// ---------------------------------------------------------------------------
fs.mkdirSync(opts.out, {recursive: true});
for (const [kind, list] of Object.entries(plain)) {
  fs.writeFileSync(path.join(opts.out, kind + '.json'), JSON.stringify(list, null, 1));
}
const kept = callbacks.filter(reachable);
fs.writeFileSync(path.join(opts.out, 'callbacks.json'), JSON.stringify({commit: COMMIT, format: opts.format, callbacks: kept}, null, 1));

console.log(`Showdown ${COMMIT.slice(0, 7)}, ${opts.format}`);
for (const kind of ['species', 'move', 'ability', 'item', 'condition', 'rule']) {
  const mine = callbacks.filter(c => c.kind === kind);
  const live = mine.filter(reachable);
  const distinct = new Map(live.map(c => [c.hash, c.lines]));
  console.log(`${kind.padEnd(10)} ${String(plain[kind].length).padStart(4)} entries, ${String(new Set(live.map(c => c.id)).size).padStart(4)} with code, ` +
    `${String(live.length).padStart(4)} handlers (${live.filter(c => c.constant).length} constants), ` +
    `${String([...distinct.values()].reduce((a, b) => a + b, 0)).padStart(5)} distinct lines` +
    (kind === 'condition' ? `  (${reach.size} of ${conditionIds.size} reachable)` : ''));
}
console.log('unreachable conditions: ' + [...conditionIds].filter(id => !reach.has(id)).join(' '));
console.log('rules with code: ' + [...new Set(callbacks.filter(c => c.kind === 'rule').map(c => c.id))].join(' '));

const byName = {};
for (const c of kept) byName[c.name] = (byName[c.name] || 0) + 1;
const names = Object.entries(byName).sort((a, b) => b[1] - a[1]);
console.log(`${names.length} callback names; the most used: ` + names.slice(0, 14).map(([n, k]) => `${n} ${k}`).join(', '));
