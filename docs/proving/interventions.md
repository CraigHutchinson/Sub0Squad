# Interventions and Self-Mending Catalogue

**Rule:** every manual fix is a missing self-mending rule—unfinished until it has (a) a regression fixture, (b) a detector, and (c) a mending action.
Classes: **H** harness · **P** plan/architect · **M** model weakness · **C** contract/test · **I** infra/host · **O** operation.

**Next new row number: `115`.**
Resolved historical rows (1–106, pre-consolidation) are preserved verbatim in [../archive.md](../archive.md) (commit `9902b38`). Only **built self-mending tables** and **open / unverified rows** stay here.

## Built Self-Mending Data

- **`registry/mends.json` (`mends-1`):** `undefined-contract-symbol`, `helper-never-defined`, `unused-entity`, `undefined-declared-member` (actions: `add-section`, `silence-unused`).
- **`registry/diagnostics.json` (`diagnostics-1`):** `iterator-for-const-iterator-ref` (GCC hint; edit `const-iterators`) + `leaf.thrashControl`.

## Open & Unverified Rows

| Row | Class | Defect / Gap | Status |
|---|---|---|---|
| 6 | H | Context overflow on repair prompt (window built; automatic context raising not built) | Partial |
| 14 | H | First-cause attribution across cascading gate failures | Open |
| 18 | I | Requeue job automatically after memory-pressure shed | Unbuilt |
| 21 | O | Automated cleanup of stale run directories | Unbuilt |
| 26 | H | Gate failure message should quote failing assertion + contract line | Open |
| 31 | H | Label `frontier-stub` acceptance clearly in reports | Open |
| 41 | I | Repo-level `ctest` wrapper enforcing `ulimit -u` | Unbuilt |
| 45 | P | Explicit compiled-language `CONTRACT` stage | Unbuilt |
| 47 | H | Read `idleShare` from `/slots` + multi-slot daemon lease accounting | Unbuilt |
| 58 | I | `test_shim` intermittent wall-timeout (evidence capture built; root cause unconfirmed) | Open |
| 62 | H | Put-back path after canvas failure untested | Unverified |
| 63 | H | Shorten absolute paths before clipping gate error lines | Open |
| 64 | H | Route test failures to sections by exception message (64a) / stack trace (64b) | Open |
| 72 | H | Daemon fallback `failure.json` path untested | Unverified |
| 77 | C | In-process expectation QA (verify tests against worked examples) | Unbuilt |
| 78 | H | Workflow test proving planned run never hits `frontier-stub` | Unbuilt |
| 89 | H | Forked sections still cannot issue `READ` requests | Open |
| 90–91 | P/C | Open push-back stance & opt-in `leaf.allow.requests` built; awaiting real-model run | Unverified |
| 92 | P | Card rewriter (`rearchitect`) contradicting a worked example undetected | Open |
| 99–106 | H | Recent Dec 2026 web/HTML outline, single-file skeleton, and Canvas framing fixes built (`test_single_file`, `test_fork`); real-model verification pending | Unverified |

## Championship workflow interventions

| Row | Class | Detector and observed failure | Mend and regression evidence |
|---|---|---|---|
| 107 | P | Mechanical plan acceptance passed a best-of-three match that required three game wins. A second plan retained a contradictory worked example. The first plan also indexed past its final opponent, and the revised court mixed height and length. | Held authors at the plan checkpoint. Sol audited the two candidates, then the operator supplied reviewed cards using the normal `project plan` handoff. The fixture needs a semantic review before delegation and a revision gate that compares examples with their contracts. Existing rows 77 and 92 cover the same detection gaps. |
| 108 | H | The cloud adapter looked for dependency files in `product/` before integration. It also skipped plan-supplied tests. | Read named files from the accepted dependency closure, then fall back to the pinned scaffold, given acceptance inputs or the snapshotted Kit file. The regression checks transitive ownership, outdated product output and exclusion of unrelated nodes. [Adapter tests](../../validation/antigravity_sandbox/test_qwen_smoke.py) |
| 109 | H | The provider returned a file block with no contents. The adapter reported success and the gate found a zero-byte test. | Reject whitespace-only output during adapter ingestion and classify the missing file as a protocol error. Reproduced before the change and covered by the adapter test. [Adapter tests](../../validation/antigravity_sandbox/test_qwen_smoke.py) |
| 110 | C | A rendering test waited for an import from a nonexistent module. Accepted browser tests could finish after one match and used incompatible state fields or object identity across Chrome calls. | Hold the consuming authors. Independently review tests against the agreed exports and the full three-round scenario. The gate needs a fast missing-import detector and a review stage that can return an accepted test to its author without losing the rest of the workflow. |
| 111 | H | A card rewrite leaves a control-only pass between the failed draft and the retry. The adapter read only that immediate pass and lost both failure text and prior code. | Find the latest useful diagnostic and each owned draft across earlier passes. Give the new card their pass numbers. The regression checks that edits outside the card stay hidden. [Adapter tests](../../validation/antigravity_sandbox/test_qwen_smoke.py) |
| 112 | O | The inbox can hold authoring while planning finishes. The CLI accepts a replacement plan only while awaiting the first plan. | Used a fresh `do` handoff to submit the reviewed revision, retaining both original plans and their reasons. A revision-aware operator action should replace a held plan before any author starts and keep the original digest and reviewer findings. |
| 113 | I | A provider disconnect raised `RemoteDisconnected` through the loopback bridge. The retry proceeded with the same workflow. | Record the provider failure separately from a gate failure. A typed bridge response and a regression for a disconnected upstream are still needed. The bridge call cap continues to cover attempts. |
| 114 | H | A cloud worker sent a complete fenced engine file without the adapter's outer footer, so the whole reply was refused. | Recover only a closed file fence on an allowed path. Bound each block by its own header, accept the native footer too, and reject unfinished blocks. The unchanged Kit gate still checks syntax and behaviour. The parser regression covers all three forms. [Adapter tests](../../validation/antigravity_sandbox/test_qwen_smoke.py) |

## Unbuilt Self-Mending Infrastructure

- Automated learning ledger (auto-classification, counts, backlog generation, feeding ledger into harness-expert briefings).
- Promoting mechanical historical rows (candidates: 10/12, 25, 64a) into `registry/mends.json` and expanding `registry/diagnostics.json`.
