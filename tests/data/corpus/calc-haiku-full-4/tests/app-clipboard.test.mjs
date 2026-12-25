import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

const HTML = `<!doctype html>
<html>
<head><meta charset="utf-8"><title>clipboard</title></head>
<body>
<p id="result">1234567</p>
<p id="copy-status"></p>
<script type="module">
import { copyResult } from '/src/app-clipboard.js';
window.copyResult = copyResult;
window.__ready = true;
</script>
</body>
</html>`;

const STATUS_EMPTY = "document.getElementById('copy-status').textContent === ''";

// Opens a fresh page for one case and registers its close immediately.
async function openClipboardPage(t) {
  const page = await openPage({ html: HTML });
  t.after(() => page.close());
  await page.waitFor('window.__ready === true', { timeout: 5000 });
  return page;
}

// Installs a clipboard stub in the page: 'resolve', 'reject' or 'none' (navigator.clipboard undefined).
async function stubClipboard(page, mode) {
  await page.eval((mode) => {
    window.__writes = [];
    const clipboard = mode === 'none'
      ? undefined
      : {
          writeText(text) {
            window.__writes.push(text);
            return mode === 'reject'
              ? Promise.reject(new Error('clipboard denied'))
              : Promise.resolve();
          },
        };
    Object.defineProperty(navigator, 'clipboard', { value: clipboard, configurable: true });
  }, mode);
}

// Calls copyResult with the page's own #result and #copy-status; returns its resolved value.
async function copyFrom(page, text) {
  return page.eval((text) => {
    window.__callAt = Date.now();
    return window.copyResult(
      text,
      document.getElementById('result'),
      document.getElementById('copy-status'),
    );
  }, text);
}

// Records, in the page, the time the status first becomes empty after this point.
async function installEmptyWatch(page) {
  await page.eval(() => {
    window.__emptiedAt = null;
    const status = document.getElementById('copy-status');
    new MutationObserver(() => {
      if (status.textContent === '' && window.__emptiedAt === null) {
        window.__emptiedAt = Date.now();
      }
    }).observe(status, { childList: true, characterData: true, subtree: true });
  });
}

test('a resolved writeText copies, confirms and keeps the result line', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'resolve');

  const outcome = await copyFrom(page, '1234567');

  assert.equal(outcome, 'copied');
  assert.equal(
    await page.eval(() => document.getElementById('copy-status').textContent),
    'Copied',
  );
  assert.equal(
    await page.eval(() => document.getElementById('result').textContent),
    '1234567',
  );
  assert.deepEqual(await page.eval(() => window.__writes), ['1234567']);
  assert.deepEqual(page.errors, []);
});

test('a rejected writeText falls back to selecting the result and shows no confirmation', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'reject');

  const outcome = await copyFrom(page, '1234567');

  assert.equal(outcome, 'selected');
  assert.equal(
    await page.eval(() => window.getSelection().toString()),
    '1234567',
  );
  assert.equal(
    await page.eval(() => document.getElementById('copy-status').textContent),
    '',
  );
  assert.deepEqual(page.errors, []);
});

test('a missing navigator.clipboard selects the result without throwing', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'none');

  const outcome = await copyFrom(page, '1234567');

  assert.equal(outcome, 'selected');
  assert.equal(
    await page.eval(() => window.getSelection().toString()),
    '1234567',
  );
  assert.deepEqual(page.errors, []);
});

test('an empty text is not written and shows no confirmation', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'resolve');

  const outcome = await copyFrom(page, '');

  assert.equal(outcome, 'selected');
  assert.deepEqual(await page.eval(() => window.__writes), []);
  assert.equal(
    await page.eval(() => document.getElementById('copy-status').textContent),
    '',
  );
  assert.deepEqual(page.errors, []);
});

test('the confirmation clears itself about 1500 ms after a successful copy', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'resolve');
  await installEmptyWatch(page);

  assert.equal(await copyFrom(page, '1234567'), 'copied');
  await page.waitFor(STATUS_EMPTY, { timeout: 4000 });

  const elapsed = await page.eval(() => window.__emptiedAt - window.__callAt);
  assert.ok(elapsed >= 1495, `confirmation cleared after ${elapsed} ms, expected about 1500`);
  assert.ok(elapsed < 2000, `confirmation cleared after ${elapsed} ms, expected about 1500`);
  assert.deepEqual(page.errors, []);
});

test('another status value set before the timer is left in place', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'resolve');

  assert.equal(await copyFrom(page, '1234567'), 'copied');
  await page.eval(() => {
    document.getElementById('copy-status').textContent = 'Other';
    // Fires 1600 ms after the copy, so the copy's own 1500 ms timer has already run by then.
    window.__probeDone = false;
    setTimeout(() => { window.__probeDone = true; }, 1600);
  });
  await page.waitFor('window.__probeDone === true', { timeout: 4000 });

  assert.equal(
    await page.eval(() => document.getElementById('copy-status').textContent),
    'Other',
  );
  assert.deepEqual(page.errors, []);
});

test('a second copy replaces a pending confirmation and keeps it for a full 1500 ms', async (t) => {
  const page = await openClipboardPage(t);
  await stubClipboard(page, 'resolve');
  await installEmptyWatch(page);

  const outcomes = await page.eval(async (text) => {
    const status = document.getElementById('copy-status');
    const result = document.getElementById('result');
    const first = await window.copyResult(text, result, status);
    await new Promise((resolve) => setTimeout(resolve, 1400));
    window.__secondAt = Date.now();
    const second = await window.copyResult(text, result, status);
    window.__probeDone = false;
    // 1450 ms after the second copy: past the first copy's 1500 ms timer, which would fall 100 ms
    // after the second copy, and still before the second copy's own timer ends.
    setTimeout(() => {
      window.__probeStatus = status.textContent;
      window.__probeDone = true;
    }, 1450);
    return { first, second };
  }, '42');

  assert.equal(outcomes.first, 'copied');
  assert.equal(outcomes.second, 'copied');

  await page.waitFor('window.__probeDone === true', { timeout: 4000 });
  assert.equal(await page.eval(() => window.__probeStatus), 'Copied');

  await page.waitFor(STATUS_EMPTY, { timeout: 4000 });
  const elapsed = await page.eval(() => window.__emptiedAt - window.__secondAt);
  assert.ok(
    elapsed >= 1495,
    `confirmation cleared ${elapsed} ms after the second copy, expected at least 1500`,
  );
  assert.deepEqual(page.errors, []);
});
