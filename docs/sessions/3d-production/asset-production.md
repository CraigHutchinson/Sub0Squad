# Hero character and racket production

Status: planned. Extend [the 3D interchange design](../../architecture/3d-modelling-kits.md) and retained part and attachment fixtures under validation/tennis.

## First deliverable

One polished original stylised player in tennis clothing, a matching racket, rigged hands and editable animation. Include a ready/idle pose, a visible swing and a short movement clip with coherent ground contact. Preserve the racket grip transform and test both attached resting and moving poses in WebGL2. The native Blender scene and recipe/scripts must permit meaningful revisions. Supply embedded textures and material assignments for the runtime delivery.

Authors choose a supported geometry representation and tools. A reusable humanoid base is preferred for efficiency where it meets the brief; procedural/original modelling, sculpting or generated geometry may be proposed if the installed toolkit and delivery constraints allow them. Candidate toolchains and prior art are owned by the existing architecture document.

## Production loop

1. Pin visual brief, target profile and required articulation. Establish an editable blockout and preview.
2. Refine silhouette, topology, clothing, hair and racket shape. Produce UV and material evidence plus an integrated view.
3. Rig and animate, validate deformation and attachment. Preserve socket and placement contracts.
4. Review actual imported views and iterate from the accepted or best previous revision. Independent quality review is the final visual gate.
5. Publish the native source, export, contract and review evidence into the existing content-addressed store.

Use one responsible owner initially. The owner can choose delegated texture, rig or attachment repair if independent work is justified. A material revision must preserve geometry and rig identity when those are outside scope. Recheck all affected consumers.

## Registry and interchange

Extend the existing artifact identity and part reuse seam. Search candidates by role, capability/target, theme, placement and articulation contracts, provenance, visual brief and acceptance evidence. Return opaque content identities, metadata and previews. Reuse an exact pin or derive a new editable revision retaining predecessor identity; promotion requires gate evidence. Record stale/failed revisions and reasons without replacing accepted bytes. Start in the existing local store, then prove lookup across workflows.

GLB handoff includes units, axes, pivot, forward direction, bounds, sockets, material slots, joint/rest transforms, clip identifiers/times and source/export/evidence hashes. Scene composition owns world pose. Retain editable source and report adaptation differences. Proxy replacements retain slot identity and valid transforms. Test isolated and integrated imports, including corrupted skin weights, incompatible attachment, texture defects and wrong scale.

Defer advanced IK and constraints to future character Kit capabilities. Baked clips are the initial consumer contract.
