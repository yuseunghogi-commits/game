// Mesh construction: partitions, baseboards, arcade walls, pillars, carpet with floor holes,
// suspended ceiling and troffer lenses. Walls carry per-vertex baked direct light (aLight) and the
// light before the latest change (aLight0), so a relit area cross-fades instead of popping, plus a
// motion tag (aMove) for walls that are creeping.
import * as THREE from 'three';
import { ArchWall, CEIL, HALF, Hole, Pillar, Rect, WALL_T, Wall } from './layout';
import { Fixture } from './lighting';
import type { LightView } from './lightfield';

type V3 = [number, number, number];
const BASE_H = 0.085; // baseboard height (vinyl/painted, low)
const BASE_T = 0.01; // baseboard projection from the wall face

/** Spatial index of solid footprints, used for corner occlusion and junction detection. */
export class SolidIndex {
  private cell = 2;
  private n = Math.ceil((2 * HALF + 4) / 2);
  private b: number[][];
  constructor(public rects: Rect[]) {
    this.b = Array.from({ length: this.n * this.n }, () => []);
    rects.forEach((r, i) => {
      for (let j = this.ci(r.z0 - 0.6); j <= this.ci(r.z1 + 0.6); j++) for (let k = this.ci(r.x0 - 0.6); k <= this.ci(r.x1 + 0.6); k++) this.b[j * this.n + k].push(i);
    });
  }
  private ci(v: number) { return Math.max(0, Math.min(this.n - 1, Math.floor((v + HALF + 2) / this.cell))); }
  near(x: number, z: number) { return this.b[this.ci(z) * this.n + this.ci(x)]; }
  /** Index of a solid (other than `self`) containing the point, or -1. */
  containing(x: number, z: number, self: Rect | null): number {
    for (const i of this.near(x, z)) {
      const r = this.rects[i];
      if (self && Math.abs(r.x0 - self.x0) < 1e-6 && Math.abs(r.z0 - self.z0) < 1e-6 && Math.abs(r.x1 - self.x1) < 1e-6 && Math.abs(r.z1 - self.z1) < 1e-6) continue;
      if (x > r.x0 && x < r.x1 && z > r.z0 && z < r.z1) return i;
    }
    return -1;
  }
  /** Distance from (x,z) to the nearest solid in front of a face with normal (nx,nz), ignoring the face's own solid at (ox,oz). */
  clearance(x: number, z: number, ox: number, oz: number, nx: number, nz: number) {
    let best = 1;
    for (const i of this.near(x, z)) {
      const r = this.rects[i];
      if (ox > r.x0 - 1e-3 && ox < r.x1 + 1e-3 && oz > r.z0 - 1e-3 && oz < r.z1 + 1e-3) continue;
      const qx = Math.min(r.x1, Math.max(r.x0, x)), qz = Math.min(r.z1, Math.max(r.z0, z));
      if ((qx - x) * nx + (qz - z) * nz < -0.02) continue; // behind the face: cannot shade it
      best = Math.min(best, Math.hypot(qx - x, qz - z));
    }
    return best;
  }
}

/** Per-vertex motion tag for a creeping wall: [1, t along the wall] or [0, 0]. */
export type MoveTag = ((p: V3) => [number, number]) | null;

class Builder {
  pos: number[] = [];
  nor: number[] = [];
  light: number[] = [];
  light0: number[] = [];
  ao: number[] = [];
  warm: number[] = [];
  flick: number[] = [];
  move: number[] = [];
  idx: number[] = [];
  /** set while building a creeping wall */
  tag: MoveTag = null;
  /** where to evaluate the previous light for the current element (creeping wall: its start position) */
  map0: ((p: V3) => V3) | null = null;
  /** where to evaluate the current light (creeping wall: where it will stand when it stops) */
  map1: ((p: V3) => V3) | null = null;
  /**
   * Per vertex, where its light is evaluated: x, y, z and normal for the current light, x and z
   * for the previous one. The light itself is evaluated afterwards, in slices (see lightSteps).
   */
  private ev: number[] = [];
  private ev0: number[] = [];
  constructor(private lv: LightView, private lv0: LightView | null, private solids: SolidIndex) {}

