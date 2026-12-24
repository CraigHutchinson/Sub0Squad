export function parseOperand(text) {
  if (text.trim() === '') return NaN;
  const n = Number(text);
  if (!Number.isFinite(n)) return NaN;
  return n;
}
