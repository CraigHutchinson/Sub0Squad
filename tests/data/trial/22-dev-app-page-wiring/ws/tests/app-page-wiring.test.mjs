import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createDom } from './helpers/dom-stub.mjs';
import { withPage } from './helpers/browser.mjs';
import { bindPage } from '../src/app-page-wiring.js';

const OPS = ['plus', 'minus', 'times', 'divide'];

const PAGE = `<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>wiring</title></head>
<body>
<main id="app"></main>
<script type="module">
import { PAGE_BODY } from '/src/app-page-view.js';
import { bindPage } from '/src/app-page-wiring.js';
document.getElementById('app').innerHTML = PAGE_BODY;
bindPage(document);
document.body.dataset.ready = 'yes';
</script>
</body>
</html>`;

// Builds a fake page with the ids and data-op buttons the wiring reads.
function setup({ withResult = true, bind = true } = {}) {
  const { document, add } = createDom();
  const first = add('input', { id: 'first' });
  const second = add('input', { id: 'second' });
  const buttons = {};
  for (const op of OPS) {
    buttons[op] = add('button', { id: `btn-${op}` });
    buttons[op].setAttribute('data-op', op);
  }
  let result = null;
  if (withResult) {
    result = add('p', { id: 'result' });
    add('span', { id: 'result-tag' }, result);
    add('span', { id: 'result-text' }, result);
  }
  const s = { doc: document, first, second, buttons, result };
  if (bind) bindPage(document);
  return s;
}

const textOf = (s) => s.doc.getElementById('result-text').textContent;
const tagOf = (s) => s.doc.getElementById('result-tag').textContent;
const kindOf = (s) => s.doc.getElementById('result').dataset.kind;
const pressedOf = (s) => OPS.filter((op) => s.buttons[op].getAttribute('aria-pressed') === 'true');
const invalidOf = (el) => el.getAttribute('aria-invalid');

// Real input events: set the value, then fire input.
const edit = (el, value) => {
  el.value = value;
  el.dispatch('input');
};
const enter = (el) => el.dispatch('keydown', { key: 'Enter' });
const pick = (s, op) => s.buttons[op].click();

async function ready(page) {
  await page.waitFor(() => document.body.dataset.ready === 'yes');
}

async function readState(page) {
  return page.eval(() => ({
    text: document.getElementById('result-text').textContent,
    tag: document.getElementById('result-tag').textContent,
    kind: document.getElementById('result').dataset.kind,
    pressed: [...document.querySelectorAll('[aria-pressed="true"]')].map((b) => b.id),
    focus: document.activeElement ? document.activeElement.id : '',
  }));
}

// ---- fake DOM tests -------------------------------------------------------

test('fake DOM: 3 and 4 then plus gives "3 + 4 = 7" with plus pressed', () => {
  const s = setup();
  edit(s.first, '3');
  edit(s.second, '4');
  pick(s, 'plus');
  assert.equal(textOf(s), '3 + 4 = 7');
  assert.equal(tagOf(s), '');
  assert.equal(kindOf(s), 'ok');
  assert.deepEqual(pressedOf(s), ['plus']);
});

test('fake DOM: before an operator is chosen, input only sets markers', () => {
  const s = setup();
  edit(s.first, '3');
  edit(s.second, '4');
  assert.equal(textOf(s), '');
  assert.equal(tagOf(s), '');
  assert.deepEqual(pressedOf(s), []);
  assert.equal(invalidOf(s.first), null);
  assert.equal(invalidOf(s.second), null);
  edit(s.first, 'x');
  assert.equal(invalidOf(s.first), 'true');
  assert.equal(textOf(s), '');
  assert.deepEqual(pressedOf(s), []);
});

test('fake DOM: Enter recalculates once an operator is chosen', () => {
  const s = setup();
  edit(s.first, '3');
  edit(s.second, '4');
  pick(s, 'plus');
  s.first.value = '10';
  s.first.dispatch('keydown', { key: 'a' });
  assert.equal(textOf(s), '3 + 4 = 7');
  enter(s.first);
  assert.equal(textOf(s), '10 + 4 = 14');
  edit(s.second, '9');
  assert.equal(textOf(s), '10 + 9 = 19');
  s.second.value = '2';
  s.second.dispatch('keydown', { key: 'a' });
  assert.equal(textOf(s), '10 + 9 = 19');
  enter(s.second);
  assert.equal(textOf(s), '10 + 2 = 12');
  assert.deepEqual(pressedOf(s), ['plus']);
});

