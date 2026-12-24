import { add, subtract, multiply, divide } from './app-arith.js';
import { parseNumber } from './app-parse.js';
import { formatResult } from './app-format.js';

// Each button id paired with the arithmetic it performs.
const OPERATION_BUTTONS = [
  { id: 'op-add', operation: add },
  { id: 'op-sub', operation: subtract },
  { id: 'op-mul', operation: multiply },
  { id: 'op-div', operation: divide },
];

function showResult(text) {
  document.getElementById('result').textContent = text;
}

// Reads both inputs at click time, validates them in order (first input wins
// when both are invalid), then runs the operation and shows the formatted result.
function runOperation(operation) {
  const first = parseNumber(document.getElementById('a').value, 'first');
  if (!first.ok) {
    showResult(first.message);
    return;
  }

  const second = parseNumber(document.getElementById('b').value, 'second');
  if (!second.ok) {
    showResult(second.message);
    return;
  }

  showResult(formatResult(operation(first.value, second.value)));
}

export function start() {
  for (const { id, operation } of OPERATION_BUTTONS) {
    document.getElementById(id).addEventListener('click', () => {
      runOperation(operation);
    });
  }
}