  vert(p: V3, n: V3) {
    this.pos.push(p[0], p[1], p[2]);
    this.nor.push(n[0], n[1], n[2]);
    const py = Math.min(CEIL - 0.03, Math.max(0.02, p[1]));
    const p1 = this.map1 ? this.map1(p) : p;
    this.ev.push(p1[0] + n[0] * 0.05, py, p1[2] + n[2] * 0.05, n[0], n[1], n[2]);
    if (this.lv0) {
      const q = this.map0 ? this.map0(p) : p;
      this.ev0.push(q[0] + n[0] * 0.05, q[2] + n[2] * 0.05);
    }
    const m = this.tag ? this.tag(p) : [0, 0];
    this.move.push(m[0], m[1]);
    // inside corners and T-junctions: distance from just in front of the face to any other solid
    const horiz = Math.abs(n[1]) < 0.5;
    const d = horiz ? this.solids.clearance(p[0] + n[0] * 0.03, p[2] + n[2] * 0.03, p[0] - n[0] * 0.04, p[2] - n[2] * 0.04, n[0], n[2]) : 1;
    this.ao.push(d);
    return this.pos.length / 3 - 1;
  }

  /** Evaluate the light of every vertex (in vertex order), yielding after every `chunk` of them. */
  *lightSteps(chunk: number): Generator<void, void> {
    const { ev, ev0, lv, lv0 } = this;
    const n = ev.length / 6;
    for (let i = 0; i < n; i++) {
      const b = i * 6;
      const e = lv.direct(ev[b], ev[b + 1], ev[b + 2], ev[b + 3], ev[b + 4], ev[b + 5]);
      this.light.push(e);
      this.warm.push(lv.last.warm);
      // flicker: occluded contribution and its slot (slot + 1, 0 = none)
      this.flick.push(lv.last.flick, lv.last.slot + 1);
      this.light0.push(lv0 ? lv0.direct(ev0[i * 2], ev[b + 1], ev0[i * 2 + 1], ev[b + 3], ev[b + 4], ev[b + 5]) : e);
      if (i % chunk === chunk - 1) yield;
    }
  }

  /** Planar grid: origin o, edge vectors u and v, outward normal n. us = positions along u (m), vs = fractions of vLen. */
  grid(o: V3, u: V3, v: V3, us: number[], vLen: number, n: V3, vs: number[]) {
    const base = this.pos.length / 3;
    for (const a of us) {
      for (const b0 of vs) {
        const b = b0 * vLen;
        this.vert([o[0] + u[0] * a + v[0] * b, o[1] + u[1] * a + v[1] * b, o[2] + u[2] * a + v[2] * b], n);
      }
    }
    const R = vs.length;
    const cross = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]];
    const same = cross[0] * n[0] + cross[1] * n[1] + cross[2] * n[2] > 0;
    for (let i = 0; i < us.length - 1; i++)
      for (let j = 0; j < R - 1; j++) {
        const a = base + i * R + j, b = a + R;
        if (same) this.idx.push(a, b, a + 1, b, b + 1, a + 1);
        else this.idx.push(a, a + 1, b, b, a + 1, b + 1);
      }
  }

  /** Quad with winding derived from its normal, so a face can never end up back-face culled. */
  quad(p: V3[], n: V3[]) {
    const e1 = [p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]];
    const e2 = [p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]];
    const cx = e1[1] * e2[2] - e1[2] * e2[1], cy = e1[2] * e2[0] - e1[0] * e2[2], cz = e1[0] * e2[1] - e1[1] * e2[0];
    const nn = [n[0][0] + n[2][0], n[0][1] + n[2][1], n[0][2] + n[2][2]];
    const i0 = this.vert(p[0], n[0]), i1 = this.vert(p[1], n[1]), i2 = this.vert(p[2], n[2]), i3 = this.vert(p[3], n[3]);
    if (cx * nn[0] + cy * nn[1] + cz * nn[2] >= 0) this.idx.push(i0, i1, i2, i0, i2, i3);
    else this.idx.push(i0, i2, i1, i0, i3, i2);
  }

  geometry() {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(this.pos, 3));
    g.setAttribute('normal', new THREE.Float32BufferAttribute(this.nor, 3));
    g.setAttribute('aLight', new THREE.Float32BufferAttribute(this.light, 1));
    g.setAttribute('aLight0', new THREE.Float32BufferAttribute(this.light0, 1));
    g.setAttribute('aMove', new THREE.Float32BufferAttribute(this.move, 2));
    g.setAttribute('aAO', new THREE.Float32BufferAttribute(this.ao, 1));
    g.setAttribute('aWarm', new THREE.Float32BufferAttribute(this.warm, 1));
    g.setAttribute('aFlick', new THREE.Float32BufferAttribute(this.flick, 2));
    g.setIndex(this.idx);
    g.computeBoundingSphere();
    return g;
  }
}

