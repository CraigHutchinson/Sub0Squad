// Parses one operand field's text into a finite number or a named reason.
// Pure logic: no imports, no page or DOM access.

const GRAMMAR = /^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/;

function isDigit(ch) {
  return ch >= '0' && ch <= '9';
}

// True when some decimal point has no digit immediately before or after it.
function hasOrphanPoint(text) {
  for (let i = 0; i < text.length; i++) {
    if (text[i] !== '.') continue;
    const digitBefore = i > 0 && isDigit(text[i - 1]);
    const digitAfter = i + 1 < text.length && isDigit(text[i + 1]);
    if (!digitBefore && !digitAfter) return true;
  }
  return false;
}

// True when a decimal point is doubled, follows e or E, or sits with no digit beside it.
function hasMisplacedSeparator(rest) {
  let pointCount = 0;
  for (const ch of rest) {
    if (ch === '.') pointCount++;
  }
  if (pointCount >= 2) return true;

  const exponentIndex = rest.search(/[eE]/);
  if (pointCount === 1 && exponentIndex !== -1 && rest.indexOf('.') > exponentIndex) {
    return true;
  }

  return hasOrphanPoint(rest);
}

export function parseOperand(text) {
  if (typeof text !== 'string') {
    return { ok: false, reason: 'malformed' };
  }

  const trimmed = text.trim();

  if (trimmed === '') {
    return { ok: false, reason: 'empty' };
  }

  if (trimmed === '+' || trimmed === '-') {
    return { ok: false, reason: 'lone-sign' };
  }

  if (GRAMMAR.test(trimmed)) {
    const value = Number(trimmed);
    if (!Number.isFinite(value)) {
      return { ok: false, reason: 'overflow' };
    }
    return { ok: true, value, raw: text };
  }

  const rest = trimmed.replace(/^[+-]/, '');
  if (hasMisplacedSeparator(rest)) {
    return { ok: false, reason: 'misplaced-separator' };
  }

  return { ok: false, reason: 'malformed' };
}
