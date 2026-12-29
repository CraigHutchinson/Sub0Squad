// The two operand fields: binds their events, shows their hints and aria state,
// and reads and clears them. The only module that touches the field elements.

import { parseOperand } from './app-arith.js';

const NAMES = ['first', 'second'];
const NOT_A_NUMBER = 'not a number';
const TOO_LARGE = 'too large to show';

function inputOf(name) {
  return document.getElementById(name);
}

function hintOf(name) {
  return document.getElementById(`${name}-hint`);
}

// Shows a hint with its text and marks the input invalid, described by the hint.
function showHint(name, text) {
  const input = inputOf(name);
  const hint = hintOf(name);
  hint.textContent = text;
  hint.hidden = false;
  input.setAttribute('aria-invalid', 'true');
  input.setAttribute('aria-describedby', hint.id);
}

// Hides a hint, empties its text, and removes the input's invalid state.
function hideHint(name) {
  const input = inputOf(name);
  const hint = hintOf(name);
  hint.hidden = true;
  hint.textContent = '';
  input.removeAttribute('aria-invalid');
  input.removeAttribute('aria-describedby');
}

// Brings one field's hint and aria state in line with what the field holds.
function updateField(name) {
  const input = inputOf(name);
  if (input.validity.badInput) {
    showHint(name, NOT_A_NUMBER);
    return;
  }
  const text = input.value;
  if (text.trim() === '') {
    hideHint(name);
    return;
  }
  const parsed = parseOperand(text, false);
  if (!parsed.ok && parsed.reason === 'not-finite') {
    showHint(name, TOO_LARGE);
    return;
  }
  hideHint(name);
}

// Wires both fields: input events report false, change events report true.
export function bindFields(onChange) {
  for (const name of NAMES) {
    hideHint(name);
  }
  for (const name of NAMES) {
    const input = inputOf(name);
    input.addEventListener('input', () => {
      updateField(name);
      onChange(false);
    });
    input.addEventListener('change', () => {
      updateField(name);
      onChange(true);
    });
  }
}

// Reads both fields. Each badInput flag is read before its value, because
// an unreadable field reports an empty value.
export function readFields() {
  const first = inputOf('first');
  const second = inputOf('second');
  const firstBadInput = first.validity.badInput;
  const firstValue = first.value;
  const secondBadInput = second.validity.badInput;
  const secondValue = second.value;
  return {
    first: parseOperand(firstValue, firstBadInput),
    second: parseOperand(secondValue, secondBadInput),
  };
}

// Empties one field and clears its hint.
export function clearField(name) {
  inputOf(name).value = '';
  updateField(name);
}

// Empties both fields and clears both hints.
export function clearFields() {
  clearField('first');
  clearField('second');
}

// Which field has the focus, or null when neither does.
export function focusedField() {
  const active = document.activeElement;
  if (active === inputOf('first')) {
    return 'first';
  }
  if (active === inputOf('second')) {
    return 'second';
  }
  return null;
}

// True when a field holds anything: unreadable text or non-blank text.
export function fieldHasValue(name) {
  const input = inputOf(name);
  return input.validity.badInput || input.value.trim() !== '';
}
