// Incremental light field. Same model as the original one-time bake (every troffer a downward
// Lambertian emitter, visibility solved in 2D because every partition is full height), but kept
// in memory so that a change to a few regions only re-solves the area its light can reach.
// A patch is computed off to the side (time-sliced) and applied atomically; the previous light
// stays available so the renderer can cross-fade instead of popping.
import * as THREE from 'three';
import { CEIL, HALF, Rect } from './layout';
import type { Fixture } from './lighting';

const RADIUS = 9.5;
const NRAYS = 384;
const OCC_RES = 0.1;
const OCC_N = Math.round((2 * HALF) / OCC_RES) + 2;
export const MAP_RES = 0.25;
export const MAP_N = Math.round((2 * HALF) / MAP_RES);
const BN = MAP_N / 2;
const BOUNCE_K = 0.975;

export interface LightView {
  direct(px: number, py: number, pz: number, nx: number, ny: number, nz: number): number;
  last: { warm: number; flick: number; slot: number };
}

const fkey = (f: Fixture) => `${f.x.toFixed(3)},${f.z.toFixed(3)},${f.alongX ? 1 : 0}`;
interface Win { i0: number; j0: number; i1: number; j1: number } // inclusive texel window

function texWin(r: Rect, res: number, n: number): Win {
  return {
    i0: Math.max(0, Math.floor((r.x0 + HALF) / res)), j0: Math.max(0, Math.floor((r.z0 + HALF) / res)),
    i1: Math.min(n - 1, Math.floor((r.x1 + HALF) / res)), j1: Math.min(n - 1, Math.floor((r.z1 + HALF) / res)),
  };
}
const grow = (r: Rect, m: number): Rect => ({ x0: r.x0 - m, z0: r.z0 - m, x1: r.x1 + m, z1: r.z1 + m });
const rectDist = (r: Rect, x: number, z: number) => Math.hypot(Math.max(r.x0 - x, 0, x - r.x1), Math.max(r.z0 - z, 0, z - r.z1));

function rasterRect(occ: Uint8Array, r: Rect, v: number, clip?: Rect) {
  let { x0, z0, x1, z1 } = r;
  if (clip) { x0 = Math.max(x0, clip.x0); z0 = Math.max(z0, clip.z0); x1 = Math.min(x1, clip.x1); z1 = Math.min(z1, clip.z1); if (x1 < x0 || z1 < z0) return; }
  const i0 = Math.max(0, Math.floor((x0 + HALF) / OCC_RES)), i1 = Math.min(OCC_N - 1, Math.floor((x1 + HALF) / OCC_RES));
  const j0 = Math.max(0, Math.floor((z0 + HALF) / OCC_RES)), j1 = Math.min(OCC_N - 1, Math.floor((z1 + HALF) / OCC_RES));
  for (let j = j0; j <= j1; j++) occ.fill(v, j * OCC_N + i0, j * OCC_N + i1 + 1);
}
const INFLATE = 0.03;
const occAtFn = (occ: Uint8Array) => (x: number, z: number) => {
  const i = Math.floor((x + HALF) / OCC_RES), j = Math.floor((z + HALF) / OCC_RES);
  if (i < 0 || j < 0 || i >= OCC_N || j >= OCC_N) return 1;
  return occ[j * OCC_N + i];
};

function solveVis(f: Fixture, occAt: (x: number, z: number) => number): Float32Array {
  const v = new Float32Array(2 * NRAYS);
  for (let o = 0; o < 2; o++) {
    const off = o === 0 ? -0.35 : 0.35;
    const ox = f.x + (f.alongX ? off : 0), oz = f.z + (f.alongX ? 0 : off);
    for (let k = 0; k < NRAYS; k++) {
      const a = (k / NRAYS) * Math.PI * 2;
      const dx = Math.cos(a), dz = Math.sin(a);
      let t = 0.05;
      while (t < RADIUS && !occAt(ox + dx * t, oz + dz * t)) t += 0.07;
      v[o * NRAYS + k] = t;
    }
  }
  return v;
}

