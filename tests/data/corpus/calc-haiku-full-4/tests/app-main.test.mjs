import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';
import { messageFor } from '../src/app-messages.js';

const TITLE = 'Calculator';
const DOT = '\u00B7';
const TIMES = '\u00D7';
const DIVIDE = '\u00F7';
const OP_IDS = {
  add: 'op-add',
  subtract: 'op-subtract',
  multiply: 'op-multiply',
  divide: 'op-divide',
};

// Opens a page that closes when the test ends.
async function open(t, options) {
  const page = await openPage(options);
  t.after(() => page.close());
  return page;
}

// Clears saved state and the hash, then reloads so the page starts empty.
async function clearState(page) {
  await page.eval(() => {
    try {
      localStorage.clear();
    } catch (error) {
      // Storage may be blocked; nothing saved to clear.
    }
    try {
      history.replaceState(null, '', location.pathname + location.search);
    } catch (error) {
      // History may be unavailable; the hash cannot be cleared.
    }
  });
  await page.reload();
}

async function fresh(t, options) {
  const page = await open(t, options);
  await clearState(page);
  return page;
}

// Removes the hash, then reloads: the page restores from storage only.
async function reloadWithoutHash(page) {
  await page.eval(() => history.replaceState(null, '', location.pathname + location.search));
  await page.reload();
}

async function calc(page, a, b, op) {
  await page.fill('#a', a);
  await page.fill('#b', b);
  await page.click('#' + OP_IDS[op]);
}

const focusEl = (page, id) => page.eval((i) => document.getElementById(i).focus(), id);
const valueOf = (page, id) => page.eval((i) => document.getElementById(i).value, id);
const textOf = (page, id) => page.eval((i) => document.getElementById(i).textContent, id);
const hiddenOf = (page, id) => page.eval((i) => document.getElementById(i).hidden, id);
const title = (page) => page.eval(() => document.title);
const hashOf = (page) => page.eval(() => location.hash);
const entryCount = (page) => page.eval(() => document.querySelectorAll('#tape > button').length);
const entryTexts = (page) =>
  page.eval(() => [...document.querySelectorAll('#tape > button')].map((b) => b.textContent));
const pressed = (page, id) =>
  page.eval((i) => document.getElementById(i).getAttribute('aria-pressed') === 'true', id);
const pressedIds = (page) =>
  page.eval(() => [...document.querySelectorAll('[aria-pressed="true"]')].map((e) => e.id));
const activeId = (page) => page.eval(() => document.activeElement.id);

const waitText = (page, id, expected) =>
  page.waitFor((i, e) => document.getElementById(i).textContent === e, { args: [id, expected] });
const waitValue = (page, id, expected) =>
  page.waitFor((i, e) => document.getElementById(i).value === e, { args: [id, expected] });
const waitEntries = (page, n) =>
  page.waitFor((k) => document.querySelectorAll('#tape > button').length === k, { args: [n] });

// Installs a clipboard stub whose writeText records each call.
async function stubClipboard(page, mode) {
  await page.eval((m) => {
    window.__clipboardCalls = [];
    const writeText = (text) => {
      window.__clipboardCalls.push(text);
      return m === 'reject' ? Promise.reject(new Error('blocked')) : Promise.resolve();
    };
    Object.defineProperty(navigator, 'clipboard', { configurable: true, value: { writeText } });
  }, mode);
}
const clipboardCalls = (page) => page.eval(() => window.__clipboardCalls);

test('fresh load shows an empty calculator', async (t) => {
  const page = await fresh(t);
  assert.equal(await valueOf(page, 'a'), '');
  assert.equal(await valueOf(page, 'b'), '');
  assert.equal(await textOf(page, 'result'), '');
  assert.equal(await title(page), TITLE);
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(await pressedIds(page), []);
  assert.deepEqual(page.errors, []);
});

