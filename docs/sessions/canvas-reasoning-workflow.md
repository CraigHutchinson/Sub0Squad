# Follow-up Session: Canvas Reasoning Workflow and Scratch Checks

Status: open (historical Nov 2026 Windows T0 replay logs archived at `9902b38` in [../archive.md](../archive.md)). Linked GitHub issues: `#2`, `#3`, `#4`, `#6`.

## Goal

Improve single-worker reasoning and repair convergence on T0 (especially unary-minus vs power precedence, `#6`) through compact repair context, workflow extension seams, and asynchronous scratch checks.

## Open Experiments & Designs

1. **Compact repair context:** reuse bounded plan + verdict state across repair turns without replaying full failed transcripts.
2. **Staged unary-minus proving grounds (`#6`):** 5-step staged fixtures isolating source-view, diagnostic, and replan limitations before full-case runs.
3. **Prompt-restatement diagnostic (`#4`):** detect when a model restates prompt instructions during reasoning as a signal for paired wording/placement A/B.
4. **Manager-led second isolated attempt (`#2`):** when a production job cycles without progress, fork a fresh isolated attempt from the original verified Canvas viewpoint instead of continuing the polluted turn loop.
5. **Workflow extension seams (`#3`):** run-scoped providers, named prompt insertion points, and traceable capability toggles.
6. *(Overtaken: the node loop's stop rules, [decision 17](../core/decisions.md), and the canvas executor's widening after revisions without fewer failing tests.)*
7. **Asynchronous scratch checks:** run build/test checks in an isolated candidate directory asynchronously, poll status, and promote only passing candidates into the main canvas revision.

## Done Means

Each experiment lands behind an opt-in switch with a model-free unit fixture first, then paired A/B evidence on the local engine (non-overlapping 95% Wilson intervals, [../proving/experiments.md](../proving/experiments.md)).