test('fake DOM: Enter does nothing before an operator is chosen', () => {
  const s = setup();
  edit(s.first, '3');
  edit(s.second, '4');
  enter(s.first);
  enter(s.second);
  assert.equal(textOf(s), '');
  assert.equal(tagOf(s), '');
  assert.deepEqual(pressedOf(s), []);
});

test('fake DOM: after plus, editing either field updates at once and plus stays pressed', () => {
  const s = setup();
  edit(s.first, '3');
  edit(s.second, '4');
  pick(s, 'plus');
  edit(s.first, '20');
  assert.equal(textOf(s), '20 + 4 = 24');
  edit(s.second, '1');
  assert.equal(textOf(s), '20 + 1 = 21');
  assert.deepEqual(pressedOf(s), ['plus']);
});

test('fake DOM: divide by zero shows the error, clears pressed, keeps divide chosen', () => {
  const s = setup();
  edit(s.first, '8');
  edit(s.second, '0');
  pick(s, 'divide');
  assert.equal(tagOf(s), 'error');
  assert.equal(textOf(s), 'cannot divide by zero');
  assert.equal(kindOf(s), 'error');
  assert.deepEqual(pressedOf(s), []);
  edit(s.second, '2');
  assert.equal(textOf(s), '8 \u00f7 2 = 4');
  assert.equal(tagOf(s), '');
  assert.deepEqual(pressedOf(s), ['divide']);
});

test('fake DOM: a bad second number sets aria-invalid, a valid one clears it', () => {
  const s = setup();
  edit(s.first, '3');
  pick(s, 'plus');
  edit(s.second, 'abc');
  assert.equal(invalidOf(s.second), 'true');
  assert.equal(invalidOf(s.first), null);
  assert.equal(tagOf(s), 'error');
  assert.equal(textOf(s), 'second number is not a valid number');
  edit(s.second, '7');
  assert.equal(invalidOf(s.second), null);
  assert.equal(textOf(s), '3 + 7 = 10');
  assert.equal(tagOf(s), '');
});

test('fake DOM: a field the browser reports as badInput gives the invalid message', () => {
  const s = setup();
  edit(s.first, '3');
  pick(s, 'plus');
  s.second.validity = { badInput: true };
  edit(s.second, '');
  assert.equal(invalidOf(s.second), 'true');
  assert.equal(textOf(s), 'second number is not a valid number');
});

test('fake DOM: times with 5 and 4 gives "5 × 4 = 20" with btn-times pressed only', () => {
  const s = setup();
  edit(s.first, '5');
  edit(s.second, '4');
  s.buttons.times.click();
  assert.equal(textOf(s), '5 \u00d7 4 = 20');
  assert.deepEqual(pressedOf(s), ['times']);
  assert.equal(s.buttons.times.getAttribute('aria-pressed'), 'true');
});

test('fake DOM: minus uses the true minus sign and is pressed alone', () => {
  const s = setup();
  edit(s.first, '9');
  edit(s.second, '4');
  pick(s, 'minus');
  assert.equal(textOf(s), '9 \u2212 4 = 5');
  assert.deepEqual(pressedOf(s), ['minus']);
});

test('fake DOM: empty first with times marks first, then typing 5 clears it', () => {
  const s = setup();
  edit(s.second, '4');
  pick(s, 'times');
  assert.equal(invalidOf(s.first), 'true');
  assert.equal(invalidOf(s.second), null);
  assert.equal(tagOf(s), 'error');
  assert.equal(textOf(s), 'enter a first number');
  edit(s.first, '5');
  assert.equal(invalidOf(s.first), null);
  assert.equal(textOf(s), '5 \u00d7 4 = 20');
  assert.deepEqual(pressedOf(s), ['times']);
});

test('fake DOM: bindPage does nothing at load beyond attaching handlers', () => {
  const s = setup({ bind: false });
  s.first.value = '3';
  s.second.value = '4';
  bindPage(s.doc);
  assert.equal(textOf(s), '');
  assert.equal(tagOf(s), '');
  assert.deepEqual(pressedOf(s), []);
  assert.equal(invalidOf(s.first), null);
  assert.equal(invalidOf(s.second), null);
});

test('fake DOM: missing elements are skipped without throwing', () => {
  const s = setup({ withResult: false });
  assert.doesNotThrow(() => {
    edit(s.first, '3');
    edit(s.second, '4');
    pick(s, 'plus');
    edit(s.first, '6');
    enter(s.second);
  });
  const empty = createDom();
  assert.doesNotThrow(() => bindPage(empty.document));
});

// ---- real browser tests ---------------------------------------------------

