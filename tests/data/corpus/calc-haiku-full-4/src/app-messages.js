const MESSAGES = Object.freeze({
  'empty': 'enter a number',
  'lone-sign': 'enter a number after the sign',
  'malformed': 'not a valid number',
  'misplaced-separator': 'misplaced separator in number',
  'divide-by-zero': 'cannot divide by zero',
  'overflow': 'result is too large to show',
  'not-a-number': 'result is not a number',
});

const OPERATIONS = Object.freeze({
  add: Object.freeze({ symbol: '+', word: 'plus' }),
  subtract: Object.freeze({ symbol: '\u2212', word: 'minus' }),
  multiply: Object.freeze({ symbol: '\u00D7', word: 'multiplied by' }),
  divide: Object.freeze({ symbol: '\u00F7', word: 'divided by' }),
});

export function messageFor(reason) {
  return Object.prototype.hasOwnProperty.call(MESSAGES, reason) ? MESSAGES[reason] : '';
}

export function operationInfo(name) {
  return Object.prototype.hasOwnProperty.call(OPERATIONS, name) ? OPERATIONS[name] : null;
}

export function reasons() {
  return Object.keys(MESSAGES);
}