/** Light evaluation for a set of fixtures with solved visibility. */
export function makeView(fixtures: Fixture[], vis: Map<string, Float32Array>): LightView {
  const lit = fixtures.filter((f) => !f.off && f.intensity > 0);
  const tabs = lit.map((f) => vis.get(fkey(f))!);
  const CELL = 4;
  const GN = Math.ceil((2 * HALF) / CELL);
  const buckets: number[][] = Array.from({ length: GN * GN }, () => []);
  lit.forEach((f, i) => {
    const ci = Math.min(GN - 1, Math.max(0, Math.floor((f.x + HALF) / CELL))), cj = Math.min(GN - 1, Math.max(0, Math.floor((f.z + HALF) / CELL)));
    buckets[cj * GN + ci].push(i);
  });
  const span = Math.ceil(RADIUS / CELL);
  const visible = (fi: number, o: number, x: number, z: number) => {
    const f = lit[fi];
    const off = o === 0 ? -0.35 : 0.35;
    const ox = f.x + (f.alongX ? off : 0), oz = f.z + (f.alongX ? 0 : off);
    const dx = x - ox, dz = z - oz;
    const d = Math.hypot(dx, dz);
    let a = Math.atan2(dz, dx);
    if (a < 0) a += Math.PI * 2;
    const fk = (a / (Math.PI * 2)) * NRAYS;
    const k0 = Math.floor(fk) % NRAYS, k1 = (k0 + 1) % NRAYS;
    const t = tabs[fi];
    const hit = Math.min(t[o * NRAYS + k0], t[o * NRAYS + k1]);
    return d < hit + 0.1 ? 1 : 0;
  };
  const last = { warm: 0, flick: 0, slot: -1 };
  const soft = 0.15;
  const direct = (px: number, py: number, pz: number, nx: number, ny: number, nz: number) => {
    const ci = Math.floor((px + HALF) / CELL), cj = Math.floor((pz + HALF) / CELL);
    let e = 0, ew = 0, fl = 0, fs = -1;
    for (let j = Math.max(0, cj - span); j <= Math.min(GN - 1, cj + span); j++)
      for (let i = Math.max(0, ci - span); i <= Math.min(GN - 1, ci + span); i++)
        for (const fi of buckets[j * GN + i]) {
          const f = lit[fi];
          const dx = f.x - px, dz = f.z - pz, dy = CEIL - 0.01 - py;
          const r2 = dx * dx + dz * dz + dy * dy + soft;
          if (r2 > RADIUS * RADIUS) continue;
          const rr = Math.sqrt(r2);
          const cosR = (nx * dx + ny * dy + nz * dz) / rr;
          if (cosR <= 0) continue;
          const cosE = Math.pow(Math.max(0, dy / rr), 0.62);
          const v = 0.5 * (visible(fi, 0, px, pz) + visible(fi, 1, px, pz));
          if (v === 0) continue;
          const c = (f.intensity * cosE * cosR) / r2 * v;
          e += c;
          ew += c * f.warmth;
          if (f.flicker >= 0 && c > fl) { fl = c; fs = f.flicker; }
        }
    last.warm = e > 1e-6 ? ew / e : 0.5;
    last.flick = fl;
    last.slot = fs;
    return e;
  };
  return { direct, last };
}

export interface LightPatch {
  occ: Uint8Array;
  fixtures: Fixture[];
  vis: Map<string, Float32Array>;
  view: LightView;
  /** world area whose light changed (vertex light must be re-evaluated inside it) */
  area: Rect;
  w: Win; R: Float32Array; W: Float32Array; FL: Float32Array; FS: Float32Array; SOL: Uint8Array;
  bw: Win; B: Float32Array;
  dw: Win; D: Float32Array;
  full: boolean;
}

export class LightField {
  occ = new Uint8Array(OCC_N * OCC_N);
  fixtures: Fixture[] = [];
  vis = new Map<string, Float32Array>();
  R = new Float32Array(MAP_N * MAP_N);
  W = new Float32Array(MAP_N * MAP_N);
  FL = new Float32Array(MAP_N * MAP_N);
  FS = new Float32Array(MAP_N * MAP_N);
  SOL = new Uint8Array(MAP_N * MAP_N);
  B = new Float32Array(BN * BN);
  D = new Float32Array(MAP_N * MAP_N).fill(1);
  view: LightView;
  /** the view before the latest change (what texels still fading toward `view` started from) */
  prevView: LightView;
  /** current and previous light maps, flicker map */
  texture: THREE.DataTexture;
  prev: THREE.DataTexture;
  flickTexture: THREE.DataTexture;
  /**
   * Per texel: when its latest change started and how long its cross-fade lasts (s). Every change
   * fades only where it changed, on its own clock, so changes never wait for one another and two
   * of them overlapping in place and time continue from what was on screen, not from a snapshot.
   */
  fadeTexture: THREE.DataTexture;
  /** time the last texel fade ends */
  fadeEnd = 0;
  /** bounce iterations used by the last patch (performance figures) */
  lastIters = 0;

