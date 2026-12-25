import { test } from 'node:test';
import assert from 'node:assert/strict';
import { numberWords } from '../src/app-words.js';

test('every worked example returns exactly the contracted text', () => {
  const examples = [
    ['0', 'zero'],
    ['19', 'nineteen'],
    ['20', 'twenty'],
    ['48', 'forty-eight'],
    ['100', 'one hundred'],
    ['-3', 'negative three'],
    ['-0', 'negative zero'],
    ['1000', 'one thousand'],
    ['1000000', 'one million'],
    ['1000001', 'one million one'],
    ['2.50', 'two point five zero'],
    [
      '999999999999',
      'nine hundred ninety-nine billion nine hundred ninety-nine million nine hundred ninety-nine thousand nine hundred ninety-nine',
    ],
    ['1000000000000', '1000000000000'],
    ['1e3', '1e3'],
    ['', ''],
    ['-', '-'],
  ];
  for (const [input, expected] of examples) {
    assert.equal(numberWords(input), expected, `input ${JSON.stringify(input)}`);
  }
});

test('the computed result 48 is spoken as forty-eight', () => {
  // The calculator's result 6 * 8 is announced as its words.
  assert.equal(numberWords(String(6 * 8)), 'forty-eight');
  assert.equal(numberWords('48'), 'forty-eight');
});

test('a leading minus is spoken as negative and a leading plus is dropped', () => {
  assert.equal(numberWords('-3'), 'negative three');
  assert.equal(numberWords('-12'), 'negative twelve');
  assert.equal(numberWords('+3'), 'three');
  assert.equal(numberWords('+48'), 'forty-eight');
});

test('negative zero is spoken as negative zero', () => {
  assert.equal(numberWords('-0'), 'negative zero');
  assert.equal(numberWords('0'), 'zero');
});

test('units, teens, tens and hyphenated tens are spoken by the contract rules', () => {
  assert.equal(numberWords('1'), 'one');
  assert.equal(numberWords('13'), 'thirteen');
  assert.equal(numberWords('21'), 'twenty-one');
  assert.equal(numberWords('90'), 'ninety');
  assert.equal(numberWords('99'), 'ninety-nine');
});

test('hundreds are the unit word then hundred, with the rest joined by spaces', () => {
  assert.equal(numberWords('101'), 'one hundred one');
  assert.equal(numberWords('342'), 'three hundred forty-two');
  assert.equal(numberWords('900'), 'nine hundred');
});

test('the million and thousand groups are pinned, skipping zero groups', () => {
  assert.equal(numberWords('1000000'), 'one million');
  assert.equal(numberWords('1000001'), 'one million one');
  assert.equal(numberWords('1000'), 'one thousand');
  assert.equal(numberWords('1000000000'), 'one billion');
});

test('the 12-digit bound: 999999999999 is spoken in full, 13 digits is returned as digits', () => {
  assert.equal(
    numberWords('999999999999'),
    'nine hundred ninety-nine billion nine hundred ninety-nine million nine hundred ninety-nine thousand nine hundred ninety-nine',
  );
  assert.equal(numberWords('1000000000000'), '1000000000000');
});

test('plain decimals speak the whole part, point, then each fractional digit alone', () => {
  assert.equal(numberWords('2.50'), 'two point five zero');
  assert.equal(numberWords('0.5'), 'zero point five');
  assert.equal(numberWords('-0.5'), 'negative zero point five');
  assert.equal(numberWords('0.0'), 'zero point zero');
  assert.equal(
    numberWords('0.123456789012'),
    'zero point one two three four five six seven eight nine zero one two',
  );
});

test('exponent notation is returned trimmed and unchanged', () => {
  assert.equal(numberWords('1e3'), '1e3');
  assert.equal(numberWords('2E5'), '2E5');
});

test('empty text and a lone sign are returned unchanged', () => {
  assert.equal(numberWords(''), '');
  assert.equal(numberWords('-'), '-');
  assert.equal(numberWords('+'), '+');
});

test('surrounding whitespace is trimmed before speaking', () => {
  assert.equal(numberWords('  48  '), 'forty-eight');
  assert.equal(numberWords('\t-3\n'), 'negative three');
  assert.equal(numberWords('   '), '');
});

test('more than 12 integer digits or more than 12 fractional digits are returned trimmed and unchanged', () => {
  assert.equal(numberWords('1234567890123'), '1234567890123');
  assert.equal(numberWords('1234567890123.5'), '1234567890123.5');
  assert.equal(numberWords('0.1234567890123'), '0.1234567890123');
  assert.equal(numberWords('  1234567890123  '), '1234567890123');
});

test('other malformed input is returned trimmed and unchanged', () => {
  assert.equal(numberWords('1.2.3'), '1.2.3');
  assert.equal(numberWords('abc'), 'abc');
  assert.equal(numberWords('  abc  '), 'abc');
});
