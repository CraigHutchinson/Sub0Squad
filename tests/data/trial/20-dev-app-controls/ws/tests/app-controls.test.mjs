import { test } from 'node:test';
import assert from 'node:assert/strict';
import { withPage } from './helpers/browser.mjs';

const DIVIDE = '\u00F7';
const TIMES = '\u00D7';

const PAGE = `<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>calculator</title></head>
<body>
<label>First number <input id="first" type="text" inputmode="decimal" autocomplete="off"></label>
<label>Second number <input id="second" type="text" inputmode="decimal" autocomplete="off"></label>
<p id="second-hint" hidden></p>
<div>
<button type="button" data-op="add">+</button>
<button type="button" data-op="subtract">\u2212</button>
<button type="button" data-op="multiply">\u00D7</button>
<button type="button" data-op="divide">\u00F7</button>
</div>
<p id="prompt">Enter two numbers, then choose an operation.</p>
<p id="result" aria-live="polite"></p>
<script type="module">
import { start } from '/src/app-controls.js';
window.calcStart = start;
</script>
</body>
</html>`;

// Waits until the module has been evaluated (and so has run start(document)).
async function ready(page) {
  await page.waitFor(() => typeof window.calcStart === 'function');
}

// Runs one browser test on a fresh page, then checks the page raised no errors.
function calcTest(name, fn) {
  test(name, () =>
    withPage({ html: PAGE }, async (page) => {
      await ready(page);
      await fn(page);
      assert.deepEqual(page.errors, []);
    }),
  );
}

const type = (page, id, text) => page.fill(`#${id}`, text);
const pick = (page, op) => page.click(`[data-op="${op}"]`);

function snapshot(page) {
  return page.eval(() => {
    const $ = (id) => document.getElementById(id);
    const pressed = {};
    for (const b of document.querySelectorAll('[data-op]')) {
      pressed[b.dataset.op] = b.getAttribute('aria-pressed');
    }
    return {
      result: $('result').textContent,
      stale: $('result').classList.contains('stale'),
      promptHidden: $('prompt').hidden,
      hintHidden: $('second-hint').hidden,
      hintText: $('second-hint').textContent,
      firstInvalid: $('first').getAttribute('aria-invalid'),
      secondInvalid: $('second').getAttribute('aria-invalid'),
      secondDescribedBy: $('second').getAttribute('aria-describedby'),
      pressed,
      focused: document.activeElement ? document.activeElement.id : null,
      url: location.href,
    };
  });
}

calcTest('on load: first field focused, prompt visible, result empty, hint hidden, operators unpressed', async (page) => {
  const s = await snapshot(page);
  assert.equal(s.focused, 'first');
  assert.equal(s.promptHidden, false);
  assert.equal(s.result, '');
  assert.equal(s.hintHidden, true);
  assert.deepEqual(s.pressed, { add: 'false', subtract: 'false', multiply: 'false', divide: 'false' });
  assert.equal(s.firstInvalid, null);
  assert.equal(s.secondInvalid, null);
  assert.equal(s.secondDescribedBy, null);
});

calcTest('divide of 6 by 4 writes the result line, presses divide and hides the prompt', async (page) => {
  await type(page, 'first', '6');
  await type(page, 'second', '4');
  await pick(page, 'divide');
  const s = await snapshot(page);
  assert.equal(s.result, `6 ${DIVIDE} 4 = 1.5`);
  assert.equal(s.stale, false);
  assert.equal(s.pressed.divide, 'true');
  assert.equal(s.promptHidden, true);
  assert.equal(s.firstInvalid, null);
  assert.equal(s.secondInvalid, null);
});

calcTest('divide by zero writes the message and marks the second field with its hint', async (page) => {
  await type(page, 'first', '6');
  await type(page, 'second', '0');
  await pick(page, 'divide');
  const s = await snapshot(page);
  assert.equal(s.result, 'cannot divide by zero');
  assert.equal(s.secondInvalid, 'true');
  assert.equal(s.firstInvalid, null);
  assert.equal(s.hintText, 'divisor is zero');
  assert.equal(s.hintHidden, false);
  assert.equal(s.secondDescribedBy, 'second-hint');
});

calcTest('typing a new second value clears the hint and marks the result stale', async (page) => {
  await type(page, 'first', '6');
  await type(page, 'second', '0');
  await pick(page, 'divide');
  await type(page, 'second', '2');
  const s = await snapshot(page);
  assert.equal(s.hintHidden, true);
  assert.equal(s.secondInvalid, null);
  assert.equal(s.secondDescribedBy, null);
  assert.equal(s.result, 'cannot divide by zero');
  assert.equal(s.stale, true);
  assert.equal(s.pressed.divide, 'false');
});

