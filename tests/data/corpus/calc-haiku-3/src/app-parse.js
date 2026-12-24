// Turns the raw text of one input box into a number or a refusal message.
// Pure logic: no DOM or browser references, and it never throws.

/**
 * @param {string} text   Raw text from an input box.
 * @param {'first'|'second'} label  Names the input in any message.
 * @returns {{ok: true, value: number} | {ok: false, message: string}}
 */
export function parseNumber(text, label) {
  const trimmed = String(text).trim();

  if (trimmed === '') {
    return {ok: false, message: label + ' input is empty'};
  }

  const n = Number(trimmed);
  if (Number.isNaN(n) || !Number.isFinite(n)) {
    return {ok: false, message: label + ' input is not a number'};
  }

  return {ok: true, value: n};
}

