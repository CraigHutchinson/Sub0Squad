import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';
import { createDom } from './helpers/dom-stub.mjs';
import { showResult, showDetails, clearResult } from '../src/app-display.js';
import { messageFor, operationInfo } from '../src/app-messages.js';

const LONG_DISPLAY = '1234567890123456789012345678901234567890';
const OK_48 = Object.freeze({ ok: true, value: 48, unrounded: 48, display: '48', rounded: false });
const OK_ROUNDED = Object.freeze({ ok: true, value: 0.3, unrounded: 0.30000000000000004, display: '0.3', rounded: true });

// Builds a fresh fake page with every element the module writes to, and
// installs it as the global document and window the module reads.
function setup() {
  const { document, add, window } = createDom();
  globalThis.document = document;
  globalThis.window = window;
  const els = {
    result: add('span', { id: 'result', textContent: 'old result' }),
    expression: add('span', { id: 'expression', textContent: 'old expression' }),
    'result-alert': add('div', { id: 'result-alert', textContent: 'stale alert' }),
    'result-status': add('div', { id: 'result-status', textContent: 'stale sentence' }),
    'details-operands': add('dd', { id: 'details-operands' }),
    'details-operation': add('dd', { id: 'details-operation' }),
    'details-unrounded': add('dd', { id: 'details-unrounded' }),
    'details-rounded': add('dd', { id: 'details-rounded' }),
    'copy-status': add('div', { id: 'copy-status', textContent: 'Copied' }),
  };
  els['details-rounded'].hidden = true;
  document.title = 'Calculator';
  return { document, els };
}

function isHidden(el) {
  return el.hidden === true || (el.style !== undefined && el.style.display === 'none');
}

test('a success for 12 times 4 sets the result line, expression, polite line and title', () => {
  const { document, els } = setup();
  showResult(OK_48, '12 × 4 = 48', '12 multiplied by 4 equals 48');
  assert.equal(els.result.textContent, '48');
  assert.equal(els.expression.textContent, '12 × 4 = 48');
  assert.equal(els['result-status'].textContent, '12 multiplied by 4 equals 48');
  assert.equal(els['result-alert'].textContent, '');
  assert.equal(document.title, '48 · Calculator');
  assert.equal(els['copy-status'].textContent, 'Copied');
});

test('a null expression is written as empty text', () => {
  const { els } = setup();
  showResult(OK_48, null, '12 multiplied by 4 equals 48');
  assert.equal(els.result.textContent, '48');
  assert.equal(els.expression.textContent, '');
});

test('divide-by-zero sets the alert region, leaves the polite region empty and reverts the title', () => {
  const { document, els } = setup();
  document.title = '48 · Calculator';
  showResult({ ok: false, reason: 'divide-by-zero' }, '5 ÷ 0', '');
  assert.equal(els.result.textContent, 'cannot divide by zero');
  assert.equal(els.expression.textContent, '5 ÷ 0');
  assert.equal(els['result-alert'].textContent, 'cannot divide by zero');
  assert.equal(els['result-alert'].textContent, messageFor('divide-by-zero'));
  assert.equal(els['result-status'].textContent, '');
  assert.equal(document.title, 'Calculator');
});

test('details after 0.1 plus 0.2 show the unrounded text and un-hide the rounded note', () => {
  const { els } = setup();
  showDetails(OK_ROUNDED, '0.1', 'add', '0.2');
  assert.equal(els['details-operands'].textContent, '0.1, 0.2');
  assert.equal(els['details-operation'].textContent, operationInfo('add').word);
  assert.equal(els['details-unrounded'].textContent, '0.30000000000000004');
  assert.equal(isHidden(els['details-rounded']), false);
  assert.equal(els['details-rounded'].textContent, 'rounded to 12 significant digits');
});

test('details for an exact result keep the rounded note hidden', () => {
  const { els } = setup();
  els['details-rounded'].hidden = false;
  showDetails(OK_48, '12', 'multiply', '4');
  assert.equal(els['details-operands'].textContent, '12, 4');
  assert.equal(els['details-operation'].textContent, operationInfo('multiply').word);
  assert.equal(isHidden(els['details-rounded']), true);
});

