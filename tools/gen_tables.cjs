// Writes src/data/*: the engine's static tables, from the pinned Showdown's
// Gen 9 data. Every field of a move, item, ability or condition is either
// carried into a table, listed below as not needed, or listed as a constant
// with the value it must have. A field in none of the lists stops the run, so
// a new pin cannot bring in data the engine silently ignores.
//
// Usage: SHOWDOWN=... node tools/gen_tables.cjs [--out DIR]
'use strict';
const fs = require('fs');
const path = require('path');
const {showdown, COMMIT, FORMATS} = require('./lib.cjs');
const {build, isRank} = require('./dex.cjs');

const opts = {out: 'src/data'};
for (let i = 2; i < process.argv.length; i += 2) opts[process.argv[i].slice(2)] = process.argv[i + 1];

const S = showdown();
const {dex, plain, callbacks, formats, named} = build(S, FORMATS);
const toID = text => String(text).toLowerCase().replace(/[^a-z0-9]+/g, '');

// ---------------------------------------------------------------------------
// Names.
// ---------------------------------------------------------------------------
const ident = name => {
  if (name === '???') return 'Unknown';
  const out = String(name).replace(/[’']/g, '').replace(/é/g, 'e').split(/[^A-Za-z0-9]+/).filter(Boolean)
    .map(w => w[0].toUpperCase() + w.slice(1)).join('');
  return /^[0-9]/.test(out) ? '_' + out : out;
};
const unique = (kind, list) => {
  const seen = new Map();
  for (const e of list) {
    if (seen.has(e.ident)) throw new Error(`${kind}: ${e.id} and ${seen.get(e.ident)} are both ${e.ident}`);
    seen.set(e.ident, e.id);
  }
  return list;
};
const byNum = list => list.map((e, i) => [e, i]).sort((a, b) => a[0].num - b[0].num || a[1] - b[1]).map(p => p[0]);

const species = unique('species', byNum(plain.species).map(e => ({...e, ident: ident(e.name)})));
// `recharge` is no move of Showdown's data, but the turn after Hyper Beam a
// Pokémon is locked into the move of that id: an empty move, last in the list.
// (Showdown's object for it is named for its id and has no category: here Physical, as what is not Status.)
const RECHARGE = {id: 'recharge', name: 'recharge', num: 100000, type: '???', category: 'Physical', basePower: 0, accuracy: true,
  pp: 0, priority: 0, target: 'normal', critRatio: 1, flags: {}, ignoreImmunity: true, secondaries: null, secondary: null};
// `confused` is the move Showdown makes up for the damage a confused Pokémon
// does itself: a move to whatever asks, with nothing in it.
const CONFUSED = {...RECHARGE, id: 'confused', name: 'confused', num: 100001};
const moves = unique('move', byNum(plain.move.concat([RECHARGE, CONFUSED])).map(e => ({...e, ident: ident(e.name)})));
const abilities = unique('ability', byNum(plain.ability).map(e => ({...e, ident: ident(e.name)})));
const items = unique('item', byNum(plain.item).map(e => ({...e, ident: ident(e.name)})));
const natures = unique('nature', plain.nature.map(e => ({...e, ident: ident(e.name)})));
const rules = unique('rule', plain.rule.map(e => ({...e, ident: ident(e.name.replace(/^\[Gen 9\] /, 'Format '))})));
const typeNames = [...new Set([...plain.type.map(t => t.name), ...moves.map(m => m.type), '???'])];
const types = typeNames.map(name => ({id: toID(name) || 'unknown', name, ident: ident(name)}));

// Conditions: the standalone ones, then those a move, an ability or an item
// carries under its own id, and then every id the sources use as a volatile,
// a side condition or the like that has no data at all (a move that charges
// is a volatile of its own id with nothing in it).
const conditions = plain.condition.map(c => (c.outsideHolder ?
  {...c, ident: ident(c.name), holder: c.outsideHolder} : {...c, ident: ident(c.id), holder: 'Standalone'}));
const conditionIds = new Set(conditions.map(c => c.id));
// The recoil of Mind Blown and Steel Beam is dealt from a condition made up by the move's name.
for (const m of moves) if (m.mindBlownRecoil) named.add(m.id);
// Those with a condition written out first: an id is the condition of
// whichever of a move, an ability and an item carries one (the item
// Metronome's, not the move's).
for (const written of [true, false]) for (const [kind, list] of [['Move', moves], ['Ability', abilities], ['Item', items]]) {
  for (const e of list) {
    if (conditionIds.has(e.id) || !!e.condition !== written) continue;
    const flagged = kind === 'Move' && e.flags && (e.flags.charge || e.flags.cantusetwice);
    const nested = callbacks.some(c => c.kind === kind.toLowerCase() && c.id === e.id && c.path.startsWith('condition.'));
    if (!e.condition && !flagged && !nested && !named.has(e.id)) continue;
    // With no condition written out, Showdown makes an empty one named for its id.
    conditions.push({...(e.condition || {}), id: e.id, name: e.condition ? e.name : e.id, ident: ident(e.name), holder: kind, bare: !e.condition});
    conditionIds.add(e.id);
  }
}
// Ids with no data anywhere: Showdown makes an empty condition named for the id.
const MADE_UP = ['recoil', 'drain', 'strugglerecoil', 'zpower', 'typechange', 'typeadd', 'skillswap', 'fnt',
  // What a type can be immune to that is no condition (runStatusImmunity's argument).
  'powder', 'prankster', 'trapped',
  // Ids the log names that have no data.
  'mummy', 'lingeringaroma'];
for (const id of [...named, ...MADE_UP]) {
  if (!id || conditionIds.has(id) || ['constructor', 'includes'].includes(id)) continue;
  conditions.push({id, name: id === 'recoil' ? 'Recoil' : id === 'drain' ? 'Drain' : id, ident: ident(id), holder: 'Standalone', bare: true, madeUp: true});
  conditionIds.add(id);
}
unique('condition', conditions);

const index = list => new Map(list.map((e, i) => [e.id, i]));
const at = {
  species: index(species), move: index(moves), ability: index(abilities), item: index(items),
  condition: index(conditions), type: index(types), rule: index(rules),
};
const ref = (kind, list, value, lenient) => {
  if (value === undefined || value === null || value === '' || value === false) return 'None';
  const i = at[kind].get(toID(value) || 'unknown');
  if (i === undefined) {
    if (lenient) return 'None';
    throw new Error(`no ${kind} "${value}"`);
  }
  return list[i].ident;
};

// ---------------------------------------------------------------------------
// The field lists.
// ---------------------------------------------------------------------------
const DISPLAY = ['id', 'name', 'fullname', 'effectType', 'exists', 'gen', 'isNonstandard', 'desc', 'shortDesc',
  'rating', 'contestType', 'spritenum', 'num'];
const FIELDS = {
  move: {
    used: ['type', 'category', 'basePower', 'accuracy', 'pp', 'priority', 'target', 'flags', 'critRatio', 'damage',
      'drain', 'recoil', 'heal', 'multihit', 'multiaccuracy', 'ohko', 'selfdestruct', 'selfSwitch', 'forceSwitch',
      'status', 'volatileStatus', 'sideCondition', 'slotCondition', 'weather', 'terrain', 'pseudoWeather', 'boosts',
      'secondary', 'secondaries', 'self', 'selfBoost', 'ignoreImmunity', 'noPPBoosts', 'sleepUsable', 'stallingMove',
      'callsMove', 'hasCrashDamage', 'condition', 'overrideOffensiveStat', 'overrideOffensivePokemon',
      'overrideDefensiveStat', 'ignoreEvasion', 'ignoreDefensive', 'ignoreAbility', 'willCrit', 'breaksProtect',
      'thawsTarget', 'smartTarget', 'tracksTarget', 'struggleRecoil', 'mindBlownRecoil', 'chloroblastRecoil',
      'hasSheerForceBoost'],
    // Not read by anything Gen 9 singles runs.
    unused: ['zMove', 'maxMove', 'baseMoveType', 'realMove', 'isViable', 'ident'],
    constant: {affectsFainted: false, forceSTAB: false, ignoreNegativeOffensive: false, ignoreOffensive: false,
      ignorePositiveDefensive: false, isMax: false, isZ: false, noCopy: false, spreadHit: false,
      sourceEffect: '', overrideDefensivePokemon: undefined},
  },
  item: {
    used: ['isBerry', 'isChoice', 'isGem', 'isPokeball', 'itemUser', 'ignoreKlutz', 'fling', 'boosts', 'forcedForme', 'condition'],
    unused: ['naturalGift', 'ident'],
    constant: {affectsFainted: false, isPrimalOrb: false, noCopy: false, sourceEffect: '', onDrive: undefined,
      onMemory: undefined, onPlate: undefined, megaStone: undefined, zMove: undefined, zMoveType: undefined, zMoveFrom: undefined},
  },
  ability: {
    used: ['suppressWeather', 'condition', 'flags'],
    unused: ['ident'],
    constant: {affectsFainted: false, noCopy: false, sourceEffect: ''},
  },
  condition: {
    used: ['duration', 'noCopy', 'counterMax', 'affectsFainted'],
    unused: ['ident', 'holder', 'bare', 'madeUp', 'outsideHolder'],
    constant: {sourceEffect: ''},
  },
};
const unknown = [];
function check(kind, e) {
  const f = FIELDS[kind];
  for (const key of Object.keys(e)) {
    if (DISPLAY.includes(key) || isRank(key) || f.unused.includes(key)) continue;
    if (key in f.constant) {
      if (e[key] !== f.constant[key]) unknown.push(`${kind} ${e.id}: ${key} is ${JSON.stringify(e[key])}, not ${JSON.stringify(f.constant[key])}`);
    } else if (!f.used.includes(key)) {
      unknown.push(`${kind} ${e.id}: ${key} = ${JSON.stringify(e[key]).slice(0, 60)}`);
    }
  }
}
const only = (what, obj, keys) => {
  for (const key of Object.keys(obj || {})) if (!keys.includes(key)) unknown.push(`${what}: ${key} = ${JSON.stringify(obj[key]).slice(0, 60)}`);
};

// ---------------------------------------------------------------------------
// Emitters.
// ---------------------------------------------------------------------------
const files = {};
const header = what => `// Generated by tools/gen_tables.cjs from Showdown ${COMMIT.slice(0, 7)}: ${what}.\n// Do not edit.\n`;
const fields = pairs => '{' + pairs.filter(Boolean).join(', ') + '}';
const STATS = ['atk', 'def', 'spa', 'spd', 'spe', 'accuracy', 'evasion'];
// A boosts table as Showdown lists it: the stats in the order written, which
// is the order boost() goes through them.
const boosts = b => {
  only('boosts', b, STATS);
  const keys = Object.keys(b);
  return `sparse({${keys.map(k => `{${STATS.indexOf(k)}, ${b[k]}}`).join(', ')}})`;
};
const fraction = f => `{${f[0]}, ${f[1]}}`;
const flag = (key, value) => (value ? `.${key} = true` : '');
const text = s => JSON.stringify(String(s));
const cond = v => `Condition::${ref('condition', conditions, v)}`;
const STAT_ENUM = {hp: 'Hp', atk: 'Atk', def: 'Def', spa: 'Spa', spd: 'Spd', spe: 'Spe'};

const TARGETS = [...new Set(moves.map(m => m.target))];
const FLAGS = [...new Set(moves.flatMap(m => Object.keys(m.flags)))].sort();
const ABILITY_FLAGS = [...new Set(abilities.flatMap(m => Object.keys(m.flags)))].sort();
// A handler inside a move's secondary or `self`, or an item's fling, is run
// from the move's own code; each has a name of its own here.
const NESTED = {'secondary.onHit': 'secondaryOnHit', 'self.onHit': 'selfOnHit', 'fling.effect': 'flingEffect'};
const callbackName = c => {
  if (!c.path.includes('.') || c.path.startsWith('condition.')) return c.name;
  if (NESTED[c.path]) return NESTED[c.path];
  unknown.push(`handler ${c.kind} ${c.id} ${c.path}`);
  return c.name;
};
// A rank (`onSwitchInPriority`) can be given for a name the effect has no
// handler under: Showdown reads an ability's `onStart` as its `onSwitchIn`
// and ranks it by that name. Those names are callbacks too.
const rankBase = key => key.replace(/(SubOrder|Order|Priority)$/, '');
const rankNames = e => [...new Set(Object.keys(e || {}).filter(isRank).map(rankBase))];
const CALLBACKS = [...new Set([
  ...callbacks.map(callbackName),
  ...[...moves, ...abilities, ...items, ...rules, ...conditions].flatMap(e => [...rankNames(e), ...rankNames(e.condition)]),
  // Looked for by the simulator though nothing in scope answers.
  'onSwitchIn', 'onStart', 'onEnd', 'onAnySwitchIn',
])].sort();
const IMMUNITIES = [...new Set(plain.type.flatMap(t => Object.keys(t.damageTaken).filter(k => /^[a-z]/.test(k))))].sort();

// ids.hpp
{
  const list = (name, base, entries) =>
    `enum class ${name} : ${base} {\n  None,\n${entries.map(e => `  ${e},`).join('\n')}\n};\n` +
    `inline constexpr int ${name.toUpperCase()}S = ${entries.length + 1};\n`;
  const plainEnum = (name, base, entries) => `enum class ${name} : ${base} {\n${entries.map(e => `  ${e},`).join('\n')}\n};\n`;
  files['ids.hpp'] = header('every id') + `
#pragma once

#include <cstdint>

namespace sv {

${list('Type', 'uint8_t', types.map(e => e.ident))}
${list('Species', 'uint16_t', species.map(e => e.ident))}
${list('Move', 'uint16_t', moves.map(e => e.ident))}
${list('Ability', 'uint16_t', abilities.map(e => e.ident))}
${list('Item', 'uint16_t', items.map(e => e.ident))}
${list('Condition', 'uint16_t', conditions.map(e => e.ident))}
${list('Rule', 'uint8_t', rules.map(e => e.ident))}
${list('Nature', 'uint8_t', natures.map(e => e.ident))}
// A move's target.
${plainEnum('Target', 'uint8_t', TARGETS.map(ident))}
inline constexpr int TARGETS = ${TARGETS.length};

// A move's flags, as bits of MoveData::flags.
${plainEnum('MoveFlag', 'uint8_t', FLAGS.map(ident))}
inline constexpr int MOVE_FLAGS = ${FLAGS.length};

// An ability's flags, as bits of AbilityData::flags.
${plainEnum('AbilityFlag', 'uint8_t', ABILITY_FLAGS.map(ident))}
inline constexpr int ABILITY_FLAGS = ${ABILITY_FLAGS.length};

// What a type can be immune to besides a type (Showdown's damageTaken keys).
${plainEnum('Immunity', 'uint8_t', IMMUNITIES.map(ident))}
inline constexpr int IMMUNITIES = ${IMMUNITIES.length};

// Every name a handler has in Gen 9.
${plainEnum('Callback', 'uint8_t', CALLBACKS)}
inline constexpr int CALLBACKS = ${CALLBACKS.length};

} // namespace sv
`;
}

// names.inc: Showdown's id and display name of everything with an id.
{
  const table = (name, list) =>
    `inline constexpr Name ${name}[] = {\n  {"", ""},\n${list.map(e => `  {${text(e.id)}, ${text(e.name)}},`).join('\n')}\n};\n`;
  const words = (name, list) => `inline constexpr std::string_view ${name}[] = {\n${list.map(e => `  ${text(e)},`).join('\n')}\n};\n`;
  files['names.inc'] = header('ids and display names') + [
    table('TYPE_NAMES', types), table('SPECIES_NAMES', species), table('MOVE_NAMES', moves),
    table('ABILITY_NAMES', abilities), table('ITEM_NAMES', items), table('CONDITION_NAMES', conditions),
    table('RULE_NAMES', rules), table('NATURE_NAMES', natures),
    words('TARGET_NAMES', TARGETS), words('MOVE_FLAG_NAMES', FLAGS), words('IMMUNITY_NAMES', IMMUNITIES),
    words('CALLBACK_NAMES', CALLBACKS),
    // A species' forme and its base species' name, for details and for requests.
    `inline constexpr std::string_view SPECIES_FORMES[] = {\n  "",\n${species.map(e => `  ${text(e.forme || '')},`).join('\n')}\n};\n`,
  ].join('\n');
}

// species.inc
files['species.inc'] = header('species') + species.map(s => {
  const b = s.baseStats;
  const abilityKeys = Object.keys(s.abilities);
  if (abilityKeys.some(k => !['0', '1', 'H', 'S'].includes(k))) unknown.push(`species ${s.id}: abilities ${abilityKeys}`);
  const ratio = s.genderRatio || {M: 0.5, F: 0.5};
  const ab = k => `Ability::${ref('ability', abilities, s.abilities[k], true)}`;
  if (Array.isArray(s.battleOnly)) unknown.push(`species ${s.id}: battleOnly is a list`);
  const required = (s.requiredItems || []).filter(i => at.item.has(toID(i)));
  return '  ' + fields([
    `.num = ${s.num}`,
    `.types = {Type::${ref('type', types, s.types[0])}, Type::${ref('type', types, s.types[1])}}`,
    `.base = {${b.hp}, ${b.atk}, ${b.def}, ${b.spa}, ${b.spd}, ${b.spe}}`,
    `.abilities = {${ab('0')}, ${ab('1')}, ${ab('H')}, ${ab('S')}}`,
    `.weight_hg = ${s.weighthg}`,
    `.gender = Gender::${{M: 'Male', F: 'Female', N: 'None', '': 'Either'}[s.gender || '']}`,
    `.female_eighths = ${Math.round(ratio.F * 8)}`,
    `.base_species = Species::${ref('species', species, s.baseSpecies)}`,
    s.battleOnly ? `.battle_only = Species::${ref('species', species, s.battleOnly)}` : '',
    s.changesFrom ? `.changes_from = Species::${ref('species', species, s.changesFrom)}` : '',
    required.length ? `.required_item = Item::${ref('item', items, required[0])}` : '',
    s.requiredAbility ? `.required_ability = Ability::${ref('ability', abilities, s.requiredAbility)}` : '',
    s.requiredMove ? `.required_move = Move::${ref('move', moves, s.requiredMove)}` : '',
    s.requiredTeraType ? `.required_tera_type = Type::${ref('type', types, s.requiredTeraType)}` : '',
    flag('nfe', s.nfe), flag('is_cosmetic', s.isCosmeticForme),
    flag('unreleased_hidden', s.unreleasedHidden),
    s.tags && s.tags.includes('Paradox') ? '.paradox = true' : '',
  ]) + `, // ${s.name}`;
}).join('\n') + '\n';

// moves.inc
{
  const hitEffect = (what, e, keys) => {
    only(what, e, keys);
    return [
      e.boosts ? `.boosts = ${boosts(e.boosts)}` : '',
      e.status ? `.status = ${cond(e.status)}` : '',
      e.volatileStatus ? `.volatile_status = ${cond(e.volatileStatus)}` : '',
      e.sideCondition ? `.side_condition = ${cond(e.sideCondition)}` : '',
      e.slotCondition ? `.slot_condition = ${cond(e.slotCondition)}` : '',
      e.pseudoWeather ? `.pseudo_weather = ${cond(e.pseudoWeather)}` : '',
      e.terrain ? `.terrain = ${cond(e.terrain)}` : '',
      e.weather ? `.weather = ${cond(e.weather)}` : '',
      e.heal ? `.heal = ${fraction(e.heal)}` : '',
    ];
  };
  files['moves.inc'] = header('moves') + moves.map(m => {
    check('move', m);
    if (typeof m.ignoreImmunity !== 'boolean') unknown.push(`move ${m.id}: ignoreImmunity ${JSON.stringify(m.ignoreImmunity)}`);
    const secs = m.secondary ? [m.secondary] : (m.secondaries || []);
    if (secs.length > 2) unknown.push(`move ${m.id}: ${secs.length} secondaries`);
    const nested = p => callbacks.some(c => c.kind === 'move' && c.id === m.id && c.path === p);
    const self = m.self;
    const multihit = m.multihit === undefined ? null : Array.isArray(m.multihit) ? m.multihit : [m.multihit, m.multihit];
    const sec = (s, i) => {
      only(`move ${m.id} secondary.self`, s.self, ['boosts']);
      return fields(['.present = true', s.chance !== undefined ? `.chance = ${s.chance}` : '', ...hitEffect(`move ${m.id} secondary`, s, ['chance', 'status', 'volatileStatus', 'boosts', 'self']),
        s.self ? `.self_boosts = ${boosts(s.self.boosts)}` : '',
        i === 0 && nested('secondary.onHit') ? '.on_hit = true' : '']);
    };
    if (m.damage !== undefined && m.damage !== 'level' && typeof m.damage !== 'number') unknown.push(`move ${m.id}: damage ${m.damage}`);
    return '  ' + fields([
      `.num = ${m.num >= 100000 ? 0 : m.num}`,
      `.type = Type::${ref('type', types, m.type)}`, `.category = Category::${m.category}`,
      `.base_power = ${m.basePower}`, `.accuracy = ${m.accuracy === true ? 0 : m.accuracy}`, `.pp = ${m.pp}`,
      `.priority = ${m.priority}`, `.target = Target::${ident(m.target)}`, `.crit_ratio = ${m.critRatio}`,
      `.flags = ${Object.keys(m.flags).sort().map(f => `flag(MoveFlag::${ident(f)})`).join(' | ') || '0'}`,
      m.damage === 'level' ? '.damage_level = true' : m.damage ? `.damage = ${m.damage}` : '',
      m.drain ? `.drain = ${fraction(m.drain)}` : '', m.recoil ? `.recoil = ${fraction(m.recoil)}` : '',
      multihit ? `.multihit = {${multihit[0]}, ${multihit[1]}}` : '',
      m.selfdestruct ? `.selfdestruct = SelfDestruct::${ident(m.selfdestruct)}` : '',
      m.selfSwitch ? `.self_switch = SelfSwitch::${m.selfSwitch === true ? 'Yes' : ident(String(m.selfSwitch))}` : '',
      m.ohko ? `.ohko = Ohko::${m.ohko === true ? 'Yes' : ident(m.ohko)}` : '',
      flag('multiaccuracy', m.multiaccuracy), flag('force_switch', m.forceSwitch),
      flag('ignore_immunity', m.ignoreImmunity), flag('no_pp_boosts', m.noPPBoosts), flag('sleep_usable', m.sleepUsable),
      flag('stalling_move', m.stallingMove), flag('calls_move', m.callsMove), flag('has_crash_damage', m.hasCrashDamage),
      flag('ignore_evasion', m.ignoreEvasion), flag('ignore_defensive', m.ignoreDefensive), flag('ignore_ability', m.ignoreAbility),
      flag('will_crit', m.willCrit), flag('breaks_protect', m.breaksProtect), flag('thaws_target', m.thawsTarget),
      flag('smart_target', m.smartTarget), flag('tracks_target', m.tracksTarget), flag('struggle_recoil', m.struggleRecoil),
      flag('mind_blown_recoil', m.mindBlownRecoil), flag('chloroblast_recoil', m.chloroblastRecoil),
      flag('has_sheer_force_boost', m.hasSheerForceBoost),
      m.overrideOffensiveStat ? `.override_offensive_stat = Stat::${STAT_ENUM[m.overrideOffensiveStat]}` : '',
      m.overrideDefensiveStat ? `.override_defensive_stat = Stat::${STAT_ENUM[m.overrideDefensiveStat]}` : '',
      m.overrideOffensivePokemon === 'target' ? '.override_offensive_target = true' : '',
      '.hit = ' + fields(['.present = true', ...hitEffect(`move ${m.id}`, {boosts: m.boosts, status: m.status, volatileStatus: m.volatileStatus,
        sideCondition: m.sideCondition, slotCondition: m.slotCondition, pseudoWeather: m.pseudoWeather, terrain: m.terrain, weather: m.weather, heal: m.heal},
      ['boosts', 'status', 'volatileStatus', 'sideCondition', 'slotCondition', 'pseudoWeather', 'terrain', 'weather', 'heal'])]),
      secs.length ? `.secondaries = {{${secs.map(sec).join(', ')}}}` : '', secs.length ? `.n_secondaries = ${secs.length}` : '',
      self || nested('self.onHit') ? '.self = ' + fields([
        '.present = true', self && self.chance ? `.chance = ${self.chance}` : '',
        ...hitEffect(`move ${m.id} self`, self || {}, ['boosts', 'volatileStatus', 'chance']),
        nested('self.onHit') ? '.on_hit = true' : '']) : '',
      m.selfBoost ? `.self_boost = ${boosts(m.selfBoost.boosts)}` : '',
    ]) + `, // ${m.name}`;
  }).join('\n') + '\n';
}

// items.inc, abilities.inc, conditions.inc
files['items.inc'] = header('items') + items.map(it => {
  check('item', it);
  only(`item ${it.id} fling`, it.fling, ['basePower', 'status', 'volatileStatus']);
  const users = (it.itemUser || []).filter(u => at.species.has(toID(u)));
  if (users.length > 12) unknown.push(`item ${it.id}: ${users.length} users`);
  const nested = callbacks.some(c => c.kind === 'item' && c.id === it.id && c.path === 'fling.effect');
  return '  ' + fields([
    `.num = ${it.num}`, flag('is_berry', it.isBerry), flag('is_choice', it.isChoice), flag('is_gem', it.isGem),
    flag('is_pokeball', it.isPokeball), flag('ignore_klutz', it.ignoreKlutz),
    it.fling ? `.fling = {.present = true, .base_power = ${it.fling.basePower}` +
      (it.fling.status ? `, .status = ${cond(it.fling.status)}` : '') +
      (it.fling.volatileStatus ? `, .volatile_status = ${cond(it.fling.volatileStatus)}` : '') + (nested ? ', .effect = true' : '') + '}' : '',
    it.boosts ? `.boosts = ${boosts(it.boosts)}` : '',
    it.forcedForme ? `.forced_forme = Species::${ref('species', species, it.forcedForme)}` : '',
    users.length ? `.users = {${users.map(u => `Species::${ref('species', species, u)}`).join(', ')}}` : '',
  ]) + `, // ${it.name}`;
}).join('\n') + '\n';
files['abilities.inc'] = header('abilities') + abilities.map(a => {
  check('ability', a);
  return '  ' + fields([`.num = ${a.num}`, flag('suppress_weather', a.suppressWeather),
    `.flags = ${Object.keys(a.flags).sort().map(f => `aflag(AbilityFlag::${ident(f)})`).join(' | ') || '0'}`]) + `, // ${a.name}`;
}).join('\n') + '\n';
files['conditions.inc'] = header('conditions') + conditions.map(c => {
  check('condition', c);
  const kind = c.effectType && ['Status', 'Weather', 'Terrain'].includes(c.effectType) ? c.effectType : 'Condition';
  return '  ' + fields([
    `.holder = Holder::${c.holder}`,
    kind !== 'Condition' ? `.kind = ConditionKind::${kind}` : '',
    c.duration ? `.duration = ${c.duration}` : '', c.counterMax ? `.counter_max = ${c.counterMax}` : '',
    flag('no_copy', c.noCopy), flag('affects_fainted', c.affectsFainted), flag('bare', c.bare),
  ]) + `, // ${c.id}`;
}).join('\n') + '\n';

// types.inc: the chart as Showdown stores it, by defender then attacker
// (0 normal, 1 super effective, 2 resisted, 3 immune), and the immunities.
{
  const row = d => {
    const t = plain.type.find(p => p.name === d.name);
    return types.map(a => (t && t.damageTaken[a.name]) || 0).join(', ');
  };
  const immune = d => {
    const t = plain.type.find(p => p.name === d.name);
    const set = IMMUNITIES.filter(k => t && t.damageTaken[k] === 3);
    for (const k of IMMUNITIES) if (t && t.damageTaken[k] && t.damageTaken[k] !== 3) unknown.push(`type ${d.name}: ${k} is ${t.damageTaken[k]}`);
    return set.map(k => `immunity(Immunity::${ident(k)})`).join(' | ') || '0';
  };
  files['types.inc'] = header('the type chart') +
    'inline constexpr uint8_t TYPE_CHART[TYPES][TYPES] = {\n  {},\n' +
    types.map(d => `  {0, ${row(d)}}, // ${d.name}`).join('\n') + '\n};\n\n' +
    'inline constexpr uint16_t TYPE_IMMUNITIES[TYPES] = {\n  0,\n' +
    types.map(d => `  ${immune(d)}, // ${d.name}`).join('\n') + '\n};\n';
}

// maps.inc: the entry of another table that has the same id, if any: a
// move's condition, a condition's move and so on.
{
  const map = (name, To, from, toKind, to) =>
    `inline constexpr ${To} ${name}[] = {\n  ${To}::None,\n` +
    from.map(e => `  ${To}::${at[toKind].has(e.id) ? to[at[toKind].get(e.id)].ident : 'None'},`).join('\n') + '\n};\n';
  files['maps.inc'] = header('entries of different tables with the same id') + [
    map('CONDITION_OF_MOVE', 'Condition', moves, 'condition', conditions),
    map('CONDITION_OF_ABILITY', 'Condition', abilities, 'condition', conditions),
    map('CONDITION_OF_ITEM', 'Condition', items, 'condition', conditions),
    map('MOVE_OF_CONDITION', 'Move', conditions, 'move', moves),
    map('ABILITY_OF_CONDITION', 'Ability', conditions, 'ability', abilities),
    map('ITEM_OF_CONDITION', 'Item', conditions, 'item', items),
  ].join('\n');
}

// natures.inc
{
  const stat = s => (s ? `Stat::${ident(s)}` : 'Stat::Hp');
  files['natures.inc'] = header('natures') + natures.map(n => `  {${stat(n.plus)}, ${stat(n.minus)}}, // ${n.name}`).join('\n') + '\n';
}

// formats.inc: for each format the engine runs, its rules in the rule
// table's order and what else the simulator asks of it.
{
  files['formats.inc'] = header('formats') + formats.map(f => {
    const banned = [...f.ruleTable.keys()].filter(k => k.startsWith('-ability:')).map(k => k.slice(9)).filter(id => at.ability.has(id));
    return '  ' + fields([
      `.format = Rule::${rules.find(r => r.id === f.format.id).ident}`,
      `.rules = {${f.rules.map(r => `Rule::${rules.find(x => x.id === r.id).ident}`).join(', ')}}`,
      `.n_rules = ${f.rules.length}`,
      // (A format that makes its own teams is never one of hacked abilities: battle.ts:1762.)
      flag('obtainable_abilities', (f.ruleTable.has('obtainableabilities') && !f.ruleTable.has('+hackmons')) || !!f.format.team),
      flag('endless_battle_clause', f.ruleTable.has('endlessbattleclause')),
      flag('illusion_level_mod', f.ruleTable.has('illusionlevelmod')),
      `.banned_abilities = {${banned.map(id => `Ability::${ref('ability', abilities, id)}`).join(', ')}}`,
      `.n_banned_abilities = ${banned.length}`,
    ]) + `, // ${f.format.name}`;
  }).join('\n') + '\n';
}

// handlers.inc: which names each effect answers to when handlers are gathered
// for an event, and the ranks Showdown sorts them by.
{
  const rows = [];
  const add = (kindName, list, id, name, source) => {
    const e = list[index(list).get(id)];
    if (!e) return unknown.push(`handler of ${kindName} ${id}, which no table has`);
    rows.push({kind: kindName, ident: e.ident, name, handled: true,
      order: source[name + 'Order'] || 0, priority: source[name + 'Priority'] || 0, subOrder: source[name + 'SubOrder'] || 0});
  };
  const LISTS = {move: ['Move', moves], ability: ['Ability', abilities], item: ['Item', items], rule: ['Rule', rules], condition: ['Condition', conditions]};
  for (const c of callbacks) {
    if (c.kind === 'species') continue; // a species answers through the condition of its id
    const [kindName, list] = LISTS[c.kind];
    const name = callbackName(c);
    const own = list.find(e => e.id === c.id);
    if (c.path.startsWith('condition.')) add('Condition', conditions, c.id, name, own.condition);
    else if (c.path.includes('.')) add(kindName, list, c.id, name, {});
    else add(kindName, list, c.id, name, own);
  }
  // Ranks under a name with no handler.
  for (const [kindName, list] of Object.values(LISTS)) {
    for (const e of list) {
      const src = e;
      for (const name of rankNames(src)) {
        if (rows.some(r => r.kind === kindName && r.ident === e.ident && r.name === name)) continue;
        if (!src[name + 'Order'] && !src[name + 'Priority'] && !src[name + 'SubOrder']) continue; // a rank of nothing
        rows.push({kind: kindName, ident: e.ident, name, handled: false,
          order: src[name + 'Order'] || 0, priority: src[name + 'Priority'] || 0, subOrder: src[name + 'SubOrder'] || 0});
      }
    }
  }
  // The same for a condition carried by a move, an ability or an item.
  for (const list of [moves, abilities, items]) {
    for (const e of list) {
      if (!e.condition) continue;
      const c = conditions.find(x => x.id === e.id);
      for (const name of rankNames(e.condition)) {
        if (rows.some(r => r.kind === 'Condition' && r.ident === c.ident && r.name === name)) continue;
        if (!e.condition[name + 'Order'] && !e.condition[name + 'Priority'] && !e.condition[name + 'SubOrder']) continue;
        rows.push({kind: 'Condition', ident: c.ident, name, handled: false,
          order: e.condition[name + 'Order'] || 0, priority: e.condition[name + 'Priority'] || 0, subOrder: e.condition[name + 'SubOrder'] || 0});
      }
    }
  }
  const dup = new Set();
  for (const r of rows) {
    const k = `${r.kind} ${r.ident} ${r.name}`;
    if (dup.has(k)) unknown.push(`two handlers: ${k}`);
    dup.add(k);
  }
  const KIND_ORDER = ['Move', 'Ability', 'Item', 'Condition', 'Rule'];
  rows.sort((a, b) => KIND_ORDER.indexOf(a.kind) - KIND_ORDER.indexOf(b.kind) || a.ident.localeCompare(b.ident) || a.name.localeCompare(b.name));
  files['handlers.inc'] = header('handlers') + rows.map(r =>
    `  {EffectKind::${r.kind}, uint16_t(${r.kind}::${r.ident}), Callback::${r.name}, ${r.order}, ${r.priority}, ${r.subOrder}, ${r.handled}},`).join('\n') + '\n';
}

// build/dex/idents.json: each table's C++ names against Showdown's ids, for
// the tools that read the handlers' source (tools/unported.cjs).
{
  const map = list => Object.fromEntries(list.map(e => [e.ident, e.id]));
  fs.mkdirSync('build/dex', {recursive: true});
  fs.writeFileSync('build/dex/idents.json', JSON.stringify({
    Move: map(moves), Ability: map(abilities), Item: map(items), Condition: map(conditions), Rule: map(rules),
    conditionHolder: Object.fromEntries(conditions.map(c => [c.id, c.holder])),
  }));
}

// random_sets.inc: what Showdown's Gen 9 random-battle team generator
// (data/random-battles/gen9/teams.ts, singles) reads: the sets of sets.json
// in its order, the forms a species is given, the pool of base species the
// team is drawn from, and what the generator asks of a move.
{
  const sets = require(path.join(S.root, 'dist', 'data', 'random-battles', 'gen9', 'sets.json'));
  const ROLES = ['Bulky Support', 'Bulky Attacker', 'Fast Attacker', 'Setup Sweeper', 'Tera Blast user', 'Fast Support',
    'Bulky Setup', 'Wallbreaker', 'Fast Bulky Setup', 'AV Pivot'];
  const full = id => dex.species.get(id);
  // RandomTeams.getForme: the forms one is drawn from, and whether a draw is made.
  const formeOf = sp => {
    if (typeof sp.battleOnly === 'string') return {list: [sp.battleOnly], draw: false};
    if (sp.battleOnly) throw new Error(`${sp.id}: battleOnly is a list`);
    if (sp.cosmeticFormes) return {list: [sp.name, ...sp.cosmeticFormes], draw: true};
    if (sp.name.endsWith('-Gmax')) throw new Error(`${sp.id}: a Gigantamax form`);
    if (['Dudunsparce', 'Maushold', 'Polteageist', 'Sinistcha', 'Zarude'].includes(sp.baseSpecies)) {
      if (!sp.otherFormes) throw new Error(`${sp.id}: no other forms`);
      return {list: [sp.name, ...sp.otherFormes], draw: true};
    }
    if (sp.baseSpecies === 'Basculin') return {list: ['Basculin', 'Basculin-Blue-Striped'], draw: true};
    if (sp.baseSpecies === 'Magearna') return {list: ['Magearna', 'Magearna-Original'], draw: true};
    if (sp.baseSpecies === 'Pikachu') {
      return {list: ['', '-Original', '-Hoenn', '-Sinnoh', '-Unova', '-Kalos', '-Alola', '-Partner', '-World'].map(f => 'Pikachu' + f), draw: true};
    }
    return {list: [sp.name], draw: false};
  };
  const setRows = [], speciesRows = [], formes = [], bases = new Map(), pooled = new Set();
  let n = 0;
  for (const [id, entry] of Object.entries(sets)) {
    const sp = full(id);
    if (!sp.exists || sp.id !== id) throw new Error(`sets.json: no species ${id}`);
    if (!entry.level) throw new Error(`sets.json: ${id} has no level`);
    if (sp.isMega) throw new Error(`sets.json: ${id} is a Mega`);
    const forme = formeOf(sp);
    const required = sp.requiredItems || [];
    if (required.length && sp.baseSpecies !== 'Arceus' && required.length !== 1) throw new Error(`${id}: ${required.length} required items`);
    if (!bases.has(sp.baseSpecies)) bases.set(sp.baseSpecies, []);
    bases.get(sp.baseSpecies).push(n++);
    const gender = sp.baseSpecies === 'Greninja' ? 'M' : sp.gender || '';
    speciesRows.push('  ' + fields([
      `.species = Species::${ref('species', species, sp.name)}`,
      `.base = ${[...bases.keys()].indexOf(sp.baseSpecies)}`,
      `.level = ${entry.level}`,
      `.first_set = ${setRows.length}`, `.n_sets = ${entry.sets.length}`,
      `.first_forme = ${formes.length}`, `.n_formes = ${forme.list.length}`, flag('forme_draw', forme.draw),
      `.gender = Gender::${{M: 'Male', F: 'Female', N: 'None', '': 'Either'}[gender]}`,
      required.length ? `.required_item = Item::${ref('item', items, required[0])}` : '',
      flag('required_item_draw', required.length && sp.baseSpecies !== 'Arceus'),
      sp.requiredMove ? `.required_move = Move::${ref('move', moves, sp.requiredMove)}` : '',
    ]) + `, // ${sp.name}`);
    for (const f of forme.list) formes.push(`Species::${ref('species', species, f)}`);
    for (const set of entry.sets) {
      if (!ROLES.includes(set.role)) throw new Error(`${id}: role ${set.role}`);
      const pool = set.movepool.map(m => dex.moves.get(m));
      for (const m of pool) {
        if (!m.exists) throw new Error(`${id}: move ${m.name}`);
        if (m.id === 'naturepower') throw new Error(`${id}: Nature Power, which the generator reads as another move`);
        pooled.add(m.id);
      }
      if (pool.length > 10 || set.abilities.length > 3 || set.teraTypes.length > 8) throw new Error(`${id}: a set too long for the table`);
      setRows.push('  ' + fields([
        `.role = Role::${ident(set.role)}`,
        `.moves = {${pool.map(m => `Move::${ref('move', moves, m.id)}`).join(', ')}}`, `.n_moves = ${pool.length}`,
        `.abilities = {${set.abilities.map(a => `Ability::${ref('ability', abilities, a)}`).join(', ')}}`, `.n_abilities = ${set.abilities.length}`,
        `.tera = {${set.teraTypes.map(t => `Type::${ref('type', types, t)}`).join(', ')}}`, `.n_tera = ${set.teraTypes.length}`,
      ]) + ',');
    }
  }
  // getPokemonPool with nothing left out: each base species once for up to
  // three forms, twice for up to six, three times for more (Squawkabilly once).
  const baseRows = [], members = [], pool = [];
  [...bases.entries()].forEach(([name, list], i) => {
    baseRows.push(`  {${members.length}, ${list.length}}, // ${name}`);
    members.push(...list);
    const weight = name === 'Squawkabilly' ? 1 : Math.min(Math.ceil(list.length / 3), 3);
    for (let k = 0; k < weight; k++) pool.push(i);
  });
  // The generator's own lists, read from its source: the constants at its
  // top, and the pairs of cullMovePool. A move or species Gen 9 lacks is in
  // no set, so it is left out of a list.
  const source = fs.readFileSync(path.join(S.root, 'dist', 'data', 'random-battles', 'gen9', 'teams.js'), 'utf8');
  const constant = name => {
    const m = source.match(new RegExp(`^const ${name} = (\\[[^;]*?\\]);`, 'm'));
    if (!m) throw new Error(`teams.js: no ${name}`);
    return new Function(`return ${m[1]};`)();
  };
  const LISTS = Object.fromEntries(['RECOVERY_MOVES', 'CONTRARY_MOVES', 'PHYSICAL_SETUP', 'SPECIAL_SETUP', 'MIXED_SETUP', 'SPEED_SETUP',
    'SETUP', 'SPEED_CONTROL', 'NO_STAB', 'HAZARDS', 'PROTECT_MOVES', 'PIVOT_MOVES', 'MOVE_PAIRS', 'PRIORITY_POKEMON', 'NO_LEAD_POKEMON',
    'DEFENSIVE_TERA_BLAST_USERS'].map(name => [name, constant(name)]));
  const STATUS = ['<status>'];
  const pairsText = source.match(/const incompatiblePairs = (\[[\s\S]*?\n    \]);/);
  if (!pairsText) throw new Error('teams.js: no incompatiblePairs');
  const moveLists = ['RECOVERY_MOVES', 'CONTRARY_MOVES', 'PHYSICAL_SETUP', 'SPECIAL_SETUP', 'MIXED_SETUP', 'SPEED_SETUP', 'SETUP',
    'SPEED_CONTROL', 'NO_STAB', 'HAZARDS', 'PROTECT_MOVES', 'PIVOT_MOVES'];
  const pairs = new Function('statusMoves', ...moveLists, `return ${pairsText[1]};`)(STATUS, ...moveLists.map(n => LISTS[n]));
  const inList = name => m => LISTS[name].includes(m.id);

  // What queryMoves and the rest ask of a move, a bit each.
  const TRAITS = {
    RECOVERY: inList('RECOVERY_MOVES'), CONTRARY: inList('CONTRARY_MOVES'), PHYSICAL_SETUP: inList('PHYSICAL_SETUP'),
    SPECIAL_SETUP: inList('SPECIAL_SETUP'), MIXED_SETUP: inList('MIXED_SETUP'), SPEED_SETUP: inList('SPEED_SETUP'),
    SETUP: inList('SETUP'), SPEED_CONTROL: inList('SPEED_CONTROL'), NO_STAB: inList('NO_STAB'), HAZARD: inList('HAZARDS'),
    PIVOT: inList('PIVOT_MOVES'),
    FIXED: m => m.damage || m.damageCallback,
    WEAK: m => m.basePower && m.basePower <= 60,
    FIVE_HITS: m => m.multihit && Array.isArray(m.multihit) && m.multihit[1] === 5,
    RECOIL: m => m.recoil || m.hasCrashDamage,
    DRAIN: m => m.drain,
    POWER: m => m.basePower || m.basePowerCallback,
    BITE: m => m.flags['bite'],
    PUNCH: m => m.flags['punch'],
    SOUND: m => m.flags['sound'],
    PRIORITY: m => m.priority > 0,
    SECONDARY: m => m.secondary || m.hasSheerForceBoost,
    INACCURATE: m => m.accuracy && m.accuracy !== true && m.accuracy < 90,
  };
  const traitNames = Object.keys(TRAITS);
  const traits = moves.map(m => {
    const real = dex.moves.get(m.id);
    if (!real.exists) return 0;
    return traitNames.reduce((bits, name, i) => bits | (TRAITS[name](real) ? 1 << i : 0), 0);
  });
  const chunks = (list, size) => {
    const out = [];
    for (let i = 0; i < list.length; i += size) out.push('  ' + list.slice(i, i + size).join(', ') + ',');
    return out.join('\n');
  };
  // The Status moves in the dex's order, the order cullMovePool goes through them in.
  const status = dex.moves.all().filter(m => m.category === 'Status' && pooled.has(m.id)).map(m => m.id);
  // The pairs, each side a run of PAIR_MOVES.
  const pairMoves = [], pairRows = [];
  const run = side => {
    const list = side === STATUS ? status : (Array.isArray(side) ? side : [side]).filter(id => at.move.has(id));
    const first = pairMoves.length;
    pairMoves.push(...list.map(id => `Move::${ref('move', moves, id)}`));
    return `${first}, ${list.length}`;
  };
  for (const [a, b] of pairs) pairRows.push(`  {${run(a)}, ${run(b)}},`);
  const speciesList = name => LISTS[name].filter(id => at.species.has(id)).map(id => `Species::${ref('species', species, id)}`);
  const movePairs = LISTS.MOVE_PAIRS.map(([a, b]) => `  {Move::${ref('move', moves, a)}, Move::${ref('move', moves, b)}},`);
  files['random_sets.inc'] = header('the random-battle sets and what the team generator asks of a move') + [
    traitNames.map((name, i) => `inline constexpr uint32_t TRAIT_${name} = ${1 << i};`).join('\n') + '\n',
    `inline constexpr uint32_t MOVE_TRAITS[MOVES] = {\n  0,\n${chunks(traits, 20)}\n};\n`,
    '// Moves that go together (MOVE_PAIRS).',
    `inline constexpr std::array<Move, 2> MOVE_PAIRS[] = {\n${movePairs.join('\n')}\n};\n`,
    '// Moves that do not go together (cullMovePool\'s incompatiblePairs): each side a run of PAIR_MOVES.',
    `inline constexpr Move PAIR_MOVES[] = {\n${chunks(pairMoves, 8)}\n};\n`,
    `inline constexpr IncompatiblePair INCOMPATIBLE_PAIRS[] = {\n${pairRows.join('\n')}\n};\n`,
    `inline constexpr Species PRIORITY_POKEMON[] = {${speciesList('PRIORITY_POKEMON').join(', ')}};`,
    `inline constexpr Species NO_LEAD_POKEMON[] = {${speciesList('NO_LEAD_POKEMON').join(', ')}};`,
    `inline constexpr Species DEFENSIVE_TERA_BLAST_USERS[] = {${speciesList('DEFENSIVE_TERA_BLAST_USERS').join(', ')}};\n`,
    `inline constexpr SetData SETS[] = {\n${setRows.join('\n')}\n};\n`,
    `inline constexpr Species FORMES[] = {\n${chunks(formes, 6)}\n};\n`,
    `inline constexpr SpeciesSets SPECIES_SETS[] = {\n${speciesRows.join('\n')}\n};\n`,
    '// A base species: where its entries of SPECIES_SETS are in BASE_MEMBERS, and how many.',
    `inline constexpr BaseSpecies BASES[] = {\n${baseRows.join('\n')}\n};\n`,
    `inline constexpr uint16_t BASE_MEMBERS[] = {\n${chunks(members, 24)}\n};\n`,
    '// The pool a team is drawn from: places in BASES.',
    `inline constexpr uint16_t POOL[] = {\n${chunks(pool, 24)}\n};\n`,
  ].join('\n');
}

if (unknown.length) {
  console.error(`${unknown.length} fields the generator has no place for:\n  ` + [...new Set(unknown)].slice(0, 60).join('\n  '));
  process.exit(1);
}
fs.mkdirSync(opts.out, {recursive: true});
for (const [name, body] of Object.entries(files)) fs.writeFileSync(path.join(opts.out, name), body);
console.log(`${opts.out}: ` + Object.entries(files).map(([n, b]) => `${n} ${b.split('\n').length - 1}`).join(', '));
console.log(`${species.length} species, ${moves.length} moves, ${abilities.length} abilities, ${items.length} items, ` +
  `${conditions.length} conditions, ${rules.length} rules, ${types.length} types, ${CALLBACKS.length} callback names, ${FLAGS.length} move flags`);
