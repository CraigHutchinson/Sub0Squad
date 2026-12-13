# Sub0Squad Documentation Index

Organized into focused folders for small (16k-context) workers: every document is self-contained and compact (~1–13 KB; single-session briefs `< 6 KB`). **Read only the folder/doc your task needs.** Reference docs (such as `cli-reference.md`) use unique headings and 1-line summaries so Sub0Canvas folding exposes a compact API card with on-demand `READ ... SYMBOL` zoom-in.

Done work lives in `git log`; retired docs live in [archive.md](archive.md).

## `core/` — Orientation, Rules & State

| Document | Holds |
|---|---|
| [core/project.md](core/project.md) | Goals, scope, squad method, codified-platform & folded-API principles |
| [core/resume.md](core/resume.md) | Current state, top priorities, standing browser-OS request, proving ladder, engine |
| [core/status.md](core/status.md) | Proven tests, **all open owner decisions**, **complete standing rules**, host safety |
| [core/backlog.md](core/backlog.md) | Active open work (Now / Next / Experiments / Later / Sibling repos) |
| [core/decisions.md](core/decisions.md) | Active technical ADRs, `std::format` rule (#25), rename checklist |

## `tooling/` — Focused CLI & Agent Tooling (API Card + Foldable Reference)

| Document | Holds |
|---|---|
| [tooling/cli-card.md](tooling/cli-card.md) | **Compact CLI API card** (~600 tokens) for a CLI agent worker |
| [tooling/cli-reference.md](tooling/cli-reference.md) | **Foldable CLI reference**: every `sub0squad` command, flag, env var, exit code, engine spec |
| [tooling/tool-surface.md](tooling/tool-surface.md) | 5-op tool surface design + operator runbook for `validation/tiers/` exercises |
| [tooling/prompts.md](tooling/prompts.md) | 8-term glossary, cache-first prompt ordering, stances, `CONCERN` channel |

## `architecture/` — Codebase Structure & Subsystems

| Document | Holds |
|---|---|
| [architecture/components.md](architecture/components.md) | Layer stack (`Sub0Platform` + L0–L6), downward-only checks, new-unit checklist |
| [architecture/process-design.md](architecture/process-design.md) | As-built workflows: stages, predicates, mends, gate exit codes, clarify, wizard |
| [architecture/canvas.md](architecture/canvas.md) | Sub0Canvas integration, `session`/`canvas`/`fork` executors, `READ`, issues layer |
| [architecture/portal-work-overview.md](architecture/portal-work-overview.md) | Cross-project work-overview registry, state invariants, slices 3–4 |
| [architecture/multi-engine-backbone.md](architecture/multi-engine-backbone.md) | Unified multi-engine & ladder backbone: P1–P5 feasibility gates, two-axis failover, `engine-adapter-1`, M0–M6 milestones |

## `dev/` — Build, Engine & Operations

| Document | Holds |
|---|---|
| [dev/dev-setup.md](dev/dev-setup.md) | Toolchains, CPM (`CPM_Sub0Canvas_SOURCE`), Basalt engine, test tiers, CI, T0/T1 session |

## `proving/` — Verification, Metrics & Self-Mending

| Document | Holds |
|---|---|
| [proving/experiments.md](proving/experiments.md) | Experimental method, clean-slate invariant, Issue #7 case, campaign tools, queue E1–E10 |
| [proving/mcp-shootout.md](proving/mcp-shootout.md) | **Sub0Canvas MCP & multi-agent shootout**: baseline vs. current tables, Mermaid charts, compatibility matrix |
| [proving/codex-terra-low-proof.md](proving/codex-terra-low-proof.md) | Codex Terra Low ledger results, MCP failure accounting, and reproduction commands |
| [proving/mcp-shootout-history.md](proving/mcp-shootout-history.md) | Shootout history (`R0`–`R5`, `M1`–`M6` progression tables & plots) and `F01`–`F18` failure analysis |
| [proving/block-proving-grounds.md](proving/block-proving-grounds.md) | Blocks 0–12, T0–T5 tiers, T0 DAG layers, `t0_sandbox.py` runbook, release gate |
| [proving/scenarios.md](proving/scenarios.md) | `sub0squad scenario` 6×3 fixture matrix & Wilson bar |
| [proving/metrics.md](proving/metrics.md) | Engine tick model, 5-level KPIs, Craft Score, fork rule, unbuilt instrumentation |
| [proving/interventions.md](proving/interventions.md) | Self-mending rule, built mends/diagnostics, open/unverified rows (next row: `107`) |

## `sessions/` & `requests/` — Active Briefs & Reference

| Document | Holds |
|---|---|
| [sessions/README.md](sessions/README.md) | Index of 15 active follow-up session briefs |
| [requests/README.md](requests/README.md) | Prompt index, starter specs (`calculator-*.txt`, [browser-os.txt](requests/browser-os.txt)), and `plans/*.plan.json` |
| [archive.md](archive.md) | Retired documents and historical sections, by git permalink |