const cols = (len: number) => Math.max(1, Math.ceil(len / 0.45));
const WALL_ROWS = [0, 0.03, 0.12, 0.4, 0.62, 0.84, 0.95, 0.985, 1];

/** Sample positions along a face of length len: regular ≤0.45 m, refined at the ends and at junction edges. */
function samples(len: number, edges: number[] = []): number[] {
  const out: number[] = [];
  const n = Math.max(1, Math.ceil(len / 0.45));
  for (let i = 0; i <= n; i++) out.push((i / n) * len);
  for (const e of [0, len, ...edges]) for (const o of [-0.35, -0.16, -0.06, 0, 0.06, 0.16, 0.35]) out.push(e + o);
  const s = out.filter((v) => v >= 0 && v <= len).sort((a, b) => a - b);
  const res: number[] = [];
  for (const v of s) if (!res.length || v - res[res.length - 1] > 0.025 || v === len) res.push(v);
  if (res[res.length - 1] !== len) res.push(len);
  return res;
}

/** Positions along a face where another solid meets it (T-junctions). */
function junctions(si: SolidIndex, axis: 'x' | 'z', line: number, a: number, b: number): number[] {
  const out: number[] = [];
  const mid = axis === 'x' ? si.near((a + b) / 2, line) : si.near(line, (a + b) / 2);
  const cand = new Set<number>(mid);
  for (let t = a; t <= b; t += 1.5) for (const i of axis === 'x' ? si.near(t, line) : si.near(line, t)) cand.add(i);
  for (const i of cand) {
    const r = si.rects[i];
    const lo = axis === 'x' ? r.z0 : r.x0, hi = axis === 'x' ? r.z1 : r.x1;
    if (line < lo - 0.03 || line > hi + 0.03) continue;
    const e0 = axis === 'x' ? r.x0 : r.z0, e1 = axis === 'x' ? r.x1 : r.z1;
    for (const e of [e0, e1]) if (e > a + 0.02 && e < b - 0.02) out.push(e - a);
  }
  return out;
}

