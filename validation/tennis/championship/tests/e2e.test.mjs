import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

let page;
const DT = 1 / 60;
before(async () => { page = await openPage({ path: '/?test=1' }); });
after(async () => { if (page) await page.close(); });

async function openMatchPage() {
  await page.goto('/?test=1');
  // Fail at missing readiness; never hide a missing API behind a fallback snapshot.
  const ready = await page.eval(() => [typeof window.tennis?.step, typeof window.tennis?.snapshot]);
  assert.deepEqual(ready, ['function', 'function'], 'delivered test-mode page exposes production step and snapshot');
  assert.equal((await snap()).screen, 'menu');
}

const snap = () => page.eval(() => window.tennis.snapshot());

const button = (id, label) => page.eval((selector, expected) => {
  const el = document.getElementById(selector);
  return Boolean(el && (el.matches('button') || el.getAttribute('role') === 'button') &&
    el.getClientRects().length && getComputedStyle(el).visibility === 'visible' &&
    !el.disabled && el.innerText.trim().includes(expected));
}, id, label);

const visibleText = (selector) => page.eval((s) => {
  const el = document.querySelector(s);
  return el && el.getClientRects().length && getComputedStyle(el).visibility === 'visible'
    ? el.innerText.trim() : '';
}, selector);

function advance(count) {
  return page.eval((frames, dt) => {
    for (let i = 0; i < frames; ++i) window.tennis.step(dt);
    return window.tennis.snapshot();
  }, count, DT);
}

async function holdDuringSteps(key, frames) {
  await page.keyDown(key);
  try { return await advance(frames); }
  finally { await page.keyUp(key); }
}

function nearPlayer(players) {
  const values = Array.isArray(players) ? players : Object.values(players);
  return values.find(p => p?.ai === false) ?? players.player1 ?? players.p1 ?? players.human ?? values[0];
}

// Step normal gameplay in bounded chunks. Track each actual hit even if the
// ball and hit counter are reset at a point, game or round boundary.
async function trace(maxFrames, until, chunk = 120) {
  const rounds = new Map();
  let state = await snap();
  let hadScore = false;
  for (let start = 0; start < maxFrames; start += chunk) {
    const sample = await page.eval((frames, dt) => {
      const game = window.tennis;
      let previous = game.snapshot();
      const hits = [];
      let changedScore = false;
      for (let i = 0; i < frames; ++i) {
        game.step(dt);
        const current = game.snapshot();
        if (current.hits > previous.hits && current.lastHitter != null) {
          hits.push([current.round, current.lastHitter]);
        }
        if (JSON.stringify(current.score) !== JSON.stringify(previous.score)) changedScore = true;
        previous = current;
        if (current.champion || current.eliminated) break;
      }
      return { state: previous, hits, changedScore };
    }, Math.min(chunk, maxFrames - start), DT);
    state = sample.state;
    hadScore ||= sample.changedScore;
    for (const [round, side] of sample.hits) {
      const hitters = rounds.get(round) ?? new Set();
      hitters.add(side);
      rounds.set(round, hitters);
    }
    if (until(state, rounds, hadScore)) break;
    if (state.champion || state.eliminated) break;
  }
  return { state, rounds, hadScore };
}

test('actual delivered page shows and operates the three named menu actions', async () => {
  // intent: guard: real controls are visible, actionable and explain the match format
  await openMatchPage();
  assert.ok(await button('play-championship', 'Play Championship'));
  assert.ok(await button('watch-ai', 'AI vs AI'));
  assert.ok(await button('controls', 'Controls'));
  const primary = await page.box('#play-championship');
  assert.ok(primary && primary.height >= 44, 'a comfortably sized primary menu action');
  await page.click('#controls');
  const text = await visibleText('body');
  assert.match(text, /first\s+to\s+(?:two|2)\s+games|best[\s-]*of[\s-]*(?:three|3)/i);
  assert.match(text, /space/i);
  assert.match(text, /arrow|wasd/i);
});

