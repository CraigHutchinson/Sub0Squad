# Interventions and Self-Mending Catalogue

**Rule:** every manual fix is a missing self-mending rule—unfinished until it has (a) a regression fixture, (b) a detector, and (c) a mending action.
Classes: **H** harness · **P** plan/architect · **M** model weakness · **C** contract/test · **I** infra/host · **O** operation.

**Next new row number: `123`.**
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
| 113 | I | A provider disconnect raised `RemoteDisconnected` through the loopback bridge. The retry proceeded with the same workflow. | The bridge sends a sanitised 503 on an upstream disconnect or 504 on a timeout and releases the metered slot. The adapter reports the typed failure. The loopback regression injects a disconnect and checks the response and meter. [Bridge tests](../../validation/antigravity_sandbox/test_qwen_smoke.py) |
| 114 | H | A cloud worker sent a complete fenced engine file without the adapter's outer footer, so the whole reply was refused. | Recover only a closed file fence on an allowed path. Bound each block by its own header, accept the native footer too, and reject unfinished blocks. The unchanged Kit gate still checks syntax and behaviour. The parser regression covers all three forms. [Adapter tests](../../validation/antigravity_sandbox/test_qwen_smoke.py) |
| 115 | H | Exhausting the bridge allowance yielded 402 but the adapter called it engine-unavailable, so the loop used general retry and division paths. | Classify limit and quota responses as `quota_exhausted`, 429 as `rate_limited`, and authentication refusals separately. The regression injects each refusal and checks the safe diagnostic. |
| 116 | P | One skill assertion failed in a six-test engine gate. The default process divided the engine, consumed the remaining stage allowance, and left unrelated subnodes failing. | The next run uses an indivisible controller and page configuration with retained assets. Before automatic division, review whether the intact draft still satisfies most behaviour and whether the known failure spans shared simulation state. The recorded 5/6 gate is the reproduction. |
| 117 | C | A legal first bounce followed by an outside second bounce or court escape was scored against the hitter. Repeated AI timing rolls also erased skill differences. | Sol mended landing-directed flight and net crossing, made one AI contact decision per incoming shot, and awarded post-bounce misses to the hitter. The side-swapped seeded tests and a new legal-bounce escape regression passed on the corrected draft. |
| 118 | C | The controller passed 15 tests after an automatic pause repair. Operator review found manual steps left the painted UI stale and normal restart cancelled its only animation loop. | Sol corrected RAF restart, manual step rendering, persistent Controls, deuce labels and the court-relative key directions. The previous controller failed all three initial Chrome checks; the corrected controller passed its 18-test suite including a fourth keyboard regression. |
| 119 | C | The browser test insisted the first seeded human serve had a CPU return. A legal ace or missed return failed the HTML gate, though the keyboard championship was playable. | Sol revised the oracle to play a bounded series of actual human serves and require the opposite player to hit back in the same point. Unchanged page passed all five browser cases. |
| 120 | H | Concurrent Chrome test files stalled their before hooks, and the latest gate explicitly reported `S0Q-INFRA: Chrome did not start: Chrome exited`. The same guarded championship suite passed 25/25 in 4.3 seconds with one file at a time. | Serialise test files for Node Kits that declare Chrome; keep two-file execution for Node-only Kits. Regress both profiles in `test_runner_node`. The existing lost-gate recovery re-gated and integrated the retained Qwen attempt without another model call. |
| 121 | C | The integrated page drew both players in red and reported generic spectator identities. The final Qwen revision passed 25/26 checks, with the named championship history assertion failing. | Added assertions for distinct team colours and named opponent history. The harness returned the failed assertion and Qwen repaired it in the second pass. All 26 tests and Kit integration passed. Replay the [championship fixture](../../validation/tennis/README.md#championship-workflow). |

| 122 | H | Repeated gate failure could lead straight to a division or card rewrite, even when the retained draft was close to passing (championship row 116). | Add the opt-in `adaptive-repair` move: a separate read-only reviewer receives repeated task-failure evidence and the coherent best draft; the scheduler validates the proposed existing action against policy, current item, contract revision and gate job. A malformed or ineligible proposal pauses. The first slice protects near passes, handles one review per node, and uses local completion reviewers. Test scripted retry and division choices, invalid proposals and real commands against recorded replies. Scoped repair-part delegation, repeat review across revised evidence, test-owner attribution and full discipline coverage remain in the [development evidence model](../sessions/3d-production/development-evidence.md). |
| 123 | H | A modelling worker produced correct box placements but repeated a duplicate generated material after a failed rearchitecture job displaced the earlier gate feedback. The mesh runner also discarded detailed validation errors. | Pass mesh failures through the TAP parser's error field and preserve the specific Blender/consumer rejection. Route hosted workers through the accounted adapter, supply the pinned specialist kit and given gate contract, and retain the latest gate feedback and editable draft across failed manager jobs. Scripted stack faults and adapter context tests cover the detector and repair. The subsequent Qwen run accepted a three-box GLB in one call. Hosted manager-role routing after an actual failed gate still needs separate proof. |
| 124 | I | The Qwen bridge repeatedly logged `RuntimeError: can't start new thread` and closed incoming sockets without a response despite having spare file descriptors. | Prestart a bounded, reusable request pool sized to the advertised slots plus one status worker. Reject excess completions without charging another call, and bound the pending socket queue. The loopback regression forbids starting any new threads after startup and checks status, overload and subsequent completion recovery. |

## Unbuilt Self-Mending Infrastructure

- Automated learning ledger (auto-classification, counts, backlog generation, feeding ledger into harness-expert briefings).
- Promoting mechanical historical rows (candidates: 10/12, 25, 64a) into `registry/mends.json` and expanding `registry/diagnostics.json`.
