// Clipboard copy for the calculator's result line.
// Writes the plain result value, shows a brief 'Copied' confirmation, and falls back
// to selecting the result text in place when the clipboard is unavailable or refuses.
// No arithmetic and no network calls; imports nothing.

const CONFIRM_MS = 1500;
const CONFIRM_TEXT = 'Copied';

// Module state: the id of the pending confirmation timer, or null when none is pending.
let timerId = null;

// Selects the contents of resultElement in the page. Never throws.
function selectResult(resultElement) {
  try {
    const range = document.createRange();
    range.selectNodeContents(resultElement);
    const selection = window.getSelection();
    selection.removeAllRanges();
    selection.addRange(range);
  } catch (error) {
    // Selection is a best-effort fallback; nothing else to do if it is unavailable.
  }
  return 'selected';
}

// Shows the confirmation, replacing any earlier pending one, and schedules its removal.
function showConfirmation(statusElement) {
  if (timerId !== null) {
    clearTimeout(timerId);
    timerId = null;
  }
  statusElement.textContent = CONFIRM_TEXT;
  timerId = setTimeout(() => {
    if (statusElement.textContent === CONFIRM_TEXT) {
      statusElement.textContent = '';
    }
    timerId = null;
  }, CONFIRM_MS);
}

// Copies text to the clipboard and confirms it in statusElement.
// Resolves 'copied' on success, or 'selected' after selecting resultElement's text.
// Never rejects and never throws.
export function copyResult(text, resultElement, statusElement) {
  if (text === '') {
    return Promise.resolve(selectResult(resultElement));
  }

  // writeText is called synchronously so the click's user gesture is kept.
  let pending;
  try {
    const clipboard = navigator.clipboard;
    if (!clipboard || typeof clipboard.writeText !== 'function') {
      return Promise.resolve(selectResult(resultElement));
    }
    pending = clipboard.writeText(text);
  } catch (error) {
    return Promise.resolve(selectResult(resultElement));
  }

  return Promise.resolve(pending).then(
    () => {
      try {
        showConfirmation(statusElement);
      } catch (error) {
        // A missing status element must not turn a successful copy into a failure.
      }
      return 'copied';
    },
    () => selectResult(resultElement),
  );
}
