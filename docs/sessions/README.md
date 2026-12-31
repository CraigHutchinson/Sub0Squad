# Session Briefs

A brief is a self-contained spec for one piece of work that a fresh agent or person can pick up with: *"Read `docs/sessions/<file>.md` and do it."* Project-wide state lives in [../core/resume.md](../core/resume.md) and [../core/backlog.md](../core/backlog.md); a brief never duplicates run logs or evidence (link to the doc that owns them).

## Workflow

1. **Write:** copy the template below to `kebab-case.md`, add it to *Active Briefs*, and link it from [../core/backlog.md](../core/backlog.md). Keep single-session briefs concise (< 6 KB) so small 16k workers have ample room for code (`unified-workflow.md` is the master phase-order reference; evidence/tables live in `docs/proving/`).
2. **Pick up:** set `Status: in progress (<date>, <who>)` and work from it.
3. **Close:** move any remaining open points to [../core/backlog.md](../core/backlog.md), then delete the brief (`git log` is the record of done work).

## Evidence-led session handoff

Use the [development evidence model](../architecture/development-evidence.md) across software, modelling, design and other disciplines. Keep one concise entry brief per increment, with linked area detail.

1. **Orient.** Read the project direction and standing rules, current backlog and relevant brief. Verify the isolated checkout, active sessions, latest main, available capabilities and authorised policy. State current proven and unproven obligations.
2. **Frame.** Inventory relevant disciplines, owners, acceptance statements and dependencies; pin reference inputs and prior accepted artefacts. Select the smallest meaningful increment and an appropriate direct, collaborative or supervised process. Ask for missing evidence using the existing request mechanism.
3. **Review.** Use mechanical evidence for simple checks; give agents bounded discipline review packets when the task grows. Consolidate coverage, causes, consequences, contradictory findings and proposed dispositions. Retain unresolved cases and their owners.
4. **Act.** Select an admissible action with evidence and scope. Repair an existing draft, delegate a disjoint responsibility, rectify an oracle/contract, request assistance or escalate as appropriate. Preserve accepted artefacts and recheck changed obligations and affected consumers.
5. **Prove.** For executable workflow changes, exercise real entry points with scripted agents first, including a failure and recovery. Run host-safe build and test gates; use separate authorisation for hosted runs. Compare coverage, retained work, regressions, cost and intervention evidence. Record actual review capability and any limitations.
6. **Hand off.** Record the commit or PR where applicable, exact proof command, artefact identity or evidence location, and observed result in the owning proving document or handoff. Move remaining open decisions to the owning backlog. Update the intervention catalogue with each manual fix, detector, mend and regression. Link next work from the backlog or owning brief; keep transient run logs outside git.

## Template

```markdown
# Follow-up Session: <task>

Status: open (<date>). Backlog: [../core/backlog.md](../core/backlog.md).

## Goal
<one paragraph: what to build/prove, and what not to do>

## Steps
1. ...

## Done Means
<observable end state: tests, docs, or run proof>
```

## Active Briefs

> Run and review process for the delivery-assurance brief: [../proving/g1-delivery-assurance-process.md](../proving/g1-delivery-assurance-process.md).

