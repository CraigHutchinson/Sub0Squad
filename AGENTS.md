# Working in Sub0Squad

Everything needed to work here is in this repository. Keep context lean: read only the folder/doc your task needs ([docs/README.md](docs/README.md)). `CLAUDE.md` is a deliberate one-line shim pointing here — keep the rules in this file, not duplicated there.

**Before you plan or design:** read what already exists, then check the code before calling anything missing: [docs/core/status.md](docs/core/status.md#1-proven-without-a-model)
(Squad) and Sub0Canvas's feature list ([FEATURES](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/FEATURES.md)). A change that adds or removes a capability updates that list in the same commit.

0. **Direction & method:** [docs/core/project.md](docs/core/project.md) — read first; changes working against it need the owner's say.
1. **Standing rules & host safety:** [docs/core/status.md](docs/core/status.md#5-standing-rules) (complete, binding: style, commits/pushes, clean-up, CI, shared engine, stop-and-ask).
2. **Current state & open work:** [docs/core/resume.md](docs/core/resume.md), [docs/core/backlog.md](docs/core/backlog.md), and [docs/sessions/unified-workflow.md](docs/sessions/unified-workflow.md) (phase order).
3. **CLI & agent tooling:** [docs/tooling/cli-card.md](docs/tooling/cli-card.md) (compact API card) and [docs/tooling/cli-reference.md](docs/tooling/cli-reference.md) (foldable reference).
4. **Session briefs:** [docs/sessions/README.md](docs/sessions/README.md) — start a session with *"Read `docs/sessions/<file>.md` and do it."*
5. **Build, test & architecture:** [docs/dev/dev-setup.md](docs/dev/dev-setup.md) (toolchains, presets, test tiers, CI, pre-push gate) and [docs/architecture/components.md](docs/architecture/components.md) (layers).
6. **Canvas library:** [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) (`cmake/dependencies.cmake` follows `main`). Keep `CPM_Sub0Canvas_SOURCE` set to the sibling checkout; make canvas fixes there first under its own `AGENTS.md`.
7. **Before you build, test, or run** ([docs/core/status.md](docs/core/status.md#6-host-safety)):
   - Check for running builds/daemons. Build and test under the machine lease (`scripts/verify.sh`, or Sub0Perf's `lease run`), never while a real model run needs the host.
   - Build all targets, read the result, then test (`STALE BUILD` / `LINK WILL FAIL` means binaries on disk are stale).
   - Port 8092's model server is shared: query it, never stop/restart/retune it. Stop only processes you started and verify no orphaned jobs remain after `down`.
   - **Model providers & hosted Qwen priority ([docs/dev/model-providers.md](docs/dev/model-providers.md)):** for all owner-approved Qwen runs, implicitly prioritise the Token Plan bridge (`http://127.0.0.1:8096/v1`, `slots=2`, `qwen_token_plan_adapter.py`, `sub0squad-qwen-bridge-8096.service`) before PAYG API calls (`:8095`, `squad_adapter.py`). Fall back to `:8095` only when `:8096` is unavailable/exhausted or explicitly required. Never stop or restart detached bridge services.
   - Never commit while a push is running.
   - **Iterate E2E by stage/node before full sweeps:** use `--stop-after <stage|node>`, `--start-from <stage>`, `project pause|resume|retry`, and `replay <wf> <node>` to isolate wrinkles without re-running already-accepted nodes; run a full fresh E2E sweep once blockers are cleared.
