import { evaluate } from './calc.js';

export function mount(document) {
  const expr = document.getElementById('expr');
  const result = document.getElementById('result');
  const degrees = document.getElementById('degrees');
  const show = () => {
    try {
      const v = evaluate(expr.value, { degrees: !!(degrees && degrees.checked) });
      result.textContent = String(Number(v.toPrecision(12)));
    } catch (e) {
      result.textContent = 'Error: ' + e.message;
    }
  };
  for (const b of document.querySelectorAll('button[data-key]')) {
    b.addEventListener('click', () => {
      const k = b.dataset.key;
      if (k === 'C') { expr.value = ''; result.textContent = ''; }
      else if (k === 'DEL') expr.value = expr.value.slice(0, -1);
      else if (k === '=') show();
      else expr.value += k;
    });
  }
  expr.addEventListener('keydown', (e) => { if (e.key === 'Enter') show(); });
}

if (typeof document !== 'undefined') mount(document);
