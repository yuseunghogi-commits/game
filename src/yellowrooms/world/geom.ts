// Geometry rules shared by generation, validation, visibility and lighting.
// Every element is an axis-aligned "solid": a centreline (possibly a point) with a thickness.
// Rule for any two solids: they are joined (T, L, plus or collinear end-to-end), or they keep
// a clear gap of at least 0.9 m (doorways in one wall line: 0.6 m). Anything else is a defect.
import { ArchWall, HALF, Pillar, Rect, WALL_T, Wall } from '../layout';
import { archSolids } from '../lighting';
import type { RegionContent } from './types';
import { passageSolids } from './passage';

export interface Solid {
  x0: number; z0: number; x1: number; z1: number; // centreline
  t: number;
  kind: 'wall' | 'arch' | 'pillar';
  owner: number; // region index, -1 = shell
  /** arch walls: solid intervals along the axis (piers) */
  piers?: [number, number][];
}

export const EPS = 0.02;
export const CLEAR = 0.9; // minimum clear gap between unrelated solids
export const DOOR_CLEAR = 0.6; // minimum clear opening between pieces of one wall line
export const PILLAR_CLEAR = 0.7;

export const wallSolid = (w: Wall, owner: number): Solid => ({ ...w, t: WALL_T, kind: 'wall', owner });
export const archSolid = (aw: ArchWall, owner: number): Solid =>
  aw.axis === 'x'
    ? { x0: aw.a, z0: aw.at, x1: aw.b, z1: aw.at, t: aw.t, kind: 'arch', owner, piers: archSolids(aw) }
    : { x0: aw.at, z0: aw.a, x1: aw.at, z1: aw.b, t: aw.t, kind: 'arch', owner, piers: archSolids(aw) };
export const pillarSolid = (p: Pillar, owner: number): Solid => ({ x0: p.x, z0: p.z, x1: p.x, z1: p.z, t: p.s, kind: 'pillar', owner });

export function contentSolids(c: Partial<RegionContent> & Pick<RegionContent, 'walls' | 'archWalls' | 'pillars'>, owner: number): Solid[] {
  return [
    ...c.walls.map((w) => wallSolid(w, owner)), ...c.archWalls.map((a) => archSolid(a, owner)), ...c.pillars.map((p) => pillarSolid(p, owner)),
    ...(c.passages ?? []).flatMap((p) => passageSolids(p, owner)),
  ];
}

export const rectOf = (s: Solid): Rect => ({ x0: s.x0 - s.t / 2, z0: s.z0 - s.t / 2, x1: s.x1 + s.t / 2, z1: s.z1 + s.t / 2 });

/** Light-blocking footprints of a solid (arch walls: piers only). */
export function blockRects(s: Solid): Rect[] {
  if (s.kind !== 'arch' || !s.piers) return [rectOf(s)];
  const h = s.t / 2;
  const alongX = s.z0 === s.z1;
  return s.piers.map(([p, q]) => (alongX ? { x0: p, z0: s.z0 - h, x1: q, z1: s.z0 + h } : { x0: s.x0 - h, z0: p, x1: s.x0 + h, z1: q }));
}

export function rectGap(a: Rect, b: Rect) {
  const dx = Math.max(b.x0 - a.x1, a.x0 - b.x1, 0);
  const dz = Math.max(b.z0 - a.z1, a.z0 - b.z1, 0);
  return Math.hypot(dx, dz);
}
export const rectsOverlap = (a: Rect, b: Rect, m = 0) => a.x0 < b.x1 + m && a.x1 > b.x0 - m && a.z0 < b.z1 + m && a.z1 > b.z0 - m;
export const grow = (r: Rect, m: number): Rect => ({ x0: r.x0 - m, z0: r.z0 - m, x1: r.x1 + m, z1: r.z1 + m });
export const union = (a: Rect, b: Rect): Rect => ({ x0: Math.min(a.x0, b.x0), z0: Math.min(a.z0, b.z0), x1: Math.max(a.x1, b.x1), z1: Math.max(a.z1, b.z1) });
export const inRect = (r: Rect, x: number, z: number, m = 0) => x >= r.x0 - m && x <= r.x1 + m && z >= r.z0 - m && z <= r.z1 + m;

