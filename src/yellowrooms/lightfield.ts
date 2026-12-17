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
/** work between yields of a patch: floor texels lit, and bounce cell updates (a few ms each) */
const SLICE_TEXELS = 800;
const SLICE_CELLS = 150000;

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
function occAt(occ: Uint8Array, x: number, z: number): number {
  const i = Math.floor((x + HALF) / OCC_RES), j = Math.floor((z + HALF) / OCC_RES);
  if (i < 0 || j < 0 || i >= OCC_N || j >= OCC_N) return 1;
  return occ[j * OCC_N + i];
}

// ray directions (the same values the per-ray cos/sin gave)
const RAY_X = new Float64Array(NRAYS), RAY_Z = new Float64Array(NRAYS);
for (let k = 0; k < NRAYS; k++) {
  const a = (k / NRAYS) * Math.PI * 2;
  RAY_X[k] = Math.cos(a);
  RAY_Z[k] = Math.sin(a);
}

/**
 * Chessboard distance (in cells, at most 255) from each cell of a window of the occupancy grid to
 * the nearest occupied cell, everything outside the window counting as occupied. It is exact for
 * that grid and so never more than the true free distance: every cell it says is free is free.
 */
interface FreeField { d: Uint8Array; i0: number; j0: number; w: number; h: number }
export function freeField(occ: Uint8Array, i0: number, j0: number, i1: number, j1: number): FreeField {
  const w = i1 - i0 + 1, h = j1 - j0 + 1;
  const d = new Uint8Array(w * h);
  // two passes of the 3x3 chessboard mask; a neighbour outside the window reads as 0 (occupied)
  for (let j = 0; j < h; j++) {
    const row = (j0 + j) * OCC_N + i0;
    for (let i = 0; i < w; i++) {
      const id = j * w + i;
      if (occ[row + i]) continue;
      let m = 254;
      if (i === 0 || j === 0 || i === w - 1) m = 0;
      else {
        if (d[id - 1] < m) m = d[id - 1];
        if (d[id - w - 1] < m) m = d[id - w - 1];
        if (d[id - w] < m) m = d[id - w];
        if (d[id - w + 1] < m) m = d[id - w + 1];
      }
      d[id] = m + 1;
    }
  }
  for (let j = h - 1; j >= 0; j--)
    for (let i = w - 1; i >= 0; i--) {
      const id = j * w + i;
      let m = d[id];
      if (m === 0) continue;
      m--;
      if (i === w - 1 || j === h - 1 || i === 0) m = 0;
      else {
        if (d[id + 1] < m) m = d[id + 1];
        if (d[id + w + 1] < m) m = d[id + w + 1];
        if (d[id + w] < m) m = d[id + w];
        if (d[id + w - 1] < m) m = d[id + w - 1];
      }
      d[id] = m + 1;
    }
  return { d, i0, j0, w, h };
}
/**
 * How many further 7 cm steps from a point with free distance r stay in free cells: a point less
 * than (r - 1) cells away (with a 1 µm allowance for rounding) lies within r - 1 cells of it.
 */
const SKIP = Uint8Array.from({ length: 256 }, (_, r) => (r >= 2 ? Math.floor(((r - 1) * OCC_RES - 1e-6) / 0.07) : 0));

function solveVis(f: Fixture, occ: Uint8Array, ff: FreeField | null = null): Float32Array {
  const v = new Float32Array(2 * NRAYS);
  const H = HALF, N = OCC_N;
  for (let o = 0; o < 2; o++) {
    const off = o === 0 ? -0.35 : 0.35;
    const ox = f.x + (f.alongX ? off : 0), oz = f.z + (f.alongX ? 0 : off);
    for (let k = 0; k < NRAYS; k++) {
      const dx = RAY_X[k], dz = RAY_Z[k];
      // march in 7 cm steps until the first occupied cell (outside the grid counts as occupied);
      // points the free field vouches for are stepped over without a lookup (same steps, same t)
      let t = 0.05;
      while (t < RADIUS) {
        const i = Math.floor((ox + dx * t + H) / OCC_RES), j = Math.floor((oz + dz * t + H) / OCC_RES);
        if (i < 0 || j < 0 || i >= N || j >= N || occ[j * N + i]) break;
        let m = 1;
        if (ff) {
          const fi = i - ff.i0, fj = j - ff.j0;
          if (fi >= 0 && fj >= 0 && fi < ff.w && fj < ff.h) m += SKIP[ff.d[fj * ff.w + fi]];
        }
        do t += 0.07; while (--m > 0 && t < RADIUS);
      }
      v[o * NRAYS + k] = t;
    }
  }
  return v;
}

/**
 * Per solved table: the hit distance each angular bin is tested against (the nearer of its two
 * rays) and, per tube end, squared distances below which every direction is seen and above which
 * none is. The bounds carry a margin (1e-9) far wider than any rounding difference to the exact
 * test, so a point decided by them is decided exactly as the exact test would.
 */
