import { test } from 'node:test';
import assert from 'node:assert/strict';
import { formatResult, DIVIDE_BY_ZERO_TEXT } from '../src/app-format.js';

test('DIVIDE_BY_ZERO_TEXT is exactly the divide-by-zero message', () => {
  assert.equal(DIVIDE_BY_ZERO_TEXT, 'cannot divide by zero');
});

test('null maps to the divide-by-zero message', () => {
  assert.equal(formatResult(null), 'cannot divide by zero');
});

test('floating-point noise is rounded away: 0.1 + 0.2 shows 0.3', () => {
  assert.equal(formatResult(0.1 + 0.2), '0.3');
});

test('an exact quotient keeps its decimals: 6 / 4 shows 1.5', () => {
  assert.equal(formatResult(6 / 4), '1.5');
});

test('a whole number has no decimal point: 4 shows 4', () => {
  assert.equal(formatResult(4), '4');
});

test('a larger whole number is printed in full: 12345 shows 12345', () => {
  assert.equal(formatResult(12345), '12345');
});

test('a negative fraction keeps its sign: -2.5 shows -2.5', () => {
  assert.equal(formatResult(-2.5), '-2.5');
});

test('negative zero prints as 0', () => {
  assert.equal(formatResult(-0), '0');
});

test('a value below the 10-place rounding prints as 0', () => {
  assert.equal(formatResult(1e-11), '0');
});

test('a negative value below the 10-place rounding prints as 0', () => {
  assert.equal(formatResult(-1e-11), '0');
});

test('a repeating decimal is cut at 10 places: 1 / 3 shows 0.3333333333', () => {
  assert.equal(formatResult(1 / 3), '0.3333333333');
});

test('a repeating decimal rounds at the 10th place: 2 / 3 shows 0.6666666667', () => {
  assert.equal(formatResult(2 / 3), '0.6666666667');
});

test('a negative repeating decimal keeps its sign: -1 / 3 shows -0.3333333333', () => {
  assert.equal(formatResult(-1 / 3), '-0.3333333333');
});

test('formatResult returns a string for a number and for null', () => {
  assert.equal(typeof formatResult(4), 'string');
  assert.equal(typeof formatResult(null), 'string');
});
