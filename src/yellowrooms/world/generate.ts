// Procedural reconstruction of regions. A transaction regenerates one or more regions together
// with shared parameters, so a multi-region change follows one architectural logic (aligned
// galleries, a common cell module, repeated door rhythms). Output is repaired against the rules
// in geom.ts and checked for sealed pockets before it is accepted; failure means "no change".
import { ArchWall, Arch as ArchOpening, HALF, Hole, Pillar, Rect, WALL_T, Wall } from '../layout';
import { Fixture, placeRoomFixtures } from '../lighting';
import { Rng, hash2, mulberry32, pick, range } from '../rng';
import { CLEAR, EPS, Solid, blockRects, contentSolids, findDefects, grow, rectGap, rectOf, sealedPockets, wallSolid } from './geom';
import type { Passage, RegionContent } from './types';
import { approaches, clearZone, fitPassage, footprint, passageFits, passageSolids } from './passage';
import { RN, RS, Snapshot, World, cloneContent, contentBounds } from './world';

/** Resolved recipe for one region of a transaction. */
export interface Recipe {
  archetype: string;
  /** shared by every region of the transaction */
  params: Record<string, number | string>;
  /**
   * modifiers from combined phenomena: thin, dense, mirror, dim, bright, keep-interior.
   * params.passage: 'keep' (keep params.passageId where it is if it still fits, else re-place it),
   * 'new' (add a passage), 'none' (no passage); absent = keep whatever the region has.
   */
  mods: string[];
  source?: Snapshot; // echo
}

const SNAP = 0.15;
const snap = (v: number) => Math.round(v / SNAP) * SNAP;

// ------------------------------------------------------------------ interval helpers
type Iv = [number, number];
function subtract(ivs: Iv[], cut: Iv[]): Iv[] {
  let out = ivs;
  for (const [p, q] of cut) {
    const next: Iv[] = [];
    for (const [a, b] of out) {
      if (q <= a || p >= b) { next.push([a, b]); continue; }
      if (p > a) next.push([a, p]);
      if (q < b) next.push([q, b]);
    }
    out = next;
  }
  return out;
}
function unite(ivs: Iv[]): Iv[] {
  const s = [...ivs].sort((m, n) => m[0] - n[0]);
  const out: Iv[] = [];
  for (const iv of s) {
    const l = out[out.length - 1];
    if (l && iv[0] <= l[1] + 1e-6) l[1] = Math.max(l[1], iv[1]);
    else out.push([iv[0], iv[1]]);
  }
  return out;
}
const clipIv = (ivs: Iv[], a: number, b: number) => ivs.map(([p, q]) => [Math.max(a, p), Math.min(b, q)] as Iv).filter(([p, q]) => q - p > 1e-6);

/** Openings along [a,b] for an ordinary partition. */
function carve(r: Rng, a: number, b: number, narrowBias = 0): Iv[] {
  const L = b - a;
  if (r() < 0.14 && L > 4.5) {
    const keep = L * range(r, 0.3, 0.6);
    return r() < 0.5 ? [[a, snap(a + keep)]] : [[snap(b - keep), b]];
  }
  const gaps: Iv[] = [];
  const n = Math.max(1, Math.round(L / range(r, 5, 9)));
  for (let i = 0; i < n; i++) {
    const k = r();
    const w = k < 0.18 - narrowBias ? range(r, 3, 5.5) : k < 0.32 + narrowBias ? range(r, 0.85, 1.0) : range(r, 1.1, 2.0);
    const c = range(r, a + 0.4 + w / 2, b - 0.4 - w / 2);
    gaps.push([snap(c - w / 2), snap(c + w / 2)]);
  }
  return subtract([[a, b]], gaps).filter(([p, q]) => q - p >= 0.45);
}

const along = (axis: 'x' | 'z', line: number, [p, q]: Iv): Wall => (axis === 'x' ? { x0: p, z0: line, x1: q, z1: line } : { x0: line, z0: p, x1: line, z1: q });

// ------------------------------------------------------------------ interiors
interface Interior { walls: Wall[]; archWalls: ArchWall[]; pillars: Pillar[]; rooms: Rect[]; holes: Hole[]; fixtures?: Fixture[]; passages: Passage[]; hint?: Passage }
const blank = (): Interior => ({ walls: [], archWalls: [], pillars: [], rooms: [], holes: [], passages: [] });

function office(R: Rect, r: Rng, dense: boolean): Interior {
  const out = blank();
  const split = (rc: Rect, depth: number) => {
    const w = rc.x1 - rc.x0, d = rc.z1 - rc.z0;
    const big = Math.max(w, d);
    const leaf = dense ? range(r, 3.2, 5.2) : range(r, 4.4, 8.2);
    if (big < leaf || (depth >= 1 && r() < 0.12)) { out.rooms.push(rc); return; }
    let vertical = w > d;
    if (Math.abs(w - d) < 2 && r() < 0.4) vertical = !vertical;
    const lo = vertical ? rc.x0 : rc.z0, len = vertical ? w : d;
    let pos = snap(lo + len * range(r, 0.32, 0.68));
    pos = Math.max(lo + 2.1, Math.min(lo + len - 2.1, pos));
    if (len < 4.4) { out.rooms.push(rc); return; }
    if (!(depth >= 1 && r() < 0.18)) {
      if (vertical) for (const iv of carve(r, rc.z0, rc.z1, dense ? 0.1 : 0)) out.walls.push(along('z', pos, iv));
      else for (const iv of carve(r, rc.x0, rc.x1, dense ? 0.1 : 0)) out.walls.push(along('x', pos, iv));
    }
    if (vertical) { split({ ...rc, x1: pos }, depth + 1); split({ ...rc, x0: pos }, depth + 1); }
    else { split({ ...rc, z1: pos }, depth + 1); split({ ...rc, z0: pos }, depth + 1); }
  };
  split(R, 0);
  // baffles screening an opening, short free partitions
  for (const rm of out.rooms) {
    const w = rm.x1 - rm.x0, d = rm.z1 - rm.z0;
    if (w * d > 36 && r() < 0.3) freePartition(out, rm, r);
  }
  return out;
}

