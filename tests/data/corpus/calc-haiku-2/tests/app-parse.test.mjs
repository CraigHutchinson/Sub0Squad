import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOperand } from '../src/app-parse.js';

const ERROR = { error: 'enter a number' };

// Every result must carry exactly one key: either value or error.
function assertSingleKey(result) {
  assert.equal(typeof result, 'object');
  assert.notEqual(result, null);
  const keys = Object.keys(result);
  assert.equal(keys.length, 1, `expected exactly one key, got ${JSON.stringify(keys)}`);
  assert.ok(keys[0] === 'value' || keys[0] === 'error', `unexpected key ${keys[0]}`);
}

test('empty text is rejected and never becomes { value: 0 }', () => {
  const result = parseOperand('');
  assert.deepEqual(result, ERROR);
  assert.notDeepEqual(result, { value: 0 });
  assertSingleKey(result);
});

test('whitespace-only text is rejected as a blank box', () => {
  const result = parseOperand('   ');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('tabs and newlines alone are rejected as blank', () => {
  assert.deepEqual(parseOperand('\t\n '), ERROR);
});

test('non-numeric text is rejected', () => {
  const result = parseOperand('abc');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('the word Infinity is rejected', () => {
  const result = parseOperand('Infinity');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('-Infinity is rejected', () => {
  const result = parseOperand('-Infinity');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('NaN is rejected', () => {
  const result = parseOperand('NaN');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('a numeric string that overflows to Infinity is rejected', () => {
  // Number('1e400') is Infinity, which is not finite, so it is rejected.
  const result = parseOperand('1e400');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('hexadecimal with no digits after 0x is rejected', () => {
  const result = parseOperand('0x');
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('surrounding whitespace is trimmed before parsing decimals', () => {
  const result = parseOperand(' 2.5 ');
  assert.deepEqual(result, { value: 2.5 });
  assertSingleKey(result);
});

test('a negative decimal integer is accepted', () => {
  const result = parseOperand('-4');
  assert.deepEqual(result, { value: -4 });
  assertSingleKey(result);
});

test('zero is accepted as a real value, not as an error', () => {
  const result = parseOperand('0');
  assert.deepEqual(result, { value: 0 });
  assertSingleKey(result);
});

test('a leading plus sign is accepted', () => {
  const result = parseOperand('+5');
  assert.deepEqual(result, { value: 5 });
  assertSingleKey(result);
});

test('hexadecimal form 0x10 is accepted as 16', () => {
  const result = parseOperand('0x10');
  assert.deepEqual(result, { value: 16 });
  assertSingleKey(result);
});

test('exponent form 1e3 is accepted as 1000', () => {
  const result = parseOperand('1e3');
  assert.deepEqual(result, { value: 1000 });
  assertSingleKey(result);
});

test('binary form 0b101 is accepted as 5', () => {
  const result = parseOperand('0b101');
  assert.deepEqual(result, { value: 5 });
  assertSingleKey(result);
});

test('octal form 0o17 is accepted as 15', () => {
  const result = parseOperand('0o17');
  assert.deepEqual(result, { value: 15 });
  assertSingleKey(result);
});

test('a decimal is returned without rounding', () => {
  // 0.1 is not exact in binary; the returned number must equal Number('0.1') exactly.
  assert.deepEqual(parseOperand('0.1'), { value: 0.1 });
  assert.deepEqual(parseOperand('1.0000000000000002'), { value: 1.0000000000000002 });
});

test('null is rejected without throwing', () => {
  let result;
  assert.doesNotThrow(() => {
    result = parseOperand(null);
  });
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('undefined is rejected without throwing', () => {
  let result;
  assert.doesNotThrow(() => {
    result = parseOperand(undefined);
  });
  assert.deepEqual(result, ERROR);
  assertSingleKey(result);
});

test('non-string numeric input is rejected rather than coerced', () => {
  // The contract says non-string input returns the error.
  assert.deepEqual(parseOperand(5), ERROR);
  assert.deepEqual(parseOperand({}), ERROR);
});

test('every accepted and rejected form returns exactly one key', () => {
  const inputs = [
    '', '   ', 'abc', 'Infinity', '-Infinity', 'NaN', '0x', '1e400',
    ' 2.5 ', '-4', '0', '+5', '0x10', '1e3', '0b101', '0o17',
    null, undefined,
  ];
  for (const input of inputs) {
    assertSingleKey(parseOperand(input));
  }
});