interface Skip { nx?: boolean; px?: boolean; nz?: boolean; pz?: boolean }
/** Axis-aligned box sides (no top/bottom). Faces buried in another solid can be skipped. */
function boxSides(b: Builder, si: SolidIndex | null, x0: number, z0: number, x1: number, z1: number, y0: number, y1: number, rows: number[], skip: Skip = {}) {
  const h = y1 - y0;
  const lx = x1 - x0, lz = z1 - z0;
  const jx = (z: number) => (si ? junctions(si, 'x', z, x0, x1) : []);
  const jz = (x: number) => (si ? junctions(si, 'z', x, z0, z1) : []);
  if (!skip.pz) b.grid([x0, y0, z1], [1, 0, 0], [0, 1, 0], samples(lx, jx(z1)), h, [0, 0, 1], rows);
  if (!skip.nz) b.grid([x0, y0, z0], [1, 0, 0], [0, 1, 0], samples(lx, jx(z0)), h, [0, 0, -1], rows);
  if (!skip.nx) b.grid([x0, y0, z0], [0, 0, 1], [0, 1, 0], samples(lz, jz(x0)), h, [-1, 0, 0], rows);
  if (!skip.px) b.grid([x1, y0, z0], [0, 0, 1], [0, 1, 0], samples(lz, jz(x1)), h, [1, 0, 0], rows);
}

/**
 * How a wall end meets its surroundings: a free end gets a cap and the usual half-thickness
 * overrun; an end buried in another solid gets no cap (it would only z-fight); an end that
 * continues collinearly into another wall stops exactly at the shared point.
 */
function endInfo(si: SolidIndex, w: Wall, self: Rect, end: 0 | 1): { ext: number; cap: boolean } {
  const h = WALL_T / 2;
  const horiz = w.z0 === w.z1;
  const dir = end ? 1 : -1;
  const ex = end ? w.x1 : w.x0, ez = end ? w.z1 : w.z0;
  const k = si.containing(horiz ? ex + dir * 0.02 : ex, horiz ? ez : ez + dir * 0.02, self);
  if (k < 0) return { ext: h, cap: true };
  const r = si.rects[k];
  const collinear = horiz
    ? Math.abs(r.z0 - (ez - h)) < 0.005 && Math.abs(r.z1 - (ez + h)) < 0.005 && r.x1 - r.x0 > r.z1 - r.z0
    : Math.abs(r.x0 - (ex - h)) < 0.005 && Math.abs(r.x1 - (ex + h)) < 0.005 && r.z1 - r.z0 > r.x1 - r.x0;
  return { ext: collinear ? 0 : h, cap: false };
}

/** What a region renders: its walls, arch walls and pillars. */
export interface WallSet { walls: Wall[]; archWalls: ArchWall[]; pillars: Pillar[] }
export interface Moving { wall: number; tag: MoveTag; map0: ((p: V3) => V3) | null; map1?: ((p: V3) => V3) | null }

/** Run a sliced build to the end. */
export function drain<T>(it: Generator<void, T>): T {
  let s = it.next();
  while (!s.done) s = it.next();
  return s.value;
}

/** Vertices lit per slice of a sliced build (a few milliseconds of work). */
export const LIGHT_SLICE = 600;

export function buildWalls(L: WallSet, light: LightView, light0: LightView | null, si: SolidIndex, moving: Moving | null = null) {
  return drain(buildWallsSteps(L, light, light0, si, moving));
}

/**
 * Wall, pillar and arch geometry of a region, built in slices: a step per wall element, then its
 * vertex light a slice at a time (the same values, in the same order, as all at once).
 */
