import { createRng, createMatch, tickMatch, getMatchWinner, createTournament, advanceTournament, getTournamentState } from './engine.js';
import { drawCourt, drawPlayer, drawBall, drawScore } from './render.js';

const SEED = 42;
const ROUND_NAMES = ['Quarterfinal', 'Semifinal', 'Final'];
// Championship roster: the human is "You"; three original fictional CPU opponents.
const PLAYER_NAMES = ['You', 'Rex Vance', 'Mira Chen', 'Dante Cole'];
// Spectator roster: no AI may be labelled "You", so the near side gets its own name.
const SPECTATOR_NAMES = ['Skye Marlow', 'Rex Vance', 'Mira Chen', 'Dante Cole'];
const NEAR_COLOR = '#e8d44d'; // gold – always the near (side 0) player
const FAR_COLOR = '#e05050';  // coral – always the far (side 1) player

let canvas = null;
let ctx = null;
let state = null;
let rafId = null;
let lastTime = 0;

function makeState() {
  return {
    screen: 'menu',
    mode: null,
    paused: false,
    tournament: null,
    match: null,
    rng: null,
    input: { moveX: 0, moveZ: 0, swing: false },
    keysDown: {},
    round: 0,
    completedRounds: [],
    champion: null,
    eliminated: false,
    controlsOpen: false,
    testMode: false
  };
}

function startNewMatch(s) {
  const ts = getTournamentState(s.tournament);
  const cm = ts.currentMatch;
  if (!cm) return;
  let p1Desc, p2Desc;
  if (s.mode === 'championship') {
    p1Desc = { name: cm.player1, ai: false, skill: 0.7 };
    p2Desc = { name: cm.player2, ai: true, skill: 0.5 + s.round * 0.1 };
  } else {
    p1Desc = { name: cm.player1, ai: true, skill: 0.65 - s.round * 0.05 };
    p2Desc = { name: cm.player2, ai: true, skill: 0.55 + s.round * 0.05 };
  }
  s.match = createMatch(p1Desc, p2Desc);
  s.input = { moveX: 0, moveZ: 0, swing: false };
  s.keysDown = {};
}

function processMatchEnd(s) {
  const winner = getMatchWinner(s.match);
  if (winner === null) return;
  const ts = getTournamentState(s.tournament);
  const cm = ts.currentMatch;
  if (!cm) return;
  const result = {
    player1: cm.player1,
    player2: cm.player2,
    winner: winner === 0 ? cm.player1 : cm.player2
  };
  // Exact final games counts of the match that just ended.
  const games = [...s.match.games];
  const adv = advanceTournament(s.tournament, result);
  s.completedRounds.push({
    round: s.round,
    player1: result.player1,
    player2: result.player2,
    winner: result.winner,
    games
  });
  s.round = adv.round;
  s.champion = adv.champion;
  s.eliminated = adv.eliminated;
  if (s.champion || s.eliminated) {
    s.screen = 'result';
    s.match = null;
  } else {
    startNewMatch(s);
  }
}

function updateInputFromKeys(s) {
  const kd = s.keysDown;
  s.input.moveX = 0;
  s.input.moveZ = 0;
  if (kd['ArrowLeft']) s.input.moveX = -1;
  if (kd['ArrowRight']) s.input.moveX = 1;
  if (kd['ArrowUp']) s.input.moveZ = 1;
  if (kd['ArrowDown']) s.input.moveZ = -1;
}

export function init(cvs) {
  canvas = cvs;
  ctx = canvas.getContext('2d');
  state = makeState();
  state.testMode = typeof location !== 'undefined' && new URLSearchParams(location.search).get('test') === '1';

  wireButtons();
  wireKeyboard();

  render();

  if (!state.testMode && rafId === null) {
    lastTime = performance.now();
    rafId = requestAnimationFrame(loop);
  }

  if (typeof window !== 'undefined') {
    window.tennis = { step, snapshot };
  }
}

