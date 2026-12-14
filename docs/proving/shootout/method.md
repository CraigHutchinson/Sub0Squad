# Method

## Unit and comparison

An **arm** is a group of concurrent workers run under one configuration (usually three, each assigned one function). Its metrics are the sums over the workers.
A **Control** arm uses the host's ordinary file tools; a **Canvas** arm has no built-in file tool, only the Sub0Canvas MCP server. A Canvas arm names the Control
it is compared with (`control_ref`) and whether that Control ran in the same session (`paired`). An overview delta is computed per Canvas arm against its own
Control and then summarised, so a Control that happened to be cheap or dear in one session moves only its own pair.

## Cells, versions and what an overview may show

A **cell** is one configuration: scenario fixture and layout, host, model, effort, prompt profile, server options and the Sub0Canvas revision. The version is the
Sub0Canvas release the server belongs to; a development revision keys to the release it precedes. An overview of version V lists the cells that have a valid Canvas
arm at V and the profile classes `neutral`, `tuned` and `prefold`; `iteration` rounds (a prompt or server experiment in a series) appear in [history](history/) only.
When an overview covers more than one revision it says so, and the revision is part of each cell. Controls carry no Canvas version; they match on fixture, host,
model and effort, and a Control run under another harness revision is a different row.

The prompt profiles (`neutral`, `targeted`, `targeted-text`, `compact`, `prefold`) and server options (`compact`, `workspace`, `isolated`, `returnFold`) are defined, with sample prompts, in [profiles.md](profiles.md).

## Metrics

Absent means unavailable, never zero. Definitions apply to the arm total.

| Metric | Meaning | Caveat |
|---|---|---|
| `requests` | Model requests. | Antigravity reports turns; see its runner page. |
| `input_total` | Input tokens including cached input, summed over requests. | The Antigravity tables' "prompt tokens (sum)". A longer context resent each request counts each time. |
| `input_uncached` | Input not served from cache. | Closer to billed work; cache rates differ by provider. |
| `output` | Output tokens including reasoning. | |
| `peak_request_input` | Largest input of one request. | Antigravity: peak context. Compare with the worker's context cap. |
| `cost_usd` | Provider-reported cost. | Claude Code only today; null elsewhere. |
| `tool_failures` | Tool calls that returned an error. | Counts a failed call followed by a successful retry once. |
| `tests_passed` | The independent oracle passed. | A cheaper arm that fails its oracle is not a win. |

Side channels not in the totals (Codex automatic-review tokens, a coordinator's pre-fold) are named in the row's notes.

## Validity

A run is `void` only for a closed set of reasons with evidence: `launch_error`, `runtime_fault`, `timeout`, `quota_interrupt`, `harness_error`. A model that fails the oracle
is a valid arm with `tests_passed` false. The overview shows valid over attempted arms so voiding is visible.

## Scenario provenance

A scenario has a meaningful slug ([registry](scenarios/registry.json)). Its fixture identity is the SHA-256 over the LF-normalised, materialised sandbox a worker is handed
(`fixture_identity.py`), so a result is traceable to exact bytes. The registry lists every known hash per layout with the reason it changed; CTest fails when a fixture changes
without a registered hash. Rows measured before hashes were recorded say `inferred`. `fixture_eol` records the line endings served, since CRLF changes token counts.

## Frontier axes

A token delta alone hides which axis moved. Each result is a point in this space, and a claim holds only at the point it was measured. Vary one axis at a time.

| Axis | Values seen | Why it moves the result |
|---|---|---|
| Foldable headroom (code a worker need not read) | `order-ledger` about 160 lines; `helper-composition` 4.5k to 63k tokens | A fold saves only what would otherwise be read. |
| Control strength | Antigravity Control re-sends a growing context for about 6 turns per worker; Haiku Control reads once, edits once (3 requests) | A weak Control inflates any saving; a tight one leaves tooling overhead to measure. |
| Tool surface | Canvas MCP schema 4 tools about 1.3k tokens (0.5.x), 5 tools about 2.1k tokens (0.6.x); host built-in tool schemas | Resent each request: a fixed cost, or a saving where Canvas replaces larger built-ins. |
| Prompt profile and server options | `neutral`, `compact`, `targeted`, `targeted-text`, `prefold`; `compact`, `isolated`, `returnFold`, workspace | Decide zoom round trips and result size; see [profiles.md](profiles.md). |
| Model tier and effort | gemini-3.5-flash-lite, Claude Haiku 5.5 low, gpt-6.1-terra low; local 27B and 9B queued | Weaker models explore more, in both arms. |
| Host | Antigravity subagents, Codex CLI, Claude Code, local runtime | System-prompt floor, caching, approval reviews and schema delivery differ. |
| Metric | input incl. cache, uncached, output, requests, peak, cost, wall time | They disagree: Haiku `targeted-text` is lower on input incl. cache, much lower uncached, lower cost. |
| Correctness and safety | oracle, parity, unrelated-byte preservation, tool failures | A cheaper run that breaks other bytes is not a win. |
| Concurrency | three workers, one module or several | Contention and claims show only when workers share a file. |
