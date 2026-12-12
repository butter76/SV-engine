// Shared by the Node tools: the pinned Showdown, team files, and a driver that
// plays a battle with uniformly random choices.
//
// SHOWDOWN must point at a built checkout of the frozen commit (dist/ present).
'use strict';
const fs = require('fs');
const path = require('path');

const COMMIT = 'a78551b070769eb22e5261bb220d21153bf5788c';
// The format the engine runs. (Gen 9's Custom Game is a debug format: it writes
// a log line for every debug() call and truncates numbers differently.)
const FORMATS = ['gen9ou', 'gen9randombattle'];

function showdown() {
  const root = process.env.SHOWDOWN;
  if (!root) throw new Error('set SHOWDOWN to a built checkout of ' + COMMIT);
  if (!fs.existsSync(path.join(root, 'dist', 'sim', 'battle.js'))) throw new Error(`SHOWDOWN has no dist/: run \`node build\` in ${root}`);
  const head = fs.readFileSync(path.join(root, '.git', 'HEAD'), 'utf8').trim();
  if (head !== COMMIT) throw new Error(`SHOWDOWN is at ${head}, not ${COMMIT}`);
  const sim = name => require(path.join(root, 'dist', 'sim', name));
  return {
    root,
    Battle: sim('battle.js').Battle,
    Teams: sim('teams.js').Teams,
    Dex: sim('dex.js').Dex,
    PRNG: sim('prng.js').PRNG,
  };
}

// Team files in Showdown's export text, one team per `=== ... ===` header.
function loadTeams(Teams, dir) {
  const teams = [];
  for (const file of fs.readdirSync(dir).sort()) {
    if (!file.endsWith('.txt')) continue;
    const blocks = fs.readFileSync(path.join(dir, file), 'utf8').split(/^=== .*===$/m).slice(1);
    for (const block of blocks) {
      const team = Teams.import(block.trim());
      if (team && team.length) teams.push(team);
    }
  }
  if (!teams.length) throw new Error('no teams in ' + dir);
  return teams;
}

// What random teams are made of: everything Gen 9 has (what Showdown does
// not mark nonstandard), or, with `only`, the ids a file lists
// (`{species, moves, abilities, items}`; a list left out is not narrowed).
// tools/ported.cjs writes such a file of what the engine has ported.
const poolCache = new Map();
function pools({Dex}, only) {
  if (poolCache.has(only || '')) return poolCache.get(only || '');
  const dex = Dex.mod('gen9');
  const here = e => e.exists && !e.isNonstandard;
  const keep = only ? JSON.parse(fs.readFileSync(only, 'utf8')) : {};
  const narrowed = (list, ids) => (ids ? list.filter(e => ids.includes(e.id)) : list);
  const p = {
    species: narrowed(dex.species.all().filter(s => here(s) && s.num > 0), keep.species),
    moves: narrowed(dex.moves.all().filter(m => here(m) && m.id !== 'struggle'), keep.moves).map(m => m.name),
    abilities: narrowed(dex.abilities.all().filter(a => here(a) && a.id !== 'noability'), keep.abilities).map(a => a.name),
    items: narrowed(dex.items.all().filter(here), keep.items).map(i => i.name),
    natures: dex.natures.all().map(n => n.name),
    types: dex.types.all().filter(here).map(t => t.name),
    ownAbilities: !!keep.abilities,
    abilityIds: keep.abilities,
  };
  if (p.moves.length < 4) throw new Error('fewer than four moves to make teams of');
  poolCache.set(only || '', p);
  return p;
}

// A team of anything Gen 9 has, legal or not: six species, each with any four
// moves, an ability (three times in four one of its own), any item or none,
// a Tera type or none, and any level, nature, EVs and IVs. `rnd` is the
// game's generator.
// With `shape` a team is also of any size from one to six, a set of one to
// four moves, a species may be there twice, and some have a nickname: another
// species' name, one too long, one with punctuation.
const NICKNAMES = ['Bob', 'Pikachu', 'Mr. Mime', 'a', 'The Longest Name Anyone Has Ever Given', 'Type: Null', 'x, y', 'Ünïcödé',
  'p2a', 'Great-Tusk', 'Clodsire?', '  spaced  ', '0', 'Flabébé', "Farfetch'd", 'tera:Fire', 'L50', 'M', 'shiny'];
