# History: report-pipeline

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-11 | `ag.report-pipeline.multi-file.control` | control |  | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `neutral-control` | 12 | 12 / 0 | 81,230 | 44,925 | 7,356 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.control` | control |  | antigravity-subagent / gemini-3.5-flash-lite | single-file | `neutral-control` | 12 | 12 / 0 | 83,107 | 46,786 | 7,571 | pass | valid |

## report-pipeline-hardening

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R0` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R0-initial` | 25 | 22 / 10 | 141,243 | 89,153 | 7,615 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R1` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R1-v2-batch` | 13 | 10 / 1 | 70,375 | 48,226 | 6,107 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R2` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R2-v3-esc-hint` | 13 | 10 / 1 | 72,073 | 47,903 | 6,104 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R3` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R3-v4-clean` | 13 | 10 / 1 | 72,082 | 47,911 | 6,087 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R4` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R4-v5-single-quote` | 14 | 11 / 0 | 82,405 | 52,157 | 7,223 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R5` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R5-v6-lowercase` | 13 | 10 / 1 | 72,190 | 48,017 | 6,101 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R0` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R0-initial` | 18 | 15 / 3 | 101,502 | 59,252 | 6,572 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R1` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R1-v2-batch` | 14 | 11 / 2 | 78,601 | 44,355 | 6,294 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R2` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R2-v3-esc-hint` | 15 | 12 / 3 | 87,513 | 51,240 | 6,765 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R3` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R3-v4-clean` | 13 | 10 / 1 | 74,361 | 42,108 | 6,382 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R4` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R4-v5-single-quote` | 12 | 9 / 0 | 68,467 | 40,236 | 6,482 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R5` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R5-v6-lowercase` | 13 | 10 / 1 | 74,570 | 42,315 | 6,405 | pass | valid |
