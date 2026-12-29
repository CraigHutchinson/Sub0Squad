import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createDom } from './helpers/dom-stub.mjs';
import { withPage } from './helpers/browser.mjs';
import { mountCalculator, renderResult } from '../src/app-controller.js';

const OP_KEYS = ['plus', 'minus', 'times', 'divide'];
const IDLE_TEXT = 'choose an operation';

// ---------- node: fake DOM ----------

function makeDom() {
  const { document, add } = createDom();
  const els = {
    a: add('input', { id: 'a', value: '' }),
    b: add('input', { id: 'b', value: '' }),
    aError: add('span', { id: 'a-error' }),
    bError: add('span', { id: 'b-error' }),
    result: add('div', { id: 'result' }),
    echo: add('span', { id: 'result-echo' }),
    spoken: add('span', { id: 'result-spoken' }),
  };
  els.ops = {};
  for (const key of OP_KEYS) {
    els.ops[key] = add('button', { id: 'op-' + key });
  }
  // A typed-in number field that is not in a bad-input state.
  els.a.validity = { badInput: false };
  els.b.validity = { badInput: false };
  return { document, els };
}

const attr = (el, name) => el.getAttribute(name) ?? null;

const stateOf = (el) => el.getAttribute('data-state') ?? el.dataset?.state ?? null;

function assertPressed(ops, key) {
  for (const k of OP_KEYS) {
    assert.equal(attr(ops[k], 'aria-pressed'), k === key ? 'true' : 'false', 'aria-pressed on ' + k);
  }
}

test('mountCalculator sets the idle state on load', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  assert.equal(els.echo.textContent, IDLE_TEXT);
  assert.equal(els.spoken.textContent, IDLE_TEXT);
  assert.equal(stateOf(els.result), 'empty');
  assertPressed(els.ops, null);
});

test('renderResult writes echo and spoken for a value', () => {
  const { document, els } = makeDom();
  renderResult(document, { state: 'value', text: '7 × 6 = 42', spoken: '7 times 6 equals 42' }, 'times');
  assert.equal(els.echo.textContent, '7 × 6 = 42');
  assert.equal(els.spoken.textContent, '7 times 6 equals 42');
  assert.equal(stateOf(els.result), 'value');
  assertPressed(els.ops, 'times');
});

test('renderResult writes the error text to both lines', () => {
  const { document, els } = makeDom();
  renderResult(document, { state: 'error', text: 'Error: cannot divide by zero' }, 'divide');
  assert.equal(els.echo.textContent, 'Error: cannot divide by zero');
  assert.equal(els.spoken.textContent, 'Error: cannot divide by zero');
  assert.equal(stateOf(els.result), 'error');
  assertPressed(els.ops, 'divide');
});

test('renderResult passes a rounded quotient through unchanged', () => {
  const { document, els } = makeDom();
  renderResult(
    document,
    {
      state: 'value',
      text: '1 ÷ 3 = ≈0.333333333333',
      spoken: '1 divided by 3 equals approximately 0.333333333333',
    },
    'divide',
  );
  assert.equal(els.echo.textContent, '1 ÷ 3 = ≈0.333333333333');
  assert.equal(els.spoken.textContent, '1 divided by 3 equals approximately 0.333333333333');
  assert.equal(stateOf(els.result), 'value');
  assertPressed(els.ops, 'divide');
});

test('a 7 and 6 times press shows the product', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '7';
  els.b.value = '6';
  els.ops.times.click();
  assert.equal(els.echo.textContent, '7 × 6 = 42');
  assert.equal(els.spoken.textContent, '7 times 6 equals 42');
  assert.equal(stateOf(els.result), 'value');
  assert.equal(els.aError.textContent, '');
  assert.equal(els.bError.textContent, '');
  assertPressed(els.ops, 'times');
});

test('a comma in the first field is reported in the field and both lines', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '1,5';
  els.a.validity = { badInput: false };
  els.b.value = '6';
  els.ops.times.click();
  assert.equal(els.aError.textContent, 'Error: use a full stop, not a comma');
  assert.equal(attr(els.a, 'aria-describedby'), 'a-error');
  assert.equal(els.echo.textContent, 'Error: use a full stop, not a comma');
  assert.equal(els.spoken.textContent, 'Error: use a full stop, not a comma');
  assert.equal(stateOf(els.result), 'error');
  assertPressed(els.ops, 'times');
});