test('12 times 4 shows the result, title, status, entry and hash', async (t) => {
  const page = await fresh(t);
  const historyBefore = await page.eval(() => history.length);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  assert.equal(await textOf(page, 'expression'), `12 ${TIMES} 4 = 48`);
  assert.equal(await title(page), `48 ${DOT} ${TITLE}`);
  assert.equal(await textOf(page, 'result-status'), 'twelve multiplied by four equals forty-eight');
  assert.deepEqual(await entryTexts(page), [`12 ${TIMES} 4 = 48`]);
  assert.equal(await hashOf(page), '#a=12&b=4&op=multiply');
  assert.equal(await page.eval(() => history.length), historyBefore);
  assert.deepEqual(page.errors, []);
});

test('the 12 times 4 entry survives a reload without a hash', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await reloadWithoutHash(page);
  await waitEntries(page, 1);
  assert.deepEqual(await entryTexts(page), [`12 ${TIMES} 4 = 48`]);
  assert.deepEqual(page.errors, []);
});

test('Enter on op-multiply then in input b each add one entry', async (t) => {
  const page = await fresh(t);
  await page.fill('#a', '12');
  await page.fill('#b', '4');
  await focusEl(page, 'op-multiply');
  await page.press('Enter');
  await waitEntries(page, 1);
  await focusEl(page, 'b');
  await page.press('Enter');
  await waitEntries(page, 2);
  assert.deepEqual(page.errors, []);
});

test('importing the module again does not double the Enter action', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitEntries(page, 1);
  await page.eval(() => import('/src/app-main.js?again'));
  await focusEl(page, 'b');
  await page.press('Enter');
  await waitEntries(page, 2);
  assert.equal(await entryCount(page), 2);
  assert.deepEqual(page.errors, []);
});

test('the submit button is visually hidden but present', async (t) => {
  const page = await fresh(t);
  const style = await page.eval(() => {
    const s = getComputedStyle(document.getElementById('submit'));
    return {
      display: s.display,
      position: s.position,
      width: s.width,
      height: s.height,
      overflow: s.overflow,
    };
  });
  assert.notEqual(style.display, 'none');
  assert.equal(style.position, 'absolute');
  assert.equal(style.width, '1px');
  assert.equal(style.height, '1px');
  assert.equal(style.overflow, 'hidden');
  assert.deepEqual(page.errors, []);
});

test('5 divided by 0 shows the divide-by-zero message everywhere', async (t) => {
  const page = await fresh(t);
  const message = messageFor('divide-by-zero');
  await stubClipboard(page, 'resolve');
  await calc(page, '5', '0', 'divide');
  await waitText(page, 'result', message);
  assert.equal(await textOf(page, 'expression'), `5 ${DIVIDE} 0`);
  assert.equal(await textOf(page, 'result-alert'), message);
  assert.equal(await title(page), TITLE);
  await page.click('#result');
  assert.deepEqual(await clipboardCalls(page), []);
  assert.equal(await textOf(page, 'copy-status'), '');
  assert.deepEqual(page.errors, []);
});

test('a zero divisor typed as 0.0 or -0e5 still reports divide by zero', async (t) => {
  const page = await fresh(t);
  const message = messageFor('divide-by-zero');
  await calc(page, '5', '0.0', 'divide');
  await waitText(page, 'result-alert', message);
  assert.deepEqual(await entryTexts(page), [`5 ${DIVIDE} 0.0 = ${message}`]);
  await calc(page, '5', '-0e5', 'divide');
  await waitEntries(page, 2);
  await waitText(page, 'result-alert', message);
  assert.equal((await entryTexts(page))[0], `5 ${DIVIDE} -0e5 = ${message}`);
  assert.deepEqual(page.errors, []);
});

test('picking the divide-by-zero entry refills the fields without a new entry', async (t) => {
  const page = await fresh(t);
  const message = messageFor('divide-by-zero');
  await calc(page, '5', '0', 'divide');
  await waitEntries(page, 1);
  await page.click(`text=5 ${DIVIDE} 0 = ${message}`);
  await waitValue(page, 'a', '5');
  assert.equal(await valueOf(page, 'b'), '0');
  assert.equal(await pressed(page, 'op-divide'), true);
  assert.equal(await entryCount(page), 1);
  assert.equal(await textOf(page, 'result-alert'), message);
  assert.deepEqual(page.errors, []);
});

