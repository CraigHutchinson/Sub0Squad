const two = (n) => String(n).padStart(2, '0');

/** The time of a date as HH:MM:SS. */
export function clockText(date) {
  return [date.getHours(), date.getMinutes(), date.getSeconds()].map(two).join(':');
}
