import { test } from 'node:test';
import assert from 'node:assert/strict';
import { withPage } from './helpers/browser.mjs';

// The page supplies the markup; the module under test is wired by the inline script.
// `first` starts with stale invalid state so the bind step's cleanup is observable.
const PAGE = `<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>Fields</title></head>
<body>
<label>First <input id="first" type="number" autocomplete="off" aria-invalid="true" aria-describedby="first-hint"></label>
<span id="first-hint" hidden></span>
<label>Second <input id="second" type="number" autocomplete="off"></label>
<span id="second-hint" hidden></span>
<script type="module">
import { bindFields, readFields, clearField, clearFields, focusedField, fieldHasValue } from '/src/app-fields.js';
window.calls = [];
bindFields((changed) => window.calls.push(changed));
Object.assign(window, { readFields, clearField, clearFields, focusedField, fieldHasValue });
window.ready = true;
</script>
</body>
</html>`;

// Opens the page, waits for the module to be wired, runs the test body, and checks for page errors.
async function openFields(fn) {
  return withPage({ html: PAGE }, async (page) => {
    await page.waitFor(() => window.ready === true);
    await fn(page);
    assert.deepEqual(page.errors, []);
  });
}

// Text and hidden state of a hint element.
function hintOf(page, id) {
  return page.eval((id) => {
    const el = document.getElementById(id);
    return { text: el.textContent, hidden: el.hidden };
  }, id);
}

// The aria attributes of an input, null where absent.
function ariaOf(page, id) {
  return page.eval((id) => {
    const el = document.getElementById(id);
    return {
      invalid: el.getAttribute('aria-invalid'),
      describedBy: el.getAttribute('aria-describedby'),
    };
  }, id);
}

test('unreadable text in first shows "not a number", is visible, and marks first invalid', () =>
  openFields(async (page) => {
    await page.fill('#first', '1e');
    const hint = await hintOf(page, 'first-hint');
    assert.equal(hint.text, 'not a number');
    assert.equal(hint.hidden, false);
    assert.notEqual(await page.box('#first-hint'), null);
    assert.deepStrictEqual(await ariaOf(page, 'first'), { invalid: 'true', describedBy: 'first-hint' });
  }));

test('1e400 in second shows "too large to show", is visible, and marks second invalid', () =>
  openFields(async (page) => {
    await page.fill('#second', '1e400');
    const hint = await hintOf(page, 'second-hint');
    assert.equal(hint.text, 'too large to show');
    assert.equal(hint.hidden, false);
    assert.notEqual(await page.box('#second-hint'), null);
    assert.deepStrictEqual(await ariaOf(page, 'second'), { invalid: 'true', describedBy: 'second-hint' });
  }));

test('a valid number in first after unreadable text hides the hint and removes its aria state', () =>
  openFields(async (page) => {
    await page.fill('#first', '1e');
    assert.equal((await hintOf(page, 'first-hint')).text, 'not a number');
    await page.fill('#first', '5');
    const hint = await hintOf(page, 'first-hint');
    assert.equal(hint.hidden, true);
    assert.equal(hint.text, '');
    assert.equal(await page.box('#first-hint'), null);
    assert.deepStrictEqual(await ariaOf(page, 'first'), { invalid: null, describedBy: null });
  }));

test('clearing second after 1e400 hides its hint, empties it, and removes its aria state', () =>
  openFields(async (page) => {
    await page.fill('#second', '1e400');
    assert.equal((await hintOf(page, 'second-hint')).text, 'too large to show');
    await page.eval(() => clearField('second'));
    assert.equal(await page.eval(() => document.getElementById('second').value), '');
    const hint = await hintOf(page, 'second-hint');
    assert.equal(hint.hidden, true);
    assert.equal(hint.text, '');
    assert.equal(await page.box('#second-hint'), null);
    assert.deepStrictEqual(await ariaOf(page, 'second'), { invalid: null, describedBy: null });
  }));

test('readFields reads unreadable text as unreadable, an empty field as empty, and 7 as 7', () =>
  openFields(async (page) => {
    await page.fill('#first', '1e');
    const unreadable = await page.eval(() => readFields());
    assert.deepStrictEqual(unreadable.first, { ok: false, reason: 'unreadable' });
    assert.deepStrictEqual(unreadable.second, { ok: false, reason: 'empty' });

    await page.fill('#first', '7');
    const seven = await page.eval(() => readFields());
    assert.equal(seven.first.ok, true);
    assert.ok(Math.abs(seven.first.value - 7) < 1e-9);
    assert.deepStrictEqual(seven.second, { ok: false, reason: 'empty' });
  }));

test('clearFields empties both inputs and hides both hints, and fieldHasValue follows', () =>
  openFields(async (page) => {
    await page.fill('#first', '1e');
    await page.fill('#second', '3');
    assert.equal(await page.eval(() => fieldHasValue('first')), true);
    assert.equal(await page.eval(() => fieldHasValue('second')), true);
    assert.notEqual(await page.box('#first-hint'), null);

    await page.eval(() => clearFields());
    assert.equal(await page.eval(() => document.getElementById('first').value), '');
    assert.equal(await page.eval(() => document.getElementById('second').value), '');
    assert.equal(await page.box('#first-hint'), null);
    assert.equal(await page.box('#second-hint'), null);
    assert.equal(await page.eval(() => fieldHasValue('first')), false);
    assert.equal(await page.eval(() => fieldHasValue('second')), false);
  }));

test('focusedField is first with focus on the first input and null with focus on the page body', () =>
  openFields(async (page) => {
    await page.eval(() => document.getElementById('first').focus());
    assert.equal(await page.eval(() => focusedField()), 'first');

    await page.eval(() => document.getElementById('second').focus());
    assert.equal(await page.eval(() => focusedField()), 'second');

    await page.eval(() => document.activeElement.blur());
    assert.equal(await page.eval(() => document.activeElement === document.body), true);
    assert.equal(await page.eval(() => focusedField()), null);
  }));

test('typing calls onChange with false, and a change event calls it with true', () =>
  openFields(async (page) => {
    await page.fill('#first', '7');
    const typed = await page.eval(() => window.calls.slice());
    assert.ok(typed.length > 0, 'typing should call onChange');
    assert.ok(typed.every((c) => c === false), `typing should pass false, got ${JSON.stringify(typed)}`);

    await page.press('Tab');
    const after = await page.eval(() => window.calls.slice());
    assert.equal(after.at(-1), true);
  }));

test('bindFields hides both hints and removes stale aria state from both inputs', () =>
  openFields(async (page) => {
    // The page markup starts first with aria-invalid and aria-describedby; bindFields must clear them.
    assert.deepStrictEqual(await ariaOf(page, 'first'), { invalid: null, describedBy: null });
    assert.deepStrictEqual(await ariaOf(page, 'second'), { invalid: null, describedBy: null });
    assert.equal(await page.box('#first-hint'), null);
    assert.equal(await page.box('#second-hint'), null);
  }));
