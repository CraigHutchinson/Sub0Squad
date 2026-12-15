import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { createDom } from './helpers/dom-stub.mjs';
import { mount } from '../src/ui.js';

const KEYS = ['0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '.', '+', '-', '*', '/', '^', '(', ')', '!', 'sin(', 'C', 'DEL', '='];

function setup() {
  const { document, add } = createDom();
  const expr = add('input', { id: 'expr' });
  const result = add('output', { id: 'result' });
  const degrees = add('input', { id: 'degrees' });
  const buttons = KEYS.map((key) => add('button', { dataset: { key } }));
  mount(document);
  return {
    expr, result, degrees,
    press(key) { const b = buttons.find((x) => x.dataset.key === key); assert.ok(b, 'no key ' + key); b.click(); },
    keydown(key) { expr.dispatch('keydown', { key }); },
  };
}
function type(dom, keys) { for (const k of keys) dom.press(k); }

test('keys build the expression', () => {
  const dom = setup();
  type(dom, ['2', '+', '3']);
  assert.equal(dom.expr.value, '2+3');
});
test('equals shows the result', () => {
  const dom = setup();
  type(dom, ['2', '+', '3', '*', '4', '=']);
  assert.equal(dom.result.textContent, '14');
});
// intent: guard: the stub page leaves both fields empty, which is what clearing must give
test('C clears the expression and the result', () => {
  const dom = setup();
  type(dom, ['7', '=', 'C']);
  assert.equal(dom.expr.value, '');
  assert.equal(dom.result.textContent, '');
});
test('DEL removes the last character', () => {
  const dom = setup();
  type(dom, ['1', '2', 'DEL']);
  assert.equal(dom.expr.value, '1');
});
test('errors are shown, not thrown', () => {
  const dom = setup();
  type(dom, ['1', '/', '0', '=']);
  assert.ok(dom.result.textContent.startsWith('Error'));
});
test('Enter evaluates the typed expression', () => {
  const dom = setup();
  dom.expr.value = '2^3^2';
  dom.keydown('Enter');
  assert.equal(dom.result.textContent, '512');
});
test('degrees mode follows the checkbox', () => {
  const dom = setup();
  dom.degrees.checked = true;
  type(dom, ['sin(', '3', '0', ')', '=']);
  assert.equal(dom.result.textContent, '0.5');
});
test('the page has the required elements', () => {
  const html = fs.readFileSync(new URL('../index.html', import.meta.url), 'utf8');
  for (const needle of ['id="expr"', 'id="result"', 'id="degrees"', 'data-key="="', '<script type="module"'])
    assert.ok(html.includes(needle), needle);
});