const horiz = (s: Solid) => s.z0 === s.z1 && s.x1 > s.x0;
const vert = (s: Solid) => s.x0 === s.x1 && s.z1 > s.z0;

/** Is point (px,pz) on the centreline of s (arch walls: only on a pier)? */
function onLine(px: number, pz: number, s: Solid) {
  if (s.kind === 'pillar') return false;
  if (horiz(s)) {
    if (Math.abs(pz - s.z0) > EPS || px < s.x0 - EPS || px > s.x1 + EPS) return false;
    return !s.piers || s.piers.some(([p, q]) => px >= p - EPS && px <= q + EPS);
  }
  if (vert(s)) {
    if (Math.abs(px - s.x0) > EPS || pz < s.z0 - EPS || pz > s.z1 + EPS) return false;
    return !s.piers || s.piers.some(([p, q]) => pz >= p - EPS && pz <= q + EPS);
  }
  return false;
}
const endsOn = (a: Solid, b: Solid) => onLine(a.x0, a.z0, b) || onLine(a.x1, a.z1, b);

/** Returns null when the pair is acceptable, otherwise a short reason. */
export function pairDefect(a: Solid, b: Solid): string | null {
  const ra = rectOf(a), rb = rectOf(b);
  const g = rectGap(ra, rb);
  if (g >= CLEAR) return null;
  if (a.kind === 'pillar' || b.kind === 'pillar') return g >= PILLAR_CLEAR ? null : 'pillar-clearance';
  const ha = horiz(a), hb = horiz(b);
  if (ha === hb) {
    const same = ha ? Math.abs(a.z0 - b.z0) < EPS : Math.abs(a.x0 - b.x0) < EPS;
    if (same && Math.abs(a.t - b.t) < 1e-6) {
      const [a0, a1, b0, b1] = ha ? [a.x0, a.x1, b.x0, b.x1] : [a.z0, a.z1, b.z0, b.z1];
      if (a1 > b0 + EPS && b1 > a0 + EPS) return 'collinear-overlap';
      if (Math.abs(a1 - b0) <= EPS || Math.abs(b1 - a0) <= EPS) return null; // continues end-to-end
      const clear = Math.max(b0 - a1, a0 - b1) - a.t;
      return clear >= DOOR_CLEAR ? null : 'narrow-door';
    }
    return g > 0 ? 'parallel-clearance' : 'parallel-overlap';
  }
  // perpendicular: T / L joint, or a crossing
  if (endsOn(a, b) || endsOn(b, a)) return null;
  const [h, v] = ha ? [a, b] : [b, a];
  if (v.x0 > h.x0 + EPS && v.x0 < h.x1 - EPS && h.z0 > v.z0 + EPS && h.z0 < v.z1 - EPS) {
    // crossing: only plain walls may cross (an arch opening must never be cut)
    return a.kind === 'wall' && b.kind === 'wall' ? null : 'arch-crossing';
  }
  return g > 0 ? 'near-miss' : 'bad-joint';
}

/** Spatial hash for "solids near here" queries. */
export class SolidHash {
  private cell = 3;
  private n = Math.ceil((2 * HALF + 8) / 3);
  private b: number[][];
  constructor(public solids: Solid[]) {
    this.b = Array.from({ length: this.n * this.n }, () => []);
    solids.forEach((s, i) => this.insert(s, i));
  }
  private ci(v: number) { return Math.max(0, Math.min(this.n - 1, Math.floor((v + HALF + 4) / this.cell))); }
  private insert(s: Solid, i: number) {
    const r = grow(rectOf(s), CLEAR);
    for (let j = this.ci(r.z0); j <= this.ci(r.z1); j++) for (let k = this.ci(r.x0); k <= this.ci(r.x1); k++) this.b[j * this.n + k].push(i);
  }
  near(r: Rect): Set<number> {
    const out = new Set<number>();
    for (let j = this.ci(r.z0); j <= this.ci(r.z1); j++) for (let k = this.ci(r.x0); k <= this.ci(r.x1); k++) for (const i of this.b[j * this.n + k]) out.add(i);
    return out;
  }
}

