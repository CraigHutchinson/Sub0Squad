# Sub0Canvas shootout

Does an agent that works through Sub0Canvas (folded views and section edits over MCP) beat the same agent with its host's ordinary file tools, and under
which conditions? This directory holds the question's method, the results as one table, and the views generated from it. Start with the overview below;
everything else is for checking it or extending it.

**Rules that keep it honest.** An overview covers one Sub0Canvas version, so no row mixes a server change with a model or host change. Each row is one
configuration (fixture, host, model, effort, prompt profile, server options and server revision), compared with its own Control. A cell reports the
median over every valid run of that configuration with the range and how often Canvas won, never a single latest run. A void run stays in the table with
its evidence and is counted as attempted. Nothing is carried over from another version: a cell not run at this version says so.

<!-- shootout:overview:start -->
## Latest: Sub0Canvas 0.6.4
One Sub0Canvas version, so every row compares like with like. Revisions covered: `6544b7c`. Runs dated 2026-12-14 to 2026-12-14. Each row is a cell: one scenario fixture, host, model, effort, prompt profile and server options. Deltas are Canvas against its own Control, per arm, then the median (range when n > 1). `n` is valid arms / attempted arms. Iteration rounds and other versions are in the history of [cart-pricing-js](history/cart-pricing-js.md), [helper-composition](history/helper-composition.md), [order-ledger](history/order-ledger.md), [report-pipeline](history/report-pipeline.md), [text-toolkit](history/text-toolkit.md) and the [trend](trend.md).

## cart-pricing-js

Three workers each implement one function of a shopping-cart pricing module (discounts, tax, receipt formatting) in its own JavaScript file from a design document whose headings carry the call signatures. Node, no dependencies.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | multi-file | `neutral` `compact=default` @6544b7c | 3/3 | 49,313 | 63,069 | +27.9% (+27..+46) | +3.9% (+1..+20) | +11.1% (+11..+22) | +9.7% (+9..+28) | +11.6% (+9..+35) | 0/3 | 0 | 2/3 |
| claude-code / claude-haiku-5-5 low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 49,221 | 62,860 | +27.7% (+27..+29) | -12.3% (-19..+4) | +11.1% (+11..+11) | +11.9% (+6..+18) | +9.7% (-0..+15) | 0/3 | 0 | 1/3 |
| codex-cli / gpt-6-luna low | multi-file | `neutral` `compact=default` @6544b7c | 1/1 | 143,884 | 167,011 | +16.1% | +76.7% | +9.1% | +11.9% | n/a | 0/1 | 0 | 0/1 |
| codex-cli / gpt-6-luna low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 145,875 | 119,315 | -18.2% | -4.3% | -18.2% | -10.1% | n/a | 1/1 | 0 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `neutral` `compact=default` @6544b7c | 1/2 * | 4,112 | 11,383 | +176.8% | +83.5% | +100.0% | +51.0% | n/a | 0/1 | 0 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 5,110 | 5,414 | +5.9% | -16.5% | +0.0% | +11.6% | n/a | 0/1 | 1 | 0/1 |

## helper-composition

