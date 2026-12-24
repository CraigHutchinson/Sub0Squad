import { test } from 'node:test';
import assert from 'node:assert/strict';
import { describe, DIVIDE_BY_ZERO_TEXT, INVALID_INPUT_TEXT } from '../src/app-result.js';
import { calculate } from '../src/app-calc.js';

test('exports the pinned texts for divide-by-zero and invalid input', () => {
  assert.equal(DIVIDE_BY_ZERO_TEXT, 'cannot divide by zero');
  assert.equal(INVALID_INPUT_TEXT, 'please enter two numbers');
});

test('divide-by-zero failure reads exactly cannot divide by zero', () => {
  assert.equal(describe({ ok: false, error: 'divide-by-zero' }), 'cannot divide by zero');
  assert.equal(describe({ ok: false, error: 'divide-by-zero' }), DIVIDE_BY_ZERO_TEXT);
});

test('a real divide by zero from calculate reads exactly cannot divide by zero', () => {
  const outcome = calculate('divide', 5, 0);
  assert.deepEqual(outcome, { ok: false, error: 'divide-by-zero' });
  assert.equal(describe(outcome), 'cannot divide by zero');
});

test('a whole success value reads as its plain string', () => {
  assert.equal(describe({ ok: true, value: 18 }), '18');
});

test('a fractional success value reads as its plain string', () => {
  assert.equal(describe({ ok: true, value: 0.5 }), '0.5');
});

test('negative zero reads as 0', () => {
  assert.equal(describe({ ok: true, value: -0 }), '0');
});

test('invalid-input failure reads the invalid input text', () => {
  const text = describe({ ok: false, error: 'invalid-input' });
  assert.equal(text, 'please enter two numbers');
  assert.equal(text, INVALID_INPUT_TEXT);
  assert.ok(text.includes('numbers'));
  assert.notEqual(text, 'cannot divide by zero');
});

test('null outcome reads a non-empty invalid input text, not NaN or Infinity', () => {
  const text = describe(null);
  assert.equal(typeof text, 'string');
  assert.ok(text.length > 0);
  assert.notEqual(text, 'cannot divide by zero');
  assert.ok(!text.includes('NaN'));
  assert.ok(!text.includes('Infinity'));
  assert.equal(text, 'please enter two numbers');
});

test('undefined outcome reads the invalid input text', () => {
  assert.equal(describe(undefined), 'please enter two numbers');
});

test('an unknown error value reads the invalid input text', () => {
  assert.equal(describe({ ok: false, error: 'other' }), 'please enter two numbers');
  assert.equal(describe({ ok: false, error: 'other' }), INVALID_INPUT_TEXT);
});

test('odd outcome shapes read the invalid input text and never throw', () => {
  const shapes = [
    {},
    { ok: false },
    { ok: false, error: null },
    { ok: 'true', value: 1 },
    'text',
    42,
  ];
  for (const shape of shapes) {
    let text;
    assert.doesNotThrow(() => {
      text = describe(shape);
    });
    assert.equal(text, 'please enter two numbers', `shape ${JSON.stringify(shape)}`);
  }
});

test('no failure outcome produces text containing NaN or Infinity', () => {
  const failures = [
    { ok: false, error: 'divide-by-zero' },
    { ok: false, error: 'invalid-input' },
    { ok: false, error: 'other' },
    null,
    undefined,
    calculate('divide', NaN, 2),
    calculate('plus', Infinity, 1),
    calculate('times', 2, NaN),
    calculate('minus', -Infinity, 3),
    calculate('divide', 1, 0),
    calculate('nope', 1, 2),
  ];
  for (const outcome of failures) {
    const text = describe(outcome);
    assert.equal(typeof text, 'string');
    assert.ok(text.length > 0, `empty text for ${JSON.stringify(outcome)}`);
    assert.ok(!text.includes('NaN'), `NaN in ${text}`);
    assert.ok(!text.includes('Infinity'), `Infinity in ${text}`);
  }
});
