# Tool box: a growing library the squad builds from

**Status:** vision, not designed in detail and not built *(owner, 2026-12-14)*. It needs a design step of its own.
Backlog: [../core/backlog.md](../core/backlog.md).

## The idea

When a plan needs a subsystem (audio, windowing, input, rendering, storage), the squad looks in its tool box before
writing one. The box is a package repository shaped for the harness:

- **Its own work:** modules from earlier squad projects. Using one again is a chance to improve or re-architect it, so
  the set of tools grows and gets better.
- **Off the shelf:** existing projects and libraries, ready for reuse.
- **Plugged-in sources:** a module request can be answered from elsewhere, such as a package registry, a marketplace or
  a repository search on GitHub.

The point is ambition: a request can be met with a larger, richer design when its foundations already exist.

## Sketch

| Piece | What it must hold or do |
|---|---|
| Package | Name, purpose, interface contract, files, tests, harness, version and content hash, origin, licence, known limits |
| Source plugin | `probe`, `search` (a need in words and a contract), `fetch` (one version); the same shape as `engine-adapter-1` |
| Planner | States each subsystem need as a contract, then chooses: reuse, adapt, re-architect or build, and records why |
| Acceptance | A package from anywhere passes this project's gates before it is used |
| Publishing back | An accepted improvement becomes a new version with its history; earlier users keep the version they pinned |

## Rules to settle in the design

- Fetched code is **untrusted**: pinned by hash, tested in a sandbox, reviewed, never run by the act of searching.
- A search or fetch outside this machine sends words out: it needs the owner's approval, scoped like a
  [hosted run](multi-engine-backbone.md#owner-approved-hosted-launch-owner-2026-12-14).
- Licences are recorded and checked against the project's own before anything is included.
- Nothing from a private project is published without the owner saying so.
- A request's own constraints still bind (one file, no dependencies): a package is then source to build from.

## Prerequisites, and where they sit

| Prerequisite | Where it is | State |
|---|---|---|
| Plans split work into self-contained, reusable modules | Planner prompt | Asked for now; not checked |
| Harness gaps are declared, so a package or harness change can answer one | GW22, [unified workflow](../sessions/unified-workflow.md) | Built; re-planning from the answer is open |
| A module name, contract and origin in `plan.json` | `plan-2` form | Missing: the first step |
| Tests that travel with a module and mean something | [Tester gate](../sessions/tester-gate.md) | Open decision |
| Kept work and run records that a package can be cut from | [Unified workflow](../sessions/unified-workflow.md) | Open |
| Checks that drive what was built | Built-page gates (backlog) | Report only |
| Reading and re-shaping large existing code cheaply | Sub0Canvas structured rows and folding (backlog) | Open |
| Identity by content, not path | [Multi-engine ladder](multi-engine-backbone.md) | Open |
