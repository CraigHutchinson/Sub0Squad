import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage, withPage } from './helpers/browser.mjs';

const IDS = [
  'a', 'b', 'op-plus', 'op-minus', 'op-times', 'op-divide',
  'result', 'result-echo', 'result-spoken', 'a-error', 'b-error',
];

const OPS = [
  { id: 'op-plus', name: 'plus', text: '+' },
  { id: 'op-minus', name: 'minus', text: '\u2212' },
  { id: 'op-times', name: 'times', text: '\u00D7' },
  { id: 'op-divide', name: 'divide', text: '\u00F7' },
];

const IDLE = 'choose an operation';
const DIVIDE_BY_ZERO = 'Error: cannot divide by zero';

// WCAG 2 relative luminance and contrast ratio.
function channel(v) {
  const c = v / 255;
  return c <= 0.03928 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
}

function luminance([r, g, b]) {
  return 0.2126 * channel(r) + 0.7152 * channel(g) + 0.0722 * channel(b);
}

function contrast(fg, bg) {
  const l1 = luminance(fg);
  const l2 = luminance(bg);
  return (Math.max(l1, l2) + 0.05) / (Math.min(l1, l2) + 0.05);
}

function parseRgb(s) {
  return s.match(/[\d.]+/g).slice(0, 3).map(Number);
}

// The text colour of an element, and the background it is actually shown on:
// the first non-transparent background walking up from the element.
async function paint(p, selector) {
  const raw = await p.eval((sel) => {
    const el = document.querySelector(sel);
    const color = getComputedStyle(el).color;
    let background = null;
    for (let n = el; n && background === null; n = n.parentElement) {
      const c = getComputedStyle(n).backgroundColor;
      const parts = c.match(/[\d.]+/g).map(Number);
      if (parts.length === 3 || parts[3] > 0) background = c;
    }
    return { color, background };
  }, selector);
  assert.ok(raw.background, `no background behind ${selector}`);
  return { text: parseRgb(raw.color), background: parseRgb(raw.background) };
}

async function ready(p) {
  await p.waitFor(() => document.getElementById('result')?.getAttribute('data-state') === 'empty');
}

// Opens index.html with the given prefers-color-scheme in effect.
async function withScheme(scheme, fn) {
  await withPage({ path: 'index.html' }, async (p) => {
    await p.send('Emulation.setEmulatedMedia', {
      features: [{ name: 'prefers-color-scheme', value: scheme }],
    });
    await p.reload();
    await ready(p);
    const matches = await p.eval(
      (s) => matchMedia(`(prefers-color-scheme: ${s})`).matches,
      scheme,
    );
    assert.equal(matches, true, `the ${scheme} scheme is not in effect`);
    await fn(p);
    assert.deepEqual(p.errors, []);
  });
}

async function divideByZero(p) {
  await p.fill('#a', '12');
  await p.fill('#b', '0');
  await p.click('#op-divide');
  await p.waitFor(() => document.getElementById('result').getAttribute('data-state') === 'error');
}

async function pressTimes(p) {
  await p.click('#op-times');
  await p.waitFor(() => document.getElementById('op-times').getAttribute('aria-pressed') === 'true');
}

let page;

before(async () => {
  page = await openPage({ path: 'index.html' });
});

after(() => page?.close());

test('index.html loads with no page errors', async () => {
  assert.deepEqual(page.errors, []);
});

test('head: title Calculator, utf-8 charset, viewport meta and one style element', async () => {
  const head = await page.eval(() => ({
    title: document.title,
    charset: document.characterSet,
    viewport: document.querySelector('meta[name="viewport"]')?.getAttribute('content') ?? '',
    styles: document.head.querySelectorAll('style').length,
  }));
  assert.equal(head.title, 'Calculator');
  assert.equal(head.charset, 'UTF-8');
  assert.ok(head.viewport.includes('width=device-width'), head.viewport);
  assert.ok(head.viewport.includes('initial-scale=1'), head.viewport);
  assert.equal(head.styles, 1);
});

test('every named element exists', async () => {
  const missing = await page.eval((ids) => ids.filter((id) => !document.getElementById(id)), IDS);
  assert.deepEqual(missing, []);
});

test('a and b are number inputs labelled first number and second number', async () => {
  const got = await page.eval(() => ['a', 'b'].map((id) => {
    const input = document.getElementById(id);
    return {
      id,
      type: input.type,
      label: input.labels?.[0]?.textContent.trim() ?? null,
    };
  }));
  assert.deepEqual(got, [
    { id: 'a', type: 'number', label: 'first number' },
    { id: 'b', type: 'number', label: 'second number' },
  ]);
});

