import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOperands } from '../src/app-parse.js';

const REJECT = { ok: false, error: 'enter two numbers' };

// Empty and whitespace-only input is rejected, never read as 0.
test('rejects empty string as first operand, second "3"', () => {
  assert.deepStrictEqual(parseOperands('', '3'), REJECT);
});

test('rejects empty string as second operand, first "3"', () => {
  assert.deepStrictEqual(parseOperands('3', ''), REJECT);
});

test('rejects whitespace-only "   " as first operand, second "3"', () => {
  assert.deepStrictEqual(parseOperands('   ', '3'), REJECT);
});

test('rejects whitespace-only "   " as second operand, first "3"', () => {
  assert.deepStrictEqual(parseOperands('3', '   '), REJECT);
});

// Non-numeric input (NaN) is rejected in either position.
test('rejects non-numeric "abc" as first operand, second "3"', () => {
  assert.deepStrictEqual(parseOperands('abc', '3'), REJECT);
});

test('rejects non-numeric "abc" as second operand, first "3"', () => {
  assert.deepStrictEqual(parseOperands('3', 'abc'), REJECT);
});

// Non-finite input is rejected so the display never shows Infinity.
test('rejects overflow "1e400" as first operand, second "3"', () => {
  assert.deepStrictEqual(parseOperands('1e400', '3'), REJECT);
});

test('rejects overflow "1e400" as second operand, first "3"', () => {
  assert.deepStrictEqual(parseOperands('3', '1e400'), REJECT);
});

test('rejects "Infinity" as first operand, second "2"', () => {
  assert.deepStrictEqual(parseOperands('Infinity', '2'), REJECT);
});

test('rejects "Infinity" as second operand, first "2"', () => {
  assert.deepStrictEqual(parseOperands('2', 'Infinity'), REJECT);
});

test('rejects "-Infinity" as first operand, second "2"', () => {
  assert.deepStrictEqual(parseOperands('-Infinity', '2'), REJECT);
});

test('rejects "-Infinity" as second operand, first "2"', () => {
  assert.deepStrictEqual(parseOperands('2', '-Infinity'), REJECT);
});

// Non-decimal spellings are accepted as Number() reads them (pinned choice).
test('accepts hex "0x10" as first operand, second "2" as 16 and 2', () => {
  assert.deepStrictEqual(parseOperands('0x10', '2'), { ok: true, a: 16, b: 2 });
});

// Valid decimal pair and whitespace trimming.
test('accepts valid pair "2" and "3" as {ok: true, a: 2, b: 3}', () => {
  assert.deepStrictEqual(parseOperands('2', '3'), { ok: true, a: 2, b: 3 });
});

test('trims surrounding whitespace from first operand " 7 ", second "0"', () => {
  assert.deepStrictEqual(parseOperands(' 7 ', '0'), { ok: true, a: 7, b: 0 });
});

// Zero spellings are valid numbers; b must be zero under ===.
test('accepts second operand "0" as valid with b === 0, first "5"', () => {
  const r = parseOperands('5', '0');
  assert.equal(r.ok, true);
  assert.ok(r.b === 0);
});

test('accepts second operand "0.0" as valid with b === 0, first "5"', () => {
  const r = parseOperands('5', '0.0');
  assert.equal(r.ok, true);
  assert.ok(r.b === 0);
});

test('accepts second operand "-0" as valid with b === 0, first "5"', () => {
  const r = parseOperands('5', '-0');
  assert.equal(r.ok, true);
  assert.ok(r.b === 0);
});
