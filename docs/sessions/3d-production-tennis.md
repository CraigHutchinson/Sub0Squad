# Follow-up session — 3D production and tennis

Status: in progress. The original Blender signal relay proof is in PR #37. The [3D kit design](../architecture/3d-modelling-kits.md) owns the asset and interchange contracts. The [multi-engine backbone](../architecture/multi-engine-backbone.md) owns engine policy. See the [Kits backlog](../core/backlog.md#kits-owner-2026-12-14).

## Goal

Prove the same data-driven process from one author making a small editable asset through a playable browser WebGL2 tennis prototype. Use a stylised hard court, readable silhouettes, distinct player colours and an original stadium. Keep the scenario and its reference inputs in the proving area.

## Increments

1. **Base and organic assets.** Register an opt-in Blender runner. Accept scoped asset recipes through a fixed harness driver. Run the relay through the Kit gate, publish content-verified evidence in the run store and render the imported GLB in Chrome. Add a template-based humanoid and quadruped. Check metre scale, pivot, embedded textures, skin weight sums, named joints, rest pose and at least one moving pose per rig. Inject bad scale, pivot, texture and skin weights.
2. **Single owner and role configuration.** Use a racket leaf with one author owning recipe, revision, export and gate feedback. Select a small process-2 profile with delegation and independent review off. Repeat with a separate test-author and an independent reviewer. Extend existing ladder roles with opt-in modelling or texture disciplines and verified input requirements. Withhold a required stage when there is no eligible engine. Keep mechanical checks in the Kit and a versioned visual brief in the workflow snapshot.
3. **Delegation and composition.** First delegate just the grip texture and have the parent assemble the racket. Then split stadium and court geometry, player rig and animation, and player materials. Compose against proxies immediately. Replacement must preserve slot, transforms and socket contracts. A material-only revision preserves mesh and rig digests and an asset update rechecks its consumers. Reject unresolved proxies at delivery.
4. **Playable tennis.** Assemble one court, net, simple stands, two colour variants of the shared rig, racket and ball. Keyboard controls, an AI opponent, serves, rallies, singles boundaries, point and game scoring, and restart are the acceptance scope. Exercise a serve, rally, point and game reset in Chrome using accepted assets. Preserve a behind-court play camera and fixed review cameras.

## Running the single-owner proof

Use an existing build of `sub0squad`, Blender and Chrome. The fixture serves two scripted completion replies on an ephemeral loopback port. The same author receives the failed check and repairs the racket recipe. The gate publishes the editable source, GLB, embedded grip texture, and a Chrome preview. The acceptance card and delivered evidence identify the checked-in mood board by SHA-256.

```sh
python3 -B validation/mesh_asset/prove_kit.py --racket --exe /path/to/sub0squad --output /path/to/empty-directory
```

To route modelling work independently, configure `author.modelling` in a `ladder-1` profile. The opt-in Blender Kit declares that discipline. Test-author work retains `test-author`, and an explicitly configured `reviewer` route supplies the candidates for independent review. The routing regression exercises separate named profiles with no provider calls. Visual judgement still requires image transport and a reviewer that can receive the image.

## Proving reuse and animated placement

Run `validation/mesh_asset/prove_part_reuse.py` with the same arguments to publish the scripted racket and replay an exact revision from its existing run store. It checks retained file hashes, the delivered placement and the visual brief pin. It rejects changed brief or placement requirements and tampered evidence. This fixture covers a single workflow store. Production lookup across workflows and parent revision tracking remain open.

Use the racket workflow output and the humanoid output from `validation/mesh_asset/prove_characters.py` to check the browser attachment.

```sh
python3 -B validation/tennis/prove_attachment.py --chrome /path/to/chrome \
  --racket /path/to/racket-workflow --player /path/to/characters/humanoid \
  --output /path/to/empty-directory
```

Chrome compares the grip transform exported in the GLB with the handoff, then combines it with the sampled joint and a fixed grip roll. It captures rest and animated poses and rejects a bad socket. The first fixture uses a left-handed player. The full assembly still needs team variants, game animation clips and playable browser controls.

## Shared direction, references and reusable parts

- **Placement is a delivery output.** The consuming card gets the accepted digest, metres and axis basis, an asset-local origin and facing, bounds, and named sockets with transforms. The assembly owns the world placement. Check a nonidentity placement and a known forward vector in Chrome. When the brief requests articulation, also publish joint names and rest transforms, clip names and durations, and contact markers. Treat IK and advanced constraints as future Kit parts. Baked clips are the first runtime contract.
- **Use one small mood board.** Start with a versioned text board and the first approved local renders. Give each visual criterion a named reference and a short reason. The workstream owner advances the board revision. Snapshot it per run and point delegated cards and reviews at the same digest. Changing a visual criterion can trigger review without rebuilding geometry.
- **Make or find references explicitly.** Start from original sketches and local renders. An owner-provided reference or an approved offline source can be added with provenance, licence, and permitted use. When a brief actually needs concept generation or research, delegate a reference pack with the same contract. Keep these as optional workflow stages. Consider a separate reference kit once that stage has its own acceptance fixtures.
- **Build on accepted parts.** Start with the local accepted-artifact store, then promote selected outputs to a content-addressed part registry. Index their purpose, version, content digest, inputs, placement and animation contracts, visual brief revision, gate evidence, and licence. At a new attempt, present eligible candidates with the previous accepted result. Reuse the exact revision when the consuming gate meets the current requirements. When revising, branch from that digest into isolated editable source and retain the accepted parent. Index the new revision only after it passes, preserving provenance and previous consumers' pins.

## Evidence and gates

Run each increment with scripted authors first. Compare the direct and delegated profiles on the same seeds. Record artefact identities, gates and reviewer evidence, first usable proxy latency, call counts, revisions and which assets rebuilt. Mechanical tests check geometry and import. Independent visual review cites a pinned render and brief criterion. A text-only engine can review structured measurements. A required visual judgement needs an eligible image-capable or human reviewer.

Keep frontier execution off by default. Prove missing capability, provider failover, restart and hosted denial with scripted cases. A live synthetic frontier trial requires the owner's separate run-specific approval under the existing engine and call limits.
