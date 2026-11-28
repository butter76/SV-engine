// Which blocks of Showdown's own code the recorded games never ran: the
// branches no trace has put the engine to. V8 counts them while the recorder
// plays; this merges the counts of any number of runs and prints what is
// still at zero, handler by handler.
//
// Collect (any recorder arguments, any number of processes, one directory):
//   NODE_V8_COVERAGE=build/v8 SHOWDOWN=... node tools/trace.cjs --teams random --games 2000 --first 1
// Report:
//   SHOWDOWN=... node tools/blocks.cjs [--dir build/v8] [--file moves|abilities|items|conditions|rulesets|sim]
//                                      [--entry ID] [--min CHARS] [--context LINES] [--summary 1] [--save FILE]
//
// A block is reported if it lies in an entry of the data that the checklist
// (build/dex/callbacks.json) names, or anywhere in the simulator's core.
// --save FILE keeps the merged counts (one bit a character) so that later
// runs can be added to them with --load FILE and the directory emptied.
'use strict';
const fs = require('fs');
const path = require('path');
const {showdown} = require('./lib.cjs');

const opts = {dir: 'build/v8', file: '', entry: '', min: 1, context: 0, summary: '', save: '', load: '', checklist: 'build/dex/callbacks.json'};
for (let i = 2; i < process.argv.length; i += 2) opts[process.argv[i].slice(2)] = process.argv[i + 1];
showdown();
const root = process.env.SHOWDOWN;

const DATA = ['moves', 'abilities', 'items', 'conditions', 'rulesets'];
const SIM = ['battle', 'battle-actions', 'battle-queue', 'pokemon', 'side', 'field'];
const files = new Map();
for (const name of DATA) files.set(path.join(root, 'dist/data', name + '.js'), {name, data: true});
for (const name of SIM) files.set(path.join(root, 'dist/sim', name + '.js'), {name, data: false});
for (const [file, f] of files) {
  f.text = fs.readFileSync(file, 'utf8');
  f.ran = new Uint8Array(f.text.length);   // 1: some run executed it
  f.seen = new Uint8Array(f.text.length);  // 1: inside a function V8 reported at all
}

if (opts.load && fs.existsSync(opts.load)) {
  const saved = JSON.parse(fs.readFileSync(opts.load, 'utf8'));
  for (const f of files.values()) {
    const bits = saved[f.name];
    if (!bits) continue;
    const ran = Buffer.from(bits.ran, 'base64'), seen = Buffer.from(bits.seen, 'base64');
    if (ran.length !== f.ran.length) throw new Error('saved counts are of another build of ' + f.name);
    for (let i = 0; i < ran.length; i++) f.ran[i] |= ran[i], f.seen[i] |= seen[i];
  }
}

let runs = 0;
if (fs.existsSync(opts.dir)) {
  for (const entry of fs.readdirSync(opts.dir)) {
    if (!entry.endsWith('.json')) continue;
    let report;
    try {
      report = JSON.parse(fs.readFileSync(path.join(opts.dir, entry), 'utf8'));
    } catch {
      continue; // a run still being written
    }
    let used = false;
    for (const script of report.result || []) {
      const file = script.url.startsWith('file://') ? decodeURIComponent(script.url.slice(7)) : script.url;
      const f = files.get(file);
      if (!f) continue;
      used = true;
      // Counts of this run alone: a range inside another is of fewer
      // characters and overrides it.
      const count = new Int32Array(f.text.length).fill(-1);
      const ranges = [];
      for (const fn of script.functions) for (const r of fn.ranges) ranges.push(r);
      ranges.sort((a, b) => (b.endOffset - b.startOffset) - (a.endOffset - a.startOffset));
      for (const r of ranges) count.fill(r.count, r.startOffset, Math.min(r.endOffset, f.text.length));
      for (let i = 0; i < count.length; i++) {
        if (count[i] >= 0) f.seen[i] = 1;
        if (count[i] > 0) f.ran[i] = 1;
      }
    }
    if (used) runs++;
  }
}
if (opts.save) {
  const out = {};
  for (const f of files.values()) out[f.name] = {ran: Buffer.from(f.ran).toString('base64'), seen: Buffer.from(f.seen).toString('base64')};
  fs.writeFileSync(opts.save, JSON.stringify(out));
}

// The entries the checklist names, by the file they are in.
const checklist = JSON.parse(fs.readFileSync(opts.checklist, 'utf8')).callbacks;
const inScope = new Set(checklist.map(c => c.id));

let blocks = 0, chars = 0, entries = new Map();
for (const f of files.values()) {
  if (opts.file && (opts.file === 'sim' ? f.data : f.name !== opts.file)) continue;
  const text = f.text;
  // Where each line starts, and the entry (a key at the data's first depth)
  // each line is in.
  const lineStart = [0];
  for (let i = 0; i < text.length; i++) if (text[i] === '\n') lineStart.push(i + 1);
  const lineOf = offset => {
    let lo = 0, hi = lineStart.length - 1;
    while (lo < hi) {
      const mid = (lo + hi + 1) >> 1;
      if (lineStart[mid] <= offset) lo = mid; else hi = mid - 1;
    }
    return lo;
  };
  const entryOf = new Array(lineStart.length);
  let current = '';
  for (let l = 0; l < lineStart.length; l++) {
    const line = text.slice(lineStart[l], l + 1 < lineStart.length ? lineStart[l + 1] - 1 : text.length);
    const m = f.data ? line.match(/^  ([a-z0-9]+): \{$/) : line.match(/^  (?:static |async )?([A-Za-z0-9_]+)\(.*\{$/);
    if (m) current = m[1];
    entryOf[l] = current;
  }
  // Runs of characters that were in a reported function and never ran.
  for (let i = 0; i < text.length;) {
    if (!f.seen[i] || f.ran[i]) { i++; continue; }
    let j = i;
    while (j < text.length && f.seen[j] && !f.ran[j]) j++;
    const body = text.slice(i, j);
    const from = lineOf(i), to = lineOf(j - 1);
    const entry = entryOf[from];
    const keep = body.replace(/\s+/g, '').length >= +opts.min && (!f.data || inScope.has(entry)) && (!opts.entry || entry === opts.entry);
    if (keep) {
      blocks++;
      chars += j - i;
      const key = f.name + ' ' + entry;
      entries.set(key, (entries.get(key) || 0) + 1);
      if (!opts.summary) {
        const first = Math.max(0, from - +opts.context), last = Math.min(lineStart.length - 1, to + +opts.context);
        console.log(`== ${f.name} ${entry}  lines ${from + 1}-${to + 1}`);
        for (let l = first; l <= last; l++) {
          const a = lineStart[l], b = l + 1 < lineStart.length ? lineStart[l + 1] - 1 : text.length;
          // The part of the line that never ran is between « and ».
          const s = Math.max(a, Math.min(b, i)), e = Math.max(a, Math.min(b, j));
          const shown = l < from || l > to ? text.slice(a, b) : text.slice(a, s) + '«' + text.slice(s, e) + '»' + text.slice(e, b);
          console.log((l < from || l > to ? '    ' : '  ! ') + shown);
        }
      }
    }
    i = j;
  }
}
if (opts.summary) {
  for (const [key, n] of [...entries].sort((a, b) => a[0] < b[0] ? -1 : 1)) console.log(`${key} ${n}`);
}
console.error(`${runs} runs merged; ${blocks} blocks never ran, ${chars} characters, in ${entries.size} entries`);
