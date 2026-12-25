import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';
import * as fields from '../src/app-fields.js';
import { messageFor } from '../src/app-messages.js';

const HTML = `<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>fields</title></head>
<body>
<input id="a" type="number">
<span id="a-error"></span>
<input id="b" type="number">
<span id="b-error"></span>
<button id="op-add" type="button">+</button>
<button id="op-subtract" type="button">-</button>
<button id="op-multiply" type="button">*</button>
<button id="op-divide" type="button">/</button>
<script type="module">
import * as fields from '/src/app-fields.js';
import { messageFor } from '/src/app-messages.js';
window.fields = fields;
window.messageFor = messageFor;
window.fieldsReady = true;
</script>
</body>
</html>`;

async function openFields(t) {
  const page = await openPage({ html: HTML });
  t.after(() => page.close());
  await page.waitFor(() => window.fieldsReady === true);
  return page;
}

// intent: guard: the five exports exist in the stub too
test('app-fields exports the five functions', async () => {
  for (const name of ['fieldValues', 'setFieldValues', 'showFieldError', 'focusField', 'setPressed']) {
    assert.equal(typeof fields[name], 'function', `${name} should be a function`);
  }
});

// intent: guard: the page markup is built by the test itself, so it passes against the stubs
test('page builds the operand inputs, error spans and operation buttons', async t => {
  const page = await openFields(t);
  const shape = await page.eval(() => {
    const el = s => document.querySelector(s);
    return {
      a: el('#a') ? el('#a').tagName + ':' + el('#a').type : null,
      b: el('#b') ? el('#b').tagName + ':' + el('#b').type : null,
      aError: el('#a-error') !== null,
      bError: el('#b-error') !== null,
      add: el('#op-add') ? el('#op-add').type : null,
      subtract: el('#op-subtract') ? el('#op-subtract').type : null,
      multiply: el('#op-multiply') ? el('#op-multiply').type : null,
      divide: el('#op-divide') ? el('#op-divide').type : null,
    };
  });
  assert.deepEqual(shape, {
    a: 'INPUT:number',
    b: 'INPUT:number',
    aError: true,
    bError: true,
    add: 'button',
    subtract: 'button',
    multiply: 'button',
    divide: 'button',
  });
  assert.deepEqual(page.errors, []);
});

test('setFieldValues then fieldValues returns the same strings', async t => {
  const page = await openFields(t);
  const got = await page.eval(() => {
    window.fields.setFieldValues('12', '4');
    return window.fields.fieldValues();
  });
  assert.deepEqual(got, { a: '12', b: '4' });
  assert.deepEqual(page.errors, []);
});

// intent: guard: the stub also reads back empty fields after clearing
test('null and undefined set the fields to empty strings', async t => {
  const page = await openFields(t);
  const got = await page.eval(() => {
    window.fields.setFieldValues('5', '6');
    window.fields.setFieldValues(null, undefined);
    return window.fields.fieldValues();
  });
  assert.deepEqual(got, { a: '', b: '' });
  assert.deepEqual(page.errors, []);
});

test('showFieldError with a reason sets the message, describedby and aria-invalid on a', async t => {
  const page = await openFields(t);
  const expected = messageFor('malformed');
  const got = await page.eval(() => {
    window.fields.showFieldError('a', 'malformed');
    const input = document.getElementById('a');
    return {
      text: document.getElementById('a-error').textContent,
      describedBy: input.getAttribute('aria-describedby'),
      invalid: input.getAttribute('aria-invalid'),
    };
  });
  assert.equal(got.text, expected);
  assert.equal(got.describedBy, 'a-error');
  assert.equal(got.invalid, 'true');
  assert.deepEqual(page.errors, []);
});

test('showFieldError with null clears the message, describedby and sets aria-invalid false', async t => {
  const page = await openFields(t);
  const got = await page.eval(() => {
    window.fields.showFieldError('a', 'malformed');
    window.fields.showFieldError('a', null);
    const input = document.getElementById('a');
    return {
      text: document.getElementById('a-error').textContent,
      describedBy: input.getAttribute('aria-describedby'),
      invalid: input.getAttribute('aria-invalid'),
    };
  });
  assert.equal(got.text, '');
  assert.equal(got.describedBy, null);
  assert.equal(got.invalid, 'false');
  assert.deepEqual(page.errors, []);
});

test('showFieldError on b changes only the b field and its error', async t => {
  const page = await openFields(t);
  const expected = messageFor('divide-by-zero');
  const got = await page.eval(() => {
    window.fields.showFieldError('b', 'divide-by-zero');
    return {
      bText: document.getElementById('b-error').textContent,
      bDescribedBy: document.getElementById('b').getAttribute('aria-describedby'),
      bInvalid: document.getElementById('b').getAttribute('aria-invalid'),
      aText: document.getElementById('a-error').textContent,
      aDescribedBy: document.getElementById('a').getAttribute('aria-describedby'),
      aInvalid: document.getElementById('a').getAttribute('aria-invalid'),
    };
  });
  assert.equal(got.bText, expected);
  assert.equal(got.bDescribedBy, 'b-error');
  assert.equal(got.bInvalid, 'true');
  assert.equal(got.aText, '');
  assert.equal(got.aDescribedBy, null);
  assert.notEqual(got.aInvalid, 'true');
  assert.deepEqual(page.errors, []);
});

test('focusField b moves focus to #b', async t => {
  const page = await openFields(t);
  const id = await page.eval(() => {
    window.fields.focusField('b');
    return document.activeElement && document.activeElement.id;
  });
  assert.equal(id, 'b');
  assert.deepEqual(page.errors, []);
});

test('focusField a moves focus to #a', async t => {
  const page = await openFields(t);
  const id = await page.eval(() => {
    window.fields.focusField('b');
    window.fields.focusField('a');
    return document.activeElement && document.activeElement.id;
  });
  assert.equal(id, 'a');
  assert.deepEqual(page.errors, []);
});

test('setPressed multiply presses only the multiply button', async t => {
  const page = await openFields(t);
  const got = await page.eval(() => {
    window.fields.setPressed('multiply');
    const state = id => document.getElementById(id).getAttribute('aria-pressed');
    return {
      add: state('op-add'),
      subtract: state('op-subtract'),
      multiply: state('op-multiply'),
      divide: state('op-divide'),
    };
  });
  assert.deepEqual(got, { add: 'false', subtract: 'false', multiply: 'true', divide: 'false' });
  assert.deepEqual(page.errors, []);
});

test('setPressed moves the pressed state from one operation to another', async t => {
  const page = await openFields(t);
  const got = await page.eval(() => {
    window.fields.setPressed('add');
    window.fields.setPressed('subtract');
    const state = id => document.getElementById(id).getAttribute('aria-pressed');
    return {
      add: state('op-add'),
      subtract: state('op-subtract'),
      multiply: state('op-multiply'),
      divide: state('op-divide'),
    };
  });
  assert.deepEqual(got, { add: 'false', subtract: 'true', multiply: 'false', divide: 'false' });
  assert.deepEqual(page.errors, []);
});

test('setPressed with an unmatched operation sets all four to false', async t => {
  const page = await openFields(t);
  const got = await page.eval(() => {
    window.fields.setPressed('divide');
    window.fields.setPressed('power');
    const state = id => document.getElementById(id).getAttribute('aria-pressed');
    return {
      add: state('op-add'),
      subtract: state('op-subtract'),
      multiply: state('op-multiply'),
      divide: state('op-divide'),
    };
  });
  assert.deepEqual(got, { add: 'false', subtract: 'false', multiply: 'false', divide: 'false' });
  assert.deepEqual(page.errors, []);
});
