# Runner: Claude Code

`validation/antigravity_sandbox/claude_shootout.py` runs a paired Control and Canvas arm of three concurrent `claude -p` workers on a registered scenario (`--scenario order-ledger|report-pipeline|helper-composition`, `--layout`; formerly `claude_ledger_shootout.py`, the name recorded in the first Haiku rows). `claude_suite.py` runs the whole matrix and records each finished pair.

```
claude -p --output-format stream-json --verbose --no-session-persistence --setting-sources project \
  --disable-slash-commands --permission-mode acceptEdits --strict-mcp-config
```

- **Control:** `--tools Read,Edit` (plus `Grep,Glob` for `helper-composition`), no MCP. **Canvas:** `--tools ""`, `--mcp-config`, `--allowedTools mcp__sub0canvas__*`.
- **Isolation:** `--strict-mcp-config` removes account connectors (otherwise about 56k extra input tokens per request); `CLAUDE_CODE_DISABLE_AUTO_MEMORY=1`.
- **Measurement:** totals come from the final `result` event (per-message usage is interim and undercounts output). Gives cost, cache read and creation, requests and peak request input.
- **Windows:** the Canvas CLI exits `0xC0000139` unless the MinGW runtime directory leads PATH in the MCP child; pass `--runtime-dir` (a run without it is `runtime_fault`).
- **Profiles:** `--canvas-profile neutral|targeted|targeted-text`; server options (`compact`, `isolated`) are recorded in the row.
- **Tests:** `test_claude_shootout.py` (CTest) covers command construction and stream summarisation without a model.
- **Scenarios by data:** any directory under `scenarios/` (see method.md) is a valid `--scenario`.
- **Layouts:** `order-ledger` single-file and multi-file, `report-pipeline` multi-file only (its single-file layout has no check that unassigned definitions are untouched), `helper-composition` spread and shared. Multi-file arms are judged by file: only the assigned stage files may differ, nothing may be added, and the oracle runs on a copy.
- **Adapter:** `shootout_store.py add RUN_DIR --from claude-code --canvas-version X` appends both arms (void on a launch error, timeout or missing result event) and keeps the compact logs under `logs/<run>/`. `register-fixture` records a fixture hash before its first run. The first eleven Haiku pairs were migrated by hand.
- **Suite:** `claude_suite.py --out-root DIR --canvas-version X --canvas-root CHECKOUT --exe CLI --pairs N [--only LABEL]` runs pairs sequentially, skips a pair whose directory exists, and calls `add` after each. Run only on an explicit owner request.
