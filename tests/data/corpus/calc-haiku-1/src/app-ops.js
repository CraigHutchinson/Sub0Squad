// Pure arithmetic for the calculator page. Holds no state and has no imports.
// Operands are plain unitless JavaScript numbers; no finiteness validation happens here.

const DIVIDE_BY_ZERO_MESSAGE = 'cannot divide by zero';

/**
 * Returns a + b as a raw floating-point number, without rounding.
 * @param {number} a
 * @param {number} b
 * @returns {number}
 */
export function add(a, b) {
  return a + b;
}

/**
 * Returns a - b as a raw floating-point number, without rounding.
 * @param {number} a
 * @param {number} b
 * @returns {number}
 */
export function subtract(a, b) {
  return a - b;
}

/**
 * Returns a * b as a raw floating-point number, without rounding.
 * @param {number} a
 * @param {number} b
 * @returns {number}
 */
export function multiply(a, b) {
  return a * b;
}

/**
 * Divides a by b.
 * A divisor of 0, -0 or 0.0 (all compare equal to 0) yields the zero-divisor error.
 * Otherwise yields {ok: true, value}. Adding 0 turns a negative-zero quotient into +0.
 * @param {number} a
 * @param {number} b
 * @returns {{ok: true, value: number} | {ok: false, error: string}}
 */
export function divide(a, b) {
  if (b === 0) {
    return { ok: false, error: DIVIDE_BY_ZERO_MESSAGE };
  }
  return { ok: true, value: a / b + 0 };
}
