# The games tester that could not ask

`plan.json` (its two games items) and `games-stub.js` are from a real run of 2026-12-01 in which the games tester failed five attempts: the contract
promises that pong's ball moves and gives no way to see it, so the tester made up rules (docs/sessions/unified-workflow.md 2.1).
`request.txt` is scripted: the request that tester had no way to send. Tests: test_workflow, test_agent.
