const OP_KEYS = {
  '+': 'add',
  '-': 'subtract',
  '*': 'multiply',
  '/': 'divide',
};

export function keyToOp(key, composing) {
  if (composing === true) return null;
  if (typeof key !== 'string') return null;
  return Object.prototype.hasOwnProperty.call(OP_KEYS, key) ? OP_KEYS[key] : null;
}

export function escapeStep(pending) {
  if (pending === true) {
    return { action: 'clear-all', pending: false };
  }
  return { action: 'clear-field', pending: true };
}
