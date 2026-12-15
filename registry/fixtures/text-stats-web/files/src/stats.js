/** The words of a text: runs of characters between white space. */
export function words(text) {
  return String(text).split(/\s+/).filter(Boolean);
}

/** How many words and characters a text has, and its longest word ('' when it has none; the first of equals). */
export function textStats(text) {
  const found = words(text);
  return {
    words: found.length,
    characters: String(text).length,
    longest: found.reduce((best, word) => (word.length > best.length ? word : best), ''),
  };
}
