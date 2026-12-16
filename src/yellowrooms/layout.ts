// Floor plan: a static, fixed-seed partition of a ~100 m x 100 m commercial interior,
// plus hand-placed zones (the opening view, an arcade section, a pillar hall).
// Everything is axis-aligned, as in an ordinary office fit-out.
import { mulberry32, range, Rng } from './rng';

export const CEIL = 2.75; // floor-to-ceiling height (m)
export const WALL_T = 0.15; // partition thickness (m)
export const HALF = 50; // footprint is [-HALF, HALF]^2

export interface Rect { x0: number; z0: number; x1: number; z1: number }
/** Axis-aligned wall centreline segment (x1 >= x0, z1 >= z0, one axis degenerate). */
export interface Wall { x0: number; z0: number; x1: number; z1: number }
export interface Arch { c: number; w: number; spring: number }
/** Wall with round-headed openings. Axis 'x' = runs along X at z = at. */
/** Wall with round-headed openings, thickness t. Axis 'x' = runs along X at z = at. */
export interface ArchWall { axis: 'x' | 'z'; at: number; a: number; b: number; t: number; arches: Arch[] }
export interface Pillar { x: number; z: number; s: number }
export interface Hole { pts: [number, number][]; cx: number; cz: number }

export interface Layout {
  walls: Wall[];
  archWalls: ArchWall[];
  pillars: Pillar[];
  rooms: Rect[];
  holes: Hole[];
  blackout: Rect;
  start: { x: number; z: number; yaw: number; pitch: number };
}

const SNAP = 0.15;
const snap = (v: number) => Math.round(v / SNAP) * SNAP;

/** Subtract gaps from [a,b]; returns solid intervals, dropping slivers. */
function solidsOf(a: number, b: number, gaps: [number, number][], minLen = 0.45): [number, number][] {
  const g = gaps
    .map(([p, q]) => [Math.max(a, Math.min(p, q)), Math.min(b, Math.max(p, q))] as [number, number])
    .filter(([p, q]) => q > p)
    .sort((m, n) => m[0] - n[0]);
  const out: [number, number][] = [];
  let cur = a;
  for (const [p, q] of g) {
    if (p > cur) out.push([cur, p]);
    cur = Math.max(cur, q);
  }
  if (cur < b) out.push([cur, b]);
  return out.filter(([p, q]) => q - p >= minLen);
}

function wallX(z: number, a: number, b: number, gaps: [number, number][] = []): Wall[] {
  return solidsOf(a, b, gaps).map(([p, q]) => ({ x0: p, z0: z, x1: q, z1: z }));
}
function wallZ(x: number, a: number, b: number, gaps: [number, number][] = []): Wall[] {
  return solidsOf(a, b, gaps).map(([p, q]) => ({ x0: x, z0: p, x1: x, z1: q }));
}

const inside = (r: Rect, x: number, z: number, m = 0) => x > r.x0 - m && x < r.x1 + m && z > r.z0 - m && z < r.z1 + m;
const overlaps = (a: Rect, b: Rect) => a.x0 < b.x1 && a.x1 > b.x0 && a.z0 < b.z1 && a.z1 > b.z0;

/** Remove the parts of a wall that fall inside a reserved rectangle (or lie along its border). */
function clipWall(w: Wall, r: Rect): Wall[] {
  const m = 1.2;
  if (w.z0 === w.z1) {
    if (w.z0 <= r.z0 - m || w.z0 >= r.z1 + m) return [w];
    const onBorder = w.z0 <= r.z0 + m || w.z0 >= r.z1 - m;
    // walls running along the border are removed over the border span; interior walls end at the border line
    return wallX(w.z0, w.x0, w.x1, [[onBorder ? r.x0 - 0.01 : r.x0, onBorder ? r.x1 + 0.01 : r.x1]]);
  }
  if (w.x0 <= r.x0 - m || w.x0 >= r.x1 + m) return [w];
  const onBorder = w.x0 <= r.x0 + m || w.x0 >= r.x1 - m;
  return wallZ(w.x0, w.z0, w.z1, [[onBorder ? r.z0 - 0.01 : r.z0, onBorder ? r.z1 + 0.01 : r.z1]]);
}

