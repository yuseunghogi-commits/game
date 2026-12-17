// The world as a fixed grid of regions with stable ids. Every element belongs to exactly one
// region; a region owns its west (x0) and north (z0) boundary lines, so two neighbours never
// both build a wall on their shared line. The outer shell belongs to no region and never changes.
import { HALF, Layout, Rect, Wall } from '../layout';
import type { Fixture } from '../lighting';
import { OccGrid, Solid, contentSolids, grow, occFromSolids, rectOf, union, wallSolid } from './geom';
import type { Persistence, RegionContent, RegionState, WorldEvent } from './types';

export const RN = 8; // regions per side
export const RS = (2 * HALF) / RN; // 12.5 m

export interface Proposal {
  content: RegionContent;
  archetype: string;
  tags: string[];
  persistence: Persistence;
  /** phenomenon instance ids whose intents this proposal fulfils */
  consumed: string[];
}

export interface Snapshot { from: number; content: RegionContent; archetype: string; at: number }

export const cloneContent = (c: RegionContent): RegionContent => ({
  walls: c.walls.map((w) => ({ ...w })),
  archWalls: c.archWalls.map((a) => ({ ...a, arches: a.arches.map((x) => ({ ...x })) })),
  pillars: c.pillars.map((p) => ({ ...p })),
  holes: c.holes.map((h) => ({ ...h, pts: h.pts.map((p) => [p[0], p[1]] as [number, number]) })),
  fixtures: c.fixtures.map((f) => ({ ...f })),
  rooms: c.rooms.map((r) => ({ ...r })),
});

export const emptyContent = (): RegionContent => ({ walls: [], archWalls: [], pillars: [], holes: [], fixtures: [], rooms: [] });

export function regionRect(i: number, j: number): Rect {
  return { x0: -HALF + i * RS, z0: -HALF + j * RS, x1: -HALF + (i + 1) * RS, z1: -HALF + (j + 1) * RS };
}
export const regionIndexAt = (x: number, z: number) => {
  const i = Math.max(0, Math.min(RN - 1, Math.floor((x + HALF) / RS)));
  const j = Math.max(0, Math.min(RN - 1, Math.floor((z + HALF) / RS)));
  return j * RN + i;
};

export function contentBounds(c: RegionContent, rect: Rect): Rect {
  let b = rect;
  for (const s of contentSolids(c, 0)) b = union(b, rectOf(s));
  for (const f of c.fixtures) b = union(b, { x0: f.x - 0.6, z0: f.z - 0.6, x1: f.x + 0.6, z1: f.z + 0.6 });
  for (const h of c.holes) for (const [x, z] of h.pts) b = union(b, { x0: x, z0: z, x1: x, z1: z });
  return grow(b, 0.15);
}

export class World {
  regions: RegionState[] = [];
  shell: Wall[] = [];
  occ: OccGrid;
  time = 0;
  history: Snapshot[] = [];
  events: WorldEvent[] = [];
  /** bumps on every commit; used to invalidate prepared work */
  epoch = 0;
  readonly blackout: Rect;

  constructor(blackout: Rect) {
    this.blackout = blackout;
    for (let j = 0; j < RN; j++)
      for (let i = 0; i < RN; i++) {
        const rect = regionRect(i, j);
        this.regions.push({
          index: j * RN + i, id: `r${i}-${j}`, i, j, rect, content: emptyContent(), bounds: rect,
          version: 0, archetype: 'office', tags: [], persistence: 'ordinary', pending: [], motion: null, lock: null,
          lastSeen: -1e9, seenEver: false, visitedEver: false, occlusions: 0, travelSinceSeen: 0, changedAt: 0, changeCount: 0,
        });
      }
    this.occ = new OccGrid();
  }