function wireButtons() {
  const btnPlay = document.getElementById('play-championship');
  const btnAi = document.getElementById('watch-ai');
  const btnControls = document.getElementById('controls');
  const btnPause = document.getElementById('pause');
  const btnRestart = document.getElementById('restart');
  const btnMenu = document.getElementById('menu');

  if (btnPlay) btnPlay.addEventListener('click', () => startChampionship());
  if (btnAi) btnAi.addEventListener('click', () => startAiVsAi());
  if (btnControls) btnControls.addEventListener('click', () => showControls());
  if (btnPause) btnPause.addEventListener('click', () => {
    if (state && state.paused) resume(); else pause();
  });
  if (btnRestart) btnRestart.addEventListener('click', () => restart());
  if (btnMenu) btnMenu.addEventListener('click', () => goMenu());
}

function wireKeyboard() {
  if (typeof document === 'undefined') return;
  const playKeys = new Set(['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', ' ']);
  for (const type of ['keydown', 'keyup']) {
    document.addEventListener(type, (event) => {
      const pressed = type === 'keydown';
      if (state.screen === 'play' && playKeys.has(event.key)) event.preventDefault();
      if (pressed && event.repeat && !event.key.startsWith('Arrow')) return;
      handleInput(event.key, pressed);
    });
  }
}

const CONTROLS_TEXT = 'Move: Arrow Keys | Serve/Swing: Space | Pause: P | Restart: R | Menu: Esc. ' +
  'Each match is best of three games. First to two games wins.';

function showControls() {
  state.controlsOpen = !state.controlsOpen;
  render();
}

function updateControls() {
  const button = document.getElementById('controls');
  let panel = document.getElementById('controls-panel');
  if (!panel && state.controlsOpen) {
    panel = document.createElement('p');
    panel.id = 'controls-panel';
    const status = document.getElementById('status');
    if (status) status.insertAdjacentElement('afterend', panel);
    else document.body.appendChild(panel);
  }
  if (panel) {
    if (state.controlsOpen && !/first to (?:two|2)|best[ -]of[ -](?:three|3)/i.test(panel.textContent)) {
      const text = document.createElement('span');
      text.textContent = CONTROLS_TEXT;
      panel.appendChild(text);
    }
    panel.hidden = !state.controlsOpen;
  }
  button?.setAttribute('aria-expanded', String(state.controlsOpen));
  if (panel) button?.setAttribute('aria-controls', panel.id);
}

/** One readable line per completed round: name, both players, outcome and games score. */
function historyLines() {
  return state.completedRounds.map(r => {
    const rn = ROUND_NAMES[r.round] || 'Round ' + (r.round + 1);
    return `${rn}: ${r.player1} vs ${r.player2} – Winner: ${r.winner} (${r.games.join('–')})`;
  });
}

function updateStatus() {
  const statusEl = document.getElementById('status');
  if (!statusEl || !state) return;
  if (state.screen === 'menu') {
    statusEl.textContent = 'Tennis Championship – Select a mode';
  } else if (state.screen === 'play') {
    const rn = ROUND_NAMES[state.round] || 'Round ' + (state.round + 1);
    statusEl.textContent = `${rn}${state.paused ? ' – PAUSED' : ''}`;
  } else if (state.screen === 'result') {
    let msg = '';
    if (state.champion) {
      msg = `Champion: ${state.champion}!`;
    } else if (state.eliminated) {
      msg = 'Eliminated – Better luck next time!';
    }
    if (state.completedRounds.length > 0) {
      msg += '\n' + historyLines().join('\n');
    }
    statusEl.textContent = msg;
  }
}

function pointLabels([left, right]) {
  const points = ['0', '15', '30', '40'];
  if (Math.min(left, right) < 3) return [points[left], points[right]];
  if (left > right) return ['AD', '40'];
  if (right > left) return ['40', 'AD'];
  return ['40', '40'];
}

