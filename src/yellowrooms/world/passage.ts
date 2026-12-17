// Service passages: the physical side of the non-Euclidean topology.
//
// A passage is a folded corridor of three parallel lanes joined by two U-turns:
//
//        mouth A ─┐
//   ┌─────────────┘   lane A  (v = +P)        u →
//   │ ┌─────────────────────────────┐
//   └─┤   lane B (v = 0)   ¦seam    └─┐       the seam is the middle of lane B
//     └─────────────────────────────┐ │
//            lane C  (v = -P)       └─┘
//   └─ mouth C
//
// A straight line of sight cannot go round a U-turn, so from anywhere near the seam nothing
// outside the passage is visible: only lane B and the two turns. Every passage has the same
// interior and is shaded in its own local coordinates, so lane B of one passage looks exactly like
// lane B of any other. Crossing the seam can therefore continue in another passage's lane B —
// somewhere else on the map, facing another way — without anything on screen changing. Where the
// seam leads is decided by the topology (topology.ts), not by the geometry.
import { Rect, WALL_T, Wall } from '../layout';
import type { Fixture } from '../lighting';
import { Rng, range } from '../rng';
import { CLEAR, Solid, grow, rectGap, rectOf, wallSolid } from './geom';
import type { Passage } from './types';

/** Lane pitch (centreline to centreline). Clear lane width is P - WALL_T = 1.65 m. */
export const P = 1.8;
/** Length of lane B between the two turns. The seam is at LB / 2. */
export const LB = 4.8;
export const SEAM = LB / 2;
/** Opening height of a mouth (a header closes the rest up to the ceiling). */
export const MOUTH_H = 2.2;

type Mouth = Passage['mouthA'] | 'none';

/**
 * Wall centrelines in local coordinates (x = u, z = v). Walls are split where the turns meet the
 * lanes, so that every piece that can be seen from lane B is the same piece in every passage,
 * whichever way its mouths open (same length, same vertex columns, same shading).
 */
export function localWalls(mouthA: Mouth, mouthC: Mouth): Wall[] {
  const w = (u0: number, v0: number, u1: number, v1: number): Wall => ({ x0: u0, z0: v0, x1: u1, z1: v1 });
  const H = 1.5 * P, h = 0.5 * P;
  const out = [
    w(-P, -h, -P, H), // end wall of the first turn (seen from lane B)
    w(LB + P, -H, LB + P, h), // end wall of the second turn (seen from lane B)
    w(-P, H, 0, H), // outer wall of the first turn
    w(LB, -H, LB + P, -H), // outer wall of the second turn
    w(0, h, LB + P, h), // septum A|B (free end at the first turn)
    w(-P, -h, LB, -h), // septum B|C (free end at the second turn)
    w(0, H, mouthA === 'side' ? LB : LB + P, H), // outer wall along lane A
    w(mouthC === 'side' ? 0 : -P, -H, LB, -H), // outer wall along lane C
  ];
  if (mouthC !== 'end') out.push(w(-P, -H, -P, -h)); // lane C's end, closed
  if (mouthA !== 'end') out.push(w(LB + P, h, LB + P, H)); // lane A's end, closed
  return out;
}

/** Troffers in local coordinates (alongX = along u). Aligned to the local ceiling grid (u, v + 0.3). */
export function localFixtures(): Fixture[] {
  const f = (x: number, z: number, alongX: boolean): Fixture => ({ x, z, alongX, intensity: 0.92, off: false, flicker: -1, warmth: 0.55 });
  return [f(SEAM, 0, true), f(SEAM, P, true), f(SEAM, -P, true), f(-P / 2, P / 2, false), f(LB + P / 2, -P / 2, false)];
}

/** Local rectangle covered by the passage (wall faces included). */
export const LOCAL_FOOT: Rect = { x0: -P - WALL_T / 2, z0: -1.5 * P - WALL_T / 2, x1: LB + P + WALL_T / 2, z1: 1.5 * P + WALL_T / 2 };
/** Local rectangle inside the wall centrelines (own floor and ceiling replace the shared ones here). */
export const LOCAL_INNER: Rect = { x0: -P, z0: -1.5 * P, x1: LB + P, z1: 1.5 * P };

