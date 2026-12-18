# Tennis asset proving fixtures

Run these commands from the repository root with an existing Sub0Squad build, Blender and Chrome. The fixtures use original assets and do not call a model.

## Single-owner racket

The fixture serves two scripted completion replies on an ephemeral loopback port. The same author receives the failed check and repairs the racket recipe. The gate publishes the editable source, GLB, embedded grip texture, and a Chrome preview. The acceptance card and delivered evidence identify the checked-in mood board by SHA-256.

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

Chrome compares the grip transform exported in the GLB with the handoff, then combines it with the sampled joint and a fixed grip roll. It captures rest and animated poses and rejects a bad socket. The first fixture uses a left-handed player. The playable fixture below reuses this rig across teams. More game animation clips remain in the workstream.

## Grip texture delegation

Use the accepted single-owner racket output as the baseline.

```sh
python3 -B validation/tennis/prove_grip_delegation.py --exe /path/to/sub0squad \
  --baseline /path/to/racket-workflow --output /path/to/empty-directory
```

A preplanned grip child owns one texture recipe. The coordinator receives the accepted child through the existing Kit dependency workspace. The gate rejects the missing child and a malformed texture. The delivered recipe, triangle geometry, UVs, material slots and grip transform match the baseline. The embedded grip texture and Chrome preview change. This fixture does not exercise dynamic division or composition across different Kits.

## Playable browser prototype

Use a verified humanoid from `validation/mesh_asset/prove_characters.py` and the accepted racket from the grip delegation. The builder checks the original character and racket digests and uses the pinned board for the court and both team colours. No server or packages are required.

```sh
python3 -B validation/tennis/build_game.py --player /path/to/characters/humanoid \
  --racket /path/to/grip-workflow --output /path/to/game/index.html
```

Open the generated `index.html` in a WebGL2 browser. Move with the arrow keys or WASD. Space serves and swings. Hold left or right while swinging to aim. Enter or Restart resets the game. The first fixture plays one singles service game against the CPU. It uses a single left-handed rig across teams and two samples from the exported swing clip.

```sh
python3 -B validation/tennis/prove_game.py --chrome /path/to/chrome \
  --player /path/to/characters/humanoid --racket /path/to/grip-workflow --output /path/to/empty-directory
```

The browser proof drives the same keyboard handlers as the game and emits the playable page, a court capture and a report. The court and stands are procedural fixtures. Later asset work can substitute separately accepted stadium parts and additional animation clips.

## Review brief changes

```sh
python3 -B validation/tennis/prove_review_brief.py --exe /path/to/sub0squad \
  --baseline /path/to/racket-workflow --output /path/to/empty-directory
```

The proof gives two board revisions and identical racket bytes to fresh scripted reviews through the production reviewer command. It checks that each review prompt receives its own pin and visual criterion. The scripted reviews request image evidence. Image transport and visual judgement remain open.

## Championship workflow

The live `do` trial used Qwen4-35B cloud authors, with Sol review and repair of the mechanical plan, engine, controller and acceptance tests. The accepted browser game uses 2D Canvas, three sequential opponents, best-of-three games, keyboard play against AI, spectator AI versus AI, pause, restart and round history. The earlier WebGL2 proof retains its separate editable asset pipeline.

Replay the accepted source through the production browser Kit gate and standalone integration without provider calls.

```sh
python3 -B validation/tennis/prove_championship.py --exe /path/to/sub0squad --output /path/to/empty-directory
```

The 26-test suite covers physics, scoring, rendering, keyboard play through a championship and spectator play through all three rounds. The replay checks accepted source digests and produces `product/standalone.html`. Both modes were also exercised directly from the live integrated standalone file. The [intervention catalogue](../../docs/proving/interventions.md) records plan contradictions, test-oracle repairs, typed provider failures, retained draft and gate feedback, and the browser test scheduling fix. Automated semantic plan and acceptance-test review, revision of held plans, and review-led decisions about division remain work for the harness.
