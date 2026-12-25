import { test } from 'node:test';
import assert from 'node:assert/strict';
import { keyToOp, escapeStep } from '../src/app-keys.js';

const OP_KEYS = [
  ['+', 'add'],
  ['-', 'subtract'],
  ['*', 'multiply'],
  ['/', 'divide'],
];

test('keyToOp maps all four operation keys when not composing', () => {
  for (const [key, op] of OP_KEYS) {
    assert.equal(keyToOp(key, false), op, `key ${JSON.stringify(key)}`);
  }
});

test('keyToOp maps plus to add', () => {
  assert.equal(keyToOp('+', false), 'add');
});

test('keyToOp maps divide to divide', () => {
  assert.equal(keyToOp('/', false), 'divide');
});

test('keyToOp returns null for unmapped keys', () => {
  for (const key of ['Enter', 'a', 'Escape', '', '+ ']) {
    assert.equal(keyToOp(key, false), null, `key ${JSON.stringify(key)}`);
  }
});

test('keyToOp returns null for each operation key while composing', () => {
  for (const [key] of OP_KEYS) {
    assert.equal(keyToOp(key, true), null, `key ${JSON.stringify(key)}`);
  }
});

test('escapeStep(false) clears the field and arms the second press', () => {
  assert.deepEqual(escapeStep(false), { action: 'clear-field', pending: true });
});

test('escapeStep(true) clears everything and disarms', () => {
  assert.deepEqual(escapeStep(true), { action: 'clear-all', pending: false });
});

test('Escape sequence: clear-field, then clear-all, then clear-field again', () => {
  const first = escapeStep(false);
  assert.deepEqual(first, { action: 'clear-field', pending: true });

  const second = escapeStep(first.pending);
  assert.deepEqual(second, { action: 'clear-all', pending: false });

  const third = escapeStep(second.pending);
  assert.deepEqual(third, { action: 'clear-field', pending: true });
});

test('escapeStep returns an object with exactly the keys action and pending', () => {
  assert.deepEqual(Object.keys(escapeStep(false)).sort(), ['action', 'pending']);
  assert.deepEqual(Object.keys(escapeStep(true)).sort(), ['action', 'pending']);
});
