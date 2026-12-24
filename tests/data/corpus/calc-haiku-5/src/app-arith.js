export class DivideByZeroError extends Error {
  constructor() {
    super('cannot divide by zero');
    this.name = 'DivideByZeroError';
  }
}

export function add(a, b) {
  return a + b;
}

export function subtract(a, b) {
  return a - b;
}

export function multiply(a, b) {
  return a * b;
}

export function divide(a, b) {
  // b === 0 is true for both 0 and -0, so one comparison covers both.
  if (b === 0) {
    throw new DivideByZeroError();
  }
  return a / b;
}

export function compute(op, a, b) {
  if (typeof op !== 'string') {
    throw new TypeError(`operation must be a string, got ${typeof op}`);
  }
  switch (op) {
    case 'add':
      return add(a, b);
    case 'subtract':
      return subtract(a, b);
    case 'multiply':
      return multiply(a, b);
    case 'divide':
      return divide(a, b);
    default:
      throw new TypeError(`unknown operation: ${op}`);
  }
}

export function operations() {
  return ['add', 'subtract', 'multiply', 'divide'];
}
