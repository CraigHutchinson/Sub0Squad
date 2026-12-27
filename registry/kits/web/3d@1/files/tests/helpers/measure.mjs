// Measurements of a running Three.js page: what moves, how fast and how far it turns, what input does to it, what is actually drawn, and what passes
// through what. The page is observed through Three's own `__THREE_DEVTOOLS__` announcements, so the product needs no hooks. Positions are world
// units, angles radians, times milliseconds, shares 0..1. The analyses are pure functions of the sampled frames.
import { openPage } from './browser.mjs';

// Runs in the page before any module: remembers the renderer and what it last drew, and records transforms after each frame while asked to.
const PROBE = `(() => {
  const hub = new EventTarget();
  const probe = { renderer: null, scene: null, camera: null, draw: null, frames: null, info: {} };
  window.__THREE_DEVTOOLS__ = hub;
  window.__measure = probe;
  const euler = (m) => {   // XYZ angles of a world matrix, scale removed
    const sx = Math.hypot(m[0], m[1], m[2]) || 1, sy = Math.hypot(m[4], m[5], m[6]) || 1, sz = Math.hypot(m[8], m[9], m[10]) || 1;
    const r = [m[0] / sx, m[4] / sy, m[8] / sz, m[1] / sx, m[5] / sy, m[9] / sz, m[2] / sx, m[6] / sy, m[10] / sz];
    const yaw = Math.asin(Math.max(-1, Math.min(1, r[2])));
    return Math.abs(r[2]) < 0.9999999 ? [Math.atan2(-r[5], r[8]), yaw, Math.atan2(-r[1], r[0])] : [Math.atan2(r[7], r[4]), yaw, 0];
  };
  const pose = (o) => { const m = o.matrixWorld.elements; return { p: [m[12], m[13], m[14]], r: euler(m) }; };
  // the scene's things, and whatever hangs from a camera (a backdrop often does)
  const subjects = (scene) => scene.children.flatMap((child) => (child.isLight ? [] : child.isCamera ? child.children.filter((c) => !c.isLight) : [child]));
  probe.subjects = subjects;
  const sample = () => {
    const frame = { t: performance.now(), objects: {}, camera: pose(probe.camera) };
    for (const o of subjects(probe.scene)) {
      frame.objects[o.uuid] = pose(o);
      probe.info[o.uuid] = { name: o.name, type: o.type, children: o.children.length };
    }
    probe.frames.push(frame);
  };
  hub.addEventListener('observe', (event) => {
    const r = event.detail;
    if (!r || !r.domElement || typeof r.render !== 'function' || probe.renderer) return;
    probe.renderer = r;
    probe.draw = r.render.bind(r);
    r.render = (scene, camera) => {
      probe.draw(scene, camera);
      if (scene.isScene && !r.getRenderTarget()) { probe.scene = scene; probe.camera = camera; if (probe.frames) sample(); }
    };
  });
})();`;

// In the page: the drawn picture of the current scene, read back at once (no preserved buffer needed).
const PIXELS = `(() => {
  const m = window.__measure;
  return () => {
    m.draw(m.scene, m.camera);
    const gl = m.renderer.getContext(), w = gl.drawingBufferWidth, h = gl.drawingBufferHeight, data = new Uint8Array(w * h * 4);
    gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, data);
    return { w, h, data };
  };
})()`;

/** Opens a page that can be measured: `openPage`'s options; resolves once the page has drawn a frame (or rejects when it never does). */
export async function openMeasured(options = {}) {
  const page = await openPage(options);
  try {
    await page.send('Page.addScriptToEvaluateOnNewDocument', { source: PROBE });
    await page.reload();
    await page.waitFor(() => !!(window.__measure && window.__measure.scene), { timeout: 8000 });
    return page;
  } catch (e) {
    await page.close().catch(() => {});
    throw e;
  }
}

