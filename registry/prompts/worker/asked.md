{{#tests}}
Item '{{from}}' is graded by your tests and failed them. Some of your tests may contradict the contract.
{{#note}}
Why they come back to you now:
{{note}}
{{/note}}
Failures reported:
{{#failures}}
{{failures}}
{{/failures}}
{{^failures}}
(no pass of '{{from}}' was judged by the tests as they are now: there are no failing tests to quote)
{{/failures}}
{{> worker/dispute-hints}}
{{#leftover}}
A test marked as passing on its own depends on what an earlier test left behind: unless the contract requires that to be cleared, have the test set up everything it reads (every field it uses, or a fresh page).
{{/leftover}}
{{#concluded}}
A reviewer of the failing item concluded this (check it, it may be wrong):
{{concluded}}
{{/concluded}}
{{#said}}
The developer of '{{from}}' said this about your tests (check it, it may be wrong): {{.}}
{{/said}}
{{#answers}}
The planner, who owns the contract, answered '{{from}}' about it; what it says of the tests is for you:
{{answers}}
{{/answers}}
Check each failing test against the contract and fix the tests that are wrong; keep the ones that are right.
{{/tests}}
{{#parts}}
Your part of '{{from}}' passed its own tests, but the integration of '{{from}}' (its tests over all the parts together) failed. Failures reported:
{{failures}}
Fix your part so the combined result passes; keep what already works.
{{/parts}}
{{#asked}}
{{#by}}{{by}} about your work:{{/by}}{{^by}}What is asked of your work:{{/by}}
{{note}}
Take it into account and keep what already works.
{{/asked}}
{{#showIds}}
The matters above, by their ids. Where one is not yours to put right, say so in a CONCERN that names its id and why:
{{/showIds}}
{{#ids}}
- {{.}}
{{/ids}}