test('the tape keeps only the newest eight sums, newest first', async (t) => {
  const page = await fresh(t);
  for (let i = 1; i <= 9; i++) {
    await calc(page, String(i), '1', 'add');
  }
  await page.waitFor(() => document.querySelectorAll('#tape > button').length === 8);
  const texts = await entryTexts(page);
  assert.equal(texts.length, 8);
  assert.equal(texts[0], '9 + 1 = 10');
  assert.equal(texts[7], '2 + 1 = 3');
  assert.deepEqual(page.errors, []);
});

test('a malformed operand shows its message and keeps focus in input a', async (t) => {
  const page = await fresh(t);
  await calc(page, '1-2', '2', 'add');
  await page.waitFor(() => document.getElementById('a-error').textContent !== '');
  assert.equal(await textOf(page, 'a-error'), messageFor('malformed'));
  assert.equal(await activeId(page), 'a');
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(page.errors, []);
});

test('an empty first operand shows the empty message and keeps focus in input a', async (t) => {
  const page = await fresh(t);
  await calc(page, '', '4', 'add');
  await page.waitFor(() => document.getElementById('a-error').textContent !== '');
  assert.equal(await activeId(page), 'a');
  assert.equal(await textOf(page, 'a-error'), messageFor('empty'));
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(page.errors, []);
});

test('an unknown operation in the hash clears the fields and shows errors', async (t) => {
  const page = await fresh(t);
  await page.goto('#op=modulo');
  await page.waitFor((m) => document.getElementById('a-error').textContent === m, {
    args: [messageFor('malformed')],
  });
  assert.equal(await valueOf(page, 'a'), '');
  assert.equal(await valueOf(page, 'b'), '');
  assert.equal(await textOf(page, 'a-error'), messageFor('malformed'));
  assert.equal(await textOf(page, 'b-error'), messageFor('malformed'));
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(page.errors, []);
});

test('the asterisk key selects multiply while focus is on reset', async (t) => {
  const page = await fresh(t);
  await focusEl(page, 'reset');
  await page.press('*');
  await page.waitFor(() =>
    document.getElementById('op-multiply').getAttribute('aria-pressed') === 'true');
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(page.errors, []);
});

test('an asterisk during IME composition does not select multiply', async (t) => {
  const page = await fresh(t);
  await focusEl(page, 'a');
  await page.eval(() =>
    document.activeElement.dispatchEvent(
      new KeyboardEvent('keydown', { key: '*', isComposing: true, bubbles: true }),
    ));
  assert.equal(await pressed(page, 'op-multiply'), false);
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(page.errors, []);
});

test('a negative first operand gives a spoken and printed result', async (t) => {
  const page = await fresh(t);
  await calc(page, '-3', '2', 'add');
  await waitText(page, 'result', '-1');
  assert.equal(await textOf(page, 'result-status'), 'negative three plus two equals negative one');
  assert.deepEqual(page.errors, []);
});

test('details show the operands and hide the rounded note for an exact result', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  assert.equal(await textOf(page, 'details-operands'), '12, 4');
  assert.equal(await hiddenOf(page, 'details-rounded'), true);
  assert.deepEqual(page.errors, []);
});

test('details show the unrounded value and the rounded note for 0.1 plus 0.2', async (t) => {
  const page = await fresh(t);
  await calc(page, '0.1', '0.2', 'add');
  await waitText(page, 'result', '0.3');
  assert.equal(await textOf(page, 'details-unrounded'), '0.30000000000000004');
  assert.equal(await hiddenOf(page, 'details-rounded'), false);
  assert.deepEqual(page.errors, []);
});

test('the first Escape clears a only and the second clears everything', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await focusEl(page, 'a');
  await page.press('Escape');
  await waitValue(page, 'a', '');
  assert.equal(await valueOf(page, 'b'), '4');
  await page.press('Escape');
  await waitValue(page, 'b', '');
  assert.equal(await textOf(page, 'result'), '');
  assert.equal(await textOf(page, 'expression'), '');
  assert.equal(await hashOf(page), '');
  assert.equal(await entryCount(page), 1);
  assert.deepEqual(page.errors, []);
});

