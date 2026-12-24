import { test } from 'node:test';
import assert from 'node:assert/strict';
import { computeOperation } from '../src/app-page.js';

// Browser page flows (the index.html wiring) are not written in this file.
// The kit does not provide the helpers the card names, and serving the
// repository root needs node:fs, which the card does not allow. See the
// CONCERNs raised with the planner.

// ---------- Worked examples from the contract ----------

test('computeOperation: 6 plus 3 is 9', () => {
  assert.deepEqual(computeOperation('6', '3', 'plus'), { value: '9' });
});

test('computeOperation: 6 minus 3 is 3', () => {
  assert.deepEqual(computeOperation('6', '3', 'minus'), { value: '3' });
});

test('computeOperation: 6 divided by 0 is the zero-divisor error', () => {
  assert.deepEqual(computeOperation('6', '0', 'divide'), {
    error: 'cannot divide by zero',
  });
});

test('computeOperation: an empty first operand is rejected', () => {
  assert.deepEqual(computeOperation('', '3', 'times'), { error: 'enter a number' });
});

test('computeOperation: a non-number first operand is rejected', () => {
  assert.deepEqual(computeOperation('abc', '3', 'plus'), { error: 'enter a number' });
});

test('computeOperation: -2.5 times 4 is -10', () => {
  assert.deepEqual(computeOperation('-2.5', '4', 'times'), { value: '-10' });
});

test('computeOperation: 1 divided by 4 is 0.25', () => {
  assert.deepEqual(computeOperation('1', '4', 'divide'), { value: '0.25' });
});

test('computeOperation: 1e308 times 10 is result too large', () => {
  assert.deepEqual(computeOperation('1e308', '10', 'times'), {
    error: 'result too large',
  });
});

test('computeOperation: 6 mod 3 is an unknown operation', () => {
  assert.deepEqual(computeOperation('6', '3', 'mod'), { error: 'unknown operation' });
});

// ---------- Further contract steps ----------

test('computeOperation: an empty second operand is rejected', () => {
  assert.deepEqual(computeOperation('6', '', 'plus'), { error: 'enter a number' });
});

test('computeOperation: a non-number second operand is rejected on minus', () => {
  assert.deepEqual(computeOperation('6', 'abc', 'minus'), { error: 'enter a number' });
});

test('computeOperation: a blank-space operand is rejected as not a number', () => {
  assert.deepEqual(computeOperation('   ', '3', 'times'), { error: 'enter a number' });
});

test('computeOperation: the text Infinity is rejected as not a number', () => {
  assert.deepEqual(computeOperation('Infinity', '3', 'plus'), {
    error: 'enter a number',
  });
});

test('computeOperation: a negative overflowing product is result too large', () => {
  assert.deepEqual(computeOperation('-1e308', '10', 'times'), {
    error: 'result too large',
  });
});

test('computeOperation: an unknown operation is reported before the operands are parsed', () => {
  assert.deepEqual(computeOperation('abc', '', 'mod'), { error: 'unknown operation' });
});

test('computeOperation: 6 times 0 is 0', () => {
  assert.deepEqual(computeOperation('6', '0', 'times'), { value: '0' });
});