function freePartition(out: Interior, rm: Rect, r: Rng) {
  const w = rm.x1 - rm.x0, d = rm.z1 - rm.z0;
  const len = snap(range(r, 2.1, Math.min(5, Math.max(w, d) - 3)));
  const alongX = w > len + 3.6 && (d <= len + 3.6 || r() < 0.5);
  if (alongX ? w < len + 3.6 || d < 3.6 : d < len + 3.6 || w < 3.6) return;
  const cx = snap(range(r, rm.x0 + 1.8 + (alongX ? len / 2 : 0), rm.x1 - 1.8 - (alongX ? len / 2 : 0)));
  const cz = snap(range(r, rm.z0 + 1.8 + (alongX ? 0 : len / 2), rm.z1 - 1.8 - (alongX ? 0 : len / 2)));
  const wl: Wall = alongX ? { x0: snap(cx - len / 2), z0: cz, x1: snap(cx + len / 2), z1: cz } : { x0: cx, z0: snap(cz - len / 2), x1: cx, z1: snap(cz + len / 2) };
  out.walls.push(wl);
  if (r() < 0.3) {
    const rl = snap(range(r, 1.2, 2.2)) * (r() < 0.5 ? 1 : -1);
    if (alongX) out.walls.push(rl > 0 ? { x0: wl.x1, z0: cz, x1: wl.x1, z1: cz + rl } : { x0: wl.x1, z0: cz + rl, x1: wl.x1, z1: cz });
    else out.walls.push(rl > 0 ? { x0: cx, z0: wl.z1, x1: cx + rl, z1: wl.z1 } : { x0: cx + rl, z0: wl.z1, x1: cx, z1: wl.z1 });
  }
}

function enclosedRoom(out: Interior, R: Rect, r: Rng) {
  const ew = snap(range(r, 2.7, 4.4)), ed = snap(range(r, 2.7, 3.9));
  if (R.x1 - R.x0 < ew + 4 || R.z1 - R.z0 < ed + 4) return;
  const ex = snap(range(r, R.x0 + 2, R.x1 - 2 - ew)), ez = snap(range(r, R.z0 + 2, R.z1 - 2 - ed));
  const door = snap(range(r, 0.95, 1.25));
  const which = Math.floor(r() * 4);
  const mk = (axis: 'x' | 'z', line: number, a: number, b: number, has: boolean, f: number) => {
    const ivs: Iv[] = has ? subtract([[a, b]], [[snap(a + (b - a) * f), snap(a + (b - a) * f) + door]]) : [[a, b]];
    return ivs.filter(([p, q]) => q - p >= 0.45).map((iv) => along(axis, line, iv));
  };
  out.walls.push(
    ...mk('x', ez, ex, ex + ew, which === 0, 0.3), ...mk('x', ez + ed, ex, ex + ew, which === 1, 0.55),
    ...mk('z', ex, ez, ez + ed, which === 2, 0.35), ...mk('z', ex + ew, ez, ez + ed, which === 3, 0.5),
  );
  out.rooms.push({ x0: ex, z0: ez, x1: ex + ew, z1: ez + ed });
}

function hall(R: Rect, r: Rng, islands: number): Interior {
  const out = blank();
  out.rooms.push(R);
  const n = Math.floor(r() * 3);
  for (let k = 0; k < n; k++) freePartition(out, R, r);
  for (let k = 0; k < islands; k++) enclosedRoom(out, R, r);
  return out;
}

/** Long parallel lanes on a global module, with a repeated door rhythm (aligned across regions). */
function gallery(R: Rect, r: Rng, P: Record<string, number | string>, cells: boolean): Interior {
  const out = blank();
  const ax = P.ax as 'x' | 'z';
  const lw = P.lw as number, lp = P.lp as number, dr = P.dr as number, dp = P.dp as number, dw = P.dw as number;
  const [a0, a1] = ax === 'x' ? [R.x0, R.x1] : [R.z0, R.z1];
  const [c0, c1] = ax === 'x' ? [R.z0, R.z1] : [R.x0, R.x1];
  const lines: number[] = [];
  for (let c = Math.ceil((c0 + 1.0 - lp) / lw) * lw + lp; c < c1 - 1.0; c += lw) lines.push(snap(c));
  const doors = (lane: number): Iv[] => {
    const g: Iv[] = [];
    const off = P.stagger === 1 && lane % 2 ? dr / 2 : 0;
    for (let s = Math.floor((a0 - dp - off) / dr) * dr + dp + off; s < a1 + dr; s += dr) {
      if (r() < 0.08) continue; // a missing door breaks the rhythm now and then
      g.push([snap(s - dw / 2), snap(s + dw / 2)]);
    }
    return g;
  };
  lines.forEach((c, k) => {
    for (const iv of subtract([[a0, a1]], doors(k)).filter(([p, q]) => q - p >= 0.45)) out.walls.push(along(ax, c, iv));
  });
  const edges = [c0, ...lines, c1];
  for (let k = 0; k < edges.length - 1; k++) {
    const lo = edges[k], hi = edges[k + 1];
    if (cells && k % 2 === 1 && hi - lo > 2.2) {
      // side cells off the corridor: cross walls on the door rhythm
      let prev = a0;
      for (let s = Math.ceil((a0 - dp + dr / 2) / dr) * dr + dp - dr / 2; s < a1 - 1.5; s += dr) {
        if (s - a0 < 1.5) continue;
        const c = snap(s);
        out.walls.push(along(ax === 'x' ? 'z' : 'x', c, [lo, hi]));
        out.rooms.push(ax === 'x' ? { x0: prev, z0: lo, x1: c, z1: hi } : { x0: lo, z0: prev, x1: hi, z1: c });
        prev = c;
      }
      out.rooms.push(ax === 'x' ? { x0: prev, z0: lo, x1: a1, z1: hi } : { x0: lo, z0: prev, x1: hi, z1: a1 });
    } else out.rooms.push(ax === 'x' ? { x0: a0, z0: lo, x1: a1, z1: hi } : { x0: lo, z0: a0, x1: hi, z1: a1 });
  }
  return out;
}

