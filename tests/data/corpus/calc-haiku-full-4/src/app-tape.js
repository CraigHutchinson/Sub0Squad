// Calculation tape: the last eight calculations, newest first.
// Pure functions only: no DOM, no storage, no side effects, no imports.

const TAPE_LIMIT = 8;

// Build one tape entry. The raw typed operands are stored unchanged, never
// replaced by a rounded value, so a recalled entry can refill the fields as typed.
export function makeEntry(op, leftRaw, rightRaw, outcome, at) {
  return {
    op,
    left: leftRaw,
    right: rightRaw,
    outcome,
    at,
  };
}

// Return a new tape with the entry first, followed by the existing entries in
// their order, truncated to at most eight. The input tape is not modified.
// A tape that is not an array counts as empty.
export function pushEntry(tape, entry) {
  const existing = Array.isArray(tape) ? tape : [];
  return [entry, ...existing].slice(0, TAPE_LIMIT);
}

// The fields needed to refill the calculator from an entry. The raw typed text
// is returned exactly as it was entered.
export function recallOf(entry) {
  return {
    op: entry.op,
    a: entry.left,
    b: entry.right,
  };
}
