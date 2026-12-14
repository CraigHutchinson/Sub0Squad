# Sub0Canvas shootout

Does an agent that works through Sub0Canvas (folded views and section edits over MCP) beat the same agent with its host's ordinary file tools, and under
which conditions? This directory holds the question's method, the results as one table, and the views generated from it. Start with the overview below;
everything else is for checking it or extending it.

**Rules that keep it honest.** An overview covers one Sub0Canvas version, so no row mixes a server change with a model or host change. Each row is one
configuration (fixture, host, model, effort, prompt profile, server options and server revision), compared with its own Control. A cell reports the
median over every valid run of that configuration with the range and how often Canvas won, never a single latest run. A void run stays in the table with
its evidence and is counted as attempted. Nothing is carried over from another version: a cell not run at this version says so.

<!-- shootout:overview:start -->
## Latest: Sub0Canvas 0.6.3
One Sub0Canvas version, so every row compares like with like. Revisions covered: `4ecbc28`, `5507ce0`, `6080bde`, `a65ed8c`, `b022650` (**more than one revision**: read rows with their revision in `results/arms.csv`). Runs dated 2026-12-12 to 2026-12-14. Each row is a cell: one scenario fixture, host, model, effort, prompt profile and server options. Deltas are Canvas against its own Control, per arm, then the median (range when n > 1). `n` is valid arms / attempted arms. Iteration rounds and other versions are in the history of [helper-composition](history/helper-composition.md), [order-ledger](history/order-ledger.md), [report-pipeline](history/report-pipeline.md) and the [trend](trend.md).

## helper-composition

A generated library of 4 x scale modules of arithmetic helpers; three workers each compose four helpers that live in other modules. Size is one parameter.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | shared scale=4;seed=1 | `neutral` `compact=0` @6080bde | 3/3 | 86,861 | 118,606 | +36.2% (+16..+46) | -6.2% (-21..-5) | +33.3% (+22..+44) | +9.8% (-3..+17) | +16.4% (-2..+19) | 0/3 | 0 | 0/3 |
| claude-code / claude-haiku-5-5 low | shared scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6080bde | 3/3 | 99,471 | 107,973 | +7.8% (-11..+18) | -52.9% (-53..-45) | +30.0% (+8..+40) | -19.4% (-20..-17) | -20.7% (-26..-10) | 1/3 | 1 | 0/3 |
| claude-code / claude-haiku-5-5 low | spread scale=16;seed=1 | `neutral` `compact=0` @6080bde | 3/3 | 127,167 | 132,358 | +4.0% (-5..+26) | -56.3% (-58..-51) | +55.6% (+44..+78) | -30.2% (-36..-23) | -31.6% (-35..-19) | 1/3 | 1 | 3/3 |
| claude-code / claude-haiku-5-5 low | spread scale=16;seed=1 | `targeted-text` `compact=text;workspace=server` @6080bde | 3/3 | 127,390 | 168,496 | +15.1% (+9..+39) | -63.0% (-70..-59) | +90.0% (+78..+111) | -41.7% (-44..-35) | -25.4% (-37..-14) | 0/3 | 0 | 2/3 |
| claude-code / claude-haiku-5-5 low | spread scale=1;seed=1 | `neutral` `compact=0` @6080bde | 3/3 | 75,982 | 148,146 | +95.2% (+60..+113) | +17.6% (+9..+53) | +66.7% (+44..+78) | +31.1% (+25..+34) | +39.4% (+34..+73) | 0/3 | 2 | 2/3 |
| claude-code / claude-haiku-5-5 low | spread scale=1;seed=1 | `targeted-text` `compact=text;workspace=server` @6080bde | 3/3 | 75,962 | 223,006 | +193.0% (+126..+234) | +10.3% (+9..+21) | +166.7% (+111..+189) | +24.4% (+21..+47) | +89.1% (+64..+115) | 0/3 | 0 | 2/3 |
| claude-code / claude-haiku-5-5 low | spread scale=4;seed=1 | `neutral` `compact=0` @6080bde | 3/3 | 85,833 | 136,019 | +58.6% (+44..+68) | -0.5% (-7..+3) | +55.6% (+44..+67) | +8.6% (+8..+13) | +31.4% (+17..+32) | 0/3 | 0 | 3/3 |
| claude-code / claude-haiku-5-5 low | spread scale=4;seed=1 | `targeted-text` `compact=text;workspace=server` @6080bde | 3/3 | 85,972 | 146,980 | +71.2% (+63..+88) | -34.0% (-37..-18) | +88.9% (+78..+100) | -1.4% (-12..-1) | +15.2% (+12..+35) | 0/3 | 0 | 2/3 |

## order-ledger

