// Arithmetic for the calculator page. Plain numbers in, plain numbers out.
// No DOM or browser globals are referenced here.

export function add(a, b) {
  return a + b;
}

export function subtract(a, b) {
  return a - b;
}

export function multiply(a, b) {
  return a * b;
}

// Returns null when the divisor is zero (including -0), so the page can show
// "cannot divide by zero" instead of Infinity or NaN.
export function divide(a, b) {
  if (b === 0) {
    return null;
  }
  return a / b;
}

