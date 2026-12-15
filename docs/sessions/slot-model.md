# Follow-up Session: Slot Model for Statement and Expression Grain

Status: open (design only; blocked on U2/U4 grain lever in [unified-workflow.md](unified-workflow.md) making L1 runnable). Reconciled with Opus review corrections.

## Goal

Enable micro-delegation below function level (fixture ladder rungs L2 `statement` and L3 `expression`, GW12) by representing holes in a skeleton cleanly without breaking compilation or serialising fillers.

## Design (Reconciled)

- **Slot record:** `{id, owner, kind, type, inScopeNames}` declared in a skeleton.
- **Anchor representation:** represent each slot as a **Sub0Canvas anchor** (preferred over source comment markers or a separate side file, since JS/Python lack typed placeholders and anchors survive edits).
- **Parallel filling:** fill slots independently in parallel rather than compiling in plan order (which would serialise fillers); compose and type-check/compile after all sibling slots land.
- **Plan checks (3):** every slot has exactly one owner; referenced `inScopeNames` exist at the anchor; no overlapping slot spans.

## Steps

1. After U2/U4 lands L1, add slot schema + 3 plan checks.
2. Add L2 (`statement`) and L3 (`expression`) scripted hello-world fixtures (`tests/data/ladder/`) with injected faults F1–F9.
3. Verify each fault raises one deficiency of the right class while keeping every other slot.

## Done Means

Scripted L2 and L3 rungs pass end-to-end through the real daemon, both clean and with injected faults.