  constructor(solids: Rect[], fixtures: Fixture[]) {
    const mk = (filter: THREE.MagnificationTextureFilter) => {
      const t = new THREE.DataTexture(new Uint16Array(MAP_N * MAP_N * 4), MAP_N, MAP_N, THREE.RGBAFormat, THREE.HalfFloatType);
      t.magFilter = filter;
      t.minFilter = filter === THREE.LinearFilter ? THREE.LinearFilter : THREE.NearestFilter;
      t.wrapS = t.wrapT = THREE.ClampToEdgeWrapping;
      return t;
    };
    this.texture = mk(THREE.LinearFilter);
    this.prev = mk(THREE.LinearFilter);
    this.flickTexture = mk(THREE.NearestFilter);
    this.fadeTexture = new THREE.DataTexture(new Float32Array(MAP_N * MAP_N * 2), MAP_N, MAP_N, THREE.RGFormat, THREE.FloatType);
    this.fadeTexture.magFilter = this.fadeTexture.minFilter = THREE.NearestFilter;
    this.fadeTexture.needsUpdate = true;
    this.view = makeView([], this.vis);
    this.prevView = this.view;
    const it = this.patch(solids, fixtures, null);
    let s = it.next();
    while (!s.done) s = it.next();
    this.apply(s.value, 0, 0);
  }

  /** Fade progress (eased, 0..1) of the texel under (x, z) at time `now`. */
  fadeAt(x: number, z: number, now: number): number {
    const i = Math.min(MAP_N - 1, Math.max(0, Math.floor((x + HALF) / MAP_RES))), j = Math.min(MAP_N - 1, Math.max(0, Math.floor((z + HALF) / MAP_RES)));
    const f = this.fadeTexture.image.data as unknown as Float32Array;
    const t0 = f[(j * MAP_N + i) * 2], dur = f[(j * MAP_N + i) * 2 + 1];
    if (dur <= 0) return 1;
    const u = Math.min(1, Math.max(0, (now - t0) / dur));
    return u * u * (3 - 2 * u);
  }

  /** The light as it is on screen at `now` (between the previous and the current view where fading). */
  displayed(now: number): LightView {
    if (now >= this.fadeEnd) return this.view;
    const prev = this.prevView, cur = this.view;
    const last = { warm: 0.5, flick: 0, slot: -1 };
    return {
      last,
      direct: (px, py, pz, nx, ny, nz) => {
        const k = this.fadeAt(px, pz, now);
        const b = cur.direct(px, py, pz, nx, ny, nz);
        Object.assign(last, cur.last);
        if (k >= 1) return b;
        const a = prev.direct(px, py, pz, nx, ny, nz);
        last.warm = prev.last.warm + (last.warm - prev.last.warm) * k;
        return a + (b - a) * k;
      },
    };
  }

