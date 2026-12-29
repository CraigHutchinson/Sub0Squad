import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

const PAGE = { path: 'index.html' };
const MINUS = '\u2212';
const TIMES = '\u00d7';
const DIVIDE = '\u00f7';
const PROMPT_FIRST = 'enter a number in the first field';
const PROMPT_SECOND = 'enter a number in the second field';

// Each flow opens its own page, runs its steps, asserts no page errors and closes the page.
function run(name, fn, options = PAGE) {
  test(name, async () => {
    const page = await openPage(options);
    try {
      await fn(page);
      assert.deepEqual(page.errors, []);
    } finally {
      await page.close();
    }
  });
}

const textOf = (page, id) => page.eval((id) => document.getElementById(id).textContent, id);
const valueOf = (page, id) => page.eval((id) => document.getElementById(id).value, id);
const attrOf = (page, id, name) => page.eval((id, name) => document.getElementById(id).getAttribute(name), id, name);
const waitText = (page, id, want) =>
  page.waitFor((id, want) => document.getElementById(id).textContent === want, { args: [id, want] });
const shown = async (page, selector) => (await page.box(selector)) !== null;
const pick = (page, label) => page.click(`#op-group [aria-label="${label}"]`);
const pressedMap = (page) =>
  page.eval(() =>
    Object.fromEntries([...document.querySelectorAll('[data-op]')].map((b) => [b.dataset.op, b.getAttribute('aria-pressed')])),
  );
const focusId = (page, id) => page.eval((id) => document.getElementById(id).focus(), id);
const blurActive = (page) => page.eval(() => document.activeElement.blur());

// Dominant colour bucket of a pixel buffer (RGBA), coarsely quantised.
function dominantKey(pixels) {
  const bytes = typeof pixels.data === 'string'
    ? Buffer.from(pixels.data, 'base64')
    : Uint8Array.from(pixels.data);
  const counts = new Map();
  for (let i = 0; i + 3 < bytes.length; i += 4) {
    const key = `${bytes[i] >> 4},${bytes[i + 1] >> 4},${bytes[i + 2] >> 4}`;
    counts.set(key, (counts.get(key) ?? 0) + 1);
  }
  let best = null;
  let bestCount = -1;
  for (const [key, count] of counts) {
    if (count > bestCount) {
      best = key;
      bestCount = count;
    }
  }
  return best;
}

run('loads with add selected, empty inputs and the first-field prompt', async (page) => {
  assert.deepEqual(await pressedMap(page), { add: 'true', subtract: 'false', multiply: 'false', divide: 'false' });
  assert.equal(await valueOf(page, 'first'), '');
  assert.equal(await valueOf(page, 'second'), '');
  assert.equal(await textOf(page, 'result-text'), PROMPT_FIRST);
});

run('typing 7 and 2 shows the sum with no Enter pressed', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '2');
  await waitText(page, 'result-text', '7 + 2 = 9');
});

run('typing 7 into the first field only asks for the second', async (page) => {
  await page.fill('#first', '7');
  await waitText(page, 'result-text', PROMPT_SECOND);
  assert.equal(await shown(page, '#error-prefix'), false);
});

run('plus gives 7 + 2 = 9', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '2');
  await pick(page, 'plus');
  await waitText(page, 'result-text', '7 + 2 = 9');
});

run('minus gives 7 − 2 = 5', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '2');
  await pick(page, 'minus');
  await waitText(page, 'result-text', `7 ${MINUS} 2 = 5`);
});

run('times gives 7 × 2 = 14', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '2');
  await pick(page, 'times');
  await waitText(page, 'result-text', `7 ${TIMES} 2 = 14`);
});

run('divide gives 7 ÷ 2 = 3.5', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '2');
  await pick(page, 'divide');
  await waitText(page, 'result-text', `7 ${DIVIDE} 2 = 3.5`);
});

run('1 ÷ 3 shows twelve digits and the rounded note', async (page) => {
  await page.fill('#first', '1');
  await page.fill('#second', '3');
  await pick(page, 'divide');
  await waitText(page, 'result-text', `1 ${DIVIDE} 3 = 0.333333333333`);
  assert.equal(await shown(page, '#rounded-note'), true);
  assert.equal(await textOf(page, 'rounded-note'), '(rounded)');
});

run('0.1 + 0.2 shows 0.3 and the rounded note', async (page) => {
  await page.fill('#first', '0.1');
  await page.fill('#second', '0.2');
  await pick(page, 'plus');
  await waitText(page, 'result-text', '0.1 + 0.2 = 0.3');
  assert.equal(await shown(page, '#rounded-note'), true);
});

