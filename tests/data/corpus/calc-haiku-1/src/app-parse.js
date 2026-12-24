const REJECT_MESSAGE = 'enter two numbers';

// Reads one raw input string. Returns a finite number, or null when the
// text is blank, not a string, not numeric, or non-finite (e.g. '1e400').
function readOperand(raw) {
  if (typeof raw !== 'string') return null;
  const trimmed = raw.trim();
  if (trimmed === '') return null;
  const value = Number(trimmed);
  return Number.isFinite(value) ? value : null;
}

// Turns the two raw input strings into numbers for the calculator page.
// Blank input is checked before Number() because Number('') is 0.
export function parseOperands(first, second) {
  const a = readOperand(first);
  const b = readOperand(second);
  if (a === null || b === null) {
    return { ok: false, error: REJECT_MESSAGE };
  }
  return { ok: true, a, b };
}