test('after two Escapes a reload restores no operation and no result', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await focusEl(page, 'a');
  await page.press('Escape');
  await page.press('Escape');
  await waitValue(page, 'b', '');
  await reloadWithoutHash(page);
  await waitEntries(page, 1);
  assert.deepEqual(await pressedIds(page), []);
  assert.equal(await textOf(page, 'result'), '');
  assert.equal(await entryCount(page), 1);
  assert.deepEqual(page.errors, []);
});

test('a reload restores the fields and the operation without computing', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await page.reload();
  await waitValue(page, 'a', '12');
  assert.equal(await valueOf(page, 'b'), '4');
  assert.equal(await pressed(page, 'op-multiply'), true);
  assert.equal(await textOf(page, 'result'), '');
  assert.equal(await entryCount(page), 1);
  assert.deepEqual(page.errors, []);
});

test('a hash restores its fields, and Escape clears a and keeps b', async (t) => {
  const page = await fresh(t);
  await page.goto('#a=7&b=3&op=add');
  await waitValue(page, 'a', '7');
  assert.equal(await pressed(page, 'op-add'), true);
  assert.equal(await textOf(page, 'result'), '');
  await focusEl(page, 'a');
  await page.press('Escape');
  await waitValue(page, 'a', '');
  assert.equal(await valueOf(page, 'b'), '3');
  assert.deepEqual(page.errors, []);
});

test('after a reload without a hash the result is empty and copying does nothing', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await reloadWithoutHash(page);
  await waitEntries(page, 1);
  assert.equal(await textOf(page, 'result'), '');
  assert.equal(await title(page), TITLE);
  await stubClipboard(page, 'resolve');
  await page.click('#result');
  assert.deepEqual(await clipboardCalls(page), []);
  assert.equal(await textOf(page, 'copy-status'), '');
  assert.deepEqual(page.errors, []);
});

test('picking a recalled entry refills the raw operands', async (t) => {
  const page = await fresh(t);
  await calc(page, '1e3', '1', 'multiply');
  await waitText(page, 'result', '1,000');
  await page.click(`text=1e3 ${TIMES} 1 = 1,000`);
  await waitValue(page, 'a', '1e3');
  assert.equal(await pressed(page, 'op-multiply'), true);
  assert.equal(await entryCount(page), 1);
  assert.equal(await textOf(page, 'result'), '1,000');
  assert.deepEqual(page.errors, []);
});

test('copying a result confirms with Copied and sends the plain value', async (t) => {
  const page = await fresh(t);
  await stubClipboard(page, 'resolve');
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await page.click('#result');
  await waitText(page, 'copy-status', 'Copied');
  assert.deepEqual(await clipboardCalls(page), ['48']);
  assert.deepEqual(page.errors, []);
});

test('when the clipboard refuses, the result text is selected instead', async (t) => {
  const page = await fresh(t);
  await stubClipboard(page, 'reject');
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await page.click('#result');
  await page.waitFor(() => window.getSelection().toString() === '48');
  assert.equal(await textOf(page, 'copy-status'), '');
  assert.equal(await textOf(page, 'result'), '48');
  assert.deepEqual(page.errors, []);
});

test('a long result fits a 360 px wide view at the same height as a short one', async (t) => {
  const page = await fresh(t, { width: 360 });
  await calc(page, '2', '2', 'multiply');
  await waitText(page, 'result', '4');
  const shortHeight = await page.eval(() => document.getElementById('result').offsetHeight);
  await calc(page, '12345678901234567890', '1', 'multiply');
  await page.waitFor(() => document.getElementById('result').textContent !== '4');
  const fit = await page.eval(() => {
    const r = document.getElementById('result');
    return { scroll: r.scrollWidth, client: r.clientWidth, height: r.offsetHeight };
  });
  assert.ok(fit.scroll <= fit.client);
  assert.equal(fit.height, shortHeight);
  assert.deepEqual(page.errors, []);
});

