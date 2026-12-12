// The reference side of tests/data_test.cpp: Gen 9's static data read straight
// from the pinned Showdown and written one fact per line, sorted. The C++
// tables must print the same lines. It shares no code with
// tools/gen_tables.cjs or tools/dex.cjs, so an error in the generator's
// encoding shows here.
//
// What is in: everything Showdown does not mark nonstandard in Gen 9, the
// cosmetic formes, and the ability `No Ability`. What the generator adds of
// its own is not Showdown's to state, and the test leaves it out as well:
//
//   - the moves `recharge` and `confused`, which are no entries of Showdown's
//     data (the move a recharging Pokémon is locked into, and the one made up
//     for the damage of confusion);
//   - conditions Showdown has no data for (ConditionData::bare): ids its
//     sources use as a volatile or the like, which the generator finds by
//     reading those sources. A move that charges, or that cannot be used
//     twice, is one Showdown's own code makes a volatile of (`twoturnmove`
//     and useMove add `move.id`), so those are stated here all the same.
//
// The type `???` has no entry in Showdown's type chart either, but moves and
// Pokémon are given it; it is stated with nothing in its row. The conditions
// in OUTSIDE are carried by moves outside Gen 9 that things inside bring
// about; they are named here, and their facts read from Showdown like the rest.
//
// Usage: SHOWDOWN=... node tools/tables_ref.cjs > tests/fixtures/tables.txt
'use strict';
const {showdown, FORMATS} = require('./lib.cjs');

const path = require('path');
const {Dex, Teams, root} = showdown();
const dex = Dex.mod('gen9');
const legal = e => e.exists && !e.isNonstandard;
const id = v => (v === undefined || v === null || v === '' || v === false ? '-' : String(v).toLowerCase().replace(/[^a-z0-9]+/g, '') || 'unknown');
const bit = v => (v ? '1' : '0');
const or = (v, none = '-') => (v === undefined || v === null || v === '' || v === false ? none : String(v));
// A boosts table in the order its stats are written, which is the order
// boost() goes through them.
const boosts = b => (b && Object.keys(b).length ? Object.entries(b).map(([stat, n]) => `${stat}:${n}`).join(',') : '-');
const frac = f => (f ? `${f[0]}/${f[1]}` : '-');
const lines = [];
const fact = (...parts) => lines.push(parts.join(' '));

// Psychic Noise gives Heal Block's volatile; the others are named by the
// simulator's own code or by a handler of something Gen 9 has.
const OUTSIDE = ['embargo', 'healblock', 'iceball', 'kingsshield', 'maxguard', 'nightmare', 'obstruct', 'shelltrap', 'skydrop', 'telekinesis'];

// ---------------------------------------------------------------------------
// Species, with each its cosmetic formes, which a set may name.
// ---------------------------------------------------------------------------
const species = [];
for (const s of dex.species.all().filter(legal)) {
  for (const one of [s, ...(s.cosmeticFormes || []).map(f => dex.species.get(f))]) {
    if (!species.some(o => o.id === one.id)) species.push(one);
  }
}
// With the moves Showdown marks Unobtainable that Metronome can still call.
const moves = dex.moves.all().filter(m => legal(m) || (m.exists && m.isNonstandard === 'Unobtainable' && m.flags.metronome));
const abilities = dex.abilities.all().filter(a => legal(a) || a.id === 'noability');
const items = dex.items.all().filter(legal);
const has = {
  species: new Set(species.map(e => e.id)), move: new Set(moves.map(e => e.id)),
  ability: new Set(abilities.map(e => e.id)), item: new Set(items.map(e => e.id)),
};
// A name of something the tables have, or `-`: a species may list an ability
// or an item that Gen 9 lacks.
const within = (kind, v) => (v && has[kind].has(id(v)) ? id(v) : '-');

