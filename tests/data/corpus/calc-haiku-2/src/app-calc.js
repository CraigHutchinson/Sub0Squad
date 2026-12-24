// Pure arithmetic for the calculator. No imports, no DOM, no browser globals.
// Every function takes two JavaScript numbers and returns a plain object:
// { value } on success, or { error } for a zero divisor. No rounding is applied.

const ZERO_DIVISOR_ERROR = 'cannot divide by zero';

export function add(a, b) {
  return { value: a + b };
}

export function subtract(a, b) {
  return { value: a - b };
}

export function multiply(a, b) {
  return { value: a * b };
}

export function divide(a, b) {
  // b === 0 is true for both 0 and -0, so the check covers both.
  if (b === 0) {
    return { error: ZERO_DIVISOR_ERROR };
  }
  return { value: a / b };
}