/** Opens a measured page for `fn(page)` and closes it afterwards. */
export async function withMeasured(options, fn) {
  if (typeof options === 'function') [options, fn] = [{}, options];
  const page = await openMeasured(options);
  try { return await fn(page); }
  finally { await page.close().catch(() => {}); }
}

/** `{ frames, info }`: the frames drawn while `during()` runs (or for `during` ms), which kinematics and its like take, and what each object is, by id. */
export async function record(page, during) {
  await page.eval(() => { window.__measure.frames = []; });
  if (typeof during === 'number') await new Promise((r) => setTimeout(r, during));
  else await during();
  return page.eval(() => { const m = window.__measure, frames = m.frames; m.frames = null; return { frames, info: m.info }; });
}

/** What each thing in the scene contributes to the picture: the share of pixels that change when it is hidden. 0: it is not drawn or cannot be seen. */
export async function visibility(page) {
  return page.eval(`(() => {
    const m = window.__measure, read = ${PIXELS}, base = read();
    const differs = (a, b) => { if (!a.w || !a.h) return 0; let n = 0; for (let i = 0; i < a.data.length; i += 4) if (Math.abs(a.data[i] - b.data[i]) + Math.abs(a.data[i + 1] - b.data[i + 1]) + Math.abs(a.data[i + 2] - b.data[i + 2]) > 12) n++; return n / (a.w * a.h); };
    const out = m.subjects(m.scene).map((o) => {
      const was = o.visible; o.visible = false; const without = read(); o.visible = was;
      let points = 0, meshes = 0; o.traverse((c) => { if (c.isPoints) points++; if (c.isMesh) meshes++; });
      return { id: o.uuid, name: o.name, type: o.type, points, meshes, share: differs(base, without) };
    });
    read();
    return out;
  })()`);
}

/** How the picture fills its surface, cell by cell of a `grid` x `grid`: the share of each cell unlike the picture's commonest colour. */
export async function coverage(page, grid = 3) {
  return page.eval(`((grid) => {
    const { w, h, data } = (${PIXELS})(), counts = new Map();
    const canvas = window.__measure.renderer.domElement.getBoundingClientRect();
    const surface = [canvas.width / (innerWidth || 1), canvas.height / (innerHeight || 1)];
    if (!w || !h || !data.length) return { cells: Array.from({ length: grid }, () => Array.from({ length: grid }, () => 0)), surface };
    const key = (i) => ((data[i] >> 4) << 8) | ((data[i + 1] >> 4) << 4) | (data[i + 2] >> 4);
    for (let i = 0; i < data.length; i += 4) counts.set(key(i), (counts.get(key(i)) || 0) + 1);
    const common = [...counts.entries()].sort((a, b) => b[1] - a[1])[0][0];
    const cells = Array.from({ length: grid }, () => Array.from({ length: grid }, () => ({ drawn: 0, all: 0 })));
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const cell = cells[Math.min(grid - 1, Math.floor((h - 1 - y) * grid / h))][Math.min(grid - 1, Math.floor(x * grid / w))];
      cell.all++; if (key((y * w + x) * 4) !== common) cell.drawn++;
    }
    return { cells: cells.map((row) => row.map((c) => c.all ? c.drawn / c.all : 0)), surface };
  })(${Number(grid)})`);
}

