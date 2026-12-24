export function calculate(a, b, op) {
  if (!Number.isFinite(a) || !Number.isFinite(b)) {
    return { error: 'invalid input' };
  }

  switch (op) {
    case 'plus':
      return { result: a + b };
    case 'minus':
      return { result: a - b };
    case 'times':
      return { result: a * b };
    case 'divide':
      if (b === 0) {
        return { error: 'cannot divide by zero' };
      }
      return { result: a / b };
    default:
      return { error: 'invalid input' };
  }
}