Three workers each implement one function (validate, price, manifest) of an order ledger from an 8.3 KB spec; about 160 lines. Multi-file and single-file layouts.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | multi-file | `neutral` `compact=0` @6080bde | 5/5 | 80,276 | 100,667 | +30.2% (+25..+39) | -25.3% (-30..-7) | +22.2% (+22..+22) | -1.3% (-5..+9) | -4.0% (-8..+11) | 0/5 | 0 | 5/5 |
| claude-code / claude-haiku-5-5 low | multi-file | `targeted-text` `compact=text;workspace=server` @6080bde | 5/5 | 72,213 | 84,164 | +10.5% (+4..+25) | -46.2% (-53..-40) | +11.1% (+0..+22) | -8.0% (-18..+0) | -17.6% (-27..-12) | 0/5 | 0 | 5/5 |
| antigravity-subagent / gemini-3.5-flash-lite | single-file | `prefold-v7-modular` `isolated=true;returnFold=false;compact=text;workspace=server;prefold=coordinator` @a65ed8c | 1/1 * | 195,730 | 63,194 | -67.7% | -45.6% | -44.4% | -49.4% | n/a | 1/1 | 1 | 1/1 |
| claude-code / claude-haiku-5-5 low | single-file | `neutral` `compact=0` @5507ce0 | 5/6 | 86,736 | 132,709 | +49.0% (+41..+53) | -5.6% (-12..+8) | +30.0% (+22..+33) | +27.5% (+23..+41) | +13.2% (+8..+21) | 0/5 | 0 | 5/5 |
| claude-code / claude-haiku-5-5 low | single-file | `targeted-text` `compact=text;workspace=server` @5507ce0 | 5/5 | 86,878 | 74,711 | -14.0% (-26..-14) | -63.3% (-65..-58) | +0.0% (-10..+0) | -24.2% (-31..-24) | -39.9% (-47..-39) | 5/5 | 0 | 5/5 |
| codex-cli / gpt-6.1-terra low | single-file | `neutral` `compact=0` @4ecbc28 | 1/1 | 143,792 | 296,442 | +106.2% | +132.0% | +66.7% | +67.5% | n/a | 0/1 | 0 | 1/1 |
| codex-cli / gpt-6.1-terra low | single-file | `neutral` `compact=0` @b022650 | 1/1 | 143,802 | 285,567 | +98.6% | +103.6% | +66.7% | +70.1% | n/a | 0/1 | 0 | 1/1 |
| codex-cli / gpt-6.1-terra low | single-file | `neutral` `compact=1` @b022650 | 1/1 | 141,696 | 258,123 | +82.2% | +75.3% | +66.7% | +29.6% | n/a | 0/1 | 0 | 1/1 |
| codex-cli / gpt-6.1-terra low | single-file | `targeted` `compact=1` @a65ed8c | 1/1 | 141,709 | 143,754 | +1.4% | +2.8% | +11.1% | -12.8% | n/a | 0/1 | 1 | 1/1 |
| codex-cli / gpt-6.1-terra low | single-file | `targeted` `compact=1` @b022650 | 1/1 | 143,719 | 129,261 | -10.1% | -35.9% | +0.0% | -13.7% | n/a | 1/1 | 0 | 1/1 |
| codex-cli / gpt-6.1-terra low | single-file | `targeted-text` `compact=text;workspace=server` @a65ed8c | 1/1 | 141,709 | 127,447 | -10.1% | -26.8% | +0.0% | -15.7% | n/a | 1/1 | 0 | 1/1 |

## report-pipeline

Three workers each implement one stage (normalise, statistics, render) of a small report pipeline; about 43 lines. Multi-file and single-file layouts.

| Host / model | Layout | Profile | n | Control input | Canvas input | vs Control: input | uncached | requests | peak request | cost | Canvas wins | Tool fails | Oracle |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| claude-code / claude-haiku-5-5 low | multi-file | `neutral` `compact=0` @6080bde | 5/5 | 50,867 | 103,016 | +103.0% (+64..+122) | +64.2% (+42..+77) | +33.3% (+10..+44) | +62.4% (+52..+65) | +74.9% (+53..+91) | 0/5 | 0 | 5/5 |
| claude-code / claude-haiku-5-5 low | multi-file | `targeted-text` `compact=text;workspace=server` @6080bde | 5/5 | 50,842 | 110,160 | +116.0% (+114..+118) | +37.3% (+30..+40) | +44.4% (+44..+50) | +57.7% (+39..+60) | +64.8% (+61..+77) | 0/5 | 2 | 5/5 |

`*` the Control was measured in a different session than the Canvas arm (`paired` is false in the table).

## Seen at other versions, not run at this one

- order-ledger on antigravity-subagent / gemini-3.5-flash-lite, profile `multi-action-v6-isolated-062` (at 0.6.2)
- order-ledger on antigravity-subagent / gemini-3.5-flash-lite, profile `neutral-canvas` (at 0.5.0)
- report-pipeline on antigravity-subagent / gemini-3.5-flash-lite, profile `R0-initial` (at 0.5.0)

**Archived overviews:** [0.6.3](overview/0.6.3.md), [0.6.2](overview/0.6.2.md), [0.5.0](overview/0.5.0.md). Across versions: [trend](trend.md).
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
