import { parseOperand, formatResult } from './app-operand.js';
import { compute } from './app-arith.js';

const TOO_LARGE_MESSAGE = 'result is too large';
const LIMIT = 1e21;

let lastOp = null;

function render(aEl, bEl, resultEl) {
  let x;
  let y;
  try {
    x = parseOperand(aEl.value);
    y = parseOperand(bEl.value);
  } catch (err) {
    resultEl.textContent = err.message;
    return;
  }

  let value;
  try {
    value = compute(lastOp, x, y);
  } catch (err) {
    resultEl.textContent = err.message;
    return;
  }

  if (!Number.isFinite(value) || Math.abs(value) >= LIMIT) {
    resultEl.textContent = TOO_LARGE_MESSAGE;
    return;
  }

  resultEl.textContent = formatResult(value);
}

export function start(doc) {
  lastOp = null;

  const aEl = doc.getElementById('a');
  const bEl = doc.getElementById('b');
  const resultEl = doc.getElementById('result');

  const buttons = doc.querySelectorAll('[data-op]');
  for (const button of buttons) {
    const op = button.getAttribute('data-op');
    button.addEventListener('click', () => {
      lastOp = op;
      render(aEl, bEl, resultEl);
    });
  }

  const onInput = () => {
    if (lastOp !== null) {
      render(aEl, bEl, resultEl);
    }
  };
  aEl.addEventListener('input', onInput);
  bEl.addEventListener('input', onInput);
}

