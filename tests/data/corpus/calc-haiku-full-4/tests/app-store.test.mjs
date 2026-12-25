import { test, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { loadSaved, saveSaved, clearSaved } from '../src/app-store.js';

const KEY = 'web-calc:v1';
const STATE = { a: '12', b: '4', op: 'multiply' };
const TAPE = [
  {
    op: 'multiply',
    left: '12',
    right: '4',
    outcome: { ok: true, value: 48, display: '48', rounded: false },
    at: 1,
  },
];

let originalDescriptor;

beforeEach(() => {
  originalDescriptor = Object.getOwnPropertyDescriptor(globalThis, 'localStorage');
});

afterEach(() => {
  if (originalDescriptor) {
    Object.defineProperty(globalThis, 'localStorage', originalDescriptor);
  } else {
    delete globalThis.localStorage;
  }
});

function useStorage(storage) {
  Object.defineProperty(globalThis, 'localStorage', {
    value: storage,
    configurable: true,
    writable: true,
    enumerable: true,
  });
}

// A Map-backed fake storage. getItem returns null for a missing key,
// as the Web Storage API does.
function fakeStorage() {
  const map = new Map();
  return {
    getItem(key) {
      return map.has(key) ? map.get(key) : null;
    },
    setItem(key, value) {
      map.set(key, String(value));
    },
    removeItem(key) {
      map.delete(key);
    },
  };
}

// A storage whose every method throws, as in a blocked-storage browser.
function blockedStorage() {
  const blocked = () => {
    throw new Error('storage blocked');
  };
  return { getItem: blocked, setItem: blocked, removeItem: blocked };
}

// Installs a working storage holding `text` under the record key.
// saveSaved runs first so that the module's cleared flag is reset,
// which makes loadSaved read storage rather than return null at once.
function seed(text) {
  const storage = fakeStorage();
  useStorage(storage);
  saveSaved(STATE, TAPE);
  storage.setItem(KEY, text);
  return storage;
}

test('round trip: saveSaved then loadSaved returns the same state and tape', () => {
  const storage = fakeStorage();
  useStorage(storage);

  assert.equal(saveSaved(STATE, TAPE), true);
  assert.deepEqual(loadSaved(), { state: STATE, tape: TAPE });
  assert.deepEqual(JSON.parse(storage.getItem(KEY)), { v: 1, state: STATE, tape: TAPE });
});

test('throwing storage: saveSaved returns false, loadSaved returns the memory copy, nothing throws', () => {
  useStorage(blockedStorage());

  let saved;
  assert.doesNotThrow(() => {
    saved = saveSaved(STATE, TAPE);
  });
  assert.equal(saved, false);

  let loaded;
  assert.doesNotThrow(() => {
    loaded = loadSaved();
  });
  assert.deepEqual(loaded, { state: STATE, tape: TAPE });
});

test('missing localStorage: saveSaved returns false and loadSaved returns the memory copy', () => {
  useStorage(undefined);

  assert.equal(saveSaved(STATE, TAPE), false);
  assert.deepEqual(loadSaved(), { state: STATE, tape: TAPE });
});

test('a record of version 2 makes loadSaved return null and leaves the stored text unchanged', () => {
  // intent: guard: the stub loadSaved returns null for every input, so this passes there.
  const text = JSON.stringify({ v: 2, state: STATE, tape: TAPE });
  const storage = seed(text);

  assert.equal(loadSaved(), null);
  assert.equal(storage.getItem(KEY), text);
});

test('non-JSON stored text makes loadSaved return null', () => {
  // intent: guard: the stub loadSaved returns null for every input, so this passes there.
  seed('not json');

  assert.equal(loadSaved(), null);
});

test('stored tape that is not an array makes loadSaved return null', () => {
  // intent: guard: the stub loadSaved returns null for every input, so this passes there.
  seed(JSON.stringify({ v: 1, state: STATE, tape: { op: 'add' } }));

  assert.equal(loadSaved(), null);
});

test('stored tape keeps only the valid entries, in order, and drops the rest', () => {
  seed(
    JSON.stringify({
      v: 1,
      state: { a: '1', b: '2', op: 'add' },
      tape: [{ op: 'add', left: '1', right: '2' }, 5, null, { op: 1, left: 'a', right: 'b' }],
    }),
  );

  assert.deepEqual(loadSaved(), {
    state: { a: '1', b: '2', op: 'add' },
    tape: [{ op: 'add', left: '1', right: '2' }],
  });
});

test('stored text that is missing returns null even when the memory copy is set', () => {
  // intent: guard: the stub loadSaved returns null for every input, so this passes there.
  const storage = fakeStorage();
  useStorage(storage);
  saveSaved(STATE, TAPE);
  storage.removeItem(KEY);

  assert.equal(loadSaved(), null);
});

test('clearSaved then loadSaved returns null', () => {
  // intent: guard: the stub loadSaved returns null for every input, so this passes there.
  useStorage(fakeStorage());
  saveSaved(STATE, TAPE);

  assert.doesNotThrow(() => clearSaved());
  assert.equal(loadSaved(), null);
});

test('clearSaved then loadSaved returns null when removeItem throws', () => {
  // intent: guard: the stub loadSaved returns null for every input, so this passes there.
  const storage = fakeStorage();
  storage.removeItem = () => {
    throw new Error('remove blocked');
  };
  useStorage(storage);
  saveSaved(STATE, TAPE);

  assert.doesNotThrow(() => clearSaved());
  assert.equal(loadSaved(), null);
});

test('after clearSaved with removeItem throwing, loadSaved returns null while the record remains stored', () => {
  const storage = fakeStorage();
  storage.removeItem = () => {
    throw new Error('remove blocked');
  };
  useStorage(storage);

  assert.equal(saveSaved(STATE, TAPE), true);
  assert.doesNotThrow(() => clearSaved());

  assert.notEqual(storage.getItem(KEY), null);
  assert.equal(loadSaved(), null);
});
