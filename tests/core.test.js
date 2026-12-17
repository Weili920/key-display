// Checks the page's pure part of src/ui.html (between its "core" and "page" marker lines).
// Run: node tests/core.test.js
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const assert = require('assert/strict');

const html = fs.readFileSync(path.join(__dirname, '..', 'src', 'ui.html'), 'utf8');
const main = fs.readFileSync(path.join(__dirname, '..', 'src', 'main.cpp'), 'utf8');
const from = html.indexOf('// ---------- core (pure: no DOM) ----------');
const to = html.indexOf('// ---------- page ----------');
assert.ok(from > 0 && to > from, 'marker lines not found in src/ui.html');
const ctx = vm.createContext({});
vm.runInContext(html.slice(from, to), ctx);
const g = name => vm.runInContext(name, ctx);

let failed = 0, passed = 0;
function test(name, fn) {
  try { fn(); passed++; } catch (e) { failed++; console.log(`FAIL ${name}\n  ${e.message.split('\n').join('\n  ')}`); }
}

test('both languages have the same words', () => {
  const W = g('WORDS');
  assert.deepEqual(Object.keys(W['zh-TW']).sort(), Object.keys(W.en).sort());
  for (const k of [...html.matchAll(/data-t="([^"]+)"/g)].map(m => m[1])) assert.ok(W.en[k] !== undefined, k);
  g('setLanguage')('zh-TW');
  assert.equal(g('tr')('seconds', 3), '3 秒');
  assert.deepEqual(JSON.parse(JSON.stringify(g('tr')('sample'))), ['Ctrl', 'Shift', 'S']);
  g('setLanguage')('xx');
  assert.equal(g('tr')('pause'), 'Pause');
});

test('the preview sizes are the overlay sizes', () => {
  const m = /g_cfg\.size == "s" \? (\d+) : g_cfg\.size == "l" \? (\d+) : (\d+);/.exec(main);
  assert.ok(m, 'sizes in main.cpp');
  assert.deepEqual(JSON.parse(JSON.stringify(g('SIZES'))), { s: Number(m[1]), m: Number(m[3]), l: Number(m[2]) });
});

test('every setting the page sends is one main.cpp keeps', () => {
  const core = fs.readFileSync(path.join(__dirname, '..', 'src', 'core.h'), 'utf8');
  for (const k of ['show', 'mouse', 'pos', 'screen', 'size', 'seconds']) {
    assert.ok(html.includes(`set('${k}'`), 'page sends ' + k);
    assert.ok(core.includes(`k == "${k}"`), 'core.h takes ' + k);
  }
});

console.log(`${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
