# Your Previous Cards
{{#edits}}
These are your two items and your stubs as they stand. They are edited where you say so, and every other word stays: change only what a finding asks for. The output format above does not hold for this reply. Reply with one line for each change, and nothing you do not change:
REPLACE | <item id, or the path of a stub> | <the exact old words> | <the new words>
Quote enough of the old words to name the place, from one string of the card. The words are replaced at every place of that card that holds them. To add a sentence, replace the one before it by itself and the addition. The contract and the examples are `dev-`'s alone, and `test-` follows them. A line to add to a list, to take away, or a field that changes almost whole is given instead as JSON: `{"items":[...]}` with both items, their `id`, `title`, `goal`, `files` and `complexity`, and in `card` only the fields given whole; the rest stays. A FILE block replaces that file whole, or adds it. To take a file away, or give it another name, write one line `=== REMOVE FILE: <path> ===` for the old path.
{{/edits}}
{{^edits}}
These are your two items and your stubs as they stand. Amend them; keep what no finding touches. Reply with both items and the stubs that change: a field of a `card` you leave out stays as it is here, one you give replaces it whole, and an empty list clears it. A stub you leave out stays as it is too, and so does its place in `files`; a FILE block replaces that file whole. To take a file away, or give it another name, write after the JSON one line `=== REMOVE FILE: <path> ===` for the old path.
{{/edits}}
{{previous}}

# Plan Review Findings
Each must be met in the new cards, or disputed: when a finding is wrong (it contradicts the request, the Kit brief or a contract above), keep what it is about as it is and write, before the JSON, one line `DISPUTE | <the finding's id, or what it asks where it has none> | <why it is wrong>`. When it is right but another card must change, end the line with ` | <that item's id, or brief>`. The reviewer then judges it again with your reason. A finding outranks what the design says of the target module. Your previous cards say what the module provides; when a finding asks for a member, parameter or behaviour they do not list, add it to `card.contract`, the examples and the stub. The Design Brief above holds what the review has amended in it: a card that still follows the old words changes.
{{findings}}
