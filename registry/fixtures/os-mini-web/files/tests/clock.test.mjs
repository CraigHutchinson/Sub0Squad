import test from 'node:test';
import assert from 'node:assert/strict';
import { clockText } from '../src/apps/clock.js';

// intent: new
test('the time is hours, minutes and seconds', () => assert.equal(clockText(new Date(2026, 0, 2, 13, 45, 56)), '13:45:56'));
// intent: new
test('single digits are padded with a zero', () => assert.equal(clockText(new Date(2026, 0, 2, 3, 4, 5)), '03:04:05'));
// intent: new
test('midnight is 00:00:00', () => assert.equal(clockText(new Date(2026, 0, 2, 0, 0, 0)), '00:00:00'));
