// Gen 9 as the pinned Showdown has it, for the tools that dump it, generate
// C++ from it or count its callbacks: the static data, and the handlers apart
// from it. Gen 9 is Showdown's base data, so there is no mod to resolve.
//
// What is in: everything Showdown does not mark nonstandard in Gen 9 (so no
// Mega Evolution, Z-Moves or Dynamax, which Scarlet and Violet lack), the
// cosmetic forms, and every condition.
'use strict';
const crypto = require('crypto');

// A handler is any function, or a constant under an event name: Showdown
// accepts `onLockMove: 'bide'` or `onTry: false` where it accepts a function.
// `onXPriority`, `onXOrder` and `onXSubOrder` are data about a handler.
const isRank = key => /^on[A-Z].*(Priority|Order|SubOrder)$/.test(key);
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
    move: dex.moves.all().filter(legal).map(e => strip('move', e.id, e)),
    // `No Ability` is an ability too: what a set with none of its own is given.
    ability: dex.abilities.all().filter(e => legal(e) || e.id === 'noability').map(e => strip('ability', e.id, e)),
    item: dex.items.all().filter(legal).map(e => strip('item', e.id, e)),
    condition: Object.keys(dex.data.Conditions).map(id => strip('condition', id, dex.conditions.get(id))),
    rule: [...formats.map(f => f.format), ...rules].map(e => strip('rule', e.id, e)),
    type: dex.types.all().filter(t => t.exists && !t.isNonstandard).map(t => strip('type', t.id, t)),
    nature: dex.natures.all().map(n => strip('nature', n.id, n)),
  };
  return {dex, plain, callbacks, format, rules, formats};
}

module.exports = {build, isHandler, isRank, TABLES};