interface VisAux { pm: Float32Array; lo: Float64Array; hi: Float64Array }
const auxCache = new WeakMap<Float32Array, VisAux>();
function visAux(t: Float32Array): VisAux {
  let a = auxCache.get(t);
  if (a) return a;
  const pm = new Float32Array(2 * NRAYS), lo = new Float64Array(2), hi = new Float64Array(2);
  for (let o = 0; o < 2; o++) {
    let mn = Infinity, mx = -Infinity;
    for (let k = 0; k < NRAYS; k++) {
      const h = Math.min(t[o * NRAYS + k], t[o * NRAYS + ((k + 1) % NRAYS)]);
      pm[o * NRAYS + k] = h;
      if (h < mn) mn = h;
      if (h > mx) mx = h;
    }
    lo[o] = (mn + 0.1) * (mn + 0.1) * (1 - MARGIN);
    hi[o] = (mx + 0.1) * (mx + 0.1) * (1 + MARGIN);
  }
  a = { pm, lo, hi };
  auxCache.set(t, a);
  return a;
}
const MARGIN = 1e-9;
const BIN = NRAYS / (2 * Math.PI);
/** half-width of the bin estimate's uncertainty (its error is below 1e-6 bins) */
const BIN_E = 1e-4;

/**
 * Angular bin coordinate of (dx, dz), in rays, from a polynomial arctangent (Abramowitz & Stegun
 * 4.4.49, error < 2e-8 rad): within 1e-6 of what the exact atan2 expression gives.
 */
function binOf(dx: number, dz: number): number {
  const ax = Math.abs(dx), az = Math.abs(dz);
  const q = ax < az ? ax / az : az / ax;
  const s = q * q;
  let r = q * (1 + s * (-0.3333314528 + s * (0.1999355085 + s * (-0.1420889944 + s * (0.1065626393 + s * (-0.07528964 + s * (0.0429096138 + s * (-0.0161657367 + s * 0.0028662257))))))));
  if (az > ax) r = Math.PI / 2 - r;
  if (dx < 0) r = Math.PI - r;
  if (dz < 0) r = 2 * Math.PI - r;
  return r * BIN;
}

/** The visibility test as originally written (reference for every shortcut below). */
function seenExact(t: Float32Array, o: number, dx: number, dz: number): number {
  const d = Math.hypot(dx, dz);
  let a = Math.atan2(dz, dx);
  if (a < 0) a += Math.PI * 2;
  const fk = (a / (Math.PI * 2)) * NRAYS;
  const k0 = Math.floor(fk) % NRAYS, k1 = (k0 + 1) % NRAYS;
  const hit = Math.min(t[o * NRAYS + k0], t[o * NRAYS + k1]);
  return d < hit + 0.1 ? 1 : 0;
}

/** 1 / 0 when bin k decides the test with certainty, -1 when it is too close to call. */
function binTest(pm: Float32Array, o: number, k: number, d2: number): number {
  const h = pm[o * NRAYS + (k < 0 ? k + NRAYS : k >= NRAYS ? k - NRAYS : k)] + 0.1;
  const h2 = h * h;
  return d2 < h2 * (1 - MARGIN) ? 1 : d2 > h2 * (1 + MARGIN) ? 0 : -1;
}

/**
 * Whether tube end `o` of a fixture sees the point at offset (dx, dz) from it: exactly the
 * original test, decided where possible without the arctangent and the square root.
 */
function seen(t: Float32Array, x: VisAux, o: number, dx: number, dz: number): number {
  const d2 = dx * dx + dz * dz;
  if (d2 < x.lo[o]) return 1;
  if (d2 > x.hi[o]) return 0;
  const b = binOf(dx, dz);
  const k = Math.floor(b - BIN_E), k2 = Math.floor(b + BIN_E);
  const r = binTest(x.pm, o, k, d2);
  if (k === k2) return r >= 0 ? r : seenExact(t, o, dx, dz);
  // within 1e-4 of a bin edge: decided only if both neighbours agree
  return r >= 0 && binTest(x.pm, o, k2, d2) === r ? r : seenExact(t, o, dx, dz);
}

/**
 * The tube's emission falloff, pow(cos, 0.62), for a point dy below the ceiling at squared
 * distance r2. It depends on (dy, r2) alone, and over the floor (one dy, texels and fixtures on
 * regular grids) nine in ten pairs repeat one already seen, so results are kept in a direct-mapped
 * cache keyed by the exact values: a hit returns exactly what pow returned for them.
 */
