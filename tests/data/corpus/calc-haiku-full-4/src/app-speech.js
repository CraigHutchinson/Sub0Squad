import { messageFor, operationInfo } from './app-messages.js';
import { numberWords } from './app-words.js';

export function announce(op, leftRaw, rightRaw, outcome) {
  const info = operationInfo(op);
  if (info === null) return '';
  if (typeof outcome !== 'object' || outcome === null) return '';
  if (outcome.ok === false) return messageFor(outcome.reason);
  const left = numberWords(leftRaw.trim());
  const right = numberWords(rightRaw.trim());
  const result = numberWords(outcome.display.replace(/,/g, ''));
  return `${left} ${info.word} ${right} equals ${result}`;
}
