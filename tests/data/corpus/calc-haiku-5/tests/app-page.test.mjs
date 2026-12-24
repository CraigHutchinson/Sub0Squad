import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { openPage } from './helpers/browser.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const indexPath = path.join(root, 'index.html');
const fileUrl = pathToFileURL(indexPath).href;

// Turns one source file into its part of the inline script, per the contract.
function toScriptPart(source) {
  const kept = [];
  let inList = false;
  for (const line of source.split('\n')) {
    if (line.startsWith('import')) continue;
    if (inList) {
      if (line.includes('}')) inList = false;
      continue;
    }
    if (line.startsWith('export {')) {
      if (!line.includes('}')) inList = true;
      continue;
    }
    kept.push(line.replace(/^export\s+/, ''));
  }
  return kept.join('\n').trimEnd();
}

async function expectedScript() {
  const parts = [];
  for (const file of ['src/app-arith.js', 'src/app-operand.js', 'src/app-wiring.js']) {
    parts.push(toScriptPart(await readFile(path.join(root, file), 'utf8')));
  }
  parts.push('start(document)');
  return parts.join('\n') + '\n';
}

// Opens index.html from its file address. The error listeners are attached
// before the page is reloaded, so errors raised while it loads are collected.
async function openCalculator(t) {
  const page = await openPage({ url: fileUrl });
  t.after(() => page.close());
  const log = { pageErrors: [], consoleErrors: [] };
  await page.send('Runtime.enable');
  page.on('Runtime.exceptionThrown', (params) => {
    const details = params.exceptionDetails || {};
    log.pageErrors.push(details.exception?.description ?? details.text ?? 'exception');
  });
  page.on('Runtime.consoleAPICalled', (params) => {
    if (params.type === 'error') {
      log.consoleErrors.push(params.args.map((a) => a.value ?? a.description ?? '').join(' '));
    }
  });
  await page.reload();
  await page.waitFor(`document.getElementById('result') !== null`);
  return { page, log };
}

function assertNoErrors(page, log) {
  assert.deepEqual(page.errors, []);
  assert.deepEqual(log.pageErrors, []);
  assert.deepEqual(log.consoleErrors, []);
}

// Every recorded request must be a file: request, and the page itself must be among them.
function assertOnlyFileRequests(urls, pageUrl) {
  assert.ok(urls.length > 0, 'no requests were recorded');
  assert.ok(urls.includes(pageUrl), 'the page itself was not requested');
  for (const url of urls) {
    assert.ok(url.startsWith('file:'), `non-file request: ${url}`);
  }
}

async function readResult(page) {
  return page.eval(() => document.getElementById('result').textContent);
}

async function expectResult(page, text) {
  await page.waitFor(`document.getElementById('result').textContent === ${JSON.stringify(text)}`);
}

async function pressOp(page, op) {
  await page.click(`button[data-op="${op}"]`);
}

test('opens from a file address and makes only file requests', async (t) => {
  const page = await openPage({ url: fileUrl });
  t.after(() => page.close());
  await page.send('Network.enable');
  const urls = [];
  page.on('Network.requestWillBeSent', (params) => urls.push(params.request.url));
  await page.reload();
  await page.waitFor(`document.getElementById('result') !== null`);
  assertOnlyFileRequests(urls, fileUrl);
});

