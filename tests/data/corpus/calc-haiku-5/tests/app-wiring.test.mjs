import { test } from 'node:test';
import assert from 'node:assert/strict';
import { start } from '../src/app-wiring.js';
import { compute, DivideByZeroError } from '../src/app-arith.js';
import { parseOperand } from '../src/app-operand.js';

const OPS = ['add', 'subtract', 'multiply', 'divide'];
const SIX_AND_THREE = { add: '9', subtract: '3', multiply: '18', divide: '2' };
const TWENTY_ZEROS_ONE = '1' + '0'.repeat(20);
const TOO_LONG = '1' + '0'.repeat(200);

function makeElement(value) {
  const listeners = {};
  return {
    value,
    textContent: '',
    listeners,
    addEventListener(type, fn) {
      if (!Object.hasOwn(listeners, type)) {
        listeners[type] = [];
      }
      listeners[type].push(fn);
    },
  };
}

function makeDoc({ a = '', b = '' } = {}) {
  const aEl = makeElement(a);
  const bEl = makeElement(b);
  const resultEl = makeElement('');
  const byId = new Map([
    ['a', aEl],
    ['b', bEl],
    ['result', resultEl],
  ]);
  const buttons = OPS.map((op) => {
    const button = makeElement('');
    button.getAttribute = (name) => (name === 'data-op' ? op : null);
    return button;
  });
  const doc = {
    getElementById(id) {
      return byId.has(id) ? byId.get(id) : null;
    },
    querySelectorAll(selector) {
      return selector === '[data-op]' ? buttons : [];
    },
  };
  return { doc, a: aEl, b: bEl, result: resultEl, buttons };
}

function clickOp(ctx, name) {
  const button = ctx.buttons.find((btn) => btn.getAttribute('data-op') === name);
  assert.ok(button, `no button with data-op="${name}"`);
  const handlers = button.listeners.click;
  assert.ok(Array.isArray(handlers) && handlers.length > 0, `no click listener on ${name}`);
  handlers[0]();
}

function inputOn(ctx, id) {
  const el = id === 'a' ? ctx.a : ctx.b;
  const handlers = el.listeners.input;
  assert.ok(Array.isArray(handlers) && handlers.length > 0, `no input listener on ${id}`);
  handlers[0]();
}

test('start wires exactly one click listener on each operation button', () => {
  const ctx = makeDoc({ a: '6', b: '3' });
  start(ctx.doc);
  assert.equal(ctx.buttons.length, 4);
  for (const button of ctx.buttons) {
    const op = button.getAttribute('data-op');
    const handlers = button.listeners.click;
    assert.ok(Array.isArray(handlers), `${op} has no click listener array`);
    assert.equal(handlers.length, 1, `${op} click listener count`);
  }
});

test('start wires exactly one input listener on a and one on b, and no other listener types', () => {
  const ctx = makeDoc({ a: '6', b: '3' });
  start(ctx.doc);
  for (const [name, el] of [['a', ctx.a], ['b', ctx.b]]) {
    const handlers = el.listeners.input;
    assert.ok(Array.isArray(handlers), `${name} has no input listener array`);
    assert.equal(handlers.length, 1, `${name} input listener count`);
    assert.deepEqual(Object.keys(el.listeners), ['input'], `${name} listener types`);
  }
});

for (const [op, expected] of Object.entries(SIX_AND_THREE)) {
  test(`${op} of 6 and 3 shows ${expected}`, () => {
    const ctx = makeDoc({ a: '6', b: '3' });
    start(ctx.doc);
    clickOp(ctx, op);
    assert.equal(ctx.result.textContent, expected);
  });
}

test('the arithmetic module agrees with the expected results for 6 and 3', () => {
  for (const [op, expected] of Object.entries(SIX_AND_THREE)) {
    assert.equal(compute(op, 6, 3), Number(expected), `compute(${op}, 6, 3)`);
  }
});