/** World boxes of every thing in the scene, how much of each is inside the view, and the surfaces (flat meshes) there are. */
export async function geometry(page) {
  return page.eval(`(() => {
    const m = window.__measure;
    const apply = (e, v) => { const w = e[3] * v[0] + e[7] * v[1] + e[11] * v[2] + e[15]; return [(e[0] * v[0] + e[4] * v[1] + e[8] * v[2] + e[12]) / w, (e[1] * v[0] + e[5] * v[1] + e[9] * v[2] + e[13]) / w, (e[2] * v[0] + e[6] * v[1] + e[10] * v[2] + e[14]) / w, w]; };
    const corners = (mesh) => {
      const g = mesh.geometry; if (!g.boundingBox) g.computeBoundingBox();
      const b = g.boundingBox, out = [];
      for (const x of [b.min.x, b.max.x]) for (const y of [b.min.y, b.max.y]) for (const z of [b.min.z, b.max.z]) out.push(apply(mesh.matrixWorld.elements, [x, y, z]).slice(0, 3));
      return out;
    };
    const box = (points) => ({ min: [0, 1, 2].map((i) => Math.min(...points.map((p) => p[i]))), max: [0, 1, 2].map((i) => Math.max(...points.map((p) => p[i]))) });
    const view = m.camera.matrixWorldInverse.elements, projection = m.camera.projectionMatrix.elements;
    const things = [], surfaces = [];
    for (const o of m.subjects(m.scene)) {
      const points = [];
      o.traverse((c) => {
        if (!c.isMesh || !c.visible) return;
        const own = corners(c), b = box(own);
        points.push(...own);
        const size = [0, 1, 2].map((i) => b.max[i] - b.min[i]);
        const [least, middle] = [...size].sort((x, y) => x - y);
        if (least < 0.02 * middle) surfaces.push({ of: o.uuid, box: b, axis: size.indexOf(least) });   // flat: a floor, wall or ceiling, however long
      });
      if (!points.length) continue;
      const screen = points.map((p) => { const v = apply(view, p); const c = apply(projection, v.slice(0, 3)); return { x: c[0], y: c[1], ahead: v[2] < 0 }; });
      const inView = screen.filter((s) => s.ahead && Math.abs(s.x) <= 1 && Math.abs(s.y) <= 1).length / screen.length;
      things.push({ id: o.uuid, name: o.name, box: box(points), inView });
    }
    return { things, surfaces };
  })()`);
}

/** 3D point-cloud collinearity (largest covariance eigenvalue / trace, in [1/3, 1]): ~0.33 for isotropic 3D scatter, >0.92 for a degenerate 1D line. */
export function pointCollinearity(coords) {
  const n = Math.floor((coords?.length ?? 0) / 3);
  if (n < 4) return 0;
  let mx = 0, my = 0, mz = 0;
  for (let i = 0; i < n; i++) { mx += coords[i * 3]; my += coords[i * 3 + 1]; mz += coords[i * 3 + 2]; }
  mx /= n; my /= n; mz /= n;
  let c00 = 0, c01 = 0, c02 = 0, c11 = 0, c12 = 0, c22 = 0;
  for (let i = 0; i < n; i++) {
    const x = coords[i * 3] - mx, y = coords[i * 3 + 1] - my, z = coords[i * 3 + 2] - mz;
    c00 += x * x; c01 += x * y; c02 += x * z; c11 += y * y; c12 += y * z; c22 += z * z;
  }
  const trace = c00 + c11 + c22;
  if (trace <= 1e-12) return 0;
  let vx = c00 >= c11 && c00 >= c22 ? 1 : 0.3, vy = c11 > c00 && c11 >= c22 ? 1 : 0.4, vz = c22 > c00 && c22 > c11 ? 1 : 0.5;
  for (let it = 0; it < 16; it++) {
    const nx = c00 * vx + c01 * vy + c02 * vz;
    const ny = c01 * vx + c11 * vy + c12 * vz;
    const nz = c02 * vx + c12 * vy + c22 * vz;
    const len = Math.hypot(nx, ny, nz);
    if (len <= 1e-12) break;
    vx = nx / len; vy = ny / len; vz = nz / len;
  }
  const lambda = vx * (c00 * vx + c01 * vy + c02 * vz) + vy * (c01 * vx + c11 * vy + c12 * vz) + vz * (c02 * vx + c12 * vy + c22 * vz);
  return Math.max(0, Math.min(1, lambda / trace));
}

