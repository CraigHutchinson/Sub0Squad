import test from 'node:test';
import assert from 'node:assert/strict';
import { createDom } from './helpers/dom-stub.mjs';
import { mount } from '../src/shell.js';

const open = () => {
  const { document, add } = createDom();
  add('main', { id: 'desktop' });
  add('nav', { id: 'taskbar' });
  mount(document);
  return document;
};

// intent: new
test('the taskbar has a button for the clock app', () => assert.ok(open().querySelector('button[data-app="clock"]')));
// intent: guard: nothing is open before a click, which the stub also satisfies
test('the desktop starts empty', () => assert.equal(open().querySelectorAll('section').length, 0));
// intent: new
test('a click on the clock button opens its window', () => {
  const document = open();
  document.querySelector('button[data-app="clock"]').click();
  assert.equal(document.querySelectorAll('section').length, 1);
  assert.match(document.querySelector('section').querySelector('p').textContent, /^\d\d:\d\d:\d\d$/);
});
// intent: new
test('the close button removes the window', () => {
  const document = open();
  document.querySelector('button[data-app="clock"]').click();
  document.querySelector('button[data-close="clock"]').click();
  assert.equal(document.querySelectorAll('section').length, 0);
});
