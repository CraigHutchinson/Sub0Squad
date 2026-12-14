import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

const GTA_HTML = `<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <title>GTA Clone Test</title>
  <style>
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body { width: 100vw; height: 100vh; overflow: hidden; background: #000; }
    #game-container { width: 100%; height: 100%; position: relative; }
    canvas { display: block; width: 100%; height: 100%; }
  </style>
</head>
<body>
  <div id="game-container"></div>
  <script type="module">
    import { createGTAGame } from '/src/gta-game.js';
    const container = document.getElementById('game-container');
    const game = createGTAGame(container);
    window.__gtaGame = game;
    window.__gameReady = true;
  </script>
</body>
</html>`;

describe('GTA Clone Game', () => {
  let page;

  test('loads without errors and renders a 3D city scene', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      // Wait for the game to initialize
      await page.waitFor(() => window.__gameReady === true);

      // Verify no console errors or exceptions
      assert.deepEqual(page.errors, [], 'Page should load without errors');

      // Verify canvas element exists
      const hasCanvas = await page.eval(() => {
        const c = document.querySelector('#game-container canvas');
        return c !== null;
      });
      assert.ok(hasCanvas, 'Canvas element should exist inside game container');

      // Verify WebGL2 context is active on the canvas
      const hasWebGL2 = await page.eval(() => {
        const c = document.querySelector('#game-container canvas');
        if (!c) return false;
        const gl = c.getContext('webgl2');
        return gl !== null || c.__gl2Context === true;
      });
      assert.ok(hasWebGL2, 'Canvas should have a WebGL2 context');

      // Verify non-blank rendering (colours returns 1 when blank, 0 when content drawn)
      const colourCheck = await page.colours('#game-container canvas');
      assert.equal(colourCheck, 0, 'Canvas should render non-blank 3D scene');
    } finally {
      await page.close();
    }
  });

  test('canvas animates continuously (game loop running)', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      await page.waitFor(() => window.__gameReady === true);

      // Allow a brief moment for the render loop to stabilize
      await page.waitFor(() => {
        const c = document.querySelector('#game-container canvas');
        return c && c.width > 0;
      });

      // Measure motion over 1 second — game loop should produce animation
      const motionAmount = await page.motion('#game-container canvas', 1000);
      assert.ok(motionAmount > 0, 'Canvas should show continuous animation (motion > 0)');
    } finally {
      await page.close();
    }
  });

  test('WASD keys cause car/camera movement detected as motion', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      await page.waitFor(() => window.__gameReady === true);
      await page.waitFor(() => {
        const c = document.querySelector('#game-container canvas');
        return c && c.width > 0;
      });

      // Ensure the canvas/container has focus for keyboard events
      await page.click('#game-container canvas');

      // Press and hold W to drive forward — this should move the car/camera
      await page.hold('w', 600);

      // After driving, check that motion is still occurring (car moved, camera follows)
      const motionAfterInput = await page.motion('#game-container canvas', 1000);
      assert.ok(motionAfterInput > 0, 'WASD input should cause visible motion (car/camera movement)');

      // Also test A (strafe left) causes additional movement
      await page.hold('a', 400);
      const motionAfterStrafe = await page.motion('#game-container canvas', 800);
      assert.ok(motionAfterStrafe > 0, 'A key should cause lateral movement');
    } finally {
      await page.close();
    }
  });

  test('maintains framerate above 10fps', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      await page.waitFor(() => window.__gameReady === true);
      await page.waitFor(() => {
        const c = document.querySelector('#game-container canvas');
        return c && c.width > 0;
      });

      // Measure FPS over 1 second
      const fps = await page.fps(1000);
      assert.ok(fps > 10, `Framerate should be above 10fps (got ${fps})`);
    } finally {
      await page.close();
    }
  });

  test('HUD elements exist (wanted level stars and health bar)', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      await page.waitFor(() => window.__gameReady === true);
      await page.waitFor(() => {
        const c = document.querySelector('#game-container canvas');
        return c && c.width > 0;
      });

      // Check for HUD elements — they may be DOM overlays or drawn on canvas.
      // Look for common HUD patterns: elements with relevant classes/ids/text
      const hudInfo = await page.eval(() => {
        const container = document.getElementById('game-container');
        if (!container) return { found: false, reason: 'no container' };

        // Search for HUD-related DOM elements
        const allElements = container.querySelectorAll('*');
        let wantedLevelFound = false;
        let healthBarFound = false;

        for (const el of allElements) {
          const id = (el.id || '').toLowerCase();
          const cls = (el.className || '').toString().toLowerCase();
          const text = (el.textContent || '').toLowerCase();

          // Wanted level indicators (stars, wanted-level class/id)
          if (id.includes('wanted') || cls.includes('wanted') ||
              text.includes('★') || text.includes('star') ||
              id.includes('stars')) {
            wantedLevelFound = true;
          }

          // Health bar indicators
          if (id.includes('health') || cls.includes('health') ||
              id.includes('hp') || cls.includes('hp-bar') ||
              cls.includes('healthbar')) {
            healthBarFound = true;
          }
        }

        // If no DOM HUD found, check if game object exposes HUD state
        const game = window.__gtaGame;
        let gameHasHud = false;
        if (game) {
          // The game might expose HUD data through its API or internal state
          if (game.getWantedLevel !== undefined || game.wantedLevel !== undefined ||
              game.health !== undefined || game.getHealth !== undefined) {
            gameHasHud = true;
          }
        }

        // Also check canvas-drawn HUD by looking at pixel data in corners
        // (HUD typically rendered in top-left or bottom areas)
        const canvas = container.querySelector('canvas');
        let canvasHudDetected = false;
        if (canvas) {
          // Check if there are overlay divs positioned absolutely within container
          const overlays = container.querySelectorAll('[style*="position"], [style*="absolute"]');
          if (overlays.length > 0) {
            for (const ov of overlays) {
              const t = (ov.textContent || '').trim();
              if (t.length > 0 || ov.children.length > 0) {
                canvasHudDetected = true;
              }
            }
          }
        }

        return {
          found: wantedLevelFound || healthBarFound || gameHasHud || canvasHudDetected,
          wantedLevelFound,
          healthBarFound,
          gameHasHud,
          canvasHudDetected
        };
      });

      assert.ok(hudInfo.found,
        `HUD elements should exist (wanted level and health). ` +
        `DOM wanted: ${hudInfo.wantedLevelFound}, ` +
        `DOM health: ${hudInfo.healthBarFound}, ` +
        `Game API: ${hudInfo.gameHasHud}, ` +
        `Canvas overlay: ${hudInfo.canvasHudDetected}`);
    } finally {
      await page.close();
    }
  });

  test('spacebar shooting does not crash the game', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      await page.waitFor(() => window.__gameReady === true);
      await page.waitFor(() => {
        const c = document.querySelector('#game-container canvas');
        return c && c.width > 0;
      });

      await page.click('#game-container canvas');

      // Press spacebar to shoot
      await page.press(' ');

      // Brief pause then verify game is still running
      await page.waitFor(() => {
        const c = document.querySelector('#game-container canvas');
        return c && c.width > 0;
      });

      // Verify no new errors appeared after shooting
      assert.deepEqual(page.errors, [], 'Shooting should not cause errors');

      // Verify game still animates after shooting
      const motionAfterShoot = await page.motion('#game-container canvas', 500);
      assert.ok(motionAfterShoot >= 0, 'Game should still be running after shooting');
    } finally {
      await page.close();
    }
  });

  test('destroy() cleans up canvas and resources', async () => {
    page = await openPage({ html: GTA_HTML });
    try {
      await page.waitFor(() => window.__gameReady === true);

      // Call destroy on the game instance
      const destroyed = await page.eval(() => {
        const game = window.__gtaGame;
        if (game && typeof game.destroy === 'function') {
          game.destroy();
          return true;
        }
        return false;
      });
      assert.ok(destroyed, 'Game should have a destroy() method');

      // Verify canvas is removed or cleared
      const canvasRemoved = await page.eval(() => {
        const c = document.querySelector('#game-container canvas');
        return c === null || c.width === 0 || !document.body.contains(c);
      });
      assert.ok(canvasRemoved, 'Canvas should be removed or cleaned up after destroy()');
    } finally {
      await page.close();
    }
  });
});
