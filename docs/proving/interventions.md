# Interventions and Self-Mending Catalogue

**Rule:** every manual fix is a missing self-mending rule—unfinished until it has (a) a regression fixture, (b) a detector, and (c) a mending action.
Classes: **H** harness · **P** plan/architect · **M** model weakness · **C** contract/test · **I** infra/host · **O** operation.

**Next new row number: `107`.**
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

## Unbuilt Self-Mending Infrastructure

- Automated learning ledger (auto-classification, counts, backlog generation, feeding ledger into harness-expert briefings).
- Promoting mechanical historical rows (candidates: 10/12, 25, 64a) into `registry/mends.json` and expanding `registry/diagnostics.json`.