test('operator buttons have their names, symbols and start unpressed', async () => {
  const got = await page.eval((ids) => ids.map((id) => {
    const b = document.getElementById(id);
    return {
      id,
      type: b.getAttribute('type'),
      name: b.getAttribute('aria-label'),
      text: b.textContent.trim(),
      pressed: b.getAttribute('aria-pressed'),
    };
  }), OPS.map((o) => o.id));
  const expected = OPS.map((o) => ({
    id: o.id,
    type: 'button',
    name: o.name,
    text: o.text,
    pressed: 'false',
  }));
  assert.deepEqual(got, expected);
});

test('the operator row is a labelled group holding the four buttons in order', async () => {
  const row = await page.eval(() => {
    const ops = document.querySelector('.ops');
    return {
      role: ops.getAttribute('role'),
      label: ops.getAttribute('aria-label'),
      parentIsCard: ops.parentElement.matches('main.card'),
      buttons: [...ops.children].map((e) => e.id),
    };
  });
  assert.deepEqual(row, {
    role: 'group',
    label: 'operation',
    parentIsCard: true,
    buttons: OPS.map((o) => o.id),
  });
});

test('the card holds its parts in the contract order', async () => {
  const order = await page.eval(() => [...document.querySelector('main.card').children].map(
    (e) => e.tagName.toLowerCase()
      + (e.id ? '#' + e.id : '')
      + (e.classList.contains('ops') ? '.ops' : ''),
  ));
  assert.deepEqual(order, [
    'label', 'input#a', 'span#a-error',
    'label', 'input#b', 'span#b-error',
    'div.ops', 'div#result',
  ]);
});

test('the result line is a polite live region that starts empty with the idle text', async () => {
  await ready(page);
  const r = await page.eval(() => {
    const result = document.getElementById('result');
    return {
      live: result.getAttribute('aria-live'),
      state: result.getAttribute('data-state'),
      echo: document.getElementById('result-echo').textContent,
      spoken: document.getElementById('result-spoken').textContent,
      children: [...result.children].map((e) => e.id),
    };
  });
  assert.equal(r.live, 'polite');
  assert.equal(r.state, 'empty');
  assert.equal(r.echo, IDLE);
  assert.equal(r.spoken, IDLE);
  assert.deepEqual(r.children, ['result-echo', 'result-spoken']);
});

test('the spoken copy is visually hidden and the echo is hidden from speech', async () => {
  const hidden = await page.box('#result-spoken');
  assert.ok(
    hidden === null || (hidden.width <= 1 && hidden.height <= 1),
    `spoken copy is ${JSON.stringify(hidden)}`,
  );
  const aria = await page.eval(() => document.getElementById('result-echo').getAttribute('aria-hidden'));
  assert.equal(aria, 'true');
});

test('no element but the visually hidden spoken copy clips its content', async () => {
  const clipped = await page.eval(() => [...document.querySelectorAll('*')]
    .filter((e) => !e.classList.contains('sr-only'))
    .filter((e) => {
      const cs = getComputedStyle(e);
      return cs.overflowX === 'hidden' || cs.overflowY === 'hidden';
    })
    .map((e) => e.tagName.toLowerCase() + (e.id ? '#' + e.id : '')));
  assert.deepEqual(clipped, []);
});

test('the stylesheet sets the sizes and layout the contract asks for', async () => {
  const s = await page.eval(() => {
    const cs = (sel) => getComputedStyle(document.querySelector(sel));
    const body = cs('body');
    const card = cs('.card');
    const ops = cs('.ops');
    const op = cs('#op-plus');
    return {
      htmlBox: cs('html').boxSizing,
      bodyBox: body.boxSizing,
      bodyMargin: [body.marginTop, body.marginRight, body.marginBottom, body.marginLeft].join(' '),
      bodyFontHasSystemUi: body.fontFamily.includes('system-ui'),
      cardBox: card.boxSizing,
      cardMaxWidth: card.maxWidth,
      cardPadding: card.paddingLeft,
      inputFontA: cs('#a').fontSize,
      inputFontB: cs('#b').fontSize,
      opsDisplay: ops.display,
      opsWrap: ops.flexWrap,
      opsGap: ops.columnGap,
      opFontSize: op.fontSize,
      opMinHeight: op.minHeight,
      opMinWidth: op.minWidth,
      opWeightUnpressed: op.fontWeight,
      resultMinHeight: cs('#result').minHeight,
    };
  });
  assert.deepEqual(s, {
    htmlBox: 'border-box',
    bodyBox: 'border-box',
    bodyMargin: '0px 0px 0px 0px',
    bodyFontHasSystemUi: true,
    cardBox: 'border-box',
    cardMaxWidth: '448px',
    cardPadding: '16px',
    inputFontA: '18px',
    inputFontB: '18px',
    opsDisplay: 'flex',
    opsWrap: 'nowrap',
    opsGap: '8px',
    opFontSize: '20px',
    opMinHeight: '44px',
    opMinWidth: '44px',
    opWeightUnpressed: '400',
    resultMinHeight: '40px',
  });
});

