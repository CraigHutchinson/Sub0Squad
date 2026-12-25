import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

const SUCCESS = {
  op: 'multiply',
  left: '12',
  right: '4',
  outcome: { ok: true, value: 48, unrounded: 48, display: '48', rounded: false },
  at: 1,
};
const FAILURE = {
  op: 'divide',
  left: '5',
  right: '0',
  outcome: { ok: false, reason: 'divide-by-zero' },
  at: 2,
};
const THOUSANDS = {
  op: 'add',
  left: '1000',
  right: '2',
  outcome: { ok: true, value: 1002, unrounded: 1002, display: '1,002', rounded: false },
  at: 3,
};
const MARKUP = {
  op: 'subtract',
  left: '<b>x</b>',
  right: '1',
  outcome: { ok: false, reason: 'malformed' },
  at: 4,
};

const PAGE = `<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>tape view</title></head>
<body>
<div id="tape"></div>
<script type="module">
import { renderTape } from '/src/app-tapeview.js';
window.renderTape = renderTape;
window.tapeReady = true;
</script>
</body>
</html>`;

async function openTape(t) {
  const page = await openPage({ html: PAGE });
  t.after(() => page.close());
  await page.waitFor('window.tapeReady === true');
  return page;
}

test('draws one text-only button per entry with its expression text', async (t) => {
  const page = await openTape(t);
  const rows = await page.eval((tape) => {
    const container = document.getElementById('tape');
    window.renderTape(container, tape, () => {});
    return [...container.children].map((el) => ({
      tag: el.tagName,
      type: el.getAttribute('type'),
      text: el.textContent,
      childCount: el.children.length,
    }));
  }, [SUCCESS, FAILURE]);
  assert.equal(rows.length, 2);
  assert.deepEqual(rows.map((r) => r.tag), ['BUTTON', 'BUTTON']);
  assert.deepEqual(rows.map((r) => r.type), ['button', 'button']);
  assert.deepEqual(rows.map((r) => r.childCount), [0, 0]);
  assert.deepEqual(rows.map((r) => r.text), [
    '12 \u00D7 4 = 48',
    '5 \u00F7 0 = cannot divide by zero',
  ]);
  assert.deepEqual(page.errors, []);
});

test('a success button shows the computed display value', async (t) => {
  const page = await openTape(t);
  const texts = await page.eval((tape) => {
    const container = document.getElementById('tape');
    window.renderTape(container, tape, () => {});
    return [...container.children].map((el) => el.textContent);
  }, [SUCCESS]);
  assert.equal(texts.length, 1);
  assert.ok(texts[0].includes('48'), `expected '48' in ${JSON.stringify(texts[0])}`);
  assert.deepEqual(page.errors, []);
});

test('keeps the order given and shows grouped display text', async (t) => {
  const page = await openTape(t);
  const texts = await page.eval((tape) => {
    const container = document.getElementById('tape');
    window.renderTape(container, tape, () => {});
    return [...container.children].map((el) => el.textContent);
  }, [THOUSANDS, SUCCESS]);
  assert.equal(texts.length, 2);
  assert.deepEqual(texts, ['1000 + 2 = 1,002', '12 \u00D7 4 = 48']);
  assert.deepEqual(page.errors, []);
});

test('clicking a failed entry calls onPick once with that entry and shows nothing new', async (t) => {
  const page = await openTape(t);
  const count = await page.eval((tape) => {
    const container = document.getElementById('tape');
    window.tapeEntries = tape;
    window.picks = [];
    window.renderTape(container, tape, (entry) => window.picks.push(entry));
    window.snapshotHtml = document.body.innerHTML;
    return container.children.length;
  }, [SUCCESS, FAILURE]);
  assert.equal(count, 2);

  const selector = '#tape button:nth-child(2)';
  assert.notEqual(await page.box(selector), null, 'the failed entry button should be on screen');
  await page.click(selector);
  await page.waitFor('window.picks.length > 0', { timeout: 3000 });

  const result = await page.eval(() => ({
    calls: window.picks.length,
    sameEntry: window.picks[0] === window.tapeEntries[1],
    pageUnchanged: document.body.innerHTML === window.snapshotHtml,
  }));
  assert.equal(result.calls, 1);
  assert.equal(result.sameEntry, true);
  assert.equal(result.pageUnchanged, true);
  assert.deepEqual(page.errors, []);
});

test('an empty tape leaves the container with no children', async (t) => {
  const page = await openTape(t);
  const childCount = await page.eval(() => {
    const container = document.getElementById('tape');
    const old = document.createElement('button');
    old.textContent = 'old';
    container.appendChild(old);
    window.renderTape(container, [], () => {});
    return container.children.length;
  });
  assert.equal(childCount, 0);
  assert.deepEqual(page.errors, []);
});

test('markup in an operand is shown as text, not as an element', async (t) => {
  const page = await openTape(t);
  const out = await page.eval((tape) => {
    const container = document.getElementById('tape');
    window.renderTape(container, tape, () => {});
    const button = container.querySelector('button');
    return {
      bold: container.querySelectorAll('b').length,
      buttons: container.querySelectorAll('button').length,
      text: button ? button.textContent : null,
    };
  }, [MARKUP]);
  assert.equal(out.bold, 0);
  assert.equal(out.buttons, 1);
  assert.equal(out.text, '<b>x</b> \u2212 1 = not a valid number');
  assert.deepEqual(page.errors, []);
});
