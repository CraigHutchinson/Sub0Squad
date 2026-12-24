import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { add, subtract, multiply, divide } from '../src/app-arithmetic.js';

describe('add', () => {
  it('returns the sum of two positive integers', () => {
    assert.equal(add(2, 3), 5);
  });

  it('coerces string arguments to numbers', () => {
    assert.equal(add('2', '3'), 5);
  });

  it('handles negative numbers', () => {
    assert.equal(add(-4, -6), -10);
  });

  it('handles mixed positive and negative numbers', () => {
    assert.equal(add(10, -3), 7);
  });

  it('handles adding zero', () => {
    assert.equal(add(5, 0), 5);
    assert.equal(add(0, 5), 5);
  });

  it('handles floating point addition', () => {
    assert.ok(Math.abs(add(0.1, 0.2) - 0.30000000000000004) < 1e-9);
  });

  it('does not throw for non-numeric strings (yields NaN)', () => {
    const result = add('abc', 1);
    assert.ok(Number.isNaN(result));
  });
});

describe('subtract', () => {
  it('returns the difference of two positive integers', () => {
    assert.equal(subtract(10, 4), 6);
  });

  it('coerces string arguments to numbers', () => {
    assert.equal(subtract('10', '4'), 6);
  });

  it('handles negative results', () => {
    assert.equal(subtract(3, 10), -7);
  });

  it('handles subtracting zero', () => {
    assert.equal(subtract(5, 0), 5);
  });

  it('handles subtracting a larger number from zero', () => {
    assert.equal(subtract(0, 8), -8);
  });

  it('handles floating point subtraction', () => {
    assert.ok(Math.abs(subtract(1.5, 0.3) - 1.2) < 1e-9);
  });

  it('does not throw for non-numeric strings (yields NaN)', () => {
    const result = subtract('xyz', 1);
    assert.ok(Number.isNaN(result));
  });
});

describe('multiply', () => {
  it('returns the product of two positive integers', () => {
    assert.equal(multiply(3, 7), 21);
  });

  it('coerces string arguments to numbers', () => {
    assert.equal(multiply('3', '7'), 21);
  });

  it('handles multiplication by zero', () => {
    assert.equal(multiply(5, 0), 0);
    assert.equal(multiply(0, 5), 0);
  });

  it('handles negative numbers', () => {
    assert.equal(multiply(-3, 4), -12);
    assert.equal(multiply(-3, -4), 12);
  });

  it('handles floating point multiplication', () => {
    assert.ok(Math.abs(multiply(0.1, 0.2) - 0.02) < 1e-9);
  });

  it('does not throw for non-numeric strings (yields NaN)', () => {
    const result = multiply('foo', 2);
    assert.ok(Number.isNaN(result));
  });
});

describe('divide', () => {
  it('returns the quotient of two integers', () => {
    assert.equal(divide(12, 4), 3);
  });

  it('returns a floating point result for non-exact division', () => {
    assert.ok(Math.abs(divide(10, 3) - 3.3333333333333335) < 1e-9);
  });

  it('returns null when dividing by zero', () => {
    assert.equal(divide(5, 0), null);
  });

  it('returns null when dividing zero by zero', () => {
    assert.equal(divide(0, 0), null);
  });

  it('returns null when dividing a negative number by zero', () => {
    assert.equal(divide(7, 0), null);
  });

  it('coerces string arguments to numbers', () => {
    assert.equal(divide('12', '4'), 3);
  });

  it('returns null when string divisor coerces to zero', () => {
    assert.equal(divide('10', '0'), null);
  });

  it('handles negative dividends', () => {
    assert.equal(divide(-12, 4), -3);
  });

  it('handles negative divisors', () => {
    assert.equal(divide(12, -4), -3);
  });

  it('handles both negative numbers', () => {
    assert.equal(divide(-12, -4), 3);
  });

  it('handles floating point division', () => {
    assert.ok(Math.abs(divide(1, 3) - 0.3333333333333333) < 1e-9);
  });

  it('does not throw for non-numeric strings (yields NaN)', () => {
    const result = divide('abc', 2);
    assert.ok(Number.isNaN(result));
  });

  it('does not throw when dividend is non-numeric but divisor is valid', () => {
    const result = divide('hello', 0);
    // divisor is 0 so should return null regardless of dividend
    assert.equal(result, null);
  });
});