const EM_BITS = 18;
const emR = new Float64Array(1 << EM_BITS).fill(NaN), emD = new Float64Array(1 << EM_BITS), emV = new Float64Array(1 << EM_BITS);
const emF = new Float64Array(2), emW = new Uint32Array(emF.buffer);
function emission(dy: number, r2: number, rr: number): number {
  emF[0] = r2;
  emF[1] = dy;
  const slot = Math.imul(emW[0] ^ Math.imul(emW[1], 0x85ebca6b) ^ Math.imul(emW[2] ^ emW[3], 0xc2b2ae35), 0x9e3779b1) >>> (32 - EM_BITS);
  if (emR[slot] === r2 && emD[slot] === dy) return emV[slot];
  const v = Math.pow(Math.max(0, dy / rr), 0.62);
  emR[slot] = r2;
  emD[slot] = dy;
  emV[slot] = v;
  return v;
}

// fixtures bucketed on a 4 m grid, flattened row by row (a row of buckets is one run of `order`)
const VIEW_CELL = 4;
const VIEW_GN = Math.ceil((2 * HALF) / VIEW_CELL);
const VIEW_SPAN = Math.ceil(RADIUS / VIEW_CELL);
const SOFT = 0.15;
const R2_MAX = RADIUS * RADIUS;
const TOP = CEIL - 0.01;
const viewCell = (f: Fixture) => Math.min(VIEW_GN - 1, Math.max(0, Math.floor((f.z + HALF) / VIEW_CELL))) * VIEW_GN + Math.min(VIEW_GN - 1, Math.max(0, Math.floor((f.x + HALF) / VIEW_CELL)));

/**
 * Light evaluation for a set of fixtures with solved visibility. One class for every view (not a
 * closure per view), so the engine compiles `direct` once instead of again for each new view.
 */
class FixtureView implements LightView {
  readonly last = { warm: 0, flick: 0, slot: -1 };
  private readonly tabs: Float32Array[];
  private readonly aux: VisAux[];
  private readonly FX: Float64Array; private readonly FZ: Float64Array; private readonly FI: Float64Array;
  private readonly FW: Float64Array; private readonly FF: Float64Array;
  private readonly O0X: Float64Array; private readonly O0Z: Float64Array; private readonly O1X: Float64Array; private readonly O1Z: Float64Array;
  private readonly start: Int32Array;
  private readonly order: Int32Array;
  // visibility depends on (x, z) only: kept per fixture while successive points share them (the
  // rows of a wall column), stamped with the point it was found for
  private readonly memo: Float64Array;
  private readonly memoAt: Float64Array;
  private stamp = 0;
  private mx = NaN;
  private mz = NaN;

  constructor(fixtures: Fixture[], vis: Map<string, Float32Array>) {
    const lit = fixtures.filter((f) => !f.off && f.intensity > 0);
    const n = lit.length;
    this.tabs = lit.map((f) => vis.get(fkey(f))!);
    this.aux = this.tabs.map(visAux);
    const FX = (this.FX = new Float64Array(n)), FZ = (this.FZ = new Float64Array(n)), FI = (this.FI = new Float64Array(n));
    const FW = (this.FW = new Float64Array(n)), FF = (this.FF = new Float64Array(n));
    const O0X = (this.O0X = new Float64Array(n)), O0Z = (this.O0Z = new Float64Array(n)), O1X = (this.O1X = new Float64Array(n)), O1Z = (this.O1Z = new Float64Array(n));
    lit.forEach((f, i) => {
      FX[i] = f.x; FZ[i] = f.z; FI[i] = f.intensity; FW[i] = f.warmth; FF[i] = f.flicker;
      O0X[i] = f.x + (f.alongX ? -0.35 : 0); O0Z[i] = f.z + (f.alongX ? 0 : -0.35);
      O1X[i] = f.x + (f.alongX ? 0.35 : 0); O1Z[i] = f.z + (f.alongX ? 0 : 0.35);
    });
    const GN = VIEW_GN;
    const start = (this.start = new Int32Array(GN * GN + 1));
    for (const f of lit) start[viewCell(f) + 1]++;
    for (let b = 0; b < GN * GN; b++) start[b + 1] += start[b];
    const order = (this.order = new Int32Array(n));
    const fill = start.slice(0, GN * GN);
    lit.forEach((f, i) => { order[fill[viewCell(f)]++] = i; });
    this.memo = new Float64Array(n);
    this.memoAt = new Float64Array(n);
  }