// ------------------------------------------------------------------ frames
export function toWorld(p: Passage, u: number, v: number): [number, number] {
  switch (p.rot) {
    case 0: return [p.x + u, p.z + v];
    case 1: return [p.x - v, p.z + u];
    case 2: return [p.x - u, p.z - v];
    default: return [p.x + v, p.z - u];
  }
}
export function toLocal(p: Passage, x: number, z: number): [number, number] {
  const dx = x - p.x, dz = z - p.z;
  switch (p.rot) {
    case 0: return [dx, dz];
    case 1: return [dz, -dx];
    case 2: return [-dx, -dz];
    default: return [-dz, dx];
  }
}
/** Rotate a direction from local to world. */
export function dirToWorld(p: Passage, du: number, dv: number): [number, number] {
  const [x, z] = toWorld({ ...p, x: 0, z: 0 }, du, dv);
  return [x, z];
}
export function dirToLocal(p: Passage, dx: number, dz: number): [number, number] {
  return toLocal({ ...p, x: 0, z: 0 }, dx, dz);
}
/** three.js rotation.y that maps local (u, 0, v) onto the world frame. */
export const rotY = (p: Passage) => (-p.rot * Math.PI) / 2;

export function rectToWorld(p: Passage, r: Rect): Rect {
  const [ax, az] = toWorld(p, r.x0, r.z0), [bx, bz] = toWorld(p, r.x1, r.z1);
  return { x0: Math.min(ax, bx), z0: Math.min(az, bz), x1: Math.max(ax, bx), z1: Math.max(az, bz) };
}
export const footprint = (p: Passage) => rectToWorld(p, LOCAL_FOOT);
export const innerRect = (p: Passage) => rectToWorld(p, LOCAL_INNER);

export function passageWalls(p: Passage): Wall[] {
  return localWalls(p.mouthA, p.mouthC).map((w) => {
    const [ax, az] = toWorld(p, w.x0, w.z0), [bx, bz] = toWorld(p, w.x1, w.z1);
    return { x0: Math.min(ax, bx), z0: Math.min(az, bz), x1: Math.max(ax, bx), z1: Math.max(az, bz) };
  });
}
export const passageSolids = (p: Passage, owner: number): Solid[] => passageWalls(p).map((w) => wallSolid(w, owner));

export function passageFixtures(p: Passage): Fixture[] {
  return localFixtures().map((f) => {
    const [x, z] = toWorld(p, f.x, f.z);
    return { ...f, x, z, alongX: p.rot % 2 === 0 ? f.alongX : !f.alongX };
  });
}

/** Mouth openings: centre and outward direction (world). */
export function mouths(p: Passage): { side: 'A' | 'C'; x: number; z: number; dx: number; dz: number }[] {
  const a = p.mouthA === 'end' ? { u: LB + P, v: P, du: 1, dv: 0 } : { u: LB + P / 2, v: 1.5 * P, du: 0, dv: 1 };
  const c = p.mouthC === 'end' ? { u: -P, v: -P, du: -1, dv: 0 } : { u: -P / 2, v: -1.5 * P, du: 0, dv: -1 };
  return [['A', a], ['C', c]].map(([side, m]) => {
    const mm = m as { u: number; v: number; du: number; dv: number };
    const [x, z] = toWorld(p, mm.u, mm.v);
    const [dx, dz] = dirToWorld(p, mm.du, mm.dv);
    return { side: side as 'A' | 'C', x, z, dx, dz };
  });
}
/** Floor area in front of each mouth that must stay clear (so the passage can be walked into). */
export function approaches(p: Passage, depth = 1.8): Rect[] {
  return mouths(p).map((m) => {
    const half = P / 2 + 0.1;
    const ex = m.x + m.dx * depth, ez = m.z + m.dz * depth;
    const sx = m.dx === 0 ? half : 0, sz = m.dz === 0 ? half : 0;
    return { x0: Math.min(m.x, ex) - sx, z0: Math.min(m.z, ez) - sz, x1: Math.max(m.x, ex) + sx, z1: Math.max(m.z, ez) + sz };
  });
}

