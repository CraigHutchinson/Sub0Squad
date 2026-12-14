# Runner: Claude Code

`validation/antigravity_sandbox/claude_ledger_shootout.py` runs a paired Control and Canvas arm of three concurrent `claude -p` workers on a registered scenario.

```
claude -p --output-format stream-json --verbose --no-session-persistence --setting-sources project \
  --disable-slash-commands --permission-mode acceptEdits --strict-mcp-config
```

- **Control:** `--tools Read,Edit` (plus `Grep,Glob` for `helper-composition`), no MCP. **Canvas:** `--tools ""`, `--mcp-config`, `--allowedTools mcp__sub0canvas__*`.
- **Isolation:** `--strict-mcp-config` removes account connectors (otherwise about 56k extra input tokens per request); `CLAUDE_CODE_DISABLE_AUTO_MEMORY=1`.
- **Measurement:** totals come from the final `result` event (per-message usage is interim and undercounts output). Gives cost, cache read and creation, requests and peak request input.
- **Windows:** the Canvas CLI exits `0xC0000139` unless the MinGW runtime directory leads PATH in the MCP child; pass `--runtime-dir` (a run without it is `runtime_fault`).
- **Profiles:** `--canvas-profile neutral|targeted|targeted-text`; server options (`compact`, `isolated`) are recorded in the row.
- **Tests:** `test_claude_ledger_shootout.py` (CTest) covers command construction and stream summarisation without a model.
- **Adapter:** not yet written; the Haiku 5.5 rows were migrated from run directories and their compact logs are in `logs/haiku55-*`.