/** A module of small rooms, every one reachable (random spanning tree plus a few extra doors). */
function cells(R: Rect, r: Rng, P: Record<string, number | string>): Interior {
  const out = blank();
  const cs = P.cs as number;
  const nx = Math.max(2, Math.round((R.x1 - R.x0) / cs)), nz = Math.max(2, Math.round((R.z1 - R.z0) / cs));
  const xs = Array.from({ length: nx + 1 }, (_, k) => (k === 0 ? R.x0 : k === nx ? R.x1 : snap(R.x0 + ((R.x1 - R.x0) * k) / nx)));
  const zs = Array.from({ length: nz + 1 }, (_, k) => (k === 0 ? R.z0 : k === nz ? R.z1 : snap(R.z0 + ((R.z1 - R.z0) * k) / nz)));
  const open = new Set<string>();
  const seen = new Set<number>([0]);
  const stack = [0];
  while (stack.length) {
    const c = stack[stack.length - 1];
    const ci = c % nx, cj = Math.floor(c / nx);
    const nb = [[1, 0], [-1, 0], [0, 1], [0, -1]].map(([di, dj]) => [ci + di, cj + dj]).filter(([i, j]) => i >= 0 && j >= 0 && i < nx && j < nz && !seen.has(j * nx + i));
    if (!nb.length) { stack.pop(); continue; }
    const [i, j] = pick(r, nb);
    const id = j * nx + i;
    open.add(c < id ? `${c}:${id}` : `${id}:${c}`);
    seen.add(id);
    stack.push(id);
  }
  const door = (a: number, b: number): Iv[] => {
    const w = snap(range(r, 0.9, 1.05));
    const s = snap(range(r, a + 0.5, b - 0.5 - w));
    return [[s, s + w]];
  };
  const key = (p: number, q: number) => (p < q ? `${p}:${q}` : `${q}:${p}`);
  for (let k = 1; k < nx; k++)
    for (let j = 0; j < nz; j++) {
      const has = open.has(key(j * nx + k - 1, j * nx + k)) || r() < 0.22;
      for (const iv of (has ? subtract([[zs[j], zs[j + 1]]], door(zs[j], zs[j + 1])) : [[zs[j], zs[j + 1]] as Iv]).filter(([p, q]) => q - p >= 0.45))
        out.walls.push(along('z', xs[k], iv));
    }
  for (let k = 1; k < nz; k++)
    for (let i = 0; i < nx; i++) {
      const has = open.has(key((k - 1) * nx + i, k * nx + i)) || r() < 0.22;
      for (const iv of (has ? subtract([[xs[i], xs[i + 1]]], door(xs[i], xs[i + 1])) : [[xs[i], xs[i + 1]] as Iv]).filter(([p, q]) => q - p >= 0.45))
        out.walls.push(along('x', zs[k], iv));
    }
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) out.rooms.push({ x0: xs[i], z0: zs[j], x1: xs[i + 1], z1: zs[j + 1] });
  return out;
}

function pillarField(R: Rect, r: Rng, P: Record<string, number | string>, sparse: boolean): Interior {
  const out = blank();
  out.rooms.push(R);
  const sp = sparse ? (P.sp as number) * 1.55 : (P.sp as number);
  const ph = P.lp as number;
  for (let x = Math.ceil((R.x0 + 1.1 - ph) / sp) * sp + ph; x < R.x1 - 1.1; x += sp)
    for (let z = Math.ceil((R.z0 + 1.1 - ph) / sp) * sp + ph; z < R.z1 - 1.1; z += sp) {
      if (r() < (sparse ? 0.25 : 0.08)) continue;
      const j = sparse ? 0.35 : 0.05;
      out.pillars.push({ x: x + range(r, -j, j), z: z + range(r, -j, j), s: 0.58 + range(r, -0.03, 0.03) });
    }
  return out;
}

function archesFor(a: number, b: number, r: Rng): ArchOpening[] {
  const L = b - a, bay = 2.35, open = 1.6, pier = 0.75;
  const n = Math.floor((L - pier) / bay);
  const m = (L - (n * bay + pier)) / 2;
  const out: ArchOpening[] = [];
  for (let k = 0; k < n; k++) out.push({ c: a + m + pier + open / 2 + k * bay + range(r, -0.015, 0.015), w: open + range(r, -0.015, 0.015), spring: 1.5 + range(r, -0.015, 0.015) });
  return out;
}

function arcade(R: Rect, r: Rng, P: Record<string, number | string>, two: boolean, short: boolean): Interior {
  const out = blank();
  const ax = P.ax as 'x' | 'z';
  const [a0, a1] = ax === 'x' ? [R.x0, R.x1] : [R.z0, R.z1];
  const [c0, c1] = ax === 'x' ? [R.z0, R.z1] : [R.x0, R.x1];
  const mid = snap((c0 + c1) / 2 + range(r, -1, 1));
  const lines = two ? [snap(mid - 2.55), snap(mid + 2.55)] : [mid];
  let s0 = a0 + 1.2, s1 = a1 - 1.2;
  if (short) { const L = 3 * 2.35 + 0.75; const c = (a0 + a1) / 2; s0 = c - L / 2; s1 = c + L / 2; }
  for (const at of lines) out.archWalls.push({ axis: ax, at, a: s0, b: s1, t: 0.45, arches: archesFor(s0, s1, r) });
  out.rooms.push(R);
  return out;
}

