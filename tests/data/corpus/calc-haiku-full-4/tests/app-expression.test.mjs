import { test } from 'node:test';
import assert from 'node:assert/strict';
import { expressionText } from '../src/app-expression.js';
import { operationInfo } from '../src/app-messages.js';

// Symbols as the contract fixes them: + (U+002B), − (U+2212), × (U+00D7), ÷ (U+00F7).
const SYMBOLS = Object.freeze({
  add: '+',
  subtract: '\u2212',
  multiply: '\u00D7',
  divide: '\u00F7',
});

test('add with a result', () => {
  assert.equal(expressionText('2', 'add', '3', '5'), '2 + 3 = 5');
});

test('subtract with a result', () => {
  assert.equal(expressionText('9', 'subtract', '4', '5'), '9 \u2212 4 = 5');
});

test('multiply with a result', () => {
  assert.equal(expressionText('12', 'multiply', '4', '48'), '12 \u00D7 4 = 48');
});

test('divide with a result', () => {
  assert.equal(expressionText('8', 'divide', '2', '4'), '8 \u00F7 2 = 4');
});

test('add without a result', () => {
  assert.equal(expressionText('2', 'add', '3', null), '2 + 3');
});

test('subtract without a result', () => {
  assert.equal(expressionText('9', 'subtract', '4', null), '9 \u2212 4');
});

test('multiply without a result', () => {
  assert.equal(expressionText('12', 'multiply', '4', null), '12 \u00D7 4');
});

test('divide without a result', () => {
  assert.equal(expressionText('5', 'divide', '0', null), '5 \u00F7 0');
});

test('each operation uses the symbol given by operationInfo', () => {
  for (const op of Object.keys(SYMBOLS)) {
    const info = operationInfo(op);
    assert.equal(info.symbol, SYMBOLS[op], `operationInfo(${op}).symbol`);
    assert.equal(
      expressionText('a', op, 'b', null),
      `a ${SYMBOLS[op]} b`,
      `expression for ${op}`,
    );
  }
});

test('a result of null, undefined or empty string adds no result part for any operation', () => {
  for (const op of Object.keys(SYMBOLS)) {
    const bare = `6 ${SYMBOLS[op]} 2`;
    assert.equal(expressionText('6', op, '2', null), bare, `${op} with null`);
    assert.equal(expressionText('6', op, '2', undefined), bare, `${op} with undefined`);
    assert.equal(expressionText('6', op, '2', ''), bare, `${op} with empty string`);
  }
});

test('a non-empty result is appended after " = " exactly as passed', () => {
  assert.equal(expressionText('1', 'divide', '3', '0.3333'), '1 \u00F7 3 = 0.3333');
  assert.equal(expressionText('1000', 'add', '1', '1,001'), '1000 + 1 = 1,001');
});

test('the contract example with a decimal and an exponent operand', () => {
  assert.equal(
    expressionText('1e3', 'subtract', '2.50', '997.5'),
    '1e3 \u2212 2.50 = 997.5',
  );
});

test('a negative operand with no result', () => {
  assert.equal(expressionText('-4', 'add', '1.5', ''), '-4 + 1.5');
});

test('operands are used verbatim, not trimmed or reformatted', () => {
  assert.equal(expressionText('1e3', 'add', '-4', null), '1e3 + -4');
  assert.equal(expressionText(' 7 ', 'multiply', '0.0', null), ' 7  \u00D7 0.0');
  assert.equal(expressionText('+5', 'subtract', '00.10', null), '+5 \u2212 00.10');
});

test('an unknown operation name returns an empty string', () => {
  assert.equal(expressionText('7', 'frobnicate', '2', '14'), '');
  assert.equal(expressionText('7', 'frobnicate', '2', null), '');
});

test('names that only exist on Object.prototype are not operations', () => {
  assert.equal(expressionText('7', 'toString', '2', null), '');
  assert.equal(expressionText('7', 'constructor', '2', '14'), '');
});

test('an empty operation name returns an empty string', () => {
  assert.equal(expressionText('7', '', '2', null), '');
});