/** Local lane-B strip in which the seam can be crossed. */
const inLaneB = (u: number, v: number) => Math.abs(v) < 0.5 * P - WALL_T / 2 && u > -0.2 && u < LB + 0.2;

export function insideFootprint(p: Passage, x: number, z: number, m = 0): boolean {
  const [u, v] = toLocal(p, x, z);
  return u >= LOCAL_FOOT.x0 - m && u <= LOCAL_FOOT.x1 + m && v >= LOCAL_FOOT.z0 - m && v <= LOCAL_FOOT.z1 + m;
}

/**
 * Did the step from (ax, az) to (bx, bz) cross the seam of passage p? Returns +1 (towards lane A's
 * end of lane B, i.e. +u), -1, or 0.
 */
export function seamCrossing(p: Passage, ax: number, az: number, bx: number, bz: number): number {
  const [ua, va] = toLocal(p, ax, az), [ub, vb] = toLocal(p, bx, bz);
  if (!inLaneB(ua, va) || !inLaneB(ub, vb)) return 0;
  if (ua < SEAM && ub >= SEAM) return 1;
  if (ua >= SEAM && ub < SEAM) return -1;
  return 0;
}

/** Carry a pose from one passage's frame into another's (same local position and heading). */
export function carry(from: Passage, to: Passage, x: number, z: number, yaw: number): { x: number; z: number; yaw: number } {
  const [u, v] = toLocal(from, x, z);
  const [nx, nz] = toWorld(to, u, v);
  const [fu, fv] = dirToLocal(from, -Math.sin(yaw), -Math.cos(yaw));
  const [fx, fz] = dirToWorld(to, fu, fv);
  return { x: nx, z: nz, yaw: Math.atan2(-fx, -fz) };
}

// ------------------------------------------------------------------ placement
export interface FitOptions {
  /** solids that must keep clear (everything that stays) */
  solids: Solid[];
  /** other no-go areas: floor holes, other passages */
  avoid: Rect[];
  /** placement must stay this far inside the region rect */
  margin?: number;
  tries?: number;
}

const SNAP = 0.15;
const snap = (v: number) => Math.round(v / SNAP) * SNAP;

/** Is a passage at this pose clear of everything given? */
export function passageFits(p: Passage, region: Rect, o: FitOptions): boolean {
  const m = o.margin ?? 1.0;
  const fp = footprint(p);
  if (fp.x0 < region.x0 + m || fp.z0 < region.z0 + m || fp.x1 > region.x1 - m || fp.z1 > region.z1 - m) return false;
  const ap = approaches(p);
  for (const s of o.solids) {
    const r = rectOf(s);
    if (rectGap(r, fp) < CLEAR) return false;
    if (ap.some((a) => rectGap(r, a) < 0.3)) return false;
  }
  for (const a of o.avoid) if (rectGap(a, fp) < 1.2 || ap.some((q) => rectGap(a, q) < 0.3)) return false;
  return true;
}

/** Find a pose for a new passage inside `region` (random over orientation, mouths and position). */
export function fitPassage(id: string, region: Rect, r: Rng, o: FitOptions): Passage | null {
  for (let k = 0; k < (o.tries ?? 60); k++) {
    const rot = Math.floor(r() * 4) as Passage['rot'];
    const mouthA = r() < 0.5 ? 'end' : 'side', mouthC = r() < 0.5 ? 'end' : 'side';
    const probe: Passage = { id, x: 0, z: 0, rot, mouthA, mouthC };
    const fp = footprint(probe); // relative to origin
    const m = (o.margin ?? 1.0) + 0.01;
    const x0 = region.x0 + m - fp.x0, x1 = region.x1 - m - fp.x1;
    const z0 = region.z0 + m - fp.z0, z1 = region.z1 - m - fp.z1;
    if (x1 < x0 || z1 < z0) continue;
    const p = { ...probe, x: snap(range(r, x0, x1)), z: snap(range(r, z0, z1)) };
    if (passageFits(p, region, o)) return p;
  }
  return null;
}

/** Everything a passage keeps clear around itself (walls within it would be removed). */
export const clearZone = (p: Passage): Rect[] => [grow(footprint(p), CLEAR), ...approaches(p)];