calcTest('pressing divide after fixing the divisor shows the new result without stale', async (page) => {
  await type(page, 'first', '6');
  await type(page, 'second', '0');
  await pick(page, 'divide');
  await type(page, 'second', '2');
  await pick(page, 'divide');
  const s = await snapshot(page);
  assert.equal(s.result, `6 ${DIVIDE} 2 = 3`);
  assert.equal(s.stale, false);
  assert.equal(s.pressed.divide, 'true');
  assert.equal(s.secondInvalid, null);
});

calcTest('two empty fields with minus name both fields as invalid', async (page) => {
  await pick(page, 'subtract');
  const s = await snapshot(page);
  assert.equal(s.result, 'enter a number in both fields');
  assert.equal(s.firstInvalid, 'true');
  assert.equal(s.secondInvalid, 'true');
  assert.equal(s.pressed.subtract, 'true');
});

calcTest('blank first field with divide names only the first field and shows no hint', async (page) => {
  await type(page, 'second', '0');
  await pick(page, 'divide');
  const s = await snapshot(page);
  assert.equal(s.result, 'enter a number in the first field');
  assert.equal(s.firstInvalid, 'true');
  assert.equal(s.hintHidden, true);
  assert.equal(s.secondInvalid, null);
});

calcTest('typing a valid number into the invalid first field clears its invalid mark', async (page) => {
  await type(page, 'second', '0');
  await pick(page, 'divide');
  await type(page, 'first', '6');
  const s = await snapshot(page);
  assert.equal(s.firstInvalid, null);
  assert.equal(s.stale, true);
  assert.equal(s.result, 'enter a number in the first field');
});

calcTest('Enter in the second field repeats the last operator on the new values', async (page) => {
  await type(page, 'first', '3');
  await type(page, 'second', '4');
  await pick(page, 'multiply');
  const before = await snapshot(page);
  assert.equal(before.result, `3 ${TIMES} 4 = 12`);
  await type(page, 'second', '5');
  await page.press('Enter');
  const s = await snapshot(page);
  assert.equal(s.result, `3 ${TIMES} 5 = 15`);
  assert.equal(s.pressed.multiply, 'true');
  assert.equal(s.stale, false);
});

calcTest('Enter before any operator press does nothing: no result, prompt kept, no navigation', async (page) => {
  const before = await snapshot(page);
  await page.press('Enter');
  await page.click('#second');
  await page.press('Enter');
  const s = await snapshot(page);
  assert.equal(s.result, '');
  assert.equal(s.promptHidden, false);
  assert.equal(s.url, before.url);
  assert.deepEqual(s.pressed, { add: 'false', subtract: 'false', multiply: 'false', divide: 'false' });
});

calcTest('typing before any operator press adds no stale mark and presses nothing', async (page) => {
  await type(page, 'second', '5');
  const s = await snapshot(page);
  assert.equal(s.stale, false);
  assert.equal(s.result, '');
  assert.deepEqual(s.pressed, { add: 'false', subtract: 'false', multiply: 'false', divide: 'false' });
});

calcTest('typing an invalid number does not set aria-invalid on either field', async (page) => {
  await type(page, 'first', 'abc');
  await type(page, 'second', '1x');
  const s = await snapshot(page);
  assert.equal(s.firstInvalid, null);
  assert.equal(s.secondInvalid, null);
});

calcTest('focusing the second field calls select() exactly once', async (page) => {
  await page.eval(() => {
    const el = document.getElementById('second');
    window.selectCalls = 0;
    const original = el.select.bind(el);
    el.select = () => {
      window.selectCalls += 1;
      original();
    };
  });
  await page.click('#second');
  const calls = await page.eval(() => window.selectCalls);
  assert.equal(calls, 1);
});

calcTest('calling start a second time leaves one result after one plus press', async (page) => {
  await type(page, 'first', '1');
  await type(page, 'second', '2');
  await page.eval(() => {
    window.calcStart(document);
    const el = document.getElementById('result');
    const desc = Object.getOwnPropertyDescriptor(Node.prototype, 'textContent');
    window.resultWrites = 0;
    Object.defineProperty(el, 'textContent', {
      configurable: true,
      get() {
        return desc.get.call(this);
      },
      set(v) {
        window.resultWrites += 1;
        desc.set.call(this, v);
      },
    });
  });
  await pick(page, 'add');
  const s = await snapshot(page);
  const writes = await page.eval(() => window.resultWrites);
  assert.equal(s.result, '1 + 2 = 3');
  assert.equal(writes, 1);
});
