# Follow-up session: the tester gate that failed a run

Backlog: the tester gate entry in [../core/BACKLOG.md](../core/BACKLOG.md). Evidence: [../core/RESUME.md](../core/RESUME.md) "Standing Test Request".

## Goal

Decide, by measurement, what a tester's tests must show before they are accepted. The gate asks for a fixed 7 in 10 of the tests to fail against the stub, and a
minimum count (`src/harness_common.cpp`); on 2026-12-03 those refusals ended a run with 3 items failed and 8 never started.

## Left

1. Read the three refused test items of that run (records are kept outside the repository): were the passing-on-stub tests worthless, or right (a constant, a
   shape, a guard that a stub satisfies)? Say which, per test. Check too whether a fault of the edit path (Sub0Canvas backlog E1 to E3) played a part.
2. Write the arms with their pros and cons: the fixed share; each test that passes on the stub must say why; a mutation check; a reviewer's judgement.
3. Compare the arms on recorded attempts first, then on paired seeds.

## Done means

A decision record with the numbers, the chosen rule behind a switch with its test, and this brief deleted.

## Environment and constraints

[../core/STATUS.md](../core/STATUS.md#5-standing-rules) sections 5 and 6.
