# Runner: Codex CLI (Terra low)

How Codex arms are run and what is known about their telemetry. The numbers of every pair described below are rows of [results/arms.csv](../results/arms.csv) (`runner = codex-cli`); the prose here keeps what a table cannot: the reviewer-token side channel, wrapper-size observations and the reasoning behind each profile. Pairs are transcribed from this page, so their dates and some revisions are marked inferred in the table.

## First S2 proof

On 2026-12-12, one paired single-file order-ledger trial used three concurrent
workers per arm, with Control followed by Canvas. Both arms passed all seven
fixture tests, produced the same manifest and checksum, preserved protected
files and unassigned sections, and met the tool-attribution checks. All Canvas
MCP calls succeeded. This is one observation per arm, not a statistical proof.

| Measure | Control | Canvas |
| --- | ---: | ---: |
| Input tokens (including cached) | 143,792 | 296,442 |
| Cached input tokens | 122,112 | 246,144 |
| Uncached input tokens | 21,680 | 50,298 |
| Output tokens (including reasoning) | 1,996 | 2,360 |
| Model requests across workers | 9 | 15 |
| MCP calls / passes / fails | 0 / 0 / 0 | 10 / 10 / 0 |
| Maximum input tokens in one request | 17,772 | 29,775 |
| Arm elapsed time | 22.324 s | 33.933 s |

Canvas used 106.2% more input tokens and 18.2% more output tokens in this
trial. Its workers made two extra model requests each; their Canvas fold calls
returned larger combined responses than the control workers' file reads. These
observations suggest an optimization target, but do not establish the cause or
generalize to other prompts, hosts, models, or workloads. The maximum is a
reported request input, not peak input plus generated output. Both arms reported
a 475,000-token context window. Cached input is already included in input;
reasoning is already included in output. The turn totals reconciled with the
per-request session telemetry for every worker. Independent automatic approval
review usage may be excluded, so these figures are not total account cost.

Further inspection of the matched session records found three separately
reported automatic-review responses in the Canvas arm, totaling 34,794 input
and 455 output tokens. No such responses were observed in the Control records.
Their relationship to the worker totals and completeness of review telemetry
are not established; do not add these numbers to the table as a cost total.
The model-visible trace also shows each Canvas worker printing the whole tool
catalogue, and some full folds returning the rendered body in both text and
structured content. A targeted-read and compact-response profile is a separate
experiment, not a retroactive change to this neutral-prompt proof.

The requested model was `gpt-6.1-terra`, reasoning effort `low`; provider-side
model identity was not independently attested. Both arms used Codex automatic
approval review and `codex-cli 0.177.0-alpha.2.1`. Canvas used Sub0Canvas
revision `4ecbc28b196136c1a9b4bc54140ab7077f42ce2d`; its executable SHA-256 was
`88c1b79a51401a3fd2872889e4856596c69ef2a82c5c35b475094471a43d2b1b`.
The runner SHA-256 was
`024201a122f363b325be51b3930afb4163cb925db32154c3d7e4522b52553228`.
The runner checkout was uncommitted at measurement time; the hash identifies
the exact implementation. Raw prompts, streams, per-worker usage, workspace
fixtures, verification results, and full provenance were retained in the local
`shootout-runs/terra-low-s2-proof` output directory outside this repository.

To repeat with a compatible installed Codex, authenticated access, and a built
Sub0Canvas binary, from the Sub0Squad root (replace the example paths):

```sh
python3 validation/antigravity_sandbox/codex_ledger_shootout.py run \
  --out /tmp/new-terra-low-s2-run \
  --codex /path/to/codex --model gpt-6.1-terra --reasoning-effort low \
  --mcp-script /path/to/Sub0Canvas/antigravity/bin/sub0canvas_mcp.py \
  --canvas-exe /path/to/sub0canvas
```

The output directory must not exist. This submits up to six live model sessions;
Codex persists their synthetic task rollouts locally. The harness extracts usage
and content-free wrapper diagnostics from those matched rollouts. It reports
behavioral, tool-trace, and telemetry completeness separately. Run the model-free harness checks with
`python3 validation/antigravity_sandbox/test_codex_ledger_shootout.py`.

## Compact profile iteration