test('document has no script src and no import or export keyword', async (t) => {
  // intent: guard: the provided index.html already has no script src, import, export or external link; this keeps it that way.
  const page = await openPage({ url: fileUrl });
  t.after(() => page.close());
  const html = await readFile(indexPath, 'utf8');
  assert.ok(!/<script\b[^>]*\bsrc\s*=/i.test(html), 'script element has src');
  assert.ok(!/\b(import|export)\b/.test(html), 'import or export keyword in document');
  assert.ok(!/https?:\/\//i.test(html), 'external link in document');
  const srcCount = await page.eval(() => document.querySelectorAll('script[src]').length);
  assert.equal(srcCount, 0);
});

test('head has utf-8 charset, title Calculator and one style element', async (t) => {
  const { page, log } = await openCalculator(t);
  const head = await page.eval(() => ({
    charset: document.characterSet,
    metaCharset: document.querySelector('meta[charset]')?.getAttribute('charset')?.toLowerCase() ?? null,
    title: document.title,
    styles: document.querySelectorAll('style').length,
  }));
  assert.equal(head.charset, 'UTF-8');
  assert.equal(head.metaCharset, 'utf-8');
  assert.equal(head.title, 'Calculator');
  assert.equal(head.styles, 1);
  assertNoErrors(page, log);
});

test('body elements appear in the required order', async (t) => {
  const { page, log } = await openCalculator(t);
  const tags = await page.eval(() => [...document.querySelectorAll('body *')].map((e) => e.tagName));
  assert.deepEqual(tags, [
    'LABEL', 'INPUT', 'LABEL', 'INPUT',
    'DIV', 'BUTTON', 'BUTTON', 'BUTTON', 'BUTTON',
    'P', 'SCRIPT',
  ]);
  const labels = await page.eval(() =>
    [...document.querySelectorAll('label')].map((l) => [l.getAttribute('for'), l.textContent]),
  );
  assert.deepEqual(labels, [['a', 'first number'], ['b', 'second number']]);
  assertNoErrors(page, log);
});

test('ids a, b and result exist and result is polite live', async (t) => {
  const { page, log } = await openCalculator(t);
  const ids = await page.eval(() => ({
    a: document.getElementById('a') !== null,
    b: document.getElementById('b') !== null,
    result: document.getElementById('result') !== null,
    live: document.getElementById('result')?.getAttribute('aria-live') ?? null,
  }));
  assert.deepEqual(ids, { a: true, b: true, result: true, live: 'polite' });
  assertNoErrors(page, log);
});

test('inputs a and b have the required attributes and empty values', async (t) => {
  const { page, log } = await openCalculator(t);
  const inputs = await page.eval(() =>
    ['a', 'b'].map((id) => {
      const el = document.getElementById(id);
      return {
        tag: el.tagName,
        type: el.getAttribute('type'),
        inputmode: el.getAttribute('inputmode'),
        autocomplete: el.getAttribute('autocomplete'),
        value: el.value,
      };
    }),
  );
  const expected = { tag: 'INPUT', type: 'text', inputmode: 'decimal', autocomplete: 'off', value: '' };
  assert.deepEqual(inputs, [expected, expected]);
  assertNoErrors(page, log);
});

test('four buttons appear in order with data-op and labels', async (t) => {
  const { page, log } = await openCalculator(t);
  const buttons = await page.eval(() =>
    [...document.querySelectorAll('button')].map((b) => ({
      type: b.getAttribute('type'),
      op: b.getAttribute('data-op'),
      text: b.textContent,
    })),
  );
  assert.deepEqual(buttons, [
    { type: 'button', op: 'add', text: 'plus' },
    { type: 'button', op: 'subtract', text: 'minus' },
    { type: 'button', op: 'multiply', text: 'times' },
    { type: 'button', op: 'divide', text: 'divide' },
  ]);
  assertNoErrors(page, log);
});

test('page load shows empty values, empty result and four enabled buttons', async (t) => {
  const { page, log } = await openCalculator(t);
  const state = await page.eval(() => ({
    a: document.getElementById('a').value,
    b: document.getElementById('b').value,
    result: document.getElementById('result').textContent,
    enabled: [...document.querySelectorAll('button')].map((b) => !b.disabled),
  }));
  assert.deepEqual(state, { a: '', b: '', result: '', enabled: [true, true, true, true] });
  assertNoErrors(page, log);
});

test('script is exactly one classic inline script, last in body', async (t) => {
  const { page, log } = await openCalculator(t);
  const script = await page.eval(() => {
    const scripts = document.querySelectorAll('script');
    return {
      count: scripts.length,
      hasSrc: scripts[0] ? scripts[0].hasAttribute('src') : null,
      type: scripts[0] ? scripts[0].getAttribute('type') : null,
      isLastInBody: scripts[0] ? document.body.lastElementChild === scripts[0] : false,
    };
  });
  assert.equal(script.count, 1);
  assert.equal(script.hasSrc, false);
  assert.ok(script.type === null || script.type === '' || script.type === 'text/javascript');
  assert.equal(script.isLastInBody, true);
  assertNoErrors(page, log);
});

test('script text equals the joined source of the three modules', async (t) => {
  const { page, log } = await openCalculator(t);
  const actual = await page.eval(() => document.querySelector('script').textContent);
  const expected = await expectedScript();
  assert.equal(actual, expected);
  assert.ok(actual.endsWith('\nstart(document)\n'));
  assertNoErrors(page, log);
});

test('script has no import or export keyword and no URL', async (t) => {
  const { page, log } = await openCalculator(t);
  const text = await page.eval(() => document.querySelector('script').textContent);
  assert.ok(!/\b(import|export)\b/.test(text), 'import or export keyword in script');
  assert.ok(!/https?:\/\//i.test(text), 'URL in script');
  assertNoErrors(page, log);
});

test('typing in a and b before any operation renders nothing', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '5');
  await page.fill('#b', '2');
  assert.equal(await readResult(page), '');
  assertNoErrors(page, log);
});

