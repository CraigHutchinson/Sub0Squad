# KP4 — Enforce ownership, trust and sharing

Status: in progress (2027-01-01). [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

The [in-house worker path](../../architecture/parts-catalogue.md#approved-in-house-interfaces) covers
daemon approval of an exact project release set, human plan handoff and revalidation on launch and restart.
The user, installation and adapter are trusted. Team access, publication, OS confinement, revocation during
a live call and general policy across all surfaces still need the work below.

## Goal

Implement a single permission decision for catalogue access and distribution. A project can use a private
component locally without exposing its existence to another project or a remote service. Follow the
[ownership model](../../architecture/parts-catalogue.md#ownership-and-distribution) and
[M6 operator boundary](../../architecture/multi-engine-backbone.md#m6-operator-boundary-and-verification-plan).

## Steps

1. Model the requesting principal, project, workflow, action, source, audience, resource identity and actual
   data leaving the machine. Keep maintainer, reader, contributor and releaser rights separate. Store owner
   policy outside workspaces and agent write scope. Manifests cannot assert privileges or mark themselves trusted.
2. Apply policy before lookup results, counts, previews, prompts or exports are rendered. Offer project-only,
   personal, restricted team and public visibility. A local-only restriction follows derived content and its
   metadata, including hosted context, diagnostics, product bundles and publication previews sent elsewhere.
   A denied lookup must not disclose a private name to an unauthorised reader.
3. Require `--external-parts` in addition to `--parts` and independent owner grants for search, fetch, use of each exact
   revision and publication. Bind the publication decision to the complete export digest, destination and
   visibility. Reject altered, expired or replayed confirmation. Use M6 confirmation outside worker control.
   Keep ordinary agent tools read-only with respect to policy.
4. Traverse the closure before admission and export. Check use and redistribution separately against recorded
   licence terms, attribution, project constraints and audience. Missing or unresolved permission goes to the
   owner with a reason. Preserve notices. No unrelated package acquires trust through a shared publisher.
5. Integrate with KP2's workflow checks. Recheck immediately before each disclosure, load, gate, process launch,
   retry and resume. Serialise revocation with admission. Hold queued work, stop further use by affected active
   workflows and surface an inbox request.
   Preserve accepted work with a deficiency. Journal scope, decision and evidence references without credentials.
6. Provide synthetic owner and source adapters for proof. Keep live external access disabled until production
   identity is proven. Require OS-enforced network and write restrictions before executing third-party code,
   including build and test scripts. A missing boundary must produce an explicit refusal.

## Done means

- Exercise owner, team member, unrelated user and worker identities across local-only, personal, shared, private
  and public entries. Verify a private transitive dependency blocks wider export, including index metadata.
- Demonstrate each missing flag or grant independently denies the operation, even with cached bytes. Show no
  outbound calls or private strings in unauthorised outputs. Exercise a changed destination, forged approval,
  concurrent admission, withdrawal during a run and restart. Recovery must not resurrect a live approval.
- Prove permitted local use continues while sharing is denied. Record the proof boundary for synthetic and
  production paths separately. Exercise policy, daemon recovery, portal and [programme checks](roadmap.md#end-to-end-proof).
