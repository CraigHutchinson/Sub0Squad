// Pure arithmetic core for the calculator. No DOM access and no state.
// Every operation returns an outcome object:
//   success: { ok: true, value: number }
//   failure: { ok: false, error: 'divide-by-zero' | 'invalid-input' }

function failure(error) {
  return { ok: false, error };
}

function success(value) {
  return { ok: true, value };
}

// Step 1 (all ops): both operands must be finite numbers.
function operandsValid(a, b) {
  return Number.isFinite(a) && Number.isFinite(b);
}

// Step 4 (all ops): the computed value must be finite before it is returned.
function checked(value) {
  return Number.isFinite(value) ? success(value) : failure('invalid-input');
}

export function add(a, b) {
  if (!operandsValid(a, b)) {
    return failure('invalid-input');
  }
  return checked(a + b);
}

export function subtract(a, b) {
  if (!operandsValid(a, b)) {
    return failure('invalid-input');
  }
  return checked(a - b);
}

export function multiply(a, b) {
  if (!operandsValid(a, b)) {
    return failure('invalid-input');
  }
  return checked(a * b);
}

export function divide(a, b) {
  if (!operandsValid(a, b)) {
    return failure('invalid-input');
  }
  // Step 2: check the divisor before dividing. True for -0 as well.
  if (b === 0) {
    return failure('divide-by-zero');
  }
  return checked(a / b);
}

export function calculate(op, a, b) {
  switch (op) {
    case 'plus':
      return add(a, b);
    case 'minus':
      return subtract(a, b);
    case 'times':
      return multiply(a, b);
    case 'divide':
      return divide(a, b);
    default:
      return failure('invalid-input');
  }
}