run('a zero divisor shows the divide hint before divide is pressed', async (page) => {
  await pick(page, 'divide');
  await page.fill('#first', '7');
  await page.fill('#second', '0');
  await page.waitFor(() => document.getElementById('divide-hint').hidden === false);
  assert.equal(await shown(page, '#divide-hint'), true);
});

run('pressing divide with a zero divisor says cannot divide by zero', async (page) => {
  await pick(page, 'divide');
  await page.fill('#first', '7');
  await page.fill('#second', '0');
  await pick(page, 'divide');
  await waitText(page, 'result-text', 'cannot divide by zero');
  assert.equal(await shown(page, '#error-prefix'), true);
});

run('7 minus 0 gives 7 with no error prefix', async (page) => {
  await pick(page, 'minus');
  await page.fill('#first', '7');
  await page.fill('#second', '0');
  await waitText(page, 'result-text', `7 ${MINUS} 0 = 7`);
  assert.equal(await shown(page, '#error-prefix'), false);
});

run('1e in the first field says not a number and marks it invalid', async (page) => {
  await page.fill('#first', '1e');
  await page.waitFor(() => document.getElementById('first-hint').textContent === 'not a number');
  assert.equal(await textOf(page, 'first-hint'), 'not a number');
  assert.equal(await attrOf(page, 'first', 'aria-invalid'), 'true');
  assert.equal(await attrOf(page, 'first', 'aria-describedby'), 'first-hint');
});

run('1e in the second field says not a number and keeps the second prompt', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '1e');
  await page.waitFor(() => document.getElementById('second-hint').textContent === 'not a number');
  assert.equal(await textOf(page, 'result-text'), PROMPT_SECOND);
});

run('clearing the second field hides its hint and keeps the prompt', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '1e');
  await page.waitFor(() => document.getElementById('second-hint').textContent === 'not a number');
  await page.press('Escape');
  await page.waitFor(() => document.getElementById('second-hint').hidden === true);
  assert.equal(await shown(page, '#second-hint'), false);
  assert.equal(await textOf(page, 'result-text'), PROMPT_SECOND);
});

run('1e400 in the first field says too large to show and keeps the prompt', async (page) => {
  await page.fill('#first', '1e400');
  await page.waitFor(() => document.getElementById('first-hint').textContent === 'too large to show');
  assert.equal(await textOf(page, 'result-text'), PROMPT_FIRST);
});

run('1e308 times 10 says result too large', async (page) => {
  await page.fill('#first', '1e308');
  await page.fill('#second', '10');
  await pick(page, 'times');
  await waitText(page, 'result-text', 'result too large');
  assert.equal(await shown(page, '#error-prefix'), true);
});

run('clearing the first field hides its hint and restores its prompt', async (page) => {
  await page.fill('#first', '1e');
  await page.waitFor(() => document.getElementById('first-hint').textContent === 'not a number');
  await page.press('Escape');
  await page.waitFor(() => document.getElementById('first-hint').hidden === true);
  assert.equal(await shown(page, '#first-hint'), false);
  assert.equal(await textOf(page, 'result-text'), PROMPT_FIRST);
});

run('clearing both fields after a result restarts with plus and the prompt', async (page) => {
  await pick(page, 'divide');
  await page.fill('#first', '1');
  await page.fill('#second', '3');
  await page.press('Enter');
  const announced = `1 ${DIVIDE} 3 = 0.333333333333 (rounded)`;
  await waitText(page, 'live', announced);
  await page.press('Escape');
  await page.press('Escape');
  await waitText(page, 'result-text', PROMPT_FIRST);
  assert.equal((await pressedMap(page)).add, 'true');
  assert.equal(await shown(page, '#first-hint'), false);
  assert.equal(await shown(page, '#second-hint'), false);
  assert.equal(await shown(page, '#rounded-note'), false);
  assert.equal(await textOf(page, 'live'), announced);
});

run('live text changes on Enter and not on typing', async (page) => {
  await pick(page, 'divide');
  await page.fill('#first', '1');
  await page.fill('#second', '3');
  assert.equal(await textOf(page, 'live'), '');
  await page.press('Enter');
  const announced = `1 ${DIVIDE} 3 = 0.333333333333 (rounded)`;
  await waitText(page, 'live', announced);
  await page.fill('#second', '6');
  assert.equal(await textOf(page, 'live'), announced);
});

