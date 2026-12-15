# Capability Scenarios

Targeted model benchmarks (`sub0squad scenario`, `src/scenario.cpp`) testing isolated squad skills before full project runs.

## Fixture Matrix (18 Built)

6 elements × 3 platforms (C++, Python, web):
`tester`, `developer-first`, `developer-repair-syntax`, `developer-repair-semantic`, `app-first`, `app-repair`.

## Commands

```sh
sub0squad scenario list
sub0squad scenario selftest                                # model-free fixture check (also a ctest)
sub0squad scenario run --engine "$ENGINE" --trials 10 --parallel 2 [--only NAME] [--treatment NAME] --out out/scenarios   # a directory; results land in <out>/scenario-results.json
sub0squad scenario compare baseline.json treatment.json    # exits 1 on regression
```

## Statistical Bar

- 95% Wilson lower bound (`--min-lower 0.6`, ≥9/10 passes).
- Paired comparisons reuse identical trial seeds across arms and require non-overlapping Wilson intervals. Results archive as `scenario-results.json`.

## Open

- No real-model baseline results recorded yet.
- 6 unbuilt scenario fixtures: `interface-gap`, `decompose`, `reviseTests`, `read-then-edit`, `integrate`, `timeout/length`.