export function* buildWallsSteps(L: WallSet, light: LightView, light0: LightView | null, si: SolidIndex, moving: Moving | null = null): Generator<void, { walls: THREE.BufferGeometry; baseboards: THREE.BufferGeometry }> {
  const walls = new Builder(light, light0, si);
  const base = new Builder(light, light0, si);
  const h = WALL_T / 2;
  const addBase = (x0: number, z0: number, x1: number, z1: number, skip: Skip = {}) => {
    const t = BASE_T;
    boxSides(base, si, x0 - (skip.nx ? 0 : t), z0 - (skip.nz ? 0 : t), x1 + (skip.px ? 0 : t), z1 + (skip.pz ? 0 : t), 0, BASE_H, [0, 1], skip);
    // slim top edge (rounded-over in reality; a narrow strip here)
    base.grid([x0 - t, BASE_H, z0 - t], [1, 0, 0], [0, 0, 1], samples(x1 - x0 + 2 * t), z1 - z0 + 2 * t, [0, 1, 0], [0, 1]);
  };

  for (let k = 0; k < L.walls.length; k++) {
    const w = L.walls[k];
    const self = { x0: w.x0 - h, z0: w.z0 - h, x1: w.x1 + h, z1: w.z1 + h };
    const e0 = endInfo(si, w, self, 0), e1 = endInfo(si, w, self, 1);
    const horiz = w.z0 === w.z1;
    const x0 = horiz ? w.x0 - e0.ext : w.x0 - h, x1 = horiz ? w.x1 + e1.ext : w.x1 + h;
    const z0 = horiz ? w.z0 - h : w.z0 - e0.ext, z1 = horiz ? w.z1 + h : w.z1 + e1.ext;
    const skip: Skip = horiz ? { nx: !e0.cap, px: !e1.cap } : { nz: !e0.cap, pz: !e1.cap };
    const mv = moving && moving.wall === k ? moving : null;
    walls.tag = base.tag = mv ? mv.tag : null;
    walls.map0 = base.map0 = mv ? mv.map0 : null;
    walls.map1 = base.map1 = mv ? mv.map1 ?? null : null;
    boxSides(walls, si, x0, z0, x1, z1, 0, CEIL, WALL_ROWS, skip);
    addBase(x0, z0, x1, z1, skip);
    yield;
  }
  walls.tag = base.tag = null;
  walls.map0 = base.map0 = null;
  walls.map1 = base.map1 = null;

  for (const p of L.pillars) {
    const s = p.s / 2;
    boxSides(walls, si, p.x - s, p.z - s, p.x + s, p.z + s, 0, CEIL, WALL_ROWS);
    addBase(p.x - s, p.z - s, p.x + s, p.z + s);
  }

  for (const aw of L.archWalls) {
    const ht = aw.t / 2;
    // free ends of an arch screen get an end face (ends buried in a wall do not)
    const probe = (s: number, d: number) => (aw.axis === 'x' ? si.containing(s + d * 0.03, aw.at, null) : si.containing(aw.at, s + d * 0.03, null));
    const ownRect = aw.axis === 'x' ? { x0: aw.a, z0: aw.at - ht, x1: aw.b, z1: aw.at + ht } : { x0: aw.at - ht, z0: aw.a, x1: aw.at + ht, z1: aw.b };
    const buried = (s: number, d: number) => {
      const k = probe(s, d);
      if (k < 0) return false;
      const r = si.rects[k];
      return !(r.x0 >= ownRect.x0 - 1e-6 && r.x1 <= ownRect.x1 + 1e-6 && r.z0 >= ownRect.z0 - 1e-6 && r.z1 <= ownRect.z1 + 1e-6);
    };
    buildArchWall(walls, aw, (s0, s1) => {
      if (aw.axis === 'x') addBase(s0, aw.at - ht, s1, aw.at + ht);
      else addBase(aw.at - ht, s0, aw.at + ht, s1);
    }, [!buried(aw.a, -1), !buried(aw.b, 1)]);
    yield;
  }

  yield* walls.lightSteps(LIGHT_SLICE);
  yield* base.lightSteps(LIGHT_SLICE);
  return { walls: walls.geometry(), baseboards: base.geometry() };
}

