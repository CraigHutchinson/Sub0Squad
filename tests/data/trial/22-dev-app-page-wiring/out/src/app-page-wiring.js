import { parseOperand } from './app-operands.js';
import { calculate } from './app-calc.js';
import { renderResult, markField, setPressed } from './app-page-view.js';

const FIELD_IDS = ['first', 'second'];

// Reads one field as the contract describes. A missing field reads as empty.
function readOperand(doc, id) {
  const el = doc.getElementById(id);
  if (!el) return { text: '', badInput: false };
  return {
    text: el.value,
    badInput: el.validity ? el.validity.badInput === true : false,
  };
}

// Sets one field's invalid marker from its own parse result.
function markOne(doc, id) {
  if (!doc.getElementById(id)) return;
  const o = readOperand(doc, id);
  const r = parseOperand(id, o.text, o.badInput);
  markField(doc, id, !r.ok);
}

export function bindPage(doc) {
  let chosen = null;

  const markBoth = () => {
    for (const id of FIELD_IDS) markOne(doc, id);
  };

  const run = () => {
    const a = readOperand(doc, 'first');
    const b = readOperand(doc, 'second');
    const r = calculate(a, b, chosen);
    if (r.ok) {
      renderResult(doc, { text: r.sentence, tag: '', kind: 'ok' });
      setPressed(doc, chosen);
    } else {
      renderResult(doc, { text: r.message, tag: 'error', kind: 'error' });
      setPressed(doc, null);
    }
  };

  for (const id of FIELD_IDS) {
    const el = doc.getElementById(id);
    if (!el) continue;
    el.addEventListener('input', () => {
      markOne(doc, id);
      if (chosen !== null) run();
    });
    el.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' && chosen !== null) {
        markBoth();
        run();
      }
    });
  }

  for (const button of doc.querySelectorAll('[data-op]')) {
    button.addEventListener('click', () => {
      chosen = button.getAttribute('data-op');
      markBoth();
      run();
    });
  }
}

