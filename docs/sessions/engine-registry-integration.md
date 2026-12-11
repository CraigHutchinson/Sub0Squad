# Follow-up Session: Engine and Model Registry Integration

Status: open. Backlog: [../core/BACKLOG.md](../core/BACKLOG.md).

## Goal

Drive local model runs through `Sub0LlmEngine` and `Sub0LlmModelRegistry` (sibling repositories) instead of hand-crafted `llama-server` command lines, recording full model/engine provenance in run outputs. *(Note: current day-to-day local runs use Basalt 0.6.2 via `Basalt-Inkling2.config` in [../dev/DEV_SETUP.md](../dev/DEV_SETUP.md); this brief covers unifying `scripts/start-campaign.sh` and registry provenance.)*

## Steps

1. Support `ENGINE=sub0llmengine` in `scripts/start-campaign.sh`.
2. Resolve `MODEL=<alias|registry id>` through `Sub0LlmModelRegistry`.
3. Record provenance (`model.id`, `build`, `config`) in `run-info.json` and the workflow report.
4. Read KV bytes/token from the engine/registry to feed E2 window planning ([../proving/EXPERIMENTS.md](../proving/EXPERIMENTS.md)).
5. Honour `bench.lock` (exit `2` when an exclusive benchmark holds the machine).
6. Prove on a short local campaign and update [../dev/DEV_SETUP.md](../dev/DEV_SETUP.md) and `README.md`.

*(Standing rule: agree any sibling-repository changes with the owner first.)*

## Done Means

`scripts/start-campaign.sh` launches/queries via `Sub0LlmEngine`, records full provenance, respects `bench.lock`, and passes a short local campaign.