  /**
   * Solve the light for a prospective world (all solids, all fixtures) whose changes are confined
   * to `dirty` (null = everything). Yields regularly so the caller can spread the work over frames.
   */
  *patch(solids: Rect[], fixtures: Fixture[], dirty: Rect[] | null, occChanged = true): Generator<void, LightPatch> {
    const full = dirty === null;
    const all: Rect = { x0: -HALF, z0: -HALF, x1: HALF, z1: HALF };
    const box = full ? all : dirty!.reduce((a, b) => ({ x0: Math.min(a.x0, b.x0), z0: Math.min(a.z0, b.z0), x1: Math.max(a.x1, b.x1), z1: Math.max(a.z1, b.z1) }));
    // occupancy
    const occ = full ? new Uint8Array(OCC_N * OCC_N) : this.occ.slice();
    if (occChanged) {
      if (full) for (const s of solids) rasterRect(occ, grow(s, INFLATE), 1);
      else for (const d of dirty!) {
        const win = grow(d, 0.4);
        rasterRect(occ, win, 0);
        for (const s of solids) if (s.x1 + INFLATE >= win.x0 && s.x0 - INFLATE <= win.x1 && s.z1 + INFLATE >= win.z0 && s.z0 - INFLATE <= win.z1) rasterRect(occ, grow(s, INFLATE), 1, win);
      }
    }
    const occAt = occAtFn(occ);
    yield;
    // visibility: re-solve only fixtures whose rays can reach a changed area
    const vis = new Map<string, Float32Array>();
    let n = 0;
    for (const f of fixtures) {
      if (f.off || f.intensity <= 0) continue;
      const k = fkey(f);
      if (vis.has(k)) continue;
      const old = this.vis.get(k);
      const touched = full || (occChanged && dirty!.some((d) => rectDist(grow(d, 0.4), f.x, f.z) < RADIUS + 0.8));
      vis.set(k, old && !touched ? old : solveVis(f, occAt));
      if (++n % 6 === 0) yield;
    }
    const view = makeView(fixtures, vis);
    // floor direct light and flicker map over the area the change can light
    const area = full ? all : grow(box, RADIUS + 0.6);
    const w = texWin(grow(area, MAP_RES), MAP_RES, MAP_N);
    const ww = w.i1 - w.i0 + 1, wh = w.j1 - w.j0 + 1;
    const R = new Float32Array(ww * wh), W = new Float32Array(ww * wh), FL = new Float32Array(ww * wh), FS = new Float32Array(ww * wh), SOL = new Uint8Array(ww * wh);
    for (let j = 0; j < wh; j++) {
      const z = -HALF + (w.j0 + j + 0.5) * MAP_RES;
      for (let i = 0; i < ww; i++) {
        const x = -HALF + (w.i0 + i + 0.5) * MAP_RES;
        const id = j * ww + i;
        R[id] = view.direct(x, 0, z, 0, 1, 0);
        W[id] = view.last.warm;
        FL[id] = view.last.flick;
        FS[id] = view.last.slot + 1;
        SOL[id] = occAt(x, z);
      }
      if (j % 12 === 11) yield;
    }
    dilate(R, SOL, ww, wh);
    // bounce: occlusion-aware diffusion, warm-started from the current solution; the ring of the
    // window is held at its current value so the patch blends into what surrounds it
    const bArea = full ? all : grow(area, 5);
    const bw = texWin(bArea, MAP_RES * 2, BN);
    const bww = bw.i1 - bw.i0 + 1, bwh = bw.j1 - bw.j0 + 1;
    const src = new Float32Array(bww * bwh), blk = new Uint8Array(bww * bwh);
    const fixed = new Uint8Array(bww * bwh);
    let B = new Float32Array(bww * bwh), B2 = new Float32Array(bww * bwh);
    const Rat = (ti: number, tj: number) => (ti >= w.i0 && ti <= w.i1 && tj >= w.j0 && tj <= w.j1 ? R[(tj - w.j0) * ww + (ti - w.i0)] : this.R[tj * MAP_N + ti]);
    const Sat = (ti: number, tj: number) => (ti >= w.i0 && ti <= w.i1 && tj >= w.j0 && tj <= w.j1 ? SOL[(tj - w.j0) * ww + (ti - w.i0)] : this.SOL[tj * MAP_N + ti]);
    for (let j = 0; j < bwh; j++)
      for (let i = 0; i < bww; i++) {
        const gi = bw.i0 + i, gj = bw.j0 + j;
        const ti = 2 * gi, tj = 2 * gj;
        const id = j * bww + i;
        src[id] = 0.25 * (Rat(ti, tj) + Rat(ti + 1, tj) + Rat(ti, tj + 1) + Rat(ti + 1, tj + 1));
        const s00 = Sat(ti, tj), s11 = Sat(ti + 1, tj + 1);
        blk[id] = s00 & Sat(ti + 1, tj) & Sat(ti, tj + 1) & s11 ? 1 : s00 | s11;
        B[id] = full ? 0 : this.B[gj * BN + gi];
        if (!full && (i === 0 || j === 0 || i === bww - 1 || j === bwh - 1) && gi > 0 && gj > 0 && gi < BN - 1 && gj < BN - 1) fixed[id] = 1;
      }
    const iters = full ? 260 : 140;
    // warm-started from the current solution, a local change usually settles well before the cap
    let delta = 0;
    for (let it = 0; it < iters; it++) {
      const check = !full && it >= 30 && it % 10 === 9;
      if (check) delta = 0;
      for (let j = 0; j < bwh; j++)
        for (let i = 0; i < bww; i++) {
          const id = j * bww + i;
          if (fixed[id]) { B2[id] = B[id]; continue; }
          if (blk[id]) { B2[id] = 0; continue; }
          let s = 0, c = 0;
          if (i > 0 && !blk[id - 1]) { s += B[id - 1]; c++; }
          if (i < bww - 1 && !blk[id + 1]) { s += B[id + 1]; c++; }
          if (j > 0 && !blk[id - bww]) { s += B[id - bww]; c++; }
          if (j < bwh - 1 && !blk[id + bww]) { s += B[id + bww]; c++; }
          B2[id] = src[id] * (1 - BOUNCE_K) + (c ? (BOUNCE_K * s) / c : 0);
          if (check) delta = Math.max(delta, Math.abs(B2[id] - B[id]));
        }
      [B, B2] = [B2, B];
      if (check && delta < 2e-5) { this.lastIters = it + 1; break; }
      this.lastIters = it + 1;
      if (it % 20 === 19) yield;
    }
    dilate(B, blk, bww, bwh, fixed);
    // distance to the nearest solid face (only where geometry changed)
    const dArea = full ? all : grow(box, 1.3);
    const dw = texWin(dArea, MAP_RES, MAP_N);
    const dww = dw.i1 - dw.i0 + 1, dwh = dw.j1 - dw.j0 + 1;
    const D = new Float32Array(dww * dwh).fill(1);
    if (occChanged || full) {
      const near = solids.filter((s) => s.x1 > dArea.x0 - 1 && s.x0 < dArea.x1 + 1 && s.z1 > dArea.z0 - 1 && s.z0 < dArea.z1 + 1);
      const DC = 2, DN = Math.ceil((2 * HALF) / DC);
      const sb: number[][] = Array.from({ length: DN * DN }, () => []);
      near.forEach((s, si) => {
        for (let j = Math.max(0, Math.floor((s.z0 - 1 + HALF) / DC)); j <= Math.min(DN - 1, Math.floor((s.z1 + 1 + HALF) / DC)); j++)
          for (let i = Math.max(0, Math.floor((s.x0 - 1 + HALF) / DC)); i <= Math.min(DN - 1, Math.floor((s.x1 + 1 + HALF) / DC)); i++) sb[j * DN + i].push(si);
      });
      for (let j = 0; j < dwh; j++) {
        const z = -HALF + (dw.j0 + j + 0.5) * MAP_RES;
        for (let i = 0; i < dww; i++) {
          const x = -HALF + (dw.i0 + i + 0.5) * MAP_RES;
          let best = 1;
          for (const si of sb[Math.min(DN - 1, Math.floor((z + HALF) / DC)) * DN + Math.min(DN - 1, Math.floor((x + HALF) / DC))]) {
            const s = near[si];
            best = Math.min(best, Math.hypot(Math.max(s.x0 - x, 0, x - s.x1), Math.max(s.z0 - z, 0, z - s.z1)));
          }
          D[j * dww + i] = best;
        }
        if (j % 40 === 39) yield;
      }
    } else for (let j = 0; j < dwh; j++) for (let i = 0; i < dww; i++) D[j * dww + i] = this.D[(dw.j0 + j) * MAP_N + dw.i0 + i];
    return { occ, fixtures, vis, view, area, w, R, W, FL, FS, SOL, bw, B, dw, D, full };
  }