/** Scene geometry craft telemetry: mesh/vertex counts, unsculpted low-poly primitive counts, and worst 3D point-cloud collinearity. */
export async function craft(page) {
  const raw = await page.eval(`(() => {
    const m = window.__measure;
    const PRIMS = new Set(['BoxGeometry', 'SphereGeometry', 'IcosahedronGeometry', 'OctahedronGeometry', 'DodecahedronGeometry', 'TetrahedronGeometry', 'ConeGeometry', 'CylinderGeometry']);
    let totalMeshes = 0, totalVertices = 0, maxMeshVertices = 0, unsculptedPrimitives = 0, pointsCount = 0;
    const clouds = [];
    for (const o of m.subjects(m.scene)) {
      o.traverse((c) => {
        if (c.isMesh && c.visible) {
          totalMeshes++;
          const pos = c.geometry?.attributes?.position;
          const verts = pos?.count ?? 0;
          totalVertices += verts;
          if (verts > maxMeshVertices) maxMeshVertices = verts;
          const type = c.geometry?.type ?? '';
          if (PRIMS.has(type) && verts > 0) {
            if ((type === 'SphereGeometry' || type === 'IcosahedronGeometry' || type === 'OctahedronGeometry' || type === 'DodecahedronGeometry') && pos?.array) {
              const step = Math.max(1, Math.floor(verts / 64));
              let rMin = Infinity, rMax = 0;
              for (let i = 0; i < verts; i += step) {
                const r = Math.hypot(pos.array[i * 3], pos.array[i * 3 + 1], pos.array[i * 3 + 2]);
                if (r < rMin) rMin = r;
                if (r > rMax) rMax = r;
              }
              if (rMax > 0 && (rMax - rMin) / rMax < 0.01) unsculptedPrimitives++;
            } else if (verts <= 64) {
              unsculptedPrimitives++;
            }
          }
        }
        if (c.isPoints && c.visible) {
          pointsCount++;
          const pos = c.geometry?.attributes?.position;
          const count = pos?.count ?? 0;
          if (count >= 4 && pos?.array) {
            const step = Math.max(1, Math.floor(count / 300));
            const sample = [];
            for (let i = 0; i < count; i += step) sample.push(pos.array[i * 3], pos.array[i * 3 + 1], pos.array[i * 3 + 2]);
            clouds.push(sample);
          }
        }
      });
    }
    return { totalMeshes, totalVertices, maxMeshVertices, unsculptedPrimitives, pointsCount, clouds };
  })()`);
  let starCollinearity = 0;
  for (const sample of raw.clouds ?? []) starCollinearity = Math.max(starCollinearity, pointCollinearity(sample));
  return { totalMeshes: raw.totalMeshes, totalVertices: raw.totalVertices, maxMeshVertices: raw.maxMeshVertices,
    unsculptedPrimitives: raw.unsculptedPrimitives, pointsCount: raw.pointsCount, starCollinearity: Number(starCollinearity.toFixed(3)) };
}

// ---- analyses of sampled frames (pure) ----

const sub = (a, b) => a.map((v, i) => v - b[i]);
const length = (v) => Math.hypot(...v);
const turn = (a) => Math.atan2(Math.sin(a), Math.cos(a));

/** Per object over the frames: net displacement, path length, peak speed (units/s), peak and final roll, pitch and yaw relative to the first frame. */
export function kinematics(frames) {
  const out = {};
  if (frames.length < 2) return out;
  for (const id of Object.keys(frames[0].objects)) {
    const track = frames.filter((f) => f.objects[id]).map((f) => ({ t: f.t, ...f.objects[id] }));
    let path = 0, peakSpeed = 0;
    const peak = [0, 0, 0];
    for (let i = 1; i < track.length; i++) {
      const step = length(sub(track[i].p, track[i - 1].p));
      path += step;
      const dt = (track[i].t - track[i - 1].t) / 1000;
      if (dt > 0.004) peakSpeed = Math.max(peakSpeed, step / dt);
      for (let k = 0; k < 3; k++) { const d = turn(track[i].r[k] - track[0].r[k]); if (Math.abs(d) > Math.abs(peak[k])) peak[k] = d; }
    }
    const last = track[track.length - 1];
    out[id] = { displacement: sub(last.p, track[0].p), path, peakSpeed, peakTurn: peak, finalTurn: [0, 1, 2].map((k) => turn(last.r[k] - track[0].r[k])) };
  }
  return out;
}

