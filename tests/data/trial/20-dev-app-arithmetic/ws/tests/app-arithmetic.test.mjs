import { test } from 'node:test';
import assert from 'node:assert/strict';
import { calculate, formatNumber } from '../src/app-arithmetic.js';

const TOL = 1e-9;

function near(got, want) {
  assert.ok(typeof got === 'number', `expected a number, got ${typeof got}`);
  assert.ok(Math.abs(got - want) < TOL, `expected ${got} to be within ${TOL} of ${want}`);
}

// ---- calculate: success paths and exact text ----

test('divide trims the typed text and builds the result line', () => {
  const r = calculate(' 6 ', '4', 'divide');
  assert.equal(r.ok, true);
  assert.equal(r.text, '6 ÷ 4 = 1.5');
  near(r.value, 1.5);
});

test('success result has exactly ok, value and text keys', () => {
  const r = calculate('6', '4', 'add');
  assert.deepEqual(Object.keys(r).sort(), ['ok', 'text', 'value']);
  assert.equal(r.ok, true);
  assert.equal(r.value, 10);
  assert.equal(r.text, '6 + 4 = 10');
});

test('add uses the plus glyph', () => {
  assert.equal(calculate('1', '2', 'add').text, '1 + 2 = 3');
});

test('subtract uses the U+2212 minus glyph', () => {
  const r = calculate('5', '0', 'subtract');
  assert.equal(r.text, '5 \u2212 0 = 5');
  assert.equal(r.value, 5);
});

test('multiply uses the U+00D7 times glyph', () => {
  assert.equal(calculate('3', '4', 'multiply').text, '3 \u00D7 4 = 12');
});

test('divide uses the U+00F7 divide glyph', () => {
  assert.equal(calculate('8', '2', 'divide').text, '8 \u00F7 2 = 4');
});

test('typed text is shown as typed, not reformatted', () => {
  const r = calculate(' 1.50 ', '2', 'multiply');
  assert.equal(r.ok, true);
  assert.equal(r.text, '1.50 \u00D7 2 = 3');
});

test('0.1 + 0.2 gives a value near 0.3 and text 0.3', () => {
  const r = calculate('0.1', '0.2', 'add');
  assert.equal(r.ok, true);
  near(r.value, 0.3);
  assert.equal(r.text, '0.1 + 0.2 = 0.3');
});

test('large product is shown in exponent form in the text', () => {
  const r = calculate('1.5e10', '1e11', 'multiply');
  assert.equal(r.ok, true);
  assert.equal(r.value, 1.5e21);
  assert.equal(r.text, '1.5e10 \u00D7 1e11 = 1.5e+21');
});

test('0 divided by 5 is 0 and computes normally', () => {
  const r = calculate('0', '5', 'divide');
  assert.equal(r.ok, true);
  assert.equal(r.value, 0);
  assert.equal(r.text, '0 \u00F7 5 = 0');
});

test('0 times 5 computes normally', () => {
  const r = calculate('0', '5', 'multiply');
  assert.equal(r.ok, true);
  assert.equal(r.value, 0);
  assert.equal(r.text, '0 \u00D7 5 = 0');
});

test('0 plus 0 computes normally', () => {
  const r = calculate('0', '0', 'add');
  assert.equal(r.ok, true);
  assert.equal(r.value, 0);
  assert.equal(r.text, '0 + 0 = 0');
});

test('5 minus 0 computes normally', () => {
  const r = calculate('5', '0', 'subtract');
  assert.equal(r.ok, true);
  assert.equal(r.value, 5);
  assert.equal(r.text, '5 \u2212 0 = 5');
});

test('negative zero as the left operand multiplies normally', () => {
  const r = calculate('-0', '5', 'multiply');
  assert.equal(r.ok, true);
  assert.equal(r.value, 0);
  assert.equal(r.text, '-0 \u00D7 5 = 0');
});

test('6 with plus zero on the right is a normal sum, not a zero divisor', () => {
  const r = calculate('6', '0', 'add');
  assert.deepEqual(r, { ok: true, value: 6, text: '6 + 0 = 6' });
});

test('exponent and sign forms are accepted as numbers', () => {
  assert.equal(calculate('+2', '.5', 'multiply').text, '+2 \u00D7 .5 = 1');
  assert.equal(calculate('5.', '2', 'add').text, '5. + 2 = 7');
  assert.equal(calculate('1E2', '1', 'subtract').text, '1E2 \u2212 1 = 99');
});

// ---- calculate: zero divisor ----

test('zero divisor gives the exact failure object with no text key', () => {
  const r = calculate('6', '0', 'divide');
  assert.deepEqual(r, {
    ok: false,
    message: 'cannot divide by zero',
    invalid: { first: false, second: true },
    divisorZero: true,
  });
  assert.equal('text' in r, false);
});

test('negative zero divisor counts as zero', () => {
  const r = calculate('6', '-0', 'divide');
  assert.deepEqual(r, {
    ok: false,
    message: 'cannot divide by zero',
    invalid: { first: false, second: true },
    divisorZero: true,
  });
});

// ---- calculate: overflow and underflow ----

test('overflow gives the too-large message with flags false', () => {
  const r = calculate('1e308', '10', 'multiply');
  assert.deepEqual(r, {
    ok: false,
    message: 'result too large to show',
    invalid: { first: false, second: false },
    divisorZero: false,
  });
  assert.equal('text' in r, false);
});

test('underflow gives the too-small message with flags false', () => {
  const r = calculate('1e-300', '1e30', 'divide');
  assert.deepEqual(r, {
    ok: false,
    message: 'result too small to show',
    invalid: { first: false, second: false },
    divisorZero: false,
  });
  assert.equal('text' in r, false);
});

