# Development evidence and decision accounting

Status: project working method (2026-12-18), with proposed automation. Apply discipline packets, consolidation and accounting manually where the harness has no corresponding capability. Reuse the [iterative workflow](iterative-workflow.md), [core loop](loop-core.md), statements, findings, dispositions, revisions and ledger.

## What to account for

At a contract revision r, let O(r) be its set of identifiable obligations, E(r) its available evidence, and F(r) its unresolved findings. Obligations trace to requests, acceptance or constraints. Findings record subject, evidence, affected obligations, consequences, owner and proposed disposition. Decisions record inputs, considered and selected actions, justification, policy check, actor and revision. Results link decisions to outcomes.

Coverage is the set of obligations with current, applicable evidence. Key positional statements by workflow, node, contract revision and statement ID. Carry evidence across a revision only through explicit mapping. Evidence states are met, failed, unevidenced, conflicting or stale; track deferred, accepted limitation and superseded separately as authorised dispositions. Distinguish fact, inference and unknown. Agent confidence never upgrades evidence. Pin job/artefact/contract identities. Record unsupported cases with evidence.

Record affected obligations and consumers, consequence, uncertainty, reversibility and cost of failed action. Separate first causes from symptoms. Contract and policy determine blocking status.

## Dispositions and movement

| Disposition | Meaning and evidence needed |
|---|---|
| Continue | Evidence supports progress without an unresolved blocking finding |
| Repair | Existing obligation holds; owner corrects its implementation and re-gates |
| Delegate | A scoped diagnostic or repair task has meaningful independent responsibility |
| Rectify | An authorised owner corrects inconsistent contract, test, dependency or evidence |
| Recompose | Affected parts and consumers are integrated and checked |
| Request | Missing information, evidence, authority or suitable capability is named |
| Escalate | A stronger agent, different tool or higher owner is eligible and justified |
| Defer | An obligation or improvement is recorded for later with consequence, reason and owner; required unmet obligations remain deficiencies |
| Accept limitation | Applicable authority explicitly accepts a bounded deficiency with consequence and scope |
| Stop or pause | Evidence, safety, capacity or budget prevents an authorised useful move; retained work and recovery conditions are recorded |
| Supersede | An authorised revision replaces an obligation or finding while retaining its history |

Map to existing moves, requests, dispositions and deficiencies. Acceptance preserves failed evidence in the coverage denominator. Only authorised owners waive requirements. Infrastructure/provider failures preserve progress. Add novel cases to policy after reproduction and review.

## Due diligence by discipline

The reviewer or architect derives relevant disciplines, obligations, consumers, review needs and unknowns from the brief, Kits and dependency graph. Examples for the 3D hero are visual direction, anatomy, mesh topology, materials, rig/animation, runtime interchange, quality review and integrated usability. Discover responsibilities dynamically; agents can combine reviews.

Give a small agent a bounded review packet with discipline, obligation IDs, artefact/evidence references, neighbour agreements and context query path. It checks gaps and consequences, submits findings and disposition, and can request specialists or extra evidence. Independent review follows policy; mechanical checks use no model.

Consolidate by obligation and cause, preserving sources. Deduplicate, flag contradictions and uncovered obligations, inspect cross-discipline interactions, route questions to owners. The parent sees complete coverage and may request scoped corrections. Re-evaluate affected obligations and consumers after revision.

## Quantify the process without artificial scoring

| Measure | Definition |
|---|---|
| Verified coverage | Count of applicable met obligations with current evidence / count of applicable obligations; show failed, missing, stale and deferred counts alongside |
| First-cause resolution | Unique first causes fixed and verified by linked recheck / observed first causes; distinguish omitted, overturned, deferred and superseded findings |
| Recurrence and regressions | Repeated unresolved causes across distinct useful attempts, and previously met obligations newly failed |
| Retention | Accepted or useful prior artefacts/parts retained through an action, identified by revision or declared numeric tolerance |
| Decision yield | Per action kind, resolved/new findings, newly met obligations, elapsed and summed durations, model calls, tokens and known costs. Join job/run evidence; a job is not a call and a passing gate alone is not product acceptance. |
| Review completeness | Relevant disciplines assessed, evidence gaps, contradictions, reviewers/capabilities and unaddressed findings |
| Operator dependence | Interventions and unresolved cases by class; distinguish mechanical corrections, proposals and actual committed actions |

Derive measures from existing evidence/journals. Use counts, distributions and individual findings. Project-specific policies may weight them. Use identical definitions for comparisons; distinguish predicted and observed outcomes.

## Example trace from a proved workflow

The [championship fixture](../../validation/tennis/README.md#championship-workflow) yielded 25/26 checks after its first final revision. The recorded finding concerned spectator identity and history. The affected acceptance obligations included distinct player identity and named round history. The consequence was ambiguous results in the exported page. The harness returned the failed assertion to its page owner, which repaired the source on the next pass. The linked gate then passed all 26 checks and the integration passed. The separately exercised standalone human and spectator modes supplied product-use evidence.

The observed test counts are 25/26 and then 26/26. One reported failing test was repaired and rechecked. Formal obligation coverage is unknown because that workflow did not yet pin each test to an obligation ID. Do not substitute the test-pass percentage for that coverage. In a future workflow, the same finding would link the obligation IDs, original artifact and decision, replacement artifact and acceptance evidence. This is a reproducible example of a resolved finding, distinct from the earlier plan and incorrect oracle findings which needed separate review and rectification.

## Increments and open gaps

First prove current repair review with explicit evidence, a guarded action and replayable outcome. Subsequent work adds discipline inventory, review packets, consolidation, stable finding references and derived coverage using existing statements and findings. Introduce one new field or record only where an existing representation cannot express the observed case. Missing evidence, conflicting reviews, cross-owner consequences, unresolved oracle disputes, accepted limitations, stale reviews and uncertain causal attribution are explicit test scenarios. Include reordered statement IDs, an omitted finding on the next review, a waiver retaining failed evidence and replayed jobs. The initial implementation need not automatically resolve every case. Record unsupported cases and their consequence in the [intervention catalogue](../proving/interventions.md) so future capabilities have a known extension point.
