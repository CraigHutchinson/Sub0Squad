import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseNumber } from '../src/app-parse.js';

const SUCCESS_KEYS = ['ok', 'value'];
const FAILURE_KEYS = ['message', 'ok'];

function assertSuccess(result, value) {
  assert.deepEqual(Object.keys(result).sort(), SUCCESS_KEYS);
  assert.equal(result.ok, true);
  assert.equal(result.value, value);
}

function assertFailure(result, message) {
  assert.deepEqual(Object.keys(result).sort(), FAILURE_KEYS);
  assert.equal(result.ok, false);
  assert.equal(result.message, message);
}

// Each case: [text, label, expected], where expected is {ok: true, value} or {ok: false, message}.
const CASES = [
  ['', 'first', {ok: false, message: 'first input is empty'}],
  ['', 'second', {ok: false, message: 'second input is empty'}],
  ['   ', 'first', {ok: false, message: 'first input is empty'}],
  ['   ', 'second', {ok: false, message: 'second input is empty'}],
  ['\t\n ', 'second', {ok: false, message: 'second input is empty'}],
  ['abc', 'first', {ok: false, message: 'first input is not a number'}],
  ['abc', 'second', {ok: false, message: 'second input is not a number'}],
  ['NaN', 'second', {ok: false, message: 'second input is not a number'}],
  ['Infinity', 'first', {ok: false, message: 'first input is not a number'}],
  ['-Infinity', 'second', {ok: false, message: 'second input is not a number'}],
  ['1e400', 'first', {ok: false, message: 'first input is not a number'}],
  ['1e400', 'second', {ok: false, message: 'second input is not a number'}],
  ['-1e400', 'first', {ok: false, message: 'first input is not a number'}],
  ['1e-400', 'first', {ok: true, value: 0}],
  ['1e-400', 'second', {ok: true, value: 0}],
  [' 2.5 ', 'first', {ok: true, value: 2.5}],
  [' 2.5 ', 'second', {ok: true, value: 2.5}],
  ['-3', 'first', {ok: true, value: -3}],
  ['-3', 'second', {ok: true, value: -3}],
  ['0x10', 'first', {ok: true, value: 16}],
  ['0x10', 'second', {ok: true, value: 16}],
  ['1e3', 'second', {ok: true, value: 1000}],
];

for (const [text, label, expected] of CASES) {
  test(`parseNumber(${JSON.stringify(text)}, ${JSON.stringify(label)}) returns the contract result`, () => {
    const result = parseNumber(text, label);
    if (expected.ok) {
      assertSuccess(result, expected.value);
    } else {
      assertFailure(result, expected.message);
    }
  });
}

test('a success result has exactly the keys ok and value', () => {
  const result = parseNumber(' 2.5 ', 'first');
  assert.deepEqual(Object.keys(result).sort(), SUCCESS_KEYS);
  assert.equal(result.value, 2.5);
});

test('a failure result has exactly the keys ok and message', () => {
  const result = parseNumber('abc', 'second');
  assert.deepEqual(Object.keys(result).sort(), FAILURE_KEYS);
  assert.equal(result.message, 'second input is not a number');
});

test('the label appears only in the message, never in the value', () => {
  assertSuccess(parseNumber('-3', 'first'), -3);
  assertSuccess(parseNumber('-3', 'second'), -3);
  assertFailure(parseNumber('', 'first'), 'first input is empty');
  assertFailure(parseNumber('', 'second'), 'second input is empty');
});
