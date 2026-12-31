# KP2 — Plan with parts and prove consumption

Status: local ES module consumption available. [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

## Goal

Extend the [local workflow](../../tooling/cli-reference.md#using-a-local-part) beyond the scripted browser
consumer. Start with [the daemon and Chrome fixture](../../../tests/test_part_workflow.py) and the
[shared resolver](../../../src/part_workflow.cpp). Keep the catalogue opt-in and in-house.

## Remaining work

1. Exercise the whole design, per-module authoring, review, division and replay sequence with scripted
   replies selecting the same pin. Assert that an invalid child stub cannot narrow the parent's contract.
   Check the disabled baseline against the same request and keep prior pins visible on continuation.
2. Prove consumption of the retained mesh in the integrated preview from the
   [programme proof](roadmap.md#end-to-end-proof). Define target-specific evidence before admitting another
   payload type. Keep unapproved external sources out of discovery, planning and execution.
3. Coordinate permission rechecks with KP4 and preserve the exact binding when capturing a new part
   from a consumer. Capture currently refuses items that depend on a locked release.

## Done means

- A two-level scripted plan uses a captured `web/library@1` component from `web/app@1`. Prove the browser
  journey observes the component's result. Show a Node-green, browser-red example blocks acceptance.
- Reject an invalid parent stub, cycle, output collision, missing dependency, conflicting pin and incompatible
  target. An optional miss can be built from scratch. A named mandatory part stays visible as a limitation.
- Pause, change the live catalogue and resume offline. Check identical bytes and decisions. Corrupt a locked
  object and show a hold and recovery. Confirm the disabled path makes no catalogue queries or prompt changes.
- Exercise `test_plan`, `test_planner`, `test_module_planner`, gate and scenario tests plus the
  [programme proof](roadmap.md#end-to-end-proof). Demonstrate that no implementation node rewrites exact reuse.
