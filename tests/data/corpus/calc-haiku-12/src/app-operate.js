import { add, subtract, multiply, divide } from './app-arith.js';

const DIVIDE_BY_ZERO_TEXT = 'cannot divide by zero';

export function runOperation(operator, a, b) {
  let result;
  switch (operator) {
    case 'plus':
      result = add(a, b);
      break;
    case 'minus':
      result = subtract(a, b);
      break;
    case 'times':
      result = multiply(a, b);
      break;
    case 'divide':
      result = divide(a, b);
      break;
    default:
      throw new Error('unknown operator');
  }
  if (result === null) {
    return DIVIDE_BY_ZERO_TEXT;
  }
  return String(result);
}

