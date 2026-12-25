import { test } from 'node:test';
import assert from 'node:assert/strict';
import { announce } from '../src/app-speech.js';
import { messageFor, operationInfo } from '../src/app-messages.js';
import { numberWords } from '../src/app-words.js';

const ok = (value, display) => ({ ok: true, value, unrounded: value, display, rounded: false });
const failed = (reason) => ({ ok: false, reason });

test('multiply announces the operands, the word and the result', () => {
  assert.strictEqual(
    announce('multiply', '12', '4', ok(48, '48')),
    'twelve multiplied by four equals forty-eight',
  );
});

test('a failed divide announces only the failure message', () => {
  assert.strictEqual(announce('divide', '5', '0', failed('divide-by-zero')), 'cannot divide by zero');
});

test('a failure returns messageFor(reason) exactly for other reasons too', () => {
  assert.strictEqual(announce('add', '1', '2', failed('overflow')), messageFor('overflow'));
  assert.strictEqual(announce('add', 'x', '2', failed('malformed')), messageFor('malformed'));
});

test('a negative left operand and a negative result are spoken as negative', () => {
  assert.strictEqual(
    announce('add', '-3', '2', ok(-1, '-1')),
    'negative three plus two equals negative one',
  );
});

test('a decimal result is spoken digit by digit after point', () => {
  assert.strictEqual(
    announce('divide', '1', '4', ok(0.25, '0.25')),
    'one divided by four equals zero point two five',
  );
});

test('a negative decimal result is spoken with negative and point', () => {
  assert.strictEqual(
    announce('subtract', '0', '0.5', ok(-0.5, '-0.5')),
    'zero minus zero point five equals negative zero point five',
  );
});

test('each operation uses the word from operationInfo', () => {
  for (const op of ['add', 'subtract', 'multiply', 'divide']) {
    const info = operationInfo(op);
    assert.ok(info, `operationInfo missing for ${op}`);
    assert.strictEqual(
      announce(op, '2', '3', ok(5, '5')),
      `${numberWords('2')} ${info.word} ${numberWords('3')} equals ${numberWords('5')}`,
    );
  }
});

test('a display with a thousands comma gives the same result words as the bare number', () => {
  const withComma = announce('add', '1234', '0', ok(1234, '1,234'));
  const bare = announce('add', '1234', '0', ok(1234, '1234'));
  assert.strictEqual(withComma, bare);
  assert.ok(withComma.endsWith(`equals ${numberWords('1234')}`));
});

test('the operands are trimmed before they are spoken', () => {
  assert.strictEqual(
    announce('multiply', '  12 ', ' 4\t', ok(48, '48')),
    'twelve multiplied by four equals forty-eight',
  );
});

test('an unknown operation returns the empty string', () => {
  // intent: guard: the stub also returns '' here, so this passes against it.
  assert.strictEqual(announce('power', '2', '3', ok(8, '8')), '');
});

test('a non-object outcome returns the empty string', () => {
  // intent: guard: the stub also returns '' here, so this passes against it.
  assert.strictEqual(announce('add', '1', '2', null), '');
  assert.strictEqual(announce('add', '1', '2', 5), '');
});
