// Page logic for the calculator: parse both operands, apply one operation,
// and format the outcome for the result line. Browser wiring runs only when
// a document exists, so this module can be imported in node without touching the DOM.
import { parseOperand } from './app-parse.js';
import { add, subtract, multiply, divide } from './app-calc.js';

const OPERATIONS = new Map([
  ['plus', add],
  ['minus', subtract],
  ['times', multiply],
  ['divide', divide],
]);

const UNKNOWN_OPERATION = 'unknown operation';
const RESULT_TOO_LARGE = 'result too large';

// Returns { value: string } on success, or { error: string }.
// The operation name is checked first, so an unknown name is reported
// before either operand is parsed.
export function computeOperation(aText, bText, op) {
  const operation = OPERATIONS.get(op);
  if (operation === undefined) {
    return { error: UNKNOWN_OPERATION };
  }

  const pa = parseOperand(aText);
  if ('error' in pa) {
    return { error: pa.error };
  }

  const pb = parseOperand(bText);
  if ('error' in pb) {
    return { error: pb.error };
  }

  const r = operation(pa.value, pb.value);
  if ('error' in r) {
    return { error: r.error };
  }

  if (!Number.isFinite(r.value)) {
    return { error: RESULT_TOO_LARGE };
  }

  return { value: String(r.value) };
}

const BUTTONS = [
  ['op-plus', 'plus'],
  ['op-minus', 'minus'],
  ['op-times', 'times'],
  ['op-divide', 'divide'],
];

function wirePage(doc) {
  const first = doc.getElementById('first-operand');
  const second = doc.getElementById('second-operand');
  const result = doc.getElementById('result');
  if (!first || !second || !result) {
    return;
  }

  for (const [buttonId, op] of BUTTONS) {
    const button = doc.getElementById(buttonId);
    if (!button) {
      continue;
    }
    button.addEventListener('click', () => {
      const outcome = computeOperation(first.value, second.value, op);
      if ('error' in outcome) {
        result.textContent = outcome.error;
        result.className = 'error';
      } else {
        result.textContent = outcome.value;
        result.className = '';
      }
    });
  }
}

if (typeof document !== 'undefined') {
  wirePage(document);
}
