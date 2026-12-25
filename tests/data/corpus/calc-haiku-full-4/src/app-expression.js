import { operationInfo } from './app-messages.js';

// Builds the expression line: leftRaw, the operation symbol, rightRaw and,
// when a non-empty result text is given, ' = ' and that text. Operands and
// the result are used verbatim. An unknown operation name gives ''.
export function expressionText(leftRaw, op, rightRaw, resultText) {
  const info = operationInfo(op);
  if (info === null) return '';
  let text = leftRaw + ' ' + info.symbol + ' ' + rightRaw;
  if (typeof resultText === 'string' && resultText.length > 0) {
    text += ' = ' + resultText;
  }
  return text;
}