  /**
   * Make a patch current, cross-fading the texels it changes over `dur` seconds from `now`
   * (0 = at once). Each changed texel fades from what it shows at `now`.
   */
  apply(p: LightPatch, dur: number, now: number) {
    this.occ = p.occ;
    this.fixtures = p.fixtures;
    this.vis = p.vis;
    this.prevView = this.view;
    this.view = p.view;
    const ww = p.w.i1 - p.w.i0 + 1;
    for (let j = p.w.j0; j <= p.w.j1; j++)
      for (let i = p.w.i0; i <= p.w.i1; i++) {
        const s = (j - p.w.j0) * ww + (i - p.w.i0), d = j * MAP_N + i;
        this.R[d] = p.R[s]; this.W[d] = p.W[s]; this.FL[d] = p.FL[s]; this.FS[d] = p.FS[s]; this.SOL[d] = p.SOL[s];
      }
    const bww = p.bw.i1 - p.bw.i0 + 1;
    for (let j = p.bw.j0; j <= p.bw.j1; j++) for (let i = p.bw.i0; i <= p.bw.i1; i++) this.B[j * BN + i] = p.B[(j - p.bw.j0) * bww + (i - p.bw.i0)];
    const dww = p.dw.i1 - p.dw.i0 + 1;
    for (let j = p.dw.j0; j <= p.dw.j1; j++) for (let i = p.dw.i0; i <= p.dw.i1; i++) this.D[j * MAP_N + i] = p.D[(j - p.dw.j0) * dww + (i - p.dw.i0)];
    // textures, over the changed area (the bounce window is the largest): previous := what is on
    // screen now, current := the new light, and the texel's fade restarts
    const cur = this.texture.image.data as unknown as Uint16Array;
    const prv = this.prev.image.data as unknown as Uint16Array;
    const fade = this.fadeTexture.image.data as unknown as Float32Array;
    const toH = THREE.DataUtils.toHalfFloat, fromH = THREE.DataUtils.fromHalfFloat;
    const fd = this.flickTexture.image.data as unknown as Uint16Array;
    const tw = p.full ? { i0: 0, j0: 0, i1: MAP_N - 1, j1: MAP_N - 1 } : { i0: Math.max(0, p.bw.i0 * 2), j0: Math.max(0, p.bw.j0 * 2), i1: Math.min(MAP_N - 1, p.bw.i1 * 2 + 1), j1: Math.min(MAP_N - 1, p.bw.j1 * 2 + 1) };
    for (let j = tw.j0; j <= tw.j1; j++)
      for (let i = tw.i0; i <= tw.i1; i++) {
        const id = j * MAP_N + i;
        const t0 = fade[id * 2], fd0 = fade[id * 2 + 1];
        let k = fd0 <= 0 ? 1 : Math.min(1, Math.max(0, (now - t0) / fd0));
        k = k * k * (3 - 2 * k);
        for (let c = 0; c < 4; c++) { const a = fromH(prv[id * 4 + c]), b = fromH(cur[id * 4 + c]); prv[id * 4 + c] = toH(a + (b - a) * k); }
        cur[id * 4] = toH(this.R[id]);
        cur[id * 4 + 1] = toH(sampleBilinear(this.B, BN, (i + 0.5) / 2 - 0.5, (j + 0.5) / 2 - 0.5));
        cur[id * 4 + 2] = toH(this.D[id]);
        cur[id * 4 + 3] = toH(this.W[id]);
        if (dur <= 0) for (let c = 0; c < 4; c++) prv[id * 4 + c] = cur[id * 4 + c];
        fade[id * 2] = now; fade[id * 2 + 1] = dur;
        fd[id * 4] = toH(this.FL[id]);
        fd[id * 4 + 1] = toH(this.FS[id]);
      }
    this.texture.needsUpdate = true;
    this.prev.needsUpdate = true;
    this.flickTexture.needsUpdate = true;
    this.fadeTexture.needsUpdate = true;
    if (dur > 0) this.fadeEnd = Math.max(this.fadeEnd, now + dur);
  }
}

