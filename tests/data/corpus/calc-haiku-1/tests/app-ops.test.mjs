import { test } from 'node:test';
import assert from 'node:assert/strict';
import { add, subtract, multiply, divide } from '../src/app-ops.js';

// Checks that a non-whole number is within a tolerance of the expected value.
function near(got, want, eps = 1e-9) {
  assert.ok(
    typeof got === 'number' && Math.abs(got - want) < eps,
    `expected a number near ${want}, got ${got}`,
  );
}

test('add returns the sum of two whole numbers', () => {
  assert.strictEqual(add(2, 3), 5);
  assert.strictEqual(add(-4, 9), 5);
  assert.strictEqual(add(-4, -6), -10);
});

test('add returns the raw floating-point sum without rounding', () => {
  const got = add(0.1, 0.2);
  near(got, 0.30000000000000004, 1e-17);
  assert.notStrictEqual(got, 0.3);
});

test('subtract returns the difference of two whole numbers', () => {
  assert.strictEqual(subtract(5, 2), 3);
  assert.strictEqual(subtract(2, 5), -3);
  assert.strictEqual(subtract(-4, -6), 2);
});

test('multiply returns the product of two whole numbers', () => {
  assert.strictEqual(multiply(-4, 3), -12);
  assert.strictEqual(multiply(6, 7), 42);
  assert.strictEqual(multiply(-2, -5), 10);
});

test('divide by zero returns the error object with no value key', () => {
  assert.deepStrictEqual(divide(7, 0), { ok: false, error: 'cannot divide by zero' });
});

test('divide by negative zero returns the same error object', () => {
  assert.deepStrictEqual(divide(7, -0), { ok: false, error: 'cannot divide by zero' });
});

test('divide by 0.0 returns the same error object', () => {
  assert.deepStrictEqual(divide(7, 0.0), { ok: false, error: 'cannot divide by zero' });
});

test('divide by zero is an error for a negative dividend too', () => {
  assert.deepStrictEqual(divide(-7, 0), { ok: false, error: 'cannot divide by zero' });
});

test('divide zero by zero is the zero-divisor error', () => {
  assert.deepStrictEqual(divide(0, 0), { ok: false, error: 'cannot divide by zero' });
});

test('divide returns a non-whole quotient as a value', () => {
  const r = divide(7, 2);
  assert.equal(r.ok, true);
  assert.deepStrictEqual(Object.keys(r).sort(), ['ok', 'value']);
  near(r.value, 3.5);
});

test('divide returns a whole quotient as a value', () => {
  assert.deepStrictEqual(divide(-6, -3), { ok: true, value: 2 });
});

test('divide with a negative-zero dividend returns +0, not -0', () => {
  const r = divide(-0, 5);
  assert.deepStrictEqual(r, { ok: true, value: 0 });
  assert.equal(Object.is(r.value, 0), true);
});

test('divide with a positive-zero dividend returns +0', () => {
  const r = divide(0, 5);
  assert.deepStrictEqual(r, { ok: true, value: 0 });
  assert.equal(Object.is(r.value, 0), true);
});

test('divide with a negative-zero dividend and negative divisor returns +0, not -0', () => {
  const r = divide(-0, -5);
  assert.deepStrictEqual(r, { ok: true, value: 0 });
  assert.equal(Object.is(r.value, 0), true);
});
