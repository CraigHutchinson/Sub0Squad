import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { openPage } from './helpers/browser.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const rootDir = path.resolve(__dirname, '..');

let page;
before(async () => {
  page = await openPage();
});
after(() => page.close());

/* ---- HTML structure ---- */

test('index.html contains all required element ids', async () => {
  const html = readFileSync(path.join(rootDir, 'index.html'), 'utf8');
  const requiredIds = [
    'operand-a',
    'operand-b',
    'btn-add',
    'btn-subtract',
    'btn-multiply',
    'btn-divide',
    'result'
  ];
  for (const id of requiredIds) {
    assert.ok(
      html.includes(`id="${id}"`) || html.includes(`id='${id}'`),
      `index.html must contain an element with id="${id}"`
    );
  }
});

test('index.html has two number inputs and four buttons and one output', async () => {
  const html = readFileSync(path.join(rootDir, 'index.html'), 'utf8');
  // Two <input type="number"> elements
  const inputMatches = html.match(/<input[^>]*type=["']number["'][^>]*>/gi);
  assert.ok(inputMatches, 'index.html must have at least one input[type=number]');
  assert.equal(inputMatches.length, 2, 'index.html must have exactly two input[type=number] elements');

  // Four <button> elements
  const buttonMatches = html.match(/<button[^>]*>/gi);
  assert.ok(buttonMatches, 'index.html must have at least one button');
  assert.equal(buttonMatches.length, 4, 'index.html must have exactly four buttons');

  // One <output> element
  const outputMatches = html.match(/<output[^>]*>/gi);
  assert.ok(outputMatches, 'index.html must have an output element');
  assert.equal(outputMatches.length, 1, 'index.html must have exactly one output element');
});

/* ---- CSS linkage ---- */

test('style.css is linked via link rel stylesheet and no inline styles exist', async () => {
  const html = readFileSync(path.join(rootDir, 'index.html'), 'utf8');
  assert.ok(
    /<link[^>]*rel=["']stylesheet["'][^>]*href=["']style\.css["'][^>]*>/.test(html) ||
    /<link[^>]*href=["']style\.css["'][^>]*rel=["']stylesheet["'][^>]*>/.test(html),
    'index.html must link style.css via <link rel="stylesheet">'
  );
  assert.ok(
    !/\bstyle\s*=\s*["']/i.test(html),
    'index.html must not contain any inline style attributes'
  );
});

/* ---- Arithmetic operations via DOM ---- */

test('clicking btn-add with operand-a=3 and operand-b=4 sets result to 7', async () => {
  await page.fill('#operand-a', '3');
  await page.fill('#operand-b', '4');
  await page.click('#btn-add');
  const text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, '7');
});

test('clicking btn-subtract with operand-a=10 and operand-b=3 sets result to 7', async () => {
  await page.fill('#operand-a', '10');
  await page.fill('#operand-b', '3');
  await page.click('#btn-subtract');
  const text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, '7');
});

test('clicking btn-multiply with operand-a=6 and operand-b=7 sets result to 42', async () => {
  await page.fill('#operand-a', '6');
  await page.fill('#operand-b', '7');
  await page.click('#btn-multiply');
  const text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, '42');
});

test('clicking btn-divide with operand-a=15 and operand-b=3 sets result to 5', async () => {
  await page.fill('#operand-a', '15');
  await page.fill('#operand-b', '3');
  await page.click('#btn-divide');
  const text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, '5');
});

/* ---- Division by zero ---- */

test('clicking btn-divide with operand-a=5 and operand-b=0 shows cannot divide by zero', async () => {
  await page.fill('#operand-a', '5');
  await page.fill('#operand-b', '0');
  await page.click('#btn-divide');
  const text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, 'cannot divide by zero');
});

/* ---- Input event clears result ---- */

test('firing an input event on operand-a clears result textContent to empty string', async () => {
  // First produce a result
  await page.fill('#operand-a', '3');
  await page.fill('#operand-b', '4');
  await page.click('#btn-add');
  let text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, '7', 'precondition: result should show 7');

  // Fire input event on operand-a
  await page.eval(() => {
    document.getElementById('operand-a').dispatchEvent(new Event('input'));
  });
  text = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(text, '', 'result should be cleared after input event on operand-a');
});

/* ---- Empty inputs produce no calculation ---- */

test('with empty inputs clicking any button leaves result textContent empty', async () => {
  // Clear both inputs
  await page.fill('#operand-a', '');
  await page.fill('#operand-b', '');

  // Click each button and verify result stays empty
  const buttons = ['#btn-add', '#btn-subtract', '#btn-multiply', '#btn-divide'];
  for (const sel of buttons) {
    await page.click(sel);
    const text = await page.eval(() => document.getElementById('result').textContent);
    assert.equal(text, '', `result should remain empty after clicking ${sel} with empty inputs`);
  }
});

/* ---- No console errors ---- */

test('page loads without console errors', async () => {
  assert.deepEqual(page.errors, [], 'page should have no console errors or exceptions');
});
