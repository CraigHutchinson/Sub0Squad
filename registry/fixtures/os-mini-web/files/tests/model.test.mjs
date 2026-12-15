import test from 'node:test';
import assert from 'node:assert/strict';
import { createWindows } from '../src/wm/model.js';

// intent: new
test('a window that is opened is listed', () => {
  const windows = createWindows();
  windows.open('a');
  assert.deepEqual(windows.list(), ['a']);
});
// intent: new
test('the window opened last is in front', () => {
  const windows = createWindows();
  windows.open('a');
  windows.open('b');
  assert.equal(windows.top(), 'b');
});
// intent: new
test('focusing a window brings it to the front', () => {
  const windows = createWindows();
  windows.open('a');
  windows.open('b');
  windows.focus('a');
  assert.deepEqual(windows.list(), ['b', 'a']);
});
// intent: new
test('opening an open window focuses it and does not list it twice', () => {
  const windows = createWindows();
  windows.open('a');
  windows.open('b');
  windows.open('a');
  assert.deepEqual(windows.list(), ['b', 'a']);
});
// intent: new
test('a closed window is gone and nothing is in front of an empty desktop', () => {
  const windows = createWindows();
  windows.open('a');
  windows.close('a');
  assert.deepEqual(windows.list(), []);
  assert.equal(windows.top(), null);
});