// ---- calculate: invalid operands and messages ----

test('invalid first operand alone gives the first-field message', () => {
  assert.deepEqual(calculate('abc', '4', 'add'), {
    ok: false,
    message: 'enter a number in the first field',
    invalid: { first: true, second: false },
    divisorZero: false,
  });
});

test('invalid first operand with zero divisor still reports the first field', () => {
  assert.deepEqual(calculate('abc', '0', 'divide'), {
    ok: false,
    message: 'enter a number in the first field',
    invalid: { first: true, second: false },
    divisorZero: false,
  });
});

test('both operands invalid gives the both-fields message', () => {
  assert.deepEqual(calculate('', 'abc', 'subtract'), {
    ok: false,
    message: 'enter a number in both fields',
    invalid: { first: true, second: true },
    divisorZero: false,
  });
});

test('invalid second operand alone gives the second-field message', () => {
  assert.deepEqual(calculate('3', 'x', 'divide'), {
    ok: false,
    message: 'enter a number in the second field',
    invalid: { first: false, second: true },
    divisorZero: false,
  });
});

test('invalid second operand with zero first operand reports the second field', () => {
  const r = calculate('0', 'x', 'divide');
  assert.equal(r.message, 'enter a number in the second field');
  assert.deepEqual(r.invalid, { first: false, second: true });
  assert.equal(r.divisorZero, false);
});

test('whitespace-only operand is invalid', () => {
  assert.equal(calculate('   ', '2', 'add').message, 'enter a number in the first field');
});

test('empty operand is invalid', () => {
  assert.equal(calculate('2', '', 'add').message, 'enter a number in the second field');
});

test('malformed numbers are invalid operands', () => {
  for (const bad of ['1e', '--1', '1.2.3', 'Infinity', 'NaN', '0x10', '1,5']) {
    const r = calculate(bad, '1', 'add');
    assert.equal(r.ok, false, `"${bad}" should be invalid`);
    assert.equal(r.message, 'enter a number in the first field', `"${bad}"`);
  }
});

test('an exponent that overflows to Infinity is an invalid operand', () => {
  const r = calculate('1e400', '1', 'add');
  assert.deepEqual(r, {
    ok: false,
    message: 'enter a number in the first field',
    invalid: { first: true, second: false },
    divisorZero: false,
  });
});

// ---- calculate: check order ----

test('first-operand check runs before the zero-divisor check', () => {
  const r = calculate('x', '0', 'divide');
  assert.equal(r.message, 'enter a number in the first field');
  assert.equal(r.divisorZero, false);
});

test('second-operand check runs before the zero-divisor check', () => {
  const r = calculate('6', 'x', 'divide');
  assert.equal(r.message, 'enter a number in the second field');
  assert.deepEqual(r.invalid, { first: false, second: true });
  assert.equal(r.divisorZero, false);
});

test('zero-divisor check runs before the non-finite result check', () => {
  const r = calculate('1e308', '0', 'divide');
  assert.deepEqual(r, {
    ok: false,
    message: 'cannot divide by zero',
    invalid: { first: false, second: true },
    divisorZero: true,
  });
});

test('zero divisor is not reported for add or multiply with a zero right operand', () => {
  assert.equal(calculate('6', '0', 'multiply').value, 0);
  assert.equal(calculate('6', '0', 'multiply').ok, true);
});

// ---- formatNumber ----

test('formatNumber of 0.1 + 0.2 is 0.3', () => {
  assert.equal(formatNumber(0.1 + 0.2), '0.3');
});

test('formatNumber of 1.5e21 is exponent form', () => {
  assert.equal(formatNumber(1.5e21), '1.5e+21');
});

test('formatNumber of negative zero is 0', () => {
  assert.equal(formatNumber(-0), '0');
});

test('formatNumber of zero is 0', () => {
  assert.equal(formatNumber(0), '0');
});

test('formatNumber rounds to 12 significant digits', () => {
  assert.equal(formatNumber(1 / 3), '0.333333333333');
});

test('formatNumber of a value at 1e21 after rounding is 1e+21', () => {
  assert.equal(formatNumber(9.99999999999999e20), '1e+21');
});

test('formatNumber just under 1e-6 after rounding is plain 0.000001', () => {
  assert.equal(formatNumber(9.9999999999999e-7), '0.000001');
});

test('formatNumber of exactly 0.000001 is plain decimal', () => {
  assert.equal(formatNumber(0.000001), '0.000001');
});

test('formatNumber of 1.5e-7 is exponent form', () => {
  assert.equal(formatNumber(1.5e-7), '1.5e-7');
});

test('formatNumber of a negative tiny value is exponent form with minus', () => {
  assert.equal(formatNumber(-1.5e-7), '-1.5e-7');
});

test('formatNumber of -1.5e21 is exponent form with minus', () => {
  assert.equal(formatNumber(-1.5e21), '-1.5e+21');
});

test('formatNumber of 1e21 is exponent form', () => {
  assert.equal(formatNumber(1e21), '1e+21');
});

test('formatNumber of 1e20 stays plain decimal', () => {
  assert.equal(formatNumber(1e20), '100000000000000000000');
});

test('formatNumber of a negative plain value keeps the sign', () => {
  assert.equal(formatNumber(-2.5), '-2.5');
});

test('formatNumber keeps a plain value near 1.5 within tolerance', () => {
  assert.equal(formatNumber(1.5), '1.5');
  near(Number(formatNumber(1 / 4)), 0.25);
});

test('formatNumber of a large integer rounds to 12 digits then prints plain', () => {
  assert.equal(formatNumber(123456789012345678), '123456789012000000');
});