  direct(px: number, py: number, pz: number, nx: number, ny: number, nz: number): number {
    if (px !== this.mx || pz !== this.mz) { this.mx = px; this.mz = pz; this.stamp++; }
    const stamp = this.stamp;
    const { tabs, aux, FX, FZ, FI, FW, FF, O0X, O0Z, O1X, O1Z, start, order, memo, memoAt, last } = this;
    const GN = VIEW_GN, span = VIEW_SPAN;
    const ci = Math.floor((px + HALF) / VIEW_CELL), cj = Math.floor((pz + HALF) / VIEW_CELL);
    const i0 = Math.max(0, ci - span), i1 = Math.min(GN - 1, ci + span);
    const j0 = Math.max(0, cj - span), j1 = Math.min(GN - 1, cj + span);
    const dy = TOP - py, dy2 = dy * dy;
    let e = 0, ew = 0, fl = 0, fs = -1;
    if (i0 <= i1)
      for (let j = j0; j <= j1; j++)
        for (let q = start[j * GN + i0], qe = start[j * GN + i1 + 1]; q < qe; q++) {
          const fi = order[q];
          const dx = FX[fi] - px, dz = FZ[fi] - pz;
          const r2 = dx * dx + dz * dz + dy2 + SOFT;
          if (r2 > R2_MAX) continue;
          const rr = Math.sqrt(r2);
          const cosR = (nx * dx + ny * dy + nz * dz) / rr;
          if (cosR <= 0) continue;
          let v: number;
          if (memoAt[fi] === stamp) v = memo[fi];
          else {
            const t = tabs[fi], x = aux[fi];
            v = 0.5 * (seen(t, x, 0, px - O0X[fi], pz - O0Z[fi]) + seen(t, x, 1, px - O1X[fi], pz - O1Z[fi]));
            memo[fi] = v;
            memoAt[fi] = stamp;
          }
          if (v === 0) continue;
          const cosE = py === 0 ? emission(dy, r2, rr) : Math.pow(Math.max(0, dy / rr), 0.62);
          const c = (FI[fi] * cosE * cosR) / r2 * v;
          e += c;
          ew += c * FW[fi];
          if (FF[fi] >= 0 && c > fl) { fl = c; fs = FF[fi]; }
        }
    last.warm = e > 1e-6 ? ew / e : 0.5;
    last.flick = fl;
    last.slot = fs;
    return e;
  }
}

/** Light evaluation for a set of fixtures with solved visibility. */
export function makeView(fixtures: Fixture[], vis: Map<string, Float32Array>): LightView {
  return new FixtureView(fixtures, vis);
}

/** The light on screen at `now`: the previous view fading into the current one, texel by texel. */
class FadedView implements LightView {
  readonly last = { warm: 0.5, flick: 0, slot: -1 };
  constructor(private readonly field: LightField, private readonly prev: LightView, private readonly cur: LightView, private readonly now: number) {}
  direct(px: number, py: number, pz: number, nx: number, ny: number, nz: number): number {
    const k = this.field.fadeAt(px, pz, this.now);
    const cur = this.cur, prev = this.prev, last = this.last;
    const b = cur.direct(px, py, pz, nx, ny, nz);
    last.warm = cur.last.warm; last.flick = cur.last.flick; last.slot = cur.last.slot;
    if (k >= 1) return b;
    const a = prev.direct(px, py, pz, nx, ny, nz);
    last.warm = prev.last.warm + (last.warm - prev.last.warm) * k;
    return a + (b - a) * k;
  }
}

