# Tool box: a growing library the squad builds from

**Status:** vision, not designed in detail and not built *(owner, 2026-12-14)*. It needs a design step of its own.
Backlog: [../core/backlog.md](../core/backlog.md).

## The idea

When a plan needs a subsystem (audio, windowing, input, rendering, storage), the squad looks in its tool box before
writing one. The box is a package repository shaped for the harness:

- **Its own work:** modules from earlier squad projects. Using one again is a chance to improve or re-architect it, so
  the set of tools grows and gets better.
- **Off the shelf:** existing projects and libraries, ready for reuse once trusted.
- **Plugged-in sources:** a module request can be answered from elsewhere, such as a package registry, a marketplace or
  a repository search on GitHub.

The point is ambition: a request can be met with a larger, richer design when its foundations already exist.

## Kits and parts

*Names chosen by the owner (2026-12-14).* The tool box holds two kinds of thing:

- A **kit** is how one kind of deliverable is planned, built and checked: its harness, workflow, tools, worker instructions and gates. The planner *kits out* each node.
- A **part** is something already made that a plan reuses: a library, module or service with its contract and tests.

A kit is named `family/kind@version`:

| Kit | For |
|---|---|
| `web/app`, `web/library` | A browser application; a module for one |
| `cpp/library`, `cpp/shared-library` | A static library; a DLL or shared object |
| `terminal/app`, `desktop/app` | A console program; a windowed program |

### Kits nest

Every plan node names a kit, not only the project. A node may be handed to its own squad planner, which designs inside that kit. So a `terminal/app` can contain a `cpp/library` node, and the browser OS (`web/app`) can contain a maths library (`web/library`) whose development needs no browser at all.

- A child node gets the lightest workflow and tools that prove its contract.
- The parent still checks the child where it will really run: passing the child's own kit does not show that it works in the parent's target.
- The planner detects the kit each node needs. Where none is installed it asks through the owner's inbox; writing a new kit itself is a later feature.

## Sketch

| Piece | What it must hold or do |
|---|---|
| Package | Name, purpose, interface contract, files, tests, harness, version and content hash, origin, licence, known limits |
| Source plugin | `probe`, `search` (a need in words and a contract), `fetch` (one version); a sibling of `engine-adapter-1`, in the same style |
| Planner | States each subsystem need as a contract, then chooses: reuse, adapt, re-architect or build, and records why |
| Acceptance | A package from anywhere passes this project's gates before it is used |
| Publishing back | An accepted improvement becomes a new version with its history; earlier users keep the version they pinned |

## In house first *(owner, 2026-12-14)*

- Kits and parts made in house are looked at first, and are the only ones used by default.
- An external one, from any source, needs both an explicit flag and trust the user has defined for it. Either alone is not enough.
- Without the flag, nothing outside is searched, fetched or loaded.
- Trust is the user's to give: a planner, a worker or a package's own description cannot grant or widen it.
- Where nothing trusted fits, the squad builds it, or asks through the owner's inbox.

To design: what trust names (a source, publisher, package or exact version), where it is kept, how it is withdrawn, and whether it covers a package's own dependencies.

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
| A module name and origin in `plan.json` (items already carry a contract) | `plan-2` form | Missing: the first step |
| Tests that travel with a module and mean something | A kit's tester rule ([decision 16](../core/decisions.md#active-adrs)) | Provisional |
| Kept work and run records that a package can be cut from | [Unified workflow](../sessions/unified-workflow.md) | Open |
| Checks that drive what was built | Built-page gates (backlog) | Report only |
| Reading and re-shaping large existing code cheaply | Sub0Canvas structured rows and folding (backlog) | Open |
| Identity by content, not path | [Multi-engine ladder](multi-engine-backbone.md) | Open |
