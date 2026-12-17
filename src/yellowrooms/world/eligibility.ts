// When may a region change? Hard conditions (all required) plus a combined score for ordinary
// reconstruction, so no single predictable trigger decides it.
import { rectGap } from './geom';
import type { RegionState } from './types';

export interface ObserverState {
  t: number;
  x: number;
  z: number;
  visible: Uint8Array; // per region, this tick
  playerRegion: number;
  inPlayerZone: (i: number) => boolean;
  graphDist: Int32Array; // hops from the player's region through passable boundaries
  moving: boolean;
}

export const HIDE_TIME = 1.2; // s a region must have been out of sight
export const MIN_DIST = 2.5; // m between the player and anything that changes instantly

/** Instant (unseen) change: out of sight now and recently, not near the player, outside the player's zone. */
export function instantEligible(r: RegionState, o: ObserverState, jobId: string | null = null): boolean {
  if (o.visible[r.index]) return false;
  if (o.t - r.lastSeen < HIDE_TIME) return false;
  if (rectGap(r.bounds, { x0: o.x, z0: o.z, x1: o.x, z1: o.z }) < MIN_DIST) return false;
  if (o.inPlayerZone(r.index)) return false;
  if (r.motion) return false;
  if (r.lock && r.lock !== jobId) return false;
  return true;
}

/** Gradual change: may happen in view, but never in the player's own region or within reach. */
export function gradualEligible(r: RegionState, o: ObserverState, jobId: string | null = null): boolean {
  if (r.index === o.playerRegion) return false;
  if (rectGap(r.rect, { x0: o.x, z0: o.z, x1: o.x, z1: o.z }) < 4) return false;
  if (r.lock && r.lock !== jobId) return false;
  return true;
}

/**
 * Per-check probability of an ordinary reconstruction. Combines: has the player seen it and then
 * passed an occluder or walked on; how far (in rooms) it is; whether the player is moving; whether
 * they were inside it. Zero unless the hard conditions hold.
 */
export function ordinaryChance(r: RegionState, o: ObserverState, salt: number): number {
  if (r.persistence !== 'ordinary') return 0;
  if (!instantEligible(r, o)) return 0;
  if (!r.seenEver) return 0;
  const walkNeed = 7 + salt * 11; // per-region, so regions do not all turn over at the same distance
  const passed = r.occlusions > 0 || r.travelSinceSeen >= walkNeed;
  if (!passed) return 0;
  if (o.graphDist[r.index] < 1) return 0;
  let p = 0.03;
  p *= 1 + 0.5 * Math.min(3, r.occlusions);
  p *= r.visitedEver ? 1.4 : 1;
  p *= o.graphDist[r.index] >= 2 ? 1.2 : 0.8;
  p *= o.moving ? 1 : 0.15;
  return p;
}
