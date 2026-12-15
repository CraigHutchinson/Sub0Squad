# Kit discovery and visual specialisations

Astra 6.3 reviewed the committed Kit core at `25d4bf9` on 2026-12-15. It found four installed kits, `cpp/app@1`, `py/app@1`, `web/app@1` and `web/library@1`. The only declared cross-kit parent-child relationship is from the web app to the web library. Reusable part packages remain a later increment of [Kits and parts](kits-and-parts.md). Sol 6.2 owns the first implementation and scripted proof.

## Increment 1 — Find and inspect an installed kit

- Use one catalogue query for installed kits and the planner's frozen workflow snapshot. Start with the full list in stable kit ID order. Combine exact facet values for task, theme, target and runner with lexical text search. Search positive fields such as descriptions and aliases, and keep limits visible in the detail. Within a match set, deterministic task relevance may order suggestions, with kit ID breaking ties.
- A compact result names the versioned ID, what it produces, and the facets that explain why it matched. Drill down by exact versioned ID for the plan brief, supported targets, requirements, limitations, compatible children, files and content hash. A JSON form exposes the same results to tools.
- The opt-in planner starts with task-relevant suggestions and the first page of the full catalogue, including user-installed kits. Read-only catalogue lookups can filter, page through results, and inspect large kit details by line range. A planner needs to inspect the relevant kit's plan brief and limits before choosing it. JSON and prose planning, including handoff to a human, should use the same catalogue facts. Keep the normal plan reply format and the existing parent-kit rule for division.
- Treat task and theme as discovery metadata. Triage still uses its existing request words. Optional metadata round-trips with the snapshot and leaves canonical bytes unchanged when omitted. Preserve the Kit core's `share-70` rule until the loop-core session performs its final cutover.
- Prove the full-list and search/filter/detail flow against built-ins and a user kit. Check case folding, empty matches, deterministic results, snapshot isolation and the details a scripted planner actually receives. Verify the current triage and gate behavior with the existing tests.

## Increment 2 — Specialised deliverables with acceptance evidence

Each entry first needs a representative deliverable and a scripted acceptance fixture. A separate Kit is warranted when the artifact, scaffold, or verification contract differs. A reusable implementation or asset belongs in the part catalogue once the package and trust model is ready.

| Specialisation | Available workflow | Proof before offering a separate Kit |
|---|---|---|
| SVG | Use `web/app@1` for inline SVG inside a browser app. Check viewBox, element structure, accessible names, interaction and layout with DOM and browser tests. | Standalone SVG delivery, XML validation, a policy for embedded references, and observable rendering or geometry checks. |
| 2D geometry | Use `web/library@1` for transforms, bounds, intersections and polygon operations over plain data. | For standalone geometry, add an explicit output contract and round-trip fixture. Check units, tolerances, degenerate inputs and geometric invariants. |
| 3D geometry | Use `web/library@1` for vector, matrix, mesh and projection math that can be checked in Node. | Test mesh topology, index bounds, winding and transforms on known fixtures. Establish artifact delivery and prove renderer-dependent checks separately if the requested output needs them. |
| Image generation | An installed browser kit can exercise placement and accessibility of assets the app already has. | Establish an explicitly configured local generation capability, an artifact path, provenance and seed or parameter recording. Use a scripted fixture to test format, dimensions, decoding and delivery. Use reviewer evidence for visual criteria. |

See [3D modelling kits and interchange](3d-modelling-kits.md) for the world, mesh, volume and character workflows and the target preview proof.

An unmet need stays visible as a plan limitation while the planner covers the parts the snapshot can handle. Future reusable packs should be discoverable by task, theme and compatible kit. Their drill-down will also need version, content identity, origin, licence and declared dependencies. Installation and trust follow the [in-house-first rule](tool-box.md#in-house-first-owner-2026-12-14).

## Integration with loop core

Develop and verify this increment on its own branch. Integrate after the loop-core cutover lands and rerun the planner, CLI, Kit, gate and smoke tests on the combined revision. The current worktree proves discovery against the existing runner and rule interfaces.
