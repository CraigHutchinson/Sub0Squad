import { test, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { start } from '../src/app-page.js';
import { add, subtract, multiply, divide } from '../src/app-arith.js';
import { parseNumber } from '../src/app-parse.js';
import { formatResult } from '../src/app-format.js';

const IDS = ['a', 'b', 'result', 'op-add', 'op-sub', 'op-mul', 'op-div'];

// Fake document: every element records its click/other listeners in one
// shared registry, and document-level listeners are recorded too, so a test
// can count every listener start() adds.
function makeDocument() {
  const registrations = [];
  const elements = new Map();
  for (const id of IDS) {
    elements.set(id, {
      id,
      value: '',
      textContent: '',
      addEventListener(type, fn) {
        registrations.push({ target: id, type, fn });
      },
    });
  }
  return {
    registrations,
    elements,
    getElementById(id) {
      return elements.get(id) ?? null;
    },
    addEventListener(type, fn) {
      registrations.push({ target: 'document', type, fn });
    },
  };
}

// Creates a fresh fake document, makes it the global document, and calls start().
function freshPage() {
  const doc = makeDocument();
  globalThis.document = doc;
  start();
  return doc;
}

function setInputs(doc, a, b) {
  doc.elements.get('a').value = a;
  doc.elements.get('b').value = b;
}

function resultText(doc) {
  return doc.elements.get('result').textContent;
}

// Invokes the first click listener registered on the button. The assertion
// makes a missing listener a clear failure instead of a TypeError.
function clickButton(doc, id) {
  const regs = doc.registrations.filter((r) => r.target === id && r.type === 'click');
  assert.ok(regs.length > 0, `no click listener registered on ${id}`);
  regs[0].fn({ type: 'click' });
}

afterEach(() => {
  delete globalThis.document;
});

const OPS = [
  { id: 'op-add', name: 'add', op: add },
  { id: 'op-sub', name: 'subtract', op: subtract },
  { id: 'op-mul', name: 'multiply', op: multiply },
  { id: 'op-div', name: 'divide', op: divide },
];

test('importing src/app-page.js gives a function named start', () => {
  // intent: guard: the stub already exports start; this only checks the export shape.
  assert.equal(typeof start, 'function');
  assert.equal(start.name, 'start');
});

test('start() leaves the result line blank until a button is pressed', () => {
  // intent: guard: the stub never writes the result, so this passes there too.
  const doc = freshPage();
  assert.equal(resultText(doc), '');
});

test('clicking plus with 2 and 3 shows 5', () => {
  const doc = freshPage();
  setInputs(doc, '2', '3');
  clickButton(doc, 'op-add');
  assert.equal(resultText(doc), '5');
});

test('clicking divide with 4 and 0 shows exactly "cannot divide by zero"', () => {
  const doc = freshPage();
  setInputs(doc, '4', '0');
  clickButton(doc, 'op-div');
  assert.equal(resultText(doc), 'cannot divide by zero');
});

test('divide by negative zero also shows "cannot divide by zero"', () => {
  const doc = freshPage();
  setInputs(doc, '5', '-0');
  clickButton(doc, 'op-div');
  assert.equal(resultText(doc), 'cannot divide by zero');
});

test('dividing zero by zero shows "cannot divide by zero", not NaN', () => {
  const doc = freshPage();
  setInputs(doc, '0', '0');
  clickButton(doc, 'op-div');
  assert.equal(resultText(doc), 'cannot divide by zero');
});

const ZERO_CASES = [
  { id: 'op-add', expected: '5' },
  { id: 'op-sub', expected: '-5' },
  { id: 'op-mul', expected: '0' },
  { id: 'op-div', expected: '0' },
];

for (const { id, expected } of ZERO_CASES) {
  test(`with a=0 and b=5, ${id} shows ${expected}`, () => {
    const doc = freshPage();
    setInputs(doc, '0', '5');
    clickButton(doc, id);
    assert.equal(resultText(doc), expected);
  });
}

test('with a empty and b "x", plus shows "first input is empty"', () => {
  const doc = freshPage();
  setInputs(doc, '', 'x');
  clickButton(doc, 'op-add');
  assert.equal(resultText(doc), 'first input is empty');
});

for (const { id } of OPS) {
  test(`with a=7 and b empty, ${id} shows "second input is empty", never NaN`, () => {
    const doc = freshPage();
    setInputs(doc, '7', '');
    clickButton(doc, id);
    const text = resultText(doc);
    assert.equal(text, 'second input is empty');
    assert.ok(!text.includes('NaN'));
  });
}

test('when both inputs are invalid, the first input message wins', () => {
  const doc = freshPage();
  setInputs(doc, 'x', '');
  clickButton(doc, 'op-mul');
  assert.equal(resultText(doc), 'first input is not a number');
});

test('when both inputs are empty, the first input message wins', () => {
  const doc = freshPage();
  setInputs(doc, '', '');
  clickButton(doc, 'op-sub');
  assert.equal(resultText(doc), 'first input is empty');
});

test('a non-finite second input is refused with the second-input message', () => {
  const doc = freshPage();
  setInputs(doc, '1', 'Infinity');
  clickButton(doc, 'op-add');
  assert.equal(resultText(doc), 'second input is not a number');
});

test('surrounding spaces in an input are ignored', () => {
  const doc = freshPage();
  setInputs(doc, ' 2 ', '3');
  clickButton(doc, 'op-add');
  assert.equal(resultText(doc), '5');
});

test('a decimal sum is rounded for display: 0.1 plus 0.2 shows 0.3', () => {
  const doc = freshPage();
  setInputs(doc, '0.1', '0.2');
  clickButton(doc, 'op-add');
  assert.equal(resultText(doc), '0.3');
});

test('inputs are read at click time, not when start() runs', () => {
  const doc = freshPage();
  setInputs(doc, '6', '2');
  clickButton(doc, 'op-div');
  assert.equal(resultText(doc), '3');
});

test('changing an input without clicking leaves the previous result showing', () => {
  const doc = freshPage();
  setInputs(doc, '2', '3');
  clickButton(doc, 'op-add');
  doc.elements.get('a').value = '10';
  assert.equal(resultText(doc), '5');
});

test('start() registers exactly four click listeners and no other listener', () => {
  const doc = freshPage();
  assert.equal(doc.registrations.length, 4);
  for (const reg of doc.registrations) {
    assert.equal(reg.type, 'click');
    assert.notEqual(reg.target, 'document');
  }
  const targets = doc.registrations.map((r) => r.target).sort();
  assert.deepEqual(targets, ['op-add', 'op-div', 'op-mul', 'op-sub']);
});

test('start() adds no input or change listener on any element', () => {
  const doc = freshPage();
  const forbidden = doc.registrations.filter((r) => r.type === 'input' || r.type === 'change');
  assert.deepEqual(forbidden, []);
});

for (const { id, name, op } of OPS) {
  test(`${id} gives the result of the imported ${name} on 7 and 2`, () => {
    const a = parseNumber('7', 'first');
    const b = parseNumber('2', 'second');
    assert.equal(a.ok, true);
    assert.equal(b.ok, true);
    const expected = formatResult(op(a.value, b.value));

    // Sanity check on the test itself: the four operations must give four
    // different answers here, or a wrong operation could pass unnoticed.
    const all = new Set(OPS.map((o) => formatResult(o.op(7, 2))));
    assert.equal(all.size, 4);

    const doc = freshPage();
    setInputs(doc, '7', '2');
    clickButton(doc, id);
    assert.equal(resultText(doc), expected);
  });
}
