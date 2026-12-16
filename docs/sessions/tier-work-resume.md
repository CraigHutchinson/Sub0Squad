# Follow-up Session: Resume the Tier Work

Status: open. Backlog: [../core/backlog.md](../core/backlog.md). Operator session commands: [../dev/dev-setup.md](../dev/dev-setup.md#compact-run-monitoring-and-isolated-t0t1-operator-session).

## Goal

Climb the proving ladder strictly from the bottom rung up (hello world → T0 → T1 → T2) on the local engine, replacing hard numeric thresholds with reasoned sizing decisions.

## Steps

1. **Hello world end-to-end:** verify app-only `cpp/app` unit coverage and run `sub0squad do "Write a hello world app in C++"` (`--agent llm --executor fork --process planned`) on the local engine.
2. **Reasoned planner sizing & test plan:** replace the hard `--min-speedup 2.0` gate in `registry/processes/planned@1.json` with a reasoned sizing decision (recording why serial is chosen for small work; the bar is already waived, with `barWaived` in `planner.json`, when the work is too small to reach it); design the tester's test-plan-before-tests step.
3. **T0 (`simple` profile):** run the enforced T0 cohort on the local engine until `gate_t0.py` reports `PASS` (fix remaining whole-engine failures).
4. **T1, then T2:** run `validation/tiers/run_tier.sh . 1 "$ENGINE"` after enforced T0 PASS, then T2 (forked sections) after T1 PASS.

## Done Means

Hello world passes on the local engine in minimal calls with reasoned serial justification; enforced T0 passes (`gate.json` PASS); T1 and T2 results recorded in [../proving/experiments.md](../proving/experiments.md).