function randomTeam(S, rnd, only, focus, shape) {
  const pool = pools(S, only);
  const want = focus ? focusNames(S, focus) : null;
  const pick = list => list[rnd(list.length)];
  const stats = each => ({hp: each(), atk: each(), def: each(), spa: each(), spd: each(), spe: each()});
  const toID = text => String(text).toLowerCase().replace(/[^a-z0-9]+/g, '');
  const team = [];
  const size = shape ? [1, 1, 2, 2, 3, 3, 4, 5, 6, 6, 6, 6][rnd(12)] : 6;
  while (team.length < size) {
    const species = pick(pool.species);
    if (team.some(set => set.species === species.name) && !(shape && !rnd(3))) continue;
    const nMoves = shape && !rnd(3) ? 1 + rnd(4) : 4;
    const moves = [];
    // With a focus, two of the four moves are of it (if it has two).
    while (want && want.moves.length && moves.length < Math.min(2, want.moves.length)) {
      const move = pick(want.moves);
      if (!moves.includes(move)) moves.push(move);
    }
    while (moves.length < 4) {
      const move = pick(pool.moves);
      if (!moves.includes(move)) moves.push(move);
    }
    moves.length = nMoves;
    // In any order.
    for (let i = moves.length - 1; i > 0; i--) {
      const k = rnd(i + 1);
      [moves[i], moves[k]] = [moves[k], moves[i]];
    }
    let own = Object.values(species.abilities);
    if (pool.abilityIds) own = own.filter(a => pool.abilityIds.includes(toID(a)));
    const ownRoll = rnd(4);
    let ability = ownRoll && own.length ? pick(own) : pool.abilities.length ? pick(pool.abilities) : 'No Ability';
    if (!rnd(16)) ability = 'No Ability';
    let item = rnd(5) && pool.items.length ? pick(pool.items) : '';
    // With a focus, three in four have an ability of it, and an item of it.
    if (want && want.abilities.length && rnd(4)) ability = pick(want.abilities);
    if (want && want.items.length && rnd(4)) item = pick(want.items);
    team.push({
      name: shape && !rnd(4) ? pick(NICKNAMES) : species.baseSpecies, species: species.name, gender: rnd(8) ? '' : pick(['M', 'F', 'N']),
      item,
      ability,
      moves, nature: pick(pool.natures),
      evs: stats(() => rnd(64) * 4), ivs: stats(() => rnd(4) ? 31 : rnd(32)),
      level: rnd(2) ? 100 : 1 + rnd(100), shiny: !rnd(8), happiness: rnd(4) ? 255 : rnd(256),
      teraType: rnd(6) ? pick(pool.types) : undefined,
      ...(shape && !rnd(4) ? {pokeball: pick(['ultraball', 'masterball', 'cherishball', 'pokeball', 'beastball'])} : {}),
    });
  }
  return team;
}

// The names of what a focus file lists (`{moves, abilities, items}`, as ids):
// what random teams are to have more of than chance gives them.
const focusCache = new Map();
function focusNames({Dex}, file) {
  if (focusCache.has(file)) return focusCache.get(file);
  const dex = Dex.mod('gen9');
  const f = JSON.parse(fs.readFileSync(file, 'utf8'));
  const out = {
    moves: (f.moves || []).map(id => dex.moves.get(id)).filter(m => m.exists && !m.isNonstandard && m.id !== 'struggle').map(m => m.name),
    abilities: (f.abilities || []).map(id => dex.abilities.get(id)).filter(a => a.exists && !a.isNonstandard).map(a => a.name),
    items: (f.items || []).map(id => dex.items.get(id)).filter(i => i.exists && !i.isNonstandard).map(i => i.name),
  };
  focusCache.set(file, out);
  return out;
}

// A legal team: one of Showdown's own Gen 9 random-battle teams, which are
// level-balanced sets of moves each species can have. Its seed comes from the
// game's generator.
function legalTeam({Teams}, rnd) {
  let seed = 0n;
  for (let i = 0; i < 4; i++) seed = seed << 16n | BigInt(rnd(65536));
  return Teams.getGenerator('gen9randombattle', gen5(seed)).getTeam();
}

