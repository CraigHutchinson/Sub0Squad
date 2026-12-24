import { add, subtract, multiply, divide } from './src/app-arithmetic.js';

const operandA = document.getElementById('operand-a');
const operandB = document.getElementById('operand-b');
const resultEl = document.getElementById('result');

/**
 * Reads both inputs and returns their numeric values, or null if either is empty/NaN.
 */
function readOperands() {
  const rawA = operandA.value.trim();
  const rawB = operandB.value.trim();
  if (rawA === '' || rawB === '') return null;
  const a = Number(rawA);
  const b = Number(rawB);
  if (Number.isNaN(a) || Number.isNaN(b)) return null;
  return [a, b];
}

/**
 * Performs the given operation and writes the result to the output element.
 */
function calculate(fn) {
  const operands = readOperands();
  if (!operands) {
    resultEl.textContent = '';
    return;
  }
  const value = fn(operands[0], operands[1]);
  resultEl.textContent = value === null ? 'cannot divide by zero' : String(value);
}

// Wire up buttons
document.getElementById('btn-add').addEventListener('click', () => calculate(add));
document.getElementById('btn-subtract').addEventListener('click', () => calculate(subtract));
document.getElementById('btn-multiply').addEventListener('click', () => calculate(multiply));
document.getElementById('btn-divide').addEventListener('click', () => calculate(divide));

// Clear result when either input changes
operandA.addEventListener('input', () => { resultEl.textContent = ''; });
operandB.addEventListener('input', () => { resultEl.textContent = ''; });
