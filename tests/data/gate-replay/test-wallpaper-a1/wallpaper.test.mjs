import { test } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

const PRESETS = ['aurora', 'matrix', 'nebula', 'ocean'];

test('procedural wallpaper renders animated visuals on a canvas', async () => {
  const page = await openPage({
    html: `<!DOCTYPE html>
<html lang="en">
<head><meta charset="utf-8"><title>Wallpaper Test</title></head>
<body style="margin:0;background:#000;overflow:hidden">
<canvas id="wallpaper-canvas" width="400" height="300"></canvas>
<script type="module">
import { Wallpaper } from '/src/wallpaper.js';
const canvas = document.getElementById('wallpaper-canvas');
window.wallpaper = new Wallpaper(canvas);
<\/script>
</body>
</html>`
  });

  try {
    // Wait for the wallpaper to initialise and render its first frame
    await page.waitFor(() => !!window.wallpaper);

    // ── Page loads without errors ────────────────────────────────────────
    assert.deepEqual(page.errors, [], 'page should load without errors');

    // ── Canvas element exists ────────────────────────────────────────────
    const box = await page.box('#wallpaper-canvas');
    assert.ok(box, 'canvas element must exist in the DOM');
    assert.ok(box.width > 0 && box.height > 0, 'canvas must have positive dimensions');

    // ── Canvas is not blank (colours returns 0 when content is drawn) ────
    const colours = await page.colours('#wallpaper-canvas');
    assert.equal(colours, 0, 'canvas must show non-blank procedural content');

    // ── Canvas animates over time ────────────────────────────────────────
    const motion = await page.motion('#wallpaper-canvas', 2000);
    assert.ok(motion > 0, 'canvas must animate (motion > 0)');

    // ── Each preset produces visible, animated output ────────────────────
    for (const preset of PRESETS) {
      await page.eval((p) => window.wallpaper.setPreset(p), preset);

      // Allow a couple of animation frames so the new preset paints
      await page.waitFor(() => true);

      const pColours = await page.colours('#wallpaper-canvas');
      assert.equal(
        pColours, 0,
        `preset "${preset}" must render non-blank content`
      );

      const pMotion = await page.motion('#wallpaper-canvas', 2000);
      assert.ok(
        pMotion > 0,
        `preset "${preset}" must animate (motion > 0)`
      );
    }

    // ── stop() halts animation ───────────────────────────────────────────
    await page.eval(() => window.wallpaper.stop());

    // Give the browser a moment to process the stop
    await page.waitFor(() => true);

    const stoppedMotion = await page.motion('#wallpaper-canvas', 2000);
    assert.equal(stoppedMotion, 0, 'animation must halt after stop()');

    // ── start() resumes animation ────────────────────────────────────────
    await page.eval(() => window.wallpaper.start());

    await page.waitFor(() => true);

    const resumedMotion = await page.motion('#wallpaper-canvas', 2000);
    assert.ok(resumedMotion > 0, 'animation must resume after start()');

    // ── No runtime errors throughout the entire lifecycle ────────────────
    assert.deepEqual(page.errors, [], 'no errors during full wallpaper lifecycle');
  } finally {
    await page.close();
  }
});