export interface Defect { a: Solid; b: Solid | null; reason: string }

/** Check every pair that involves at least one of `fresh` against `fresh` + `others`; also region containment. */
export function findDefects(fresh: Solid[], others: Solid[], regionRect?: (owner: number) => Rect | null): Defect[] {
  const all = [...fresh, ...others];
  const hash = new SolidHash(all);
  const out: Defect[] = [];
  fresh.forEach((a, ia) => {
    if (a.kind !== 'pillar') {
      const len = a.x1 - a.x0 + (a.z1 - a.z0);
      if (len < 0.45 - 1e-6) out.push({ a, b: null, reason: 'sliver' });
    }
    const rr = regionRect?.(a.owner);
    if (rr) {
      const r = rectOf(a);
      // line walls sit on the boundary; everything else stays inside the region (thickness may overhang a line)
      if (a.x0 < rr.x0 - EPS || a.x1 > rr.x1 + EPS || a.z0 < rr.z0 - EPS || a.z1 > rr.z1 + EPS || r.x0 < rr.x0 - a.t || r.z0 < rr.z0 - a.t) out.push({ a, b: null, reason: 'outside-region' });
    }
    for (const ib of hash.near(rectOf(a))) {
      if (ib === ia || (ib < fresh.length && ib < ia)) continue;
      const b = all[ib];
      const d = pairDefect(a, b);
      if (d) out.push({ a, b, reason: d });
    }
  });
  return out;
}

// --------------------------------------------------------------------------- coarse occupancy
export const OCC = 0.2;
export const ON = Math.round((2 * HALF) / OCC) + 2; // cells per side (one guard cell each side)

export const cellOf = (v: number) => Math.floor((v + HALF) / OCC) + 1;
export const cellCentre = (c: number) => (c - 1 + 0.5) * OCC - HALF;

export class OccGrid {
  data = new Uint8Array(ON * ON);
  constructor() {
    // guard ring is solid
    for (let k = 0; k < ON; k++) this.data[k] = this.data[(ON - 1) * ON + k] = this.data[k * ON] = this.data[k * ON + ON - 1] = 1;
  }
  clone() { const g = new OccGrid(); g.data.set(this.data); return g; }
  rect(r: Rect, v = 1, clip?: Rect) {
    let x0 = r.x0, z0 = r.z0, x1 = r.x1, z1 = r.z1;
    if (clip) { x0 = Math.max(x0, clip.x0); z0 = Math.max(z0, clip.z0); x1 = Math.min(x1, clip.x1); z1 = Math.min(z1, clip.z1); if (x1 < x0 || z1 < z0) return; }
    const i0 = Math.max(1, cellOf(x0)), i1 = Math.min(ON - 2, cellOf(x1));
    const j0 = Math.max(1, cellOf(z0)), j1 = Math.min(ON - 2, cellOf(z1));
    for (let j = j0; j <= j1; j++) this.data.fill(v, j * ON + i0, j * ON + i1 + 1);
  }
  /** Rebuild the cells of `win` from the given solids. */
  refresh(win: Rect, solids: Solid[]) {
    this.rect(win, 0);
    for (const s of solids) for (const b of blockRects(s)) if (rectsOverlap(b, win)) this.rect(b, 1, win);
  }
  at(x: number, z: number) {
    const i = cellOf(x), j = cellOf(z);
    if (i < 0 || j < 0 || i >= ON || j >= ON) return 1;
    return this.data[j * ON + i];
  }
}