test('inputs and the result echo use tabular numerals', async () => {
  const faces = await page.eval(() => ['a', 'b', 'result-echo'].map(
    (id) => getComputedStyle(document.getElementById(id)).fontVariantNumeric,
  ));
  for (const face of faces) {
    assert.ok(face.includes('tabular-nums'), `font-variant-numeric is "${face}"`);
  }
});

test('at 360 px wide the four operator buttons share one row and are at least 44 px square', async () => {
  await withPage({ path: 'index.html', width: 360, height: 740 }, async (p) => {
    await ready(p);
    const boxes = [];
    for (const o of OPS) {
      const b = await p.box('#' + o.id);
      assert.ok(b, `${o.id} has no box`);
      boxes.push({ id: o.id, ...b });
    }
    const tops = boxes.map((b) => b.y);
    const widths = boxes.map((b) => b.width);
    assert.ok(Math.max(...tops) - Math.min(...tops) <= 1, `tops differ: ${tops}`);
    assert.ok(Math.max(...widths) - Math.min(...widths) <= 1, `widths differ: ${widths}`);
    for (const b of boxes) {
      assert.ok(b.width >= 44, `${b.id} is ${b.width} px wide`);
      assert.ok(b.height >= 44, `${b.id} is ${b.height} px tall`);
    }
    assert.deepEqual(p.errors, []);
  });
});

test('at 360 px wide the page does not scroll sideways', async () => {
  await withPage({ path: 'index.html', width: 360, height: 740 }, async (p) => {
    await ready(p);
    const m = await p.eval(() => ({
      scrollWidth: document.documentElement.scrollWidth,
      clientWidth: document.documentElement.clientWidth,
    }));
    assert.ok(m.scrollWidth <= m.clientWidth, `scrollWidth ${m.scrollWidth} > clientWidth ${m.clientWidth}`);
    assert.deepEqual(p.errors, []);
  });
});

test('a 200-character unbroken result stays inside the card at 360 px with no sideways scroll', async () => {
  await withPage({ path: 'index.html', width: 360, height: 740 }, async (p) => {
    await ready(p);
    const long = 'x'.repeat(200);
    await p.eval((text) => {
      document.getElementById('result-echo').textContent = text;
    }, long);
    const echoText = await p.eval(() => document.getElementById('result-echo').textContent);
    assert.equal(echoText.length, 200);

    const echoBox = await p.box('#result-echo');
    const cardBox = await p.box('.card');
    assert.ok(echoBox && cardBox, 'echo or card has no box');
    assert.ok(
      echoBox.width <= cardBox.width + 0.5,
      `echo ${echoBox.width} px is wider than card ${cardBox.width} px`,
    );

    const m = await p.eval(() => {
      const echo = getComputedStyle(document.getElementById('result-echo'));
      const result = getComputedStyle(document.getElementById('result'));
      return {
        echoWrap: echo.overflowWrap,
        resultWrap: result.overflowWrap,
        scrollWidth: document.documentElement.scrollWidth,
        clientWidth: document.documentElement.clientWidth,
      };
    });
    assert.equal(m.echoWrap, 'anywhere');
    assert.equal(m.resultWrap, 'anywhere');
    assert.ok(m.scrollWidth <= m.clientWidth, `scrollWidth ${m.scrollWidth} > clientWidth ${m.clientWidth}`);
    assert.deepEqual(p.errors, []);
  });
});

test('body text is at least 4.5:1 in the light scheme, with the contract colours', async () => {
  await withScheme('light', async (p) => {
    const { text, background } = await paint(p, 'body');
    assert.deepEqual(text, [26, 26, 26]);
    assert.deepEqual(background, [255, 255, 255]);
    const ratio = contrast(text, background);
    assert.ok(ratio >= 4.5, `contrast ${ratio.toFixed(2)}`);
  });
});

test('body text is at least 4.5:1 in the dark scheme, with the contract colours', async () => {
  await withScheme('dark', async (p) => {
    const { text, background } = await paint(p, 'body');
    assert.deepEqual(text, [242, 242, 242]);
    assert.deepEqual(background, [28, 28, 30]);
    const ratio = contrast(text, background);
    assert.ok(ratio >= 4.5, `contrast ${ratio.toFixed(2)}`);
  });
});

test('the dark scheme declares light dark as its colour scheme', async () => {
  await withScheme('dark', async (p) => {
    const cs = await p.eval(() => getComputedStyle(document.documentElement).colorScheme);
    assert.equal(cs, 'light dark');
  });
});

