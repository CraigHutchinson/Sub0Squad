# Design: Iterative Polish & Enhancement Cycle for Sub0Squad

> **Context:** Grounded in direct code audit of `src/prompts.cpp`, `src/enhance.cpp`, `src/validator.cpp`, `src/daemon_workflow.cpp`, `src/runner_node.cpp`, `registry/processes/full-polish@2.json`, and `registry/prompts/validator/visual-review-system.md`, informed by live Hydrogen Lylat Wars proving runs (`lylat-gemini-hydrogen-1` & `lylat-gemini-hydrogen-full-1`) and [anthropic-dev-polish-prompt.md](../tooling/anthropic-dev-polish-prompt.md) ([Sub0Squad#16](https://github.com/CraigHutchinson/Sub0Squad/issues/16)).
> **Method alignment:** Follows [project.md](../core/project.md) (work is kept; progress-based stopping over arbitrary low counts; generic shared harness across disciplines; harness defects fixed in the harness; A/B verified on identical seeds).

---

## 1. Diagnosis: Why Polish & Enhancement Stalled Today

Observing `lylat-gemini-hydrogen-full-1` (`full-polish --scope ambitious`) alongside the C++ source reveals **four structural gaps** that prevent iterative craft improvement even at maximum current settings:

| # | Gap in Current Code | Exact Location | Observed Symptom on `lylat-gemini-hydrogen-full-1` |
|---|---|---|---|
| **G1** | **One flag conflates *Feature Scope* with *Craft/Polish Depth*** | `src/prompts.cpp:276-285` (`scopeLevel`), `registry/processes/full-polish@2.json` | `--scope` simultaneously drives pre-build ideation (`ideationRounds`: 0/2/all), design/plan polish, AND post-build `enhanceRounds` (0/1/all). You cannot ask for *"build strictly what was asked (`asked`), then polish craft deeply"*, and `llm-validate` does not receive `--scope-level` at all. |
| **G2** | **`enhance` is a passive backlog drainer (`tier: stub`), never an active whole-product critic** | `src/enhance.cpp:147-286`, `full-polish@2.json` | `enhance` makes **zero model calls** and **never inspects the assembled product or rendered frames**. It only drains per-node code-review `proposed: register` findings and worker `CONCERN`s written *before* the app ever ran. When isolated module reviews pass cleanly, `enhance` logs `0 registered, 0 node(s) to improve` and exits in 10ms — leaving all 3 enhancement rounds unused. |
| **G3** | **Visual review is a binary *defect gate*, never a *craft critique*** | `registry/prompts/validator/visual-review-system.md`, `src/validator.cpp:550-585` | Visual review passes once the screen is non-blank, unclipped, and buttons are styled (`VISUAL_VERDICT: pass`). `minor` aesthetic findings are explicitly forbidden from failing the verdict and are **never promoted** to `artefact::enhancement` / `registeredFindings`. Mechanical star lines, smooth un-displaced icosahedron asteroids, and flat-primitive hulls pass immediately with `0` enhancement items. |
| **G4** | **Single-point capture & text-only node reopening** | `src/runner_node.cpp` (`kDrive`), `src/daemon_workflow.cpp:453` (`applyGuidance`) | `kDrive` captures only startup and first ~1–2s gameplay frames — never multi-stage vistas (e.g., Canyon / Boss zones), close-up hero asset views, or back-to-back frame bursts for flicker/motion defects. When `enhance` *does* reopen a node via `applyGuidance`, the worker gets text bullets only — never the rendered frame or quantitative craft targets showing *what* looks fake. |

---

## 2. Core Design Principles

1. **Decouple *Scope* (what to build) from *Polish* (how deeply to inspect, critique, and refine what was built).**
2. **Treat the first validated build as *Draft 1*, not the finish line** — matching the core insight of [anthropic-dev-polish-prompt.md](../tooling/anthropic-dev-polish-prompt.md).
3. **Never regress working software:** every polish round snapshots `validated-product` (reusing the existing `keepValidated` / `restoreValidated` + `enhancement-base` rollback machinery in `src/kit_gate.cpp`). A polish pass that breaks tests, drive checks, or lowers visual quality rolls back cleanly and records what failed to land.
4. **Discipline-agnostic, kit-specialized:** the polish loop itself lives in the shared harness (`llm-enhance` / `process-2` / Canvas store), while each kit supplies its own **craft rubric & capture hooks** (`web/3d@1`, `web/app@1`, `cpp/qt-app@1`, `3d/mesh@1`, etc.) — no hardcoded Lylat Wars or Three.js rules in C++.
5. **Visual & behavioral evidence closes the loop:** critique agents inspect *actual rendered outputs* (multi-state screenshots, close-ups, adjacent-frame motion pairs, `measure.json`, audio/DOM telemetry), map each craft finding to the **owning module/node**, and pass both the structured critique and relevant frame(s) into the reopened worker (or surgical whole-product polish pass).
6. **Progress-based stopping + honest closing report:** iterate while the critic finds high-value (`value >= threshold`) concrete defects and scores/defects improve; stop automatically on convergence, oscillation, diminishing returns, or budget reserve, and emit a closing **"What remains weak / unchecked"** section in `report.md`.

---

## 3. Separating the Two Levers: `--scope` vs `--polish`

### 3.1 Clean Axis Split

| Lever | Controls | Values |
|---|---|---|
| `--scope` | **Feature & design breadth** (what is designed and planned before build) | `asked` (strictly requested), `relevant` (expected UX/ergonomics), `ambitious` (rich expansions in `design-vision.md`) |
| `--polish` *(new, orthogonal)* | **Craft bar & post-draft iteration depth** (inspection, fresh expert critique, targeted rebuilds) | `none` (ship after validation), `standard` (1 critique+polish cycle on major/high-value craft issues), `high` (up to 3 cycles, full reference/detail bar, rebuild permission), `max` (progress-stopped until critic converges or budget reserve hits, multi-view/burst capture, fresh final critique) |

**Backward compatibility:**
- If `--polish` is omitted, derive a sensible default from `--process` and `--scope` (`standard`/`planned` → `none`; `full-polish` with `asked` → `standard`; `full-polish` with `relevant` → `high`; `full-polish` with `ambitious` → `max`), preserving existing CLI behaviour while letting users explicitly combine e.g. `--scope asked --polish max` or `--scope ambitious --polish standard`.
- `ScopeLevel` (`include/sub0squad/prompts.hpp`) keeps ideation/design/plan breadth; a sibling `PolishLevel` struct governs:
  - `critiqueRounds` (max active craft-critique + rebuild cycles; `max` uses process ceiling with progress-based stop),
  - `minValue` (minimum finding value to act on: `standard=3`, `high=2`, `max=2` with value-1 grouped if cheap),
  - `captureMode` (`quick` | `multi-state` | `full-burst`),
  - `allowRebuild` (explicit permission in worker/repair prompt to discard and rebuild a weak visual/procedural generator rather than micro-tweaking broken primitives),
  - `finalAudit` (fresh-context closing critique writing `"What remains weak or unchecked"` to `report.md`).

---

## 4. Architecture of the Active Polish & Enhancement Cycle

```mermaid
flowchart TD
    A["Build + Integrate + Validate (Draft 1)"] --> B["keepValidated() snapshot"]
    B --> C["Capture Craft Evidence Packet\n(multi-state views, close-ups, burst frames, measure.json)"]
    C --> D["Fresh-Context Expert Critique\n(llm-critique: no author history,\nkit craft rubric + request + vision + frames)"]
    D --> E{"Actionable findings\n(value >= minValue)\nand progress improving?"}
    E -- "No (converged / diminishing / budget)" --> I["Final Sharp Render + Honest Weakness Report\n(report.md: remaining weak & unchecked items)"]
    E -- "Yes" --> F["Route Findings by Owner & Blast Radius\n(node-scoped reopen vs cross-module polish)"]
    F --> G["Targeted Rebuild / Polish Pass\n(receives critique + owning screenshot + rebuild permission)"]
    G --> H["Re-Integrate + Validate\n(tests + drive + measure + visual gate)"]
    H --> J{"Passed & Quality\nImproved?"}
    J -- "No" --> K["Rollback to validated-product\n(mark unlanded, record why)"]
    K --> I
    J -- "Yes" --> B
```

### Stage-by-Stage Breakdown

#### Stage 1: Draft 1 Baseline (Vertical Slice First)
- Keep the existing `design → plan → build → integrate → validate` pipeline intact as **Draft 1** ("get a working end-to-end version first, passing all unit/integration tests and baseline visual defect gate").
- `keepValidated()` persists the proven Draft 1 snapshot (`validated-product/`) before any polish pass mutates code.

#### Stage 2: Richer Evidence Capture (Kit-Pluggable)
A critic can only fix what it can see. Extend the kit capture surface (`runner_node.cpp` `kDrive` + `project-checks.json` + kit-supplied capture hooks) cleanly:
- **Multi-state / multi-stage capture:** Allow `project-checks.json` (and kit briefs) to request **stage/mode showcase captures** (e.g., for `web/3d@1`, optional deterministic query/hash or keyboard preview triggers or timed progression snapshots for Zone 1 / Zone 2 / Zone 3 / Hero close-up) so the critic actually *sees* the canyon walls, rocky arches, asteroids, starfighter silhouette, and boss cruiser rather than only t = 1s of Zone 1.
- **Back-to-back burst frames (`captureBurst`):** Add an optional journey action `burst` (e.g., 3 frames spaced 120ms apart) saved as `drive-<journey>-f1..f3.png` (or a single 3-panel contact sheet PNG to stay token-cheap!) so the vision critic can spot **flicker, Z-fighting, popping, static/frozen animation, or linear particle artifacts** directly.
- **Quantitative scene telemetry (`measure.json`):** Extend `measure.mjs` with cheap structural craft metrics alongside existing visibility/penetration checks:
  - Geometry diversity / vertex-count summary per scene subject (flags when an "organic canyon/asteroid/starfighter" is composed solely of 12-triangle un-displaced boxes or identical smooth spheres!).
  - Particle/star spatial distribution entropy / collinearity check (would have mechanically caught the diagonal line of stars in `lylat-gemini-hydrogen-full-1`!).
  - Color/contrast histogram & lighting dynamic range (flags flat ambient-only scenes with zero specular/shadow contrast).

#### Stage 3: Active Fresh-Context Expert Critique (`llm-enhance` / `critique` mode)
Upgrade `enhance` from a pure stub (`tier: stub`) to a **two-phase stage** (preserving zero-model stub mode for `mock` / `--polish none` / unit tests!):
1. **Phase A — Collect existing backlog** (current `registeredFindings()`: per-node review `register` findings + worker `CONCERN`s + `minor` visual findings now persisted from `validator.cpp`!).
2. **Phase B — Active Fresh Expert Critique** (when `--polish >= standard` and an engine is provided):
   - Runs a **fresh-context specialist critic** (zero author conversation history) shown:
     1. User Request + `design-vision.md` (if present),
     2. The kit's **Craft Rubric** (`registry/kits/<kit>/craft-rubric.md`, e.g., `web/3d@1` covers silhouette & proportion, organic/natural vs bare-primitive geometry, surface variation/strata/displacement, lighting/atmosphere/depth cues, motion continuity, background/peripheral detail, HUD legibility),
     3. Attached rendered screenshots + contact-sheet burst + `drive.txt` + `measure.json`,
     4. A compact **module ownership map** (`node_id -> files -> summary` from `plan.json` — NOT full source code, keeping context lean!).
   - **Structured output format** (strictly parsed, recorded on Canvas `reviews` / `issues` layers):
     ```
     CRAFT_SCORE: <1-10>
     POLISH_VERDICT: converged | improve
     CRAFT_FINDING | <value 1-3> | <cost S|M|L> | <target_node_id> | <screenshot_file> | <tweak|rebuild> | <concrete visual/craft defect & what higher-craft replacement looks like>
     STILL_WEAK | <honest remaining weakness or unchecked area>
     ```
   - Notice the **`tweak | rebuild`** field (directly from Anthropic's prompt: *"if something still looks off after a few tweaks, it's fine to throw it out and rebuild it"*): if a finding targets a node that was already tweaked in the previous round without resolving, the harness escalates its disposition to `rebuild` automatically!

#### Stage 4: Targeted Execution & Visual-Aware Reopening
Two clean execution paths based on finding scope (reusing existing daemon/node machinery — no second scheduler!):
- **Path A — Node-scoped reopen (default, parallel across independent nodes):**
  - Uses existing `applyEnhancement()` → `dispute` flow in `src/daemon_workflow.cpp` (so accepted work is backed up in `enhancement-base/` and rolled back automatically if integration fails!).
  - **Key upgrade:** Pass the **relevant screenshot(s) + `measure.json` excerpt + `tweak|rebuild` directive** into the reopened node's prompt (only when the engine supports vision, with crisp text description fallback for text-only engines), AND allow the worker to see the **kit's craft-upgrade recipes** (e.g., for `web/3d@1`: displaced `BufferGeometry` rock strata & irregular canyon walls, arched spline/extruded formations, multi-part beveled/tapered hulls, procedural canvas bump/roughness/albedo textures, Poisson/jittered 3D starfields).
  - **Preserve L1 contracts:** Reopened dev nodes still pass their own L1 tests + full integration + validation.
- **Path B — Cross-module / Entry visual polish (when a finding spans lighting + renderer + world + HUD):**
  - Handled directly by `llm-validate`'s existing surgical repair engineer (which already edits across `product/` files with Canvas folding and rolls back per-attempt regressions!).
- **Worst-first batching:** Each round selects at most **K highest-value findings** (default top 3–5 findings, capped at 1–3 nodes per round) instead of reopening 10 nodes at once (which caused `calc-haiku-full-10` to blow its \$10 cap by reopening 10 nodes simultaneously!).

#### Stage 5: Verification, Monotonic Quality Gate & Progress-Based Stopping
After each polish round re-integrates and re-validates:
1. **Hard regression gate:** All L1 + L2/L3 tests, `driveStrict`, and baseline visual defect gate MUST pass; otherwise `restoreValidated()` rolls back cleanly, records `unlanded`, and stops retrying that target.
2. **Comparative craft check:** The next critique round receives **before/after screenshots** (Draft *N* vs Draft *N+1*) so the critic confirms whether each targeted defect genuinely improved (preventing lateral churn or silent visual regressions!).
3. **Progress-based stop rules** (matching `project.md` & `process-2`'s `stop` block):
   - Stop when `POLISH_VERDICT: converged` OR no finding meets `minValue`,
   - Stop on **diminishing returns** (e.g., `CRAFT_SCORE` delta $\le 0$ across 2 consecutive rounds),
   - Stop on **oscillation** (same defect fingerprint re-appears after rollback/tweak),
   - Stop cleanly on **budget reserve** (`reservePercent` in `process-2` — leaving budget for the final sharp verification pass!).
4. **Final Sharp Verification & Honest Weakness Report:**
   - Capture final high-res screenshots (`deviceScaleFactor: 2` or full viewport) + `measure.json`,
   - Append a structured **"Polish summary & remaining limitations"** section to `report.md` listing:
     - Round-by-round `CRAFT_SCORE` progression and landed improvements,
     - Any rolled-back or unlanded findings,
     - Every `STILL_WEAK` / unchecked item the final fresh critic noted (e.g., *"Zone 3 boss weak-point destruction animation was not visually captured in the 2s drive window"*).

---

## 5. Kit-Specific Craft Rubrics (Why 3D Geometry Gets Natural Shapes)

Because the harness stays generic, **domain craft knowledge lives in kit data** (`registry/kits/<kit>/craft-rubric.md` + concise bullet in `discovery.md` / `plan.md` when `--polish >= high`):

For **`web/3d@1`** (`registry/kits/web/3d@1/craft-rubric.md`), the rubric guides both `design-polish` (at high/max polish) and the fresh `llm-critique` reviewer to check:
1. **Organic & architectural silhouettes over raw primitives:** Natural terrain, canyon walls, arches, rocks, and asteroids should use **noise-displaced vertices, stepped/terraced strata, tapered extrusions, or clustered rock formations** (`BufferGeometry` vertex perturbation + `computeVertexNormals()`), NOT bare axis-aligned `BoxGeometry` pillars or smooth un-deformed spheres.
2. **Procedural surface detail & material contrast:** Use lightweight offscreen `<canvas>` procedural textures (`CanvasTexture` for rock strata/noise/panel lines/hull markings + roughness/bump variation) and distinct material roughness/metalness so hero assets read with crisp specular glints against matte terrain.
3. **Hero craft anatomy:** Vehicles/characters should combine layered sub-assemblies (tapered nose/fuselage, beveled wings with control surfaces/fins, recessed intakes/thrusters with inner glow cores, framed canopy) rather than 2–3 intersecting boxes.
4. **Natural spatial distribution:** Stars, dust, foliage, asteroids, and debris must use jittered 3D spherical/volume distributions (never regular grids or collinear diagonal lines).
5. **Atmosphere & lighting depth:** Combine directional key light with rim/fill separation, distance fog tinted to horizon/skybox, and visual foreground/midground/background layering.
6. **Temporal continuity:** Check burst frames for flicker, Z-fighting, sudden teleportation/pop-in, or frozen effects.

*(Other kits get their own concise rubrics: `web/app@1` covers typography, spacing hierarchy, interactive states, responsive breakpoints; `cpp/qt-app@1` covers native widget alignment, focus rings, DPI/resize scaling, contrast; `3d/mesh@1` covers silhouette, manifoldness, bevels, PBR shading.)*

---

## 6. Data, Process & Schema Changes (Minimal, Zero Legacy)

| Area | Change |
|---|---|
| **CLI & Spec** | Add `--polish none\|standard\|high\|max` to `do` / `project submit` (`WorkflowSpec::polish`, default derived cleanly if omitted). |
| **Process (`process-2`)** | Update `full-polish@2.json` `enhance` step to invoke `enhance --engine ${engine} --request ${request} --scope-level ${scope} --polish ${polish} --rounds 3 --min-value 2 --max-nodes-per-round 3` (falling back to stub-only backlog drain when `--engine` is empty or `--polish none`). |
| **Validator (`src/validator.cpp`)** | Persist `minor` visual findings into `artefact::review` (with `proposed: registered`, `value: 1` or `2`) instead of discarding them when `VISUAL_VERDICT: pass`. |
| **Enhancer (`src/enhance.cpp`)** | Add optional active `llm-critique` pass (fresh context, vision-enabled, kit `craft-rubric.md`, before/after frames, `CRAFT_SCORE`, `tweak\|rebuild`, `STILL_WEAK`), strict `--max-nodes-per-round` worst-first cap, and richer `enhancement-1` JSON fields (`craftScores`, `stillWeak`, `mode: tweak\|rebuild`). |
| **Daemon (`src/daemon_workflow.cpp`)** | Forward attached screenshot path(s) and `rebuild` permission metadata in enhancement guidance to reopened nodes (cleanly ignored by text-only models). |
| **Browser/3D Capture (`runner_node.cpp`, `measure.mjs`)** | Add `burst` step support in `project-checks.json` (contact sheet of 3 sequential frames) + scene geometry/distribution telemetry in `measure.json`. |
| **Kit Data** | Add `craft-rubric.md` to `registry/kits/web/3d@1/` (and `web/app@1/`, `cpp/qt-app@1/`), referenced only by critique/polish prompts so normal worker prompt token budgets stay untouched! |

---

## 7. Phased Implementation & Verification Plan

1. **Phase 1 — Decouple `--polish` + Stop Reopen Explosions + Persist Minor Visual Findings** *(zero-model tests first)*
   - Add `PolishLevel` / `--polish`, `--max-nodes-per-round 3` worst-first batching in `src/enhance.cpp`, persist minor visual findings from `src/validator.cpp` into registered findings, and add unit tests in `tests/test_enhance.cpp` / `tests/test_workflow_stages.cpp`.
2. **Phase 2 — Active Fresh-Context Craft Critique (`llm-critique`) & Kit Craft Rubrics** *(scripted/mock engine tests first)*
   - Add `registry/prompts/enhancer/critique-system.md` + `registry/kits/web/3d@1/craft-rubric.md` (and `web/app@1`, `cpp/qt-app@1`), wire `enhance` active critique + before/after comparison + `CRAFT_SCORE` / `STILL_WEAK` parsing + progress-based stopping + `report.md` weakness section.
   - Prove rollback, oscillation stop, diminishing-returns stop, and max-nodes cap with scripted mock agents (zero model calls).
3. **Phase 3 — Multi-Frame Burst Capture, Geometry/Distribution Telemetry & Visual Guidance Handoff**
   - Add `burst` contact-sheet capture to `runner_node.cpp` (`kDrive`), add mesh-complexity & particle-distribution stats to `measure.mjs`, and pass targeted screenshot evidence to reopened enhancement nodes.
4. **Phase 4 — Paired A/B Model Proving on Hydrogen (`--harness-diagnostics`)**
   - Run paired A/B on `docs/requests/lylat-wars-3d.txt` with `gemini-4-hydrogen-low`:
     - Control: existing `full-polish --scope ambitious` (`lylat-gemini-hydrogen-full-1`, \$3.10, 0 enhance rounds)
     - Treatment: `full-polish --scope ambitious --polish high` (and `--scope asked --polish high` to prove axis independence!)
   - Compare screenshots side-by-side (canyon strata, rock arches, asteroid displacement, starfield scatter, starfighter detail), `CRAFT_SCORE` trajectory, rollback rate, and USD/quota delta before promoting to Neon.

---

## 8. Key Decisions for Owner Input

1. **Axis naming & defaults:** Are `--scope asked|relevant|ambitious` + `--polish none|standard|high|max` the exact two levers you want exposed on the CLI (with `full-polish` defaulting `--polish` from `--scope` when omitted)?
2. **Max nodes reopened per polish round:** Should we cap worst-first reopening at **3 nodes/round** (preventing the 10-node cap blowup seen on `calc-haiku-full-10`) while allowing up to 3–4 rounds under progress-based stopping?
3. **Multi-stage showcase hook for 3D games:** Should `web/3d@1` encourage a lightweight deterministic preview/stage jump (e.g., URL query `?stage=2` or `?preview=canyon` / keyboard shortcut) so Chrome drive & the craft critic can inspect *every* stage (Asteroid Belt, Canyon + Arches, Boss Cruiser) instead of only the opening 2 seconds?
4. **Should we also save this design into `docs/sessions/polish-enhancement-cycle-design.md` and link it from [Sub0Squad#16](https://github.com/CraigHutchinson/Sub0Squad/issues/16) before implementing Phase 1?**
