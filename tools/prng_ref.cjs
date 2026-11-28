// Prints what tests/prng_test.cpp must print: a hash of 2,000,000 mixed calls
// to Showdown's PRNG from a gen5 seed, and of 200,000 from a sodium seed.
//
// Usage: SHOWDOWN=... node tools/prng_ref.cjs
'use strict';
const {showdown} = require('./lib.cjs');
const {PRNG} = showdown();

function run(seed, calls) {
  const prng = new PRNG(seed);
  let hash = 0xcbf29ce484222325n;
  const mix = v => { hash = BigInt.asUintN(64, (hash ^ BigInt(v)) * 0x100000001b3n); };
  for (let i = 0; i < calls; i++) {
    switch (i % 5) {
    case 0: mix(prng.random(16)); break;
    case 1: mix(prng.random(1, 101)); break;
    case 2: mix(prng.randomChance(1, 24) ? 1 : 0); break;
    case 3: mix(prng.sample([2, 2, 2, 3, 3, 3, 4, 5])); break;
    case 4: {
      const list = [0, 1, 2, 3, 4, 5];
      prng.shuffle(list, 1, 5);
      for (const v of list) mix(v);
      break;
    }
    }
  }
  return hash.toString(16).padStart(16, '0');
}
console.log(`gen5 ${run('gen5,0123456789abcdef', 2000000)} sodium ${run('sodium,00112233445566778899aabbccddeeff', 200000)}`);
