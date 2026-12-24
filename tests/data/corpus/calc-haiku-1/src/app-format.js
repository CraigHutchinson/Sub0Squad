export function formatNumber(value) {
  if (!Number.isFinite(value)) {
    return String(value);
  }
  if (Math.abs(value) >= 1e21) {
    return String(value);
  }
  let s = value.toFixed(10);
  if (s.includes('.')) {
    s = s.replace(/0+$/, '');
    s = s.replace(/\.$/, '');
  }
  if (s === '-0') {
    return '0';
  }
  return s;
}
