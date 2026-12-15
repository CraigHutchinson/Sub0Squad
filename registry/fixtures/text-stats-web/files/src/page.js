import { textStats } from './stats.js';

const count = (n, thing) => `${n} ${thing}${n === 1 ? '' : 's'}`;

/** Show the counts of what is typed in #text in #stats. */
export function mount(document) {
  const input = document.getElementById('text');
  const output = document.getElementById('stats');
  const show = () => {
    const { words, characters, longest } = textStats(input.value);
    output.textContent = `${count(words, 'word')}, ${count(characters, 'character')}${longest ? `, longest: ${longest}` : ''}`;
  };
  input.addEventListener('input', show);
  show();
}
