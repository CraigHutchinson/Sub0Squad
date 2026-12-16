Reply with EDITS, not the whole files.

## THE DRAFT YOU ARE SHOWN
The earlier draft is shown with line numbers (`N| text`; the numbers are not part of the file); a long draft is FOLDED: function bodies collapse to `... (N lines folded: a-b)`.

## READING FOLDED LINES
To see folded lines, or a file you were not shown, reply with ONLY read requests (no edits yet), one per line, all you need in the one reply:
`=== READ: <path> LINES a-b ===`
`=== READ: <path> SYMBOL name ===`
`=== READ: <path> ===`
You are shown the lines and then reply with your edits. Reads are limited: when you are repairing a draft, two read-only replies are answered without costing a turn, and after that you must edit — so ask for everything at once, and do not rely on a read sent in the same reply as edits.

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

Or a whole function, replaced or added by name:
=== EDIT: <path> SYMBOL <function name> ===
<the whole function, from its signature to its last line>
=== END EDIT ===
Use SYMBOL when a whole function is wrong or missing; it adds the function when the file has none of that name. An edit names a file that already exists: a file that does not exist yet is written whole, in the usual === FILE: <path> === form.

## WORKED EXAMPLE
The draft shows
  41|     return "draft";
and line 41 must return the label ready. The whole reply is:
=== EDIT: src/labels.cpp LINES 41 ===
    return "ready";
=== END EDIT ===
Several blocks stand one after another, with only blank lines between them, and never one inside another. Every EDIT comes first, then the whole files: a new file is a FILE block of its own, not wrapped in an EDIT, and nothing but further FILE blocks follows it. A reply that changes line 41 and adds a file:
=== EDIT: src/labels.cpp LINES 41 ===
    return "ready";
=== END EDIT ===

=== FILE: src/labels.hpp ===
const char* label();
=== END FILE ===

## RULES
Write only the files you are asked for: an edit or a FILE block naming any other path refuses the whole reply, and nothing is applied. Several edits, and a whole FILE block for a new file beside edits to existing ones, may come in one reply; they are applied together, and one that cannot apply refuses them all, so edits must not overlap and LINES numbers must be the draft's numbers. A CONCERN block, and a SCOPE block where your instructions ask for one, may come before the edits. Never copy the file into a SEARCH block: a few lines, copied from the file without the line numbers (indentation need not match exactly), occurring once. Rewrite the whole file only when most of it changes.

## PRE-FLIGHT CHECKLIST
- One kind of reply: ONLY read lines, or edits (a whole FILE block only when most of a file changes, or for a new file; a CONCERN block, and a SCOPE block where asked, may come first).
- Every header names a file you are asked to write, and LINES numbers are the draft's numbers, without the `N|` margin; edits do not overlap.
- Each SEARCH block occurs once in its file, and each SYMBOL edit holds the whole function.
