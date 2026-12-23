import test from 'node:test';
import assert from 'node:assert/strict';
import { createDom } from './helpers/dom-stub.mjs';
import { mount } from '../src/page.js';

const open = () => {
  const { document, add } = createDom();
  add('textarea', { id: 'text' });
  add('output', { id: 'stats' });
  mount(document);
  return { input: document.getElementById('text'), output: document.getElementById('stats') };
};
const type = (input, value) => { input.value = value; input.dispatch('input'); };

test('the page starts with the counts of an empty text', () => assert.equal(open().output.textContent, '0 words, 0 characters'));
test('typing shows the counts', () => {
  const { input, output } = open();
  type(input, 'to be or');
  assert.equal(output.textContent, '3 words, 8 characters, longest: to');
});
test('one word is said in the singular', () => {
  const { input, output } = open();
  type(input, 'hello');
  assert.equal(output.textContent, '1 word, 5 characters, longest: hello');
});
