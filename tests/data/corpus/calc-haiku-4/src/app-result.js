// Maps a calculate outcome to the text shown in the result line.
// Pure: no imports, no DOM, no module state.

export const DIVIDE_BY_ZERO_TEXT = 'cannot divide by zero';
export const INVALID_INPUT_TEXT = 'please enter two numbers';

export function describe(outcome) {
  if (outcome === null || outcome === undefined) {
    return INVALID_INPUT_TEXT;
  }
  if (outcome.ok === true) {
    return String(outcome.value);
  }
  if (outcome.ok === false && outcome.error === 'divide-by-zero') {
    return DIVIDE_BY_ZERO_TEXT;
  }
  return INVALID_INPUT_TEXT;
}