| Brief | Focus | Priority / Milestone |
|---|---|---|
| [emberwake-qwen-plan-convergence-2026-12-31.md](emberwake-qwen-plan-convergence-2026-12-31.md) | Emberwake on Qwen Token Plan: plan review never converges (9 rounds); options A–E, repro | open (2026-12-31) |
| [claude-endpoint-review-2026-12-24.md](claude-endpoint-review-2026-12-24.md) | Claude endpoints: findings, fixes, the Haiku and Sonnet calculator runs with caps and cost estimates | open (2026-12-24) |
| [gemini-endpoint-review-2026-12-26.md](gemini-endpoint-review-2026-12-26.md) | Gemini (`agy` 1.5.29) endpoint: P1–P5 findings, bridge/ladder integration, `gemini-4-hydrogen-low` calculator smoke run, next `helium`/`neon` runs | open (2026-12-26) |
| [canvas-view-adoption.md](canvas-view-adoption.md) | Every stage sees the project through budgeted canvas views | built; a paired model run remains (2026-12-27) |
| [requirements-layer-2026-12-24.md](requirements-layer-2026-12-24.md) | Requirements of the product and rules of the harness as one layer: origin, standing earned from evidence, contests, carry between runs, kit change proposals (design) | open (2026-12-24) |
| [harness-resilience-2026-12-24.md](harness-resilience-2026-12-24.md) | The fault classes the harness keeps hitting, the invariants and mechanisms that would design them out, and a phased plan (design study) | open (2026-12-24) |
| [harness-rule-audit-2026-12-23.md](harness-rule-audit-2026-12-23.md) | Every rule the harness imposes, the case for and against, and a verdict | open (2026-12-23) |
| [squad-review-2026-12-23.md](squad-review-2026-12-23.md) | Ledger of the end-to-end review: each finding, what was done and why | open (2026-12-23) |
| [verification-shape.md](verification-shape.md) | How work is verified at each level; whether test-first pairs are the right default | open (2026-12-22) |
| [on-demand-context.md](on-demand-context.md) | Agents ask for plan, code and other layered data when they need it: a planning session first | open (2026-12-22) |
| [many-writers-after-backbone.md](many-writers-after-backbone.md) | Multi-writer follow-ons (`K0`–`K4`, `R1`, `L2-rest`, `M1` landed; real-model T0 cases remain) | Next |
| [windows-verification.md](windows-verification.md) | Set up and prove the kit core on a native Windows machine | When a Windows host is available |
| [iterative-workflow.md](iterative-workflow.md) | One data-driven plan, spike, critique and delegate loop at every level | Next major planning session |
| [folded-api-docs-and-tool-validation.md](folded-api-docs-and-tool-validation.md) | Codified platform, Sub0Canvas folded API docs, small-model tool validation | Foundational |
| [canvas-multi-action-and-dogfood.md](canvas-multi-action-and-dogfood.md) | `canvas_patch` and continuations, live `canvas_batch` trials, `S3`/`S4` OSS dogfooding | Next |
| [unified-workflow.md](unified-workflow.md) | Master design & phase order (U0–U8 + B2–B5), CG1–CG11, open GW items | Master plan |
| [design-first.md](design-first.md) | `designed` built-in process landed; S1/A1-rest/P1/D3–D6, contradicting suites, rating kit remain | Next |
| [generalised-delivery-assurance.md](generalised-delivery-assurance.md) | Obligation evidence matrix, runtime-observing gates, composition-first planning, structured repair, planner benchmark and scorecard (G1–G5) | **Next** (baseline: Lylat milestone audit) |
| [plan-quality-hardening.md](plan-quality-hardening.md) | Static ESM/symbol scaffold validator, canonical per-module paths, stateful plan review ledger, brief errata & blocking gate | **In progress** |
| [slot-model.md](slot-model.md) | Canvas-anchor slots for L2/L3 statement/expression grain | After U2/U4 |
| [tier-work-resume.md](tier-work-resume.md) | Proving ladder (hello world → T0 → T1 → T2) & reasoned sizing | Proving |
| [canvas-reasoning-workflow.md](canvas-reasoning-workflow.md) | T0 reasoning experiments (`#2`, `#3`, `#4`, `#6`) & async scratch checks | Proving |
| [engine-registry-integration.md](engine-registry-integration.md) | `Sub0LlmEngine` / `Sub0LlmModelRegistry` provenance & `bench.lock` | Infra |
| [Kit parts roadmap](kit-parts/roadmap.md) | [Catalogue design](../architecture/parts-catalogue.md), dependencies and cross-project proof | Kits programme |
| [KP2 Plan and consume](kit-parts/plan-and-consume.md) | Select, pin and prove parts in their consumer | Start here for parts |
| [KP3 Continue and extend](kit-parts/continue-and-extend.md) | Refine, derive, upgrade and roll back | After KP2 |
| [KP4 Trust and sharing](kit-parts/trust-and-sharing.md) | Ownership, visibility, local-only use and independent authorisation | Start alongside KP2, integrate after KP2 |
| [KP5 Third-party libraries](kit-parts/third-party-libraries.md) | Adapt existing libraries and prove offline consumption | After KP2 and KP4 |
| [KP6 GitHub publication](kit-parts/github-publication.md) | Personal and organisation repositories, contributions and indexes | After KP3 and KP4 |
| [3d-production/production-roadmap.md](3d-production/production-roadmap.md) | Adaptive repair, agent agency, hero character and racket, living 3D environment | Next 3D production increments |
| [Adaptive repair](3d-production/adaptive-repair.md) | Review repeated failures and coordinate scoped repairs | 3D production A |
| [Agent agency](3d-production/agent-agency.md) | Configurable actions, responsibilities and capabilities | 3D production B |
| [Visual direction](3d-production/visual-direction.md) | Mood board and text, mechanical and multimodal review | 3D production C |
| [Hero asset production](3d-production/asset-production.md) | Polished player, rig, racket and reusable parts | 3D production D |
| [Living environments](3d-production/living-environments.md) | Composition, animation and playable championship | 3D production E |
| [Production validation](3d-production/production-validation.md) | Fixtures, evidence and learning across increments | All 3D production increments |
| [Development evidence](../architecture/development-evidence.md) | Obligations, findings, consequences, discipline review and decision accounting | Adaptive production foundation |
| [3d-production-tennis.md](3d-production-tennis.md) | Mesh and character gates, role routing, delegation and a playable WebGL2 tennis proof | After base and organic asset proof |
| [multi-engine-backbone.md](multi-engine-backbone.md) | Multi-engine ladder proof and owner-only portal controls | M5 owner-gated, M6 open |
| [portal-access.md](portal-access.md) | Single authenticated remote Squad portal, responsive web app and optional ChatGPT view | After F1–F2 |
| [visual-evidence.md](visual-evidence.md) | Meaningful programmatic visual checks, confirmed by the multimodal review (design) |
| [vertical-slices-roadmap.md](vertical-slices-roadmap.md) | Plan feedback from later stages, then the game slice by slice with a review at each |

Closed and superseded briefs are in git history and indexed in [../archive.md](../archive.md).