/** Openings for a generated partition. */
function carve(r: Rng, a: number, b: number): [number, number][] {
  const L = b - a;
  // partial partition: only one end remains
  if (r() < 0.16 && L > 5) {
    const keep = L * range(r, 0.3, 0.6);
    return r() < 0.5 ? [[a, snap(a + keep)]] : [[snap(b - keep), b]];
  }
  const gaps: [number, number][] = [];
  const n = Math.max(1, Math.round(L / range(r, 6, 11)));
  for (let i = 0; i < n; i++) {
    const kind = r();
    const w = kind < 0.2 ? range(r, 3.5, 7) : kind < 0.34 ? range(r, 0.85, 1.0) : range(r, 1.1, 2.2);
    const c = range(r, a + 0.3, b - 0.3);
    gaps.push([snap(c - w / 2), snap(c + w / 2)]);
  }
  return solidsOf(a, b, gaps);
}

export function buildLayout(seed = 20190513): Layout {
  const r = mulberry32(seed);
  const walls: Wall[] = [];
  const leaves: Rect[] = [];

  // ---------- reserved, hand-authored zones ----------
  const START: Rect = { x0: -12, z0: -24, x1: 16, z1: 4 };
  const ARCADE: Rect = { x0: -46, z0: -12, x1: -26, z1: 8 };
  const PILLARS: Rect = { x0: 20, z0: 12, x1: 42, z1: 34 };
  const reserved = [START, ARCADE, PILLARS];
  const blackout: Rect = { x0: 27, z0: -49.9, x1: 49.9, z1: -29 };

  // ---------- recursive partition of the whole footprint ----------
  const genWalls: Wall[] = [];
  const split = (rc: Rect, depth: number) => {
    const w = rc.x1 - rc.x0, d = rc.z1 - rc.z0;
    const big = Math.max(w, d);
    const leafSize = range(r, 8, 15);
    if (big < leafSize || (depth >= 2 && big < 26 && r() < 0.14)) {
      leaves.push(rc);
      return;
    }
    let vertical = w > d; // cut with a line of constant x
    if (Math.abs(w - d) < 4 && r() < 0.4) vertical = !vertical;
    const lo = vertical ? rc.x0 : rc.z0, len = vertical ? w : d;
    const pos = snap(lo + len * range(r, 0.3, 0.7));
    const omit = depth >= 2 && r() < 0.2; // merge neighbours into a larger space
    if (!omit) {
      if (vertical) for (const [p, q] of carve(r, rc.z0, rc.z1)) genWalls.push({ x0: pos, z0: p, x1: pos, z1: q });
      else for (const [p, q] of carve(r, rc.x0, rc.x1)) genWalls.push({ x0: p, z0: pos, x1: q, z1: pos });
    }
    if (vertical) {
      split({ ...rc, x1: pos }, depth + 1);
      split({ ...rc, x0: pos }, depth + 1);
    } else {
      split({ ...rc, z1: pos }, depth + 1);
      split({ ...rc, z0: pos }, depth + 1);
    }
  };
  split({ x0: -HALF, z0: -HALF, x1: HALF, z1: HALF }, 0);

  // free-standing partitions inside large rooms
  for (const lf of leaves) {
    const w = lf.x1 - lf.x0, d = lf.z1 - lf.z0;
    if (w * d < 120 || reserved.some((rs) => overlaps(rs, lf))) continue;
    const count = w * d > 300 ? 2 : 1;
    for (let i = 0; i < count; i++) {
      if (r() < 0.25) continue;
      const len = snap(range(r, 2.2, 5.5));
      const alongX = r() < 0.5;
      const cx = snap(range(r, lf.x0 + 2.5, lf.x1 - 2.5));
      const cz = snap(range(r, lf.z0 + 2.5, lf.z1 - 2.5));
      if (alongX && w > len + 4) genWalls.push({ x0: snap(cx - len / 2), z0: cz, x1: snap(cx + len / 2), z1: cz });
      else if (!alongX && d > len + 4) genWalls.push({ x0: cx, z0: snap(cz - len / 2), x1: cx, z1: snap(cz + len / 2) });
      // occasional L-return
      if (r() < 0.35) {
        const rl = snap(range(r, 1.2, 2.6));
        if (alongX) genWalls.push({ x0: snap(cx + len / 2), z0: cz, x1: snap(cx + len / 2), z1: snap(cz + rl) });
        else genWalls.push({ x0: cx, z0: snap(cz + len / 2), x1: snap(cx + rl), z1: snap(cz + len / 2) });
      }
    }
  }

  // Rule for every added wall: it may only touch another wall end-to-face (a T or L joint);
  // otherwise it keeps at least 0.9 m clear, so no slivers or near-misses appear.
  const gap = (a: Wall, b: Wall) => {
    const h = WALL_T / 2;
    const dx = Math.max(b.x0 - h - (a.x1 + h), a.x0 - h - (b.x1 + h), 0);
    const dz = Math.max(b.z0 - h - (a.z1 + h), a.z0 - h - (b.z1 + h), 0);
    return Math.hypot(dx, dz);
  };
  const fits = (w: Wall, others: Wall[], except: Wall[] = []) => others.every((o) => except.includes(o) || gap(w, o) >= 0.9);
  for (const lf of leaves) {
    const w = lf.x1 - lf.x0, d = lf.z1 - lf.z0;
    if (reserved.some((rs) => overlaps(rs, lf))) continue;
    // baffle: a short wall set 1.2-1.8 m in front of one side of the room, screening what lies beyond
    if (w * d > 90 && r() < 0.45) {
      const side = Math.floor(r() * 4);
      const off = snap(range(r, 1.2, 1.8));
      const len = snap(range(r, 2.4, 4.2));
      const alongX = side < 2;
      const span = alongX ? w : d;
      if (span > len + 3) {
        const c = snap((alongX ? lf.x0 : lf.z0) + range(r, 1.5 + len / 2, span - 1.5 - len / 2));
        const at = side === 0 ? lf.z0 + off : side === 1 ? lf.z1 - off : side === 2 ? lf.x0 + off : lf.x1 - off;
        const bw: Wall = alongX ? { x0: c - len / 2, z0: at, x1: c + len / 2, z1: at } : { x0: at, z0: c - len / 2, x1: at, z1: c + len / 2 };
        if (fits(bw, genWalls)) genWalls.push(bw);
      }
    }
    // small enclosed room inside a large hall: four walls joined at the corners, one opening
    if (w * d > 170 && r() < 0.4) {
      const ew = snap(range(r, 3.3, 5.4)), ed = snap(range(r, 2.7, 4.2));
      const ex = snap(range(r, lf.x0 + 2, lf.x1 - 2 - ew)), ez = snap(range(r, lf.z0 + 2, lf.z1 - 2 - ed));
      const door = snap(range(r, 0.95, 1.3));
      const which = Math.floor(r() * 4);
      const sides: Wall[][] = [
        wallX(ez, ex, ex + ew, which === 0 ? [[snap(ex + ew * 0.3), snap(ex + ew * 0.3) + door]] : []),
        wallX(ez + ed, ex, ex + ew, which === 1 ? [[snap(ex + ew * 0.55), snap(ex + ew * 0.55) + door]] : []),
        wallZ(ex, ez, ez + ed, which === 2 ? [[snap(ez + ed * 0.35), snap(ez + ed * 0.35) + door]] : []),
        wallZ(ex + ew, ez, ez + ed, which === 3 ? [[snap(ez + ed * 0.5), snap(ez + ed * 0.5) + door]] : []),
      ];
      const box = sides.flat();
      if (box.every((bw) => fits(bw, genWalls))) genWalls.push(...box);
    }
  }

  // clip generated walls out of the reserved zones
  let clipped = genWalls;
  for (const rs of reserved) clipped = clipped.flatMap((wl) => clipWall(wl, rs));
  walls.push(...clipped);

  // outer shell
  walls.push(...wallX(-HALF, -HALF, HALF), ...wallX(HALF, -HALF, HALF));
  walls.push(...wallZ(-HALF, -HALF, HALF), ...wallZ(HALF, -HALF, HALF));

  // ---------- START zone: the opening composition ----------
  // Camera stands at (0, 0.6) looking down -Z, a little to the right.
  // Near-left wall frames the view; a middle-distance partition with a passage reveals
  // deeper rooms in a chain; a right-hand partition half-hides a further open area.
  walls.push(
    ...wallX(4, -12, 16, [[-9, -7.2], [8, 10]]),
    ...wallX(-24, -12, 16, [[-9, -7.5], [4.2, 6.0], [12, 14]]),
    ...wallZ(-12, -24, 4, [[-15, -13.2], [-6, -4.4], [0.5, 2.2]]),
    ...wallZ(16, -24, 4, [[-20, -18.4], [-9, -7.6], [0, 1.8]]),
    ...wallZ(-1.65, -2.25, 4), // foreground wall
    ...wallX(-2.25, -12, -1.65, [[-6.3, -4.8]]),
    ...wallZ(3.45, 1.5, 4),
    ...wallX(-10.5, -7.05, 6.6, [[-4.65, -3.6], [1.05, 2.7]]), // middle-distance partition: a narrow offset passage and the main one
    ...wallX(-18, -12, 9, [[-8.1, -6.6], [2.55, 3.9]]),
    ...wallZ(7.5, -9.0, -3.6), // right partition
    ...wallX(-6.0, 7.5, 16, [[11.1, 13.05]]),
    ...wallZ(-6.3, -9.0, -4.65), // free-standing, seen past the near wall
    ...wallZ(9, -24, -18, [[-22.05, -20.7]]),
    ...wallX(-14.4, 11.7, 16),
  );
  const startRooms: Rect[] = [
    { x0: -1.65, z0: -2.25, x1: 16, z1: 4 },
    { x0: -12, z0: -2.25, x1: -1.65, z1: 4 },
    { x0: -12, z0: -10.5, x1: 7.5, z1: -2.25 },
    { x0: 7.5, z0: -6, x1: 16, z1: -2.25 },
    { x0: 7.5, z0: -10.5, x1: 16, z1: -6 },
    { x0: -12, z0: -18, x1: 9, z1: -10.5 },
    { x0: -12, z0: -24, x1: 9, z1: -18 },
    { x0: 9, z0: -24, x1: 16, z1: -10.5 },
  ];

  // ---------- ARCADE: hall flanked by round-headed openings ----------
  walls.push(
    ...wallX(-12, -46, -26, [[-40, -38.25], [-31.05, -29.1]]),
    ...wallX(8, -46, -26, [[-43.05, -41.1], [-34.05, -32.25]]),
    ...wallZ(-46, -12, 8, [[-3.15, 1.05]]),
    ...wallZ(-26, -12, 8, [[-3.45, 1.35], [-9.15, -7.5], [4.05, 5.55]]),
  );
  const arches: Arch[] = [];
  // structural arcade: 0.45 m deep piers, 0.75 m wide, 1.6 m openings (2.35 m bays)
  // built by hand: a centimetre or two of difference between nominally identical bays
  const jit = [0, 0.02, -0.01, 0.015, -0.02, 0.01, 0.0, -0.015];
  for (let i = 0; i < 8; i++) arches.push({ c: -44.0 + i * 2.35 + jit[i], w: 1.6 + jit[(i + 3) % 8], spring: 1.5 + jit[(i + 5) % 8] });
  const archWalls: ArchWall[] = [
    { axis: 'x', at: -4.05, a: -46, b: -26, t: 0.45, arches },
    { axis: 'x', at: 1.95, a: -46, b: -26, t: 0.45, arches },
  ];
  const arcadeRooms: Rect[] = [
    { x0: -46, z0: -4.05, x1: -26, z1: 1.95 },
    { x0: -46, z0: -12, x1: -26, z1: -4.05 },
    { x0: -46, z0: 1.95, x1: -26, z1: 8 },
  ];

  // ---------- PILLAR hall ----------
  walls.push(
    ...wallX(12, 20, 42, [[23.1, 25.05], [33, 36.45]]),
    ...wallX(34, 20, 42, [[25.95, 28.05], [36.9, 39]]),
    ...wallZ(20, 12, 34, [[15, 17.1], [27, 30]]),
    ...wallZ(42, 12, 34, [[18, 20.1], [28.95, 31.05]]),
  );
  const pillars: Pillar[] = [];
  // structural bays alternate slightly (3.4 / 3.8 m) and are set out by hand-measured offsets,
  // so the grid reads as built, not stamped
  const px = [22.7, 26.3, 29.9, 33.7, 37.1, 40.3];
  const pz = [14.6, 18.1, 21.9, 25.3, 29.0, 32.1];
  for (let i = 0; i < px.length; i++)
    for (let j = 0; j < pz.length; j++) {
      if ((i === 2 && j === 3) || (i === 4 && j === 1)) continue; // a couple missing
      pillars.push({ x: px[i] + (j % 2 ? 0.06 : 0), z: pz[j], s: 0.6 + ((i * 7 + j * 3) % 5 - 2) * 0.012 });
    }
  const pillarRooms: Rect[] = [PILLARS];

  // ---------- rooms used for ceiling-fixture layout ----------
  const rooms: Rect[] = [...leaves, ...startRooms, ...arcadeRooms, ...pillarRooms];
  // leaves overlapping reserved zones are kept; fixture placement skips reserved interiors

  // ---------- floor holes: a few, in ordinary rooms, away from walls ----------
  const holes: Hole[] = [];
  const allSegs = walls;
  const distToWalls = (x: number, z: number) => {
    let best = 1e9;
    for (const wl of allSegs) {
      const dx = Math.max(wl.x0 - x, 0, x - wl.x1), dz = Math.max(wl.z0 - z, 0, z - wl.z1);
      best = Math.min(best, Math.hypot(dx, dz));
    }
    return best;
  };
  const cands = leaves.filter(
    (lf) => (lf.x1 - lf.x0) * (lf.z1 - lf.z0) > 50 && !reserved.some((rs) => overlaps(rs, lf)) && !overlaps(blackout, lf),
  );
  for (let tries = 0; tries < 200 && holes.length < 4; tries++) {
    const lf = cands[Math.floor(r() * cands.length)];
    if (!lf) break;
    const cx = range(r, lf.x0 + 2, lf.x1 - 2), cz = range(r, lf.z0 + 2, lf.z1 - 2);
    if (distToWalls(cx, cz) < 2.4) continue;
    if (holes.some((h) => Math.hypot(h.cx - cx, h.cz - cz) < 15)) continue;
    const n = 22;
    const rad = range(r, 0.7, 1.25);
    const stretch = range(r, 0.7, 1.4);
    const pts: [number, number][] = [];
    for (let k = 0; k < n; k++) {
      const a = (k / n) * Math.PI * 2;
      const rr = rad * (0.86 + 0.14 * Math.sin(k * 1.7 + cx) + range(r, -0.08, 0.08));
      pts.push([cx + Math.cos(a) * rr * stretch, cz + Math.sin(a) * rr]);
    }
    holes.push({ pts, cx, cz });
  }

  // drop zero-length leftovers
  const finalWalls = walls.filter((wl) => wl.x1 - wl.x0 + (wl.z1 - wl.z0) > 0.3);

  return {
    walls: finalWalls,
    archWalls,
    pillars,
    rooms,
    holes,
    blackout,
    start: { x: 0.15, z: 0.9, yaw: -0.2, pitch: -0.035 },
  };
}

export const reservedZones = (): Rect[] => [
  { x0: -12, z0: -24, x1: 16, z1: 4 },
  { x0: -46, z0: -12, x1: -26, z1: 8 },
  { x0: 20, z0: 12, x1: 42, z1: 34 },
];

export { inside, overlaps };
