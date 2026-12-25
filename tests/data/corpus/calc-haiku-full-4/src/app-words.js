const ONES = [
  'zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine',
  'ten', 'eleven', 'twelve', 'thirteen', 'fourteen', 'fifteen', 'sixteen',
  'seventeen', 'eighteen', 'nineteen',
];

const TENS = [
  '', '', 'twenty', 'thirty', 'forty', 'fifty', 'sixty', 'seventy', 'eighty', 'ninety',
];

const SCALES = [
  [1e9, 'billion'],
  [1e6, 'million'],
  [1e3, 'thousand'],
];

const MAX_DIGITS = 12;

const NUMBER_PATTERN = /^([+-]?)(\d+)(?:\.(\d+))?$/;

function underHundred(n) {
  if (n < 20) return ONES[n];
  const tens = TENS[Math.floor(n / 10)];
  const unit = n % 10;
  return unit === 0 ? tens : `${tens}-${ONES[unit]}`;
}

function underThousand(n) {
  const hundreds = Math.floor(n / 100);
  const rest = n % 100;
  const parts = [];
  if (hundreds > 0) parts.push(`${ONES[hundreds]} hundred`);
  if (rest > 0) parts.push(underHundred(rest));
  return parts.join(' ');
}

function wholeWords(digits) {
  const n = Number(digits);
  if (n === 0) return ONES[0];
  const parts = [];
  let rest = n;
  for (const [size, name] of SCALES) {
    const group = Math.floor(rest / size);
    rest = rest % size;
    if (group > 0) parts.push(`${underThousand(group)} ${name}`);
  }
  if (rest > 0) parts.push(underThousand(rest));
  return parts.join(' ');
}

export function numberWords(text) {
  const trimmed = String(text).trim();
  const match = NUMBER_PATTERN.exec(trimmed);
  if (!match) return trimmed;

  const [, sign, whole, fraction] = match;
  if (whole.length > MAX_DIGITS) return trimmed;
  if (fraction !== undefined && fraction.length > MAX_DIGITS) return trimmed;

  const parts = [];
  if (sign === '-') parts.push('negative');
  parts.push(wholeWords(whole));
  if (fraction !== undefined) {
    parts.push('point');
    for (const digit of fraction) parts.push(ONES[Number(digit)]);
  }
  return parts.join(' ');
}