run('an asterisk with no field focused selects multiply', async (page) => {
  await blurActive(page);
  await page.press('*');
  await page.waitFor(() => document.querySelector('[data-op="multiply"]').getAttribute('aria-pressed') === 'true');
  assert.equal((await pressedMap(page)).multiply, 'true');
  assert.equal((await pressedMap(page)).add, 'false');
});

run('-5 typed into the first field stays -5', async (page) => {
  await page.fill('#first', '-5');
  assert.equal(await valueOf(page, 'first'), '-5');
});

run('Escape empties the focused first field', async (page) => {
  await page.fill('#first', '7');
  await page.press('Escape');
  await page.waitFor(() => document.getElementById('first').value === '');
  assert.equal(await valueOf(page, 'first'), '');
});

run('a second Escape after 7 and 2 clears both fields', async (page) => {
  await page.fill('#first', '7');
  await page.fill('#second', '2');
  await page.press('Escape');
  await page.waitFor(() => document.getElementById('second').value === '');
  await page.press('Escape');
  await page.waitFor(() => document.getElementById('first').value === '');
  assert.equal(await valueOf(page, 'first'), '');
  assert.equal(await valueOf(page, 'second'), '');
});

run('Tab from the first field reaches second, the four operations, then the result', async (page) => {
  await focusId(page, 'first');
  const reached = [];
  for (let i = 0; i < 6; i += 1) {
    await page.press('Tab');
    reached.push(await page.eval(() => {
      const a = document.activeElement;
      return a.id || a.dataset.op || a.tagName;
    }));
  }
  assert.deepEqual(reached, ['second', 'add', 'subtract', 'multiply', 'divide', 'result']);
});

run('focused operation button and result show an outline', async (page) => {
  await focusId(page, 'first');
  for (let i = 0; i < 4; i += 1) {
    await page.press('Tab');
  }
  const operation = await page.eval(() => ({
    op: document.activeElement.dataset.op,
    style: getComputedStyle(document.activeElement).outlineStyle,
  }));
  assert.equal(operation.op, 'multiply');
  assert.notEqual(operation.style, 'none');
  for (let i = 0; i < 2; i += 1) {
    await page.press('Tab');
  }
  const result = await page.eval(() => ({
    id: document.activeElement.id,
    style: getComputedStyle(document.activeElement).outlineStyle,
  }));
  assert.equal(result.id, 'result');
  assert.notEqual(result.style, 'none');
});

run('at 360 px the operation buttons sit in two rows, each 44 px or taller', async (page) => {
  const ops = ['add', 'subtract', 'multiply', 'divide'];
  const boxes = [];
  for (const op of ops) {
    boxes.push(await page.box(`[data-op="${op}"]`));
  }
  for (const box of boxes) {
    assert.ok(box !== null);
    assert.ok(box.height >= 44, `button height ${box.height}`);
  }
  const rows = new Set(boxes.map((box) => Math.round(box.y)));
  assert.equal(rows.size, 2);
}, { path: 'index.html', width: 360, height: 800 });

run('at zoom 2 with a 1.5rem root font nothing widens the page', async (page) => {
  await page.fill('#first', '1234567890123456789012345678901234567890');
  await page.eval(() => {
    document.documentElement.style.fontSize = '1.5rem';
  });
  const widths = await page.eval(() => ({
    scroll: document.documentElement.scrollWidth,
    client: document.documentElement.clientWidth,
  }));
  assert.equal(widths.scroll, widths.client);
}, { path: 'index.html', width: 640, height: 800 });

run('with reduced motion the result has no transition', async (page) => {
  await page.send('Emulation.setEmulatedMedia', {
    features: [{ name: 'prefers-reduced-motion', value: 'reduce' }],
  });
  const duration = await page.eval(() =>
    getComputedStyle(document.getElementById('result-text')).transitionDuration,
  );
  assert.equal(duration, '0s');
});

run('the result text differs from its background in light and dark schemes', async (page) => {
  for (const scheme of ['light', 'dark']) {
    await page.send('Emulation.setEmulatedMedia', {
      features: [{ name: 'prefers-color-scheme', value: scheme }],
    });
    const colour = await page.eval(() => getComputedStyle(document.getElementById('result-text')).color);
    const [r, g, b] = colour.match(/\d+(\.\d+)?/g).slice(0, 3).map(Number);
    const textKey = `${r >> 4},${g >> 4},${b >> 4}`;
    const pixels = await page.pixels('#result-text');
    assert.notEqual(textKey, dominantKey(pixels), `${scheme} scheme: text ${colour} matches background`);
  }
});
