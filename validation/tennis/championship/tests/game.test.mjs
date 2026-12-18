import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

let page;
const DT = 1 / 60;

// Supply the controller's agreed DOM dependencies without depending on dev-html.
before(async () => {
  page = await openPage({ html: `<!doctype html><meta charset="utf-8">
    <nav><button id="play-championship">Play Championship</button>
    <button id="watch-ai">AI vs AI</button><button id="controls">Controls</button>
    <button id="pause">Pause</button><button id="restart">Restart</button>
    <button id="menu">Menu</button></nav>
    <div id="status"></div><div id="scoreboard"></div><canvas id="game" width="800" height="500"></canvas>
    <script>history.replaceState(null, '', '?test=1');</script>
    <script type="module">
      import * as controller from '/src/game.js';
      controller.init(document.getElementById('game'));
      window.proofController = controller;
    </script>` });
  await page.waitFor(() => Boolean(window.proofController), { timeout: 1800 });
});

after(async () => { if (page) await page.close(); });

const call = (name, ...args) => page.eval((method, values) => {
  const game = window.proofController;
  game[method](...values);
  return game.snapshot();
}, name, args);

const snapshot = () => page.eval(() => window.proofController.snapshot());

function advance(frames) {
  return page.eval((count, dt) => {
    const game = window.proofController;
    for (let i = 0; i < count; ++i) game.step(dt);
    return game.snapshot();
  }, frames, DT);
}

function nearPlayer(players) {
  const values = Array.isArray(players) ? players : Object.values(players);
  const player = values.find(candidate => candidate?.ai === false) ??
    players.player1 ?? players.p1 ?? players.human ?? values[0];
  assert.ok(Number.isFinite(player?.x), 'snapshot identifies the human player on court');
  return player;
}

async function watchEvidence(until = 'champion') {
  const rounds = new Map();
  let state = await snapshot();
  let hadScore = false;
  const chunk = until === 'rally' ? 12 : 120;
  for (let start = 0; start < 36000; start += chunk) {
    const sample = await page.eval((count, dt) => {
      const game = window.proofController;
      let state = game.snapshot();
      const hits = [];
      let scored = false;
      for (let i = 0; i < count; ++i) {
        game.step(dt);
        const next = game.snapshot();
        if (next.hits > state.hits && next.lastHitter != null) hits.push([next.round, next.lastHitter]);
        if (JSON.stringify(next.score) !== JSON.stringify(state.score)) scored = true;
        state = next;
        if (state.champion) break;
      }
      return { state, hits, scored };
    }, chunk, DT);
    state = sample.state;
    hadScore ||= sample.scored;
    for (const [round, side] of sample.hits) {
      const hitters = rounds.get(round) ?? new Set();
      hitters.add(side);
      rounds.set(round, hitters);
    }
    if (state.champion || (until === 'rally' && rounds.get(state.round)?.size === 2)) break;
  }
  return { state, hitters: Array.from(rounds.values(), s => s.size), hadScore };
}

test('controller starts a fresh human championship and returns to menu', async () => {
  // intent: guard: controller state has actual mode, round and reset transitions
  assert.equal((await call('restart')).screen, 'menu');
  const started = await call('startChampionship');
  assert.equal(started.screen, 'play');
  assert.equal(started.mode, 'championship');
  assert.equal(started.round, 1);
  assert.deepEqual(started.completedRounds, []);
  assert.equal(started.champion, null);
  assert.equal((await call('handleInput', 'Escape', true)).screen, 'menu');
});

test('human keyboard input moves the near player and initiates a strike', async () => {
  // intent: guard: directional and swing input affect the real controller tick
  await call('restart');
  const start = await call('startChampionship');
  await call('handleInput', ' ', true);
  await advance(1);
  await call('handleInput', ' ', false);
  const served = await advance(35);
  assert.ok(served.hits > start.hits, 'Space is consumed by an actual serve');
  assert.notDeepEqual(served.ball, start.ball);
  const before = nearPlayer(served.players);
  const direction = before.x > 0 ? 'ArrowLeft' : 'ArrowRight';
  await call('handleInput', direction, true);
  const held = await advance(12);
  await call('handleInput', direction, false);
  const released = await advance(12);
  assert.ok(Math.abs(nearPlayer(held.players).x - before.x) > 0.01, 'held movement changes court position');
  assert.equal(nearPlayer(released.players).x, nearPlayer(held.players).x, 'near player stops after key release');
});

test('a live spectator rally freezes under pause and advances on resume', async () => {
  // intent: guard: pause freezes the production tick when the ball is in play
  await call('restart');
  await call('startAiVsAi');
  const rally = await watchEvidence('rally');
  assert.ok(rally.hitters.includes(2), 'both sides have struck the ball');
  await call('handleInput', 'p', true);
  await call('handleInput', 'p', false);
  const paused = await snapshot();
  assert.equal(paused.paused, true);
  const frozen = await advance(60);
  for (const key of ['ball', 'players', 'score', 'hits', 'round', 'completedRounds']) {
    assert.deepEqual(frozen[key], paused[key], key + ' changed while paused');
  }
  await call('handleInput', 'p', true);
  await call('handleInput', 'p', false);
  const resumed = await advance(20);
  assert.equal(resumed.paused, false);
  assert.notDeepEqual(resumed.ball, frozen.ball, 'real ball motion resumes');
});

test('hands-free matches fill exactly three bracket rounds and name the champion', async () => {
  // intent: guard: two AI sides rally, score and finish the full bracket without shot input
  await call('restart');
  await call('startAiVsAi');
  const { state, hitters, hadScore } = await watchEvidence();
  assert.ok(hitters.includes(2), 'a match records hits from both AI sides');
  assert.ok(hadScore, 'score changes under autonomous play');
  assert.equal(state.completedRounds.length, 3);
  assert.equal(state.round, 3);
  assert.ok(typeof state.champion === 'string' && state.champion.trim(), 'final champion name is recorded');
  assert.equal(state.eliminated, false);
  const reset = await call('restart');
  assert.equal(reset.screen, 'menu');
  assert.equal(reset.paused, false);
  assert.deepEqual(reset.completedRounds, []);
  assert.equal(reset.champion, null);
  const fresh = await call('startAiVsAi');
  assert.equal(fresh.round, 1);
  assert.deepEqual(fresh.completedRounds, []);
});

test('snapshot copies nested live objects and replay is deterministic', async () => {
  // intent: guard: callers cannot mutate the live controller; the same steps produce the same play
  const checked = await page.eval((dt) => {
    const game = window.proofController;
    const run = () => {
      game.restart();
      game.startAiVsAi();
      for (let i = 0; i < 130; i++) game.step(dt);
      return game.snapshot();
    };
    const first = run();
    const second = run();
    const prior = JSON.stringify(second);
    try { second.ball.x += 9000; } catch {} // an immutable copy is also valid
    try { second.completedRounds.push('injected'); } catch {}
    return { first: JSON.stringify(first), prior, after: JSON.stringify(game.snapshot()) };
  }, DT);
  assert.equal(checked.first, checked.prior, 'same initial state and ticks reproduce the same simulation');
  assert.equal(checked.after, checked.prior, 'mutating a snapshot inside the browser cannot mutate live state');
  assert.deepEqual(page.errors, []);
});
