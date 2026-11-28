// Gen 9 as the pinned Showdown has it, for the tools that dump it, generate
// C++ from it or count its callbacks: the static data, and the handlers apart
// from it. Gen 9 is Showdown's base data, so there is no mod to resolve.
//
// What is in: everything Showdown does not mark nonstandard in Gen 9 (so no
// Mega Evolution, Z-Moves or Dynamax, which Scarlet and Violet lack), the
// cosmetic forms, and every condition.
'use strict';
const crypto = require('crypto');
const fs = require('fs');
const path = require('path');

// A handler is any function, or a constant under an event name: Showdown
// accepts `onLockMove: 'bide'` or `onTry: false` where it accepts a function.
// `onXPriority`, `onXOrder` and `onXSubOrder` are data about a handler.
// (`onFractionalPriority` and `onModifyPriority` are handlers of events whose names end in Priority.)
const isRank = key => /^on[A-Z].*(Priority|Order|SubOrder)$/.test(key) && !/^on(Fractional|Modify)Priority$/.test(key);
const isHandler = (key, v) =>
  typeof v === 'function' || (/^on[A-Z]/.test(key) && !isRank(key) && v !== undefined);

const TABLES = {move: 'moves', ability: 'abilities', item: 'items', condition: 'conditions'};

function build(S, formatIds) {
  if (!Array.isArray(formatIds)) formatIds = [formatIds];
  const dex = S.Dex.mod('gen9');
  const legal = e => e.exists && !e.isNonstandard;

  const callbacks = [];
  const strip = (kind, id, obj, keys = []) => {
    if (Array.isArray(obj)) return obj.map((v, i) => strip(kind, id, v, keys.concat(i)));
    if (!obj || typeof obj !== 'object') return obj;
    const out = {};
    for (const key of Object.keys(obj)) {
      const v = obj[key];
      // A move's `secondaries` is `[secondary]` again.
      if (key === 'secondaries' && obj.secondary) {
        if (v.length !== 1 || v[0] !== obj.secondary) throw new Error(`${id}: secondaries is not [secondary]`);
        continue;
      }
      if (kind === 'species' && key === 'learnset') continue;
      // A format's rule table is the rules again.
      if (kind === 'rule' && key === 'ruleTable') continue;
      if (isHandler(key, v)) {
        const constant = typeof v !== 'function';
        const source = constant ? JSON.stringify(v) : v.toString();
        callbacks.push({
          kind, id, path: keys.concat(key).join('.'), name: key, constant,
          lines: source.split('\n').length,
          hash: crypto.createHash('sha1').update(source).digest('hex').slice(0, 12),
          source,
        });
      } else if (v !== undefined) {
        out[key] = strip(kind, id, v, keys.concat(key));
      }
    }
    return out;
  };

  // Each format with its rules, in the rule table's order (the order their
  // onBegins run and they are put on the field in).
  const formats = formatIds.map(id => {
    const format = dex.formats.get(id);
    const ruleTable = dex.formats.getRuleTable(format);
    const rules = [...ruleTable.keys()].filter(r => !'+*-!'.includes(r.charAt(0))).map(r => dex.formats.get(r)).filter(r => r.exists);
    return {format, ruleTable, rules};
  });
  const format = formats[0].format;
  const rules = [];
  for (const f of formats) for (const r of f.rules) if (!rules.some(x => x.id === r.id)) rules.push(r);
  const plain = {
    // A cosmetic form (a Vivillon pattern) is a species of its own to a
    // battle, though the list of species leaves it out.
    species: dex.species.all().filter(legal).flatMap(e => [e, ...(e.cosmeticFormes || []).map(f => dex.species.get(f))])
      .filter((e, i, all) => all.findIndex(o => o.id === e.id) === i)
      .map(e => strip('species', e.id, e)),
    // Metronome also calls the moves Showdown marks Unobtainable, which no set can have.
    move: dex.moves.all().filter(e => legal(e) || (e.exists && e.isNonstandard === 'Unobtainable' && e.flags.metronome))
      .map(e => strip('move', e.id, e)),
    // `No Ability` is an ability too: what a set with none of its own is given.
    ability: dex.abilities.all().filter(e => legal(e) || e.id === 'noability').map(e => strip('ability', e.id, e)),
    item: dex.items.all().filter(legal).map(e => strip('item', e.id, e)),
    condition: Object.keys(dex.data.Conditions).map(id => strip('condition', id, dex.conditions.get(id))),
    rule: [...formats.map(f => f.format), ...rules].map(e => strip('rule', e.id, e)),
    type: dex.types.all().filter(t => t.exists && !t.isNonstandard).map(t => strip('type', t.id, t)),
    nature: dex.natures.all().map(n => strip('nature', n.id, n)),
  };
  // Conditions that things in scope bring about though what carries them is
  // not in scope: Psychic Noise gives the volatile of Heal Block, a move Gen 9
  // does not have. Every id the sources or the data use as a volatile, a side
  // condition or the like is looked up; one that a move, ability or item
  // outside the tables carries is a condition of its own here.
  const toID = text => String(text).toLowerCase().replace(/[^a-z0-9]+/g, '');
  const core = ['battle', 'battle-actions', 'pokemon', 'side', 'field', 'battle-queue']
    .map(f => fs.readFileSync(path.join(S.root, 'dist', 'sim', f + '.js'), 'utf8')).join('\n');
  const named = new Set();
  const scan = text => {
    for (const m of text.matchAll(/(?:addVolatile|removeVolatile|getVolatile|addSideCondition|removeSideCondition|getSideCondition|addSlotCondition|removeSlotCondition|addPseudoWeather|removePseudoWeather|getPseudoWeather|isTerrain|setTerrain|isWeather|setWeather|setStatus|trySetStatus|hasVolatile)\(\s*(?:\w+,\s*)?["']([A-Za-z0-9 :-]+)["']/g)) named.add(toID(m[1]));
    for (const m of text.matchAll(/(?:volatiles|sideConditions|pseudoWeather|slotConditions\[[^\]]+\])\[["']([a-z0-9]+)["']\]/g)) named.add(m[1]);
    for (const m of text.matchAll(/(?:volatiles|sideConditions|pseudoWeather)\.([a-z0-9]+)\b/g)) named.add(m[1]);
    // An effect made up by name: `this.dex.conditions.get('High Jump Kick')` for its crash.
    for (const m of text.matchAll(/conditions\.get\(\s*["']([A-Za-z0-9 :'-]+)["']\s*\)/g)) named.add(toID(m[1]));
  };
  scan(core);
  for (const c of callbacks) scan(c.source);
  for (const m of plain.move) {
    for (const k of ['volatileStatus', 'sideCondition', 'slotCondition', 'pseudoWeather', 'terrain', 'weather', 'status']) {
      for (const o of [m, m.self, m.secondary, ...(m.secondaries || [])]) if (o && o[k]) named.add(toID(o[k]));
    }
  }
  const have = new Set([...plain.condition, ...plain.move, ...plain.ability, ...plain.item].map(e => e.id));
  const pending = [...named];
  while (pending.length) {
    const id = pending.pop();
    if (!id || have.has(id) || id === 'includes' || id === 'constructor') continue;
    have.add(id);
    let holder = null, found = null;
    for (const [kind, table] of [['Move', dex.data.Moves], ['Ability', dex.data.Abilities], ['Item', dex.data.Items]]) {
      if (Object.prototype.hasOwnProperty.call(table, id) && table[id].condition) holder = kind, found = table[id];
      if (holder) break;
    }
    if (!holder) continue;
    const before = callbacks.length;
    const stripped = strip('condition', id, found.condition);
    plain.condition.push({...stripped, id, name: found.name || id, outsideHolder: holder});
    for (const c of callbacks.slice(before)) {
      const seen = named.size;
      scan(c.source);
      if (named.size !== seen) for (const n of named) if (!have.has(n)) pending.push(n);
    }
  }
  return {dex, plain, callbacks, format, rules, formats, named};
}

module.exports = {build, isHandler, isRank, TABLES};
