# Kit parts catalogue

**Local catalogue and planned extensions.** [Work packages and proof order](../sessions/kit-parts/roadmap.md) ·
[Owner's direction](tool-box.md#in-house-first-owner-2026-12-14) · [Current capabilities](../core/status.md#1-proven-without-a-model).
The [local CLI](../tooling/cli-reference.md#local-project-parts) covers capture, in-house intake, inspection,
verification and personal promotion. [Local reuse](../tooling/cli-reference.md#using-a-local-part) is opt-in.
[Local development](../tooling/cli-reference.md#developing-a-part) supports self-contained ES libraries.
Shared publication, consumer upgrades and external sources remain proposals.

## Approved in-house interfaces

The [hosted worker path](../tooling/cli-reference.md#one-approved-hosted-worker) assumes a trusted local
operator, adapter and filesystem. The daemon binds one project and a complete set of approved manifest
digests to the workflow. It checks scope membership, eligibility, licences and transitive pins before
copying payloads. The workflow records the project and catalogue digest. Live authority exists only in
the daemon. Recovery preserves records even when the current policy blocks dispatch.

The work card includes the direct module path and interface. Producer tests and source stay in the local
snapshot and gates. Review all other prompt inputs, including diagnostics, before authorising a run.
The daemon rechecks policy, snapshot and selection at launch, reconstructs the worker arguments and
requires a call reservation. The [recording adapter test](../../tests/test_hosted_parts.py) runs offline.
The [synthetic Token Plan check](../proving/kit-parts.md) exercises one real worker.
External identity, OS confinement, team grants and redistribution checks remain open.

## Local store

Under the installation's `state/parts`, `objects/<sha256>` holds a canonical `part-1` manifest and its files.
The [source interface](../../include/sub0squad/part.hpp) reads project or personal scope. Each scope has a
release map in `releases/refs.json`. Project imports have a separate `drafts/refs.json`. These maps record
scope membership. Search rebuilds its results from the manifests on every read. Writers verify staged content
and hold the scope lock while replacing a map. Promotion checks the complete dependency set before making
any of it visible. The scopes organise one installation and assume a trusted filesystem user.

Capture compares current accepted texts and the producing kit against a passing verdict, including the judged
cards, input identities and tests. A tester can pass by exposing failures in the stubs. The developer must pass
the actual tests. A mesh also needs the published delivery bundle and matching editable recipe, placement and
preview. Verification checks retained bytes offline. Only an explicit in-house draft check executes imported
source. Proofs live in [test_part](../../tests/test_part.py) and the optional
[mesh exercise](../../validation/mesh_asset/prove_catalogue.py).

## What the catalogue holds

A **kit** tells Squad how to produce and check a kind of work. A **project part** is something already made that a
project can use, such as a library, a renderer or an editable prop. Its contract says what a consumer can rely on.
An existing **kit part** supplies fields, text or files for assembling a kit. Today these live in
[`registry/parts`](../../registry/parts) and resolve into a self-contained kit snapshot.

Use one catalogue for identities, discovery, evidence and distribution. Keep the kinds explicit. A project part goes
through the consumer's plan and gates. A kit part goes through kit composition, lint, fixtures and replay before
it can enter a new kit snapshot. Preserve the current duplicate-field refusal and `kit show ID --sources`.
Neither kind of manifest may supply commands, grant trust or install a runner.

## One example from request to reuse

1. A planner needs a coordinate transform. It specifies inputs, units, outputs and examples. With discovery enabled
   it finds no eligible part. A developer and tester deliver an ES module under `web/library@1`.
2. The owner captures the accepted implementation, its matching tests and contract as a local revision. A fresh
   workspace proves the package is complete. Promotion to the owner's catalogue makes it available across projects.
3. A second project needs the same transform. Its planner inspects a folded description and pins the revision.
   The library checks pass in Node. A `web/app@1` journey must also demonstrate the result in the delivered page.
4. The project needs an inverse operation. Squad opens an editable copy at the pin, adds tests and implements the
   change. Existing users retain the original. The new revision stays local until the owner promotes or shares it.
5. A team member can propose the improvement upstream. After review, another installation can discover the published
   revision, inspect the difference and explicitly upgrade. A failed upgrade restores its previous lock and product.

## Identity, retention and discovery

| Record | Contents and authority |
|---|---|
| Part | Kind, owner namespace and stable name. A display name or repository URL alone cannot select a part. |
| Revision | A version label and SHA-256 digest of a canonical manifest covering the contract, compatible kits and targets, dependencies, licence, ancestry and file digests. An existing version cannot be rebound. |
| Payload | Declared relative paths, roles, lengths and digests for source, runtime files, tests, fixtures, previews and notices. Include editable recipes and delivery contracts for assets where available. |
| Evidence | Producing kit snapshot hash, accepted input identities, check results, limitations and review. Keep private workflow references locally. Each consumer records its own result against the exact revision. |
| Location | Local store, authorised mirror, Git repository and commit, or upstream package coordinate. A Git commit, Canvas body ID and part digest serve different purposes. |
| Catalogue entry | Searchable purpose, tasks, themes, capabilities, targets, limits and release state. Rebuildable from retained records. Visibility and grants come from owner policy. |

Keep the portable manifest independent of host paths, timestamps, mutable ratings, grants and private run identifiers.
Use deterministic field and path ordering. Preserve file bytes. A changed contract, dependency pin or payload creates
a new revision. Publish additional evidence against the digest without changing it.

Read accepted texts through the [run record](../../include/sub0squad/run_record.hpp) and binary bundles through
published delivery evidence. Stage and verify the complete package before exposing an entry. Promoted bytes must
survive cleanup of the producing run. Protect locked revisions and their dependencies from collection. An interrupted
capture leaves the last valid entry usable. Retain drafts and failed checks separately from accepted candidates.

Search by need and compatible kit, then inspect a folded contract, examples, evidence, licence and limitations.
Filter unauthorised entries before ranking, counting or rendering. Prefer an existing compatible project pin, then
eligible in-house candidates, then approved external candidates. Break equal matches by qualified identity and
revision. Never silently move a pin. A conflicting explicit pin requires a recorded project decision.

## Ownership and distribution

Keep **who maintains it**, **who may see it**, **where it lives**, **where it came from** and **whether it may
leave the machine** independent. A local copy of a third-party library retains its upstream origin.

| Intended use | Default placement and boundary |
|---|---|
| One project | A project-scoped snapshot. Other projects cannot discover it until promoted. |
| My own work | Personal catalogue across my projects. The default promotion is local. |
| Private work | Named authorised consumers only. Keep metadata, previews and source under the same access controls. |
| Shared work | Team or organisation catalogue with separate read, contribution and release authority. |
| Public work | Explicitly released export with distributable dependencies, licence and notices. |
| Existing third-party work | Upstream remains authoritative. A local descriptor can supply a contract, integration recipe and independent tests. |

**Local-only** prohibits external disclosure even when sharing would otherwise be allowed. Apply it to queries,
metadata, prompts, hosted execution, diagnostics, bundles, Git history and downstream exports. Keep permitted local
use possible. Refuse an export whose audience, licence or destination conflicts with any included dependency.
An ordinary publication request cannot lift a local-only restriction. Changing policy is a separate owner action.

## Planning and execution

The [workflow resolver](../../src/part_workflow.cpp) freezes local libraries on submission and checks
the catalogue identity recorded in the workflow. Plan validation uses a temporary view with locked modules
as existing files. The saved plan holds decisions and pins, with no duplicate source text. The lock includes
the consumer test and the transitive source destinations. Individual items see their own dependencies.
Integration repeats the producer checks, merges the selected sources and runs the consumer suite.
For a web app, the named test must serve the actual page and module together. Chrome coverage must
show a function call in that module. Loading an unused import alone is insufficient.

The wider programme also requires the following behaviour as new source types become available.

- Offer `part list` and `part show` to operators and read-only planner tools, including JSON and workflow snapshot
  views. Use the same query for design, human handoff and planning. Preserve today's behaviour when disabled.
- In `plan-4`, carry the module, origin, decision and reference to the exact selection on the relevant item.
  The harness resolves and validates these facts. Record the alternatives and reason, including building fresh.
  The planner never supplies the authority to import a dependency.
- Freeze the eligible catalogue view for planning. Before execution write a workflow lock containing each selected
  revision, its dependency edges, kit expectations and destination. Retain the verified closure beside the workflow's
  kit snapshot. Resume and replay read it offline, rechecking current permissions and integrity. An upgrade produces
  a new lock with the previous one retained.
- Mount exact dependencies read-only in the existing Canvas project view. Materialise identical bytes for gate,
  integration and delivery. Preserve one writer per editable scope. Reject collisions, cycles, unresolved edges,
  incompatible targets and violations of request constraints before work starts. No dependency may weaken a kit.
- Run package checks and verify the contract through each consuming target. A passing producer test cannot close
  an unchecked consumer edge. On optional mismatch record the reason and consider another candidate or build fresh.
  For a required pin raise a limitation through the existing inbox. Preserve accepted work on failure.

## Revision choices

| Choice | Starting point | Result |
|---|---|---|
| Reuse | Exact pin | Read-only consumption with fresh consumer evidence |
| Create | New contract and test | First local release under the proposed identity |
| Refine or improve | Editable copy of an accepted revision | Another version of the same qualified name |
| Extend or fork | Editable copy of an exact base | Separately named derivative with a recorded parent |
| Replace | Required contract and acceptance examples | Independently identified alternative. Retain the superseded selection and reason. |

The local planner reads the same snapshot as an operator. A proposal belongs to one developer item.
On adoption Squad verifies the parent digest and supplies source as editable starting files, except for
replacement. It supplies predecessor tests as read-only inputs in every revision mode and checks the new
test file for a passing case. Recovery verifies the inputs and lock again. A retry keeps its saved draft.
Capture checks the proposed identity against the accepted node and records the request, migration and
parent digest. A parent is historical evidence. Only explicit runtime pins appear in consumer lookup.
Development currently requires a self-contained parent. Existing consumers stay pinned until replanned.

Recheck compatibility against retained contract examples, tests and affected consumers. Show breaking changes,
required migrations and unverified consumers before adoption. A failed draft remains resumable. Promotion requires
evidence for the exact bytes. Changes to kit helpers take effect only in newly resolved kits.

## Trust and external sources

Use [M6 owner confirmation](multi-engine-backbone.md#m6-operator-boundary-and-verification-plan) for external
authority. Keep grants outside worker write scope. `--parts` enables in-house reuse. External sources, including
locally cached third-party code, also require `--external-parts` on the workflow and matching owner authority.
Authorise search for a source and disclosed query, fetch for a specified resource, use for the exact digest
of **each** dependency, and publication for the reviewed export, destination and audience. A grant never propagates
to dependencies. Record decisions without secrets. Recheck before disclosure, load, gate, retry and resume.
Withdrawal holds affected work, records deficiencies on earlier acceptances and preserves the evidence.

Source adapters expose `probe`, `search`, `inspect` and `fetch`. Treat metadata as data. Quarantine retrieved bytes
until verified. Require review, licence clearance and proven OS confinement before executing external code, including
build scripts and tests. Keep network off and writes inside the workspace. An offline package cache alone provides
neither trust nor isolation. Use a wrapper or independently pinned fork when adaptation is needed.

## GitHub publication

Use one repository per independently maintained part under a configured personal account or kit organisation.
This permits separate maintainers, visibility and release schedules. The cost is coordinating repository and
index updates. An optional catalogue repository holds discoverable release descriptors for its own audience.
Keep private entries out of wider indexes. A single part can be consumed directly without an index.

Git records the allowlisted export. The operator adapter uses `gh` with an explicit host and owner/repository
for repository creation, inspection, review and releases. New repositories default to private. Never push the
originating project's history. Review a candidate's files, notices, dependency disclosure, visibility and digest
before any remote write. A contribution goes through a branch and pull request. Verify the merged commit and
release contents before updating the index. Another installation verifies the digest independently.

Record publication progress locally. On retry inspect the actual remote state, resume matching steps and stop on
an unexpected owner, visibility, commit or tag. Never force-push or move a release tag. Index failure leaves a
verified release pending registration. The local catalogue and pinned projects remain usable throughout.
