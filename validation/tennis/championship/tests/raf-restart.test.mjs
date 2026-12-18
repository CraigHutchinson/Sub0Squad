import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

let page;
before(async () => { page = await openPage(); });
after(async () => { if (page) await page.close(); });

test('a normal browser restart or menu return keeps real animation frames ticking', async () => {
  await page.goto('/');
  await page.click('#watch-ai');
  await page.waitFor(() => window.tennis.snapshot().hits > 0, { timeout: 3000 });
  for (const action of ['#restart', '#menu', '#restart']) {
    await page.click(action);
    assert.equal(await page.eval(() => window.tennis.snapshot().screen), 'menu');
    await page.click('#watch-ai');
    await page.waitFor(() => window.tennis.snapshot().hits > 0, { timeout: 3000 });
  }
  assert.deepEqual(page.errors, []);
});

test('Controls text and format stay visible while normal animation frames run', async () => {
  await page.goto('/');
  await page.click('#controls');
  await page.eval(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
  const panel = await page.eval(() => {
    const el = document.getElementById('controls-panel');
    return { visible: !el.hidden && el.getClientRects().length > 0, text: el.innerText };
  });
  assert.equal(panel.visible, true);
  assert.match(panel.text, /first to two games/i);
  assert.match(panel.text, /Arrow Keys/i);
  await page.click('#watch-ai');
  assert.equal(await page.eval(() => document.getElementById('controls-panel').hidden), true);
});

test('manual test steps paint the same canvas and scoreboard as real frames', async () => {
  await page.goto('/?test=1');
  await page.click('#watch-ai');
  const facts = await page.eval(() => {
    const canvas = document.getElementById('game');
    const scoreboard = document.getElementById('scoreboard');
    const initial = { image: canvas.toDataURL(), score: scoreboard.innerText };
    let state;
    for (let n = 0; n < 600; n++) {
      window.tennis.step(1 / 60);
      state = window.tennis.snapshot();
      if (state.score.points.some(point => point > 0)) break;
    }
    return {
      pixelsChanged: initial.image !== canvas.toDataURL(),
      scoreChanged: initial.score !== scoreboard.innerText,
      points: state.score.points,
    };
  });
  assert.ok(facts.points.some(point => point > 0));
  assert.equal(facts.pixelsChanged, true);
  assert.equal(facts.scoreChanged, true);
  assert.deepEqual(page.errors, []);
});

test('native Enter starts the focused menu action, then Space and arrows control court play without scrolling', async () => {
  await page.goto('/?test=1');
  await page.eval(() => {
    document.body.style.minHeight = '180vh';
    document.getElementById('play-championship').focus();
  });
  await page.press('Enter');
  assert.equal(await page.eval(() => window.tennis.snapshot().screen), 'play');
  await page.press(' ');
  const started = await page.eval(() => {
    for (let i = 0; i < 5; i++) window.tennis.step(1 / 60);
    return window.tennis.snapshot();
  });
  assert.ok(started.hits > 0, 'Space served instead of activating the still-focused menu button');
  const scroll = await page.eval(() => window.scrollY);
  async function hold(key) {
    await page.keyDown(key);
    try {
      return await page.eval(() => {
        for (let i = 0; i < 12; i++) window.tennis.step(1 / 60);
        return window.tennis.snapshot().players.find(player => !player.ai).z;
      });
    } finally { await page.keyUp(key); }
  }
  const originalZ = started.players.find(player => !player.ai).z;
  const upZ = await hold('ArrowUp');
  const downZ = await hold('ArrowDown');
  assert.ok(upZ > originalZ, 'ArrowUp moves toward the net and upward on-screen');
  assert.ok(downZ < upZ, 'ArrowDown moves toward the near baseline');
  assert.equal(await page.eval(() => window.scrollY), scroll, 'playing keys did not scroll the page');
  assert.deepEqual(page.errors, []);
});
