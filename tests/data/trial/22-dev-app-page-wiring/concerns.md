## CONCERN: contradictory  (dev-app-page-wiring, turn 1)

Where: the card's contract, for the success branch of run(). It says to call renderResult with tag 'result', but the provided tests and the acceptance examples require an empty tag on success.
Evidence: the fake-DOM test 'plus' asserts `tagOf(s)` equals `''`, and the browser test asserts `state.tag` equals `''`. The contract's own example, '3 + 4 = 7', lists no tag.
Proposal: I follow the tests and pass tag '' on success. The planner should correct the contract's 'result' to ''.

