# Adaptive repair and responsibility

Status: in progress (2026-12-18). Extend the [core loop](../../architecture/loop-core.md) and its decision stage. The existing failed-gate path in workflow_jobs.cpp calls chooseMove in moves.cpp. Passing-gate critique alone cannot diagnose repeated failed attempts.

## Decision

Review-led configurable options. Agents provide a proposed action, concrete evidence and the responsibility boundaries. The harness checks the proposal against process policy, ownership, known dependencies, the active contract revision and available resources. The same generic mechanism serves 3D, code and other disciplines.

Use prior artefact revisions, distinct completed gate failures, successful checks, relevant neighbour interfaces and unresolved requests as input. The [development evidence model](../../architecture/development-evidence.md) defines how to quantify covered obligations, causes, consequences, decisions and limitations across disciplines. Repeated failures are a reason to diagnose. Their count alone cannot determine the cause. A failure may originate in the implementation, test oracle, architecture, provider or harness.

| Evidence | Candidate action |
|---|---|
| Localised defect or near-pass | Retain draft and repair the affected owned part |
| No progress in a shared area | Review and delegate diagnosis or narrow repair |
| Separably failing responsibilities | Delegate the affected partitions with disjoint write scopes and agree composition |
| A contradictory or incorrect oracle | Review and return findings to its actual owner |
| Incompatible contracts | Request revision from the common owner, then recheck consumers |
| Capacity limit or structural flaw | Propose a broader architectural division with preserved obligations |
| Missing observable | Request the smallest sufficient evidence |
| Provider or harness fault | Use existing typed failover, pause or mechanical mend |

Offer one or several candidate actions, a rationale tied to evidence, required inputs and expected effect on existing artefacts. The reviewer may recommend retaining the current architecture. Hold when a required review or answer is unavailable. Reject a malformed or out-of-scope proposal with a reason and a chance to revise within the configured resource policy.

## Responsibility and retention

A coordinator can assign investigation without granting write access. For repair, assign an existing owned file/section or an artefact component such as a material slot, joint or socket. Disjoint repairs compose; intersecting edits need a common owner or serial revision. Use the existing canvas ownership, amended plans and contract revisions. Support testing by the same owner, an existing accepted suite or a delegated tester as appropriate. A split does not imply a mandatory number of children, a mandatory code/test pair or an architectural rewrite.

Pin a good available draft by identity and grant child access to its relevant dependencies. Keep accepted siblings and previous revisions. Reject inconsistent worked examples, lost obligations, unauthorised writes, cycles or a proposal against stale evidence. Recheck changed parts and affected consumers before promoting an integrated revision. Persist decision evidence through journal replay.

## Enable the first review slice

Create a process with the new review move after the three mandatory guard moves and before ordinary task choices. Keep the existing options as candidates.

```sh
sub0squad process show iterative | python3 -c '
import json, sys
p = json.load(sys.stdin)
p["name"] = "repair-reviewed"
p["decide"]["moves"].insert(3, "adaptive-repair")
print(json.dumps(p))
' > repair-reviewed.json
sub0squad process check repair-reviewed.json
sub0squad process add repair-reviewed --file repair-reviewed.json
```

Use this named process with `do --process repair-reviewed` and configure the reviewer through the existing ladder or engine routing. The opt-in move may be removed or ordered after another permitted strategy. A healthy authorised local completion reviewer is required for model-led repair review in this slice.

## First delivery

Introduce an opt-in adaptive-repair move at the failed-gate seam. A read-only triage job within the existing loop reviews distinct useful failures and progress and proposes an admissible action. Key its evidence to the failed attempt, contract revision and draft identity. Validate against existing guards. A stale, missing or malformed review holds or requests a corrected review, without setting aside tests. The initial scripted proof must exercise the recurring near-pass championship failure, demonstrate retaining its draft and choosing a focused action, and leave ordinary direct tasks cheap. Subsequent slices can extend structured proposals to include scoped repair-part delegation and held-plan revision.

Initial boundaries: the opt-in move reviews once per node using a local completion reviewer, with guidance available to completion authors; CLI-author guidance is a separate extension point. It offers eligible existing actions and restricts near-pass choices to retaining the whole draft. A deeper structural proposal, repeated review per evidence revision, and repair-subpart ownership need the next slices. Route test disputes by explicit attribution.

Astra's review identified the relevant seam and the risk of mechanically sending repeated failures to the first test dependency. Require attribution or an explicit request when multiple test owners are plausible. Verify replay idempotence, changed contract revisions, failures that improve, and accepted sibling retention.
