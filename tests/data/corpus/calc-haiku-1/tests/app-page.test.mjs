// Browser tests for the calculator page. Each flow runs in the real page in
// headless Chrome and reads the result text after each press. Every test that
// presses a button opens its own page, so no state leaks between cases.
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

const OPS = ['plus', 'minus', 'times', 'divide'];

let shared;

before(async () => {
  const serve = await import('../serve.mjs');
  if (typeof serve.serveStatic !== 'function') {
    throw new Error('serve.mjs does not export serveStatic');
  }
  shared = await openPage();
});

after(async () => {
  if (shared) await shared.close();
});

async function openCalc(t) {
  const p = await openPage();
  t.after(() => p.close());
  return p;
}

async function setInputs(p, first, second) {
  await p.fill('#first', first);
  await p.fill('#second', second);
}

async function press(p, id) {
  await p.click(`#${id}`);
}

function readResult(p) {
  return p.eval(() => document.getElementById('result').textContent);
}

// Opens a fresh page, sets the inputs, presses one operator, and returns the
// result text. Also checks that no console or page errors were collected.
async function runFlow(t, first, second, op) {
  const p = await openCalc(t);
  await setInputs(p, first, second);
  await press(p, op);
  const text = await readResult(p);
  assert.deepEqual(p.errors, []);
  return text;
}

test('load: inputs empty, result empty, operator buttons enabled', async () => {
  // intent: guard: the initial state comes from index.html, which needs no behaviour to be correct
  const state = await shared.eval((ids) => ({
    first: document.getElementById('first').value,
    second: document.getElementById('second').value,
    result: document.getElementById('result').textContent,
    disabled: ids.map((id) => document.getElementById(id).disabled),
  }), OPS);
  assert.deepEqual(state, {
    first: '',
    second: '',
    result: '',
    disabled: [false, false, false, false],
  });
  assert.deepEqual(shared.errors, []);
});

test('structure: stylesheet linked, one module script, no inline script', async () => {
  const info = await shared.eval(() => ({
    stylesheet: document.querySelector('link[rel="stylesheet"]')?.getAttribute('href'),
    moduleScripts: document.querySelectorAll('script[type="module"]').length,
    moduleSrc: document.querySelector('script[type="module"]')?.getAttribute('src'),
    inlineScripts: document.querySelectorAll('script:not([src])').length,
  }));
  assert.equal(info.stylesheet, './css/style.css');
  assert.equal(info.moduleScripts, 1);
  assert.equal(info.moduleSrc, './js/main.js');
  assert.equal(info.inlineScripts, 0);
});

test('role: result is a polite status region', async (t) => {
  const p = await openCalc(t);
  const attrs = await p.eval(() => {
    const el = document.getElementById('result');
    return { role: el.getAttribute('role'), live: el.getAttribute('aria-live') };
  });
  assert.deepEqual(attrs, { role: 'status', live: 'polite' });
});

test('divide: 6 divided by 3 shows 2', async (t) => {
  assert.equal(await runFlow(t, '6', '3', 'divide'), '2');
});

test('minus: 5 minus 2 shows 3', async (t) => {
  assert.equal(await runFlow(t, '5', '2', 'minus'), '3');
});

test('divide by zero: 6 divided by 0 shows the zero-divisor message', async (t) => {
  assert.equal(await runFlow(t, '6', '0', 'divide'), 'cannot divide by zero');
});

test('negative zero: 6 divided by -0 shows the zero-divisor message', async (t) => {
  assert.equal(await runFlow(t, '6', '-0', 'divide'), 'cannot divide by zero');
});

test('plus: 6 plus 0 shows 6', async (t) => {
  assert.equal(await runFlow(t, '6', '0', 'plus'), '6');
});

test('empty: both inputs blank shows the enter-two-numbers message', async (t) => {
  assert.equal(await runFlow(t, '', '', 'plus'), 'enter two numbers');
});

test('overflow: 1e200 times 1e200 shows result too large', async (t) => {
  assert.equal(await runFlow(t, '1e200', '1e200', 'times'), 'result too large');
});

test('float: 0.1 plus 0.2 shows 0.3', async (t) => {
  assert.equal(await runFlow(t, '0.1', '0.2', 'plus'), '0.3');
});

test('recalculation: a later divide replaces the earlier message', async (t) => {
  const p = await openCalc(t);
  await setInputs(p, '6', '0');
  await press(p, 'divide');
  assert.equal(await readResult(p), 'cannot divide by zero');
  await p.fill('#second', '2');
  await press(p, 'divide');
  assert.equal(await readResult(p), '3');
  assert.deepEqual(p.errors, []);
});

test('write count: each press writes the result text exactly once', async (t) => {
  const p = await openCalc(t);
  // Count every recorded mutation, not observer callbacks, so two writes in
  // one microtask are still seen as two.
  await p.eval(() => {
    window.__writes = 0;
    new MutationObserver((records) => {
      window.__writes += records.length;
    }).observe(document.getElementById('result'), {
      childList: true,
      characterData: true,
      subtree: true,
    });
  });
  const cases = [
    ['6', '3', 'divide'],
    ['6', '0', 'divide'],
    ['', '', 'plus'],
    ['1e200', '1e200', 'times'],
  ];
  for (const [a, b, op] of cases) {
    await p.eval(() => {
      window.__writes = 0;
    });
    await setInputs(p, a, b);
    await press(p, op);
    // Let pending mutation-observer callbacks run before reading the count.
    await p.eval(() => new Promise((resolve) => setTimeout(resolve, 0)));
    const writes = await p.eval(() => window.__writes);
    assert.equal(writes, 1, `press ${op} with ${a}, ${b} wrote ${writes} times`);
  }
  assert.deepEqual(p.errors, []);
});

test('no NaN or Infinity text is ever shown', async (t) => {
  const cases = [
    ['1e308', '1e-308', 'divide', 'result too large'],
    ['1e400', '1', 'plus', 'enter two numbers'],
    ['1e308', '1e308', 'plus', 'result too large'],
    ['0', '0', 'divide', 'cannot divide by zero'],
    ['-1e308', '1e308', 'times', 'result too large'],
  ];
  for (const [a, b, op, expected] of cases) {
    const text = await runFlow(t, a, b, op);
    assert.equal(text, expected, `${a} ${op} ${b}`);
    assert.doesNotMatch(text, /NaN|Infinity/);
  }
});

test('console: no console or page errors after load or after any press', async (t) => {
  // intent: guard: a page with no errors stays error-free; this passes on the stub and fails when errors appear
  const p = await openCalc(t);
  assert.deepEqual(p.errors, []);
  const pairs = [
    ['6', '3'],
    ['6', '0'],
    ['', ''],
    ['1e200', '1e200'],
    ['0.1', '0.2'],
  ];
  for (const op of OPS) {
    for (const [a, b] of pairs) {
      await setInputs(p, a, b);
      await press(p, op);
      assert.deepEqual(p.errors, [], `after ${op} with ${a}, ${b}`);
    }
  }
});

