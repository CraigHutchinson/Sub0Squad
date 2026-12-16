# `results.csv` columns

One row per element run, written by [`scripts/element_run.py`](../../../scripts/element_run.py) ([recipe](../qwen-element-tests.md)). The first columns, up to `notes`, keep the meaning
of the [shootout's `arms.csv`](../shootout/results/columns.md): `scenario` is `element-E<n>`, `runner` is `element_run.py`, `fixture_sha256` is the hash of the plan the run read or wrote,
`requests` counts the model calls kept in `model-calls.ndjson`, `tool_calls` the daemon's jobs, `tool_failures` the failed gates, `input_total` and `output` the tokens, `cost_usd` the bridge's
report where it answered and the list price of the ledger's tokens otherwise, `tests_passed` the element's oracle, and `validity` and `void_reason` the closed set of the
[method](../shootout/method.md#validity) (`void` here means the harness stopped the run for a cap or for lack of progress). Empty means unavailable, never zero.
`model_class` is `cloud-qwen4-35b` for the hosted endpoint and `mock` for a dry run.

| New column | Type | Meaning |
|---|---|---|
| `element` | enum:E1..E7 | The element ([recipe](../qwen-element-tests.md#elements)). |
| `mode` | enum:hosted\|dry-run\|blocked | `dry-run` is the mock engine; `blocked` is an element nothing can run yet. |
| `comparable` | enum:comparable\|not_comparable | `not_comparable` when provenance is incomplete, the binary is not this commit's, the tree is dirty or the run is a dry run; the reasons are in `record.json`. |
| `squad_commit` | str | Commit of the Sub0Squad checkout. |
| `squad_dirty` | bool | The binary or the tree had uncommitted changes. |
| `process_hash`, `kits_hash`, `prompt_census_sha256` | str | The pinned identity the run was started under (`identity.json`). |
| `request_sha256` | str | Hash of the text the model was asked. |
| `jobs` | int | Daemon jobs of the run. |
| `gate_pass`, `gate_fail`, `gate_skip` | int | Gate verdicts by outcome. |
| `tests_run`, `tests_failed`, `tests_skipped` | int | Tests summed over the verdicts' observations. |
| `retries` | int | Attempts after the first, summed over items. |
| `moves` | int | Decisions that are neither accept nor hand-up. |
| `budget_allowed_tokens`, `budget_spent_tokens` | int | The envelope given and the tokens the ledger shows. |
| `stop_reason` | str | Why the run ended: it ended, it showed the element, or the harness stopped it and which cap. |
| `authorised_by`, `session_scoped` | str, bool | Who approved the hosted run in the session, and that the permission is session-scoped. |

`2026-12-16-E1-1` is `void`: the harness stopped it over its token cap after the plan had been written. What it showed is under Findings in [the recipe](../qwen-element-tests.md#findings).

