import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOperand } from '../src/app-operands.js';

test('parses a whole number text to its value', () => {
  assert.equal(parseOperand('6'), 6);
});

test('ignores spaces around a number', () => {
  assert.equal(parseOperand(' 3 '), 3);
});

test('keeps the sign of negative zero', () => {
  assert.ok(Object.is(parseOperand('-0'), -0));
});

test('parses a decimal number within tolerance', () => {
  assert.ok(Math.abs(parseOperand('2.5') - 2.5) < 1e-9);
});

test('ignores tabs and newlines around a number', () => {
  assert.equal(parseOperand('\t7\n'), 7);
});

test('treats empty text as no operand', () => {
  // intent: guard: empty text must stay rejected (null), not become 0
  assert.equal(parseOperand(''), null);
});

test('treats text of only spaces as no operand', () => {
  // intent: guard: whitespace-only text must stay rejected (null), not become 0
  assert.equal(parseOperand('   '), null);
});

test('rejects text that is not a number', () => {
  // intent: guard: non-numeric text must stay rejected (null)
  assert.equal(parseOperand('abc'), null);
});

test('rejects an incomplete exponent', () => {
  // intent: guard: a dangling exponent marker must stay rejected (null)
  assert.equal(parseOperand('1e'), null);
});

test('rejects the non-finite word Infinity', () => {
  // intent: guard: Infinity is not a usable operand and must stay rejected (null)
  assert.equal(parseOperand('Infinity'), null);
});

test('rejects a lone minus sign', () => {
  // intent: guard: a sign with no digits must stay rejected (null)
  assert.equal(parseOperand('-'), null);
});