A generated library of 4 x scale modules of arithmetic helpers; three workers each compose four helpers that live in other modules. Size is one parameter.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | shared scale=4;seed=1 | `neutral` `compact=default` @6544b7c | 3/3 | 87,013 | 79,826 | -8.3% (-43..+0) | -49.0% (-57..-30) | +33.3% (-8..+33) | -31.7% (-46..-10) | -21.4% (-38..-2) | 2/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | shared scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 86,945 | 77,791 | -10.5% (-22..-8) | -57.6% (-62..-57) | +33.3% (+20..+33) | -37.5% (-39..-34) | -34.6% (-36..-24) | 3/3 | 0 | 2/3 |
| codex-cli / gpt-6-luna low | shared scale=4;seed=1 | `neutral` `compact=default` @6544b7c | 1/1 | 209,741 | 169,126 | -19.4% | -5.7% | -14.3% | -12.2% | n/a | 1/1 | 0 | 0/1 |
| codex-cli / gpt-6-luna low | shared scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 228,705 | 133,955 | -41.4% | -53.4% | -33.3% | -26.4% | n/a | 1/1 | 0 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | shared scale=4;seed=1 | `neutral` `compact=default` @6544b7c | 1/3 * | 27,001 | 34,557 | +28.0% | -47.6% | +150.0% | -50.9% | n/a | 0/1 | 6 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | shared scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 18,633 | 19,003 | +2.0% | -16.1% | +71.4% | -23.5% | n/a | 0/1 | 2 | 1/1 |
| claude-code / claude-haiku-5-5 low | spread scale=16;seed=1 | `neutral` `compact=default` @6544b7c | 3/3 | 127,314 | 79,035 | -38.4% (-46..-38) | -75.5% (-76..-75) | +33.3% (+20..+33) | -57.7% (-60..-57) | -55.3% (-56..-53) | 3/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | spread scale=16;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 146,052 | 110,966 | -24.0% (-50..+3) | -53.7% (-80..-48) | +20.0% (+11..+70) | -5.2% (-60..-3) | -36.8% (-64..-24) | 2/3 | 0 | 1/3 |
| codex-cli / gpt-6-luna low | spread scale=16;seed=1 | `neutral` `compact=default` @6544b7c | 1/1 | 280,102 | 167,880 | -40.1% | -35.9% | -20.0% | -41.4% | n/a | 1/1 | 0 | 0/1 |
| codex-cli / gpt-6-luna low | spread scale=16;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 254,501 | 120,252 | -52.7% | -62.4% | -35.7% | -38.0% | n/a | 1/1 | 0 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | spread scale=16;seed=1 | `neutral` `compact=default` @6544b7c | 1/2 * | 76,396 | 63,766 | -16.5% | -18.8% | +8.3% | +39.1% | n/a | 1/1 | 1 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | spread scale=16;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/2 * | 72,413 | 16,132 | -77.7% | -66.5% | +7.7% | -81.6% | n/a | 1/1 | 2 | 1/1 |
| claude-code / claude-haiku-5-5 low | spread scale=1;seed=1 | `neutral` `compact=default` @6544b7c | 3/3 | 75,730 | 82,694 | +9.2% (+7..+17) | -22.9% (-40..-17) | +33.3% (+33..+44) | -10.9% (-16..-4) | +3.1% (-1..+3) | 0/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | spread scale=1;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 75,890 | 79,771 | +5.1% (+2..+8) | -43.0% (-50..-27) | +33.3% (+33..+33) | -20.6% (-24..-9) | -10.3% (-22..-0) | 0/3 | 0 | 0/3 |
| codex-cli / gpt-6-luna low | spread scale=1;seed=1 | `neutral` `compact=default` @6544b7c | 1/1 | 211,175 | 166,976 | -20.9% | -35.3% | -14.3% | -16.4% | n/a | 1/1 | 0 | 0/1 |
| codex-cli / gpt-6-luna low | spread scale=1;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 192,876 | 119,868 | -37.9% | -33.9% | -30.8% | -20.3% | n/a | 1/1 | 0 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | spread scale=1;seed=1 | `neutral` `compact=default` @6544b7c | 1/1 | 22,631 | 24,146 | +6.7% | -17.7% | +22.2% | -32.8% | n/a | 0/1 | 1 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | spread scale=1;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 28,514 | 9,775 | -65.7% | -38.7% | +0.0% | -74.8% | n/a | 1/1 | 2 | 0/1 |
| claude-code / claude-haiku-5-5 low | spread scale=4;seed=1 | `neutral` `compact=default` @6544b7c | 3/3 | 85,781 | 88,442 | +3.1% (+1..+42) | -42.5% (-48..+23) | +44.4% (+44..+56) | -22.8% (-33..+51) | -10.6% (-16..+48) | 0/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | spread scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 85,913 | 72,348 | -16.2% (-35..+31) | -60.1% (-69..-24) | +22.2% (+0..+67) | -31.0% (-40..+5) | -31.3% (-48..+13) | 2/3 | 0 | 1/3 |
| codex-cli / gpt-6-luna low | spread scale=4;seed=1 | `neutral` `compact=default` @6544b7c | 1/1 | 185,645 | 167,520 | -9.8% | -6.1% | -7.7% | -4.9% | n/a | 1/1 | 0 | 0/1 |
| codex-cli / gpt-6-luna low | spread scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 214,365 | 119,879 | -44.1% | -43.8% | -35.7% | -23.0% | n/a | 1/1 | 0 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | spread scale=4;seed=1 | `neutral` `compact=default` @6544b7c | 1/2 * | 26,522 | 45,001 | +69.7% | +20.1% | +122.2% | +30.6% | n/a | 0/1 | 3 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | spread scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/2 | 29,934 | 10,543 | -64.8% | -78.0% | +11.1% | -76.4% | n/a | 1/1 | 1 | 1/1 |

