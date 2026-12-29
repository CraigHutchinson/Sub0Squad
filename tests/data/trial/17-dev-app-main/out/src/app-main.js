// Page wiring: connects the calculator's modules to the page's events and
// runs the first render. Holds no state of its own; the modules keep theirs.

import { calculate } from './app-arith.js';
import { bindFields, readFields, clearField, clearFields, fieldHasValue } from './app-fields.js';
import { bindOperators, selectOperation, selectedOperation, moveSelection, updateDivideHint } from './app-opsel.js';
import { bindKeys } from './app-keys.js';
import { renderOutcome } from './app-result.js';

// Works out the outcome from the fields and the selected operation, shows it,
// and updates the divide-by-zero hint. commit is true for a final commit.
function calc(commit) {
  const r = readFields();
  renderOutcome(calculate(selectedOperation(), r.first, r.second), commit);
  updateDivideHint(r.second.ok && r.second.value === 0);
}

// A field changed. While typing with both fields empty, plus is selected again.
function onFieldChange(commit) {
  if (!commit && !fieldHasValue('first') && !fieldHasValue('second')) {
    selectOperation('add');
  }
  calc(commit);
}

function onPick() {
  calc(true);
}

function onOperatorKey(op) {
  selectOperation(op);
  calc(true);
}

function onEnter() {
  calc(true);
}

function onArrow(step) {
  moveSelection(step);
  calc(true);
}

function onEscape(target) {
  if (target === 'all') {
    clearFields();
  } else {
    clearField(target);
  }
  onFieldChange(false);
}

export function init() {
  selectOperation('add');
  bindFields(onFieldChange);
  bindOperators(onPick);
  bindKeys(onOperatorKey, onEnter, onArrow, onEscape);
  onFieldChange(false);
}

init();