/** Wall with round-headed openings. Built in (s along wall, y, t across wall) then mapped to world. */
function buildArchWall(b: Builder, aw: ArchWall, addBase: (s0: number, s1: number) => void, caps: [boolean, boolean] = [false, false]) {
  const h = aw.t / 2;
  const map = (s: number, y: number, t: number): V3 => (aw.axis === 'x' ? [s, y, aw.at + t] : [aw.at + t, y, s]);
  const mapN = (ns: number, ny: number, nt: number): V3 => (aw.axis === 'x' ? [ns, ny, nt] : [nt, ny, ns]);
  const ROWS = 6;
  const column = (bottom: number) => Array.from({ length: ROWS }, (_, k) => bottom + ((CEIL - bottom) * k) / (ROWS - 1));
  const faceStrip = (ss: number[], bottoms: number[]) => {
    for (const side of [1, -1]) {
      const n = mapN(0, 0, side);
      for (let i = 0; i < ss.length - 1; i++) {
        const c0 = column(bottoms[i]), c1 = column(bottoms[i + 1]);
        for (let k = 0; k < ROWS - 1; k++) {
          const q: V3[] = [map(ss[i], c0[k], side * h), map(ss[i + 1], c1[k], side * h), map(ss[i + 1], c1[k + 1], side * h), map(ss[i], c0[k + 1], side * h)];
          // ensure outward winding
          const flip = (aw.axis === 'x' ? side > 0 : side < 0);
          if (flip) b.quad(q, [n, n, n, n]);
          else b.quad([q[0], q[3], q[2], q[1]], [n, n, n, n]);
        }
      }
    }
  };
  let cur = aw.a;
  for (const ar of aw.arches) {
    const r = ar.w / 2;
    const s0 = ar.c - r, s1 = ar.c + r;
    // solid stretch before the arch
    const nseg = cols(s0 - cur);
    const ss = Array.from({ length: nseg + 1 }, (_, i) => cur + ((s0 - cur) * i) / nseg);
    faceStrip(ss, ss.map(() => 0));
    addBase(cur, s0);
    // arch spandrel and soffit
    const N = 24;
    const as: number[] = [], tops: number[] = [];
    for (let i = 0; i <= N; i++) {
      const a = Math.PI - (Math.PI * i) / N;
      as.push(ar.c + Math.cos(a) * r);
      tops.push(ar.spring + Math.sin(a) * r);
    }
    faceStrip(as, tops);
    for (let i = 0; i < N; i++) {
      const n0 = mapN((ar.c - as[i]) / r, (ar.spring - tops[i]) / r, 0);
      const n1 = mapN((ar.c - as[i + 1]) / r, (ar.spring - tops[i + 1]) / r, 0);
      const q: V3[] = [map(as[i], tops[i], -h), map(as[i], tops[i], h), map(as[i + 1], tops[i + 1], h), map(as[i + 1], tops[i + 1], -h)];
      if (aw.axis === 'x') b.quad([q[0], q[3], q[2], q[1]], [n0, n1, n1, n0]);
      else b.quad(q, [n0, n0, n1, n1]);
    }
    // jambs below the springing line
    for (const [s, dir] of [[s0, 1], [s1, -1]] as const) {
      const n = mapN(dir, 0, 0);
      const q: V3[] = [map(s, 0, -h), map(s, 0, h), map(s, ar.spring, h), map(s, ar.spring, -h)];
      const flip = (aw.axis === 'x') === (dir > 0);
      if (flip) b.quad(q, [n, n, n, n]);
      else b.quad([q[0], q[3], q[2], q[1]], [n, n, n, n]);
    }
    cur = s1;
  }
  const nseg = cols(aw.b - cur);
  const ss = Array.from({ length: nseg + 1 }, (_, i) => cur + ((aw.b - cur) * i) / nseg);
  faceStrip(ss, ss.map(() => 0));
  addBase(cur, aw.b);
  // end faces of a free-standing arch screen
  for (const [s, dir, on] of [[aw.a, -1, caps[0]], [aw.b, 1, caps[1]]] as const) {
    if (!on) continue;
    const n = mapN(dir, 0, 0);
    const rows = [0, 0.12, 0.4, 0.84, 0.985, 1].map((f) => f * CEIL);
    for (let k = 0; k < rows.length - 1; k++) {
      const q: V3[] = [map(s, rows[k], -h), map(s, rows[k], h), map(s, rows[k + 1], h), map(s, rows[k + 1], -h)];
      b.quad(q, [n, n, n, n]);
    }
  }
}