// Where a game's two teams come from: a directory of team files, `random`
// (anything Gen 9 has, or what `only` lists) or `randbats` (legal sets). The
// result takes the game's generator.
function teamSource(S, teams, only, focus, shape) {
  if (teams === 'random') return rnd => [randomTeam(S, rnd, only, focus, shape), randomTeam(S, rnd, only, focus, shape)];
  if (teams === 'randbats') return rnd => [legalTeam(S, rnd), legalTeam(S, rnd)];
  // No team at all: each player brings a seed, and the battle makes the team
  // of it (battle.ts getTeam), as it does on the ladder. Alternately `gen5,`
  // and `sodium,` seeds.
  if (teams === 'seeded') {
    const seedOf = rnd => {
      let v = 0n;
      for (let i = 0; i < 8; i++) v = v << 16n | BigInt(rnd(65536));
      return rnd(2) ? gen5(v >> 64n) : sodium(v);
    };
    return rnd => [{seed: seedOf(rnd)}, {seed: seedOf(rnd)}];
  }
  const loaded = loadTeams(S.Teams, teams);
  return rnd => [loaded[rnd(loaded.length)], loaded[rnd(loaded.length)]];
}

// The driver's own generator, apart from the battle's, so that choices do not
// depend on how many draws the battle made.
function lcg(seed) {
  let s = seed >>> 0;
  return n => {
    s = (Math.imul(s, 1103515245) + 12345) >>> 0;
    return (s >>> 8) % n;
  };
}

// The choices a side can try for its request: its moves that are not shown as
// disabled (each also with Terastallization, when that is offered), then its
// switches. A team preview picks who leads.
function optionsFor(side, choices) {
  const r = side.activeRequest;
  const options = [];
  if (r.teamPreview) {
    for (let i = 1; i <= r.side.pokemon.length; i++) options.push('team ' + i);
    return options;
  }
  const bench = [];
  r.side.pokemon.forEach((p, i) => { if (!p.active && !p.condition.endsWith(' fnt')) bench.push(i + 1); });
  if (r.forceSwitch) {
    // Revival Blessing asks for one that has fainted.
    if (r.side.pokemon[0].reviving) {
      r.side.pokemon.forEach((p, i) => { if (p.condition.endsWith(' fnt')) options.push('switch ' + (i + 1)); });
    } else {
      for (const b of bench) options.push('switch ' + b);
    }
  } else if (r.active) {
    const a = r.active[0];
    const switches = a.trapped ? [] : bench.map(b => 'switch ' + b);
    // Moves first, then switches: the order the draws of traces depend on.
    if (choices !== 'switch' || !switches.length) {
      a.moves.forEach((m, i) => {
        if (m.disabled) return;
        options.push('move ' + (i + 1));
        if (a.canTerastallize) options.push('move ' + (i + 1) + ' terastallize');
      });
    }
    if (choices !== 'move') options.push(...switches);
    if (!options.length) a.moves.forEach((m, i) => { if (!m.disabled) options.push('move ' + (i + 1)); });
  }
  return options;
}