export function occFromSolids(solids: Solid[]): OccGrid {
  const g = new OccGrid();
  for (const s of solids) for (const b of blockRects(s)) g.rect(b);
  return g;
}

/**
 * Free-space components. Returns the area (m²) of every component other than the largest
 * that touches `win` — i.e. pockets sealed off by the change being checked.
 *
 * Components are found from runs of free cells along each row, joined to the runs they touch in
 * the row before (union-find), and reported in the order of their first cell, as a cell-by-cell
 * flood fill in scan order would number them (ties for the largest go to the first).
 */
export function sealedPockets(g: OccGrid, win: Rect): number[] {
  const data = g.data;
  const wi0 = cellOf(win.x0), wi1 = cellOf(win.x1), wj0 = cellOf(win.z0), wj1 = cellOf(win.z1);
  const R = runs;
  let n = 0;
  let prev0 = 0, prev1 = 0; // runs of the previous row: [prev0, prev1)
  // the guard ring is solid: rows 1..ON-2, and a run never reaches a row's ends
  for (let j = 1; j < ON - 1; j++) {
    const row = j * ON;
    const cur0 = n;
    let p = prev0;
    for (let i = 1; i < ON - 1; i++) {
      if (data[row + i]) continue;
      const a = i;
      while (!data[row + i + 1]) i++;
      const b = i;
      if (n === R.a.length) growRuns();
      R.a[n] = a; R.b[n] = b; R.parent[n] = n;
      R.size[n] = b - a + 1;
      R.first[n] = row + a;
      R.touch[n] = j >= wj0 && j <= wj1 && b >= wi0 && a <= wi1 ? 1 : 0;
      // runs of the row before that share a column with this one (4-connectivity)
      while (p < prev1 && R.b[p] < a) p++;
      for (let q = p; q < prev1 && R.a[q] <= b; q++) unionRuns(q, n);
      // the last of them may also reach the next run of this row
      if (p < prev1 && R.b[p] <= b) p++;
      n++;
    }
    prev0 = cur0; prev1 = n;
  }
  // per component (root): cells, first cell, window contact
  const roots: number[] = [];
  for (let r = 0; r < n; r++) {
    const root = findRun(r);
    if (root === r) { roots.push(r); continue; }
    R.size[root] += R.size[r];
    if (R.first[r] < R.first[root]) R.first[root] = R.first[r];
    R.touch[root] |= R.touch[r];
  }
  roots.sort((x, y) => R.first[x] - R.first[y]);
  let big = 0;
  for (let k = 1; k < roots.length; k++) if (R.size[roots[k]] > R.size[roots[big]]) big = k;
  const out: number[] = [];
  for (let k = 0; k < roots.length; k++) if (k !== big && R.touch[roots[k]]) out.push(R.size[roots[k]] * OCC * OCC);
  return out;
}
/** scratch run table of sealedPockets (reused: a call runs to completion before the next starts) */
const runs = { a: new Int32Array(1 << 15), b: new Int32Array(1 << 15), parent: new Int32Array(1 << 15), size: new Int32Array(1 << 15), first: new Int32Array(1 << 15), touch: new Uint8Array(1 << 15) };
function growRuns() {
  const m = runs.a.length * 2;
  const re = <T extends Int32Array | Uint8Array>(x: T): T => { const y = new (x.constructor as { new (n: number): T })(m); y.set(x); return y; };
  runs.a = re(runs.a); runs.b = re(runs.b); runs.parent = re(runs.parent); runs.size = re(runs.size); runs.first = re(runs.first); runs.touch = re(runs.touch);
}
function findRun(x: number): number {
  const P = runs.parent;
  let r = x;
  while (P[r] !== r) r = P[r];
  while (P[x] !== r) { const nx = P[x]; P[x] = r; x = nx; }
  return r;
}
function unionRuns(x: number, y: number) {
  const a = findRun(x), b = findRun(y);
  if (a !== b) runs.parent[Math.max(a, b)] = Math.min(a, b);
}
