# KP1 — Capture and inspect local parts

Status: open (2026-12-30). [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

## Goal

Give an operator a durable local catalogue of accepted project components with inspectable contracts and
reproducible bytes. Start with one code module and one editable mesh. Follow the
[identity and retention rules](../../architecture/parts-catalogue.md#identity-retention-and-discovery).
Use the accepted records available now. General recovery of interrupted runs stays with
[GW6](../unified-workflow.md#5-open-groundwork-items).

## Steps

1. Add typed manifest, revision, reference and query types beside the kit domain types. Use a separate
   `part-1` package manifest. Keep embedded `KitPart` parsing and resolved kit hashes unchanged. Give the catalogue
   a read-only view of built-in kit helpers, labelled by kind and excluded from project component searches.
   Define the common source interface with a local implementation for the retained store. KP5 and KP6 add
   independent adapters. Do not enable any external operations here.
2. Add `part capture WF NODE --name NAME` for an accepted item. Resolve its contract, producing kit, owned files,
   accepted tester revisions and required dependency pins from the run record. Reject a stale test verdict,
   a taken-back acceptance, an ambiguous region or an incomplete dependency set with an actionable reason.
   Extract only the requested unit. Keep unrelated project files, private paths and prompts out of the package.
3. For binary delivery, resolve the published manifest and retained bundle through the same checks exercised by
   [mesh reuse](../../../validation/mesh_asset/part_reuse.py). Preserve editable recipe, native source, export,
   slot, placement, material contract and preview evidence. Do not infer binary identity from a filename.
4. Support `part import DIR` for an explicitly selected in-house package or source tree with a descriptor.
   Require owner-confirmed local provenance before intake. Defer external or unknown origins to KP5, even for
   a local path. Inspection must never run imported commands. Keep an unproven draft out of normal selection
   until it passes fresh kit checks in an isolated workspace.
5. Store verified payloads by digest under the installation home, scoped to the project until deliberate
   `part promote REF --personal`. Stage writes, validate paths and digests, then publish atomically. Rebuild
   the index from retained manifests. Implement `part verify REF` and deterministic `part list` and `part show REF`
   with JSON, task, theme, kit, target and text filters. Share results with folded Canvas reads.
6. Register the CLI and its help, card and reference. Keep pure parsing and compatibility in the domain layer,
   file access in the store and actual checking in the existing gate. Follow [layer ownership](../../architecture/components.md).

## Done means

- Capture and promote a scripted ES module and mesh. In a disposable home remove the producer workflow, rebuild
  the index, then verify the exact files, editable inputs, tests and evidence from a second project.
- Demonstrate project isolation, repeat capture without duplication and recovery after a partial write.
  Refuse path escapes, links, duplicate paths, digest changes, missing files and rebinding a released version.
- Prove stable discovery, distinct same-name owners, empty searches, JSON parity and no execution on import.
  Run catalogue tests, `test_kit`, `test_kit_gate`, run-store tests and the [programme checks](roadmap.md#end-to-end-proof).
