# Two accepted suites that contradict (GW26 item 5): design

Status: design only, nothing built. It needs no model to design; it needs a real run to prove the cheap rule below catches anything.

## The problem
Two tester items can each be accepted (their tests compile and pass against their own stub or reference) while asserting incompatible things about one function or one shared output. Nothing signals it. The developer then fails against one suite for good, and the ladder spends its rungs on a defect no code can fix.

## What "contradict" can mean mechanically
Three levels, cheapest first. Only the first is proposed now.
1. **Same subject, different expectation (static).** Both suites call the same function (same name and signature in the plan's skeleton) and one asserts a literal result that differs from the other for equal literal arguments. Detected by reading test files, no execution. Narrow: it only sees literal-vs-literal.
2. **Joint run (dynamic).** Once a developer item exists, run both suites against the one implementation. A pair is *in conflict* when each passes alone on a separate reference but no single build passes both. Needs a reference per suite, which the plan does not have, so this is not buildable without first writing references.
3. **Semantic.** Natural-language requirements that disagree. Needs a model; out of scope.

## Proposal
* Level 1 as a plan-time and acceptance-time check, run when the second suite for a subject is accepted, behind the existing `allowRequests` switch (off by default).
* Result is a non-blocking `proposal` in the inbox naming both test files and the subject (the GW25 route), never a rejection: the check is a heuristic.
* When the developer's failure later names a test file that is one half of a recorded conflict, the GW29 path (revise the tests) is taken at once instead of after two attempts.

## Not decided
Whether a skeleton signature is enough to say "same subject" across items, or the plan must carry an explicit `subject` per tester item. Recommendation: use the signature first and record how often it misses.

## Corrections (Opus review, 2026-12-02)
A plan-time check is not possible, as no suite exists then: compare the examples on the cards instead. When a conflict is found, which suite is revised has to
be said. Reading literals needs a reader per harness.
