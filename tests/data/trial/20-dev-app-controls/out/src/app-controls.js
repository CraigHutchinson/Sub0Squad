import { calculate } from './app-arithmetic.js';

const NUMBER_PATTERN = /^[+-]?(\d+\.?\d*|\.\d+)(e[+-]?\d+)?$/i;

const started = new WeakSet();

// True when the typed text is a finite number that the page accepts as an entry.
function isValidEntry(text) {
  const trimmed = String(text).trim();
  return NUMBER_PATTERN.test(trimmed) && Number.isFinite(Number(trimmed));
}

function setInvalid(el, invalid) {
  if (invalid) {
    el.setAttribute('aria-invalid', 'true');
  } else {
    el.removeAttribute('aria-invalid');
  }
}

export function start(doc) {
  if (started.has(doc)) return;
  started.add(doc);

  const first = doc.getElementById('first');
  const second = doc.getElementById('second');
  const hint = doc.getElementById('second-hint');
  const prompt = doc.getElementById('prompt');
  const result = doc.getElementById('result');
  const buttons = Array.from(doc.querySelectorAll('[data-op]'));

  if (!first || !second || !hint || !prompt || !result || buttons.length === 0) {
    return;
  }

  let lastOp = null;
  let outcomeShown = false;
  let hintShowing = false;

  function setPressed(op) {
    for (const button of buttons) {
      button.setAttribute('aria-pressed', button.dataset.op === op ? 'true' : 'false');
    }
  }

  function showHint() {
    hint.textContent = 'divisor is zero';
    hint.hidden = false;
    second.setAttribute('aria-describedby', 'second-hint');
    hintShowing = true;
  }

  function clearHint() {
    hint.hidden = true;
    second.removeAttribute('aria-describedby');
    hintShowing = false;
  }

  // Once an outcome is on screen, a change to either field marks it stale
  // and releases the operator press that produced it.
  function markStale() {
    if (!outcomeShown) return;
    result.classList.add('stale');
    setPressed(null);
  }

  function press(op) {
    lastOp = op;
    const r = calculate(first.value, second.value, op);

    setPressed(op);

    setInvalid(first, r.invalid.first);
    setInvalid(second, r.invalid.second);

    if (r.divisorZero) {
      showHint();
    } else {
      clearHint();
    }

    prompt.hidden = true;
    result.textContent = r.ok ? r.text : r.message;
    result.classList.remove('stale');
    outcomeShown = true;
  }

  // Initial state.
  setPressed(null);
  result.textContent = '';
  hint.hidden = true;
  second.removeAttribute('aria-describedby');
  first.removeAttribute('aria-invalid');
  second.removeAttribute('aria-invalid');
  first.focus();

  // Listeners, attached once per document.
  for (const button of buttons) {
    button.addEventListener('click', () => press(button.dataset.op));
  }

  for (const field of [first, second]) {
    field.addEventListener('keydown', (event) => {
      if (event.key !== 'Enter') return;
      if (lastOp === null) return;
      event.preventDefault();
      press(lastOp);
    });

    field.addEventListener('focus', () => {
      field.select();
    });

    field.addEventListener('input', () => {
      if (isValidEntry(field.value)) {
        field.removeAttribute('aria-invalid');
      }
      markStale();
      if (field === second) {
        clearHint();
      }
    });
  }
}

start(document);
