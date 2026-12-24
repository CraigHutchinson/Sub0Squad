import { test } from 'node:test';
import assert from 'node:assert/strict';
import { add, subtract, multiply, divide } from '../src/app-arith.js';

// Non-whole results are compared within a tolerance, never with strictEqual.
const TOLERANCE = 1e-9;

function assertNear(got, want) {
  assert.equal(typeof got, 'number');
  assert.ok(Math.abs(got - want) < TOLERANCE, `expected ${want}, got ${got}`);
}

test('add: positive whole numbers', () => {
  assert.equal(add(2, 3), 5);
});

test('add: two negatives', () => {
  assert.equal(add(-4, -6), -10);
});

test('add: negative plus positive', () => {
  assert.equal(add(-4, 9), 5);
});

test('add: decimals', () => {
  assertNear(add(0.1, 0.2), 0.3);
});

test('add: negative decimal plus positive decimal', () => {
  assertNear(add(-1.5, 0.25), -1.25);
});

test('subtract: worked example 3 - 5 is -2', () => {
  assert.equal(subtract(3, 5), -2);
});

test('subtract: positive whole numbers', () => {
  assert.equal(subtract(10, 4), 6);
});

test('subtract: two negatives', () => {
  assert.equal(subtract(-3, -8), 5);
});

test('subtract: negative minus positive', () => {
  assert.equal(subtract(-2, 6), -8);
});

test('subtract: decimals', () => {
  assertNear(subtract(2.5, 0.75), 1.75);
});

test('subtract: decimal result below one', () => {
  assertNear(subtract(1, 0.4), 0.6);
});

test('multiply: worked example -4 * 2.5 is -10', () => {
  assert.equal(multiply(-4, 2.5), -10);
});

test('multiply: positive whole numbers', () => {
  assert.equal(multiply(3, 6), 18);
});

test('multiply: two negatives', () => {
  assert.equal(multiply(-3, -7), 21);
});

test('multiply: decimals', () => {
  assertNear(multiply(1.5, 1.5), 2.25);
});

test('multiply: decimal times whole number', () => {
  assertNear(multiply(0.1, 3), 0.3);
});

test('multiply: negative times decimal', () => {
  assertNear(multiply(-2, 0.5), -1);
});

test('divide: worked example 1 / 4 is 0.25', () => {
  assertNear(divide(1, 4), 0.25);
});

test('divide: positive decimal result', () => {
  assertNear(divide(10, 4), 2.5);
});

test('divide: negative dividend, whole result', () => {
  assert.equal(divide(-9, 3), -3);
});

test('divide: negative divisor, whole result', () => {
  assert.equal(divide(9, -3), -3);
});

test('divide: repeating decimal result', () => {
  assertNear(divide(1, 3), 1 / 3);
});

test('divide: decimal dividend and divisor', () => {
  assertNear(divide(0.9, 0.3), 3);
});

test('divide: zero dividend gives 0', () => {
  // intent: guard: the stub also returns 0 here, so this holds before the fix too.
  assert.equal(divide(0, 7), 0);
});

test('divide: positive dividend by zero is null', () => {
  assert.strictEqual(divide(5, 0), null);
});

test('divide: negative dividend by zero is null', () => {
  assert.strictEqual(divide(-3, 0), null);
});

test('divide: zero dividend by zero is null', () => {
  assert.strictEqual(divide(0, 0), null);
});
