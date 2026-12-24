import { test } from 'node:test';
import assert from 'node:assert/strict';
import { formatNumber } from '../src/app-format.js';

test('0.1 + 0.2 shows as 0.3 with no floating-point noise', () => {
  assert.equal(formatNumber(0.1 + 0.2), '0.3');
});

test('1 / 4 shows as 0.25', () => {
  assert.equal(formatNumber(1 / 4), '0.25');
});

test('-0 shows as 0', () => {
  assert.equal(formatNumber(-0), '0');
});

test('12 shows as 12', () => {
  assert.equal(formatNumber(12), '12');
});

test('a whole number keeps its integer zeros', () => {
  assert.equal(formatNumber(100), '100');
});

test('-3.5 shows as -3.5', () => {
  assert.equal(formatNumber(-3.5), '-3.5');
});

test('-1e-12 rounds to zero and shows as 0, not -0', () => {
  assert.equal(formatNumber(-1e-12), '0');
});

test('a tiny positive value that rounds to zero shows as 0', () => {
  assert.equal(formatNumber(1e-12), '0');
});

test('1e21 keeps exponent form', () => {
  assert.equal(formatNumber(1e21), '1e+21');
});

test('-1e21 keeps exponent form', () => {
  assert.equal(formatNumber(-1e21), '-1e+21');
});

test('just below 1e21 is written in plain decimal digits', () => {
  assert.equal(formatNumber(1e20), '100000000000000000000');
});

test('NaN shows as NaN', () => {
  assert.equal(formatNumber(NaN), 'NaN');
});

test('Infinity shows as Infinity', () => {
  assert.equal(formatNumber(Infinity), 'Infinity');
});

test('-Infinity shows as -Infinity', () => {
  assert.equal(formatNumber(-Infinity), '-Infinity');
});
