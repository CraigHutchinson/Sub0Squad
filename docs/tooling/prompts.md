# Prompts, Stances, and Concerns

What every worker is told, how system messages are ordered for caching, and how push-back works. Code: `src/stance.cpp`, `src/agent_card.cpp`, `src/canvas_agent.cpp`, `src/fork.cpp`, `src/planner.cpp`, `src/architect.cpp`, `src/reviewer.cpp` (the reviewer is shown no author conversation).

## Shared Glossary (8 Terms)

Use these exact terms across prompts, docs, and UI: `assignment`, `specialist`, `card`, `contract`, `worked example`, `concern`, `delegate`, `harness`.

## System-Block Ordering (Cache-First, Recency-Last)

Shared, work-neutral text goes **first** so KV prompt caches hit across workers; stance and work kind go **last** for recency:

1. Reply format / edit protocol
2. `harnessBrief` (project/build rules)
3. `stanceText`
4. Persona sentence

The user message is rebuilt fresh each turn from current state (never carries stale files or prior replies in `canvas` mode).

## Stances (`--stance baseline|specialist|closed`)

Recorded in the workflow spec:
- **`baseline` (default):** includes the 2026-12-01 open push-back instruction (every role is told whom it can ask and how; testers owe each contract fact a test or a request).
- **`closed`:** pre-2026-12-01 baseline without push-back wording (pinned by `test_stance` for paired A/B).
- **`specialist` (off by default, E1):** dedicated-specialist framing; not yet extended to architect (`decompose`/`rearchitect`) or fork primer.

## The `CONCERN` Channel

Parsed under **all** stances (`takeConcerns`, `recordConcerns`):

```text
=== CONCERN: <kind> ===
<explanation>
```

- Kinds: `wrong`, `contradictory`, `underspecified`, `missing`, `too-big`, `better-idea`.
- Logged to `concerns.md`, `agent.json`, `agent.concerns`, and `fork.json`. The first concern-only reply in an attempt is free. A block that says only "none" (`saysNothing`) is no concern.
- **Built route (off by default, `leaf.allow.requests`):** a failed tester's concern triggers a planner `answer` job (`INCLUDE` / `DECLINE`) whose answer is injected into the tester's next attempt. A failed developer's concern naming a test file routes to test revision (GW25/GW29, partial).

## Rules for Changing Prompts

1. Keep shared text first (cache) and key instructions last (recency).
2. Use the 8-term glossary; never invent synonyms.
3. Pair every syntax rule with a tolerant parser and an actionable refusal message.
4. Put new wording behind a switch (except owner-directed push-back).
5. Diff actual rendered system messages and verify in order: unit fixture → replay/scenario → paired campaign ([../proving/experiments.md](../proving/experiments.md)).

## Open

- Real-model A/B of `baseline` (push-back) vs `closed`, and E1 (`specialist`).
- General concern routing/keeper beyond tester→planner, concern counts in campaign reports, on-demand skills (`NEED <name>`), spec-check first turn (E9).