test('bad input in the first field is read as x and reported as not a plain decimal', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '';
  els.a.validity = { badInput: true };
  els.b.value = '6';
  els.ops.plus.click();
  assert.equal(els.aError.textContent, 'Error: the first number must be a plain decimal number');
  assert.equal(attr(els.a, 'aria-describedby'), 'a-error');
  assert.equal(els.echo.textContent, 'Error: the first number must be a plain decimal number');
  assert.equal(stateOf(els.result), 'error');
  assertPressed(els.ops, 'plus');
});

test('an empty first field is reported on that field only', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '';
  els.b.value = '7';
  els.ops.times.click();
  assert.equal(els.aError.textContent, 'Error: enter a value for the first number');
  assert.equal(attr(els.a, 'aria-describedby'), 'a-error');
  assert.equal(els.bError.textContent, '');
  assert.equal(attr(els.b, 'aria-describedby'), null);
  assert.equal(els.echo.textContent, 'Error: enter a value for the first number');
  assert.equal(els.spoken.textContent, 'Error: enter a value for the first number');
  assert.equal(stateOf(els.result), 'error');
  assertPressed(els.ops, 'times');
});

test('an empty second field is reported on that field only', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '7';
  els.b.value = '';
  els.ops.times.click();
  assert.equal(els.bError.textContent, 'Error: enter a value for the second number');
  assert.equal(attr(els.b, 'aria-describedby'), 'b-error');
  assert.equal(els.aError.textContent, '');
  assert.equal(attr(els.a, 'aria-describedby'), null);
  assert.equal(els.echo.textContent, 'Error: enter a value for the second number');
  assert.equal(stateOf(els.result), 'error');
  assertPressed(els.ops, 'times');
});

test('a valid press clears both field messages and their aria-describedby', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '';
  els.b.value = '';
  els.ops.times.click();
  assert.equal(attr(els.a, 'aria-describedby'), 'a-error');
  assert.equal(attr(els.b, 'aria-describedby'), 'b-error');

  els.a.value = '7';
  els.b.value = '6';
  els.ops.times.click();
  assert.equal(els.aError.textContent, '');
  assert.equal(els.bError.textContent, '');
  assert.equal(attr(els.a, 'aria-describedby'), null);
  assert.equal(attr(els.b, 'aria-describedby'), null);
  assert.equal(els.echo.textContent, '7 × 6 = 42');
});

test('dividing by zero shows the error, then a valid divide recovers', () => {
  const { document, els } = makeDom();
  mountCalculator(document);
  els.a.value = '12';
  els.b.value = '0';
  els.ops.divide.click();
  assert.equal(els.echo.textContent, 'Error: cannot divide by zero');
  assert.equal(els.spoken.textContent, 'Error: cannot divide by zero');
  assert.equal(stateOf(els.result), 'error');
  assertPressed(els.ops, 'divide');

  els.b.value = '4';
  els.ops.divide.click();
  assert.equal(els.echo.textContent, '12 ÷ 4 = 3');
  assert.equal(els.spoken.textContent, '12 divided by 4 equals 3');
  assert.equal(stateOf(els.result), 'value');
  assertPressed(els.ops, 'divide');
});

// ---------- Chrome: a page of its own ----------

const PAGE_HTML = `<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>Calculator</title></head>
<body>
<main>
  <label>First number <input id="a" type="number" step="any"></label>
  <span id="a-error"></span>
  <label>Second number <input id="b" type="number" step="any"></label>
  <span id="b-error"></span>
  <div>
    <button id="op-plus" type="button">+</button>
    <button id="op-minus" type="button">−</button>
    <button id="op-times" type="button">×</button>
    <button id="op-divide" type="button">÷</button>
  </div>
  <p id="result">
    <span id="result-echo"></span>
    <span id="result-spoken"></span>
  </p>
</main>
<script type="module">import '/src/app-controller.js';</script>
</body>
</html>`;

const shown = (page, id) => page.eval((id) => document.getElementById(id).textContent, id);

const attrOf = (page, id, name) =>
  page.eval((id, name) => document.getElementById(id).getAttribute(name), id, name);

const pressedOf = (page, key) => attrOf(page, 'op-' + key, 'aria-pressed');

const stateOfPage = (page) =>
  page.eval(() => document.getElementById('result').getAttribute('data-state'));

async function waitForText(page, id, text) {
  await page.waitFor((id, text) => document.getElementById(id).textContent === text, {
    args: [id, text],
  });
}

async function waitForState(page, state) {
  await page.waitFor(
    (state) => document.getElementById('result').getAttribute('data-state') === state,
    { args: [state] },
  );
}

async function assertPressedPage(page, key) {
  for (const k of OP_KEYS) {
    assert.equal(await pressedOf(page, k), k === key ? 'true' : 'false', 'aria-pressed on ' + k);
  }
}