/** Outline of the whole floor plate, with openings (shape space: x, sy * z). */
function plate(openings: [number, number][][], sy: number) {
  const shape = new THREE.Shape();
  const E = HALF + 0.2;
  shape.moveTo(-E, E);
  shape.lineTo(E, E);
  shape.lineTo(E, -E);
  shape.lineTo(-E, -E);
  shape.closePath();
  for (const pts of openings) {
    const path = new THREE.Path();
    pts.forEach(([x, z], i) => (i === 0 ? path.moveTo(x, sy * z) : path.lineTo(x, sy * z)));
    path.closePath();
    shape.holes.push(path);
  }
  return new THREE.ShapeGeometry(shape, 1);
}
const rectPts = (r: Rect): [number, number][] => [[r.x0, r.z0], [r.x1, r.z0], [r.x1, r.z1], [r.x0, r.z1]];

/**
 * The shared carpet: open over floor holes (their pits show through) and over the service
 * passages, which bring their own floor (cut here in geometry, not per pixel in the shader).
 */
export function buildFloor(L: { holes: Hole[] }, cuts: Rect[] = []) {
  const g = plate([...L.holes.map((h) => h.pts), ...cuts.map(rectPts)], -1);
  g.rotateX(-Math.PI / 2);
  return g;
}

