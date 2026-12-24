import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import net from 'node:net';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { openPage } from './helpers/browser.mjs';

const projectRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');

// Asks the OS for a free TCP port on the loopback interface.
function freePort() {
  return new Promise((resolve, reject) => {
    const srv = net.createServer();
    srv.on('error', reject);
    srv.listen(0, '127.0.0.1', () => {
      const { port } = srv.address();
      srv.close(() => resolve(port));
    });
  });
}

// Polls the base URL until it answers, or fails after 5 seconds.
// Gives up at once if serve.mjs has already exited.
async function waitForServer(base, child) {
  const deadline = Date.now() + 5000;
  for (;;) {
    if (child.exitCode !== null) {
      throw new Error(`serve.mjs exited with code ${child.exitCode} before answering`);
    }
    try {
      const res = await fetch(base);
      await res.arrayBuffer();
      return;
    } catch (err) {
      if (Date.now() > deadline) {
        throw new Error(`serve.mjs did not answer at ${base} within 5s: ${err.message}`);
      }
      await new Promise((resolve) => setTimeout(resolve, 50));
    }
  }
}

// Starts serve.mjs on a free port, runs fn with its base URL, and kills the
// child in the finally block so it dies even when an assertion fails.
async function withServer(fn) {
  const port = await freePort();
  const child = spawn(process.execPath, ['serve.mjs', String(port)], {
    cwd: projectRoot,
    stdio: 'ignore',
  });
  try {
    const base = `http://127.0.0.1:${port}/`;
    await waitForServer(base, child);
    return await fn(base);
  } finally {
    child.kill();
  }
}

// Opens the calculator page from the served base URL, waits until the
// operator buttons exist, runs fn with the page, and closes it in finally.
function withCalcPage(fn) {
  return withServer(async (base) => {
    const page = await openPage({ url: base });
    try {
      await page.waitFor(
        "document.querySelector('[data-op=plus]') !== null && document.getElementById('result') !== null",
        { timeout: 5000 },
      );
      return await fn(page);
    } finally {
      await page.close();
    }
  });
}

// Puts `value` into the input `id` and dispatches an 'input' event.
async function setField(page, id, value) {
  await page.eval(
    `(() => {
      const el = document.getElementById(${JSON.stringify(id)});
      el.value = ${JSON.stringify(value)};
      el.dispatchEvent(new Event('input', { bubbles: true }));
    })()`,
  );
}

// The text currently shown in the result line (null when the element is missing).
async function text(page, id) {
  return page.eval(
    `(() => { const el = document.getElementById(${JSON.stringify(id)}); return el ? el.textContent : null; })()`,
  );
}

// DOM-clicks the operator button for `op` (so event.currentTarget is the
// button), then returns the result text. The click is synchronous, so the
// text is read straight after it.
async function click(page, op) {
  await page.eval(
    `document.querySelector('[data-op=' + ${JSON.stringify(op)} + ']').click()`,
  );
  return text(page, 'result');
}

// The page's collected console errors; empty when there are none.
function consoleErrors(page) {
  return page.errors;
}

// intent: guard: the head markup is static; it does not depend on app-page.js
test('the head declares the icon and the stylesheet', async () => {
  await withCalcPage(async (page) => {
    const head = await page.eval(() => ({
      icon: document.querySelector('head link[rel="icon"]')?.getAttribute('href') ?? null,
      css: document.querySelector('head link[rel="stylesheet"]')?.getAttribute('href') ?? null,
    }));
    assert.deepEqual(head, { icon: 'data:,', css: 'css/style.css' });
  });
});

// intent: guard: a static file served by serve.mjs; it does not depend on app-page.js
test('the stylesheet at the base URL plus css/style.css is served with status 200', async () => {
  await withServer(async (base) => {
    const res = await fetch(new URL('css/style.css', base));
    await res.arrayBuffer();
    assert.equal(res.status, 200);
  });
});

