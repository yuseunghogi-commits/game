// The world as a fixed grid of regions with stable ids. Every element belongs to exactly one
// region; a region owns its west (x0) and north (z0) boundary lines, so two neighbours never
// both build a wall on their shared line. The outer shell belongs to no region and never changes.
import { HALF, Layout, Rect, Wall } from '../layout';
import type { Fixture } from '../lighting';
import { OccGrid, Solid, contentSolids, grow, occFromSolids, rectOf, union, wallSolid } from './geom';
import type { Passage, Persistence, RegionContent, RegionState, WorldEvent } from './types';
import { Topology, TopoOp } from './topology';
import { passageFixtures } from './passage';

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
  passages: c.passages.map((p) => ({ ...p })),
  archWalls: c.archWalls.map((a) => ({ ...a, arches: a.arches.map((x) => ({ ...x })) })),
  pillars: c.pillars.map((p) => ({ ...p })),
  holes: c.holes.map((h) => ({ ...h, pts: h.pts.map((p) => [p[0], p[1]] as [number, number]) })),
  fixtures: c.fixtures.map((f) => ({ ...f })),
  rooms: c.rooms.map((r) => ({ ...r })),
});

export const emptyContent = (): RegionContent => ({ walls: [], passages: [], archWalls: [], pillars: [], holes: [], fixtures: [], rooms: [] });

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
  for (const f of [...c.fixtures, ...c.passages.flatMap(passageFixtures)]) b = union(b, { x0: f.x - 0.6, z0: f.z - 0.6, x1: f.x + 0.6, z1: f.z + 0.6 });
  for (const h of c.holes) for (const [x, z] of h.pts) b = union(b, { x0: x, z0: z, x1: x, z1: z });
  return grow(b, 0.15);
}

/** Every troffer a region lights the world with: its room fixtures and its passages' own. */
export const allFixtures = (c: RegionContent) => [...c.fixtures, ...c.passages.flatMap(passageFixtures)];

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
  /** where each passage's seam leads (independent of the geometry) */
  topo = new Topology();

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

  /** Every passage, with the region that holds it. */
  passages(): Map<string, { p: Passage; region: number }> {
    const out = new Map<string, { p: Passage; region: number }>();
    for (const r of this.regions) for (const p of r.content.passages) out.set(p.id, { p, region: r.index });
    return out;
  }
  passage(id: string) { return this.passages().get(id); }

  shellSolids(): Solid[] { return this.shell.map((s) => wallSolid(s, -1)); }
  /** All solids, with `replace` substituting proposed contents for some regions. */
  solids(replace?: Map<number, RegionContent>): Solid[] {
    const out = this.shellSolids();
    for (const r of this.regions) out.push(...contentSolids(replace?.get(r.index) ?? r.content, r.index));
    return out;
  }

  /** Commit proposals (and topology operations) atomically. */
  apply(props: Map<number, Proposal>, t: number, ops: TopoOp[] = []) {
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
    // passages that vanished are spliced out of their loops; new ones start as ordinary corridors
    this.topo.sync([...this.passages().keys()]);
    for (const op of ops) this.topo.apply(op, t);
    this.epoch++;
  }

  /**
   * Change only where seams lead. No region's geometry, version or light changes, so nothing
   * prepared for the renderer goes stale (the epoch stays), and nothing visible can change.
   */
  applyTopology(ops: TopoOp[], t: number): [string, string, string][] {
    const out: [string, string, string][] = [];
    for (const op of ops) out.push(...this.topo.apply(op, t));
    return out;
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
      for (const p of r.content.passages) { mix(p.x); mix(p.z); mix(p.rot); }
    }
    for (const ch of this.topo.digest()) mix(ch.charCodeAt(0));
    return (h >>> 0).toString(16);
  }
}
