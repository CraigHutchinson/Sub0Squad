import { formatNumber } from './app-group.js';

function fail(reason) {
  return { ok: false, reason };
}

export function compute(op, left, right) {
  if (!Number.isFinite(left) || !Number.isFinite(right)) {
    return fail('overflow');
  }
  if (op === 'divide' && right === 0) {
    return fail('divide-by-zero');
  }

  let raw;
  switch (op) {
    case 'add':
      raw = left + right;
      break;
    case 'subtract':
      raw = left - right;
      break;
    case 'multiply':
      raw = left * right;
      break;
    case 'divide':
      raw = left / right;
      break;
    default:
      return fail('not-a-number');
  }

  if (Number.isNaN(raw)) {
    return fail('not-a-number');
  }
  if (!Number.isFinite(raw)) {
    return fail('overflow');
  }
  if (raw === 0) {
    raw = 0; // normalise -0 to +0
  }

  const unrounded = raw;
  let value = Number(raw.toPrecision(12));
  if (value === 0) {
    value = 0; // normalise -0 to +0
  }
  if (!Number.isFinite(value)) {
    return fail('overflow');
  }

  const rounded = value !== unrounded;
  const display = formatNumber(value);
  return { ok: true, value, unrounded, display, rounded };
}
