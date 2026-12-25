import { messageFor } from './app-messages.js';
import { expressionText } from './app-expression.js';

// Result text for one tape entry: the display string of a success, the
// shared message for a failure, or the message for a bare reason key.
function resultTextOf(outcome) {
  if (typeof outcome === 'string') return messageFor(outcome);
  if (outcome !== null && typeof outcome === 'object') {
    if (outcome.ok === true) return outcome.display;
    if (outcome.ok === false) return messageFor(outcome.reason);
  }
  return undefined;
}

// Draws the tape as text-only buttons, in the order given. Each button shows
// the expression and its outcome, and calls onPick(entry) once when clicked.
// Computes nothing: the text comes from the shared expression and message modules.
export function renderTape(container, tape, onPick) {
  container.textContent = '';
  const doc = container.ownerDocument;
  for (const entry of tape) {
    const button = doc.createElement('button');
    button.setAttribute('type', 'button');
    button.textContent = expressionText(
      entry.left,
      entry.op,
      entry.right,
      resultTextOf(entry.outcome),
    );
    button.addEventListener('click', () => onPick(entry));
    container.appendChild(button);
  }
}
