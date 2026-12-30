# Tool box: a growing library the squad builds from

**Status:** owner's vision (2026-12-14). The [catalogue design](parts-catalogue.md) and
[work packages](../sessions/kit-parts/roadmap.md) are proposed. [Backlog](../core/backlog.md#kits-owner-2026-12-14).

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

*Names chosen by the owner (2026-12-14).* The tool box holds kits and parts. Parts have two uses.

- A **kit** defines how to scaffold and check a kind of deliverable. A [process](concepts.md) controls the workflow.
- A **project part** is something already made that a plan reuses, such as a library, module, service or asset with a contract and tests.
- A **kit part** supplies reusable fields, instructions or files to a kit. [Kit composition](kit-core.md#41-layout) already supports these.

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

## From idea to implementation

The [kit core](kit-core.md) and [kit discovery](kit-discovery.md) supply per-item kit selection, snapshots and
checks. Accepted file records and [mesh reuse](../../validation/tennis/README.md) give us inputs for packaging.
The [parts catalogue](parts-catalogue.md) defines how to retain those inputs across projects, plan against a
contract, prove a component where it runs, then keep or share the next revision. Existing users keep their pins.

## In house first *(owner, 2026-12-14)*

- Kits and parts made in house are looked at first, and are the only ones used by default.
- An external one, from any source, needs both an explicit flag and trust the user has defined for it. Either alone is not enough.
- Without the flag, nothing outside is searched, fetched or loaded.
- Trust is the user's to give: a planner, a worker or a package's own description cannot grant or widen it.
- Where nothing trusted fits, the squad builds it, or asks through the owner's inbox.

The proposed [trust model](parts-catalogue.md#trust-and-external-sources) separates the authority to search,
fetch, use and publish. It covers revocation and the full dependency graph. The project's constraints still
bind, including limits on dependencies, distribution and single-file delivery.
