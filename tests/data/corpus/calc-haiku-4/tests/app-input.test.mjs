import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOperand } from '../src/app-input.js';

test('blank text is NaN', () => {
  assert.ok(Number.isNaN(parseOperand('')));
});

test('whitespace-only text is NaN', () => {
  assert.ok(Number.isNaN(parseOperand('   ')));
});

test('non-numeric text is NaN', () => {
  assert.ok(Number.isNaN(parseOperand('abc')));
});

test('Infinity is NaN', () => {
  assert.ok(Number.isNaN(parseOperand('Infinity')));
});

test('a whole number gives its number', () => {
  assert.equal(parseOperand('6'), 6);
});

test('surrounding whitespace is ignored', () => {
  assert.equal(parseOperand(' 4 '), 4);
});

test('-0 is returned as negative zero', () => {
  assert.ok(Object.is(parseOperand('-0'), -0));
});

test('a decimal gives its number', () => {
  assert.equal(parseOperand('2.5'), 2.5);
});

test('an exponent gives its number', () => {
  assert.equal(parseOperand('1e3'), 1000);
});