test('the error line is at least 4.5:1 in the light scheme, with the error colour', async () => {
  await withScheme('light', async (p) => {
    await divideByZero(p);
    const echo = await p.eval(() => document.getElementById('result-echo').textContent);
    assert.equal(echo, DIVIDE_BY_ZERO);
    const { text, background } = await paint(p, '#result-echo');
    assert.deepEqual(text, [164, 0, 0]);
    assert.deepEqual(background, [255, 255, 255]);
    const ratio = contrast(text, background);
    assert.ok(ratio >= 4.5, `contrast ${ratio.toFixed(2)}`);
  });
});

test('the error line is at least 4.5:1 in the dark scheme, with the error colour', async () => {
  await withScheme('dark', async (p) => {
    await divideByZero(p);
    const echo = await p.eval(() => document.getElementById('result-echo').textContent);
    assert.equal(echo, DIVIDE_BY_ZERO);
    const { text, background } = await paint(p, '#result-echo');
    assert.deepEqual(text, [255, 138, 128]);
    assert.deepEqual(background, [28, 28, 30]);
    const ratio = contrast(text, background);
    assert.ok(ratio >= 4.5, `contrast ${ratio.toFixed(2)}`);
  });
});

test('the pressed times button is at least 4.5:1 in the light scheme, with the contract colours', async () => {
  await withScheme('light', async (p) => {
    await pressTimes(p);
    const { text, background } = await paint(p, '#op-times');
    assert.deepEqual(text, [255, 255, 255]);
    assert.deepEqual(background, [26, 26, 26]);
    const ratio = contrast(text, background);
    assert.ok(ratio >= 4.5, `contrast ${ratio.toFixed(2)}`);
  });
});

test('the pressed times button is at least 4.5:1 in the dark scheme, with the contract colours', async () => {
  await withScheme('dark', async (p) => {
    await pressTimes(p);
    const { text, background } = await paint(p, '#op-times');
    assert.deepEqual(text, [28, 28, 30]);
    assert.deepEqual(background, [242, 242, 242]);
    const ratio = contrast(text, background);
    assert.ok(ratio >= 4.5, `contrast ${ratio.toFixed(2)}`);
  });
});

test('the pressed operator is shown by weight 700 while the others stay at 400', async () => {
  await withPage({ path: 'index.html' }, async (p) => {
    await ready(p);
    await pressTimes(p);
    const s = await p.eval((ids) => ({
      pressed: ids.map((id) => document.getElementById(id).getAttribute('aria-pressed')),
      weights: ids.map((id) => getComputedStyle(document.getElementById(id)).fontWeight),
    }), OPS.map((o) => o.id));
    assert.deepEqual(s.pressed, ['false', 'false', 'true', 'false']);
    assert.equal(Number(s.weights[2]), 700);
    assert.ok(Number(s.weights[0]) < 600, `unpressed weight ${s.weights[0]}`);
    assert.deepEqual(p.errors, []);
  });
});

test('Tab from load focuses the first number, with a visible focus outline', async () => {
  await withPage({ path: 'index.html' }, async (p) => {
    await p.press('Tab');
    await p.waitFor(() => document.activeElement?.id === 'a');
    const outline = await p.eval(() => getComputedStyle(document.getElementById('a')).outlineStyle);
    assert.notEqual(outline, 'none');
    assert.deepEqual(p.errors, []);
  });
});

test('index.html has exactly one script: a module from ./src/app-controller.js, no inline script', async () => {
  const s = await page.eval(() => {
    const scripts = [...document.querySelectorAll('script')];
    const last = document.body.lastElementChild;
    return {
      count: scripts.length,
      inline: scripts.filter((e) => !e.hasAttribute('src')).length,
      type: scripts[0]?.getAttribute('type') ?? null,
      src: scripts[0]?.getAttribute('src') ?? null,
      lastIsScript: last !== null && last === scripts[0],
    };
  });
  assert.deepEqual(s, {
    count: 1,
    inline: 0,
    type: 'module',
    src: './src/app-controller.js',
    lastIsScript: true,
  });
});

test('standalone.html computes 6 × 7 = 42 with no modules', async () => {
  await withPage({ path: 'standalone.html' }, async (p) => {
    await p.fill('#a', '6');
    await p.fill('#b', '7');
    await p.click('#op-times');
    const expected = '6 \u00D7 7 = 42';
    await p.waitFor((want) => document.getElementById('result-echo').textContent === want, {
      args: [expected],
    });
    const echo = await p.eval(() => document.getElementById('result-echo').textContent);
    assert.equal(echo, expected);
    assert.deepEqual(p.errors, []);
  });
});