  /** Import the authored/generated static layout as the initial state, unchanged. */
  static fromLayout(L: Layout, fixtures: Fixture[]): World {
    const w = new World(L.blackout);
    const on = (v: number) => Math.abs(Math.abs(v) - HALF) < 1e-6;
    for (const wl of L.walls) {
      if ((wl.z0 === wl.z1 && on(wl.z0)) || (wl.x0 === wl.x1 && on(wl.x0))) { w.shell.push(wl); continue; }
      w.regions[regionIndexAt((wl.x0 + wl.x1) / 2, (wl.z0 + wl.z1) / 2)].content.walls.push({ ...wl });
    }
    for (const aw of L.archWalls) {
      const m = (aw.a + aw.b) / 2;
      w.regions[aw.axis === 'x' ? regionIndexAt(m, aw.at) : regionIndexAt(aw.at, m)].content.archWalls.push(aw);
    }
    for (const p of L.pillars) w.regions[regionIndexAt(p.x, p.z)].content.pillars.push({ ...p });
    for (const h of L.holes) w.regions[regionIndexAt(h.cx, h.cz)].content.holes.push(h);
    for (const f of fixtures) w.regions[regionIndexAt(f.x, f.z)].content.fixtures.push(f);
    for (const r of w.regions) {
      for (const rm of L.rooms) {
        const c = { x0: Math.max(rm.x0, r.rect.x0), z0: Math.max(rm.z0, r.rect.z0), x1: Math.min(rm.x1, r.rect.x1), z1: Math.min(rm.z1, r.rect.z1) };
        if ((c.x1 - c.x0) * (c.z1 - c.z0) > 2) r.content.rooms.push(c);
      }
      r.bounds = contentBounds(r.content, r.rect);
      if (r.content.archWalls.length) r.archetype = 'arcade';
      else if (r.content.pillars.length > 6) r.archetype = 'colonnade';
    }
    w.occ = occFromSolids(w.solids());
    return w;
  }

  region(id: string) { return this.regions.find((r) => r.id === id)!; }
  regionAt(x: number, z: number) { return this.regions[regionIndexAt(x, z)]; }
  neighbours(r: RegionState): RegionState[] {
    const out: RegionState[] = [];
    for (const [di, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const i = r.i + di, j = r.j + dj;
      if (i >= 0 && j >= 0 && i < RN && j < RN) out.push(this.regions[j * RN + i]);
    }
    return out;
  }

  shellSolids(): Solid[] { return this.shell.map((s) => wallSolid(s, -1)); }
  /** All solids, with `replace` substituting proposed contents for some regions. */
  solids(replace?: Map<number, RegionContent>): Solid[] {
    const out = this.shellSolids();
    for (const r of this.regions) out.push(...contentSolids(replace?.get(r.index) ?? r.content, r.index));
    return out;
  }

  /** Commit proposals atomically. */
  apply(props: Map<number, Proposal>, t: number) {
    const win: Rect[] = [];
    for (const [idx, p] of props) {
      const r = this.regions[idx];
      win.push(r.bounds);
      r.content = p.content;
      r.archetype = p.archetype;
      r.tags = p.tags;
      r.persistence = p.persistence;
      r.pending = r.pending.filter((it) => !p.consumed.includes(it.phId));
      r.version++;
      r.changedAt = t;
      r.changeCount++;
      r.occlusions = 0;
      // a changed region has to be seen and left behind again before it turns over again
      r.seenEver = false;
      r.travelSinceSeen = 0;
      r.bounds = contentBounds(r.content, r.rect);
      win.push(r.bounds);
    }
    const all = this.solids();
    for (const w of win) this.occ.refresh(grow(w, 0.3), all);
    this.epoch++;
  }

  remember(r: RegionState, t: number) {
    // a visited layout can come back elsewhere later (echo)
    this.history = this.history.filter((h) => h.from !== r.index || t - h.at > 60);
    this.history.push({ from: r.index, content: cloneContent(r.content), archetype: r.archetype, at: t });
    if (this.history.length > 24) this.history.shift();
  }

  /** Deterministic digest of the logical state (for reproducibility tests). */
  digest(): string {
    let h = 2166136261;
    const mix = (v: number) => { h ^= Math.round(v * 1000) | 0; h = Math.imul(h, 16777619); };
    for (const r of this.regions) {
      mix(r.version);
      for (const w of r.content.walls) { mix(w.x0); mix(w.z0); mix(w.x1); mix(w.z1); }
      for (const a of r.content.archWalls) { mix(a.at); mix(a.a); mix(a.b); }
      for (const p of r.content.pillars) { mix(p.x); mix(p.z); }
      for (const f of r.content.fixtures) { mix(f.x); mix(f.z); mix(f.intensity); }
    }
    return (h >>> 0).toString(16);
  }
}
