import { test } from 'node:test';
import assert from 'node:assert/strict';
import { formatNumber, plainText } from '../src/app-group.js';

test('formatNumber groups a large positive integer in threes', () => {
  assert.equal(formatNumber(1234567), '1,234,567');
});

test('formatNumber keeps the sign and groups a negative decimal', () => {
  assert.equal(formatNumber(-1234567.5), '-1,234,567.5');
});

test('formatNumber leaves a decimal fraction intact', () => {
  assert.equal(formatNumber(0.5), '0.5');
});

test('formatNumber returns a value below one thousand without commas', () => {
  assert.equal(formatNumber(123), '123');
});

test('formatNumber returns exponent-form numbers unchanged', () => {
  assert.equal(formatNumber(1e21), '1e+21');
});

test('formatNumber returns a small exponent-form number unchanged', () => {
  assert.equal(formatNumber(1e-7), '1e-7');
});

test('plainText returns a decimal with no separators', () => {
  assert.equal(plainText(1234567.5), '1234567.5');
});

test('plainText returns a large integer with no separators', () => {
  assert.equal(plainText(1234567), '1234567');
});

test('plainText returns an exponent-form number as String gives it', () => {
  assert.equal(plainText(1e21), '1e+21');
});

test('plainText keeps the sign of a negative integer with no separators', () => {
  assert.equal(plainText(-1234567), '-1234567');
});