/** The thing input controls: the one whose movement with input differs most from its movement without it over the same time. Null when nothing differs. */
export function controlled(idle, driven) {
  const still = kinematics(idle), moved = kinematics(driven);
  let best = null;
  for (const [id, m] of Object.entries(moved)) {
    if (!(id in still)) continue;   // a newly spawned object (projectile, asteroid) was not in the idle sample
    const base = still[id];
    const effect = sub(m.displacement, base.displacement);
    if (length(effect) > 0.05 && (!best || length(effect) > length(best.effect))) best = { id, effect };
  }
  return best;
}

/** Milliseconds after the first frame until the object stays within `tolerance` of where it ends: how long it takes to settle once input stops. */
export function settleTime(frames, id, tolerance = 0.05) {
  const track = frames.filter((f) => f.objects[id]);
  if (!track.length) return null;
  const end = track[track.length - 1].objects[id].p;
  let settled = 0;
  for (let i = track.length - 1; i >= 0; i--) if (length(sub(track[i].objects[id].p, end)) > tolerance) { settled = track[Math.min(i + 1, track.length - 1)].t - track[0].t; break; }
  return settled;
}

/** How far the box of thing `id` reaches beyond each surface it crosses (world units): 0 entries means it passes through nothing. */
export function penetrations(shape, id) {
  const thing = shape.things.find((t) => t.id === id);
  if (!thing) return [];
  const out = [];
  for (const s of shape.surfaces) {
    if (s.of === id) continue;
    const overlap = [0, 1, 2].map((i) => Math.min(thing.box.max[i], s.box.max[i]) - Math.max(thing.box.min[i], s.box.min[i]));
    if (overlap.some((o, i) => i !== s.axis && o <= 0)) continue;
    const at = (s.box.min[s.axis] + s.box.max[s.axis]) / 2;
    const depth = Math.min(thing.box.max[s.axis] - at, at - thing.box.min[s.axis]);
    if (depth > 0.01) out.push({ surface: s.of, axis: s.axis, depth });
  }
  return out;
}

// ---- findings ----

const finding = (kind, severity, message, data = {}) => ({ kind, severity, message, data });

/** Faults that need no project knowledge: a drawable thing that changes no pixel, part of the surface never used, the controlled thing passing
    through a surface, outside the view, or not coming back to level and rest after input. `m` holds what `inspect` measured. */
export function judge(m) {
  const out = [];
  for (const v of m.visibility ?? [])
    if (v.meshes + v.points > 0 && v.share < 0.0001)
      out.push(finding('invisible', 'major', `${v.name || v.type} (${v.meshes} meshes, ${v.points} point sets) changes no pixel: it is in the scene and cannot be seen`, v));
  if (m.surface && (m.surface[0] < 0.98 || m.surface[1] < 0.98))
    out.push(finding('surface', 'major', `the canvas covers ${Math.round(100 * m.surface[0])}% x ${Math.round(100 * m.surface[1])}% of the window`, { surface: m.surface }));
  if (m.subject) {
    for (const p of m.subject.penetrations) out.push(finding('penetration', 'major', `the controlled thing reaches ${p.depth.toFixed(2)} units through a surface (axis ${'xyz'[p.axis]})`, p));
    if (m.subject.inView < 0.5) out.push(finding('out-of-view', 'major', `only ${Math.round(100 * m.subject.inView)}% of the controlled thing is in view at the limit of its travel`, {}));
    const level = Math.max(...m.subject.restTurn.map(Math.abs));
    if (level > 0.09) out.push(finding('not-level', 'minor', `${Math.round(level * 57.3)} degrees of turn remain after input stops`, {}));
  }
  if (m.craft && m.craft.pointsCount > 0 && m.craft.starCollinearity > 0.92)
    out.push(finding('collinear-points', 'minor', `point cloud / starfield is nearly collinear (linearity ${m.craft.starCollinearity}): distribute points across 3D volume`, m.craft));
  return out;
}

