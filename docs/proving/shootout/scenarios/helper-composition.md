# Scenario: helper-composition

A generated Python library whose size is one parameter, `scale`: `4 * scale` modules of ten arithmetic helpers each, and a `design.md` indexing them. The assigned
work is constant: three workers each implement one function that composes four helpers living in other modules, so a worker must find the helpers by name through the
design index and the tree. This is the scenario for the **foldable headroom** axis: the code a worker need not read grows with `scale`, the work does not.

- **Identity:** instance name `helper-composition+scale<N>-<layout>-seed<S>` plus the content hash, for example `helper-composition+scale4-spread-seed1@9e8f5af59829`. `layout` is `spread` (three modules) or `shared` (one module, the concurrency shape).
- **Determinism:** generation, sandbox, verdict and reference solution are byte-identical from `(scale, seed, layout)` with a local xorshift generator; no model, runner or host is needed.
- **Oracle:** the target functions are checked over a grid against the helpers they compose; everything outside the assigned definitions must be byte-identical, with no stray file. Workers import helpers inside their function, since nothing outside it may change.
- **Not S3:** the planned [multi-module refactor](planned.md) is a realistic task with classes and cross-module types; this family is synthetic and arithmetic, and says nothing about refactoring quality.

| `scale` | Modules | Code lines | Total tokens (approx.) | Minimum read per worker | Headroom |
|---:|---:|---:|---:|---:|---:|
| 1 | 4 | 387 | 4.5k | 0.9 KB | 21x |
| 2 | 8 | 759 | 8.4k | 0.9 KB | 39x |
| 4 | 16 | 1,503 | 16.2k | 0.9 KB | 76x |
| 8 | 32 | 2,991 | 31.8k | 0.9 KB | 149x |
| 16 | 64 | 5,967 | 63.0k | 0.9 KB | 292x |

Headroom is total bytes over the least a worker must read: its target stub, its design entry and the signatures of the helpers it calls. `scale` 4 is about the 16k
context of the Antigravity arms.

```sh
python3 validation/antigravity_sandbox/scale_scenario.py selftest
python3 validation/antigravity_sandbox/scale_scenario.py describe --scale 4
python3 validation/antigravity_sandbox/claude_shootout.py run --scenario helper-composition --scale 4 --layout spread ...   # hosted model: needs an explicit owner request per run
```

In this scenario Control gets `Read`, `Edit`, `Grep` and `Glob` by default (`--control-tools`), because a Control that cannot search cannot navigate the tree and the
comparison would be void. **No arm of this scenario has been run.**
