# `arms.csv` columns

Generated from `COLUMN_DOCS` in [shootout_store.py](../../../../validation/antigravity_sandbox/shootout_store.py). Empty means unavailable, never zero.

| Column | Type | Meaning |
|---|---|---|
| `id` | str | Unique arm id. |
| `date` | date | Date the arm ran (YYYY-MM-DD); see notes when inferred. |
| `role` | enum:control|canvas | Control uses the host's built-in tools; canvas uses the Sub0Canvas MCP server. |
| `pair` | str | Id of the pair run (control and canvas of one session); empty when the control was measured separately. |
| `control_ref` | str | Id of the control arm this arm is compared with; empty for a control. |
| `paired` | bool | True when control_ref ran in the same session as this arm. |
| `scenario` | str | Scenario slug from scenarios/registry.json. |
| `layout` | str | Fixture layout: multi-file, single-file, spread or shared. |
| `params` | str | Scenario parameters, key=value separated by semicolons (helper-composition: scale, seed). |
| `fixture_sha256` | str | LF-normalised content hash of the materialised sandbox (fixture_identity.py); registry lists the known values. |
| `fixture_provenance` | enum:hashed|inferred | inferred: the fixture was unchanged since capture but its hash was not recorded then. |
| `fixture_eol` | enum:lf|crlf| | Line endings the workers were served; CRLF changes token counts. |
| `runner` | str | Host: antigravity-subagent, codex-cli, claude-code, local-8092. |
| `runner_version` | str | Host CLI or app version, if known. |
| `model` | str | Requested model id; provider-side identity is not attested. |
| `model_class` | str | cloud-flash-lite, cloud-haiku, cloud-codex-terra, local-27b-35b, local-9b-14b. |
| `effort` | str | Reasoning effort setting, if the host has one. |
| `canvas_version` | str | Sub0Canvas release the server belongs to; a development revision keys to the release it precedes. Empty for control. |
| `canvas_rev` | str | Sub0Canvas git revision, if known. |
| `canvas_dirty` | bool | The Sub0Canvas or harness checkout had uncommitted changes. |
| `profile` | str | Prompt profile name (control: neutral-control); defined in profiles.md. |
| `profile_class` | enum:neutral|tuned|prefold|iteration|control | Headline classes appear in overviews; iteration rounds only in history. |
| `server_options` | str | Server options that change the result, key=value separated by semicolons; defined in profiles.md. |
| `control_tools` | str | Control: the built-in tools it had. |
| `harness` | str | Runner script and revision or sha. |
| `workers` | int | Concurrent workers summed into the metrics. |
| `series` | str | Named iteration lineage this arm belongs to, if any. |
| `requests` | int | Model requests (Antigravity: turns; see runners/antigravity.md). |
| `tool_calls` | int | Tool calls made. |
| `tool_failures` | int | Tool calls that failed. |
| `mcp_calls` | int | Calls to the Canvas MCP server. |
| `input_total` | int | Input tokens including cached input (Antigravity: prompt tokens summed over turns). |
| `input_uncached` | int | Input tokens not served from cache. |
| `cache_read` | int | Cached input tokens read. |
| `cache_creation` | int | Tokens written to cache (Claude only). |
| `output` | int | Output tokens including reasoning. |
| `peak_request_input` | int | Largest input of any single request (Antigravity: peak context). |
| `turn1_input` | int | Mean input of each worker's first request: the fixed floor of system prompt, tool schemas and task. |
| `result_chars` | int | Characters of tool results returned to the workers (trace_analysis.py). |
| `wasted_calls` | int | Calls flagged by the generic waste rules: error, repeat, reread, postedit (trace_analysis.py). |
| `calls_by_tool` | str | Tool call counts, Tool:n separated by semicolons. |
| `cost_usd` | float | Provider-reported cost of the arm. |
| `wall_s` | float | Arm wall-clock seconds. |
| `tests_passed` | bool | The independent oracle passed. |
| `parity` | bool | Pair outputs matched (ledger manifest); empty when the scenario has no parity check. |
| `validity` | enum:valid|void | void: the arm is excluded from overviews; it stays in the table with its evidence. |
| `void_reason` | enum:launch_error|runtime_fault|timeout|quota_interrupt|harness_error| | Closed set; required when void. |
| `evidence` | str | What shows the run was void (exit code, log line); required when void. |
| `raw` | str | Path under logs/ of the retained artefacts, or empty. |
| `notes` | str | Anything a reader needs to interpret the row. |