export function buildPits(L: { holes: Hole[] }) {
  const pos: number[] = [], nor: number[] = [];
  const DEPTH = 3.5;
  for (const hole of L.holes) {
    const n = hole.pts.length;
    for (let k = 0; k < n; k++) {
      const [ax, az] = hole.pts[k], [bx, bz] = hole.pts[(k + 1) % n];
      let nx = -(bz - az), nz = bx - ax;
      const len = Math.hypot(nx, nz);
      nx /= len; nz /= len;
      const mx = (ax + bx) / 2, mz = (az + bz) / 2;
      if ((hole.cx - mx) * nx + (hole.cz - mz) * nz < 0) { nx = -nx; nz = -nz; }
      const quad = [[ax, 0, az], [bx, 0, bz], [bx, -DEPTH, bz], [ax, 0, az], [bx, -DEPTH, bz], [ax, -DEPTH, az]];
      for (const p of quad) { pos.push(...p); nor.push(nx, 0, nz); }
    }
    // bottom
    for (let k = 0; k < n; k++) {
      const [ax, az] = hole.pts[k], [bx, bz] = hole.pts[(k + 1) % n];
      pos.push(hole.cx, -DEPTH, hole.cz, ax, -DEPTH, az, bx, -DEPTH, bz);
      nor.push(0, 1, 0, 0, 1, 0, 0, 1, 0);
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
  return g;
}

/** The shared suspended ceiling (facing down), open over the service passages. */
export function buildCeiling(cuts: Rect[] = []) {
  const g = plate(cuts.map(rectPts), 1);
  g.rotateX(Math.PI / 2);
  g.translate(0, CEIL, 0);
  return g;
}

export const RECESS = 0.06; // troffer housing depth above the ceiling plane

/** Per-tile mask of the ceiling grid: 1 where a troffer replaces the tile (the ceiling shader cuts it out). */
export const MASK_N = 168;
const MASK_OFF = 84; // tile index offset: tile i covers [ (i-84)*0.6, (i-83)*0.6 )
export function ceilingMask(fixtures: Fixture[]) {
  const t = new THREE.DataTexture(maskData(fixtures), MASK_N, MASK_N, THREE.RedFormat, THREE.UnsignedByteType);
  t.magFilter = t.minFilter = THREE.NearestFilter;
  t.needsUpdate = true;
  return t;
}
export function maskData(fixtures: Fixture[]) {
  const d = new Uint8Array(MASK_N * MASK_N);
  for (const f of fixtures) {
    const hx = f.alongX ? 0.6 : 0.3, hz = f.alongX ? 0.3 : 0.6;
    for (let x = f.x - hx + 0.3; x < f.x + hx; x += 0.6)
      for (let z = f.z - hz + 0.3; z < f.z + hz; z += 0.6) {
        const i = Math.floor(x / 0.6) + MASK_OFF, j = Math.floor(z / 0.6) + MASK_OFF;
        if (i >= 0 && j >= 0 && i < MASK_N && j < MASK_N) d[j * MASK_N + i] = 255;
      }
  }
  return d;
}

/** Open steel housings (four inner sides) for the recessed troffers. */
export function buildHousings(fixtures: Fixture[], material: THREE.Material) {
  const pos: number[] = [], nor: number[] = [];
  const quad = (a: number[], b: number[], c: number[], d: number[], n: number[]) => {
    for (const p of [a, b, c, a, c, d]) { pos.push(...p); nor.push(...n); }
  };
  const y0 = CEIL, y1 = CEIL + RECESS;
  for (const f of fixtures) {
    const hx = f.alongX ? 0.6 : 0.3, hz = f.alongX ? 0.3 : 0.6;
    const x0 = f.x - hx, x1 = f.x + hx, z0 = f.z - hz, z1 = f.z + hz;
    quad([x0, y0, z0], [x0, y1, z0], [x0, y1, z1], [x0, y0, z1], [1, 0, 0]);
    quad([x1, y0, z1], [x1, y1, z1], [x1, y1, z0], [x1, y0, z0], [-1, 0, 0]);
    quad([x1, y0, z0], [x1, y1, z0], [x0, y1, z0], [x0, y0, z0], [0, 0, 1]);
    quad([x0, y0, z1], [x0, y1, z1], [x1, y1, z1], [x1, y0, z1], [0, 0, -1]);
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
  const m = new THREE.Mesh(g, material);
  m.frustumCulled = false;
  return m;
}

export function buildTroffers(fixtures: Fixture[], material: THREE.Material, before: Fixture[] | null = null) {
  const g = new THREE.PlaneGeometry(0.6, 1.2);
  g.rotateX(Math.PI / 2); // face down; local v along +Z
  const n = fixtures.length;
  const intensity = new Float32Array(n), intensity0 = new Float32Array(n), slot = new Float32Array(n), warm = new Float32Array(n);
  const key = (f: Fixture) => `${f.x.toFixed(3)},${f.z.toFixed(3)},${f.alongX}`;
  const prev = new Map((before ?? []).map((f) => [key(f), f.off ? 0 : f.intensity]));
  const mesh = new THREE.InstancedMesh(g, material, n);
  const m = new THREE.Matrix4();
  const q = new THREE.Quaternion();
  const up = new THREE.Vector3(0, 1, 0);
  fixtures.forEach((f, i) => {
    q.setFromAxisAngle(up, f.alongX ? Math.PI / 2 : 0);
    m.compose(new THREE.Vector3(f.x, CEIL + RECESS - 0.002, f.z), q, new THREE.Vector3(1, 1, 1));
    mesh.setMatrixAt(i, m);
    intensity[i] = f.off ? 0 : f.intensity;
    intensity0[i] = before ? prev.get(key(f)) ?? intensity[i] : intensity[i];
    slot[i] = f.flicker;
    warm[i] = f.warmth;
  });
  g.setAttribute('aIntensity', new THREE.InstancedBufferAttribute(intensity, 1));
  g.setAttribute('aIntensity0', new THREE.InstancedBufferAttribute(intensity0, 1));
  g.setAttribute('aSlot', new THREE.InstancedBufferAttribute(slot, 1));
  g.setAttribute('aTubeWarm', new THREE.InstancedBufferAttribute(warm, 1));
  mesh.frustumCulled = false;
  return mesh;
}
