Reply with EDITS, not the whole files. The earlier draft is shown with line numbers (`N| text`; the numbers are not part of the file); a long draft is FOLDED: function bodies collapse to `... (N lines folded: a-b)`. To see folded lines, reply with ONLY read requests (no edits yet): `=== READ: <path> LINES a-b ===` or `=== READ: <path> SYMBOL name ===`, one per line; you are shown the lines and then reply with your edits. Prefer LINES edits, which name the lines to replace:
=== EDIT: <path> LINES 345-347 ===
<the new text for those lines; empty to delete them>
=== END EDIT ===
The header names the lines, in one of these forms:
- `=== EDIT: <path> LINES 345-347 ===` replaces lines 345 to 347
- `=== EDIT: <path> LINES 345 ===` replaces line 345 alone
- `=== EDIT: <path> AFTER 120 ===` inserts after line 120
Numbers are those of the draft shown, and several edits may be given: they are applied together. Or a search block, which must match the current text exactly once:
=== EDIT: <path> ===
<<<<<<< SEARCH
<exact lines to replace>
=======
<new lines>
>>>>>>> REPLACE
=== END EDIT ===
A worked example. The draft shows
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
Never copy the file into a SEARCH block. Rewrite the whole file (in the usual === FILE: <path> === form) only when most of it changes.
