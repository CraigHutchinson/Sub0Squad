import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

let page;

before(async () => {
  page = await openPage();
});

after(() => page.close());

test('page loads with empty #result text', async () => {
  const resultText = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(resultText, '');
});

test('div#result has aria-live="polite" attribute', async () => {
  const ariaLive = await page.eval(() => document.getElementById('result').getAttribute('aria-live'));
  assert.equal(ariaLive, 'polite');
});

test('inputs have visible labels associated via for/id', async () => {
  const labelA = await page.eval(() => {
    const lbl = document.querySelector('label[for="operand-a"]');
    return lbl ? lbl.textContent.trim() : null;
  });
  const labelB = await page.eval(() => {
    const lbl = document.querySelector('label[for="operand-b"]');
    return lbl ? lbl.textContent.trim() : null;
  });
  assert.ok(labelA && labelA.length > 0, 'operand-a must have a visible label');
  assert.ok(labelB && labelB.length > 0, 'operand-b must have a visible label');
});

test('all four operation buttons exist', async () => {
  for (const id of ['btn-plus', 'btn-minus', 'btn-times', 'btn-divide']) {
    const exists = await page.eval((sel) => !!document.getElementById(sel), id);
    assert.ok(exists, `button#${id} must exist`);
  }
});

test('10 + 3 equals 13', async () => {
  await page.fill('#operand-a', '10');
  await page.fill('#operand-b', '3');
  await page.click('#btn-plus');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, '13');
});

test('10 - 3 equals 7', async () => {
  await page.fill('#operand-a', '10');
  await page.fill('#operand-b', '3');
  await page.click('#btn-minus');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, '7');
});

test('4 × 5 equals 20', async () => {
  await page.fill('#operand-a', '4');
  await page.fill('#operand-b', '5');
  await page.click('#btn-times');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, '20');
});

test('10 ÷ 3 is approximately 3.3333333333333335', async () => {
  await page.fill('#operand-a', '10');
  await page.fill('#operand-b', '3');
  await page.click('#btn-divide');
  const result = await page.eval(() => Number(document.getElementById('result').textContent));
  assert.ok(Math.abs(result - 3.3333333333333335) < 1e-9, `expected ~3.3333333333333335 but got ${result}`);
});

test('5 ÷ 0 shows "cannot divide by zero"', async () => {
  await page.fill('#operand-a', '5');
  await page.fill('#operand-b', '0');
  await page.click('#btn-divide');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, 'cannot divide by zero');
});

test('empty operand-a produces "invalid input"', async () => {
  await page.fill('#operand-a', '');
  await page.fill('#operand-b', '3');
  await page.click('#btn-plus');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, 'invalid input');
});

test('empty operand-b produces "invalid input"', async () => {
  await page.fill('#operand-a', '10');
  await page.fill('#operand-b', '');
  await page.click('#btn-plus');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, 'invalid input');
});

test('both operands empty produces "invalid input"', async () => {
  await page.fill('#operand-a', '');
  await page.fill('#operand-b', '');
  await page.click('#btn-minus');
  const result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, 'invalid input');
});

test('changing inputs and clicking different button updates result immediately (no stale value)', async () => {
  // First produce a known result
  await page.fill('#operand-a', '10');
  await page.fill('#operand-b', '3');
  await page.click('#btn-plus');
  let result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, '13');

  // Change inputs and click a different button
  await page.fill('#operand-a', '4');
  await page.fill('#operand-b', '5');
  await page.click('#btn-times');
  result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, '20');
});

test('after "cannot divide by zero", changing divisor to 2 replaces error with numeric result', async () => {
  // Produce the error first
  await page.fill('#operand-a', '5');
  await page.fill('#operand-b', '0');
  await page.click('#btn-divide');
  let result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, 'cannot divide by zero');

  // Fix the divisor and recalculate
  await page.fill('#operand-b', '2');
  await page.click('#btn-divide');
  result = await page.eval(() => document.getElementById('result').textContent);
  assert.equal(result, '2.5');
});

test('zero uncaught page errors and console errors during load and all interactions', async () => {
  // Verify that loading the page itself produced no errors
  assert.deepEqual(page.errors, [], 'there should be no uncaught page or console errors after load');

  // Perform a full round of operations to exercise the page
  await page.fill('#operand-a', '7');
  await page.fill('#operand-b', '2');
  await page.click('#btn-plus');
  await page.click('#btn-minus');
  await page.click('#btn-times');
  await page.click('#btn-divide');
  await page.fill('#operand-a', '');
  await page.click('#btn-plus');

  assert.deepEqual(page.errors, [], 'there should be no uncaught page or console errors after interactions');
});
