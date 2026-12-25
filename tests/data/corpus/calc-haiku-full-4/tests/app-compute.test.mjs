import { test } from 'node:test';
import assert from 'node:assert/strict';
import { compute } from '../src/app-compute.js';

// Non-whole numbers are compared with a relative tolerance.
function near(got, want) {
  assert.equal(typeof got, 'number', `expected a number, got ${typeof got}`);
  assert.ok(
    Math.abs(got - want) <= 1e-9 * Math.abs(want) + 1e-12,
    `got ${got}, want ${want}`,
  );
}

function assertSuccess(result) {
  assert.equal(result.ok, true, `expected ok true, got ${JSON.stringify(result)}`);
}

function assertFailure(result, reason) {
  assert.equal(result.ok, false, `expected ok false, got ${JSON.stringify(result)}`);
  assert.equal(result.reason, reason);
}

test('add: 0.1 + 0.2 rounds to 0.3 and is flagged as rounded', () => {
  const r = compute('add', 0.1, 0.2);
  assertSuccess(r);
  near(r.value, 0.3);
  near(r.unrounded, 0.30000000000000004);
  assert.equal(r.display, '0.3');
  assert.equal(r.rounded, true);
});

test('add: whole numbers are exact and not rounded', () => {
  const r = compute('add', 2, 3);
  assertSuccess(r);
  assert.equal(r.value, 5);
  assert.equal(r.unrounded, 5);
  assert.equal(r.display, '5');
  assert.equal(r.rounded, false);
});

test('subtract: 1234567 - 4567 is 1,230,000 with grouping', () => {
  const r = compute('subtract', 1234567, 4567);
  assertSuccess(r);
  assert.equal(r.value, 1230000);
  assert.equal(r.unrounded, 1230000);
  assert.equal(r.display, '1,230,000');
  assert.equal(r.rounded, false);
});

test('subtract: a negative result keeps its sign', () => {
  const r = compute('subtract', 3, 10);
  assertSuccess(r);
  assert.equal(r.value, -7);
  assert.equal(r.unrounded, -7);
  assert.equal(r.display, '-7');
  assert.equal(r.rounded, false);
});

test('multiply: 12 * 4 is 48', () => {
  const r = compute('multiply', 12, 4);
  assertSuccess(r);
  assert.equal(r.value, 48);
  assert.equal(r.unrounded, 48);
  assert.equal(r.display, '48');
  assert.equal(r.rounded, false);
});

test('multiply: a fractional product keeps its decimals', () => {
  const r = compute('multiply', 0.5, 3);
  assertSuccess(r);
  near(r.value, 1.5);
  near(r.unrounded, 1.5);
  assert.equal(r.display, '1.5');
  assert.equal(r.rounded, true);
});

test('divide: 5 / 2 is 2.5', () => {
  const r = compute('divide', 5, 2);
  assertSuccess(r);
  near(r.value, 2.5);
  near(r.unrounded, 2.5);
  assert.equal(r.display, '2.5');
});

test('divide: 1 / 3 is rounded to twelve significant digits', () => {
  const r = compute('divide', 1, 3);
  assertSuccess(r);
  near(r.value, 0.333333333333);
  near(r.unrounded, 1 / 3);
  assert.equal(r.display, '0.333333333333');
  assert.equal(r.rounded, true);
});

test('divide: zero divisor 0 gives divide-by-zero', () => {
  assertFailure(compute('divide', 5, 0), 'divide-by-zero');
});

test('divide: zero divisor -0 gives divide-by-zero', () => {
  assertFailure(compute('divide', 5, -0), 'divide-by-zero');
});

test('divide: zero dividend and zero divisor 0 gives divide-by-zero', () => {
  assertFailure(compute('divide', 0, 0), 'divide-by-zero');
});

test('divide: zero dividend and zero divisor -0 gives divide-by-zero', () => {
  assertFailure(compute('divide', 0, -0), 'divide-by-zero');
});

test('divide: zero dividend with a non-zero divisor is 0', () => {
  const r = compute('divide', 0, 5);
  assertSuccess(r);
  assert.equal(r.value, 0);
  assert.equal(r.display, '0');
  assert.equal(r.rounded, false);
});

test('unknown operation name gives not-a-number', () => {
  assertFailure(compute('power', 2, 3), 'not-a-number');
});

test('unknown operation name with a zero divisor is not-a-number, not divide-by-zero', () => {
  assertFailure(compute('power', 2, 0), 'not-a-number');
});

test('non-finite operands give overflow', () => {
  assertFailure(compute('add', Infinity, 1), 'overflow');
  assertFailure(compute('subtract', -Infinity, 1), 'overflow');
  assertFailure(compute('multiply', NaN, 2), 'overflow');
  assertFailure(compute('divide', 1, Infinity), 'overflow');
});

test('multiply: 1e308 * 10 overflows', () => {
  assertFailure(compute('multiply', 1e308, 10), 'overflow');
});

test('multiply: a large negative product overflows', () => {
  assertFailure(compute('multiply', -1e308, 10), 'overflow');
});

test('add: two max-double values overflow', () => {
  assertFailure(
    compute('add', 1.7976931348623157e308, 1.7976931348623157e308),
    'overflow',
  );
});

test('max-double edge: max double plus 0 rounds to 1.79769313486e308', () => {
  const r = compute('add', 1.7976931348623157e308, 0);
  assertSuccess(r);
  near(r.value, 1.79769313486e308);
  near(r.unrounded, 1.7976931348623157e308);
  assert.equal(r.display, '1.79769313486e+308');
  assert.equal(r.rounded, true);
});

test('zero normalisation: -3 * 0 gives +0 for value and unrounded', () => {
  const r = compute('multiply', -3, 0);
  assertSuccess(r);
  assert.ok(Object.is(r.value, 0), `value should be +0, got ${r.value}`);
  assert.ok(Object.is(r.unrounded, 0), `unrounded should be +0, got ${r.unrounded}`);
  assert.equal(r.display, '0');
  assert.equal(r.rounded, false);
});

test('zero normalisation: 0 * -5 gives +0 for value and unrounded', () => {
  const r = compute('multiply', 0, -5);
  assertSuccess(r);
  assert.ok(Object.is(r.value, 0), `value should be +0, got ${r.value}`);
  assert.ok(Object.is(r.unrounded, 0), `unrounded should be +0, got ${r.unrounded}`);
  assert.equal(r.display, '0');
  assert.equal(r.rounded, false);
});

test('zero normalisation: -0 dividend gives +0 for value', () => {
  const r = compute('divide', -0, 5);
  assertSuccess(r);
  assert.ok(Object.is(r.value, 0), `value should be +0, got ${r.value}`);
  assert.equal(r.display, '0');
});