## order-ledger

Three workers each implement one function (validate, price, manifest) of an order ledger from an 8.3 KB spec; about 160 lines. Multi-file and single-file layouts.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | multi-file | `neutral` `compact=default` @6544b7c | 3/3 | 76,139 | 69,837 | -8.3% (-16..+5) | -45.9% (-46..-1) | +11.1% (+0..+22) | -26.9% (-28..-23) | -25.7% (-27..+9) | 2/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 72,097 | 61,176 | -15.1% (-20..-15) | -53.7% (-54..-52) | +0.0% (+0..+0) | -22.4% (-31..-22) | -32.6% (-35..-32) | 3/3 | 0 | 3/3 |
| codex-cli / gpt-6-luna low | multi-file | `neutral` `compact=default` @6544b7c | 1/1 | 209,129 | 173,992 | -16.8% | -13.0% | -14.3% | -13.0% | n/a | 1/1 | 0 | 1/1 |
| codex-cli / gpt-6-luna low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 202,646 | 123,210 | -39.2% | -17.0% | -35.7% | -10.7% | n/a | 1/1 | 0 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `neutral` `compact=default` @6544b7c | 1/2 * | 17,825 | 27,422 | +53.8% | +13.6% | +71.4% | +15.9% | n/a | 0/1 | 1 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 17,972 | 10,120 | -43.7% | -22.5% | -11.1% | -55.3% | n/a | 1/1 | 2 | 1/1 |

## report-pipeline

Three workers each implement one stage (normalise, statistics, render) of a small report pipeline; about 43 lines. Multi-file and single-file layouts.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | multi-file | `neutral` `compact=default` @6544b7c | 3/3 | 50,752 | 56,648 | +11.6% (+11..+12) | -2.1% (-3..-1) | +0.0% (+0..+0) | +13.4% (+13..+15) | +15.9% (+14..+16) | 0/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 50,833 | 56,471 | +11.0% (+11..+11) | -23.7% (-25..-6) | +0.0% (+0..+0) | +10.3% (+10..+11) | -3.8% (-4..+4) | 0/3 | 0 | 3/3 |
| codex-cli / gpt-6-luna low | multi-file | `neutral` `compact=default` @6544b7c | 1/1 | 147,162 | 199,571 | +35.6% | +75.8% | +27.3% | +4.0% | n/a | 0/1 | 0 | 1/1 |
| codex-cli / gpt-6-luna low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 159,009 | 134,073 | -15.7% | -13.7% | -16.7% | +1.3% | n/a | 1/1 | 0 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `neutral` `compact=default` @6544b7c | 1/1 | 7,463 | 9,128 | +22.3% | +31.8% | +12.5% | +18.3% | n/a | 0/1 | 0 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 * | 5,815 | 4,507 | -22.5% | +28.2% | -14.3% | -17.2% | n/a | 1/1 | 0 | 1/1 |

## text-toolkit

Four workers each implement one small text utility (whitespace, wrapping, title case, slugs) in its own module from a prose design document whose headings do not carry the function names. Python.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | multi-file | `neutral` `compact=default` @6544b7c | 3/3 | 72,685 | 122,091 | +77.9% (+46..+84) | +34.6% (+29..+36) | +46.2% (+23..+50) | +24.0% (+20..+27) | +52.0% (+40..+55) | 0/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 3/3 | 66,161 | 122,128 | +85.3% (+84..+108) | +23.6% (+15..+47) | +50.0% (+50..+67) | +31.7% (+29..+39) | +59.2% (+47..+77) | 0/3 | 1 | 3/3 |
| codex-cli / gpt-6-luna low | multi-file | `neutral` `compact=default` @6544b7c | 1/1 | 197,894 | 381,278 | +92.7% | +160.3% | +73.3% | +21.1% | n/a | 0/1 | 3 | 1/1 |
| codex-cli / gpt-6-luna low | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/1 | 211,091 | 492,721 | +133.4% | +41.9% | +125.0% | +9.2% | n/a | 0/1 | 25 | 0/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `neutral` `compact=default` @6544b7c | 1/2 * | 9,212 | 22,573 | +145.0% | +56.7% | +81.8% | +71.6% | n/a | 0/1 | 4 | 1/1 |
| qwencloud-api / qwen4-35b-a3b thinking-off | multi-file | `targeted-text` `compact=text;workspace=server` @6544b7c | 1/3 * | 9,125 | 35,571 | +289.8% | +200.2% | +163.6% | +102.9% | n/a | 0/1 | 4 | 1/1 |