/** Long hall flanked by pillar rows (elongate + colonnade). */
function nave(R: Rect, r: Rng, P: Record<string, number | string>): Interior {
  const out = blank();
  const ax = P.ax as 'x' | 'z';
  const [a0, a1] = ax === 'x' ? [R.x0, R.x1] : [R.z0, R.z1];
  const [c0, c1] = ax === 'x' ? [R.z0, R.z1] : [R.x0, R.x1];
  const mid = snap((c0 + c1) / 2);
  const step = P.sp as number;
  for (const off of [-2.2, 2.2])
    for (let s = Math.ceil((a0 + 0.9 - (P.lp as number)) / step) * step + (P.lp as number); s < a1 - 0.9; s += step) {
      const p = { x: ax === 'x' ? s : mid + off, z: ax === 'x' ? mid + off : s, s: 0.6 };
      out.pillars.push(p);
    }
  for (const off of [-4.6, 4.6]) {
    const c = mid + off;
    if (c < c0 + 1 || c > c1 - 1) continue;
    for (const iv of carve(r, a0, a1)) out.walls.push(along(ax, c, iv));
  }
  out.rooms.push(R);
  return out;
}

function echo(R: Rect, src: Snapshot, srcRect: Rect, r: Rng, mods: string[]): Interior {
  const c = cloneContent(src.content);
  const dx = R.x0 - srcRect.x0, dz = R.z0 - srcRect.z0;
  // a copied service passage has to be the same shape and stand the same way, so a room that
  // had one is copied unmirrored
  const keepPassage = c.passages.length > 0;
  const mx = !keepPassage && mods.includes('mirror') && r() < 0.5, mz = !keepPassage && mods.includes('mirror') && !mx;
  const tx = (x: number) => (mx ? R.x0 + R.x1 - (x + dx) : x + dx);
  const tz = (z: number) => (mz ? R.z0 + R.z1 - (z + dz) : z + dz);
  const tw = (w: Wall): Wall => {
    const a = tx(w.x0), b = tx(w.x1), p = tz(w.z0), q = tz(w.z1);
    return { x0: Math.min(a, b), z0: Math.min(p, q), x1: Math.max(a, b), z1: Math.max(p, q) };
  };
  const out = blank();
  // the copy keeps only what stood inside the source region (its boundary lines stay with the source)
  out.walls = c.walls.filter((w) => !(w.x0 === w.x1 && Math.abs(w.x0 - srcRect.x0) < EPS) && !(w.z0 === w.z1 && Math.abs(w.z0 - srcRect.z0) < EPS)).map(tw)
    .filter((w) => w.x0 >= R.x0 - EPS && w.x1 <= R.x1 + EPS && w.z0 >= R.z0 - EPS && w.z1 <= R.z1 + EPS);
  out.archWalls = c.archWalls.filter((a) => a.axis === 'x' ? a.a >= srcRect.x0 && a.b <= srcRect.x1 : a.a >= srcRect.z0 && a.b <= srcRect.z1).map((a) => {
    const flip = a.axis === 'x' ? mx : mz;
    const t = (s: number) => (a.axis === 'x' ? tx(s) : tz(s));
    const lo = Math.min(t(a.a), t(a.b)), hi = Math.max(t(a.a), t(a.b));
    return { ...a, at: a.axis === 'x' ? tz(a.at) : tx(a.at), a: lo, b: hi, arches: a.arches.map((x) => ({ ...x, c: t(x.c) })).sort((m, n) => m.c - n.c), ...(flip ? {} : {}) };
  });
  out.pillars = c.pillars.map((p) => ({ ...p, x: tx(p.x), z: tz(p.z) })).filter((p) => p.x > R.x0 + 0.5 && p.x < R.x1 - 0.5 && p.z > R.z0 + 0.5 && p.z < R.z1 - 0.5);
  out.rooms = c.rooms.map((m) => ({ x0: Math.min(tx(m.x0), tx(m.x1)), z0: Math.min(tz(m.z0), tz(m.z1)), x1: Math.max(tx(m.x0), tx(m.x1)), z1: Math.max(tz(m.z0), tz(m.z1)) }));
  // the same light pattern, a little off
  out.fixtures = c.fixtures.map((f) => ({ ...f, x: tx(f.x), z: tz(f.z), intensity: f.intensity * range(r, 0.94, 1.04), flicker: -1 }))
    .filter((f) => f.x > R.x0 + 0.7 && f.x < R.x1 - 0.7 && f.z > R.z0 + 0.7 && f.z < R.z1 - 0.7);
  if (keepPassage) { const q = c.passages[0]; out.hint = { ...q, x: q.x + dx, z: q.z + dz }; }
  // not quite the same room: one partition missing or one moved
  if (out.walls.length && r() < 0.7) {
    const k = Math.floor(r() * out.walls.length);
    if (r() < 0.5) out.walls.splice(k, 1);
    else {
      const w = out.walls[k];
      const d = snap(range(r, -0.9, 0.9));
      out.walls[k] = w.z0 === w.z1 ? { ...w, z0: w.z0 + d, z1: w.z1 + d } : { ...w, x0: w.x0 + d, x1: w.x1 + d };
    }
  }
  return out;
}