On 2026-12-13, a separate paired run used `--canvas-profile compact`, asking
Canvas workers for focused reads and a single text rendering in tool wrappers.
The control prompt remained unchanged. Both arms passed all seven checks, their
manifests matched, all Canvas tool attribution checks passed, and token usage
reconciled for all six workers.

| Measure | Control | Compact Canvas |
| --- | ---: | ---: |
| Input tokens, including cached | 142,340 | 237,729 |
| Cached input tokens | 121,216 | 213,376 |
| Output tokens | 1,953 | 2,432 |
| Model requests | 9 | 15 |
| MCP calls / passes / fails | 0 / 0 / 0 | 8 / 8 / 0 |
| Maximum input in one request | 17,596 | 18,825 |
| Arm elapsed time | 20.057 s | 30.712 s |

Compact Canvas input was 67.0% above its control, but 19.8% below the earlier
neutral Canvas observation. Those are separate, single trials; the latter is
not a controlled estimate of the prompt change. The measured wrapper output
for Canvas MCP calls was 19,074 UTF-8 bytes, compared with 96,821 in the
earlier trial; bytes are not tokens. Three reviewer responses were observed
for compact Canvas, totaling 32,848 input and 354 output tokens, with unknown
completeness and unknown inclusion in worker totals. The first compact attempt
hit a usage limit before workers completed and is excluded from these figures.

The [Antigravity S2 single-file results](../README.md)
show the opposite direction for input use. Its original Canvas B run reported
50.6% lower prompt tokens than its Control B, with 10 MCP calls and zero
failures. Its later M6 Canvas B run reported 10 calls and one failure. The
Codex comparison changes the model, host, native tools, and prompt details.
Codex also shows extra discovery requests and, in the neutral run, repeated
response content. Compare each Canvas result with its own control. Across
hosts, the matched scenario establishes task parity and the shared catalogue
provides common failure labels. Request counts and context metrics retain their
host-specific definitions.

The MCP counts cover observed terminal MCP tool calls. Control uses native tools.
Provider errors such as the quota interruption appear in worker diagnostics and
leave the trace incomplete. A failed MCP call followed by a successful retry
still contributes one failure, even if the fixture passes. Known errors use
the shared Antigravity failure catalogue IDs. Unmatched errors appear as
`NEW-THEME` for review. The offline report includes worker, server, tool,
source line and error for each observed failure:

```sh
python3 validation/antigravity_sandbox/codex_ledger_shootout.py mcp-report /path/to/run
```

