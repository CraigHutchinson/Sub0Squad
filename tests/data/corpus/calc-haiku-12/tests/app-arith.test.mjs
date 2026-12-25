import { test } from 'node:test';
import assert from 'node:assert/strict';
import { add, subtract, multiply, divide } from '../src/app-arith.js';

const TOLERANCE = 1e-9;

function assertClose(got, want) {
  assert.ok(
    typeof got === 'number' && Math.abs(got - want) < TOLERANCE,
    `expected ${want} within ${TOLERANCE}, got ${got}`,
  );
}

test('add returns the sum of two whole numbers', () => {
  assert.equal(add(6, 3), 9);
});

test('add returns the sum when an operand is fractional', () => {
  assertClose(add(0.1, 0.2), 0.3);
});

test('add returns a negative sum for a negative operand', () => {
  assert.equal(add(-2, 5), 3);
  assert.equal(add(2, -7), -5);
});

test('subtract returns the difference of two whole numbers', () => {
  assert.equal(subtract(6, 3), 3);
});

test('subtract returns a negative difference when the subtrahend is larger', () => {
  assert.equal(subtract(1, 4), -3);
});

test('subtract handles a negative operand', () => {
  assert.equal(subtract(-2, -5), 3);
  assert.equal(subtract(4, -1), 5);
});

test('multiply returns the product of two whole numbers', () => {
  assert.equal(multiply(6, 3), 18);
});

test('multiply returns a fractional product for fractional operands', () => {
  assertClose(multiply(0.5, 0.5), 0.25);
});

test('multiply returns a negative product for a negative operand', () => {
  assert.equal(multiply(-6, 3), -18);
  assert.equal(multiply(-6, -3), 18);
});

test('divide returns the quotient of two whole numbers', () => {
  assert.equal(divide(6, 3), 2);
});

test('divide returns a non-whole quotient within tolerance', () => {
  assertClose(divide(1, 4), 0.25);
});

test('divide returns a negative quotient for a negative operand', () => {
  assert.equal(divide(-6, 3), -2);
  assert.equal(divide(6, -3), -2);
});

test('divide returns null when the divisor is zero', () => {
  // intent: guard: stub returns null for divide
  assert.equal(divide(5, 0), null);
});

test('divide returns null when the divisor is negative zero', () => {
  // intent: guard: stub returns null for divide
  assert.equal(divide(5, -0), null);
});