// ------------------------------------------------------------------ archetype dispatch
export function interior(R: Rect, rc: Recipe, r: Rng, world: World): Interior {
  const P = rc.params;
  let out: Interior;
  switch (rc.archetype) {
    case 'hall': out = hall(R, r, 0); break;
    case 'islands': out = hall(R, r, 2 + Math.floor(r() * 2)); break;
    case 'gallery': out = gallery(R, r, P, false); break;
    case 'gallery-cells': out = gallery(R, r, P, true); break;
    case 'cells': out = cells(R, r, P); break;
    case 'colonnade': out = pillarField(R, r, P, false); break;
    case 'hypostyle': out = pillarField(R, r, P, true); break;
    case 'nave': out = nave(R, r, P); break;
    case 'arcade': out = arcade(R, r, P, false, false); break;
    case 'arcade-gallery': out = arcade(R, r, P, true, false); break;
    case 'screens': { out = hall(R, r, 0); const a = arcade(R, r, P, false, true); out.archWalls = a.archWalls; break; }
    case 'echo': out = rc.source ? echo(R, rc.source, world.regions[rc.source.from].rect, r, rc.mods) : office(R, r, false); break;
    default: out = office(R, r, rc.mods.includes('dense'));
  }
  if (rc.mods.includes('thin')) out.walls = out.walls.filter(() => r() < 0.45);
  if (rc.mods.includes('dense') && rc.archetype !== 'office') {
    const extra = office(R, r, true);
    out.walls.push(...extra.walls.filter(() => r() < 0.5));
  }
  // an occasional hole in the floor, well away from any wall
  if ((rc.archetype === 'hall' || rc.archetype === 'office' || rc.archetype === 'islands') && r() < 0.05) {
    const total = world.regions.reduce((n, g) => n + g.content.holes.length, 0);
    if (total < 6) {
      const cx = range(r, R.x0 + 2.5, R.x1 - 2.5), cz = range(r, R.z0 + 2.5, R.z1 - 2.5);
      const far = out.walls.every((w) => rectGap(rectOf(wallSolid(w, 0)), { x0: cx, z0: cz, x1: cx, z1: cz }) > 2.4) && out.pillars.every((p) => Math.hypot(p.x - cx, p.z - cz) > 2.4);
      if (far) out.holes.push(makeHole(cx, cz, r));
    }
  }
  return out;
}

function makeHole(cx: number, cz: number, r: Rng): Hole {
  const n = 22, rad = range(r, 0.6, 1.0), st = range(r, 0.75, 1.3);
  const pts: [number, number][] = [];
  for (let k = 0; k < n; k++) {
    const a = (k / n) * Math.PI * 2;
    const rr = rad * (0.86 + 0.14 * Math.sin(k * 1.7 + cx) + range(r, -0.07, 0.07));
    pts.push([cx + Math.cos(a) * rr * st, cz + Math.sin(a) * rr]);
  }
  return { pts, cx, cz };
}

// ------------------------------------------------------------------ boundary lines
/** Which of a region's owned lines exist (the outer shell replaces lines on the world edge). */
export const ownedLines = (i: number, j: number) => ({ west: i > 0, north: j > 0 });

function lineStyle(rc: Recipe, lineAxis: 'x' | 'z', r: Rng): string {
  const a = rc.archetype;
  if (rc.mods.includes('keep-interior')) return pick(r, ['wide', 'open', 'doors', 'partial']);
  if (a === 'gallery' || a === 'gallery-cells' || a === 'nave' || a === 'arcade-gallery') {
    // lines across the lanes are left open along every lane: long sightlines from region to region
    return lineAxis !== rc.params.ax ? 'lanes' : 'rhythm';
  }
  if (a === 'hall' || a === 'islands' || a === 'hypostyle' || a === 'colonnade' || a === 'screens') return pick(r, ['open', 'open', 'wide', 'partial', 'doors']);
  if (a === 'cells') return 'cells';
  return pick(r, ['doors', 'doors', 'doors', 'wide', 'partial', 'open']);
}

function lineIntervals(style: string, a: number, b: number, rc: Recipe, r: Rng, lineAxis: 'x' | 'z'): Iv[] {
  const P = rc.params;
  switch (style) {
    case 'open': return [];
    case 'partial': { const k = (b - a) * range(r, 0.3, 0.6); return r() < 0.5 ? [[a, snap(a + k)]] : [[snap(b - k), b]]; }
    case 'wide': { const w = range(r, 4, 7.5), c = range(r, a + 1 + w / 2, b - 1 - w / 2); return subtract([[a, b]], [[snap(c - w / 2), snap(c + w / 2)]]); }
    case 'lanes': {
      const lw = P.lw as number, lp = P.lp as number;
      const gaps: Iv[] = [];
      for (let c = Math.floor((a - lp) / lw) * lw + lp; c < b + lw; c += lw) gaps.push([snap(c + 0.55), snap(c + lw - 0.55)]);
      return subtract([[a, b]], gaps);
    }
    case 'rhythm': {
      const dr = P.dr as number, dp = P.dp as number, dw = P.dw as number;
      const gaps: Iv[] = [];
      for (let s = Math.floor((a - dp) / dr) * dr + dp; s < b + dr; s += dr) gaps.push([snap(s - dw / 2), snap(s + dw / 2)]);
      return subtract([[a, b]], gaps);
    }
    case 'cells': {
      const cs = P.cs as number;
      const n = Math.max(2, Math.round((b - a) / cs));
      const gaps: Iv[] = [];
      for (let k = 0; k < n; k++) {
        if (r() < 0.45 && !(k === n - 1 && !gaps.length)) continue;
        const s0 = a + ((b - a) * k) / n, s1 = a + ((b - a) * (k + 1)) / n;
        const w = 0.95, c = snap(range(r, s0 + 0.6 + w / 2, s1 - 0.6 - w / 2));
        gaps.push([c - w / 2, c + w / 2]);
      }
      return subtract([[a, b]], gaps);
    }
    default: {
      void lineAxis;
      return carve(r, a, b).length ? carve(r, a, b) : [[a, b]];
    }
  }
}

// ------------------------------------------------------------------ transaction generation
export interface GenResult { contents: Map<number, RegionContent>; attempts: number; repairs: number }

