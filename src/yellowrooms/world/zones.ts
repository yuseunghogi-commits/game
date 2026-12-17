// Region connectivity and connected spatial zones.
// Openness between two neighbouring regions is the free length along their shared boundary.
// Zones are small connected groups of regions. The player's zone is frozen while they are in it,
// and they count as having left only once they are clear of every region of that zone.
import { ON, OCC, OccGrid, cellOf, rectGap } from './geom';
import { RN, World } from './world';
import type { RegionState } from './types';
import { Rng } from '../rng';

/** Free metres along the boundary between region a and its east (dir 0) or south (dir 1) neighbour. */
export function openness(occ: OccGrid, r: RegionState, dir: 0 | 1): number {
  let free = 0;
  if (dir === 0) {
    const ci = cellOf(r.rect.x1);
    for (let cj = cellOf(r.rect.z0); cj < cellOf(r.rect.z1); cj++) if (!occ.data[cj * ON + ci] && !occ.data[cj * ON + ci - 1]) free++;
  } else {
    const cj = cellOf(r.rect.z1);
    for (let ci = cellOf(r.rect.x0); ci < cellOf(r.rect.x1); ci++) if (!occ.data[cj * ON + ci] && !occ.data[(cj - 1) * ON + ci]) free++;
  }
  return free * OCC;
}

/** Adjacency list with openness weights (metres), only for passable boundaries. */
export function regionGraph(world: World): Map<number, number>[] {
  const g: Map<number, number>[] = world.regions.map(() => new Map());
  for (const r of world.regions) {
    if (r.i < RN - 1) { const o = openness(world.occ, r, 0); if (o >= 0.6) { g[r.index].set(r.index + 1, o); g[r.index + 1].set(r.index, o); } }
    if (r.j < RN - 1) { const o = openness(world.occ, r, 1); if (o >= 0.6) { g[r.index].set(r.index + RN, o); g[r.index + RN].set(r.index, o); } }
  }
  return g;
}

/** Weight of a passage link edge: preferred over any physical boundary when zones are grown. */
export const LINK_W = 100;

/**
 * Logical connectivity: physical openness between neighbouring regions, plus an edge for every
 * passage seam (a passage's region to the region of the passage its seam leads to, both ways).
 * This is what "connected" means for zones and distances, not grid adjacency.
 */
export function logicalGraph(world: World): Map<number, number>[] {
  const g = regionGraph(world);
  const ps = world.passages();
  for (const [a, b] of world.topo.links()) {
    const ra = ps.get(a)?.region, rb = ps.get(b)?.region;
    if (ra === undefined || rb === undefined || ra === rb) continue;
    g[ra].set(rb, LINK_W);
    g[rb].set(ra, LINK_W);
  }
  return g;
}

export function graphDistances(g: Map<number, number>[], from: number): Int32Array {
  const d = new Int32Array(g.length).fill(99);
  d[from] = 0;
  const q = [from];
  while (q.length) {
    const c = q.shift()!;
    for (const n of g[c].keys()) if (d[n] > d[c] + 1) { d[n] = d[c] + 1; q.push(n); }
  }
  return d;
}

export interface Zone { id: string; regions: number[] }

export class Zones {
  zones: Zone[] = [];
  zoneOf = new Int32Array(RN * RN).fill(-1);
  player: Zone | null = null;
  private seq = 0;

  /** Group regions into connected zones of 2-4 regions; the player's zone is kept as it is. */
  recluster(world: World, r: Rng) {
    const g = logicalGraph(world);
    const keep = this.player;
    this.zones = keep ? [keep] : [];
    const taken = new Uint8Array(RN * RN);
    if (keep) for (const i of keep.regions) taken[i] = 1;
    const order = world.regions.map((x) => x.index).sort(() => r() - 0.5);
    for (const s of order) {
      if (taken[s]) continue;
      const target = 2 + Math.floor(r() * 3);
      const zr = [s];
      taken[s] = 1;
      while (zr.length < target) {
        // grow through the widest connection
        let best = -1, bestW = 0;
        for (const z of zr) for (const [n, w] of g[z]) if (!taken[n] && w > bestW) { best = n; bestW = w; }
        if (best < 0) break;
        zr.push(best);
        taken[best] = 1;
      }
      this.zones.push({ id: `z${this.seq++}`, regions: zr });
    }
    this.zoneOf.fill(-1);
    this.zones.forEach((z, k) => z.regions.forEach((i) => (this.zoneOf[i] = k)));
  }

  zoneOfRegion(i: number): Zone { return this.zones[this.zoneOf[i]]; }

  /**
   * Track the player's zone. Returns the zone just left (once the player is at least `margin`
   * metres clear of all its regions), or null.
   */
  update(world: World, x: number, z: number, margin = 1.0): Zone | null {
    const here = world.regionAt(x, z).index;
    if (!this.player) { this.player = this.zoneOfRegion(here); return null; }
    if (this.player.regions.includes(here)) return null;
    // A passage seam can carry the player into another zone without crossing any boundary: then
    // the old zone is left at once (they are nowhere near it any more), same as walking out.
    const p = { x0: x, z0: z, x1: x, z1: z };
    const clear = this.player.regions.every((i) => rectGap(world.regions[i].rect, p) >= margin);
    if (!clear) return null;
    const left = this.player;
    this.player = this.zoneOfRegion(here);
    return left;
  }

  inPlayerZone(i: number) { return !!this.player && this.player.regions.includes(i); }
}