test('clearResult empties the result line, expression, alert, polite region and details, and reverts the title', () => {
  const { document, els } = setup();
  showResult(OK_48, '12 × 4 = 48', '12 multiplied by 4 equals 48');
  showDetails(OK_ROUNDED, '0.1', 'add', '0.2');
  assert.equal(document.title, '48 · Calculator');
  clearResult();
  assert.equal(els.result.textContent, '');
  assert.equal(els.expression.textContent, '');
  assert.equal(els['result-alert'].textContent, '');
  assert.equal(els['result-status'].textContent, '');
  assert.equal(els['details-operands'].textContent, '');
  assert.equal(els['details-operation'].textContent, '');
  assert.equal(els['details-unrounded'].textContent, '');
  assert.equal(els['details-rounded'].textContent, '');
  assert.equal(document.title, 'Calculator');
});

const PAGE = `<!doctype html>
<html>
<head>
<meta charset="utf-8">
<title>Calculator</title>
<style>
  body { margin: 0; font: 16px/20px monospace; }
  #result-box { width: 300px; height: 80px; overflow: hidden; }
  #result { display: block; width: 100%; line-height: 20px; overflow-wrap: anywhere; }
</style>
</head>
<body>
<div id="result-box"><span id="result"></span></div>
<span id="expression"></span>
<div id="result-alert" role="alert"></div>
<div id="result-status" aria-live="polite"></div>
<div id="copy-status" aria-live="polite"></div>
<script type="module">
  import { showResult, showDetails, clearResult } from '/src/app-display.js';
  window.app = { showResult, showDetails, clearResult };
</script>
</body>
</html>`;

test('in a headless page a 40-digit result wraps inside the result box and keeps the page height of 48', async (t) => {
  const page = await openPage({ html: PAGE });
  t.after(() => page.close());
  await page.waitFor('!!(window.app)');
  await page.eval((o, e, s) => window.app.showResult(o, e, s), OK_48, '12 × 4 = 48', '12 multiplied by 4 equals 48');
  const short = await page.eval(() => document.documentElement.scrollHeight);
  const longOutcome = { ok: true, value: Number(LONG_DISPLAY), unrounded: Number(LONG_DISPLAY), display: LONG_DISPLAY, rounded: false };
  await page.eval((o) => window.app.showResult(o, '', ''), longOutcome);
  const long = await page.eval(() => {
    const el = document.getElementById('result');
    const box = document.getElementById('result-box');
    const r = el.getBoundingClientRect();
    const b = box.getBoundingClientRect();
    return {
      text: el.textContent,
      pageHeight: document.documentElement.scrollHeight,
      lineHeight: parseFloat(getComputedStyle(el).lineHeight),
      resultHeight: r.height,
      resultRight: r.right,
      resultBottom: r.bottom,
      boxRight: b.right,
      boxBottom: b.bottom,
    };
  });
  assert.equal(long.text, LONG_DISPLAY);
  assert.equal(long.pageHeight, short);
  assert.ok(long.resultHeight >= 2 * long.lineHeight - 0.5, 'the result wraps onto more than one line');
  assert.ok(long.resultRight <= long.boxRight + 0.5, 'the result stays within the box width');
  assert.ok(long.resultBottom <= long.boxBottom + 0.5, 'the result stays within the box height');
  assert.deepEqual(page.errors, []);
});

// intent: guard: the page itself declares these attributes on its own elements; the stub does not touch them, so this pins the markup the module relies on.
test('in a headless page the live regions carry their roles and politeness', async (t) => {
  const page = await openPage({ html: PAGE });
  t.after(() => page.close());
  await page.waitFor('!!(window.app)');
  const attrs = await page.eval(() => ({
    alertRole: document.getElementById('result-alert').getAttribute('role'),
    statusLive: document.getElementById('result-status').getAttribute('aria-live'),
    copyLive: document.getElementById('copy-status').getAttribute('aria-live'),
  }));
  assert.equal(attrs.alertRole, 'alert');
  assert.equal(attrs.statusLive, 'polite');
  assert.equal(attrs.copyLive, 'polite');
  assert.deepEqual(page.errors, []);
});