test('human championship starts from its button and real keyboard produces a rally', async () => {
  // intent: guard: keyboard moves the near-side human and causes real serves and returns
  await openMatchPage();
  await page.click('#play-championship');
  const start = await snap();
  assert.equal(start.screen, 'play');
  assert.equal(start.mode, 'championship');
  assert.equal(start.round, 1);
  assert.ok(await visibleText('#scoreboard'));
  assert.ok(await visibleText('#status'));
  assert.equal(await page.isBlank('#game'), false, 'actual court is painted');
  const before = await page.pixels('#game');
  const serve = await holdDuringSteps(' ', 15);
  assert.ok(serve.hits > start.hits, 'real Space input initiated a strike');
  assert.notDeepEqual(serve.ball, start.ball);
  const near = nearPlayer(serve.players);
  assert.ok(Number.isFinite(near?.x), 'snapshot gives a near-side court position');
  const moved = await holdDuringSteps(near.x > 0 ? 'ArrowLeft' : 'ArrowRight', 10);
  assert.ok(Math.abs(nearPlayer(moved.players).x - near.x) > 0.01, 'held real key moved the human');
  // A real serve can be an ace. Play a bounded series of points by issuing
  // another Space on each new human service point. The opposing hit must
  // follow a human hit in the same point, never count a later CPU serve.
  const humanSide = nearPlayer(serve.players).side;
  assert.equal(serve.lastHitter, humanSide, 'human actually struck the first serve');
  let current = moved;
  let returned = false;
  let humanServes = 1;
  for (let point = 0; point < 12 && current.screen === 'play' && !returned; ++point) {
    if (current.hits === 0 && current.score.games.reduce((a, b) => a + b, 0) % 2 === humanSide) {
      current = await holdDuringSteps(' ', 1);
      assert.ok(current.hits > 0 && current.lastHitter === humanSide, 'another real Space served the next point');
      ++humanServes;
    }

    const played = await page.eval((frames, dt, side) => {
      const game = window.tennis;
      let previous = game.snapshot();
      const startedByHuman = previous.hits === 1 && previous.lastHitter === side;
      let inPoint = previous.hits > 0;
      for (let i = 0; i < frames; ++i) {
        game.step(dt);
        const next = game.snapshot();
        if (startedByHuman && next.round === previous.round &&
            next.hits > previous.hits && next.lastHitter != null && next.lastHitter !== side) {
          return { state: next, opposingReturn: true };
        }
        if ((inPoint && (next.hits === 0 || next.round !== previous.round)) || next.screen !== 'play') {
          return { state: next, opposingReturn: false };
        }
        inPoint ||= next.hits > 0;
        previous = next;
      }
      return { state: previous, opposingReturn: false };
    }, 900, DT, humanSide);
    current = played.state;
    returned = played.opposingReturn;
  }
  assert.ok(returned, 'the opponent returned a real human serve within ' + humanServes + ' service points');
  const after = await page.pixels('#game');
  assert.notDeepEqual(after.data, before.data, 'the delivered canvas shows changing action');
});

test('AI vs AI completes quarterfinal, semifinal and final using no gameplay input', async () => {
  // intent: guard: the normal tick gives both AI sides hits and advances the whole championship
  await openMatchPage();
  assert.ok(await button('watch-ai', 'AI vs AI'));
  await page.click('#watch-ai');
  const start = await snap();
  assert.equal(start.screen, 'play');
  assert.equal(start.mode, 'ai_vs_ai');
  assert.equal(start.round, 1);
  assert.deepEqual(start.completedRounds, []);
  const result = await trace(36000, s => Boolean(s.champion));
  assert.ok([...result.rounds.values()].some(sides => sides.size === 2), 'both opponents struck in the same match');
  assert.ok(result.hadScore, 'actual score changed during hands-free play');
  assert.equal(result.state.completedRounds.length, 3, 'three finished rounds, not a match winner');
  assert.equal(result.state.round, 3);
  assert.ok(typeof result.state.champion === 'string' && result.state.champion.trim(), 'final champion');
  assert.equal(result.state.eliminated, false);
  const visible = await visibleText('body');
  assert.match(visible, /champion|winner|wins/i, 'final result is visible');
  assert.ok(visible.includes(result.state.champion), 'visible result identifies the champion');
  assert.deepEqual(page.errors, []);
});

test('pause button freezes a live AI rally and resumes the world, score and round', async () => {
  // intent: guard: real pause UI freezes the live simulation and re-enables progression
  await openMatchPage();
  await page.click('#watch-ai');
  const rally = await trace(1200, (s, rounds) => rounds.get(s.round)?.size === 2, 12);
  assert.ok([...rally.rounds.values()].some(hitters => hitters.size >= 2), 'a live rally began');
  await page.click('#pause');
  const paused = await snap();
  assert.equal(paused.paused, true);
  const visible = (await visibleText('#status')) + ' ' + (await visibleText('#pause'));
  assert.match(visible, /paus|resume/i, 'pause or resume affordance appears');
  const held = await advance(60);
  for (const key of ['ball', 'players', 'score', 'hits', 'round', 'completedRounds']) {
    assert.deepEqual(held[key], paused[key], key + ' changed while paused');
  }
  await page.click('#pause');
  const resumed = await advance(20);
  assert.equal(resumed.paused, false);
  assert.notDeepEqual(resumed.ball, held.ball, 'actual ball resumes motion');
});

test('menu return and restart clear real match progress and a fresh game is playable', async () => {
  // intent: guard: navigating back and restarting remove completed rounds, score and pause
  await openMatchPage();
  const menu = await snap();
  await page.click('#watch-ai');
  const initial = await snap();
  const played = await trace(24000, s => s.completedRounds.length === 1);
  assert.ok(played.state.completedRounds.length > 0, 'played an entire match before restart');
  await page.click('#restart');
  const reset = await snap();
  assert.equal(reset.screen, 'menu');
  assert.equal(reset.paused, false);
  assert.deepEqual(reset.completedRounds, []);
  assert.deepEqual(reset.score, menu.score);
  assert.equal(reset.champion, null);
  assert.ok(await button('watch-ai', 'AI vs AI'));
  await page.click('#watch-ai');
  const fresh = await snap();
  assert.equal(fresh.round, 1);
  assert.deepEqual(fresh.score, initial.score);
  assert.deepEqual(fresh.completedRounds, []);
  await page.click('#menu');
  assert.equal((await snap()).screen, 'menu');
  assert.ok(await button('play-championship', 'Play Championship'));
  await page.eval(() => document.getElementById('play-championship').focus());
  await page.press('Enter');
  assert.equal((await snap()).screen, 'play');
  assert.equal((await snap()).round, 1);
  assert.deepEqual(page.errors, []);
});
