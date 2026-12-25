import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseOperand } from '../src/app-parse.js';

// Calls parseOperand and insists on an object result. A stub returns null,
// so this fails by assertion instead of throwing a TypeError.
function parse(text) {
  const result = parseOperand(text);
  assert.ok(
    result !== null && typeof result === 'object',
    `parseOperand(${JSON.stringify(text)}) should return an object, got ${String(result)}`,
  );
  return result;
}

// Compares a non-whole number with the contract tolerance.
function near(got, want) {
  assert.equal(typeof got, 'number', `value should be a number, got ${typeof got}`);
  assert.ok(Math.abs(got - want) < 1e-12, `got ${got}, want ${want}`);
}

function assertFailure(text, reason) {
  assert.deepStrictEqual(parse(text), { ok: false, reason });
}

test('a plain integer parses to its value, with raw kept as given', () => {
  assert.deepStrictEqual(parse('42'), { ok: true, value: 42, raw: '42' });
});

test('surrounding whitespace is trimmed for parsing but kept untrimmed in raw', () => {
  assert.deepStrictEqual(parse('  -1e3 '), { ok: true, value: -1000, raw: '  -1e3 ' });
});

test('tabs and newlines around a number are trimmed and kept in raw', () => {
  assert.deepStrictEqual(parse('\t5\n'), { ok: true, value: 5, raw: '\t5\n' });
});

test('an explicit plus sign is accepted', () => {
  assert.deepStrictEqual(parse('+7'), { ok: true, value: 7, raw: '+7' });
});

test('a minus sign gives a negative value', () => {
  assert.deepStrictEqual(parse('-3'), { ok: true, value: -3, raw: '-3' });
});

test('a leading decimal point parses with a tolerance on the value', () => {
  const r = parse('.5');
  assert.equal(r.ok, true);
  assert.equal(r.raw, '.5');
  near(r.value, 0.5);
});

test('a trailing decimal point parses with a tolerance on the value', () => {
  const r = parse('5.');
  assert.equal(r.ok, true);
  assert.equal(r.raw, '5.');
  assert.equal(r.value, 5);
});

test('a plain decimal parses with a tolerance on the value', () => {
  const r = parse('0.1');
  assert.equal(r.ok, true);
  assert.equal(r.raw, '0.1');
  near(r.value, 0.1);
});

test('exponents with e or E and optional signs parse to their values', () => {
  assert.equal(parse('2e3').value, 2000);
  assert.equal(parse('1e+2').value, 100);
  assert.equal(parse('5E2').value, 500);
  near(parse('2E-2').value, 0.02);
});

test('negative zero is returned as -0', () => {
  const r = parse('-0');
  assert.equal(r.ok, true);
  assert.ok(Object.is(r.value, -0), `value should be -0, got ${r.value}`);
  assert.ok(Object.is(parse('-0.0').value, -0));
});

test('an empty or whitespace-only text is reason empty', () => {
  assertFailure('', 'empty');
  assertFailure('   ', 'empty');
  assertFailure('\t\n', 'empty');
});

test('a lone minus or plus sign is reason lone-sign', () => {
  assertFailure('-', 'lone-sign');
  assertFailure('+', 'lone-sign');
});

test('a lone sign surrounded by spaces is reason lone-sign after trimming', () => {
  assertFailure('  -  ', 'lone-sign');
});

test('two numbers joined by a minus are reason malformed', () => {
  assertFailure('1-2', 'malformed');
});

test('a grouping comma is reason malformed', () => {
  assertFailure('1,000', 'malformed');
});

test('hex, Infinity, interior spaces and letters are reason malformed', () => {
  assertFailure('0x1F', 'malformed');
  assertFailure('Infinity', 'malformed');
  assertFailure('1 000', 'malformed');
  assertFailure('abc', 'malformed');
  assertFailure('12abc', 'malformed');
});

test('a doubled sign or an exponent with no digits is reason malformed', () => {
  assertFailure('--5', 'malformed');
  assertFailure('+-5', 'malformed');
  assertFailure('1e', 'malformed');
  assertFailure('1e+', 'malformed');
  assertFailure('e5', 'malformed');
});

test('two decimal points are reason misplaced-separator', () => {
  assertFailure('1..2', 'misplaced-separator');
  assertFailure('1.2.3', 'misplaced-separator');
});

test('a lone decimal point with no digit beside it is reason misplaced-separator', () => {
  assertFailure('.', 'misplaced-separator');
  assertFailure('-.', 'misplaced-separator');
  assertFailure('+.', 'misplaced-separator');
});

test('a decimal point after e or E is reason misplaced-separator', () => {
  assertFailure('1e5.5', 'misplaced-separator');
  assertFailure('1.5e2.1', 'misplaced-separator');
});

test('a number too large for a finite value is reason overflow', () => {
  assertFailure('1e400', 'overflow');
  assertFailure('-1e400', 'overflow');
  assertFailure('9'.repeat(400), 'overflow');
});

test('non-string input is reason malformed, even when it would look empty', () => {
  assertFailure(null, 'malformed');
  assertFailure(undefined, 'malformed');
  assertFailure(5, 'malformed');
  assertFailure({}, 'malformed');
  assertFailure(['1'], 'malformed');
});

test('a double-dot text is misplaced-separator, not malformed, so the order of checks is kept', () => {
  assertFailure('1..2', 'misplaced-separator');
  assert.notDeepStrictEqual(parse('1..2'), { ok: false, reason: 'malformed' });
});

test('success objects have exactly the keys ok, value and raw', () => {
  const r = parse(' 3 ');
  assert.deepStrictEqual(Object.keys(r).sort(), ['ok', 'raw', 'value']);
});

test('failure objects have exactly the keys ok and reason', () => {
  const r = parse('');
  assert.deepStrictEqual(Object.keys(r).sort(), ['ok', 'reason']);
});

test('parsing works with no document or window present', () => {
  const names = ['document', 'window'];
  const saved = names.map((n) => Object.getOwnPropertyDescriptor(globalThis, n));
  for (const n of names) {
    Object.defineProperty(globalThis, n, {
      configurable: true,
      get() {
        throw new Error(`${n} was touched`);
      },
    });
  }
  try {
    assert.deepStrictEqual(parse('3'), { ok: true, value: 3, raw: '3' });
    assertFailure('', 'empty');
  } finally {
    names.forEach((n, i) => {
      if (saved[i]) Object.defineProperty(globalThis, n, saved[i]);
      else delete globalThis[n];
    });
  }
});