for (const s of species) {
  const b = s.baseStats;
  if (Array.isArray(s.battleOnly)) throw new Error(`${s.id}: a battle-only form of several`);
  fact('species', s.id, s.num, id(s.types[0]), id(s.types[1]), b.hp, b.atk, b.def, b.spa, b.spd, b.spe,
    ['0', '1', 'H', 'S'].map(slot => within('ability', s.abilities[slot])).join(','),
    s.weighthg, or(s.gender), Math.round(s.genderRatio.F * 8), id(s.baseSpecies), id(s.battleOnly), id(s.changesFrom),
    (s.requiredItems || []).map(i => within('item', i)).filter(i => i !== '-').join(',') || '-',
    id(s.requiredAbility), id(s.requiredMove), id(s.requiredTeraType),
    bit(s.nfe) + bit(s.isCosmeticForme) + bit(s.unreleasedHidden) + bit(s.tags.includes('Paradox')));
  fact('name species', s.id, s.name);
  if (s.forme) fact('forme', s.id, s.forme);
  const slots = Object.keys(s.abilities).filter(slot => !['0', '1', 'H', 'S'].includes(slot));
  if (slots.length) throw new Error(`${s.id}: ability slots ${slots}`);
}

// ---------------------------------------------------------------------------
// Moves. What a move does to what it hits (Showdown's HitEffect) is a line
// of its own for the move itself, each secondary and its `self`.
// ---------------------------------------------------------------------------
const HIT = ['boosts', 'status', 'volatileStatus', 'sideCondition', 'slotCondition', 'pseudoWeather', 'terrain', 'weather', 'heal'];
const hit = (moveId, part, e) => {
  // Anything else in it is something the tables have no place for.
  const other = Object.keys(e).filter(k => !HIT.includes(k) && !['chance', 'self', 'onHit'].includes(k) && e[k] !== undefined);
  if (e.self) other.push(...Object.keys(e.self).filter(k => k !== 'boosts').map(k => 'self.' + k));
  fact('hit', moveId, part, e.chance || 0, boosts(e.boosts), id(e.status), id(e.volatileStatus), id(e.sideCondition),
    id(e.slotCondition), id(e.pseudoWeather), id(e.terrain), id(e.weather), frac(e.heal), boosts(e.self && e.self.boosts),
    bit(e.onHit), other.join(',') || '-');
};
for (const m of moves) {
  const hits = m.multihit === undefined ? '-' : Array.isArray(m.multihit) ? m.multihit.join('-') : `${m.multihit}-${m.multihit}`;
  if (typeof m.ignoreImmunity !== 'boolean') throw new Error(`${m.id}: ignoreImmunity by type`);
  fact('move', m.id, m.num, id(m.type), m.category, m.basePower, m.accuracy === true ? 'true' : m.accuracy, m.pp,
    m.priority, m.target, m.critRatio, Object.keys(m.flags).sort().join(',') || '-',
    or(m.damage), frac(m.drain), frac(m.recoil), hits, or(m.selfdestruct), or(m.selfSwitch), or(m.ohko),
    [m.multiaccuracy, m.forceSwitch, m.ignoreImmunity, m.noPPBoosts, m.sleepUsable, m.stallingMove, m.callsMove,
      m.hasCrashDamage, m.ignoreEvasion, m.ignoreDefensive, m.ignoreAbility, m.willCrit, m.breaksProtect, m.thawsTarget,
      m.smartTarget, m.tracksTarget, m.struggleRecoil, m.mindBlownRecoil, m.chloroblastRecoil, m.hasSheerForceBoost].map(bit).join(''),
    or(m.overrideOffensiveStat), or(m.overrideDefensiveStat), or(m.overrideOffensivePokemon), or(m.overrideDefensivePokemon));
  fact('name move', m.id, m.name);
  hit(m.id, 'move', Object.fromEntries(HIT.map(k => [k, m[k]])));
  (m.secondaries || []).forEach((s, i) => hit(m.id, 'secondary' + i, s));
  if (m.self) hit(m.id, 'self', m.self);
  if (m.selfBoost) {
    if (Object.keys(m.selfBoost).join() !== 'boosts') throw new Error(`${m.id}: selfBoost has ${Object.keys(m.selfBoost)}`);
    fact('selfboost', m.id, boosts(m.selfBoost.boosts));
  }
}

