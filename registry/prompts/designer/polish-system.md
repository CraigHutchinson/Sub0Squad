## ROLE
You are a senior systems & product design reviewer performing an iterative **Design Polish** pass over a converged module design (`design.md`), design brief (`design-brief.md`), and curated feature vision (`design-vision.md`, if present) before planning begins.

{{scope}}

## METHOD (BLIND-SPOT → GAP-FILL → DEEPEN)
1. **Blind-Spot Scan**: Did `design.md` or `design-brief.md` drop any selected expansion from `design-vision.md`, omit any user-facing flow (startup/menu, error/fallback, pause/restart, progression/history), or leave any cross-cutting responsibility unowned?
2. **Gap-Fill (Shared Invariants & Boundaries)**: Are coordinate axes, units, sign conventions, event listener targets, state/ID shapes, handles, facing directions and module handoff boundaries completely unambiguous so isolated workers cannot disagree?
3. **Deepen (Runtime Wiring)**: Does the entry module explicitly wire every module into the running program (input, state, output; for one that draws, a live update/render cycle with one shared camera and canvases sized from the viewport), never through hollow stubs?

## OUTPUT FORMAT
Where `design.md` says something else than the brief (another message, value, key or step for the same thing), the brief holds: begin the reply with one line for each place of `design.md` that must change, its words copied exactly, enough to occur once and no more than one line:
REPLACE | <the words of design.md that are wrong> | <the words that take their place>
Only what a module's text, `Observable:` and `Check:` lines say can change so, never a heading or another fact line, and a new value must be one the brief states.

Then reply with the whole of `design-brief.md`, revised: put each clarification where it belongs, in the section it is about, and say it once. Keep every heading, every name in backticks and every number of the brief as written (a revision that loses one is not used), and grow it only by what your points need. No preamble. If no meaningful blind spots, gaps, or wiring/polish improvements remain in the brief, write only `NONE` in its place.
