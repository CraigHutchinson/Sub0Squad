# Kit parts catalogue programme

Status: open (2026-12-30). [Kits backlog](../../core/backlog.md#kits-owner-2026-12-14) ·
[Design and shared rules](../../architecture/parts-catalogue.md) · [Session handoff](../README.md#evidence-led-session-handoff).

## Goal

Make each successful project a potential source of tested components for the next one. Prove the local workflow
first. A developer without a GitHub account must be able to capture, find, use, edit, upgrade and roll back parts.
External operations stay disabled until their owner and execution boundaries are proven.

## Work order

Each row is one independently assignable session brief. Start with KP1. KP4 can proceed alongside KP2 after
the local records are defined. KP5 and KP6 use the same permission checks and portable revision format.

| Brief | Requires | Observable outcome |
|---|---|---|
| [KP1 Local catalogue](local-catalogue.md) | Accepted run and delivery evidence | A source module and editable asset survive removal of their producing workflow |
| [KP2 Plan and consume](plan-and-consume.md) | KP1 | A second project selects a part and proves it in the actual target |
| [KP3 Continue and extend](continue-and-extend.md) | KP2 | A revision and a derivative coexist with old pins, with upgrade and rollback |
| [KP4 Trust and sharing](trust-and-sharing.md) | KP1 to start, KP2 for integration | A common decision protects discovery, execution and export, including after restart |
| [KP5 Third-party libraries](third-party-libraries.md) | KP2, KP4 | A compatible project uses an existing library without changing upstream |
| [KP6 GitHub publication](github-publication.md) | KP3, KP4 | Two installations exchange a reviewed revision using independent repositories and a shared index |

KP1–KP3 use only locally produced, permitted in-house work. Until KP4, enforce project and personal isolation,
exclude external sources and block off-machine use of catalogue data. KP4 can prove its denials and synthetic
grants while [M6](../../architecture/multi-engine-backbone.md#m6-operator-boundary-and-verification-plan) and
OS confinement are outstanding. Keep live integrations unavailable where those prerequisites are missing.
No package authorises a download, credential change, hosted run, remote creation or upload.

## End-to-end proof

Use scripted agents through the ordinary submission, design, plan, gate, integration and delivery paths.
Use isolated homes and disposable fixture repositories. The same request with the catalogue disabled is the
baseline. Never place a fixture's solution in a kit or planner prompt. Each package proves the steps it enables
and rechecks previously working steps. Whichever of KP5 and KP6 lands last runs all three scenarios from scratch.

1. **Software.** Produce a library, capture it, remove its disposable producer and consume it in a browser project.
   Interrupt and resume offline. Make a failing improvement, recover, release locally, then upgrade one consumer.
   Share a reviewed revision through a simulated organisation and consume it from another installation.
2. **Asset.** Capture a retained mesh and editable source, reuse a placement contract in another workflow, change
   one material and prove unchanged geometry and attachment in the integrated preview. Reject a corrupt export.
3. **Existing library.** Use a synthetic offline CPM dependency with a transitive dependency. Exercise a missing
   grant, an incompatible kit, a successful Qt consumer and a blocked redistribution.

For each increment, first reproduce the failure at the smallest stage or node. Use `--stop-after`, `--start-from`,
`project pause|resume|retry` and `replay` where applicable. Then run a fresh scripted workflow. Follow
[host safety](../../core/status.md#6-host-safety) and [build and test tiers](../../dev/dev-setup.md).
Run the quick tier, affected suites and documentation checks. Update capability lists only as behaviour lands.

Record request, seed, process, kit and part digests, Canvas revision, selected and rejected candidates, consumer
checks, interventions, retained work, generated implementation nodes, calls and tokens. Compare equivalent outcomes
before claiming saved work. Keep proof commands and results in the owning proving record. No runs go in the briefs.
Preserve the planned five-seed paired [browser OS](../../requests/browser-os.txt) experiment for a separately
authorised model run after scripted proof. Report unverified platforms and missing evidence explicitly.