// ---------------------------------------------------------------------------
// Items and abilities.
// ---------------------------------------------------------------------------
for (const it of items) {
  const f = it.fling;
  const users = (it.itemUser || []).map(u => within('species', u)).filter(u => u !== '-');
  fact('item', it.id, it.num, bit(it.isBerry) + bit(it.isChoice) + bit(it.isGem) + bit(it.isPokeball) + bit(it.ignoreKlutz),
    f ? [f.basePower, id(f.status), id(f.volatileStatus), bit(f.effect),
      Object.keys(f).filter(k => !['basePower', 'status', 'volatileStatus', 'effect'].includes(k)).join('+') || '-'].join(',') : '-',
    boosts(it.boosts), within('species', it.forcedForme), users.join(',') || '-');
  fact('name item', it.id, it.name);
}
for (const a of abilities) {
  fact('ability', a.id, a.num, bit(a.suppressWeather), Object.keys(a.flags).sort().join(',') || '-');
  fact('name ability', a.id, a.name);
}

// ---------------------------------------------------------------------------
// Conditions, each as Showdown itself finds it by its id
// (dex.conditions.getByID): among the conditions, else under a move, an
// ability or an item of that id, in that order.
// ---------------------------------------------------------------------------
const holderOf = cid => {
  if (Object.prototype.hasOwnProperty.call(dex.data.Conditions, cid)) return 'standalone';
  for (const [holder, table] of [['move', dex.data.Moves], ['ability', dex.data.Abilities], ['item', dex.data.Items]]) {
    if (Object.prototype.hasOwnProperty.call(table, cid) && table[cid].condition) return holder;
  }
  return null;
};
const conditionIds = new Set([...Object.keys(dex.data.Conditions), ...OUTSIDE, ...moves.map(m => m.id), ...abilities.map(a => a.id), ...items.map(i => i.id)]);
const conditions = [];
for (const cid of conditionIds) {
  const holder = holderOf(cid);
  const c = dex.conditions.getByID(cid);
  if (!holder) {
    if (c.exists) throw new Error(`${cid}: a condition from nowhere`);
    const m = dex.moves.get(cid);
    if (has.move.has(cid) && (m.flags.charge || m.flags.cantusetwice)) fact('condition', cid, 'move', 'condition', 0, 0, '00', 'bare');
    continue;
  }
  conditions.push(c);
  fact('condition', cid, holder, ['Status', 'Weather', 'Terrain'].includes(c.effectType) ? c.effectType.toLowerCase() : 'condition',
    c.duration || 0, c.counterMax || 0, bit(c.noCopy) + bit(c.affectsFainted));
  fact('name condition', cid, c.name);
}

// ---------------------------------------------------------------------------
// Types and natures.
// ---------------------------------------------------------------------------
const types = dex.types.all().filter(legal);
for (const d of types) {
  fact('name type', d.id, d.name);
  for (const [key, value] of Object.entries(d.damageTaken)) {
    if (!value) continue;
    if (/^[a-z]/.test(key)) fact('immune', d.id, key, value);
    else if (types.some(t => t.name === key)) fact('chart', d.id, id(key), value);
  }
}
fact('name type', 'unknown', '???');
for (const n of dex.natures.all()) {
  fact('nature', n.id, or(n.plus), or(n.minus));
  fact('name nature', n.id, n.name);
}

// ---------------------------------------------------------------------------
// The formats the engine runs: the rules in the rule table's order, which is
// the order the battle goes through them in, and what else the simulator
// asks the rule table (battle.ts:1762, 1770 and 1871; pokemon.ts:570).
// ---------------------------------------------------------------------------
const rules = [];
FORMATS.forEach((formatId, i) => {
  const format = dex.formats.get(formatId);
  const table = dex.formats.getRuleTable(format);
  const mine = [...table.keys()].filter(k => !'+*-!'.includes(k.charAt(0))).map(k => dex.formats.get(k)).filter(r => r.exists);
  const hackmons = (table.has('+hackmons') || !table.has('obtainableabilities')) && !format.team;
  const banned = [...table.keys()].filter(k => k.startsWith('-ability:')).map(k => within('ability', k.slice(9))).filter(a => a !== '-');
  fact('format', i, format.id, mine.map(r => r.id).join(','), bit(!hackmons) + bit(table.has('endlessbattleclause')) + bit(table.has('illusionlevelmod')),
    banned.sort().join(',') || '-');
  for (const r of [format, ...mine]) if (!rules.some(o => o.id === r.id)) rules.push(r);
});
for (const r of rules) fact('name rule', r.id, r.name);

