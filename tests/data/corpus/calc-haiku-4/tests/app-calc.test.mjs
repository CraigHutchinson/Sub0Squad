import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { add, subtract, multiply, divide, calculate } from '../src/app-calc.js';

describe('add', () => {
  test('adds two whole numbers', () => {
    assert.deepStrictEqual(add(2, 3), { ok: true, value: 5 });
  });

  test('adds negative and positive numbers', () => {
    assert.deepStrictEqual(add(-4, 10), { ok: true, value: 6 });
  });

  test('returns the success shape with no error property', () => {
    const outcome = add(1, 1);
    assert.deepStrictEqual(outcome, { ok: true, value: 2 });
    assert.equal('error' in outcome, false);
  });

  test('NaN operand gives invalid-input', () => {
    assert.deepStrictEqual(add(NaN, 1), { ok: false, error: 'invalid-input' });
  });

  test('Infinity operand gives invalid-input', () => {
    assert.deepStrictEqual(add(Infinity, 1), { ok: false, error: 'invalid-input' });
  });

  test('-Infinity operand gives invalid-input', () => {
    assert.deepStrictEqual(add(1, -Infinity), { ok: false, error: 'invalid-input' });
  });

  test('non-number operand such as a string gives invalid-input', () => {
    assert.deepStrictEqual(add('2', 3), { ok: false, error: 'invalid-input' });
  });

  test('overflowing sum gives invalid-input, never Infinity', () => {
    assert.deepStrictEqual(add(1.7e308, 1.7e308), { ok: false, error: 'invalid-input' });
  });
});

describe('subtract', () => {
  test('subtracts to a negative result', () => {
    assert.deepStrictEqual(subtract(2, 5), { ok: true, value: -3 });
  });

  test('subtracts two whole numbers', () => {
    assert.deepStrictEqual(subtract(10, 4), { ok: true, value: 6 });
  });

  test('returns the success shape with no error property', () => {
    const outcome = subtract(7, 7);
    assert.deepStrictEqual(outcome, { ok: true, value: 0 });
    assert.equal('error' in outcome, false);
  });

  test('NaN operand gives invalid-input', () => {
    assert.deepStrictEqual(subtract(2, NaN), { ok: false, error: 'invalid-input' });
  });

  test('Infinity operand gives invalid-input', () => {
    assert.deepStrictEqual(subtract(Infinity, 2), { ok: false, error: 'invalid-input' });
  });

  test('non-number operand gives invalid-input', () => {
    assert.deepStrictEqual(subtract(5, '2'), { ok: false, error: 'invalid-input' });
  });

  test('overflowing difference gives invalid-input, never -Infinity', () => {
    assert.deepStrictEqual(subtract(-1.7e308, 1.7e308), { ok: false, error: 'invalid-input' });
  });
});

describe('multiply', () => {
  test('multiplies two whole numbers', () => {
    assert.deepStrictEqual(multiply(6, 3), { ok: true, value: 18 });
  });

  test('multiplies a negative by a positive', () => {
    assert.deepStrictEqual(multiply(-4, 5), { ok: true, value: -20 });
  });

  test('returns the success shape with no error property', () => {
    const outcome = multiply(3, 3);
    assert.deepStrictEqual(outcome, { ok: true, value: 9 });
    assert.equal('error' in outcome, false);
  });

  test('NaN operand gives invalid-input', () => {
    assert.deepStrictEqual(multiply(NaN, 3), { ok: false, error: 'invalid-input' });
  });

  test('Infinity operand gives invalid-input', () => {
    assert.deepStrictEqual(multiply(3, Infinity), { ok: false, error: 'invalid-input' });
  });

  test('non-number operand gives invalid-input', () => {
    assert.deepStrictEqual(multiply('6', 3), { ok: false, error: 'invalid-input' });
  });

  test('overflowing product gives invalid-input, never Infinity', () => {
    assert.deepStrictEqual(multiply(1e308, 10), { ok: false, error: 'invalid-input' });
  });
});

