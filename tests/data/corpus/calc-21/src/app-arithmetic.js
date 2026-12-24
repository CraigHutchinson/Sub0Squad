export function add(a, b) {
  return Number(a) + Number(b);
}

export function subtract(a, b) {
  return Number(a) - Number(b);
}

export function multiply(a, b) {
  return Number(a) * Number(b);
}

export function divide(a, b) {
  const numA = Number(a);
  const numB = Number(b);
  if (numB === 0) return null;
  return numA / numB;
}
