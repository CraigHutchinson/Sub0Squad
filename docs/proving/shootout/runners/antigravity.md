# Runner: Antigravity

Subagent workers under the Antigravity IDE, one model (gemini-3.5-flash-lite) in all recorded arms. A coordinator launches three workers per arm; usage comes from the
workers' transcripts through `shootout.py ingest`.

- **Metric mapping:** the transcript's "Prompt Tok (sum)" is `input_total` (every turn's prompt, cache included); its turns are `requests`; its peak context is `peak_request_input`. There is no cost or cache split, so `cost_usd` and `input_uncached` are empty.
- **Control strength:** the Control worker re-sends a growing context (up to about 14k tokens) for about six turns, roughly 65k input tokens per worker. Canvas arms land near 32k per worker. The recorded -50% therefore measures Canvas against a weak Control; a tighter Control (Claude Code Haiku reads once and edits once, about 29k per worker) leaves almost no room. The Gemini transcripts have not been re-read to confirm the turn-by-turn cause.
- **Tool surface:** the Control worker has more built-in file tools than the two used in the Claude Code Control, and their schemas are resent each turn.
- **Prefold:** the `prefold` profile has the coordinator fold once and hand the fold to workers; the coordinator's own tokens are a side channel noted on the row.
- **Adapter:** `shootout.py ingest` appends rows; raw transcripts stay in the operator's workspace.