test('a 5 and b 0 then divide shows cannot divide by zero', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '5');
  await page.fill('#b', '0');
  await pressOp(page, 'divide');
  await expectResult(page, 'cannot divide by zero');
  assert.equal(await readResult(page), 'cannot divide by zero');
  assertNoErrors(page, log);
});

test('a 6 and b 3 shows 9, 3, 18 and 2 for add, subtract, multiply and divide, never NaN', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '6');
  await page.fill('#b', '3');
  const cases = [
    ['add', '9'],
    ['subtract', '3'],
    ['multiply', '18'],
    ['divide', '2'],
  ];
  for (const [op, expected] of cases) {
    await pressOp(page, op);
    await expectResult(page, expected);
    const text = await readResult(page);
    assert.ok(!text.includes('NaN'), `NaN shown after ${op}`);
    assert.equal(text, expected);
    assertNoErrors(page, log);
  }
});

test('a abc and b 3 then add shows please enter a number', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', 'abc');
  await page.fill('#b', '3');
  await pressOp(page, 'add');
  await expectResult(page, 'please enter a number');
  assert.equal(await readResult(page), 'please enter a number');
  assertNoErrors(page, log);
});

test('a 1e3 and b 2 then add shows please enter a number', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '1e3');
  await page.fill('#b', '2');
  await pressOp(page, 'add');
  await expectResult(page, 'please enter a number');
  assert.equal(await readResult(page), 'please enter a number');
  assertNoErrors(page, log);
});

test('a 1 and b 3 then divide shows 0.3333333333', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '1');
  await page.fill('#b', '3');
  await pressOp(page, 'divide');
  await expectResult(page, '0.3333333333');
  assert.equal(await readResult(page), '0.3333333333');
  assertNoErrors(page, log);
});

test('a 5 and b 0 divide, then b 2 shows 2.5 without a click', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '5');
  await page.fill('#b', '0');
  await pressOp(page, 'divide');
  await expectResult(page, 'cannot divide by zero');
  await page.fill('#b', '2');
  await expectResult(page, '2.5');
  assert.equal(await readResult(page), '2.5');
  assertNoErrors(page, log);
});

test('a 999999999999999999999 and b 10 multiply shows result is too large', async (t) => {
  const { page, log } = await openCalculator(t);
  await page.fill('#a', '999999999999999999999');
  await page.fill('#b', '10');
  await pressOp(page, 'multiply');
  await expectResult(page, 'result is too large');
  assert.equal(await readResult(page), 'result is too large');
  assertNoErrors(page, log);
});
