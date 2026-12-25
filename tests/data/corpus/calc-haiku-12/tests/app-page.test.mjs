import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { openPage } from './helpers/browser.mjs';

const projectRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');

// Opens a fresh page, runs the body, asserts no page errors, and always closes the page.
async function withPage(body) {
  const page = await openPage({ path: '/index.html' });
  try {
    await body(page);
    assert.deepEqual(page.errors, []);
  } finally {
    await page.close();
  }
}

async function value(page, id) {
  return page.eval(`document.getElementById(${JSON.stringify(id)}).value`);
}

async function readResult(page) {
  return page.eval(`document.getElementById('result').textContent`);
}

async function press(page, selector) {
  await page.move(selector);
  await page.click(selector);
}

async function enter(page, a, b) {
  await page.fill('#operand-a', a);
  await page.fill('#operand-b', b);
}

// Empties an input: fill with '' may only select, so fall back to select-all and Backspace.
async function clearInput(page, id) {
  await page.fill(`#${id}`, '');
  if ((await value(page, id)) !== '') {
    await page.press('Control+a');
    await page.press('Backspace');
  }
  assert.equal(await value(page, id), '');
}

async function expectResult(page, text) {
  await page
    .waitFor(`document.getElementById('result').textContent === ${JSON.stringify(text)}`, { timeout: 3000 })
    .catch(() => {});
  assert.equal(await readResult(page), text);
}

test('starts with both inputs and the result empty', async () => {
  // intent: guard: an empty page is what a stub also shows, so this passes before the code exists
  await withPage(async (page) => {
    assert.equal(await value(page, 'operand-a'), '');
    assert.equal(await value(page, 'operand-b'), '');
    assert.equal(await readResult(page), '');
  });
});

test('times shows the product of 6 and 3', async () => {
  await withPage(async (page) => {
    await enter(page, '6', '3');
    await press(page, '#op-times');
    await expectResult(page, '18');
  });
});

test('plus, minus and divide each replace the previous result', async () => {
  await withPage(async (page) => {
    await enter(page, '6', '3');
    await press(page, '#op-plus');
    await expectResult(page, '9');
    await press(page, '#op-minus');
    await expectResult(page, '3');
    await press(page, '#op-divide');
    await expectResult(page, '2');
  });
});

test('dividing 5 by 0 shows the divide-by-zero message', async () => {
  await withPage(async (page) => {
    await enter(page, '5', '0');
    await press(page, '#op-divide');
    await expectResult(page, 'cannot divide by zero');
  });
});

test('dividing 5 by -0 shows the divide-by-zero message', async () => {
  await withPage(async (page) => {
    await enter(page, '5', '-0');
    await press(page, '#op-divide');
    await expectResult(page, 'cannot divide by zero');
  });
});

test('after a divide-by-zero, dividing 5 by 4 gives 1.25 with no message left', async () => {
  await withPage(async (page) => {
    await enter(page, '5', '0');
    await press(page, '#op-divide');
    await expectResult(page, 'cannot divide by zero');
    await page.fill('#operand-b', '4');
    await press(page, '#op-divide');
    await expectResult(page, '1.25');
    assert.ok(!(await readResult(page)).includes('cannot'));
  });
});

test('with the first number cleared every operator gives an empty result, never NaN', async () => {
  await withPage(async (page) => {
    await enter(page, '6', '3');
    // A real result first, so the clearing below is seen to replace something.
    await press(page, '#op-times');
    await expectResult(page, '18');
    await clearInput(page, 'operand-a');
    for (const id of ['#op-plus', '#op-minus', '#op-times', '#op-divide']) {
      await press(page, id);
      await expectResult(page, '');
      assert.ok(!(await readResult(page)).includes('NaN'));
    }
  });
});

test('pressing all four operator buttons raises no page errors', async () => {
  await withPage(async (page) => {
    await enter(page, '6', '3');
    for (const id of ['#op-plus', '#op-minus', '#op-times', '#op-divide']) {
      await press(page, id);
    }
  });
});

test('each input is labelled, the labels match the aria-labels and are on screen', async () => {
  await withPage(async (page) => {
    assert.equal(
      await page.eval(`document.getElementById('operand-a').labels[0].textContent.trim()`),
      'First number',
    );
    assert.equal(
      await page.eval(`document.getElementById('operand-a').getAttribute('aria-label')`),
      'First number',
    );
    assert.equal(
      await page.eval(`document.getElementById('operand-b').labels[0].textContent.trim()`),
      'Second number',
    );
    assert.equal(
      await page.eval(`document.getElementById('operand-b').getAttribute('aria-label')`),
      'Second number',
    );
    assert.notEqual(await page.box('label[for="operand-a"]'), null);
    assert.notEqual(await page.box('label[for="operand-b"]'), null);
  });
});

test('reload clears both inputs and the result', async () => {
  await withPage(async (page) => {
    await enter(page, '6', '3');
    await press(page, '#op-times');
    await expectResult(page, '18');
    await page.reload();
    await page.waitFor(`document.readyState === 'complete'`);
    assert.equal(await value(page, 'operand-a'), '');
    assert.equal(await value(page, 'operand-b'), '');
    assert.equal(await readResult(page), '');
  });
});

test('app-page.js contains no Number( call', () => {
  // intent: guard: the stub module also lacks Number(, so this passes before the code exists
  const src = readFileSync(path.join(projectRoot, 'src', 'app-page.js'), 'utf8');
  assert.ok(!src.includes('Number('));
});

test('index.html has no on* event attributes', () => {
  // intent: guard: a page with no inline handlers passes before the code exists
  const html = readFileSync(path.join(projectRoot, 'index.html'), 'utf8');
  const tags = html.match(/<[^>]*>/g) ?? [];
  for (const tag of tags) {
    assert.ok(!/\son[a-z]+\s*=/i.test(tag), `inline handler in ${tag}`);
  }
});

test('index.html refers to no external URL', () => {
  // intent: guard: a page with no links to other hosts passes before the code exists
  const html = readFileSync(path.join(projectRoot, 'index.html'), 'utf8');
  assert.ok(!/(?:https?:)?\/\/[\w-]+(\.[\w-]+)+/i.test(html));
});

