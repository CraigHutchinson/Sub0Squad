import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOperand, InvalidOperandError, formatResult } from '../src/app-operand.js';

const REJECT_MESSAGE = 'please enter a number';

// Calls fn and asserts that it throws an instance of ErrorClass whose message is exactly `message`.
// If fn returns normally, caught stays null and the instanceof check fails with an assertion.
function assertThrows(fn, ErrorClass, message) {
  let caught = null;
  try {
    fn();
  } catch (err) {
    caught = err;
  }
  assert.ok(caught instanceof ErrorClass, `expected ${ErrorClass.name} to be thrown, got ${String(caught)}`);
  assert.equal(caught.message, message);
}

function digits(char, count) {
  return char.repeat(count);
}

test('parseOperand trims surrounding spaces and reads plain numbers', () => {
  assert.equal(parseOperand(' 7 '), 7);
  assert.equal(parseOperand('-2.5'), -2.5);
});

test('parseOperand accepts a leading plus and bare decimal forms', () => {
  assert.equal(parseOperand('+4'), 4);
  assert.equal(parseOperand('.5'), 0.5);
  assert.equal(parseOperand('5.'), 5);
  assert.equal(parseOperand('-.25'), -0.25);
});

test('parseOperand rejects empty, spaces-only and non-numeric text with the fixed message', () => {
  const inputs = ['', '   ', 'abc', '0x1F', '1e3', 'Infinity', 'NaN', '.', '+', '1,5'];
  for (const input of inputs) {
    assertThrows(() => parseOperand(input), InvalidOperandError, REJECT_MESSAGE);
  }
});

test('parseOperand rejects a value that is not a string', () => {
  assertThrows(() => parseOperand(5), InvalidOperandError, REJECT_MESSAGE);
  assertThrows(() => parseOperand(null), InvalidOperandError, REJECT_MESSAGE);
  assertThrows(() => parseOperand(undefined), InvalidOperandError, REJECT_MESSAGE);
});

test('parseOperand accepts an integer part of 21 digits at the upper edge', () => {
  const text = digits('9', 21);
  assert.doesNotThrow(() => parseOperand(text));
  assert.equal(parseOperand(text), Number(text));
});

test('parseOperand accepts an integer part of 21 digits when a fraction follows', () => {
  const text = `${digits('9', 21)}.5`;
  assert.doesNotThrow(() => parseOperand(text));
  assert.equal(parseOperand(text), Number(text));
});

test('parseOperand accepts 1 followed by 20 zeros, one digit under the 1e21 boundary', () => {
  const text = `1${digits('0', 20)}`;
  assert.doesNotThrow(() => parseOperand(text));
  assert.equal(parseOperand(text), Number(text));
});

test('parseOperand rejects an integer part of 22 digits, the first value at 1e21', () => {
  const text = `1${digits('0', 21)}`;
  assertThrows(() => parseOperand(text), InvalidOperandError, REJECT_MESSAGE);
});

test('parseOperand rejects 22 integer digits even when a fraction follows', () => {
  const text = `1${digits('0', 21)}.5`;
  assertThrows(() => parseOperand(text), InvalidOperandError, REJECT_MESSAGE);
});

test('parseOperand rejects very long integer parts well past the boundary', () => {
  assertThrows(() => parseOperand(`1${digits('0', 25)}`), InvalidOperandError, REJECT_MESSAGE);
  assertThrows(() => parseOperand(`1${digits('0', 400)}`), InvalidOperandError, REJECT_MESSAGE);
});

test('parseOperand does not count leading zeros toward the 21-digit limit', () => {
  const text = `${digits('0', 30)}1`;
  assert.doesNotThrow(() => parseOperand(text));
  assert.equal(parseOperand(text), 1);
});

test('InvalidOperandError is an Error named InvalidOperandError with the fixed message', () => {
  const err = new InvalidOperandError();
  assert.ok(err instanceof Error);
  assert.ok(err instanceof InvalidOperandError);
  assert.equal(err.name, 'InvalidOperandError');
  assert.equal(err.message, REJECT_MESSAGE);
});

test('formatResult prints whole numbers without a decimal point', () => {
  assert.equal(formatResult(42), '42');
  assert.equal(formatResult(-3), '-3');
  assert.equal(formatResult(100), '100');
});

test('formatResult prints negative zero as 0', () => {
  assert.equal(formatResult(-0), '0');
});

test('formatResult rounds a tiny negative value to 0 rather than -0', () => {
  assert.equal(formatResult(-0.00000000001), '0');
});

test('formatResult trims trailing zeros after ten decimal places', () => {
  assert.equal(formatResult(0.1 + 0.2), '0.3');
  assert.equal(formatResult(1 / 3), '0.3333333333');
});

test('formatResult throws TypeError for NaN, Infinity, a string and a missing value', () => {
  assertThrows(() => formatResult(NaN), TypeError, 'not a finite number');
  assertThrows(() => formatResult(Infinity), TypeError, 'not a finite number');
  assertThrows(() => formatResult(-Infinity), TypeError, 'not a finite number');
  assertThrows(() => formatResult('5'), TypeError, 'not a finite number');
  assertThrows(() => formatResult(undefined), TypeError, 'not a finite number');
});

test('21 nines read as a number is exactly 1e21, the boundary value itself', () => {
  // intent: guard: documents the double rounding that makes 21 nines equal 1e21
  assert.equal(Number(digits('9', 21)), 1e21);
});

test('formatResult prints plain digits for a value below the 1e21 boundary', () => {
  assert.equal(formatResult(1e20), '100000000000000000000');
  assert.equal(formatResult(-1e20), '-100000000000000000000');
});

test('formatResult switches to exponent form at 1e21, per toFixed', () => {
  // The contract returns toFixed(10) unchanged when there is no '.', and toFixed gives exponent form from 1e21.
  assert.equal(formatResult(1e21), '1e+21');
});

