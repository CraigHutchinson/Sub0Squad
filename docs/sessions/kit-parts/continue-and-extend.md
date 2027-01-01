# KP3 — Continue, extend and upgrade a part

Status: in progress (2027-01-01). Requires KP2. [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

The [agent and operator paths](../../tooling/cli-reference.md#developing-a-part) cover creation, refinement,
improvement, extension, forks and replacement for self-contained in-house ES libraries. Local capture,
comparison and scoped consumer lookup are available. See the [scripted proof](../../proving/kit-parts.md#local-development).
Remaining work includes dependent parts, cross-owner proposals, consumer rechecks, upgrade and rollback,
editable meshes and shared kit helpers. Keep these separate from local authoring.

## Goal

Use the ordinary Squad development loop to improve an existing part. A consumer can keep an old version,
continue an interrupted draft, propose an upstream fix or maintain a specialised derivative. Follow
[revision choices](../../architecture/parts-catalogue.md#revision-choices).

## Steps

1. Add `part develop REF --mode refine|extend|replace` as an entry into normal project submission. Record
   the change request, exact predecessor, contract and editable source. For extension and replacement require
   a new qualified name. Keep the original read-only. A runtime dependency on the base needs a separate pin.
2. Give the responsible owner a Canvas working copy with retained examples, evidence and tests. Resume a saved
   attempt through the existing workflow controls. If only a runtime export exists, request editable inputs or
   offer a wrapper or independent replacement. Do not claim to have continued unavailable source.
3. Use the normal author, tester, reviewer and integration loop. Compare the old and new contracts and observed
   behaviour, including previously accepted examples. Keep a failing draft resumable with its diagnostics.
   Re-run checks for changed inputs and affected consumers. Identify unavailable consumers as unverified.
4. Add `part diff OLD NEW` and `part consumers REF`. Show changed dependencies, compatibility evidence, migration
   instructions, licence changes and known affected locks within the viewer's scope. A maintainer may release
   a new local version after acceptance. Other contributors retain a proposal against the exact upstream base.
   A concurrent change to that base requires reconciliation and fresh checks.
5. Add explicit project upgrade and rollback operations. Trial the new lock in a separate workflow, recheck
   consumers and advance the product pointer only after acceptance. Retain prior pins and evidence. Recheck
   current permissions on rollback. Never change another project's lock as a side effect.
6. Exercise the same revision history on a shared kit helper in an isolated kit project. Re-resolve affected
   kits, show provenance, run the [kit designer fixtures](../../architecture/kit-designer.md) and replay affected
   plans before adoption. Preserve the no-override rule and the old workflows' self-contained snapshots.

## Done means

- Two consumers pin revision A. A third starts a refinement, fails a test, resumes and produces B. A remains
  usable. Upgrade one consumer, show the other's unchanged lock, then restore the first consumer's prior product.
- Extend A under a new identity. Show ancestry, an incompatible change with a migration, an upstream proposal
  without write rights, a stale proposal and a failed upgrade preserving the last good product.
- Extend [retained mesh reuse](../../../validation/mesh_asset/prove_part_reuse.py) and
  [attachment verification](../../../validation/tennis/prove_attachment.py). Change a material from editable
  source. Verify unchanged geometry, slot and attachment, the new export digest and a real integrated preview.
- Recheck kit resolution, replay, project recovery and enhancement rollback plus the
  [programme proof](roadmap.md#end-to-end-proof).
