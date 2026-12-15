import test from 'node:test';
import assert from 'node:assert/strict';
import { createWindows } from '../src/wm/model.js';
import { clockText } from '../src/apps/clock.js';

// intent: new
test('the clock app can be opened as a window and is in front', () => {
  const windows = createWindows();
  windows.open('clock');
  assert.equal(windows.top(), 'clock');
});
// intent: new
test('the clock app shows a time that is eight characters long', () => assert.equal(clockText(new Date(2026, 5, 7, 8, 9, 10)).length, 8));
// intent: new
test('closing the clock leaves the desktop empty', () => {
  const windows = createWindows();
  windows.open('clock');
  windows.close('clock');
  assert.deepEqual(windows.list(), []);
});