`*` the Control was measured in a different session than the Canvas arm (`paired` is false in the table).

## Seen at other versions, not run at this one

- order-ledger on antigravity-subagent / gemini-3.5-flash-lite, profile `multi-action-v6-isolated-062` (at 0.6.2)
- order-ledger on antigravity-subagent / gemini-3.5-flash-lite, profile `neutral-canvas` (at 0.5.0)
- order-ledger on antigravity-subagent / gemini-3.5-flash-lite, profile `prefold-v7-modular` (at 0.6.3)
- order-ledger on claude-code / claude-haiku-5-5, profile `neutral` (at 0.6.3)
- order-ledger on claude-code / claude-haiku-5-5, profile `targeted-text` (at 0.6.3)
- order-ledger on codex-cli / gpt-6.1-terra, profile `neutral` (at 0.6.3)
- order-ledger on codex-cli / gpt-6.1-terra, profile `targeted` (at 0.6.3)
- order-ledger on codex-cli / gpt-6.1-terra, profile `targeted-text` (at 0.6.3)
- report-pipeline on antigravity-subagent / gemini-3.5-flash-lite, profile `R0-initial` (at 0.5.0)

**Archived overviews:** [0.6.4](overview/0.6.4.md), [0.6.3](overview/0.6.3.md), [0.6.2](overview/0.6.2.md), [0.5.0](overview/0.5.0.md). Across versions: [trend](trend.md).
<!-- shootout:overview:end -->

## Where things are

| Path | What it holds |
|---|---|
| [overview/](overview/) | One generated overview per Sub0Canvas version; the section above is the newest. |
| [trend.md](trend.md) | Per cell, the headline change at each version, for version-over-version movement. |
| [results/arms.csv](results/arms.csv) | **The data.** One row per arm; columns in [results/columns.md](results/columns.md). Everything generated reads only this. |
| [history/](history/) | Every arm of each scenario in date order, with iteration rounds and void runs: development detail. |
| [failures.md](failures.md) | The tool and protocol failure catalogue and the failure layers. |
| [method.md](method.md) | Metric definitions, validity, pairing, versioning and the frontier axes. |
| [profiles.md](profiles.md) | What each prompt profile and server option means, with sample prompts. |
| [scenarios/](scenarios/) | One page per scenario: task, oracle, size, provenance. The registry holds the fixture hashes. |
| [runners/](runners/) | One page per host: how it is run, how usage is measured, its caveats. |
| [logs/](logs/) | Compact retained artefacts of runs, linked from the `raw` column. |

## Adding a run

1. Run the scenario with a runner and keep its output directory outside the repository.
2. `python3 validation/antigravity_sandbox/shootout_store.py add --from claude-code <run-dir>` appends the pair's rows and copies the compact logs into
   `logs/`. Antigravity transcripts go through `shootout.py ingest --record`. Other hosts append rows by hand until their adapter exists (see the runner page);
   the row must validate.
3. `python3 validation/antigravity_sandbox/shootout_store.py render` regenerates the overviews, trend, history and failures; commit the CSV, the logs and the
   generated pages together. CTest `test_shootout_store` fails if a generated page is stale or a row breaks a rule.
4. A run that could not measure what it set out to (a launch fault, a timeout, a quota stop) is recorded as `void` with a `void_reason` from the closed set and
   the evidence, never deleted and never quietly excluded.

A fixture change needs a new registered hash in [scenarios/registry.json](scenarios/registry.json) with the reason; results keep pointing at the version they ran on.
