// Formats numbers as strings for the result line and the clipboard.
// Holds no arithmetic and no DOM references.

// Adds a comma between each group of three digits, counted from the right.
// Applied only to a string of digits, so it never touches a sign or a '.'.
function groupIntegerDigits(digits) {
  return digits.replace(/\B(?=(\d{3})+(?!\d))/g, ',');
}

export function formatNumber(value) {
  const s = String(value);
  if (s.includes('e')) {
    return s;
  }

  let sign = '';
  let body = s;
  if (body.startsWith('-')) {
    sign = '-';
    body = body.slice(1);
  }

  const dot = body.indexOf('.');
  const integerPart = dot === -1 ? body : body.slice(0, dot);
  const fraction = dot === -1 ? '' : body.slice(dot);

  return sign + groupIntegerDigits(integerPart) + fraction;
}

export function plainText(value) {
  return String(value);
}