export interface LightPatch {
  occ: Uint8Array;
  fixtures: Fixture[];
  vis: Map<string, Float32Array>;
  view: LightView;
  /** world area whose light changed (vertex light must be re-evaluated inside it) */
  area: Rect;
  /** the same per changed rect (a job's regions can lie far apart: `area` spans the gaps) */
  areas: Rect[];
  w: Win; R: Float32Array; W: Float32Array; FL: Float32Array; FS: Float32Array; SOL: Uint8Array;
  bw: Win; B: Float32Array;
  dw: Win; D: Float32Array;
  full: boolean;
  /**
   * The texels apply() writes (light: 4 channels, flicker: 2, as half floats) over the texture
   * window `tw`, made while preparing for field version `texVersion`: valid only if no other
   * patch was applied in between (else apply computes them itself, with the same result).
   */
  tw: Win; texCur: Uint16Array; texFl: Uint16Array; texVersion: number;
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
  /** bumped by every apply (see LightPatch.texVersion) */
  private version = 0;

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
    return new FadedView(this, this.prevView, this.view, now);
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
    yield;
    // visibility: re-solve only fixtures whose rays can reach a changed area
    const vis = new Map<string, Float32Array>();
    const solve: [string, Fixture][] = [];
    for (const f of fixtures) {
      if (f.off || f.intensity <= 0) continue;
      const k = fkey(f);
      if (vis.has(k)) continue;
      const old = this.vis.get(k);
      const touched = full || (occChanged && dirty!.some((d) => rectDist(grow(d, 0.4), f.x, f.z) < RADIUS + 0.8));
      // (a fixture to solve keeps its place in the map's order)
      vis.set(k, old!);
      if (!old || touched) solve.push([k, f]);
    }
    if (solve.length) {
      // free field over the reach of the rays to be cast
      let x0 = Infinity, z0 = Infinity, x1 = -Infinity, z1 = -Infinity;
      for (const [, f] of solve) { x0 = Math.min(x0, f.x); z0 = Math.min(z0, f.z); x1 = Math.max(x1, f.x); z1 = Math.max(z1, f.z); }
      const reach = texWin(grow({ x0, z0, x1, z1 }, RADIUS + 0.6), OCC_RES, OCC_N);
      const ff = freeField(occ, reach.i0, reach.j0, reach.i1, reach.j1);
      yield;
      let n = 0;
      for (const [k, f] of solve) {
        vis.set(k, solveVis(f, occ, ff));
        if (++n % 6 === 0) yield;
      }
    }
    const view = makeView(fixtures, vis);
    // floor direct light and flicker map over the area the change can light
    const area = full ? all : grow(box, RADIUS + 0.6);
    const w = texWin(grow(area, MAP_RES), MAP_RES, MAP_N);
    const ww = w.i1 - w.i0 + 1, wh = w.j1 - w.j0 + 1;
    const R = new Float32Array(ww * wh), W = new Float32Array(ww * wh), FL = new Float32Array(ww * wh), FS = new Float32Array(ww * wh), SOL = new Uint8Array(ww * wh);
    const rows = Math.max(1, Math.ceil(SLICE_TEXELS / ww));
    for (let j = 0; j < wh; j += rows) {
      floorRows(view, occ, w, j, Math.min(wh, j + rows), R, W, FL, FS, SOL);
      yield;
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
    bounceInit(bw, w, R, SOL, this.R, this.SOL, full ? null : this.B, full, src, blk, B, fixed);
    yield;
    const iters = full ? 260 : 140;
    const cells = bww * bwh;
    const nb = new Uint8Array(cells), own = new Float64Array(cells);
    bounceMasks(fixed, blk, src, nb, own, bww, bwh);
    // warm-started from the current solution, a local change usually settles well before the cap
    let work = 0;
    for (let it = 0; it < iters; it++) {
      const check = !full && it >= 30 && it % 10 === 9;
      const delta = bounceStep(nb, own, B, B2, bww, check);
      [B, B2] = [B2, B];
      if (check && delta < 2e-5) { this.lastIters = it + 1; break; }
      this.lastIters = it + 1;
      if ((work += cells) >= SLICE_CELLS) { work = 0; yield; }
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
      yield;
      const rowsD = Math.max(1, Math.ceil((SLICE_TEXELS * 4) / dww));
      for (let j = 0; j < dwh; j += rowsD) {
        distRows(D, dw, j, Math.min(dwh, j + rowsD), near, sb, DN, DC);
        yield;
      }
    } else for (let j = 0; j < dwh; j++) for (let i = 0; i < dww; i++) D[j * dww + i] = this.D[(dw.j0 + j) * MAP_N + dw.i0 + i];
    const areas = full ? [all] : dirty!.map((d) => grow(d, RADIUS + 0.6));
    // the texels apply() will write, made here in slices rather than in the frame that commits
    // (over the changed area: the bounce window is the largest)
    const tw: Win = full ? { i0: 0, j0: 0, i1: MAP_N - 1, j1: MAP_N - 1 } : { i0: Math.max(0, bw.i0 * 2), j0: Math.max(0, bw.j0 * 2), i1: Math.min(MAP_N - 1, bw.i1 * 2 + 1), j1: Math.min(MAP_N - 1, bw.j1 * 2 + 1) };
    const tww = tw.i1 - tw.i0 + 1, twh = tw.j1 - tw.j0 + 1;
    const texCur = new Uint16Array(tww * twh * 4), texFl = new Uint16Array(tww * twh * 2);
    const texVersion = this.version;
    const np = { w, R, W, FL, FS, bw, B, dw, D };
    const rowsT = Math.max(1, Math.ceil(SLICE_TEXELS / tww));
    for (let j = 0; j < twh; j += rowsT) {
      texRows(np, this, tw, j, Math.min(twh, j + rowsT), texCur, texFl);
      yield;
    }
    return { occ, fixtures, vis, view, area, areas, w, R, W, FL, FS, SOL, bw, B, dw, D, full, tw, texCur, texFl, texVersion };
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
    // (whole rows of each window at once)
    const ww = p.w.i1 - p.w.i0 + 1;
    for (let j = p.w.j0; j <= p.w.j1; j++) {
      const s = (j - p.w.j0) * ww, d = j * MAP_N + p.w.i0;
      this.R.set(p.R.subarray(s, s + ww), d); this.W.set(p.W.subarray(s, s + ww), d); this.FL.set(p.FL.subarray(s, s + ww), d);
      this.FS.set(p.FS.subarray(s, s + ww), d); this.SOL.set(p.SOL.subarray(s, s + ww), d);
    }
    const bww = p.bw.i1 - p.bw.i0 + 1;
    for (let j = p.bw.j0; j <= p.bw.j1; j++) this.B.set(p.B.subarray((j - p.bw.j0) * bww, (j - p.bw.j0 + 1) * bww), j * BN + p.bw.i0);
    const dww = p.dw.i1 - p.dw.i0 + 1;
    for (let j = p.dw.j0; j <= p.dw.j1; j++) this.D.set(p.D.subarray((j - p.dw.j0) * dww, (j - p.dw.j0 + 1) * dww), j * MAP_N + p.dw.i0);
    const pre = p.texVersion === this.version;
    this.version++;
    // textures, over the changed area (the bounce window is the largest): previous := what is on
    // screen now, current := the new light, and the texel's fade restarts
    const cur = this.texture.image.data as unknown as Uint16Array;
    const prv = this.prev.image.data as unknown as Uint16Array;
    const fade = this.fadeTexture.image.data as unknown as Float32Array;
    const toH = THREE.DataUtils.toHalfFloat;
    const fd = this.flickTexture.image.data as unknown as Uint16Array;
    const tw = p.tw, tww = tw.i1 - tw.i0 + 1;
    const pc = p.texCur, pf = p.texFl;
    for (let j = tw.j0; j <= tw.j1; j++)
      for (let i = tw.i0; i <= tw.i1; i++) {
        const id = j * MAP_N + i;
        if (dur > 0) {
          const t0 = fade[id * 2], fd0 = fade[id * 2 + 1];
          let k = fd0 <= 0 ? 1 : Math.min(1, Math.max(0, (now - t0) / fd0));
          k = k * k * (3 - 2 * k);
          // a finished fade (k = 1) needs no arithmetic: for finite half floats a + (b - a) * 1 is
          // b bit for bit, except that -0 comes out as +0
          if (k === 1) for (let c = 0; c < 4; c++) { const b = cur[id * 4 + c]; prv[id * 4 + c] = b === 0x8000 ? 0 : b; }
          else for (let c = 0; c < 4; c++) { const a = HALF_VALUE[prv[id * 4 + c]], b = HALF_VALUE[cur[id * 4 + c]]; prv[id * 4 + c] = toH(a + (b - a) * k); }
        }
        if (pre) {
          const o = (j - tw.j0) * tww + (i - tw.i0);
          cur[id * 4] = pc[o * 4]; cur[id * 4 + 1] = pc[o * 4 + 1]; cur[id * 4 + 2] = pc[o * 4 + 2]; cur[id * 4 + 3] = pc[o * 4 + 3];
          fd[id * 4] = pf[o * 2]; fd[id * 4 + 1] = pf[o * 2 + 1];
        } else {
          cur[id * 4] = toH(this.R[id]);
          cur[id * 4 + 1] = toH(sampleBilinear(this.B, BN, (i + 0.5) / 2 - 0.5, (j + 0.5) / 2 - 0.5));
          cur[id * 4 + 2] = toH(this.D[id]);
          cur[id * 4 + 3] = toH(this.W[id]);
          fd[id * 4] = toH(this.FL[id]);
          fd[id * 4 + 1] = toH(this.FS[id]);
        }
        if (dur <= 0) for (let c = 0; c < 4; c++) prv[id * 4 + c] = cur[id * 4 + c];
        fade[id * 2] = now; fade[id * 2 + 1] = dur;
      }
    this.texture.needsUpdate = true;
    this.prev.needsUpdate = true;
    this.flickTexture.needsUpdate = true;
    this.fadeTexture.needsUpdate = true;
    if (dur > 0) this.fadeEnd = Math.max(this.fadeEnd, now + dur);
  }
}

