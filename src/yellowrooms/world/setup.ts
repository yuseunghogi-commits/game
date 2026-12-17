// Starting state of the region system: the authored/generated layout, repaired so that it obeys
// the same joint/clearance rule as everything generated later, with service passages placed and an
// initial topology (mostly ordinary corridors, a few links and one loop).
import { Layout, Rect, Wall } from '../layout';
import type { Fixture } from '../lighting';
import { Rng, mulberry32, pick } from '../rng';
import { CLEAR, Solid, contentSolids, findDefects, grow, occFromSolids, rectGap, rectOf, sealedPockets, wallSolid } from './geom';
import { carveFor } from './generate';
import { fitPassage, footprint } from './passage';
import { World, contentBounds } from './world';
import type { Passage } from './types';

const SNAP = 0.15;
const snap = (v: number) => Math.round(v / SNAP) * SNAP;

export interface RepairReport { before: number; after: number; edits: string[] }

/**
 * Bring the imported layout in line with the rule (walls joined, or ≥ 0.9 m apart). Each defect is
 * fixed by the smallest edit to one wall end: snap it onto the other wall's centreline (a joint),
 * or pull it back until it clears. An edit is kept only if it lowers the defect count and seals no
 * pocket. Shell walls and arch screens are never edited.
 */
export function repairLayout(world: World): RepairReport {
  const edits: string[] = [];
  const all = () => world.solids();
  const count = () => findDefects(all(), []).length;
  const before = count();
  let cur = before;
  for (let pass = 0; pass < 6 && cur > 0; pass++) {
    const defects = findDefects(all(), []);
    for (const d of defects) {
      if (!d.b) continue;
      const pairs: [Solid, Solid][] = [[d.a, d.b], [d.b, d.a]];
      let done = false;
      for (const [s, o] of pairs) {
        if (done || s.kind !== 'wall' || s.owner < 0) continue;
        const reg = world.regions[s.owner];
        const k = reg.content.walls.findIndex((w) => w.x0 === s.x0 && w.z0 === s.z0 && w.x1 === s.x1 && w.z1 === s.z1);
        if (k < 0) continue;
        const w = reg.content.walls[k];
        for (const cand of candidates(w, o)) {
          const len = cand.x1 - cand.x0 + (cand.z1 - cand.z0);
          if (len < 0.6) continue;
          reg.content.walls[k] = cand;
          const n = count();
          // (the pocket check only matters for an edit that would be kept)
          const sealed = n < cur && sealedPockets(occFromSolids(all()), grow(rectOf(wallSolid(cand, 0)), 2)).some((a) => a > 1);
          if (n < cur && !sealed) { cur = n; done = true; edits.push(`${reg.id}: ${fmt(w)} -> ${fmt(cand)}`); break; }
          reg.content.walls[k] = w;
        }
      }
    }
  }
  for (const r of world.regions) r.bounds = contentBounds(r.content, r.rect);
  world.occ = occFromSolids(world.solids());
  return { before, after: cur, edits };
}
const fmt = (w: Wall) => `[${w.x0.toFixed(2)},${w.z0.toFixed(2)}..${w.x1.toFixed(2)},${w.z1.toFixed(2)}]`;

/** Candidate replacements for wall w that might resolve its defect with solid o. */
function candidates(w: Wall, o: Solid): Wall[] {
  const out: Wall[] = [];
  const horiz = w.z0 === w.z1;
  const oh = o.z0 === o.z1 && o.x1 > o.x0;
  const ov = o.x0 === o.x1 && o.z1 > o.z0;
  const h = o.t / 2;
  if (horiz) {
    // perpendicular other wall: move the nearer end onto its centreline
    if (ov) {
      const ex = o.x0;
      if (Math.abs(w.x1 - ex) < Math.abs(w.x0 - ex)) out.push({ ...w, x1: ex }); else out.push({ ...w, x0: ex });
    }
    // pull the nearer end back until it clears o
    const r = rectOf(o);
    const mid = (w.x0 + w.x1) / 2;
    if ((r.x0 + r.x1) / 2 >= mid) out.push({ ...w, x1: snap(Math.min(w.x1, r.x0 - CLEAR - 0.075 - 0.05)) });
    else out.push({ ...w, x0: snap(Math.max(w.x0, r.x1 + CLEAR + 0.075 + 0.05)) });
    // parallel and slightly off-line: put it on o's line when they continue end to end
    if (oh && Math.abs(o.z0 - w.z0) < 1.0) out.push({ ...w, z0: o.z0, z1: o.z0 });
  } else {
    if (oh) {
      const ez = o.z0;
      if (Math.abs(w.z1 - ez) < Math.abs(w.z0 - ez)) out.push({ ...w, z1: ez }); else out.push({ ...w, z0: ez });
    }
    const r = rectOf(o);
    const mid = (w.z0 + w.z1) / 2;
    if ((r.z0 + r.z1) / 2 >= mid) out.push({ ...w, z1: snap(Math.min(w.z1, r.z0 - CLEAR - 0.075 - 0.05)) });
    else out.push({ ...w, z0: snap(Math.max(w.z0, r.z1 + CLEAR + 0.075 + 0.05)) });
    if (ov && Math.abs(o.x0 - w.x0) < 1.0) out.push({ ...w, x0: o.x0, x1: o.x0 });
  }
  void h;
  return out.filter((c) => c.x1 >= c.x0 && c.z1 >= c.z0);
}