/** Declared expectations over the measurements: `{ path: 'subject.peakSpeed', min, max, of: 'the request words' }`. A value that was not measured fails. */
export function expect(measured, expectations) {
  return expectations.flatMap((e) => {
    const value = e.path.split('.').reduce((v, key) => v?.[key], measured);
    const ok = typeof value === 'number' && (e.min === undefined || value >= e.min) && (e.max === undefined || value <= e.max);
    return ok ? [] : [finding('expectation', 'major', `${e.of ?? e.path}: measured ${value === undefined ? 'nothing' : value}, wanted ${e.min ?? '-inf'} to ${e.max ?? 'inf'}`, e)];
  });
}

/** Measures a running page from end to end: what is drawn, then what input does. `start` puts the page into its running state; `keys` are the held
    keys tried as input (the one with the largest effect is measured). Returns the measurements and the findings `judge` draws from them. */
export async function inspect(page, { start, keys = ['ArrowRight', 'ArrowLeft', 'ArrowUp', 'ArrowDown'], holdMs = 900, restMs = 3000 } = {}) {
  const wait = (ms) => new Promise((r) => setTimeout(r, ms));
  await wait(500);
  if (start) await start(page);
  await wait(1200);
  const cov = await coverage(page);
  const measured = { visibility: await visibility(page), coverage: cov.cells, surface: cov.surface, craft: await craft(page), subject: null };
  const idle = await record(page, holdMs);   // before any input: the pose that counts as level and at rest
  let best = null;
  const worked = [];
  for (const key of keys) {
    const driven = await record(page, () => page.hold(key, holdMs));
    const hit = controlled(idle.frames, driven.frames);
    if (hit) worked.push(key);
    if (hit && (!best || Math.hypot(...hit.effect) > Math.hypot(...best.hit.effect))) best = { key, driven, hit };
    await wait(holdMs);
  }
  if (best) {
    const { id } = best.hit;
    const driven = await record(page, () => page.hold(best.key, holdMs));
    const rest = await record(page, restMs);
    const moved = kinematics(driven.frames)[id] ?? kinematics(best.driven.frames)[id] ?? { peakSpeed: 0, peakTurn: [0, 0, 0] };
    // every direction that moves it, held to the limit of its travel: the deepest reach through each surface and the worst view of it
    const deepest = new Map();
    let inView = 1;
    for (const key of worked) {
      await page.hold(key, 4 * holdMs);
      const shape = await geometry(page);
      for (const p of penetrations(shape, id)) if (p.depth > (deepest.get(p.surface + p.axis)?.depth ?? 0)) deepest.set(p.surface + p.axis, { ...p, key });
      inView = Math.min(inView, shape.things.find((t) => t.id === id)?.inView ?? 0);
    }
    const restFrames = [...(idle.frames[0] ? [idle.frames[0]] : []), ...rest.frames];
    const restTurn = kinematics(restFrames)[id]?.finalTurn ?? [0, 0, 0];
    measured.subject = { key: best.key, name: driven.info[id]?.name ?? '', effect: best.hit.effect, peakSpeed: moved.peakSpeed, peakTurn: moved.peakTurn,
      settleMs: settleTime(rest.frames, id), restTurn,
      penetrations: [...deepest.values()], inView };
  }
  return { schema: 'measure-1', measured, findings: judge(measured) };
}