export function generateTx(world: World, recipes: Map<number, Recipe>, seed: number, keepInterior = false): GenResult | null {
  const it = generateTxSteps(world, recipes, seed, keepInterior);
  let s = it.next();
  while (!s.done) s = it.next();
  return s.value;
}

/**
 * generateTx in steps (a yield between the stages of each attempt), for spreading a transaction
 * over frames. The world must not change until it is done (the director holds it: only the job
 * being generated may commit, after it).
 */
export function* generateTxSteps(world: World, recipes: Map<number, Recipe>, seed: number, keepInterior = false): Generator<void, GenResult | null> {
  for (let attempt = 0; attempt < 5; attempt++) {
    const res = yield* tryGenerate(world, recipes, (seed + attempt * 7919) >>> 0, keepInterior);
    if (res) return { ...res, attempts: attempt + 1 };
    yield;
  }
  return null;
}

function* tryGenerate(world: World, recipes: Map<number, Recipe>, seed: number, keepInterior: boolean): Generator<void, { contents: Map<number, RegionContent>; repairs: number } | null> {
  const ids = [...recipes.keys()];
  const inTx = new Set(ids);
  // keep the interior of a region (only its boundary lines are re-cut): asked for by the whole
  // transaction, or per region by a recipe modifier (light-only and rewire phenomena)
  const keeps = (idx: number) => keepInterior || recipes.get(idx)!.mods.includes('keep-interior');
  const interiors = new Map<number, Interior>();
  const lineWalls = new Map<number, Wall[]>();
  for (const idx of ids) {
    const reg = world.regions[idx];
    const r = mulberry32(seed ^ Math.imul(idx + 1, 0x9e3779b1));
    if (keeps(idx)) {
      const own = ownedLines(reg.i, reg.j);
      const c = cloneContent(reg.content);
      const isLine = (w: Wall) => (own.west && w.x0 === w.x1 && Math.abs(w.x0 - reg.rect.x0) < EPS) || (own.north && w.z0 === w.z1 && Math.abs(w.z0 - reg.rect.z0) < EPS);
      interiors.set(idx, { walls: c.walls.filter((w) => !isLine(w)), archWalls: c.archWalls, pillars: c.pillars, rooms: c.rooms, holes: c.holes, fixtures: c.fixtures, passages: c.passages });
    } else interiors.set(idx, interior(reg.rect, recipes.get(idx)!, r, world));
    yield;
  }
  // neighbours outside the transaction are fixed obstacles
  const foreign: Solid[] = world.shellSolids();
  for (const reg of world.regions) if (!inTx.has(reg.index)) foreign.push(...contentSolids(reg.content, reg.index));
  // service passages: kept where they are if they still fit, placed anew, or dropped. The passage
  // is fixed once placed; the generated interior gives way to it.
  let total = 0;
  for (const reg of world.regions) if (!inTx.has(reg.index)) total += reg.content.passages.length;
  for (const idx of ids) {
    const reg = world.regions[idx];
    const rc = recipes.get(idx)!;
    const inn = interiors.get(idx)!;
    if (keeps(idx)) { foreign.push(...inn.passages.flatMap((p) => passageSolids(p, idx))); total += inn.passages.length; continue; }
    const want = (rc.params.passage as string | undefined) ?? (reg.content.passages.length ? 'keep' : inn.hint ? 'new' : 'none');
    const r = mulberry32((seed ^ Math.imul(idx + 5, 0x2545f491)) >>> 0);
    const opts = { solids: foreign, avoid: [...inn.holes.map(holeRect)], margin: 1.0, tries: 80 };
    let p: Passage | null = null;
    if (want === 'keep' && reg.content.passages.length) {
      const old = reg.content.passages.find((q) => q.id === rc.params.passageId) ?? reg.content.passages[0];
      p = passageFits(old, reg.rect, opts) ? { ...old } : fitPassage(old.id, reg.rect, r, opts);
    } else if (want === 'new' && total < MAX_PASSAGES) {
      const id = `p${idx}-${(seed >>> 0).toString(36)}`;
      // a copied room gets its passage where the original had it (same look, another identity)
      p = inn.hint && passageFits(inn.hint, reg.rect, opts) ? { ...inn.hint, id } : fitPassage(id, reg.rect, r, opts);
    }
    inn.passages = p ? [p] : [];
    if (p) {
      carveFor(inn, p);
      foreign.push(...passageSolids(p, idx));
      total++;
    }
  }
  const interiorSolids = (): Solid[] => {
    const out: Solid[] = [];
    for (const [idx, it] of interiors) out.push(...it.walls.map((w) => wallSolid(w, idx)), ...contentSolids({ ...emptyish(), archWalls: it.archWalls, pillars: it.pillars }, idx).filter((s) => s.kind !== 'wall'));
    return out;
  };
  // owned boundary lines: style first, then forced solid where something ends on the line,
  // then cut back wherever a foreign element would come too close
  for (const idx of ids) {
    const reg = world.regions[idx];
    const rc = recipes.get(idx)!;
    const r = mulberry32((seed ^ Math.imul(idx + 77, 0x85ebca6b)) >>> 0);
    const own = ownedLines(reg.i, reg.j);
    const walls: Wall[] = [];
    const others = [...foreign, ...interiorSolids()];
    for (const side of ['west', 'north'] as const) {
      if (!own[side]) continue;
      const lineAxis: 'x' | 'z' = side === 'west' ? 'z' : 'x';
      const at = side === 'west' ? reg.rect.x0 : reg.rect.z0;
      const [a, b] = side === 'west' ? [reg.rect.z0, reg.rect.z1] : [reg.rect.x0, reg.rect.x1];
      let ivs = lineIntervals(lineStyle(rc, lineAxis, r), a, b, rc, r, lineAxis);
      const forced: Iv[] = [];
      const cuts: Iv[] = [];
      for (const s of others) {
        const pts: [number, number][] = [[s.x0, s.z0], [s.x1, s.z1]];
        let anchored = false;
        if (s.kind !== 'pillar') {
          for (const [px, pz] of pts) {
            const on = side === 'west' ? Math.abs(px - at) < EPS && pz > a - EPS && pz < b + EPS : Math.abs(pz - at) < EPS && px > a - EPS && px < b + EPS;
            if (on) { const p = side === 'west' ? pz : px; forced.push([p - 0.5, p + 0.5]); anchored = true; }
          }
          // crossing the line (an overhanging imported wall)
          const crosses = side === 'west' ? s.z0 === s.z1 && s.x0 < at - EPS && s.x1 > at + EPS && s.z0 > a && s.z0 < b : s.x0 === s.x1 && s.z0 < at - EPS && s.z1 > at + EPS && s.x0 > a && s.x0 < b;
          if (crosses) { const p = side === 'west' ? s.z0 : s.x0; forced.push([p - 0.5, p + 0.5]); anchored = true; }
          // collinear with the line (an imported wall lying on it): the line must not overlap it
          const coll = side === 'west' ? s.x0 === s.x1 && Math.abs(s.x0 - at) < EPS : s.z0 === s.z1 && Math.abs(s.z0 - at) < EPS;
          if (coll) { const [p, q] = side === 'west' ? [s.z0, s.z1] : [s.x0, s.x1]; cuts.push([p - 0.8, q + 0.8]); anchored = true; }
        }
        if (anchored) continue;
        const rr = rectOf(s);
        const near = side === 'west' ? rr.x0 < at + 0.075 + CLEAR && rr.x1 > at - 0.075 - CLEAR : rr.z0 < at + 0.075 + CLEAR && rr.z1 > at - 0.075 - CLEAR;
        if (!near) continue;
        const [p, q] = side === 'west' ? [rr.z0, rr.z1] : [rr.x0, rr.x1];
        const m = CLEAR + 0.08;
        cuts.push([p - m, q + m]);
      }
      ivs = clipIv(unite([...ivs, ...forced]), a, b);
      ivs = subtract(ivs, cuts).filter(([p, q]) => q - p >= 0.45);
      for (const iv of ivs) walls.push(along(lineAxis, at, iv));
    }
    lineWalls.set(idx, walls);
  }
  yield;
  // repair: shorten or drop whatever breaks the joint/clearance rules
  let repairs = 0;
  for (let it = 0; it < 60; it++) {
    const fresh: Solid[] = [];
    const ref: { idx: number; kind: 'iw' | 'lw' | 'aw' | 'p'; k: number }[] = [];
    for (const idx of ids) {
      const inn = interiors.get(idx)!;
      inn.walls.forEach((w, k) => { fresh.push(wallSolid(w, idx)); ref.push({ idx, kind: 'iw', k }); });
      lineWalls.get(idx)!.forEach((w, k) => { fresh.push(wallSolid(w, idx)); ref.push({ idx, kind: 'lw', k }); });
      contentSolids({ ...emptyish(), archWalls: inn.archWalls }, idx).forEach((s, k) => { fresh.push(s); ref.push({ idx, kind: 'aw', k }); });
      contentSolids({ ...emptyish(), pillars: inn.pillars }, idx).forEach((s, k) => { fresh.push(s); ref.push({ idx, kind: 'p', k }); });
    }
    const defects = findDefects(fresh, foreign, (o) => (o >= 0 && inTx.has(o) ? world.regions[o].rect : null));
    if (!defects.length) break;
    repairs++;
    const d = defects[0];
    // prefer fixing the fresh element of the pair that is an interior wall
    const ia = fresh.indexOf(d.a);
    const ib = d.b ? fresh.indexOf(d.b) : -1;
    const pickIdx = ib >= 0 && ref[ib].kind === 'iw' && ref[ia].kind !== 'iw' ? ib : ia;
    const target = ref[pickIdx];
    const other = pickIdx === ia ? d.b : d.a;
    const inn = interiors.get(target.idx)!;
    if (target.kind === 'iw') {
      const w = inn.walls[target.k];
      const t = other ? trimAway(w, rectOf(other)) : null;
      if (t && t.x1 - t.x0 + (t.z1 - t.z0) >= 0.9) inn.walls[target.k] = t;
      else inn.walls.splice(target.k, 1);
    } else if (target.kind === 'lw') lineWalls.get(target.idx)!.splice(target.k, 1);
    else if (target.kind === 'aw') inn.archWalls.splice(target.k, 1);
    else inn.pillars.splice(target.k, 1);
    if (it === 59) return null;
    if (it % 4 === 3) yield;
  }
  yield;
  // assemble, place fixtures, and check for sealed-off pockets
  const contents = new Map<number, RegionContent>();
  for (const idx of ids) {
    const reg = world.regions[idx];
    const inn = interiors.get(idx)!;
    const c: RegionContent = { walls: [...lineWalls.get(idx)!, ...inn.walls], passages: inn.passages, archWalls: inn.archWalls, pillars: inn.pillars, holes: inn.holes, fixtures: [], rooms: inn.rooms.length ? inn.rooms : [reg.rect] };
    contents.set(idx, c);
  }
  const all = world.solids(contents);
  const occ = world.occ.clone();
  let win: Rect | null = null;
  for (const idx of ids) {
    const b = grow(contentBounds(contents.get(idx)!, world.regions[idx].rect), 0.3);
    occ.refresh(grow(world.regions[idx].bounds, 0.3), all);
    occ.refresh(b, all);
    win = win ? { x0: Math.min(win.x0, b.x0), z0: Math.min(win.z0, b.z0), x1: Math.max(win.x1, b.x1), z1: Math.max(win.z1, b.z1) } : b;
  }
  if (win && sealedPockets(occ, win).some((a) => a > 1.0)) return null;
  yield;
  // fixtures
  // no room troffer inside a passage (its lighting is its own)
  const blockers = [...all.flatMap(blockRects), ...ids.flatMap((i) => contents.get(i)!.passages.map((p) => grow(footprint(p), 0.2)))];
  const placed: Fixture[] = [];
  for (const reg of world.regions) if (!inTx.has(reg.index)) placed.push(...reg.content.fixtures);
  for (const idx of ids) {
    const reg = world.regions[idx];
    const rc = recipes.get(idx)!;
    const c = contents.get(idx)!;
    const inn = interiors.get(idx)!;
    const r = mulberry32((seed ^ Math.imul(idx + 31, 0xc2b2ae35)) >>> 0);
    const gain = rc.mods.includes('dim') ? 0.55 : rc.mods.includes('bright') ? 1.12 : 1;
    const dead = rc.mods.includes('dim') ? 0.3 : 0;
    if (inn.fixtures && (rc.archetype === 'echo' || keeps(idx))) {
      const ok = inn.fixtures.filter((f) => !blockers.some((s) => f.x + 0.72 > s.x0 && f.x - 0.72 < s.x1 && f.z + 0.72 > s.z0 && f.z - 0.72 < s.z1));
      c.fixtures = keeps(idx) ? ok.map((f) => ({ ...f })) : ok;
    } else c.fixtures = placeRoomFixtures(c.rooms, reg.rect, blockers, placed, r, world.blackout, hash2(idx, seed & 0xffff, 3) * 1e6);
    if (gain !== 1 || dead) for (const f of c.fixtures) { f.intensity *= gain; if (r() < dead) f.off = true; }
    placed.push(...c.fixtures);
  }
  return { contents, repairs };
}