function updateScoreboard() {
  const sbEl = document.getElementById('scoreboard');
  if (!sbEl || !state) return;
  if (state.match) {
    const m = state.match;
    const [left, right] = pointLabels(m.points);
    const atDeuce = m.points[0] >= 3 && m.points[0] === m.points[1];
    const points = atDeuce ? 'Deuce' : left + '–' + right;
    sbEl.textContent = m.players[0].name + ' vs ' + m.players[1].name + ': ' + points +
      ' | Games: ' + m.games.join('–');
  } else if (state.screen === 'result' && state.completedRounds.length > 0) {
    sbEl.textContent = historyLines().join('\n');
  } else {
    sbEl.textContent = '';
  }
}

function render() {
  if (!ctx || !canvas) return;
  const w = canvas.width;
  const h = canvas.height;
  ctx.clearRect(0, 0, w, h);

  if (state.screen === 'menu') {
    drawMenuScreen(ctx, w, h);
  } else if (state.screen === 'play' && state.match) {
    drawGameScreen(ctx, w, h);
  } else if (state.screen === 'result') {
    drawResultScreen(ctx, w, h);
  }

  updateStatus();
  updateScoreboard();
  updateControls();
}

function drawMenuScreen(c, w, h) {
  c.fillStyle = '#1a3a5c';
  c.fillRect(0, 0, w, h);
  c.fillStyle = '#ffffff';
  c.font = 'bold 28px sans-serif';
  c.textAlign = 'center';
  c.textBaseline = 'middle';
  c.fillText('TENNIS CHAMPIONSHIP', w / 2, h * 0.25);
  c.font = '16px sans-serif';
  c.fillText('Use buttons or press Enter to start', w / 2, h * 0.5);
}

function drawGameScreen(c, w, h) {
  drawCourt(c, w, h);
  const m = state.match;
  const margin = Math.min(w, h) * 0.12;
  const courtW = w - margin * 2;
  const courtH = h - margin * 2;
  const scaleX = courtW / 10.97;
  const scaleZ = courtH / 23.77;

  function toPixel(x, z) {
    return {
      px: margin + (x + 10.97 / 2) * scaleX,
      py: margin + (23.77 - z) * scaleZ
    };
  }

  for (const pl of m._players) {
    const pos = toPixel(pl.x, pl.z);
    // Distinct per-side team colours in every match, AI or human.
    const color = pl.side === 0 ? NEAR_COLOR : FAR_COLOR;
    drawPlayer(c, pos.px, pos.py, color, pl.desc.name);
  }

  const ballPos = toPixel(m.ball.x, m.ball.z);
  drawBall(c, ballPos.px, m.ball.y, ballPos.py);
  drawScore(c, { points: pointLabels(m.points), games: m.games });

  if (state.paused) {
    c.fillStyle = 'rgba(0,0,0,0.5)';
    c.fillRect(0, 0, w, h);
    c.fillStyle = '#ffffff';
    c.font = 'bold 32px sans-serif';
    c.textAlign = 'center';
    c.textBaseline = 'middle';
    c.fillText('PAUSED', w / 2, h / 2);
  }
}

function drawResultScreen(c, w, h) {
  c.fillStyle = '#1a3a5c';
  c.fillRect(0, 0, w, h);
  c.fillStyle = '#ffd700';
  c.font = 'bold 32px sans-serif';
  c.textAlign = 'center';
  c.textBaseline = 'middle';
  if (state.champion) {
    c.fillText('CHAMPION!', w / 2, h * 0.15);
    c.fillStyle = '#ffffff';
    c.font = '24px sans-serif';
    c.fillText(state.champion, w / 2, h * 0.28);
  } else if (state.eliminated) {
    c.fillStyle = '#ff4444';
    c.fillText('ELIMINATED', w / 2, h * 0.15);
    c.fillStyle = '#ffffff';
    c.font = '18px sans-serif';
    c.fillText('Press R to restart or Esc for menu', w / 2, h * 0.28);
  }

  // Full round results stay visible on the result screen.
  if (state.completedRounds.length > 0) {
    c.fillStyle = '#ffffff';
    c.font = '16px sans-serif';
    c.textAlign = 'center';
    c.textBaseline = 'top';
    let y = h * 0.4;
    for (const line of historyLines()) {
      c.fillText(line, w / 2, y);
      y += 24;
    }
  }
}