/** number of set bits of a 4-bit neighbour mask, and its reciprocal where that is exact (0 for none) */
const NB_COUNT = [0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4];
const NB_INV = NB_COUNT.map((c) => (c === 1 ? 1 : c === 2 ? 0.5 : c === 4 ? 0.25 : 0));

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

/** Floor texels of rows [j0, j1) of window `w`: direct light, warmth, flicker and solidity. */
function floorRows(view: LightView, occ: Uint8Array, w: Win, j0: number, j1: number, R: Float32Array, W: Float32Array, FL: Float32Array, FS: Float32Array, SOL: Uint8Array) {
  const ww = w.i1 - w.i0 + 1;
  for (let j = j0; j < j1; j++) {
    const z = -HALF + (w.j0 + j + 0.5) * MAP_RES;
    for (let i = 0; i < ww; i++) {
      const x = -HALF + (w.i0 + i + 0.5) * MAP_RES;
      const id = j * ww + i;
      R[id] = view.direct(x, 0, z, 0, 1, 0);
      W[id] = view.last.warm;
      FL[id] = view.last.flick;
      FS[id] = view.last.slot + 1;
      SOL[id] = occAt(occ, x, z);
    }
  }
}

/** a map texel from the patch's window where it has it, else from the current map */
function rAt(w: Win, a: Float32Array, cur: Float32Array, ti: number, tj: number): number {
  return ti >= w.i0 && ti <= w.i1 && tj >= w.j0 && tj <= w.j1 ? a[(tj - w.j0) * (w.i1 - w.i0 + 1) + (ti - w.i0)] : cur[tj * MAP_N + ti];
}
function sAt(w: Win, a: Uint8Array, cur: Uint8Array, ti: number, tj: number): number {
  return ti >= w.i0 && ti <= w.i1 && tj >= w.j0 && tj <= w.j1 ? a[(tj - w.j0) * (w.i1 - w.i0 + 1) + (ti - w.i0)] : cur[tj * MAP_N + ti];
}

