// SPDX-License-Identifier: Apache-2.0
// Driver for the js_of_ocaml build of fiat-crypto (gh-pages branch of mit-plv/fiat-crypto).
// usage: node fiat_js_run.js <path/to/fiat_crypto.js> <out-file> <args...>
//   args are passed as argv[1..] to the unified fiat_crypto CLI, e.g.
//   word-by-word-montgomery --lang C --inline --static --use-value-barrier ck521r1 64 '<p>' mul square ...
const path = require('path');
const fs = require('fs');
const [, , jsPath, outFile, ...args] = process.argv;
const t0 = Date.now();
const mod = require(path.resolve(jsPath));
const synthesize = mod.synthesize || globalThis.synthesize;
if (typeof synthesize !== 'function') {
  console.error('synthesize() not found; exports:', Object.keys(mod));
  process.exit(2);
}
let res;
try {
  res = synthesize([[['fiat_crypto', ...args]], [], []]);
} catch (e) {
  console.error('synthesize threw:', e && e.stack ? e.stack : e);
  process.exit(3);
}
const secs = ((Date.now() - t0) / 1000).toFixed(1);
// result: [success, _, stdout chunks, stderr chunks, output files]
if (!Array.isArray(res) || res.length < 4) {
  console.error('unexpected result shape:', JSON.stringify(res).slice(0, 500));
  process.exit(4);
}
const join = (v) => (Array.isArray(v) ? v.join('') : String(v || ''));
const stdout = join(res[2]);
const stderr = join(res[3]);
fs.writeFileSync(outFile, stdout);
console.error(`done in ${secs}s; success=${res[0]}; stdout ${stdout.length} bytes; stderr ${stderr.length} bytes`);
if (stderr) console.error('--- stderr ---\n' + stderr.slice(0, 4000));
process.exit(res[0] === true ? 0 : 1);
