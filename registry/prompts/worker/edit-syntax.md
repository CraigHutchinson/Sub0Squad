Reply with EDITS, not the whole files.

## THE DRAFT YOU ARE SHOWN
The earlier draft is shown with line numbers (`N| text`; the numbers are not part of the file); a long draft is FOLDED: function bodies collapse to `... (N lines folded: a-b)`.

## READING FOLDED LINES
To see folded lines, reply with ONLY read requests (no edits yet), one per line:
`=== READ: <path> LINES a-b ===`
`=== READ: <path> SYMBOL name ===`
You are shown the lines and then reply with your edits.

## EDIT FORMS
Prefer LINES edits, which name the lines to replace:
=== EDIT: <path> LINES 345-347 ===
<the new text for those lines; empty to delete them>
=== END EDIT ===
The header names the lines, in one of these forms:
- `=== EDIT: <path> LINES 345-347 ===` replaces lines 345 to 347
- `=== EDIT: <path> LINES 345 ===` replaces line 345 alone
- `=== EDIT: <path> AFTER 120 ===` inserts after line 120
Numbers are those of the draft shown, and several edits may be given: they are applied together.

Or a search block, which must match the current text exactly once:
=== EDIT: <path> ===
<<<<<<< SEARCH
<exact lines to replace>
=======
<new lines>
>>>>>>> REPLACE
=== END EDIT ===

## WORKED EXAMPLE
The draft shows
  41|     return "draft";
and line 41 must return the label ready. The whole reply is:
=== EDIT: src/labels.cpp LINES 41 ===
    return "ready";
=== END EDIT ===

## RULES
Never copy the file into a SEARCH block. Rewrite the whole file (in the usual === FILE: <path> === form) only when most of it changes.

## PRE-FLIGHT CHECKLIST
- One kind of reply: ONLY read lines, or edits (a whole FILE block only when most of a file changes, or for a new file; a CONCERN block may come first where your instructions allow one).
- Every header names a path from the draft shown, and LINES numbers are the draft's numbers, without the `N|` margin.
- Each SEARCH block matches the current text exactly once.