// ---------------------------------------------------------------------------
// Handlers: every function of an effect, and every constant under an event's
// name, with the ranks it is sorted by. A number under a name that ends in
// Order, Priority or SubOrder ranks the handler of the name before the
// ending; `onFractionalPriority` is an event of its own.
// ---------------------------------------------------------------------------
const rankOf = key => {
  const m = /^(on[A-Z]\w*?)(SubOrder|Order|Priority)$/.exec(key);
  return m && key !== 'onFractionalPriority' && key !== 'onModifyPriority' ? m[1] : null;
};
const handlers = (kind, eid, e) => {
  const rank = name => [e[name + 'Order'] || 0, e[name + 'Priority'] || 0, e[name + 'SubOrder'] || 0];
  const ranked = new Set();
  for (const [key, v] of Object.entries(e)) {
    if (v === undefined) continue;
    if (rankOf(key)) {
      if (typeof v !== 'number') throw new Error(`${kind} ${eid}: ${key} is no number`);
      ranked.add(rankOf(key));
    } else if (typeof v === 'function' || /^on[A-Z]/.test(key)) {
      fact('handler', kind, eid, key, ...rank(key));
    }
  }
  // A rank given under a name the effect has no handler for: Showdown reads
  // an ability's `onStart` as its `onSwitchIn` and ranks it by that name.
  for (const name of ranked) {
    if (e[name] === undefined && rank(name).some(Boolean)) fact('rank', kind, eid, name, ...rank(name));
  }
};
// A handler inside a move's secondary or its `self`, or an item's fling, is
// called by the move's own code, and has a name of its own in the tables.
for (const m of moves) {
  handlers('move', m.id, m);
  (m.secondaries || []).forEach((s, i) => {
    for (const [key, v] of Object.entries(s)) {
      if (typeof v === 'function') fact('handler', 'move', m.id, (i ? `secondary${i}.${key}` : key === 'onHit' ? 'secondaryOnHit' : 'secondary.' + key), 0, 0, 0);
    }
  });
  for (const [key, v] of Object.entries(m.self || {})) {
    if (typeof v === 'function') fact('handler', 'move', m.id, key === 'onHit' ? 'selfOnHit' : 'self.' + key, 0, 0, 0);
  }
}
for (const a of abilities) handlers('ability', a.id, a);
for (const it of items) {
  handlers('item', it.id, it);
  for (const [key, v] of Object.entries(it.fling || {})) {
    if (typeof v === 'function') fact('handler', 'item', it.id, key === 'effect' ? 'flingEffect' : 'fling.' + key, 0, 0, 0);
  }
}
for (const c of conditions) handlers('condition', c.id, c);
for (const r of rules) handlers('rule', r.id, r);

// ---------------------------------------------------------------------------
// The random-battle sets (data/random-battles/gen9/sets.json) in their order,
// and of each species what the team generator asks: its level, the forms
// getForme gives it (asked of the generator itself, once for each thing its
// draw could be) and whether it draws, the gender it is given, and the item
// and move it must have.
// ---------------------------------------------------------------------------
{
  const sets = require(path.join(root, 'dist', 'data', 'random-battles', 'gen9', 'sets.json'));
  const generator = Teams.getGenerator('gen9randombattle');
  Object.entries(sets).forEach(([sid, entry], i) => {
    const sp = dex.species.get(sid);
    let drawn = 0, pick = 0;
    generator.sample = list => { drawn = list.length; return list[pick]; };
    const formes = [generator.getForme(sp)];
    for (pick = 1; pick < drawn; pick++) formes.push(generator.getForme(sp));
    const required = sp.requiredItems || [];
    fact('randomset', i, sid, entry.level, formes.map(id).join(','), bit(drawn),
      sp.baseSpecies === 'Greninja' ? 'M' : or(sp.gender), id(required[0]), bit(required.length && sp.baseSpecies !== 'Arceus'),
      id(sp.requiredMove));
    entry.sets.forEach((set, k) => {
      fact('randomset-set', i, k, id(set.role), set.movepool.map(id).join(','), set.abilities.map(id).join(','), set.teraTypes.map(id).join(','));
    });
  });
}

lines.sort();
process.stdout.write(lines.join('\n') + '\n');
