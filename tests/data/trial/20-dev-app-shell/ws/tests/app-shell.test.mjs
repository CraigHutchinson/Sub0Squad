import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage, withPage } from './helpers/browser.mjs';

const PROMPT = 'enter two numbers and choose an operation';
const OPS = [
  ['add', '+'],
  ['subtract', '\u2212'],
  ['multiply', '\u00D7'],
  ['divide', '\u00F7'],
];
const TOL = 1e-6;
const SIXTY = '1234567890'.repeat(6);

// Parses an rgb() or rgba() colour string into its three channels.
function parseRgb(text) {
  const match = /rgba?\(([^)]*)\)/.exec(text);
  assert.ok(match, `not a colour: ${text}`);
  return match[1].split(/[\s,/]+/).filter(Boolean).slice(0, 3).map(Number);
}

// WCAG relative luminance of an rgb channel triple.
function luminance(rgb) {
  const [r, g, b] = rgb.map((c) => {
    const s = c / 255;
    return s <= 0.03928 ? s / 12.92 : ((s + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

// WCAG contrast ratio between two rgb() colour strings.
function contrast(a, b) {
  const la = luminance(parseRgb(a));
  const lb = luminance(parseRgb(b));
  return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05);
}

// Sets the emulated colour scheme, and optionally reduced motion, for the page.
async function setMedia(p, scheme, reduce = false) {
  await p.send('Emulation.setEmulatedMedia', {
    features: [
      { name: 'prefers-color-scheme', value: scheme },
      { name: 'prefers-reduced-motion', value: reduce ? 'reduce' : 'no-preference' },
    ],
  });
}

// Contrast of an element's text against the card background.
async function textContrast(p, selector) {
  const { color, bg } = await p.eval(
    (sel) => ({
      color: getComputedStyle(document.querySelector(sel)).color,
      bg: getComputedStyle(document.querySelector('.card')).backgroundColor,
    }),
    selector,
  );
  return contrast(color, bg);
}

// Name of the element that has focus: its id, else its operator, else its tag.
function focusedName(p) {
  return p.eval(() => {
    const a = document.activeElement;
    return a.id || a.dataset.op || a.tagName;
  });
}

function backgroundOf(p, selector) {
  return p.eval((sel) => getComputedStyle(document.querySelector(sel)).backgroundColor, selector);
}

// Checks the operator press and hover styles differ from the resting style.
async function checkStates(p, scheme) {
  const sel = '[data-op="add"]';
  await setMedia(p, scheme, true);
  await p.move({ x: 2, y: 2 });
  const rest = await backgroundOf(p, sel);

  await p.move(sel);
  await p.waitFor((s, before) => getComputedStyle(document.querySelector(s)).backgroundColor !== before, {
    args: [sel, rest],
  });
  const hovered = await backgroundOf(p, sel);
  assert.notEqual(hovered, rest, `${scheme}: hovered background equals resting`);

  await p.click(sel);
  await p.move({ x: 2, y: 2 });
  await p.waitFor((s) => document.querySelector(s).getAttribute('aria-pressed') === 'true', { args: [sel] });
  const pressed = await backgroundOf(p, sel);
  assert.notEqual(pressed, rest, `${scheme}: pressed background equals resting`);
}

let page;

before(async () => {
  page = await openPage();
});

after(() => page?.close());

test('the head declares charset, viewport, colour scheme, title and one style element', async () => {
  const head = await page.eval(() => ({
    charset: document.characterSet,
    viewport: document.querySelector('meta[name="viewport"]')?.getAttribute('content') ?? null,
    scheme: document.querySelector('meta[name="color-scheme"]')?.getAttribute('content') ?? null,
    title: document.title,
    styles: document.querySelectorAll('style').length,
  }));
  assert.deepEqual(head, {
    charset: 'UTF-8',
    viewport: 'width=device-width, initial-scale=1',
    scheme: 'light dark',
    title: 'Calculator',
    styles: 1,
  });
  assert.deepEqual(page.errors, []);
});

test('the body holds the card with fields, hint, operator group, prompt and live result', async () => {
  const found = await page.eval(() => {
    const card = document.querySelector('main.card');
    const first = document.getElementById('first');
    const second = document.getElementById('second');
    const hint = document.getElementById('second-hint');
    const ops = document.querySelector('.ops');
    const prompt = document.getElementById('prompt');
    const result = document.getElementById('result');
    const inCard = (el) => Boolean(el && card && card.contains(el));
    const labelText = (id) => document.querySelector(`label[for="${id}"]`)?.textContent.trim() ?? null;
    const field = (el, id) => ({
      tag: el?.tagName ?? null,
      type: el?.type ?? null,
      inputmode: el?.getAttribute('inputmode') ?? null,
      step: el?.getAttribute('step') ?? null,
      inCard: inCard(el),
      label: labelText(id),
    });
    return {
      card: card !== null && card.parentElement === document.body,
      first: field(first, 'first'),
      second: field(second, 'second'),
      hint: {
        tag: hint?.tagName ?? null,
        className: hint?.className ?? null,
        hidden: hint?.hidden ?? null,
        text: hint?.textContent.trim() ?? null,
        inCard: inCard(hint),
      },
      ops: {
        tag: ops?.tagName ?? null,
        role: ops?.getAttribute('role') ?? null,
        ariaLabel: ops?.getAttribute('aria-label') ?? null,
        inCard: inCard(ops),
      },
      prompt: {
        tag: prompt?.tagName ?? null,
        className: prompt?.className ?? null,
        hasHidden: prompt?.hasAttribute('hidden') ?? null,
        text: prompt?.textContent.trim() ?? null,
        inCard: inCard(prompt),
      },
      result: {
        tag: result?.tagName ?? null,
        className: result?.className ?? null,
        live: result?.getAttribute('aria-live') ?? null,
        text: result?.textContent ?? null,
        insidePrompt: Boolean(prompt && result && prompt.contains(result)),
        inCard: inCard(result),
      },
    };
  });
  assert.deepEqual(found, {
    card: true,
    first: { tag: 'INPUT', type: 'number', inputmode: 'decimal', step: 'any', inCard: true, label: 'First number' },
    second: { tag: 'INPUT', type: 'number', inputmode: 'decimal', step: 'any', inCard: true, label: 'Second number' },
    hint: { tag: 'P', className: 'hint', hidden: true, text: 'divisor is zero', inCard: true },
    ops: { tag: 'DIV', role: 'group', ariaLabel: 'Operations', inCard: true },
    prompt: { tag: 'P', className: 'prompt', hasHidden: false, text: PROMPT, inCard: true },
    result: { tag: 'P', className: 'result', live: 'polite', text: '', insidePrompt: false, inCard: true },
  });
  assert.deepEqual(page.errors, []);
});

test('at load the prompt shows, the result is empty and the hint is hidden', async () => {
  const state = await page.eval(() => {
    const prompt = document.getElementById('prompt');
    const result = document.getElementById('result');
    const hint = document.getElementById('second-hint');
    return {
      promptText: prompt.textContent.trim(),
      promptHidden: prompt.hidden,
      resultText: result.textContent,
      resultLive: result.getAttribute('aria-live'),
      resultInPrompt: prompt.contains(result),
      hintHidden: hint.hidden,
      focused: document.activeElement.id,
    };
  });
  assert.deepEqual(state, {
    promptText: PROMPT,
    promptHidden: false,
    resultText: '',
    resultLive: 'polite',
    resultInPrompt: false,
    hintHidden: true,
    focused: 'first',
  });
  assert.notEqual(await page.box('#prompt'), null, 'prompt is not laid out');
  assert.equal(await page.box('#second-hint'), null, 'hint takes space at load');
  assert.deepEqual(page.errors, []);
});

test('the operator buttons come in order with their glyphs and aria-pressed false', async () => {
  const buttons = await page.eval(() =>
    Array.from(document.querySelectorAll('[data-op]')).map((b) => ({
      op: b.dataset.op,
      text: b.textContent.trim(),
      pressed: b.getAttribute('aria-pressed'),
      type: b.getAttribute('type'),
      tag: b.tagName,
      className: b.className,
    })),
  );
  assert.deepEqual(
    buttons,
    OPS.map(([op, glyph]) => ({ op, text: glyph, pressed: 'false', type: 'button', tag: 'BUTTON', className: 'op' })),
  );
  assert.deepEqual(page.errors, []);
});

// intent: guard: the stub has no form, inline handler or stale markup, so this holds before any code is written
test('no form, inline event handler, invalid or description markup and no stale class at load', async () => {
  const markup = await page.eval(() => ({
    forms: document.querySelectorAll('form').length,
    inlineHandlers: Array.from(document.querySelectorAll('*')).flatMap((el) =>
      Array.from(el.attributes)
        .filter((a) => a.name.startsWith('on'))
        .map((a) => `${el.tagName}.${a.name}`),
    ),
    invalidOrDescribed: document.querySelectorAll('[aria-invalid], [aria-describedby]').length,
    stale: document.querySelectorAll('.stale').length,
  }));
  assert.deepEqual(markup, { forms: 0, inlineHandlers: [], invalidOrDescribed: 0, stale: 0 });
  assert.deepEqual(page.errors, []);
});

test('the only script is a module that loads ./src/app-controls.js as the last body element', async () => {
  const scripts = await page.eval(() =>
    Array.from(document.querySelectorAll('script')).map((s) => ({
      type: s.getAttribute('type'),
      src: s.getAttribute('src'),
      last: document.body.lastElementChild === s,
    })),
  );
  assert.deepEqual(scripts, [{ type: 'module', src: './src/app-controls.js', last: true }]);
  assert.deepEqual(page.errors, []);
});

test('the body is a centred grid with no margin and the card is at most 28rem', async () => {
  const layout = await page.eval(() => {
    const body = getComputedStyle(document.body);
    const html = getComputedStyle(document.documentElement);
    const card = document.querySelector('.card').getBoundingClientRect();
    return {
      bodyDisplay: body.display,
      bodyMargin: body.margin,
      htmlMargin: html.margin,
      rootPx: parseFloat(html.fontSize),
      cardWidth: card.width,
      cardCentre: card.left + card.width / 2,
      viewportCentre: window.innerWidth / 2,
    };
  });
  assert.equal(layout.bodyDisplay, 'grid');
  assert.equal(layout.bodyMargin, '0px');
  assert.equal(layout.htmlMargin, '0px');
  assert.ok(layout.cardWidth <= 28 * layout.rootPx + TOL, `card is ${layout.cardWidth}px wide`);
  assert.ok(Math.abs(layout.cardCentre - layout.viewportCentre) < 1, 'card is not centred');
  assert.deepEqual(page.errors, []);
});

test('the fields and the result use tabular numerals', async () => {
  const numerals = await page.eval(() =>
    ['#first', '#second', '#result'].map((sel) => getComputedStyle(document.querySelector(sel)).fontVariantNumeric),
  );
  for (const value of numerals) {
    assert.ok(value.includes('tabular-nums'), `font-variant-numeric is "${value}"`);
  }
  assert.deepEqual(page.errors, []);
});

test('at 1280 px each operator is at least 44 by 44 with 8 px between neighbours', async () => {
  const boxes = [];
  for (const [op] of OPS) {
    const box = await page.box(`[data-op="${op}"]`);
    assert.ok(box, `${op} has no box`);
    assert.ok(box.width >= 44 - TOL && box.height >= 44 - TOL, `${op} is ${box.width} by ${box.height}`);
    boxes.push(box);
  }
  for (let i = 0; i < boxes.length - 1; i++) {
    const gap = boxes[i + 1].x - (boxes[i].x + boxes[i].width);
    assert.ok(gap >= 8 - TOL, `gap after operator ${i} is ${gap}px`);
  }
  assert.deepEqual(page.errors, []);
});

test('Tab from the first field reaches the second field, then the four operators, and no others', async () => {
  await withPage({}, async (p) => {
    await p.eval(() => document.getElementById('first').focus());
    const seen = [];
    for (let i = 0; i < 5; i++) {
      await p.press('Tab');
      seen.push(await focusedName(p));
    }
    assert.deepEqual(seen, ['second', 'add', 'subtract', 'multiply', 'divide']);
    await p.press('Tab');
    const sixth = await focusedName(p);
    assert.ok(!['second-hint', 'prompt', 'result'].includes(sixth), `focus reached ${sixth}`);
    assert.deepEqual(p.errors, []);
  });
});

test('a focused field and a focused operator show a 3px outline at least 3:1 against the card in both schemes', async () => {
  await withPage({}, async (p) => {
    for (const scheme of ['light', 'dark']) {
      await setMedia(p, scheme);
      for (const sel of ['#first', '[data-op="add"]']) {
        await p.eval((s) => document.querySelector(s).focus(), sel);
        const o = await p.eval(
          (s) => {
            const cs = getComputedStyle(document.querySelector(s));
            return {
              focused: document.activeElement === document.querySelector(s),
              width: cs.outlineWidth,
              style: cs.outlineStyle,
              color: cs.outlineColor,
              bg: getComputedStyle(document.querySelector('.card')).backgroundColor,
            };
          },
          sel,
        );
        assert.ok(o.focused, `${scheme}: ${sel} did not take focus`);
        assert.ok(parseFloat(o.width) >= 3, `${scheme}: ${sel} outline is ${o.width}`);
        assert.notEqual(o.style, 'none', `${scheme}: ${sel} has no outline`);
        const ratio = contrast(o.color, o.bg);
        assert.ok(ratio >= 3, `${scheme}: ${sel} outline contrast is ${ratio}`);
      }
    }
    assert.deepEqual(p.errors, []);
  });
});

test('a hovered operator and a pressed operator each differ from the resting style in light', async () => {
  await withPage({}, async (p) => {
    await checkStates(p, 'light');
    assert.deepEqual(p.errors, []);
  });
});

test('a hovered operator and a pressed operator each differ from the resting style in dark', async () => {
  await withPage({}, async (p) => {
    await checkStates(p, 'dark');
    assert.deepEqual(p.errors, []);
  });
});

test('with reduced motion the operator buttons have a transition duration of 0s', async () => {
  await withPage({}, async (p) => {
    await p.send('Emulation.setEmulatedMedia', {
      features: [{ name: 'prefers-reduced-motion', value: 'reduce' }],
    });
    const durations = await p.eval(() =>
      Array.from(document.querySelectorAll('[data-op]')).map((b) => getComputedStyle(b).transitionDuration),
    );
    assert.equal(durations.length, 4);
    for (const d of durations) {
      assert.ok(d.split(',').every((part) => parseFloat(part) === 0), `transition-duration is ${d}`);
    }
    assert.deepEqual(p.errors, []);
  });
});

test('the prompt text meets 4.5:1 against the card in light and dark', async () => {
  await withPage({}, async (p) => {
    for (const scheme of ['light', 'dark']) {
      await setMedia(p, scheme, true);
      const ratio = await textContrast(p, '#prompt');
      assert.ok(ratio >= 4.5, `${scheme}: prompt contrast is ${ratio}`);
    }
    assert.deepEqual(p.errors, []);
  });
});

test('the hint and the result text meet 4.5:1 against the card in light and dark', async () => {
  await withPage({}, async (p) => {
    await p.fill('#first', '6');
    await p.fill('#second', '0');
    await p.click('[data-op="divide"]');
    await p.waitFor(() => !document.getElementById('second-hint').hidden);
    assert.notEqual(await p.box('#second-hint'), null, 'hint is not shown');
    for (const scheme of ['light', 'dark']) {
      await setMedia(p, scheme, true);
      const hint = await textContrast(p, '#second-hint');
      assert.ok(hint >= 4.5, `${scheme}: hint contrast is ${hint}`);
      const result = await textContrast(p, '#result');
      assert.ok(result >= 4.5, `${scheme}: result contrast is ${result}`);
    }
    assert.deepEqual(p.errors, []);
  });
});

test('after the second field is edited the stale result has class stale and meets 4.5:1 in both schemes', async () => {
  await withPage({}, async (p) => {
    await p.fill('#first', '6');
    await p.fill('#second', '4');
    await p.click('[data-op="divide"]');
    await p.waitFor(() => document.getElementById('result').textContent !== '');
    await p.fill('#second', '5');
    await p.waitFor(() => document.getElementById('result').classList.contains('stale'));
    const stale = await p.eval(() => document.getElementById('result').classList.contains('stale'));
    assert.equal(stale, true);
    for (const scheme of ['light', 'dark']) {
      await setMedia(p, scheme, true);
      const ratio = await textContrast(p, '#result');
      assert.ok(ratio >= 4.5, `${scheme}: stale result contrast is ${ratio}`);
    }
    assert.deepEqual(p.errors, []);
  });
});

test('at 360 px a 60-digit entry wraps inside the card with no horizontal scroll', async () => {
  await withPage({ width: 360 }, async (p) => {
    await p.fill('#first', SIXTY);
    await p.fill('#second', '1');
    await p.click('[data-op="add"]');
    await p.waitFor(() => document.getElementById('result').textContent !== '');
    const m = await p.eval(() => {
      const card = document.querySelector('.card').getBoundingClientRect();
      const result = document.getElementById('result').getBoundingClientRect();
      const ops = document.querySelector('.ops').getBoundingClientRect();
      return {
        innerWidth: window.innerWidth,
        scrollWidth: document.documentElement.scrollWidth,
        resultLeft: result.left,
        resultRight: result.right,
        resultTop: result.top,
        resultBottom: result.bottom,
        cardLeft: card.left,
        cardRight: card.right,
        cardTop: card.top,
        cardBottom: card.bottom,
        opsTop: ops.top,
      };
    });
    assert.equal(m.innerWidth, 360);
    assert.equal(m.scrollWidth, 360, 'the page scrolls horizontally');
    assert.ok(m.resultLeft >= m.cardLeft - TOL && m.resultRight <= m.cardRight + TOL, 'result is wider than the card');
    assert.ok(m.resultTop >= m.cardTop - TOL && m.resultBottom <= m.cardBottom + TOL, 'result is outside the card');
    assert.ok(m.resultBottom <= m.opsTop + TOL, 'result overlaps the operators');
    assert.deepEqual(p.errors, []);
  });
});

test('the standalone copy shows the prompt and an empty result, and runs no module', async () => {
  const standalone = await openPage({ url: `${page.origin}/standalone.html` });
  try {
    const state = await standalone.eval(() => ({
      promptText: document.getElementById('prompt')?.textContent.trim() ?? null,
      resultText: document.getElementById('result')?.textContent ?? null,
      focusedTag: document.activeElement.tagName,
      focusedId: document.activeElement.id,
    }));
    assert.equal(state.promptText, PROMPT);
    assert.equal(state.resultText, '');
    assert.notEqual(await standalone.box('#prompt'), null, 'prompt is not laid out');
    assert.notEqual(state.focusedId, 'first', 'the controls module ran and focused the first field');
    assert.deepEqual(standalone.errors, []);
  } finally {
    await standalone.close();
  }
});
