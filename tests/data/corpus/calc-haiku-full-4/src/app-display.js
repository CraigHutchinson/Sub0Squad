import { messageFor, operationInfo } from './app-messages.js';

const TITLE = 'Calculator';
const ROUNDED_NOTE = 'rounded to 12 significant digits';

function element(id) {
  return document.getElementById(id);
}

function text(value) {
  return value === null || value === undefined ? '' : String(value);
}

function write(id, value) {
  element(id).textContent = text(value);
}

export function showResult(outcome, expression, sentence) {
  write('expression', expression);
  if (outcome.ok) {
    write('result', outcome.display);
    write('result-status', sentence);
    write('result-alert', '');
    document.title = outcome.display + ' · ' + TITLE;
    return;
  }
  const message = messageFor(outcome.reason);
  const isDivideByZero = outcome.reason === 'divide-by-zero';
  write('result', message);
  write('result-alert', isDivideByZero ? message : '');
  write('result-status', isDivideByZero ? '' : sentence);
  document.title = TITLE;
}

export function showDetails(outcome, leftRaw, op, rightRaw) {
  write('details-operands', text(leftRaw) + ', ' + text(rightRaw));
  write('details-operation', operationInfo(op) ? operationInfo(op).word : '');
  const note = element('details-rounded');
  if (outcome.ok) {
    write('details-unrounded', String(outcome.unrounded));
    note.textContent = ROUNDED_NOTE;
    note.hidden = !outcome.rounded;
  } else {
    write('details-unrounded', '');
    note.textContent = '';
    note.hidden = true;
  }
}

export function clearResult() {
  write('result', '');
  write('expression', '');
  write('result-alert', '');
  write('result-status', '');
  write('details-operands', '');
  write('details-operation', '');
  write('details-unrounded', '');
  const note = element('details-rounded');
  note.textContent = '';
  note.hidden = true;
  document.title = TITLE;
}