// A choice a client would not send for the request it has, or would send
// another way: a move or a Pokémon it may not have, by number, by id or by
// name; a move aimed at a slot; the wrong kind of choice for the request; an
// order of the team of any length; words Showdown does not know.
function wildChoice(rnd, side) {
  const pick = list => list[rnd(list.length)];
  const tera = () => (rnd(3) ? '' : pick([' terastallize', ' terastal']));
  const aim = () => (rnd(3) ? '' : pick([' 1', ' +1', ' -1', ' 2', ' -2', ' 3', ' +3']));
  const r = side.activeRequest || {};
  const moves = r.active && r.active[0] ? r.active[0].moves : [];
  const ascii = text => /^[\x20-\x7e]*$/.test(text);
  switch (rnd(24)) {
  case 0: case 1: return 'move ' + rnd(6) + tera();
  case 2: return 'move ' + (1 + rnd(4)) + aim() + tera();
  case 3: case 4: return 'switch ' + rnd(8);
  case 5: return pick(['default', 'auto', 'default now', 'move', 'switch', 'team']);
  case 6: return pick(['pass', 'skip', 'pass x', 'shift']);
  case 7: return 'team ' + (1 + rnd(7));
  case 8: {
    let order = '';
    for (let k = 1 + rnd(6); k > 0; k--) order += 1 + rnd(7);
    return 'team ' + order;
  }
  case 9: return 'move ' + (1 + rnd(4)) + ' terastallize';
  case 10: return 'switch ' + (1 + rnd(6));
  // A move by its id or its name, one the Pokémon has or not.
  case 11: case 12: case 13: {
    const m = moves.length ? pick(moves) : {id: 'tackle', move: 'Tackle'};
    return 'move ' + pick([m.id, m.move, m.id.toUpperCase()]) + aim() + tera();
  }
  case 14: return 'move ' + pick(['testfight', 'tackle', 'struggle', 'recharge', 'hiddenpowerfire', 'Conversion 2', 'conversion 2', '!!!', 'metronome']) + aim() + tera();
  case 15: return pick(['testfight', 'move 1 terastallize terastal', 'move 1 1 2', 'move 1 +1 terastallize', 'move 2 terastal -1']);
  // A Pokémon by its name or its species, or by what parseInt makes a number of.
  case 16: case 17: case 18: {
    const p = pick(side.pokemon);
    const names = [p.species.id, p.species.name, p.baseSpecies.name];
    if (ascii(p.name)) names.push(p.name, p.name.toUpperCase(), p.name.toLowerCase());
    return 'switch ' + pick(names);
  }
  case 19: return 'switch ' + pick(['bob', '0x2', '2abc', '-1', '+3', '3.7', '00', 'pikachu', '0']);
  case 20: return 'team ' + pick(['1,2', '3, 1', '0', '-1,2', 'a', '1 2', '2,x', '6,5,4,3,2,1', '1,1', '10,2', '']);
  case 21: return pick(['foo', '', 'move 1,move 2', 'move 1, switch 2', ' move 1 ', 'move  2', 'switch  2', 'MOVE 1', 'forfeit']);
  case 22: return 'move ' + (1 + rnd(4)) + aim();
  default: return 'switch ' + (1 + rnd(6));
  }
}

