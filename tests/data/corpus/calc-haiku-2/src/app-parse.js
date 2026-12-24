const NOT_A_NUMBER = 'enter a number';

// Turns the text of an input box into a number, or a plain error.
// An empty or blank box is rejected before Number() is called, because
// Number('') is 0 and would otherwise compute as zero silently.
// Never throws: any non-string input gets the same error as bad text.
export function parseOperand(text) {
  if (typeof text !== 'string') {
    return { error: NOT_A_NUMBER };
  }

  const trimmed = text.trim();
  if (trimmed === '') {
    return { error: NOT_A_NUMBER };
  }

  const value = Number(trimmed);
  if (!Number.isFinite(value)) {
    return { error: NOT_A_NUMBER };
  }

  return { value };
}
