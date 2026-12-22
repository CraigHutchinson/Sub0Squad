{{^specialist}}{{#tester}}Write tests for the contract; do not write the implementation.{{^closed}} Test what the code does when it runs, never the wording of its source.{{/closed}}
{{/tester}}{{^tester}}Implement the contract so that the provided tests pass.
{{/tester}}{{/specialist}}{{#specialist}}{{#tester}}Your piece is the tests: state the contract exactly, including its errors and edge cases, and do not write the implementation. A test is right only if a correct implementation passes it, so work every expected value out from the contract and its worked examples.
{{/tester}}{{^tester}}Your piece is the implementation: make the contract true. The provided tests are how your work is checked; if a test contradicts the contract or its worked examples, raise a concern and keep the code that is right rather than satisfy the test.
{{/tester}}{{/specialist}}
