const STORE_KEY = 'web-calc:v1';
const VERSION = 1;
const OPS = new Set(['add', 'subtract', 'multiply', 'divide']);

// Module state: the in-memory copy of the last saved record, and whether
// the state was cleared since the last save.
let memory = null;
let cleared = false;

// The storage object, read at call time. Returns null when it is undefined
// or when reading it throws (for example, when the browser blocks storage).
function storageOrNull() {
  try {
    return globalThis.localStorage ?? null;
  } catch {
    return null;
  }
}

function isObject(value) {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function memoryCopy() {
  if (memory === null) return null;
  return { state: { ...memory.state }, tape: memory.tape.slice() };
}

function isValidState(state) {
  return (
    isObject(state) &&
    typeof state.a === 'string' &&
    typeof state.b === 'string' &&
    (state.op === null || OPS.has(state.op))
  );
}

// Keeps only the tape entries that are objects with string op, left and right,
// in their stored order.
function keepValidTape(tape) {
  return tape.filter(
    (entry) =>
      isObject(entry) &&
      typeof entry.op === 'string' &&
      typeof entry.left === 'string' &&
      typeof entry.right === 'string',
  );
}

export function loadSaved() {
  if (cleared) return null;

  const storage = storageOrNull();
  let text;
  try {
    if (storage === null) return memoryCopy();
    text = storage.getItem(STORE_KEY);
  } catch {
    return memoryCopy();
  }

  if (typeof text !== 'string') return null;

  let record;
  try {
    record = JSON.parse(text);
  } catch {
    return null;
  }

  if (
    !isObject(record) ||
    record.v !== VERSION ||
    !isValidState(record.state) ||
    !Array.isArray(record.tape)
  ) {
    return null;
  }

  return {
    state: { a: record.state.a, b: record.state.b, op: record.state.op },
    tape: keepValidTape(record.tape),
  };
}

export function saveSaved(state, tape) {
  cleared = false;
  try {
    const record = { state: { a: state.a, b: state.b, op: state.op }, tape };
    memory = record;
    const text = JSON.stringify({ v: VERSION, ...record });
    const storage = storageOrNull();
    if (storage === null) return false;
    storage.setItem(STORE_KEY, text);
    return true;
  } catch {
    return false;
  }
}

export function clearSaved() {
  memory = null;
  cleared = true;
  try {
    const storage = storageOrNull();
    if (storage !== null) storage.removeItem(STORE_KEY);
  } catch {
    // A failed removal still leaves cleared set, so loadSaved returns null.
  }
}