test('browser: 3 and 4 then plus shows "3 + 4 = 7" with plus pressed', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#first', '3');
    await page.fill('#second', '4');
    await page.click('#btn-plus');
    await page.waitFor(() => document.getElementById('result-text').textContent === '3 + 4 = 7');
    const state = await readState(page);
    assert.equal(state.text, '3 + 4 = 7');
    assert.equal(state.tag, '');
    assert.equal(state.kind, 'ok');
    assert.deepEqual(state.pressed, ['btn-plus']);
    assert.deepEqual(page.errors, []);
  });
});

test('browser: before an operator, typing leaves the result empty and nothing pressed', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#first', '3');
    await page.fill('#second', '4');
    const state = await readState(page);
    assert.equal(state.text, '');
    assert.equal(state.tag, '');
    assert.deepEqual(state.pressed, []);
    assert.deepEqual(page.errors, []);
  });
});

test('browser: Enter in second after plus shows the sum and focus stays in second', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#first', '3');
    await page.fill('#second', '4');
    await page.click('#btn-plus');
    await page.waitFor(() => document.getElementById('result-text').textContent === '3 + 4 = 7');
    // Change first without an input event, so only Enter can recalculate.
    await page.eval(() => {
      document.getElementById('first').value = '8';
      document.getElementById('second').focus();
    });
    await page.press('Enter');
    await page.waitFor(() => document.getElementById('result-text').textContent === '8 + 4 = 12');
    const state = await readState(page);
    assert.equal(state.text, '8 + 4 = 12');
    assert.equal(state.focus, 'second');
    assert.deepEqual(state.pressed, ['btn-plus']);
    assert.deepEqual(page.errors, []);
  });
});

test('browser: editing a field after plus updates at once and plus stays pressed', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#first', '3');
    await page.fill('#second', '4');
    await page.click('#btn-plus');
    await page.fill('#first', '10');
    await page.waitFor(() => document.getElementById('result-text').textContent === '10 + 4 = 14');
    const state = await readState(page);
    assert.equal(state.text, '10 + 4 = 14');
    assert.deepEqual(state.pressed, ['btn-plus']);
    assert.deepEqual(page.errors, []);
  });
});

test('browser: divide by zero shows the error with no pressed operator, divide still chosen', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#first', '8');
    await page.fill('#second', '0');
    await page.click('#btn-divide');
    await page.waitFor(() => document.getElementById('result-text').textContent === 'cannot divide by zero');
    const state = await readState(page);
    assert.equal(state.tag, 'error');
    assert.equal(state.kind, 'error');
    assert.deepEqual(state.pressed, []);
    await page.fill('#second', '2');
    await page.waitFor(() => document.getElementById('result-text').textContent === '8 \u00f7 2 = 4');
    const after = await readState(page);
    assert.deepEqual(after.pressed, ['btn-divide']);
    assert.deepEqual(page.errors, []);
  });
});

test('browser: an invalid second number shows its message and aria-invalid, which a valid one clears', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#first', '3');
    await page.click('#btn-plus');
    // Chrome keeps "1e" out of the value: the field reports badInput, not empty.
    await page.fill('#second', '1e');
    await page.waitFor(() => document.getElementById('result-text').textContent === 'second number is not a valid number');
    const invalid = await page.eval(() => document.getElementById('second').getAttribute('aria-invalid'));
    assert.equal(invalid, 'true');
    await page.fill('#second', '7');
    await page.waitFor(() => document.getElementById('result-text').textContent === '3 + 7 = 10');
    const cleared = await page.eval(() => document.getElementById('second').getAttribute('aria-invalid'));
    assert.equal(cleared, null);
    assert.deepEqual(page.errors, []);
  });
});

test('browser: empty first with times marks first, then typing 5 shows "5 × 4 = 20"', async () => {
  await withPage({ html: PAGE }, async (page) => {
    await ready(page);
    await page.fill('#second', '4');
    await page.click('#btn-times');
    await page.waitFor(() => document.getElementById('result-text').textContent === 'enter a first number');
    const marked = await page.eval(() => ({
      first: document.getElementById('first').getAttribute('aria-invalid'),
      second: document.getElementById('second').getAttribute('aria-invalid'),
      tag: document.getElementById('result-tag').textContent,
    }));
    assert.equal(marked.first, 'true');
    assert.equal(marked.second, null);
    assert.equal(marked.tag, 'error');
    await page.fill('#first', '5');
    await page.waitFor(() => document.getElementById('result-text').textContent === '5 \u00d7 4 = 20');
    const state = await readState(page);
    assert.deepEqual(state.pressed, ['btn-times']);
    const cleared = await page.eval(() => document.getElementById('first').getAttribute('aria-invalid'));
    assert.equal(cleared, null);
    assert.deepEqual(page.errors, []);
  });
});
