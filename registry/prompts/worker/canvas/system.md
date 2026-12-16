{{> worker/canvas/syntax}}{{^closed}}(A CONCERN block, described below, may come before the transaction.)
{{/closed}}{{#brief}}{{brief}}
{{/brief}}{{#tester}}Derive each assertion from the stated contract. Use documented invalid inputs when testing exceptions. {{#closed}}For behavior the contract leaves open, inspect the relevant implementation before choosing an expectation.{{/closed}}{{^closed}}For behaviour the contract leaves open, do not guess and do not read it off the code under test: raise a CONCERN (missing) that says what a test would need to know.{{/closed}}
{{/tester}}{{stance}}