test('the page shows the idle state on load', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await waitForText(page, 'result-echo', IDLE_TEXT);
    assert.equal(await shown(page, 'result-spoken'), IDLE_TEXT);
    assert.equal(await stateOfPage(page), 'empty');
    await assertPressedPage(page, null);
    assert.deepEqual(page.errors, []);
  });
});

test('7 times 6 shows the product and the spoken line', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await page.fill('#a', '7');
    await page.fill('#b', '6');
    await page.click('#op-times');
    await waitForText(page, 'result-echo', '7 × 6 = 42');
    assert.equal(await shown(page, 'result-spoken'), '7 times 6 equals 42');
    assert.equal(await stateOfPage(page), 'value');
    assert.equal(await pressedOf(page, 'times'), 'true');
    await assertPressedPage(page, 'times');
    assert.deepEqual(page.errors, []);
  });
});

test('12 divided by 0 shows the error, then 4 recovers', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await page.fill('#a', '12');
    await page.fill('#b', '0');
    await page.click('#op-divide');
    await waitForState(page, 'error');
    assert.equal(await shown(page, 'result-echo'), 'Error: cannot divide by zero');
    assert.equal(await shown(page, 'result-spoken'), 'Error: cannot divide by zero');

    await page.fill('#b', '4');
    await page.click('#op-divide');
    await waitForState(page, 'value');
    assert.equal(await shown(page, 'result-echo'), '12 ÷ 4 = 3');
    assert.equal(await shown(page, 'result-spoken'), '12 divided by 4 equals 3');
    assert.deepEqual(page.errors, []);
  });
});

test('an empty second field gets its message and aria-describedby', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await page.fill('#a', '7');
    await page.click('#op-times');
    await page.waitFor(() =>
      document.getElementById('b-error').textContent === 'Error: enter a value for the second number',
    );
    assert.equal(
      await shown(page, 'b-error'),
      'Error: enter a value for the second number',
    );
    assert.equal(await attrOf(page, 'b', 'aria-describedby'), 'b-error');
    assert.equal(await shown(page, 'a-error'), '');
    assert.equal(await attrOf(page, 'a', 'aria-describedby'), null);
    assert.deepEqual(page.errors, []);
  });
});

test('changing the first field keeps the result until an operator is pressed', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await page.fill('#a', '7');
    await page.fill('#b', '6');
    await page.click('#op-times');
    await waitForText(page, 'result-echo', '7 × 6 = 42');

    await page.fill('#a', '9');
    assert.equal(await shown(page, 'result-echo'), '7 × 6 = 42');
    assert.equal(await shown(page, 'result-spoken'), '7 times 6 equals 42');
    assert.equal(await stateOfPage(page), 'value');

    await page.fill('#a', '12');
    await page.fill('#b', '0');
    await page.click('#op-divide');
    await waitForState(page, 'error');
    assert.equal(await shown(page, 'result-echo'), 'Error: cannot divide by zero');
    assert.deepEqual(page.errors, []);
  });
});

test('a typed comma in the first field is reported as a plain decimal error', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await page.fill('#a', '1,5');
    await page.fill('#b', '6');
    await page.click('#op-times');
    await waitForState(page, 'error');
    const message = 'Error: the first number must be a plain decimal number';
    assert.equal(await shown(page, 'a-error'), message);
    assert.equal(await shown(page, 'result-echo'), message);
    assert.equal(await attrOf(page, 'a', 'aria-describedby'), 'a-error');
    assert.deepEqual(page.errors, []);
  });
});

test('a valid operator press clears both field messages and aria-describedby', async () => {
  await withPage({ html: PAGE_HTML }, async (page) => {
    await page.click('#op-times');
    await page.waitFor(() =>
      document.getElementById('b-error').textContent !== '',
    );
    assert.equal(await shown(page, 'a-error'), 'Error: enter a value for the first number');
    assert.equal(await shown(page, 'b-error'), 'Error: enter a value for the second number');
    assert.equal(await attrOf(page, 'a', 'aria-describedby'), 'a-error');
    assert.equal(await attrOf(page, 'b', 'aria-describedby'), 'b-error');

    await page.fill('#a', '7');
    await page.fill('#b', '6');
    await page.click('#op-times');
    await waitForText(page, 'result-echo', '7 × 6 = 42');
    assert.equal(await shown(page, 'a-error'), '');
    assert.equal(await shown(page, 'b-error'), '');
    assert.equal(await attrOf(page, 'a', 'aria-describedby'), null);
    assert.equal(await attrOf(page, 'b', 'aria-describedby'), null);
    assert.deepEqual(page.errors, []);
  });
});
