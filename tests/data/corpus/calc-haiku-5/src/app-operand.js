const REJECT_MESSAGE = 'please enter a number';
const OPERAND_PATTERN = /^[+-]?(\d+\.?\d*|\.\d+)$/;
const MAX_INTEGER_DIGITS = 21;

export class InvalidOperandError extends Error {
  constructor() {
    super(REJECT_MESSAGE);
    this.name = 'InvalidOperandError';
  }
}

export function parseOperand(text) {
  if (typeof text !== 'string') {
    throw new InvalidOperandError();
  }
  const trimmed = text.trim();
  if (!OPERAND_PATTERN.test(trimmed)) {
    throw new InvalidOperandError();
  }
  const unsigned = trimmed.replace(/^[+-]/, '');
  const dot = unsigned.indexOf('.');
  const integerDigits = dot === -1 ? unsigned : unsigned.slice(0, dot);
  const integerPart = integerDigits.replace(/^0+/, '');
  if (integerPart.length > MAX_INTEGER_DIGITS) {
    throw new InvalidOperandError();
  }
  return Number(trimmed);
}

export function formatResult(value) {
  if (typeof value !== 'number' || !Number.isFinite(value)) {
    throw new TypeError('not a finite number');
  }
  let text = value.toFixed(10);
  if (text.includes('.')) {
    text = text.replace(/0+$/, '').replace(/\.$/, '');
  }
  if (text === '-0') {
    return '0';
  }
  return text;
}