test('at 180 px a long result and the expression both fit their boxes', async (t) => {
  const page = await fresh(t, { width: 180 });
  await calc(page, '2', '2', 'multiply');
  await waitText(page, 'result', '4');
  const shortHeight = await page.eval(() => document.getElementById('result').offsetHeight);
  await calc(page, '12345678901234567890', '1', 'multiply');
  await page.waitFor(() => document.getElementById('result').textContent !== '4');
  const fit = await page.eval(() => {
    const r = document.getElementById('result');
    const e = document.getElementById('expression');
    return {
      scroll: r.scrollWidth,
      client: r.clientWidth,
      height: r.offsetHeight,
      expScroll: e.scrollWidth,
      expClient: e.clientWidth,
    };
  });
  assert.ok(fit.scroll <= fit.client);
  assert.equal(fit.height, shortHeight);
  assert.ok(fit.expScroll <= fit.expClient);
  assert.deepEqual(page.errors, []);
});

test('blocked storage still computes and records the entry in memory', async (t) => {
  const page = await fresh(t);
  await page.eval(() => {
    Object.defineProperty(window, 'localStorage', {
      configurable: true,
      get() {
        throw new Error('storage blocked');
      },
    });
  });
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await waitEntries(page, 1);
  assert.deepEqual(page.errors, []);
});

test('reset clears the fields, result, hash and tape across a reload', async (t) => {
  const page = await fresh(t);
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  await page.click('#reset');
  await waitEntries(page, 0);
  await page.reload();
  assert.equal(await valueOf(page, 'a'), '');
  assert.equal(await valueOf(page, 'b'), '');
  assert.equal(await textOf(page, 'result'), '');
  assert.equal(await title(page), TITLE);
  assert.equal(await hashOf(page), '');
  assert.equal(await entryCount(page), 0);
  assert.deepEqual(page.errors, []);
});

test('with scripts disabled the noscript notice shows and the form exists', async (t) => {
  const page = await fresh(t);
  await page.send('Emulation.setScriptExecutionDisabled', { value: true });
  await page.reload();
  assert.ok(await page.box('p#noscript-notice'));
  assert.ok(await page.box('form#calc'));
  await page.send('Emulation.setScriptExecutionDisabled', { value: false });
  await page.reload();
  await calc(page, '12', '4', 'multiply');
  await waitText(page, 'result', '48');
  assert.deepEqual(page.errors, []);
});

test('the focused operation button shows a 3 px outline', async (t) => {
  const page = await fresh(t);
  await focusEl(page, 'op-multiply');
  const outline = await page.eval(() => {
    const s = getComputedStyle(document.getElementById('op-multiply'));
    return { style: s.outlineStyle, width: s.outlineWidth };
  });
  assert.notEqual(outline.style, 'none');
  assert.equal(outline.width, '3px');
  assert.deepEqual(page.errors, []);
});

test('operation buttons and the keypad fit touch targets and centre at 360 and 1280 px', async (t) => {
  for (const width of [360, 1280]) {
    const page = await fresh(t, { width });
    for (const id of Object.values(OP_IDS)) {
      const box = await page.box('#' + id);
      assert.ok(box.width >= 44, `${id} width at ${width}`);
      assert.ok(box.height >= 44, `${id} height at ${width}`);
    }
    const keypad = await page.box('#keypad');
    const centre = keypad.x + keypad.width / 2;
    const middle = await page.eval(() => document.documentElement.clientWidth / 2);
    assert.ok(Math.abs(centre - middle) <= 1, `keypad centre at ${width}`);
    assert.deepEqual(page.errors, []);
  }
});

test('every request made by the page starts with its own origin', async (t) => {
  const page = await fresh(t);
  const urls = [];
  await page.send('Network.enable');
  page.on('Network.requestWillBeSent', (e) => urls.push(e.request.url));
  await page.reload();
  await page.waitFor(() => document.title === 'Calculator');
  assert.ok(urls.length > 0);
  for (const url of urls) {
    assert.ok(url.startsWith(page.origin), `request ${url} is outside ${page.origin}`);
  }
  assert.deepEqual(page.errors, []);
});