const emptyish = (): RegionContent => ({ walls: [], passages: [], archWalls: [], pillars: [], holes: [], fixtures: [], rooms: [] });

export const MAX_PASSAGES = 16;
const holeRect = (h: Hole): Rect => {
  const xs = h.pts.map((p) => p[0]), zs = h.pts.map((p) => p[1]);
  return { x0: Math.min(...xs), z0: Math.min(...zs), x1: Math.max(...xs), z1: Math.max(...zs) };
};

/** Make room for a passage: interior walls are cut back from it (or dropped), anything else in the way goes. */
export function carveFor(inn: { walls: Wall[]; archWalls: ArchWall[]; pillars: Pillar[]; holes: Hole[] }, p: Passage) {
  const zones = clearZone(p);
  const fp = footprint(p);
  const ap = approaches(p);
  const hits = (r: Rect) => zones.some((z) => r.x0 < z.x1 && r.x1 > z.x0 && r.z0 < z.z1 && r.z1 > z.z0);
  const out: Wall[] = [];
  for (const w of inn.walls) {
    if (!hits(rectOf(wallSolid(w, 0)))) { out.push(w); continue; }
    let t: Wall | null = w;
    for (let k = 0; k < 3 && t && hits(rectOf(wallSolid(t, 0))); k++) {
      const z = [fp, ...ap].find((q) => { const r = rectOf(wallSolid(t!, 0)); return r.x0 < q.x1 + CLEAR && r.x1 > q.x0 - CLEAR && r.z0 < q.z1 + CLEAR && r.z1 > q.z0 - CLEAR; }) ?? fp;
      t = trimAway(t, z);
      if (t && (t.x1 - t.x0 + (t.z1 - t.z0) < 0.9 || t.x1 < t.x0 || t.z1 < t.z0)) t = null;
    }
    if (t && !hits(rectOf(wallSolid(t, 0)))) out.push(t);
  }
  inn.walls = out;
  inn.archWalls = inn.archWalls.filter((a) => !hits(rectOf(contentSolids({ walls: [], archWalls: [a], pillars: [] }, 0)[0])));
  inn.pillars = inn.pillars.filter((q) => !hits({ x0: q.x - q.s / 2, z0: q.z - q.s / 2, x1: q.x + q.s / 2, z1: q.z + q.s / 2 }));
  inn.holes = inn.holes.filter((h) => rectGap(holeRect(h), fp) > 1.2 && ap.every((a) => rectGap(holeRect(h), a) > 0.3));
}

