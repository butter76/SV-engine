// Lists the checklist's callbacks (build/dex/callbacks.json, from
// tools/dump_dex.cjs) that no SV_HANDLER under src/ registers, by kind.
//
// Usage: node tools/unported.cjs [--show ID ...] [--ported FILE] [--list KIND]
//
// --show prints Showdown's source of every callback of the effects named,
// registered or not, with the SV_HANDLER line each is written under.
// --ported FILE writes the ids of the moves, abilities and items all of
// whose handlers are registered (and those of the conditions they name), as
// tools/trace.cjs --only reads them: teams of what the engine has ported.
// --list KIND prints the ids of that kind (move, ability, item, condition)
// that still have a handler to port, one a line.
'use strict';
const fs = require('fs');
const path = require('path');

const root = path.join(__dirname, '..');
const dex = name => JSON.parse(fs.readFileSync(path.join(root, 'build/dex', name + '.json'), 'utf8'));
const {callbacks} = dex('callbacks');
const idents = dex('idents');
const toIdent = Object.fromEntries(['Move', 'Ability', 'Item', 'Condition', 'Rule'].map(k =>
  [k, Object.fromEntries(Object.entries(idents[k]).map(([ident, id]) => [id, ident]))]));

// Every registration under src/.
const registered = new Set();
const walk = dir => {
  for (const f of fs.readdirSync(dir, {withFileTypes: true})) {
    const p = path.join(dir, f.name);
    if (f.isDirectory()) walk(p);
    else if (f.name.endsWith('.hpp')) {
      for (const m of fs.readFileSync(p, 'utf8').matchAll(/SV_(?:SAME_)?HANDLER\(\s*(\w+),\s*(\w+),\s*(\w+)/g)) registered.add(`${m[1]} ${m[2]} ${m[3]}`);
    }
  }
};
walk(path.join(root, 'src'));

const KIND = {move: 'Move', ability: 'Ability', item: 'Item', condition: 'Condition', rule: 'Rule'};
const NESTED = {'secondary.onHit': 'secondaryOnHit', 'self.onHit': 'selfOnHit', 'fling.effect': 'flingEffect'};
// A battle never runs the team validator's handlers.
const UNUSED = new Set(['onValidateTeam', 'onValidateSet', 'onValidateRule', 'onChangeSet']);
// The SV_HANDLER a checklist entry is written under, or null for one a battle never runs.
function handlerOf(c) {
  if (c.kind === 'species' || UNUSED.has(c.name)) return null;
  if (c.path.startsWith('condition.')) return ['Condition', toIdent.Condition[c.id], c.name];
  if (NESTED[c.path]) return [KIND[c.kind], toIdent[KIND[c.kind]][c.id], NESTED[c.path]];
  return [KIND[c.kind], toIdent[KIND[c.kind]][c.id], c.name];
}
const isRegistered = c => {
  const h = handlerOf(c);
  return !h || registered.has(h.join(' '));
};

const args = process.argv.slice(2);
if (args[0] === '--show') {
  for (const c of callbacks) {
    if (!args.slice(1).includes(c.id)) continue;
    const h = handlerOf(c);
    console.log(`== ${c.kind} ${c.id} ${c.path}  ${h ? `SV_HANDLER(${h.join(', ')})` : '(not run by a battle)'}${isRegistered(c) && h ? '  [registered]' : ''}\n${c.source}`);
  }
} else if (args[0] === '--list') {
  const ids = new Set();
  for (const c of callbacks) {
    const nested = c.path.startsWith('condition.');
    if ((nested ? 'condition' : c.kind) === args[1] && !isRegistered(c)) ids.add(c.id);
  }
  console.log([...ids].join('\n'));
} else if (args[0] === '--ported') {
  const left = new Set(); // `kind id` with something unported
  for (const c of callbacks) if (!isRegistered(c)) left.add(`${c.path.startsWith('condition.') ? 'condition' : c.kind} ${c.id}`);
  const conditionDone = id => !left.has(`condition ${id}`);
  const toID = text => String(text || '').toLowerCase().replace(/[^a-z0-9]+/g, '');
  const moves = [];
  for (const m of dex('move')) {
    if (m.id === 'struggle') continue;
    const named = [m, m.self, m.secondary, ...(m.secondaries || [])].filter(Boolean)
      .flatMap(o => ['status', 'volatileStatus', 'sideCondition', 'slotCondition', 'pseudoWeather', 'terrain', 'weather'].map(k => toID(o[k]))).filter(Boolean);
    if (m.flags.charge) named.push('twoturnmove');
    if (m.flags.recharge) named.push('mustrecharge');
    if (left.has(`move ${m.id}`) || !conditionDone(m.id) || named.some(id => !conditionDone(id))) continue;
    moves.push(m.id);
  }
  const done = (kind, list) => list.filter(e => !left.has(`${kind} ${e.id}`) && conditionDone(e.id)).map(e => e.id);
  const out = {moves, abilities: done('ability', dex('ability')).filter(id => id !== 'noability'), items: done('item', dex('item'))};
  fs.writeFileSync(args[1], JSON.stringify(out));
  console.log(`${args[1]}: ${out.moves.length} moves, ${out.abilities.length} abilities, ${out.items.length} items ported`);
} else {
  const groups = new Map();
  let total = 0, run = 0;
  for (const c of callbacks) {
    const h = handlerOf(c);
    if (!h) continue;
    run++;
    if (registered.has(h.join(' '))) continue;
    total++;
    const group = c.kind + (c.path.includes('.') ? '/' + c.path.slice(0, c.path.lastIndexOf('.')) : '');
    if (!groups.has(group)) groups.set(group, []);
    groups.get(group).push(`${c.id}.${c.path.split('.').pop()}`);
  }
  for (const [group, list] of groups) console.log(`${group} ${list.length}\n  ${list.join(' ')}`);
  console.log(`not registered: ${total} of ${run}`);
}