describe('divide', () => {
  test('divides two whole numbers exactly', () => {
    assert.deepStrictEqual(divide(9, 3), { ok: true, value: 3 });
  });

  test('divides a negative dividend', () => {
    assert.deepStrictEqual(divide(-12, 4), { ok: true, value: -3 });
  });

  test('zero dividend with non-zero divisor gives value 0', () => {
    assert.deepStrictEqual(divide(0, 4), { ok: true, value: 0 });
  });

  test('returns the success shape with no error property', () => {
    const outcome = divide(8, 2);
    assert.deepStrictEqual(outcome, { ok: true, value: 4 });
    assert.equal('error' in outcome, false);
  });

  test('divide by zero gives divide-by-zero with no value property', () => {
    const outcome = divide(5, 0);
    assert.deepStrictEqual(outcome, { ok: false, error: 'divide-by-zero' });
    assert.equal('value' in outcome, false);
  });

  test('divide by negative zero gives divide-by-zero with no value property', () => {
    const outcome = divide(5, -0);
    assert.deepStrictEqual(outcome, { ok: false, error: 'divide-by-zero' });
    assert.equal('value' in outcome, false);
  });

  test('zero divided by zero gives divide-by-zero', () => {
    assert.deepStrictEqual(divide(0, 0), { ok: false, error: 'divide-by-zero' });
  });

  test('NaN dividend gives invalid-input', () => {
    assert.deepStrictEqual(divide(NaN, 2), { ok: false, error: 'invalid-input' });
  });

  test('Infinity divisor gives invalid-input', () => {
    assert.deepStrictEqual(divide(1, Infinity), { ok: false, error: 'invalid-input' });
  });

  test('-Infinity dividend gives invalid-input', () => {
    assert.deepStrictEqual(divide(-Infinity, 2), { ok: false, error: 'invalid-input' });
  });

  test('invalid operand is checked before the zero divisor', () => {
    assert.deepStrictEqual(divide(NaN, 0), { ok: false, error: 'invalid-input' });
  });

  test('non-number divisor gives invalid-input', () => {
    assert.deepStrictEqual(divide(5, '0'), { ok: false, error: 'invalid-input' });
  });

  test('overflowing quotient gives invalid-input, never Infinity', () => {
    assert.deepStrictEqual(divide(1e308, 1e-10), { ok: false, error: 'invalid-input' });
  });
});

describe('calculate', () => {
  test("'plus' dispatches to add", () => {
    assert.deepStrictEqual(calculate('plus', 2, 3), { ok: true, value: 5 });
  });

  test("'minus' dispatches to subtract", () => {
    assert.deepStrictEqual(calculate('minus', 2, 5), { ok: true, value: -3 });
  });

  test("'times' dispatches to multiply", () => {
    assert.deepStrictEqual(calculate('times', 6, 3), { ok: true, value: 18 });
  });

  test("'divide' dispatches to divide", () => {
    assert.deepStrictEqual(calculate('divide', 9, 3), { ok: true, value: 3 });
  });

  test("'divide' by zero gives divide-by-zero with no value property", () => {
    const outcome = calculate('divide', 5, 0);
    assert.deepStrictEqual(outcome, { ok: false, error: 'divide-by-zero' });
    assert.equal('value' in outcome, false);
  });

  test("'times' overflow gives invalid-input", () => {
    assert.deepStrictEqual(calculate('times', 1e308, 10), { ok: false, error: 'invalid-input' });
  });

  test("'plus' with a NaN operand gives invalid-input", () => {
    assert.deepStrictEqual(calculate('plus', NaN, 1), { ok: false, error: 'invalid-input' });
  });

  test('unknown op name gives invalid-input', () => {
    assert.deepStrictEqual(calculate('power', 2, 3), { ok: false, error: 'invalid-input' });
  });

  test('non-string op gives invalid-input', () => {
    assert.deepStrictEqual(calculate(42, 2, 3), { ok: false, error: 'invalid-input' });
  });

  test('undefined op gives invalid-input', () => {
    assert.deepStrictEqual(calculate(undefined, 2, 3), { ok: false, error: 'invalid-input' });
  });
});
