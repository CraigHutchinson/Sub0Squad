# KP2 — Plan with parts and prove consumption

Status: open (2026-12-30). Requires KP1. [Backlog](../../core/backlog.md#kits-owner-2026-12-14) · [Roadmap](roadmap.md).

## Goal

Have a second project discover, select and genuinely use a component from the first. Implement
[planning and execution](../../architecture/parts-catalogue.md#planning-and-execution) in the existing workflow.
Initial delivery is local and in-house. A planner must still be able to decide that building fresh is cheaper.

## Steps

1. Add an in-house opt-in `--parts` to submission and persist it in the workflow spec. Freeze the eligible catalogue at
   submission beside the kit snapshot. Offer `part list|show --workflow-dir DIR` and matching read-only lookups
   to the designer, planner and human handoff. Use one query and the existing folded view budget. Present the
   previous pin, purpose, examples, constraints and check evidence before offering source. Expose admission,
   materialisation, gate and resume checks to KP4. Deny all external sources until those checks are wired in.
2. Have the planner state the required contract and choose reuse, refine, extend, replace or build. Record why
   promising alternatives did not fit. Add optional typed module, origin, decision and selected reference fields
   to `plan-4` items. Round-trip through JSON and prose planning, review, edits, division and coordinator creation.
   Keep omitted fields absent in existing plans. Until KP3, route requested editing to a visible limitation.
3. Extend common plan validation and snapshot checks. Resolve the dependency closure against the frozen view,
   verify the actual parent and child kits, target, path ownership, exports and contract examples. A divided
   module's stubs must fulfil the parent's interface. Check direct, generated and amended plans identically.
4. Write `parts.lock.json` with exact revisions, edges, bindings and destinations before execution. Retain the
   closure for this workflow. Mount dependencies read-only in Canvas and include them in workspace construction,
   precheck, gate, integration and delivery. Do not charge a developer attempt for a missing retained object.
5. Require a test in the consuming kit for each cross-kit edge. Run the part's checks against the locked bytes
   and the consumer's own checks against the actual delivery. Surface decisions, rejected candidates, failures
   and digest references in the run record and owner views. Resume or replay never consults a newer catalogue.

## Done means

- A two-level scripted plan uses a captured `web/library@1` component from `web/app@1`. Prove the browser
  journey observes the component's result. Show a Node-green, browser-red example blocks acceptance.
- Reject an invalid parent stub, cycle, output collision, missing dependency, conflicting pin and incompatible
  target. An optional miss can be built from scratch. A named mandatory part stays visible as a limitation.
- Pause, change the live catalogue and resume offline. Check identical bytes and decisions. Corrupt a locked
  object and show a hold and recovery. Confirm the disabled path makes no catalogue queries or prompt changes.
- Exercise `test_plan`, `test_planner`, `test_module_planner`, gate and scenario tests plus the
  [programme proof](roadmap.md#end-to-end-proof). Demonstrate that no implementation node rewrites exact reuse.
