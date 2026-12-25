import { test } from 'node:test';
import assert from 'node:assert/strict';
import { messageFor, operationInfo, reasons } from '../src/app-messages.js';

// The minus sign is U+2212 and the operator signs are U+00D7 and U+00F7,
// so the escapes below are written out to keep them unambiguous.
const MINUS = '\u2212';
const TIMES = '\u00D7';
const DIVIDE = '\u00F7';

test('reasons() lists the seven reason keys in the stated order', () => {
  assert.deepEqual(reasons(), [
    'empty',
    'lone-sign',
    'malformed',
    'misplaced-separator',
    'divide-by-zero',
    'overflow',
    'not-a-number',
  ]);
});

test('messageFor returns a non-empty string for the empty reason', () => {
  const text = messageFor('empty');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor returns a non-empty string for the lone-sign reason', () => {
  const text = messageFor('lone-sign');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor returns a non-empty string for the malformed reason', () => {
  const text = messageFor('malformed');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor returns a non-empty string for the misplaced-separator reason', () => {
  const text = messageFor('misplaced-separator');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor returns a non-empty string for the divide-by-zero reason', () => {
  const text = messageFor('divide-by-zero');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor returns a non-empty string for the overflow reason', () => {
  const text = messageFor('overflow');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor returns a non-empty string for the not-a-number reason', () => {
  const text = messageFor('not-a-number');
  assert.equal(typeof text, 'string');
  assert.notEqual(text, '');
});

test('messageFor gives the exact wording for each reason key', () => {
  assert.equal(messageFor('empty'), 'enter a number');
  assert.equal(messageFor('lone-sign'), 'enter a number after the sign');
  assert.equal(messageFor('malformed'), 'not a valid number');
  assert.equal(messageFor('misplaced-separator'), 'misplaced separator in number');
  assert.equal(messageFor('divide-by-zero'), 'cannot divide by zero');
  assert.equal(messageFor('overflow'), 'result is too large to show');
  assert.equal(messageFor('not-a-number'), 'result is not a number');
});

test('messageFor of divide-by-zero is exactly "cannot divide by zero"', () => {
  assert.equal(messageFor('divide-by-zero'), 'cannot divide by zero');
});

test('messageFor of an unknown key returns an empty string', () => {
  // intent: guard: the stub also returns '' for every key, so this pins the unknown-key contract rather than new behaviour
  assert.equal(messageFor('nope'), '');
});

test('operationInfo has a symbol and a word for add', () => {
  const info = operationInfo('add');
  assert.equal(typeof info, 'object');
  assert.notEqual(info, null);
  assert.equal(typeof info.symbol, 'string');
  assert.equal(typeof info.word, 'string');
  assert.notEqual(info.symbol, '');
  assert.notEqual(info.word, '');
});

test('operationInfo has a symbol and a word for subtract', () => {
  const info = operationInfo('subtract');
  assert.equal(typeof info, 'object');
  assert.notEqual(info, null);
  assert.equal(typeof info.symbol, 'string');
  assert.equal(typeof info.word, 'string');
  assert.notEqual(info.symbol, '');
  assert.notEqual(info.word, '');
});

test('operationInfo has a symbol and a word for multiply', () => {
  const info = operationInfo('multiply');
  assert.equal(typeof info, 'object');
  assert.notEqual(info, null);
  assert.equal(typeof info.symbol, 'string');
  assert.equal(typeof info.word, 'string');
  assert.notEqual(info.symbol, '');
  assert.notEqual(info.word, '');
});

test('operationInfo has a symbol and a word for divide', () => {
  const info = operationInfo('divide');
  assert.equal(typeof info, 'object');
  assert.notEqual(info, null);
  assert.equal(typeof info.symbol, 'string');
  assert.equal(typeof info.word, 'string');
  assert.notEqual(info.symbol, '');
  assert.notEqual(info.word, '');
});

test('operationInfo of add is {symbol: "+", word: "plus"}', () => {
  assert.deepEqual(operationInfo('add'), { symbol: '+', word: 'plus' });
});

test('operationInfo of subtract uses the U+2212 minus sign', () => {
  assert.deepEqual(operationInfo('subtract'), { symbol: MINUS, word: 'minus' });
});

test('operationInfo of multiply is {symbol: "×", word: "multiplied by"}', () => {
  assert.deepEqual(operationInfo('multiply'), { symbol: TIMES, word: 'multiplied by' });
});

test('operationInfo of divide uses the U+00F7 division sign', () => {
  assert.deepEqual(operationInfo('divide'), { symbol: DIVIDE, word: 'divided by' });
});

test('operationInfo of an unknown name returns null', () => {
  // intent: guard: the stub also returns null for every name, so this pins the unknown-name contract rather than new behaviour
  assert.equal(operationInfo('nope'), null);
});