/** Shorten a wall away from an obstacle: drop the end nearest to it back by enough to clear it. */
function trimAway(w: Wall, o: Rect): Wall | null {
  const h = WALL_T / 2;
  if (w.z0 === w.z1) {
    const mid = (w.x0 + w.x1) / 2;
    const oc = (o.x0 + o.x1) / 2;
    return oc >= mid ? { ...w, x1: snap(Math.min(w.x1, o.x0 - CLEAR - h - 0.1)) } : { ...w, x0: snap(Math.max(w.x0, o.x1 + CLEAR + h + 0.1)) };
  }
  const mid = (w.z0 + w.z1) / 2;
  const oc = (o.z0 + o.z1) / 2;
  return oc >= mid ? { ...w, z1: snap(Math.min(w.z1, o.z0 - CLEAR - h - 0.1)) } : { ...w, z0: snap(Math.max(w.z0, o.z1 + CLEAR + h + 0.1)) };
}

/** Shared parameters for a transaction (one architectural logic across all its regions). */
export function sharedParams(r: Rng): Record<string, number | string> {
  const dr = range(r, 4.6, 7.2);
  return {
    ax: r() < 0.5 ? 'x' : 'z',
    lw: snap(range(r, 2.7, 4.2)),
    lp: range(r, 0, 3),
    dr, dp: range(r, 0, dr), dw: snap(range(r, 1.1, 1.7)),
    cs: range(r, 3.2, 4.4),
    sp: range(r, 3.3, 4.1),
    stagger: r() < 0.4 ? 1 : 0,
  };
}

export { HALF, RN, RS };
