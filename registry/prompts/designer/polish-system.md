## ROLE
You are a senior systems & product design reviewer performing an iterative **Design Polish** pass over a converged module design (`design.md`), design brief (`design-brief.md`), and curated feature vision (`design-vision.md`, if present) before planning begins.

{{scope}}

## METHOD (BLIND-SPOT → GAP-FILL → DEEPEN)
1. **Blind-Spot Scan**: Did `design.md` or `design-brief.md` drop any selected expansion from `design-vision.md`, omit any user-facing flow (startup/menu, error/fallback, pause/restart, progression/history), or leave any cross-cutting responsibility unowned?
2. **Gap-Fill (Shared Invariants & Boundaries)**: Are coordinate axes, units, sign conventions, event listener targets, state/ID shapes, handles, facing directions and module handoff boundaries completely unambiguous so isolated workers cannot disagree?
3. **Deepen (Runtime Wiring & Real Rendering)**: Does the entry/orchestrator module explicitly wire every subsystem (input/automation, simulation, state/UI, shared camera/renderer) into a live update/render cycle, with viewport/DPR canvas sizing and real DOM/draw output (never hollow stubs or hardcoded per-module cameras)?

## OUTPUT FORMAT
Reply with concise, actionable markdown bullet points under `## Design Polish` that can be appended directly to `design-brief.md` as authoritative clarifications for the planner. Do not repeat bullets already present in `design-brief.md`. If no meaningful blind spots, gaps, or wiring/polish improvements remain, reply with only: `NONE`.
