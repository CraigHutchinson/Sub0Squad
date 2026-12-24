import { test } from 'node:test';
import assert from 'node:assert/strict';
import {
  add,
  subtract,
  multiply,
  divide,
  compute,
  operations,
  DivideByZeroError,
} from '../src/app-arith.js';

// Runs fn and returns the error it throws. Fails the test if nothing is thrown.
function thrown(fn) {
  try {
    fn();
  } catch (err) {
    return err;
  }
  assert.fail('expected the call to throw, but it returned normally');
}

test('add returns the sum of two numbers', () => {
  assert.equal(add(2, 3), 5);
});

test('add handles negative operands', () => {
  assert.equal(add(-4, 10), 6);
});

test('subtract returns the first minus the second', () => {
  assert.equal(subtract(5, 7), -2);
});

test('subtract of a number from itself is zero', () => {
  assert.equal(subtract(9, 9), 0);
});

test('multiply returns the product of two numbers', () => {
  assert.equal(multiply(6, 3), 18);
});

test('multiply handles a negative operand', () => {
  assert.equal(multiply(-3, 4), -12);
});

test('divide returns the quotient when the divisor is not zero', () => {
  assert.equal(divide(6, 3), 2);
});

test('divide of zero by a non-zero number is zero', () => {
  assert.equal(divide(0, 5), 0);
});

test('divide handles a negative dividend', () => {
  assert.equal(divide(-12, 4), -3);
});

test('divide by zero throws DivideByZeroError with the exact message', () => {
  const err = thrown(() => divide(5, 0));
  assert.ok(err instanceof DivideByZeroError);
  assert.ok(err instanceof Error);
  assert.equal(err.name, 'DivideByZeroError');
  assert.equal(err.message, 'cannot divide by zero');
});

test('divide by negative zero also throws DivideByZeroError', () => {
  const err = thrown(() => divide(5, -0));
  assert.ok(err instanceof DivideByZeroError);
  assert.equal(err.name, 'DivideByZeroError');
  assert.equal(err.message, 'cannot divide by zero');
});

test('DivideByZeroError is the error class thrown by divide', () => {
  assert.throws(() => divide(1, 0), DivideByZeroError);
});

test('compute add returns the same result as add', () => {
  assert.equal(compute('add', 9, 3), 12);
  assert.equal(compute('add', 9, 3), add(9, 3));
});

test('compute subtract returns the same result as subtract', () => {
  assert.equal(compute('subtract', 5, 7), -2);
  assert.equal(compute('subtract', 5, 7), subtract(5, 7));
});

test('compute multiply returns the same result as multiply', () => {
  assert.equal(compute('multiply', 9, 3), 27);
  assert.equal(compute('multiply', 9, 3), multiply(9, 3));
});

test('compute divide returns the same result as divide', () => {
  assert.equal(compute('divide', 9, 3), 3);
  assert.equal(compute('divide', 9, 3), divide(9, 3));
});

test('compute divide propagates DivideByZeroError for a zero divisor', () => {
  const err = thrown(() => compute('divide', 5, 0));
  assert.ok(err instanceof DivideByZeroError);
  assert.equal(err.message, 'cannot divide by zero');
});

test('compute throws TypeError for an unknown operation name', () => {
  assert.throws(() => compute('power', 1, 2), TypeError);
});

test('compute throws TypeError for an operation name with different case', () => {
  assert.throws(() => compute('Add', 1, 2), TypeError);
});

test('compute throws TypeError for non-string operation values', () => {
  assert.throws(() => compute(1, 1, 2), TypeError);
  assert.throws(() => compute(null, 1, 2), TypeError);
  assert.throws(() => compute(undefined, 1, 2), TypeError);
  assert.throws(() => compute(['add'], 1, 2), TypeError);
  assert.throws(() => compute(new String('add'), 1, 2), TypeError);
});

test('operations returns the four operation names in order', () => {
  assert.deepEqual(operations(), ['add', 'subtract', 'multiply', 'divide']);
});

test('operations returns a new array on each call', () => {
  const first = operations();
  const second = operations();
  assert.notEqual(first, second);
});

test('mutating the array from operations does not change later results', () => {
  const list = operations();
  list.push('power');
  list[0] = 'changed';
  assert.deepEqual(operations(), ['add', 'subtract', 'multiply', 'divide']);
});
