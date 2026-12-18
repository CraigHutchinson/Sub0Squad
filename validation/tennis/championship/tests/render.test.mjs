import { test } from 'node:test';
import assert from 'node:assert/strict';
import { drawCourt, drawPlayer, drawBall, drawScore } from '../src/render.js';

function canvas() {
  const calls = [];
  const gradient = { addColorStop: (position, colour) => calls.push(['colour', colour]) };
  const ctx = new Proxy({ canvas: { width: 800, height: 520 } }, {
    get(target, key) {
      if (key in target) return target[key];
      if (key === 'measureText') return text => ({ width: String(text).length * 8 });
      if (key === 'createLinearGradient' || key === 'createRadialGradient') return () => gradient;
      return (...args) => calls.push([key, ...args]);
    },
    set(target, key, value) {
      if (key === 'fillStyle' || key === 'strokeStyle') calls.push(['colour', value]);
      target[key] = value;
      return true;
    },
  });
  return { ctx, calls };
}

function painted(calls) {
  return calls.filter(([name]) => ['fill', 'stroke', 'fillRect', 'strokeRect', 'drawImage'].includes(name));
}

function blue(colour) {
  if (typeof colour !== 'string') return false;
  if (/blue|navy|cyan|steelblue/i.test(colour)) return true;
  const hue = /^hsla?\(\s*(\d+)/i.exec(colour);
  if (hue) return Number(hue[1]) >= 185 && Number(hue[1]) <= 265;
  const hex = /^#([0-9a-f]{3}|[0-9a-f]{6})$/i.exec(colour);
  const channels = hex
    ? hex[1].length === 3 ? [...hex[1]].map((c) => parseInt(c + c, 16)) : hex[1].match(/../g).map((c) => parseInt(c, 16))
    : colour.match(/^rgba?\(\s*(\d+)[, ]+\s*(\d+)[, ]+\s*(\d+)/i)?.slice(1).map(Number);
  return Boolean(channels && channels[2] > channels[0] + 12 && channels[2] > channels[1] + 5);
}

test('the hard court paints blue and contrasts its playing lines', () => {
  // intent: guard: the court's blue surface and line work are actually drawn
  const { ctx, calls } = canvas();
  drawCourt(ctx, 800, 520);
  const colours = calls.filter(([name]) => name === 'colour').map(([, colour]) => colour);
  assert.ok(colours.some(blue), 'court uses a blue paint');
  assert.ok(new Set(colours).size >= 2, 'lines or surrounds contrast with the surface');
  assert.ok(painted(calls).length >= 2, 'distinct surface and court markings get drawn');
});

test('players and ball are painted, and their draw calls depend on position', () => {
  // intent: guard: the player and ball renderers project different match states
  function trace(draw, ...args) {
    const { ctx, calls } = canvas();
    draw(ctx, ...args);
    assert.ok(painted(calls).length, 'entity did not paint');
    return calls;
  }
  assert.notDeepEqual(trace(drawPlayer, -2, 3, '#ff9933', 'North'),
    trace(drawPlayer, 1.5, 18, '#ff9933', 'North'));
  assert.notDeepEqual(trace(drawBall, -1, 0.05, 7), trace(drawBall, 1, 0.05, 15));
  assert.notDeepEqual(trace(drawBall, -1, 0.05, 7), trace(drawBall, -1, 1.1, 7));
});

test('score display uses the provided match score', () => {
  // intent: guard: updated games or points appear in rendered score text
  function text(points, games) {
    const { ctx, calls } = canvas();
    drawScore(ctx, { points, games });
    const lines = calls.filter(([name]) => name === 'fillText' || name === 'strokeText').map(([, label]) => String(label));
    assert.ok(lines.length, 'score renderer did not draw text');
    return lines;
  }
  assert.notDeepEqual(text([0, 0], [0, 0]), text([2, 1], [1, 0]));
});