// Plays one battle through `battle.choose`, as a client would, and returns
// what a replay has to reproduce, in the order it happened:
//
//   G <format> <seed>            the game
//   T <side> <packed team>
//   d <from> <to> <result> <n>   a draw: random(from, to), with `-` for an
//                                argument not given; n is how many log lines
//                                the battle had written before it. A bare
//                                random() is recorded as its 32-bit integer.
//   c <side> <choice>            a choice as it was tried; a refusal shows as
//                                the `s` lines that follow it
//   x <command>                  the game ended from outside: `forcewin p1`,
//                                `forcetie`, `forcelose p2`
//   U                            Showdown sent an update: the `u` lines after it
//   u <line>                     a log line, `|split|` lines included; `|t:|`
//                                lines, which hold the wall clock, are left out
//                                and not counted
//   s <side> <line>              a line sent to one side: a request or an error
//   e <json>                     the battle's end
//   E                            the game is over
//
// As BattleStream does after each chunk it is written, `sendUpdates` runs
// after the players are set and after every choice.
function record({Battle, Teams}, {format, seed, teams, rnd, site, turns, choices, wild}) {
  const out = [`G ${format} ${seed}`];
  const battle = new Battle({
    formatid: format, seed,
    send(type, data) {
      const lines = Array.isArray(data) ? data : String(data).split('\n');
      if (type === 'update') {
        out.push('U');
        for (const line of lines) if (!line.startsWith('|t:|')) out.push('u ' + line);
      } else if (type === 'sideupdate') {
        for (const line of lines.slice(1)) out.push(`s ${lines[0]} ${line}`);
      } else if (type === 'end') {
        out.push('e ' + lines.join(''));
      } else {
        throw new Error('unexpected send: ' + type);
      }
    },
  });
  // Log lines written so far, without the clock's. (A line can be taken out
  // of the log again, so this is the log's length now, not a running count.)
  let seen = 0, clocks = 0;
  const count = () => {
    if (seen > battle.log.length) seen = battle.log.length;
    for (; seen < battle.log.length; seen++) if (battle.log[seen].startsWith('|t:|')) clocks++;
    return battle.log.length - clocks;
  };
  const random = battle.prng.random;
  battle.prng.random = function (from, to) {
    const result = random.call(this, from, to);
    const shown = from === undefined ? Math.round(result * 2 ** 32) : result;
    out.push(`d ${from === undefined ? '-' : from} ${to === undefined ? '-' : to} ${shown} ${count()}` +
      (site ? ' ' + site() : ''));
    return result;
  };
  // A battle is given its teams packed, as a stream gives them: a set whose
  // name packs to its species' name (`Clodsire?`, `Great-Tusk`) is not the
  // same Pokémon after that as the set written out.
  // (A player with a seed and no team is given the team the format makes of
  // the seed: the trace has the seed, `S`, and the team the battle made.)
  if (teams[0].seed) {
    teams.forEach((t, i) => {
      battle.setPlayer(`p${i + 1}`, {name: 'AB'[i], seed: t.seed});
      out.push(`S p${i + 1} ${t.seed}`, `T p${i + 1} ${Teams.pack(battle.sides[i].team)}`);
    });
  } else {
    const packed = teams.map(team => Teams.pack(team));
    teams = packed.map(text => Teams.unpack(text));
    packed.forEach((text, i) => out.push(`T p${i + 1} ${text}`));
    battle.setPlayer('p1', {name: 'A', team: teams[0]});
    battle.setPlayer('p2', {name: 'B', team: teams[1]});
  }
  battle.sendUpdates();

  let updates = 0;
  // `turns` stops the game once that many turns have been played; `choices`
  // of 'switch' picks a switch whenever one is offered, and 'move' never does.
  // `wild` N: one choice in N is a wild one (wildChoice), the sides choose in
  // either order, and a side that has chosen may choose again before the
  // other has.
  while (!battle.ended && !(turns && battle.turn > turns)) {
    let chose = false;
    // Once in a long while the game is ended from outside.
    if (wild && !rnd(wild * 400)) {
      const command = ['forcewin p1', 'forcewin p2', 'forcetie', 'forcelose p1', 'forcelose p2'][rnd(5)];
      out.push('x ' + command);
      if (command.startsWith('forcelose')) battle.lose(command.slice(-2));
      else battle.win(command === 'forcetie' ? null : command.slice(-2));
      battle.sendUpdates();
      break;
    }
    const order = wild && rnd(2) ? [battle.sides[1], battle.sides[0]] : battle.sides;
    for (const side of order) {
      const r = side.activeRequest;
      if (battle.ended || !r || r.wait || side.isChoiceDone()) continue;
      const turn = battle.turn, sent = battle.log.length;
      const attempt = () => {
        let options = optionsFor(side, choices);
        let done = false;
        for (let tries = 0; tries < 32 && options.length && !done; tries++) {
          let pick = options[rnd(options.length)];
          if (wild && !rnd(wild)) pick = wildChoice(rnd, side);
          out.push(`c ${side.id} ${pick}`);
          done = battle.choose(side.id, pick);
          battle.sendUpdates();
          // A refusal may have changed the request: what is offered now.
          if (!done) options = optionsFor(side, choices === 'switch' ? '' : choices);
        }
        if (!done) {
          out.push(`c ${side.id} default`);
          if (!battle.choose(side.id, 'default')) throw new Error('no choice accepted at turn ' + battle.turn);
          battle.sendUpdates();
        }
      };
      attempt();
      // A change of mind, while the other side has yet to choose.
      for (let again = 0; wild && again < 3 && !battle.ended && side.activeRequest === r && side.isChoiceDone() && !rnd(wild); again++) {
        const options = optionsFor(side, choices);
        const pick = !rnd(4) ? 'undo' : rnd(3) && options.length ? options[rnd(options.length)] : wildChoice(rnd, side);
        out.push(`c ${side.id} ${pick}`);
        // `>p1 undo` is not a choice: BattleStream gives it to undoChoice.
        if (pick === 'undo') battle.undoChoice(side.id);
        else battle.choose(side.id, pick);
        battle.sendUpdates();
        if (!battle.ended && side.activeRequest && !side.activeRequest.wait && !side.isChoiceDone()) attempt();
      }
      chose = true;
      if (battle.turn !== turn || battle.log.length !== sent || battle.ended) updates++;
    }
    if (!chose && !battle.ended) throw new Error('stuck at turn ' + battle.turn);
  }
  out.push('E');
  return {lines: out, updates, turns: battle.turn};
}

function gen5(n) { return 'gen5,' + BigInt(n).toString(16).padStart(16, '0'); }
function sodium(n) { return 'sodium,' + BigInt.asUintN(128, BigInt(n)).toString(16).padStart(32, '0'); }

module.exports = {COMMIT, FORMATS, showdown, loadTeams, pools, randomTeam, legalTeam, teamSource, lcg, record, gen5, sodium};