function dilate(a: Float32Array, solid: Uint8Array, w: number, h: number, keep?: Uint8Array) {
  for (let pass = 0; pass < 2; pass++)
    for (let j = 0; j < h; j++)
      for (let i = 0; i < w; i++) {
        const id = j * w + i;
        if (!solid[id] || keep?.[id]) continue;
        let s = 0, c = 0;
        if (i > 0 && !solid[id - 1]) { s += a[id - 1]; c++; }
        if (i < w - 1 && !solid[id + 1]) { s += a[id + 1]; c++; }
        if (j > 0 && !solid[id - w]) { s += a[id - w]; c++; }
        if (j < h - 1 && !solid[id + w]) { s += a[id + w]; c++; }
        if (c) a[id] = s / c;
      }
}

function sampleBilinear(a: Float32Array, n: number, x: number, y: number) {
  const xi = Math.max(0, Math.min(n - 2, Math.floor(x))), yi = Math.max(0, Math.min(n - 2, Math.floor(y)));
  const fx = Math.max(0, Math.min(1, x - xi)), fy = Math.max(0, Math.min(1, y - yi));
  const p = a[yi * n + xi], q = a[yi * n + xi + 1], s = a[(yi + 1) * n + xi], t = a[(yi + 1) * n + xi + 1];
  return (p * (1 - fx) + q * fx) * (1 - fy) + (s * (1 - fx) + t * fx) * fy;
}
