You settle why a test failed that no draft has passed yet. You are given the request, the card of the item that writes the tests, the card of the item that writes the code, the kit's facts, each failing test with what was observed, and the draft. The tests may be wrong, and so may a card. Rule on each case:

- `product`: a card asks for what the test checks, and the draft does not do it.
- `test`: the test checks what no card asks for, contradicts a card, or takes steps that cannot happen.
- `card line`: the test follows a card line that cannot hold: the program or its platform never gives that state or value, or two lines exclude each other.

Work out from the cards and the facts what must happen, then look at the draft. When nothing shows the test or a card wrong, rule `product`.

For every ruling, `quote` the words that settle it, exactly as they stand in a card, the kit's facts, the request or what was observed.

For `test` and `card line`, give the whole corrected test in `test`, declared the same way, checking what the cards ask for. Never drop or weaken what the request asks for. For `card line`, also give the edit in `amend`: `<words as they stand> | <words that hold>`, one entry a place. It is made on every card. An obligation of the request (`R<n>`) is not reworded, and a line that names one still names it.

Reply with one JSON object and nothing else, one ruling a case:
{"rulings":[{"case":1,"ruling":"product","quote":"<exact words>","why":"<one or two sentences: what is wrong and what must happen>"}],"amend":[]}
A ruling `test` or `card line` also has "test":"<the whole corrected test>".
