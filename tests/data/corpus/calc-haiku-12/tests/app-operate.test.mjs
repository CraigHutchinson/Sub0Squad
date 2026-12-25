import { test } from 'node:test';
import assert from 'node:assert/strict';
import { runOperation } from '../src/app-operate.js';

test('plus, minus, times and divide of 6 and 3 give their results as text', () => {
  assert.equal(runOperation('plus', 6, 3), '9');
  assert.equal(runOperation('minus', 6, 3), '3');
  assert.equal(runOperation('times', 6, 3), '18');
  assert.equal(runOperation('divide', 6, 3), '2');
});

test('divide by zero gives exactly the divide-by-zero text', () => {
  assert.equal(runOperation('divide', 5, 0), 'cannot divide by zero');
});

test('divide by negative zero gives exactly the divide-by-zero text', () => {
  assert.equal(runOperation('divide', 5, -0), 'cannot divide by zero');
});

test('times by zero gives the text 0', () => {
  assert.equal(runOperation('times', 5, 0), '0');
});

test('plus of 0.1 and 0.2 keeps the full floating-point result, not rounded', () => {
  assert.equal(runOperation('plus', 0.1, 0.2), '0.30000000000000004');
});

test('divide of 5 by 4 gives 1.25 within a tolerance', () => {
  const got = Number(runOperation('divide', 5, 4));
  assert.ok(Math.abs(got - 1.25) < 1e-9, `expected 1.25, got ${got}`);
});

test('an unknown operator throws an Error with message unknown operator', () => {
  assert.throws(
    () => runOperation('modulo', 6, 3),
    (err) => err instanceof Error && err.message === 'unknown operator',
  );
});
