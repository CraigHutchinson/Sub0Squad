# KP6 — Publish and consume parts through GitHub

Status: open (2026-12-30). Requires KP3 and KP4. [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

## Goal

Support an optional repository per independently maintained part under an existing personal account or kit
organisation. An optional index repository lets other installations discover compatible releases. Use the
[publication design](../../architecture/parts-catalogue.md#github-publication). Prove it with a fake `gh`
executable and disposable local bare remotes. No live publication is authorised by this brief.

## Steps

1. Configure host, owner, part repository, optional index and visibility explicitly. Separate personal,
   team-private and public indexes. Support existing repositories and read-only mirrors. Use opaque local aliases
   for private destinations. Keep credentials and remote write tools out of worker environments.
2. Add `part publish REF --dry-run`. Produce a clean export from an allowlist of accepted source, deliverables,
   manifest, contract tests, documentation, licence and notices. Show the exact files, dependencies, base,
   digest, target, audience and proposed version locally. Reject local-only content, incompatible rights,
   private run links and unrelated history. Dry-run requires no network, credentials or installed `gh`.
3. After independent approval, inspect the explicit target using structured `gh repo view` output. Distinguish
   missing access from a confirmed missing repository. For approved creation default to
   `gh repo create OWNER/REPO --private`. Verify the owner and audience before pushing. Never create an organisation,
   change visibility or fall back to another account implicitly.
4. Use Git for commits and named branch pushes from the export. Initialise an empty repository with the approved
   first release. For updates or contributions use the verified upstream base and `gh pr create --repo OWNER/REPO`.
   With read-only upstream access, use an authorised fork or retain a local proposal. Never auto-merge a proposal.
5. Verify the accepted commit and exact export after review. Changed bytes require fresh proof and approval.
   Record the immutable release tag, commit and manifest digest. Publish the descriptor to the appropriate
   index only after the release is verified and the index change authorised. Remote readers use the common
   source interface, inspect metadata without execution and independently verify selected bytes.
6. Record creation, push, review, release and indexing outcomes separately. On retry inspect remote state before
   repeating a write. Resume only matching operations. Preserve an accepted release if indexing fails.
   Reject conflicting tags, unrelated repositories, concurrent base changes or withdrawn authority.

## Done means

- Installation A exports one part to a simulated organisation. B discovers it, verifies a pin, consumes it
  offline and proposes a refinement. Simulate review and release. Upgrade B, replay A's old pin and roll back B.
  Repeat direct lookup under a personal account without an index.
- Inspect fake CLI arguments, exported Git objects and index contents. Confirm no private history, secrets or
  hidden dependencies escape. A public index cannot reveal restricted entries. A denied action makes no write.
- Inject interruption after creation, after push and before indexing. Recover without duplicate repositories,
  releases, proposals or index entries. Simulate rejected review, a forged tag and a visibility mismatch.
  Confirm local workflows still run when `gh` or a remote is unavailable.
- Run adapter, permission and [end-to-end checks](roadmap.md#end-to-end-proof). Record any live proof as
  outstanding until the owner separately authorises its destination, data and operation.
