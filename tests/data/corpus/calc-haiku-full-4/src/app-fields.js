import { messageFor } from './app-messages.js';

const INPUT_IDS = Object.freeze({ a: 'a', b: 'b' });
const OPERATION_IDS = Object.freeze({
  add: 'op-add',
  subtract: 'op-subtract',
  multiply: 'op-multiply',
  divide: 'op-divide',
});

function inputFor(name) {
  return Object.prototype.hasOwnProperty.call(INPUT_IDS, name)
    ? document.getElementById(INPUT_IDS[name])
    : null;
}

function asFieldString(value) {
  return value === null || value === undefined ? '' : String(value);
}

// Returns the two operand inputs' current values as typed strings, untrimmed.
export function fieldValues() {
  return {
    a: document.getElementById('a').value,
    b: document.getElementById('b').value,
  };
}

// Sets the two operand inputs; null or undefined becomes an empty string.
export function setFieldValues(a, b) {
  document.getElementById('a').value = asFieldString(a);
  document.getElementById('b').value = asFieldString(b);
}

// With a string reason: shows its message beside the field and links the field to
// its error element. With null: clears the message and the link.
export function showFieldError(name, reason) {
  const input = inputFor(name);
  if (!input) return;
  const errorId = `${name}-error`;
  const error = document.getElementById(errorId);
  if (!error) return;

  if (typeof reason === 'string') {
    error.textContent = messageFor(reason);
    input.setAttribute('aria-describedby', errorId);
    input.setAttribute('aria-invalid', 'true');
  } else {
    error.textContent = '';
    input.removeAttribute('aria-describedby');
    input.setAttribute('aria-invalid', 'false');
  }
}

// Moves keyboard focus to operand input 'a' or 'b'.
export function focusField(name) {
  const input = inputFor(name);
  if (input) input.focus();
}

// Marks the button for the given operation as pressed and the other three as not pressed.
// An unknown operation leaves all four not pressed.
export function setPressed(op) {
  for (const [name, id] of Object.entries(OPERATION_IDS)) {
    document.getElementById(id).setAttribute('aria-pressed', name === op ? 'true' : 'false');
  }
}