/**
 * Bounce cells of window `bw`: source (mean of their four floor texels), blocking, starting value
 * (the current solution, or 0 for a full solve: `curB` null) and the held ring of a partial window.
 */
function bounceInit(bw: Win, w: Win, R: Float32Array, SOL: Uint8Array, curR: Float32Array, curSOL: Uint8Array, curB: Float32Array | null, full: boolean, src: Float32Array, blk: Uint8Array, B: Float32Array, fixed: Uint8Array) {
  const bww = bw.i1 - bw.i0 + 1, bwh = bw.j1 - bw.j0 + 1;
  for (let j = 0; j < bwh; j++)
    for (let i = 0; i < bww; i++) {
      const gi = bw.i0 + i, gj = bw.j0 + j;
      const ti = 2 * gi, tj = 2 * gj;
      const id = j * bww + i;
      src[id] = 0.25 * (rAt(w, R, curR, ti, tj) + rAt(w, R, curR, ti + 1, tj) + rAt(w, R, curR, ti, tj + 1) + rAt(w, R, curR, ti + 1, tj + 1));
      const s00 = sAt(w, SOL, curSOL, ti, tj), s11 = sAt(w, SOL, curSOL, ti + 1, tj + 1);
      blk[id] = s00 & sAt(w, SOL, curSOL, ti + 1, tj) & sAt(w, SOL, curSOL, ti, tj + 1) & s11 ? 1 : s00 | s11;
      B[id] = curB === null ? 0 : curB[gj * BN + gi];
      if (!full && (i === 0 || j === 0 || i === bww - 1 || j === bwh - 1) && gi > 0 && gj > 0 && gi < BN - 1 && gj < BN - 1) fixed[id] = 1;
    }
}

// per bounce cell: held (ring), blocked, or which of its four neighbours it averages (bits: -x +x -z +z)
const HELD = 32, BLOCKED = 16;
function bounceMasks(fixed: Uint8Array, blk: Uint8Array, src: Float32Array, nb: Uint8Array, own: Float64Array, bww: number, bwh: number) {
  for (let j = 0; j < bwh; j++)
    for (let i = 0; i < bww; i++) {
      const id = j * bww + i;
      if (fixed[id]) { nb[id] = HELD; continue; }
      if (blk[id]) { nb[id] = BLOCKED; continue; }
      nb[id] = (i > 0 && !blk[id - 1] ? 1 : 0) | (i < bww - 1 && !blk[id + 1] ? 2 : 0) | (j > 0 && !blk[id - bww] ? 4 : 0) | (j < bwh - 1 && !blk[id + bww] ? 8 : 0);
      own[id] = src[id] * (1 - BOUNCE_K);
    }
}

/** One diffusion step of the bounce light, B into B2; with `check`, the largest change (else 0). */
function bounceStep(nb: Uint8Array, own: Float64Array, B: Float32Array, B2: Float32Array, bww: number, check: boolean): number {
  let delta = 0;
  const cells = nb.length;
  for (let id = 0; id < cells; id++) {
    const m = nb[id];
    if (m >= BLOCKED) { B2[id] = m === HELD ? B[id] : 0; continue; }
    let s = 0;
    if (m & 1) s += B[id - 1];
    if (m & 2) s += B[id + 1];
    if (m & 4) s += B[id - bww];
    if (m & 8) s += B[id + bww];
    // (BOUNCE_K * s) / c, with the exact power-of-two cases as multiplications
    const ks = BOUNCE_K * s;
    B2[id] = own[id] + (m === 15 ? ks * 0.25 : NB_COUNT[m] === 3 ? ks / 3 : ks * NB_INV[m]);
    if (check) delta = Math.max(delta, Math.abs(B2[id] - B[id]));
  }
  return delta;
}

/** Distance to the nearest solid face (capped at 1 m) for rows [j0, j1) of window `dw`. */
function distRows(D: Float32Array, dw: Win, j0: number, j1: number, near: Rect[], sb: number[][], DN: number, DC: number) {
  const dww = dw.i1 - dw.i0 + 1;
  for (let j = j0; j < j1; j++) {
    const z = -HALF + (dw.j0 + j + 0.5) * MAP_RES;
    for (let i = 0; i < dww; i++) {
      const x = -HALF + (dw.i0 + i + 0.5) * MAP_RES;
      let best = 1;
      for (const si of sb[Math.min(DN - 1, Math.floor((z + HALF) / DC)) * DN + Math.min(DN - 1, Math.floor((x + HALF) / DC))]) {
        const s = near[si];
        const ax = Math.max(s.x0 - x, 0, x - s.x1), az = Math.max(s.z0 - z, 0, z - s.z1);
        // hypot(ax, az) >= max(ax, az): such a solid leaves `best` as it is
        if (ax >= best || az >= best) continue;
        best = Math.min(best, Math.hypot(ax, az));
      }
      D[j * dww + i] = best;
    }
  }
}

