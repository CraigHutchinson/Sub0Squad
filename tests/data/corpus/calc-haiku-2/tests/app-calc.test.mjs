import { test } from 'node:test';
import assert from 'node:assert/strict';
import { add, subtract, multiply, divide } from '../src/app-calc.js';

const ZERO_DIVISOR_ERROR = { error: 'cannot divide by zero' };

test('add returns { value } with the sum for whole, decimal and negative operands', () => {
  assert.deepStrictEqual(add(6, 3), { value: 9 });
  assert.deepStrictEqual(add(1.5, 2.25), { value: 3.75 });
  assert.deepStrictEqual(add(-4, 2.5), { value: -1.5 });
});

test('subtract returns { value } with the difference, including subtract(3, 6) = { value: -3 }', () => {
  assert.deepStrictEqual(subtract(3, 6), { value: -3 });
  assert.deepStrictEqual(subtract(10.5, 0.25), { value: 10.25 });
  assert.deepStrictEqual(subtract(-2, -7), { value: 5 });
});

test('multiply returns { value } with the product, including multiply(-2.5, 4) = { value: -10 }', () => {
  assert.deepStrictEqual(multiply(-2.5, 4), { value: -10 });
  assert.deepStrictEqual(multiply(3, 7), { value: 21 });
  assert.deepStrictEqual(multiply(0.5, 0.5), { value: 0.25 });
  assert.deepStrictEqual(multiply(-3, -3), { value: 9 });
});

test('divide returns { value } with the quotient, including divide(1, 4) = { value: 0.25 }', () => {
  assert.deepStrictEqual(divide(1, 4), { value: 0.25 });
  assert.deepStrictEqual(divide(6, 3), { value: 2 });
  assert.deepStrictEqual(divide(-9, 3), { value: -3 });
  assert.deepStrictEqual(divide(7.5, 2.5), { value: 3 });
});

test('divide treats a zero dividend as a normal result: divide(0, 5) = { value: 0 }', () => {
  assert.deepStrictEqual(divide(0, 5), { value: 0 });
});

test('divide(6, 0) returns exactly the zero-divisor error object', () => {
  assert.deepStrictEqual(divide(6, 0), ZERO_DIVISOR_ERROR);
});

test('divide(6, -0) returns exactly the zero-divisor error object, since -0 counts as zero', () => {
  assert.deepStrictEqual(divide(6, -0), ZERO_DIVISOR_ERROR);
});

test('divide returns the zero-divisor error for any dividend when the divisor is zero', () => {
  assert.deepStrictEqual(divide(-6, 0), ZERO_DIVISOR_ERROR);
  assert.deepStrictEqual(divide(0, 0), ZERO_DIVISOR_ERROR);
  assert.deepStrictEqual(divide(2.5, 0), ZERO_DIVISOR_ERROR);
});