test('divide by zero shows "cannot divide by zero"', () => {
  const ctx = makeDoc({ a: '5', b: '0' });
  start(ctx.doc);
  clickOp(ctx, 'divide');
  assert.equal(ctx.result.textContent, 'cannot divide by zero');
});

test('the arithmetic module throws DivideByZeroError with the shown message', () => {
  assert.throws(() => compute('divide', 5, 0), DivideByZeroError);
  assert.throws(() => compute('divide', 5, 0), {
    name: 'DivideByZeroError',
    message: 'cannot divide by zero',
  });
});

test('divide by -0 shows "cannot divide by zero" and the click handler does not throw', () => {
  const ctx = makeDoc({ a: '5', b: '-0' });
  start(ctx.doc);
  assert.doesNotThrow(() => clickOp(ctx, 'divide'));
  assert.equal(ctx.result.textContent, 'cannot divide by zero');
});

test('after the divide-by-zero message, b set to 2 and the b input shows 2.5 with no button click', () => {
  const ctx = makeDoc({ a: '5', b: '0' });
  start(ctx.doc);
  clickOp(ctx, 'divide');
  assert.equal(ctx.result.textContent, 'cannot divide by zero');
  ctx.b.value = '2';
  inputOn(ctx, 'b');
  assert.equal(ctx.result.textContent, '2.5');
});

for (const op of OPS) {
  test(`an empty first operand with ${op} shows "please enter a number" without throwing`, () => {
    const ctx = makeDoc({ a: '', b: '3' });
    start(ctx.doc);
    assert.doesNotThrow(() => clickOp(ctx, op));
    assert.equal(ctx.result.textContent, 'please enter a number');
  });
}

test('the operand module rejects an empty operand and a 201-digit operand with the shown message', () => {
  assert.throws(() => parseOperand(''), { message: 'please enter a number' });
  assert.throws(() => parseOperand(TOO_LONG), { message: 'please enter a number' });
});

test('a 201-digit first operand with multiply shows "please enter a number" without throwing', () => {
  const ctx = makeDoc({ a: TOO_LONG, b: '2' });
  start(ctx.doc);
  assert.doesNotThrow(() => clickOp(ctx, 'multiply'));
  assert.equal(ctx.result.textContent, 'please enter a number');
});

test('the operand module reads 1 followed by 20 zeros as 1e20', () => {
  assert.equal(parseOperand(TWENTY_ZEROS_ONE), 1e20);
});

test('the product of two 1-then-20-zero operands is finite, so the too-large message is not overflow', () => {
  const big = parseOperand(TWENTY_ZEROS_ONE);
  const product = compute('multiply', big, big);
  assert.equal(Number.isFinite(product), true);
  assert.ok(Math.abs(product - 1e40) / 1e40 < 1e-12);
});

test('1 followed by 20 zeros times the same with multiply shows "result is too large" without throwing', () => {
  const ctx = makeDoc({ a: TWENTY_ZEROS_ONE, b: TWENTY_ZEROS_ONE });
  start(ctx.doc);
  assert.doesNotThrow(() => clickOp(ctx, 'multiply'));
  assert.equal(ctx.result.textContent, 'result is too large');
});

test('before any button click, the a input leaves the result empty', () => {
  const ctx = makeDoc({ a: '6', b: '3' });
  start(ctx.doc);
  inputOn(ctx, 'a');
  assert.equal(ctx.result.textContent, '');
});

test('before any button click, the b input leaves the result empty', () => {
  const ctx = makeDoc({ a: '6', b: '3' });
  start(ctx.doc);
  inputOn(ctx, 'b');
  assert.equal(ctx.result.textContent, '');
});

test('a second start on a new document starts with an empty result and does not share state', () => {
  const one = makeDoc({ a: '6', b: '3' });
  start(one.doc);
  clickOp(one, 'add');
  assert.equal(one.result.textContent, '9');

  const two = makeDoc({ a: '6', b: '3' });
  start(two.doc);
  inputOn(two, 'a');
  assert.equal(two.result.textContent, '');
});