/** value of every half float (exact in float32: fromHalfFloat, as a table lookup) */
const HALF_VALUE = new Float32Array(65536);
for (let h = 0; h < 65536; h++) HALF_VALUE[h] = THREE.DataUtils.fromHalfFloat(h);

interface PatchMaps { w: Win; R: Float32Array; W: Float32Array; FL: Float32Array; FS: Float32Array; bw: Win; B: Float32Array; dw: Win; D: Float32Array }
interface FieldMaps { R: Float32Array; W: Float32Array; FL: Float32Array; FS: Float32Array; B: Float32Array; D: Float32Array }
const inWin = (w: Win, i: number, j: number) => i >= w.i0 && i <= w.i1 && j >= w.j0 && j <= w.j1;
/** a bounce cell as it will be once the patch is applied */
function bAt(p: PatchMaps, f: FieldMaps, gi: number, gj: number): number {
  return inWin(p.bw, gi, gj) ? p.B[(gj - p.bw.j0) * (p.bw.i1 - p.bw.i0 + 1) + (gi - p.bw.i0)] : f.B[gj * BN + gi];
}
/** sampleBilinear over the bounce map as it will be once the patch is applied (same arithmetic) */
function bounceAfter(p: PatchMaps, f: FieldMaps, x: number, y: number) {
  const n = BN;
  const xi = Math.max(0, Math.min(n - 2, Math.floor(x))), yi = Math.max(0, Math.min(n - 2, Math.floor(y)));
  const fx = Math.max(0, Math.min(1, x - xi)), fy = Math.max(0, Math.min(1, y - yi));
  const pp = bAt(p, f, xi, yi), q = bAt(p, f, xi + 1, yi), s = bAt(p, f, xi, yi + 1), t = bAt(p, f, xi + 1, yi + 1);
  return (pp * (1 - fx) + q * fx) * (1 - fy) + (s * (1 - fx) + t * fx) * fy;
}
/**
 * Rows [j0, j1) of texture window `tw`: the half floats apply() writes for them (the patch's maps
 * where it has them, else the field's), exactly as apply computes them after copying the patch in.
 */
function texRows(p: PatchMaps, f: FieldMaps, tw: Win, j0: number, j1: number, out: Uint16Array, outFl: Uint16Array) {
  const toH = THREE.DataUtils.toHalfFloat;
  const tww = tw.i1 - tw.i0 + 1, ww = p.w.i1 - p.w.i0 + 1, dww = p.dw.i1 - p.dw.i0 + 1;
  for (let jj = j0; jj < j1; jj++) {
    const j = tw.j0 + jj;
    for (let ii = 0; ii < tww; ii++) {
      const i = tw.i0 + ii;
      const id = j * MAP_N + i, o = jj * tww + ii;
      const s = inWin(p.w, i, j) ? (j - p.w.j0) * ww + (i - p.w.i0) : -1;
      const sd = inWin(p.dw, i, j) ? (j - p.dw.j0) * dww + (i - p.dw.i0) : -1;
      out[o * 4] = toH(s >= 0 ? p.R[s] : f.R[id]);
      out[o * 4 + 1] = toH(bounceAfter(p, f, (i + 0.5) / 2 - 0.5, (j + 0.5) / 2 - 0.5));
      out[o * 4 + 2] = toH(sd >= 0 ? p.D[sd] : f.D[id]);
      out[o * 4 + 3] = toH(s >= 0 ? p.W[s] : f.W[id]);
      outFl[o * 2] = toH(s >= 0 ? p.FL[s] : f.FL[id]);
      outFl[o * 2 + 1] = toH(s >= 0 ? p.FS[s] : f.FS[id]);
    }
  }
}

function sampleBilinear(a: Float32Array, n: number, x: number, y: number) {
  const xi = Math.max(0, Math.min(n - 2, Math.floor(x))), yi = Math.max(0, Math.min(n - 2, Math.floor(y)));
  const fx = Math.max(0, Math.min(1, x - xi)), fy = Math.max(0, Math.min(1, y - yi));
  const p = a[yi * n + xi], q = a[yi * n + xi + 1], s = a[(yi + 1) * n + xi], t = a[(yi + 1) * n + xi + 1];
  return (p * (1 - fx) + q * fx) * (1 - fy) + (s * (1 - fx) + t * fx) * fy;
}
