const OPS = new Set(['add', 'subtract', 'multiply', 'divide']);

export function writeHash(state) {
  if (state === null || typeof state !== 'object') return '';
  const { a, b, op } = state;
  if (!OPS.has(op)) return '';
  return '#a=' + encodeURIComponent(a) + '&b=' + encodeURIComponent(b) + '&op=' + op;
}

export function readHash(hashText) {
  if (typeof hashText !== 'string') return null;
  const text = hashText.startsWith('#') ? hashText.slice(1) : hashText;
  if (text === '') return null;

  const fields = new Map();
  for (const part of text.split('&')) {
    const eq = part.indexOf('=');
    const key = eq === -1 ? part : part.slice(0, eq);
    const value = eq === -1 ? '' : part.slice(eq + 1);
    if (!fields.has(key)) fields.set(key, value);
  }

  const op = fields.get('op');
  if (op === undefined || !OPS.has(op)) return null;

  let a;
  let b;
  try {
    a = decodeURIComponent(fields.get('a') ?? '');
    b = decodeURIComponent(fields.get('b') ?? '');
  } catch {
    return null;
  }

  return { a, b, op };
}
