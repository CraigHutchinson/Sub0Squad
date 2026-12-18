# Living 3D tennis environment

Status: planned after accepted hero assets. See [visual direction](visual-direction.md), [asset production](asset-production.md) and [3D interchange](../../architecture/3d-modelling-kits.md).

## Scene composition

The first environment is one bounded stadium and hard court, with original modular stands, net, seating, circulation, signs and surrounding landscaping. Use distinct colour variants of the accepted hero character for opponents and lightweight spectator instances with variation. Progress from fixed composition to lighting, animated crowd response and game events. Keep the original behind-court gameplay view and add inspection cameras. Gameplay includes menu, human versus AI, AI versus AI, three rounds and full championship history.

Allocate responsibility through interoperable scene assets. The assembly owns transforms, slot IDs, material overrides, collisions, camera, placement and event bindings. Producers own mesh, material, pivot and socket contracts. Begin with proxies and swap pinned accepted revisions progressively. Validate clearance, ground contact, axes and scale, rest/moving attachment, and no unresolved delivery proxies.

## Techniques and agency

Agents can propose Blender procedural or direct modelling, modular instances, terrain heightfields, voxel-derived geometry where useful, or detailed hero assets. Fine detail belongs near gameplay and review cameras, while reusable and lower-detail geometry serves distance. Evaluate options against frame performance, quality and editability. Large streamed worlds and IK remain candidate later capabilities.

Semantic environment review covers composition, architecture, readable silhouettes, material harmony, time-of-day lighting, motion and crowd continuity. Local native and WebGL2 views share a recorded camera set, consumed identities and board. Quality reviewers can request extra images. Changes to seating colour, for example, should retain working court geometry and character contracts.

## Evidence

Prove separately loaded assets from two or more owners, proxy replacement, animated spectator variation, complete human and spectator championship, and retained identity when an unrelated asset is revised. Measure target timing, visible errors, artefact size and review findings. Use a configurable budget based on the consumer and host rather than a universal asset-complexity threshold.
