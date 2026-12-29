import { parseOperand, compute } from './app-arithmetic.js';

const OP_KEYS = ['plus', 'minus', 'times', 'divide'];
const IDLE_TEXT = 'choose an operation';

function setPressed(doc, opKey) {
  for (const key of OP_KEYS) {
    doc
      .getElementById('op-' + key)
      .setAttribute('aria-pressed', key === opKey ? 'true' : 'false');
  }
}

function readText(input) {
  return input.validity?.badInput ? 'x' : input.value;
}

function showField(doc, inputId, spanId, parsed) {
  const input = doc.getElementById(inputId);
  const span = doc.getElementById(spanId);
  if (parsed.ok) {
    span.textContent = '';
    input.removeAttribute('aria-describedby');
  } else {
    span.textContent = 'Error: ' + parsed.message;
    input.setAttribute('aria-describedby', spanId);
  }
}

export function renderResult(doc, result, opKey) {
  const echo = doc.getElementById('result-echo');
  const spoken = doc.getElementById('result-spoken');
  if (result.state === 'value') {
    echo.textContent = result.text;
    spoken.textContent = result.spoken;
  } else if (result.state === 'error') {
    echo.textContent = result.text;
    spoken.textContent = result.text;
  }
  doc.getElementById('result').setAttribute('data-state', result.state);
  setPressed(doc, opKey);
}

export function mountCalculator(doc) {
  const a = doc.getElementById('a');
  const b = doc.getElementById('b');

  doc.getElementById('result-echo').textContent = IDLE_TEXT;
  doc.getElementById('result-spoken').textContent = IDLE_TEXT;
  doc.getElementById('result').setAttribute('data-state', 'empty');
  setPressed(doc, null);

  const press = (opKey) => {
    const aText = readText(a);
    const bText = readText(b);
    showField(doc, 'a', 'a-error', parseOperand(aText, 'first number'));
    showField(doc, 'b', 'b-error', parseOperand(bText, 'second number'));
    const result = compute(opKey, aText, bText);
    renderResult(doc, result, opKey);
  };

  for (const key of OP_KEYS) {
    doc.getElementById('op-' + key).addEventListener('click', () => press(key));
  }
}

if (typeof document !== 'undefined') {
  mountCalculator(document);
}