The [PR review smoke run](https://github.com/CraigHutchinson/Sub0Squad/pull/24#issuecomment-7669283029)
reports that three Gemini Flash-Lite workers in Antigravity passed all seven
S2 checks with checksum `be7ad088` using the Sub0Canvas `4ecbc28` CLI and
MCP 0.6.2. It recorded 96,183 prompt tokens and 13 turns, compared with the
historical Antigravity control's 195,730 prompt tokens and 18 turns. Its 10
tool calls included one `F10` wrapper failure and zero MCP server errors.
The Codex table counts terminal MCP outcomes, so that wrapper failure belongs
in the reviewer-reported tool count.

In the Codex compact pair, 92,160 of the 95,389 additional input tokens
(96.6%) were cached. Uncached input increased by 3,229 tokens, from 21,124
to 24,353. The six additional model requests are consistent with repeated
context contributing to the gap. These totals cannot isolate the effect of
tool discovery, request count, response size, or prompt changes.

The review identifies three follow-up experiments. Test a non-UI response
mode that emits one rendered body while preserving the MCP App view. Measure
whether direct tool binding and targeted isolated reads or batching can reduce
Codex request counts. Then repeat the comparison on the larger S3 and S4
fixtures. Keep the response format and prompt changes separate in the
measurements so each effect can be checked against a matching control.

The harness now searches sibling run directories for a completed, fingerprinted
control with matching scenario, model, engine, environment, fixture and
implementation, verifies its saved artifacts, and reuses it by default. It
records the historical source and excludes reused usage from current-run usage.
The original proof predates environment fingerprinting and is not eligible for
automatic reuse. Use a fresh output directory and add `--fresh-control` to the
command above to recollect the complete pair; add `--canvas-profile compact`
to reproduce the compact variant. Codex stores the synthetic worker sessions
locally. The multi-engine extension boundary and current Codex-only limitation
are described in [ENGINE_ADAPTERS.md](../../../../validation/antigravity_sandbox/ENGINE_ADAPTERS.md).

## Compact server responses

Two live Terra Low pairs used the neutral Canvas prompt on the S2 fixture and
the Sub0Canvas server at `b022650`. Both pairs passed all seven ledger checks
with matching manifests and reconciled token usage. The harness measured fresh
controls because the environment fingerprints differed.

| Arm | Input | Cached input | Output | Requests | Peak request input | MCP calls / passes / fails |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Control for default | 143,802 | 122,112 | 1,876 | 9 | 17,746 | 0 / 0 / 0 |
| Canvas default | 285,567 | 241,408 | 2,450 | 15 | 30,192 | 11 / 11 / 0 |
| Control for compact | 141,696 | 120,192 | 1,913 | 9 | 17,556 | 0 / 0 / 0 |
| Canvas compact | 258,123 | 220,416 | 2,433 | 15 | 22,757 | 10 / 10 / 0 |

Compact Canvas used 9.6% less input than default Canvas and 82.2% more than
its own control. Model-visible MCP wrapper output dropped from 80,187 to
43,478 UTF-8 bytes. Observed duplicated rendering fell from 32,378 bytes to
zero. Request counts held at 15. Each setting has one Canvas observation.

Use the command above with the neutral prompt and separate fresh output
directories. Add `--compact-mcp-responses` for the compact server arm.
The local run directories are `terra-low-s2-server-default` and
`terra-low-s2-server-compact`. The server change and result summary are in
[Sub0Canvas PR #147](https://github.com/CraigHutchinson/Sub0Canvas/pull/147).

## Targeted MCP prompt

The [follow-up review](https://github.com/CraigHutchinson/Sub0Squad/pull/24#issuecomment-7669792217)
identified tool discovery and exploratory folds as two places to save model
requests. The opt-in `targeted` profile gives each worker the Codex MCP tool
names and exact S2 heading and code selectors. The worker reads both sections
in one isolated fold and calls the edit tool after reading the result.

One Terra Low pair with compact server responses enabled passed all seven
ledger checks in both arms. Manifests matched and worker usage reconciled.

| Measure | Control | Targeted Canvas |
| --- | ---: | ---: |
| Input tokens | 143,719 | 129,261 |
| Cached input | 121,984 | 115,328 |
| Uncached input | 21,735 | 13,933 |
| Output tokens | 1,886 | 2,085 |
| Model requests | 9 | 9 |
| Peak request input | 17,710 | 15,288 |
| MCP calls / passes / fails | 0 / 0 / 0 | 6 / 6 / 0 |
| Elapsed | 19.845 s | 23.945 s |

All Canvas workers performed one fold and one edit, with no observed discovery
calls. Canvas used 10.1% less worker input than its control. Three separate
automatic-review responses in the Canvas trace reported 27,501 input and 362
output tokens. Control had no observed reviewer events. Reviewer telemetry
completeness and inclusion in worker totals remain unknown, so the worker
comparison alone cannot establish lower overall cost. This is one trial, and
the targeted prompt supplies selectors specific to S2.

To reproduce, add `--canvas-profile targeted --compact-mcp-responses` to the
command above. The local run directory is `terra-low-s2-targeted`. The CLI,
coordinator-provided context, and larger S3/S4 comparisons remain separate
experiments.

## Text-only responses and server workspace

The Antigravity follow-up landed explicit server workspace, wildcard opens,
and text-only MCP responses in Sub0Canvas `a65ed8c`. The `targeted-text`
profile exercises all three together. It gives each worker a wildcard selector
for its spec heading and code section, and the harness configures the fixture
workspace on the server. The reference uses the existing `targeted` profile
with compact structured metadata. Both Canvas arms used the same server
revision and the reference reused the verified control.

| Measure | Control | Targeted reference | Targeted text-only |
| --- | ---: | ---: | ---: |
| Worker input tokens | 141,709 | 143,754 | 127,447 |
| Uncached input tokens | 18,317 | 18,826 | 13,399 |
| Worker output tokens | 2,022 | 2,255 | 1,747 |
| Peak request input | 17,814 | 15,531 | 15,009 |
| Model requests | 9 | 10 | 9 |
| MCP calls / passes / fails | 0 / 0 / 0 | 7 / 6 / 1 | 6 / 6 / 0 |
| MCP wrapper bytes | 0 | 7,416 | 7,261 |
| Observed reviewer input tokens | — | 27,749 | 26,519 |

All arms passed all seven ledger checks with matching manifests and reconciled
worker usage. The reference pricing worker mistyped the absolute
`workspaceRoot` and recovered on a second fold. The text-only variant used
10.1% fewer worker input tokens than Control. Its 11.3% reduction relative to
the reference includes the reference's extra request, so this trial cannot
isolate the effect of the response format. Reviewer usage remains separately
observed and incomplete.

Use `--canvas-profile targeted-text` with Sub0Canvas `a65ed8c` or a compatible
server. Compare with `--canvas-profile targeted --compact-mcp-responses` in a
new sibling output directory. The captured runs are `terra-low-s2-targeted-text`
and `terra-low-s2-targeted-upstream`. The offline MCP report can recover the
server error from the reference worker's saved trace.

## Connectivity check (2026-12-14)

The owner approved one synthetic Codex call. The installed CLI was 0.177.4.
The catalog describes Luna as a lightweight option without publishing model
sizes. The requested model was `gpt-6-luna` with low reasoning effort.
The worker ran under `cli-agent --supervise` with a 60-second limit in an
empty temporary directory. Codex ran ephemeral and read-only with user
configuration ignored, apps, plugins, web search and shell execution disabled.
The prompt contained only an arithmetic task and response instructions.

| Check | Observed |
|---|---|
| Expression | `(17 + 25) * 3 - 6` |
| Exact integer answer | `120` |
| Worker events | One assistant message, zero tool events, one completed turn |
| Native usage | 10,782 input tokens including 7,168 cached, 5 output, 0 reasoning |
| Supervisor wall time | 4,251 ms |
| Reviewer tokens and cost | Unknown |

This verifies CLI connectivity and outcome parsing. The single call did not
exercise MCP, a second vendor, the daemon, provider failover or run coverage.
The approval is spent. Any additional hosted run needs separate approval.

## 0.6.4 Luna readiness pilot and first pass

One fresh single-file order-ledger pair requested `gpt-6-luna` at low effort
with Codex CLI 0.177.4 and Canvas `6544b7c`. The model is recorded from the
request. Both arms passed with matching manifests and complete usage.
All six Canvas calls succeeded. Total input fell from 202,915 to 151,737
tokens, uncached input from 38,307 to 36,921 and requests from 13 to 11.
Output rose from 2,063 to 2,626 and arm time from 23.029 to 32.018 seconds.
The [history](../history/order-ledger.md) treats this as a pilot because
the comparison suite uses multi-file ledger.

For the first pass, keep one fresh pair per profile and fixture on each
model. The [Haiku suite](../overview/0.6.4.md) motivates these comparisons.

- Spread helper scales 1, 4 and 16 show where context savings start.
  At scale 4, shared versus spread isolates file layout. Neutral passed
  12 of 12 helper oracles and targeted-text passed 4 of 12.
- Ledger and report-pipeline cover opposite input deltas on staged Python.
  Text-toolkit covers four workers with headings that omit function names.
  Cart pricing checks JavaScript edits and had failures on both profiles.
- Review correctness and tool attribution before token deltas. With one
  observation per cell, treat deltas as directional. Investigate incomplete
  traces first. Add two matched repeats only when a correctness disagreement
  or an uncertain performance difference would change a decision.

To prepare both first passes offline, set `SUB0CANVAS_EXE` to the built
0.6.4 binary and `SUB0CANVAS_MCP` to the corresponding release server.
From the Squad checkout run the following with a new output directory.

```sh
python3 validation/antigravity_sandbox/collection_064.py --out out/runs/first-pass-064
```

The plan contains 16 pairs and 100 worker prompts per model. Each pair
has three or four workers per arm. Shared previews include local MCP
fold probes. Those probes are diagnostic and are never injected into the
neutral prompts. Qwen previews assume fixture-confined file and Canvas tools.
A live Qwen adapter and separate authorization are still needed.
The [calculator smoke limit](../../qwen-smoke.md) allows 12 attempts per UTC
day, below even one request per worker for a full first pass.