// intent: guard: the script markup is static; it does not depend on app-page.js
test('the only script element is the module src/app-page.js', async () => {
  await withCalcPage(async (page) => {
    const scripts = await page.eval(() =>
      [...document.querySelectorAll('script')].map((s) => ({
        src: s.getAttribute('src'),
        type: s.getAttribute('type'),
      })),
    );
    assert.deepEqual(scripts, [{ src: 'src/app-page.js', type: 'module' }]);
  });
});

// intent: guard: the labels are static markup; they do not depend on app-page.js
test('inputs a and b each have a visible label', async () => {
  await withCalcPage(async (page) => {
    for (const id of ['a', 'b']) {
      const label = await page.eval(
        `(() => { const l = document.querySelector('label[for="${id}"]'); return l ? l.textContent.trim() : ''; })()`,
      );
      assert.notEqual(label, '', `input ${id} has no label text`);
      const box = await page.box(`label[for="${id}"]`);
      assert.notEqual(box, null, `label for ${id} is not laid out on screen`);
    }
  });
});

// intent: guard: the result markup is static; it does not depend on app-page.js
test('the result element has aria-live polite', async () => {
  await withCalcPage(async (page) => {
    const live = await page.eval(
      () => document.getElementById('result')?.getAttribute('aria-live') ?? null,
    );
    assert.equal(live, 'polite');
  });
});

// intent: guard: the load state is empty when app-page.js does nothing on load
test('on load the result is empty and there are no console errors', async () => {
  await withCalcPage(async (page) => {
    assert.equal(await text(page, 'result'), '');
    assert.deepEqual(consoleErrors(page), []);
  });
});

test('times shows 18 for 6 and 3', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '6');
    await setField(page, 'b', '3');
    assert.equal(await click(page, 'times'), '18');
  });
});

test('plus, minus and divide show 9, 3 and 2 in turn for 6 and 3', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '6');
    await setField(page, 'b', '3');
    assert.equal(await click(page, 'plus'), '9');
    assert.equal(await click(page, 'minus'), '3');
    assert.equal(await click(page, 'divide'), '2');
  });
});

test('divide by zero shows exactly "cannot divide by zero"', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '5');
    await setField(page, 'b', '0');
    assert.equal(await click(page, 'divide'), 'cannot divide by zero');
  });
});

test('divide by negative zero shows exactly "cannot divide by zero"', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '5');
    await setField(page, 'b', '-0');
    assert.equal(await click(page, 'divide'), 'cannot divide by zero');
  });
});

test('zero divided by 4 shows 0', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '0');
    await setField(page, 'b', '4');
    assert.equal(await click(page, 'divide'), '0');
  });
});

test('overflow to Infinity shows "please enter two numbers", not "Infinity"', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '1e308');
    await setField(page, 'b', '10');
    const got = await click(page, 'times');
    assert.equal(got, 'please enter two numbers');
    assert.notEqual(got, 'Infinity');
  });
});

test('after a divide error, a new plus replaces the old text', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '5');
    await setField(page, 'b', '0');
    assert.equal(await click(page, 'divide'), 'cannot divide by zero');
    await setField(page, 'a', '2');
    await setField(page, 'b', '3');
    assert.equal(await click(page, 'plus'), '5');
  });
});

test('an empty first number shows "please enter two numbers", not the divide-by-zero text', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '');
    await setField(page, 'b', '3');
    const got = await click(page, 'plus');
    assert.equal(got, 'please enter two numbers');
    assert.notEqual(got, 'cannot divide by zero');
  });
});

test('the full click sequence raises no console errors', async () => {
  await withCalcPage(async (page) => {
    await setField(page, 'a', '6');
    await setField(page, 'b', '3');
    assert.equal(await click(page, 'plus'), '9');
    assert.equal(await click(page, 'minus'), '3');
    assert.equal(await click(page, 'times'), '18');
    assert.equal(await click(page, 'divide'), '2');
    await setField(page, 'b', '0');
    assert.equal(await click(page, 'divide'), 'cannot divide by zero');
    await setField(page, 'a', '1e308');
    await setField(page, 'b', '10');
    assert.equal(await click(page, 'times'), 'please enter two numbers');
    assert.deepEqual(consoleErrors(page), []);
  });
});
