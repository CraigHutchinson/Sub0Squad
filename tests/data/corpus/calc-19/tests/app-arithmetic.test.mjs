import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { calculate } from '../src/app-arithmetic.js';

describe('calculate()', () => {

  // ── plus ────────────────────────────────────────────────────────────
  it('plus: adds two positive integers', () => {
    const got = calculate(10, 3, 'plus');
    assert.deepEqual(got, { result: 13 });
  });

  it('plus: adds negative numbers', () => {
    const got = calculate(-4, -6, 'plus');
    assert.deepEqual(got, { result: -10 });
  });

  it('plus: adds mixed-sign numbers', () => {
    const got = calculate(-5, 8, 'plus');
    assert.deepEqual(got, { result: 3 });
  });

  it('plus: adds zero to a number', () => {
    const got = calculate(7, 0, 'plus');
    assert.deepEqual(got, { result: 7 });
  });

  it('plus: adds decimals with tolerance', () => {
    const got = calculate(0.1, 0.2, 'plus');
    assert.ok(Math.abs(got.result - 0.3) < 1e-9);
  });

  // ── minus ───────────────────────────────────────────────────────────
  it('minus: subtracts two positive integers', () => {
    const got = calculate(10, 3, 'minus');
    assert.deepEqual(got, { result: 7 });
  });

  it('minus: produces negative result', () => {
    const got = calculate(3, 10, 'minus');
    assert.deepEqual(got, { result: -7 });
  });

  it('minus: subtracts negative numbers', () => {
    const got = calculate(-4, -6, 'minus');
    assert.deepEqual(got, { result: 2 });
  });

  it('minus: subtracting zero returns the first operand', () => {
    const got = calculate(5, 0, 'minus');
    assert.deepEqual(got, { result: 5 });
  });

  // ── times ───────────────────────────────────────────────────────────
  it('times: multiplies two positive integers', () => {
    const got = calculate(4, 5, 'times');
    assert.deepEqual(got, { result: 20 });
  });

  it('times: multiplies by zero', () => {
    const got = calculate(99, 0, 'times');
    assert.deepEqual(got, { result: 0 });
  });

  it('times: multiplies negative numbers', () => {
    const got = calculate(-3, 7, 'times');
    assert.deepEqual(got, { result: -21 });
  });

  it('times: product of two negatives is positive', () => {
    const got = calculate(-3, -7, 'times');
    assert.deepEqual(got, { result: 21 });
  });

  it('times: multiplies decimals with tolerance', () => {
    const got = calculate(0.1, 0.2, 'times');
    assert.ok(Math.abs(got.result - 0.02) < 1e-9);
  });

  // ── divide ──────────────────────────────────────────────────────────
  it('divide: divides evenly', () => {
    const got = calculate(10, 2, 'divide');
    assert.deepEqual(got, { result: 5 });
  });

  it('divide: produces fractional result with tolerance', () => {
    const got = calculate(10, 3, 'divide');
    assert.ok(Math.abs(got.result - 10 / 3) < 1e-9);
  });

  it('divide: divides negative numbers', () => {
    const got = calculate(-12, 4, 'divide');
    assert.deepEqual(got, { result: -3 });
  });

  it('divide: dividing zero by a number gives zero', () => {
    const got = calculate(0, 5, 'divide');
    assert.deepEqual(got, { result: 0 });
  });

  // ── division by zero ────────────────────────────────────────────────
  it('divide by zero (positive): returns error string', () => {
    const got = calculate(5, 0, 'divide');
    assert.deepEqual(got, { error: 'cannot divide by zero' });
  });

  it('divide by zero (-0): returns error string', () => {
    const got = calculate(7, -0, 'divide');
    assert.deepEqual(got, { error: 'cannot divide by zero' });
  });

  it('divide by zero (negative dividend): returns error string', () => {
    const got = calculate(-3, 0, 'divide');
    assert.deepEqual(got, { error: 'cannot divide by zero' });
  });

  // ── non-finite inputs ───────────────────────────────────────────────
  it('NaN as first operand: returns invalid input', () => {
    const got = calculate(NaN, 5, 'plus');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('NaN as second operand: returns invalid input', () => {
    const got = calculate(1, NaN, 'times');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('Infinity as first operand: returns invalid input', () => {
    const got = calculate(Infinity, 5, 'plus');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('-Infinity as second operand: returns invalid input', () => {
    const got = calculate(5, -Infinity, 'minus');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('both operands Infinity: returns invalid input', () => {
    const got = calculate(Infinity, Infinity, 'times');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('non-finite check applies to divide too', () => {
    const got = calculate(NaN, 0, 'divide');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  // ── unknown op ──────────────────────────────────────────────────────
  it('unknown op "modulo": returns invalid input', () => {
    const got = calculate(2, 3, 'modulo');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('empty string op: returns invalid input', () => {
    const got = calculate(1, 2, '');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('op is case-sensitive ("Plus" is unknown)', () => {
    const got = calculate(1, 2, 'Plus');
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('numeric op value: returns invalid input', () => {
    const got = calculate(1, 2, 42);
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('null op: returns invalid input', () => {
    const got = calculate(1, 2, null);
    assert.deepEqual(got, { error: 'invalid input' });
  });

  it('undefined op: returns invalid input', () => {
    const got = calculate(1, 2, undefined);
    assert.deepEqual(got, { error: 'invalid input' });
  });

  // ── never throws ────────────────────────────────────────────────────
  it('never throws for any combination of bad inputs', () => {
    assert.doesNotThrow(() => calculate(NaN, NaN, 'bogus'));
    assert.doesNotThrow(() => calculate(undefined, null, ''));
    assert.doesNotThrow(() => calculate({}, [], 'plus'));
  });

  // ── return shape ────────────────────────────────────────────────────
  it('success result has only a "result" key that is a finite number', () => {
    const got = calculate(3, 4, 'times');
    assert.deepEqual(Object.keys(got), ['result']);
    assert.equal(typeof got.result, 'number');
    assert.ok(Number.isFinite(got.result));
  });

  it('error result has only an "error" key that is a string', () => {
    const got = calculate(1, 0, 'divide');
    assert.deepEqual(Object.keys(got), ['error']);
    assert.equal(typeof got.error, 'string');
  });

});
