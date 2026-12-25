import { test } from 'node:test';
import assert from 'node:assert/strict';
import { makeEntry, pushEntry, recallOf } from '../src/app-tape.js';

function okOutcome(value, display, rounded = false) {
  return { ok: true, value, display, rounded };
}

// Entry number i, with operands typed as plain integers and `at` set to i.
function entryAt(i) {
  return makeEntry('add', String(i), '1', okOutcome(i + 1, String(i + 1)), i);
}

// A full tape of eight entries, newest first: tape[0] is at 8, tape[7] is at 1.
function fullTape() {
  return Array.from({ length: 8 }, (_, k) => entryAt(8 - k));
}

test('makeEntry stores op, raw operands, outcome and time as given', () => {
  const outcome = okOutcome(48, '48');
  const entry = makeEntry('multiply', '12', '4', outcome, 1000);
  assert.deepStrictEqual(entry, {
    op: 'multiply',
    left: '12',
    right: '4',
    outcome: { ok: true, value: 48, display: '48', rounded: false },
    at: 1000,
  });
});

test('makeEntry keeps the typed text and never swaps in a rounded value', () => {
  const entry = makeEntry('add', '1e3', '2', okOutcome(1002, '1,002'), 7);
  assert.equal(entry.left, '1e3');
  assert.notEqual(entry.left, '1000');
  assert.equal(entry.right, '2');
});

test('pushEntry onto an empty tape gives a one-entry tape', () => {
  const entry = makeEntry('add', '1', '2', { ok: false, reason: 'divide-by-zero' }, 5);
  assert.deepStrictEqual(pushEntry([], entry), [entry]);
});

test('pushEntry puts the newest entry first', () => {
  const older = entryAt(1);
  const newer = entryAt(2);
  const tape = pushEntry([older], newer);
  assert.equal(tape.length, 2);
  assert.equal(tape[0], newer);
  assert.equal(tape[1], older);
});

test('pushEntry keeps the existing entries in their order after the new one', () => {
  const tape = fullTape();
  const ninth = entryAt(9);
  const result = pushEntry(tape, ninth);
  assert.deepStrictEqual(result, [ninth, ...tape.slice(0, 7)]);
});

test('pushing nine entries leaves exactly eight, with the oldest dropped', () => {
  let tape = [];
  for (let i = 1; i <= 9; i += 1) {
    tape = pushEntry(tape, entryAt(i));
  }
  assert.equal(tape.length, 8);
  assert.deepStrictEqual(
    tape.map((e) => e.at),
    [9, 8, 7, 6, 5, 4, 3, 2],
  );
});

test('pushEntry does not mutate its input array', () => {
  // intent: guard: the stub returns a new array and leaves the input alone, so this passes there; it fails if pushEntry mutates its input.
  const tape = fullTape();
  const before = structuredClone(tape);
  const result = pushEntry(tape, entryAt(9));
  assert.equal(tape.length, 8);
  assert.deepStrictEqual(tape, before);
  assert.notEqual(result, tape);
});

test('pushEntry treats a tape that is not an array as empty', () => {
  const entry = entryAt(1);
  assert.deepStrictEqual(pushEntry(null, entry), [entry]);
  assert.deepStrictEqual(pushEntry(undefined, entry), [entry]);
  assert.deepStrictEqual(pushEntry({}, entry), [entry]);
});

test('a failure outcome is stored unchanged', () => {
  const outcome = { ok: false, reason: 'divide-by-zero' };
  const entry = makeEntry('divide', '1', '0', outcome, 3);
  assert.deepStrictEqual(entry, {
    op: 'divide',
    left: '1',
    right: '0',
    outcome: { ok: false, reason: 'divide-by-zero' },
    at: 3,
  });
  const tape = pushEntry([], entry);
  assert.deepStrictEqual(tape[0].outcome, { ok: false, reason: 'divide-by-zero' });
});

test('recallOf returns the op and the raw typed operands', () => {
  const entry = makeEntry('add', '1e3', '2', okOutcome(1002, '1,002'), 7);
  assert.deepStrictEqual(recallOf(entry), { op: 'add', a: '1e3', b: '2' });
});

test('recallOf gives back the typed text exactly, not a rounded value', () => {
  const entry = makeEntry('add', '1e3', '2', okOutcome(1002, '1,002'), 7);
  const recalled = recallOf(entry);
  assert.equal(recalled.a, '1e3');
  assert.notEqual(recalled.a, '1000');
});

test('recallOf keeps each raw form exactly as typed', () => {
  for (const raw of ['1.50', '-0', ' 7 ', '0x1F']) {
    const entry = makeEntry('subtract', raw, raw, okOutcome(0, '0'), 1);
    assert.deepStrictEqual(recallOf(entry), { op: 'subtract', a: raw, b: raw });
  }
});

