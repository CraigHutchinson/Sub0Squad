# Follow-up Session: Design First and Fidelity Past Green

Status: partially built (`design.md` projection, `mock-designer`, `llm-designer`, nested region claims, one-page skeleton, shared-page calls, and test-name ratchet exist as libraries/flags, but **no built-in process enables them yet**). Absorbs reconciled `contradicting-suites.md` (archived at `9902b38`). Slice order for multi-writer steps is governed by [many-writers-after-backbone.md](many-writers-after-backbone.md). Open owner decisions (#12) live in [../core/STATUS.md](../core/STATUS.md#4-open-owner-decisions).

## Goal

Move from "tests pass" to real user-facing fidelity: design modules recursively before planning, review work cards before coding, let developers push back on bad tests, detect contradicting test suites, and iterate past green.

## Open Slices

- **Enable in a built-in process:** wire the built `design` stage into an opt-in process so real runs can exercise it.
- **S1 (Scoping):** `scope` layer capturing explicit in/out-of-scope axes before planning.
- **A1-rest (Core first):** `app.core` foundation items built and verified before feature leaves.
- **P1 (Prompt lineage):** `READ PROMPT` gives workers bounded access (1 read/attempt) to the original user request so intent isn't lost in telephone-game cards.
- **D3 (Card review):** `leaf.review` checks work cards against `design.md` and worked examples before implementation starts.
- **D4 (Expert charter & honest gate H2–H6):** tell experts what freedom they have (`.dev.test` local checks) while enforcing honest gates that forbid stubbing/gaming acceptance criteria.
- **D5 (Test push-back & contradicting suites):**
  - `TESTCHANGE` channel (up to 3 test changes/round) routed to test owner → arbitrator → owner.
  - **Contradicting suites check (GW26 #5, reconciled with Opus review):** Level-1 static literal-vs-literal check behind `allowRequests`. Because plan-time suites don't exist yet, compare **card worked examples** at plan time and **accepted test literals** via a per-harness literal reader; group subjects by skeleton signature first (recording misses); emit a non-blocking `proposal` naming both suites and which suite should be revised; trigger immediate GW29 test revision if a developer fails on a flagged suite.
- **D6 (Rounds after green):** up to 2 polish/fidelity rounds after initial green, tracing extensions to the request or marking `Extra:`.
- **M (Rating kit):** external rubric/grader scoring user-visible fidelity beyond unit-test pass rate.

## Provisional Defaults

Bounds `4/8/24`; `divideAt` ~3,500 tokens; `design.maxDepth` = 4 (configurable lever recording a deficiency when crossed); 1 `READ PROMPT`/attempt; 3 test changes/round; 2 rounds after green.

## Done Means

An opt-in design-first process runs end-to-end with scripted agents (S1, P1, D3–D6 + contradicting-suites fixture) and passes quick + full tiers; real-model A/B queued in [../proving/EXPERIMENTS.md](../proving/EXPERIMENTS.md).