/**
 * Place service passages in some regions of the starting layout (never where the opening view
 * looks), carving the interior back from them where needed, then link a few into loops.
 */
export function seedPassages(world: World, seed: number, avoid: number[] = [], n = 9): Passage[] {
  const r: Rng = mulberry32(seed ^ 0x51ed27);
  const order = world.regions.map((g) => g.index).filter((i) => !avoid.includes(i)).sort(() => r() - 0.5);
  const placed: Passage[] = [];
  for (const idx of order) {
    if (placed.length >= n) break;
    const reg = world.regions[idx];
    // spread them out: not next to another passage's region
    if (placed.some((p) => { const g = world.regionAt(p.x, p.z); return Math.abs(g.i - reg.i) + Math.abs(g.j - reg.j) < 2; })) continue;
    if (reg.content.archWalls.length || reg.content.pillars.length > 2) continue;
    const foreign = world.solids().filter((s) => s.owner !== idx);
    const own = contentSolids(reg.content, idx);
    // the region's own walls may give way; nothing else may
    const p = fitPassage(`p${placed.length}`, reg.rect, r, { solids: foreign, avoid: [...reg.content.holes.map((h) => ({ x0: h.cx - 1.5, z0: h.cz - 1.5, x1: h.cx + 1.5, z1: h.cz + 1.5 }))], margin: 1.0, tries: 120 });
    if (!p) continue;
    const before = reg.content;
    const inn = { walls: before.walls.map((w) => ({ ...w })), archWalls: before.archWalls, pillars: before.pillars, holes: before.holes };
    carveFor(inn, p);
    const fp = footprint(p);
    const trial = { ...before, walls: inn.walls, pillars: inn.pillars, archWalls: inn.archWalls, holes: inn.holes, passages: [p], fixtures: before.fixtures.filter((f: Fixture) => rectGap(fp, { x0: f.x, z0: f.z, x1: f.x, z1: f.z }) > 0.9) };
    reg.content = trial;
    const fresh = contentSolids(trial, idx);
    const others = world.solids().filter((s) => s.owner !== idx);
    const bad = findDefects(fresh, others).filter((d) => !own.some((o) => same(o, d.a)) || (d.b && !own.some((o) => same(o, d.b!)) && d.b.owner === idx));
    const occ = occFromSolids(world.solids());
    if (bad.length || sealedPockets(occ, grow(reg.rect, 1)).some((a) => a > 1)) { reg.content = before; continue; }
    reg.bounds = contentBounds(reg.content, reg.rect);
    placed.push(p);
  }
  world.occ = occFromSolids(world.solids());
  world.topo.sync(placed.map((p) => p.id));
  // initial links: one loop of three and two pairs, the rest ordinary corridors
  const ids = placed.map((p) => p.id).sort(() => r() - 0.5);
  if (ids.length >= 3) world.topo.apply({ kind: 'cycle', ids: ids.slice(0, 3) });
  if (ids.length >= 5) world.topo.apply({ kind: 'cycle', ids: ids.slice(3, 5) });
  if (ids.length >= 7) world.topo.apply({ kind: 'cycle', ids: ids.slice(5, 7) });
  world.topo.log = [];
  return placed;
}
const same = (a: Solid, b: Solid) => a.x0 === b.x0 && a.z0 === b.z0 && a.x1 === b.x1 && a.z1 === b.z1 && a.kind === b.kind;

/** The full starting state. `avoid`: regions not to put passages in (e.g. what the opening view shows). */
export function buildWorld(L: Layout, fixtures: Fixture[], seed = 20190513, avoid: number[] = []): { world: World; repair: RepairReport } {
  const world = World.fromLayout(L, fixtures.map((f) => ({ ...f })));
  const repair = repairLayout(world);
  seedPassages(world, seed, avoid);
  return { world, repair };
}

/** Regions the opening view looks into (kept free of passages so the first view stays as authored). */
export const OPENING_REGIONS = ['r3-3', 'r4-3', 'r3-4', 'r4-4', 'r5-4', 'r3-2', 'r4-2', 'r5-2', 'r2-3', 'r2-4', 'r5-3', 'r4-1', 'r3-1'];
export const avoidIndices = (w: World, ids = OPENING_REGIONS) => ids.map((x) => w.region(x).index);
export type { Rect };
void pick;
