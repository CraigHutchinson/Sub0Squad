# KP5 — Use existing third-party libraries

Status: open (2026-12-30). Requires KP2 and KP4. [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

## Goal

Let a project use a suitable existing library without copying an entire upstream project into the catalogue or
requiring upstream to adopt Squad's format. Prove the first integration with the
[Qt kit](../../../registry/kits/cpp/qt-app@1/kit.json) and its [offline CPM support](../../../registry/parts/cpm/brief.md).
Use the [common trust rules](../../architecture/parts-catalogue.md#trust-and-external-sources).

## Steps

1. Implement the KP1 source interface over an owner-selected directory, a local Git repository and a local package
   cache. `probe` reports availability, `search` returns eligible metadata, `inspect` exposes contract and
   provenance, and `fetch` places one pinned revision in quarantine. Separate remote access from local inspection.
   Require both `--parts` and `--external-parts` plus the relevant grants for third-party bytes already on disk.
   Keep unknown origins quarantined until verified. A local path cannot establish in-house provenance.
2. Store a Squad descriptor for upstream coordinates, immutable revision, content digest, compatible kit, exposed
   interface, dependency declarations, licence, notices, integration method and independent contract tests.
   Keep provenance on locally patched copies. Resolve tags to commits and pin actual content. Reject a moved
   tag or conflicting cached payload during verification. Never resolve a floating version during replay.
3. Choose the least invasive permitted integration. Use a supported dependency directly, add a local wrapper for
   interface differences, vendor only where redistribution is permitted, or derive a maintained fork when source
   changes are justified. Record why. A request excluding dependencies or third-party code still binds.
4. Resolve build, test and runtime dependencies before execution. Reject incomplete closures. Check each digest,
   licence, grant and target. Keep build instructions under the kit's control. For Qt, project the verified cache
   into an isolated build and produce the kit's pinned CPM declarations and target links. Do not mutate the
   shared cache or let build scripts fetch missing inputs.
5. Prove the upstream interface through the wrapper or direct binding, run the kit checks, then drive the actual
   consumer. Deliver the lock and required notices. Keep a reference instead of redistributing upstream source
   when only use is permitted. Report an unmet delivery requirement through the inbox.

## Done means

- Create a synthetic library with a transitive dependency in a disposable CPM cache. A Qt application loads it
  offline and a window journey observes its result. Repeat from the lock with discovery unavailable.
- Show direct use and a wrapper preserve upstream bytes. Exercise permitted vendoring, a patch with ancestry
  and a rejected source export. Show the stock `cpp/app@1`, `web/app@1` and `web/library@1` restrictions still hold.
- Prove search cannot trigger build scripts. Reject a missing package, changed content, incomplete transitive
  grant and unresolved licence. Prove denied network and out-of-workspace writes under confinement before
  enabling real external execution. Keep simulated and live evidence distinct.
- Exercise adapter and resolution tests, `test_runner_ctest`, `test_window_drive` and the
  [programme checks](roadmap.md#end-to-end-proof). No live registry, installation or download is required.
