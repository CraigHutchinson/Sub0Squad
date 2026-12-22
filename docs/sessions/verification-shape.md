# Follow-up Session: how work is verified, at each level

Status: open (2026-12-22, owner). Backlog: [../core/backlog.md](../core/backlog.md). Run it after the small calculator gets through cleanly (owner). Test-first is not a hard requirement; a root change is open if a review finds value in it.

## Goal
Decide how work is proven at each level (task, module, whole product, iteration), and whether one worker per test and one per code is the right default.

## What is fixed today, and what is not
- The engine does not require test-first. A node's work may be `tests`, `code`, `mixed` (tests and code in one node) or `compose`; a `mixed` node's own tests are
  judged against the code as it was before the change ([loop-core.md](../architecture/loop-core.md) 4.1, 5.7).
- Only the per-module planner path fixes the shape: every module becomes a `test-` item and then a `dev-` item.

## Evidence from 2026-12-22
| Cost seen | Cause |
|---|---|
| The reviewer asked every tester to depend on the code it tests; obeying made a cycle | two items per module |
| A design invented a `tests` module; its two cards claimed one file | tests seen as separate work |
| Testers of a changed module invented values: they could not see it | a second worker with less context |
| A test node was reviewed as code and redone 21 times | test nodes need their own review rules |
| Changed modules needed stubs added before their tests could load | tests run before the code |
| The two cards repeat one contract, so a wrong contract is wrong twice | the oracle is not independent of the card |

What the pair gives: a check written without sight of the implementation, and a gate that must fail before it passes. Neither was measured against an alternative.

## Levels to consider
| Level | Question | Options |
|---|---|---|
| Task (one module) | who writes the check? | pair, test-first (today); one `mixed` node; code first, then an independent tester; no unit test where the module is wiring only |
| Module boundary | what proves modules agree? | contract tests written from the interfaces before any module; checks after assembly |
| Product | what proves the request is met? | acceptance journeys from the request, written first and independent of the design (the validation drive is the start of this) |
| Iteration | what proves nothing was lost? | accepted tests kept; disputes restore |

A lean to test, not a conclusion: acceptance at the product level written first and independently; at the task level choose by risk (shared state, many callers or
changed existing code: a pair; a small leaf: one `mixed` node).

## Proposed measurement
On the small calculator, the same request and scope: the pair against `mixed` nodes, three runs each. Compare accepted items, passes per item, tokens, wall time,
faults found only at integration or validation, and faults a person finds. A `mixed` shape needs the per-module planner to emit one item.

## Agenda
1. Review by level, with an independent reviewer for each of task, module and product, then one that looks across them.
2. Choose what to measure first.
3. Decide what becomes a lever and what stays fixed.