function loop(timestamp) {
  rafId = null;
  if (state.testMode) return;
  const dt = Math.min((timestamp - lastTime) / 1000, 0.05);
  lastTime = timestamp;
  step(dt);
  rafId = requestAnimationFrame(loop);
}

export function startChampionship() {
  state = makeState();
  state.testMode = typeof location !== 'undefined' && new URLSearchParams(location.search).get('test') === '1';
  state.screen = 'play';
  state.mode = 'championship';
  state.rng = createRng(SEED);
  state.tournament = createTournament(PLAYER_NAMES, { spectator: false });
  state.round = 0;
  startNewMatch(state);
  render();
}

export function startAiVsAi() {
  state = makeState();
  state.testMode = typeof location !== 'undefined' && new URLSearchParams(location.search).get('test') === '1';
  state.screen = 'play';
  state.mode = 'ai_vs_ai';
  state.rng = createRng(SEED);
  state.tournament = createTournament(SPECTATOR_NAMES, { spectator: true });
  state.round = 0;
  startNewMatch(state);
  render();
}

export function pause() {
  if (state && state.screen === 'play') {
    state.paused = true;
    render();
  }
}

export function resume() {
  if (state && state.screen === 'play') {
    state.paused = false;
    render();
  }
}

export function restart() {
  state = makeState();
  state.testMode = typeof location !== 'undefined' && new URLSearchParams(location.search).get('test') === '1';
  render();
  return snapshot();
}

function goMenu() {
  restart();
}

export function handleInput(key, pressed = true) {
  if (!state) return;

  if (pressed) {
    state.keysDown[key] = true;
  } else {
    delete state.keysDown[key];
  }

  // Only act on key-down events for action keys
  if (!pressed) {
    // On key-up, just update movement state from remaining held keys
    updateInputFromKeys(state);
    return;
  }

  if (key === 'Escape') {
    goMenu();
    return;
  }

  if (key === 'r' || key === 'R') {
    restart();
    return;
  }

  if (key === 'p' || key === 'P') {
    if (state.screen === 'play') {
      if (state.paused) resume(); else pause();
    }
    return;
  }

  if (key === ' ') {
    if (state.screen === 'play' && !state.paused && state.match) {
      state.input.swing = true;
    }
    return;
  }

  updateInputFromKeys(state);
}

export function step(dt) {
  if (!state || state.screen !== 'play' || state.paused || !state.match) return;

  if (!state.match.finished) {
    const input = { ...state.input };
    state.input.swing = false;
    tickMatch(state.match, state.rng, dt, input);
  }
  if (state.match.finished) processMatchEnd(state);
  render();
}

export function snapshot() {
  if (!state) return {
    screen: 'menu',
    mode: null,
    round: 0,
    paused: false,
    score: null,
    players: null,
    ball: null,
    hits: 0,
    lastHitter: null,
    completedRounds: [],
    champion: null,
    eliminated: false
  };

  const m = state.match;
  return {
    screen: state.screen,
    mode: state.mode,
    round: state.round + 1,
    paused: state.paused,
    score: m ? { points: [...m.points], games: [...m.games] } : null,
    players: m ? m._players.map(p => ({
      x: p.x,
      z: p.z,
      side: p.side,
      ai: p.desc.ai,
      name: p.desc.name,
      hasHit: p.hasHit,
      swinging: p.swinging
    })) : null,
    ball: m ? { x: m.ball.x, y: m.ball.y, z: m.ball.z, vx: m.ball.vx, vy: m.ball.vy, vz: m.ball.vz } : null,
    hits: m ? m.hitCount : 0,
    lastHitter: m ? m.lastHitter : null,
    completedRounds: state.completedRounds.map(r => ({ ...r, games: [...r.games] })),
    champion: state.champion,
    eliminated: state.eliminated
  };
}
