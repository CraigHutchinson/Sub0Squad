import { test } from 'node:test';
import assert from 'node:assert/strict';
import { writeHash, readHash } from '../src/app-hash.js';

const OPS = ['add', 'subtract', 'multiply', 'divide'];

test('round trip returns the same state for each of the four operations', () => {
  for (const op of OPS) {
    const state = { a: '12', b: '4', op };
    assert.deepEqual(readHash(writeHash(state)), state, `round trip failed for ${op}`);
  }
});

test('writeHash gives the exact text for multiply of 12 and 4', () => {
  assert.equal(writeHash({ a: '12', b: '4', op: 'multiply' }), '#a=12&b=4&op=multiply');
});

test('writeHash leaves 1e3 as typed', () => {
  assert.equal(writeHash({ a: '1e3', b: '2', op: 'add' }), '#a=1e3&b=2&op=add');
});

test('readHash keeps 1e3 as the text 1e3', () => {
  assert.deepEqual(readHash('#a=1e3&b=2&op=add'), { a: '1e3', b: '2', op: 'add' });
});

test('writeHash percent-encodes a leading plus sign', () => {
  assert.equal(writeHash({ a: '+3', b: '2', op: 'add' }), '#a=%2B3&b=2&op=add');
});

test('readHash decodes a percent-encoded plus sign back to plus', () => {
  assert.deepEqual(readHash('#a=%2B3&b=2&op=add'), { a: '+3', b: '2', op: 'add' });
});

test('round trip keeps spaces and other raw text untouched', () => {
  const state = { a: ' 12 ', b: '-0.5', op: 'divide' };
  assert.deepEqual(readHash(writeHash(state)), state);
});

test('readHash accepts text without the leading hash', () => {
  assert.deepEqual(readHash('a=12&b=4&op=multiply'), { a: '12', b: '4', op: 'multiply' });
});

test('readHash reads a missing a as an empty string', () => {
  assert.deepEqual(readHash('#b=2&op=add'), { a: '', b: '2', op: 'add' });
});

test('readHash reads a missing b as an empty string', () => {
  assert.deepEqual(readHash('#a=2&op=add'), { a: '2', b: '', op: 'add' });
});

test('readHash returns null when op is missing', () => {
  assert.equal(readHash('#a=1&b=2'), null);
});

test('readHash returns null for an unknown operation name', () => {
  assert.equal(readHash('#a=1&b=2&op=modulo'), null);
});

test('readHash returns null for an empty string', () => {
  assert.equal(readHash(''), null);
});

test('readHash returns null for malformed percent-encoding', () => {
  assert.equal(readHash('#a=%zz&b=2&op=add'), null);
});

test('writeHash returns an empty string for an unknown operation name', () => {
  assert.equal(writeHash({ a: '1', b: '2', op: 'modulo' }), '');
});
