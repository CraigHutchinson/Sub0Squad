const NUMBER_PATTERN = /^[+-]?(\d+\.?\d*|\.\d+)(e[+-]?\d+)?$/i;

const OPERATORS = {
  add: { glyph: '+', apply: (a, b) => a + b },
  subtract: { glyph: '\u2212', apply: (a, b) => a - b },
  multiply: { glyph: '\u00D7', apply: (a, b) => a * b },
  divide: { glyph: '\u00F7', apply: (a, b) => a / b },
};

// Returns { trimmed, value } for a valid operand, or null when invalid.
function parseOperand(text) {
  const trimmed = String(text).trim();
  if (!NUMBER_PATTERN.test(trimmed)) return null;
  const value = Number(trimmed);
  return Number.isFinite(value) ? { trimmed, value } : null;
}

function failure(message, first, second, divisorZero) {
  return {
    ok: false,
    message,
    invalid: { first, second },
    divisorZero,
  };
}

export function calculate(leftText, rightText, op) {
  if (!Object.hasOwn(OPERATORS, op)) {
    throw new TypeError(`unknown operation: ${op}`);
  }
  const operator = OPERATORS[op];

  const left = parseOperand(leftText);
  const right = parseOperand(rightText);

  if (!left && !right) {
    return failure('enter a number in both fields', true, true, false);
  }
  if (!left) {
    return failure('enter a number in the first field', true, false, false);
  }
  if (!right) {
    return failure('enter a number in the second field', false, true, false);
  }

  if (op === 'divide' && right.value === 0) {
    return failure('cannot divide by zero', false, true, true);
  }

  const raw = operator.apply(left.value, right.value);
  if (!Number.isFinite(raw)) {
    return failure('result too large to show', false, false, false);
  }

  if (
    (op === 'multiply' || op === 'divide') &&
    left.value !== 0 &&
    right.value !== 0 &&
    raw === 0
  ) {
    return failure('result too small to show', false, false, false);
  }

  return {
    ok: true,
    value: raw,
    text: `${left.trimmed} ${operator.glyph} ${right.trimmed} = ${formatNumber(raw)}`,
  };
}

function toExponentForm(r) {
  const [mantissa, exponent] = r.toExponential(11).split('e');
  const trimmedMantissa = mantissa.replace(/\.?0+$/, '').replace(/\.$/, '');
  const n = Number(exponent);
  return `${trimmedMantissa}e${n < 0 ? '-' : '+'}${Math.abs(n)}`;
}

export function formatNumber(value) {
  if (value === 0) return '0';
  const r = Number(value.toPrecision(12));
  const m = Math.abs(r);
  if (m >= 1e21 || (m > 0 && m < 1e-6)) {
    return toExponentForm(r);
  }
  return String(r);
}
