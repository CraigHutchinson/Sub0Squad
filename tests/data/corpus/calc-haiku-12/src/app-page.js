import { parseOperand } from './app-operands.js';
import { runOperation } from './app-operate.js';

export function pressOperator(operator) {
  const a = parseOperand(document.getElementById('operand-a').value);
  const b = parseOperand(document.getElementById('operand-b').value);
  const result = document.getElementById('result');
  if (a === null || b === null) {
    result.textContent = '';
    return;
  }
  result.textContent = runOperation(operator, a, b);
}

export function start() {
  const buttons = [
    ['op-plus', 'plus'],
    ['op-minus', 'minus'],
    ['op-times', 'times'],
    ['op-divide', 'divide'],
  ];
  for (const [id, operator] of buttons) {
    document.getElementById(id).addEventListener('click', () => {
      pressOperator(operator);
    });
  }
}

start();

