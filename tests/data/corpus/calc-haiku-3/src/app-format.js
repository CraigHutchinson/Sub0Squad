export const DIVIDE_BY_ZERO_TEXT = 'cannot divide by zero';

export function formatResult(value) {
  if (value === null) {
    return DIVIDE_BY_ZERO_TEXT;
  }
  const rounded = Number(value.toFixed(10));
  if (rounded === 0) {
    // Covers -0 and tiny negatives such as -1e-11, which round to -0.
    return '0';
  }
  return String(rounded);
}
