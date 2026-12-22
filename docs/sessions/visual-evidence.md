# Visual evidence: cheap checks that mean something, confirmed by a model that can see

Status *(2026-12-22, owner direction)*: the measurement library is built (`registry/kits/web/3d@1/files/tests/helpers/measure.mjs`, `tests/measure_analysis.mjs`) and runs in the validation drive; see "Built" below. Replaces "the canvas has more than two colours".

## Why

The colour count catches a black screen and nothing else. In the flight slice it passed a page whose required starfield was completely hidden by fog (39 to 135 colours), and a page whose scene filled
only the left 30%. The multimodal visual review did report the missing stars once, rated it `minor`, and nothing failed. So a cheap check without a meaning, and a seeing reviewer without an
obligation to judge against, both let the same defect through.

## Three layers, each with one job

1. **Programmatic checks (every gate, free).** A small library the browser helper exposes, so tests and journeys ask a question with a meaning:

   | Check | Question it answers | How |
   |---|---|---|
   | presence | is the named thing drawn? | hide one scene object or element, redraw, compare: no difference means it was not visible |
   | coverage | is the whole surface used? | share of pixels unlike the dominant colour, per cell of a grid; an untouched row or column is reported |
   | response | does input have the effect, and how much? | state or picture before and after, against an idle run of the same length, with a stated minimum and maximum |
   | motion | does it move, and where? | frame difference by region |
   | layout | is everything readable and reachable? | element boxes against the viewport, hit test at centres, after a resize |

2. **Visual review (validation, a few calls).** The multimodal engine is given the screenshots and the request's obligations one by one and answers each `seen | not seen | cannot tell` with the
   region. A thing the request names that is `not seen` is `major`; the model does not get to downgrade it.
3. **Calibration.** Where a programmatic check and the review disagree, the pair (screenshot, check, both verdicts) is kept. A cheap check that passes what the reviewer cannot see is wrong and is
   fixed or removed; a case that recurs becomes a fixture. The cheap layer earns trust from this record, not from being cheap.

## Libraries

Pixel comparison (`pixelmatch` with `pngjs`, or an SSIM package) would serve `presence` and `motion`. Product tests never import third-party packages, so a package is vendored into the kit's test
helpers or used by the harness's runner only. Adopting one means a download, which the owner approves by name; the first increment needs none (the helper already reads raw pixels).

## First increment

`presence` and `coverage` in the browser helper; the drive warns on an unused region instead of judging colour count; the visual review is asked per obligation. Acceptance: the run-4 product fails
for the missing starfield, the pre-fix run-4 page fails for the unused 70%, and the recorded good products pass.

## Built: measuring the running scene

The library observes a Three.js page through Three's own `__THREE_DEVTOOLS__` announcements, so a product needs no hooks. It gives: transforms per frame; speed, turn, settling and level of
anything that moves; which thing input controls (the one whose movement differs from an idle run); what each thing contributes to the picture (hide it and compare); how the surface is filled; how far
something reaches through a surface; how much of it is in view. `inspect` runs a default check that needs no project knowledge, `expect` checks declared bounds. On the flight-slice product it found
both invisible starfields and the wings 1.7 units through a wall, which unit tests, journeys and the visual review had passed.

Not yet: per-obligation expectations written by the test auditor; a measurement-driven replacement of the colour-count gate at node level; the DOM-only equivalent for pages without a scene; the
record of disagreements between measurements and the visual review.
