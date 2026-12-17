// Non-Euclidean spatial topology (headless: no renderer, same logic as the running page).
import { describe, expect, it } from 'vitest';
import { buildLayout } from '../../src/yellowrooms/layout';
import { placeFixtures, solidRects } from '../../src/yellowrooms/lighting';
import { RN, World } from '../../src/yellowrooms/world/world';
import { Director, nullAdapter } from '../../src/yellowrooms/world/director';
import { contentSolids, findDefects, occFromSolids, sealedPockets, grow } from '../../src/yellowrooms/world/geom';
import { Topology } from '../../src/yellowrooms/world/topology';
import { LB, SEAM, P, approaches, carry, footprint, seamCrossing, toLocal, toWorld, dirToLocal } from '../../src/yellowrooms/world/passage';
import { avoidIndices, buildWorld } from '../../src/yellowrooms/world/setup';
import { logicalGraph, graphDistances } from '../../src/yellowrooms/world/zones';
import { Collider } from '../../src/yellowrooms/world/collide';
import { step } from '../../src/yellowrooms/world/traverse';
import type { Passage } from '../../src/yellowrooms/world/types';

const L = buildLayout();
const FX = placeFixtures(L, solidRects(L));
const AVOID = avoidIndices(World.fromLayout(L, []));
const fresh = (seed = 20190513) => buildWorld(L, FX.map((f) => ({ ...f })), seed, AVOID).world;
const dir = (seed = 7, w = fresh()) => new Director(w, nullAdapter, { seed, rate: 1, enabled: false });

type Pt = [number, number];
function stand(d: Director, p: Pt, yaw: number, seconds: number) {
  for (let i = 0; i < seconds * 30; i++) d.update(1 / 30, { x: p[0], z: p[1], yaw }, 0);
}
/** Stand somewhere far from every passage, looking at a wall, until everything else is unseen. */
function parkFar(d: Director, seconds = 3) { stand(d, [0.15, 0.9], -0.2, seconds); }
const grid = (w: World, id: string) => { const r = w.regions[w.passage(id)!.region]; return [r.i, r.j] as const; };
const cheb = (a: readonly [number, number], b: readonly [number, number]) => Math.max(Math.abs(a[0] - b[0]), Math.abs(a[1] - b[1]));
const geomDigest = (w: World) => w.regions.map((r) => `${r.version}:${r.content.walls.length}:${r.content.passages.map((p) => `${p.id}@${p.x},${p.z},${p.rot}`).join('|')}`).join(';');
const topoEvents = (d: Director) => d.events.filter((e) => e.type === 'topology');
/** Stand in passage p's lane B at local (u, v) heading +u. */
const inLaneB = (p: Passage, u: number, v = 0) => { const [x, z] = toWorld(p, u, v); const [fx, fz] = toWorld({ ...p, x: 0, z: 0 }, 1, 0); return { x, z, yaw: Math.atan2(-fx, -fz) }; };
/** Walk straight along the current heading by `dist`, in 5 cm steps, through seams. */
function walkOn(w: World, c: Collider | null, pose: { x: number; z: number; yaw: number }, dist: number, onCross?: (from: string, to: string) => void) {
  let p = pose;
  for (let s = 0; s < dist; s += 0.05) {
    const r = step(w, c, p, -Math.sin(p.yaw) * 0.05, -Math.cos(p.yaw) * 0.05);
    if (r.crossing && onCross) onCross(r.crossing.from, r.crossing.to);
    p = r.pose;
  }
  return p;
}

describe('starting layout', () => {
  it('the imported layout is repaired to the joint/clearance rule (37 defects before, none after)', () => {
    const { world, repair } = buildWorld(L, FX.map((f) => ({ ...f })), 20190513, AVOID);
    expect(repair.before).toBe(37);
    expect(repair.after).toBe(0);
    expect(findDefects(world.solids(), [])).toEqual([]);
    // repairs only shorten or re-seat wall ends: nothing is sealed off
    const occ = occFromSolids(world.solids());
    for (const r of world.regions) expect(sealedPockets(occ, grow(r.rect, 0.5)).filter((a) => a > 1)).toEqual([]);
  });

  it('passages are placed clear of everything, walkable at both mouths, and none in the opening view', () => {
    const w = fresh();
    const ps = [...w.passages().values()];
    expect(ps.length).toBeGreaterThanOrEqual(7);
    for (const { p, region } of ps) {
      expect(AVOID).not.toContain(region);
      const fp = footprint(p);
      const R = w.regions[region].rect;
      expect(fp.x0 >= R.x0 && fp.x1 <= R.x1 && fp.z0 >= R.z0 && fp.z1 <= R.z1).toBe(true);
      // the approach to each mouth is free floor
      const c = new Collider(w);
      for (const a of approaches(p, 1.2)) expect(c.blocked((a.x0 + a.x1) / 2, (a.z0 + a.z1) / 2)).toBe(false);
    }
    expect(w.topo.valid()).toBe(true);
  });
});

describe('topology', () => {
  it('links passages that are far apart on the grid (not neighbours), and keeps ordinary corridors too', () => {
    const w = fresh();
    const links = w.topo.links();
    expect(links.length).toBeGreaterThanOrEqual(4);
    const far = links.filter(([a, b]) => cheb(grid(w, a), grid(w, b)) >= 2);
    expect(far.length).toBeGreaterThanOrEqual(3);
    const ordinary = w.topo.ids().filter((p) => w.topo.next(p) === p);
    expect(ordinary.length).toBeGreaterThan(0);
  });

  it('operations keep the links a permutation, whatever they are combined with', () => {
    const t = new Topology();
    const ids = ['a', 'b', 'c', 'd', 'e', 'f', 'g'];
    t.sync(ids);
    let r = 12345;
    const rnd = () => ((r = (r * 1103515245 + 12345) >>> 0) / 2 ** 32);
    for (let k = 0; k < 500; k++) {
      const a = ids[Math.floor(rnd() * ids.length)], b = ids[Math.floor(rnd() * ids.length)];
      const kind = Math.floor(rnd() * 5);
      if (kind === 0) t.apply({ kind: 'swap', a, b });
      else if (kind === 1) t.apply({ kind: 'straighten', a });
      else if (kind === 2) t.apply({ kind: 'cycle', ids: [a, b, ids[Math.floor(rnd() * ids.length)]] });
      else if (kind === 3) t.apply({ kind: 'reverse', a });
      else t.apply({ kind: 'shuffle', ids: ids.filter(() => rnd() < 0.5), seed: k });
      if (k % 50 === 0) t.sync(ids.filter((x) => x !== 'g' || k % 100 !== 0)); // a passage vanishes and comes back
      expect(t.valid()).toBe(true);
    }
  });

  it('a seam continues in the linked passage at the same local position and heading', () => {
    const w = fresh();
    const [a, b] = w.topo.links().find(([x, y]) => cheb(grid(w, x), grid(w, y)) >= 2)!;
    const pa = w.passage(a)!.p, pb = w.passage(b)!.p;
    let pose = inLaneB(pa, SEAM - 0.4, 0.15);
    pose = { ...pose, yaw: pose.yaw + 0.2 };
    const seen: string[] = [];
    const end = walkOn(w, new Collider(w), pose, 0.6, (f, t) => seen.push(`${f}>${t}`));
    expect(seen).toEqual([`${a}>${b}`]);
    // same local frame on the other side
    const [u, v] = toLocal(pb, end.x, end.z);
    expect(u).toBeGreaterThan(SEAM);
    expect(Math.abs(v)).toBeLessThan(0.5 * P);
    const heading = (p: Passage, yaw: number) => { const [fu, fv] = dirToLocal(p, -Math.sin(yaw), -Math.cos(yaw)); return Math.atan2(fv, fu); };
    expect(heading(pb, end.yaw)).toBeCloseTo(heading(pa, pose.yaw), 6);
    // carrying back the other way returns exactly
    const back = carry(pb, pa, end.x, end.z, end.yaw);
    const [u2, v2] = toLocal(pa, back.x, back.z);
    expect(u2).toBeCloseTo(u, 6);
    expect(v2).toBeCloseTo(v, 6);
    // the far end of the world: the destination is in another part of the grid
    expect(w.regionAt(end.x, end.z).index).toBe(w.passage(b)!.region);
  });

  it('only lane B crosses: walking round the turns or along lanes A and C never jumps', () => {
    const w = fresh();
    const [a] = w.topo.links()[0];
    const p = w.passage(a)!.p;
    for (const [u, v] of [[SEAM - 0.3, P], [SEAM - 0.3, -P], [-P / 2, 0.5], [LB + P / 2, -0.5]] as Pt[]) {
      const [x0, z0] = toWorld(p, u, v), [x1, z1] = toWorld(p, u + 0.6, v);
      expect(seamCrossing(p, x0, z0, x1, z1)).toBe(0);
    }
  });

  it('a loop: walking on through a cycle of passages comes back to where it began', () => {
    const w = fresh();
    const start = w.topo.ids().find((p) => w.topo.cycle(p).length >= 3)!;
    expect(start).toBeTruthy();
    const cyc = w.topo.cycle(start);
    // cross the seam of each passage in turn (re-entering lane B the way the walker would after the turns)
    let at = start;
    const visited: string[] = [];
    for (let k = 0; k < cyc.length; k++) {
      const p = w.passage(at)!.p;
      const pose = inLaneB(p, SEAM - 0.3, 0);
      let to = '';
      walkOn(w, null, pose, 0.5, (_, t) => (to = t));
      visited.push(at);
      at = to;
    }
    expect(at).toBe(start);
    expect(new Set(visited).size).toBe(cyc.length);
    // the regions on the loop are spread over the map
    const regions = new Set(visited.map((p) => w.passage(p)!.region));
    expect(regions.size).toBe(cyc.length);
  });
});

describe('topology changes', () => {
  it('relinking changes where seams lead and nothing else: no geometry, no region versions, no epoch', () => {
    const d = dir();
    parkFar(d);
    const w = d.world;
    const g0 = geomDigest(w), e0 = w.epoch, t0 = w.topo.digest();
    const uid = d.trigger('relink');
    expect(uid).not.toBeNull();
    stand(d, [0.15, 0.9], -0.2, 2);
    expect(topoEvents(d).length).toBe(1);
    expect(w.topo.digest()).not.toBe(t0);
    expect(geomDigest(w)).toBe(g0);
    expect(w.epoch).toBe(e0);
    expect(w.topo.valid()).toBe(true);
  });

  it('a previously used opening can lead somewhere else after the player has left its zone', () => {
    const d = dir(11);
    const w = d.world;
    const [a, b] = w.topo.links().find(([x, y]) => cheb(grid(w, x), grid(w, y)) >= 2)!;
    // go through a -> b, then walk away from b's region and out of its zone
    const pa = w.passage(a)!.p;
    let pose = inLaneB(pa, SEAM - 0.5, 0);
    stand(d, [pose.x, pose.z], pose.yaw, 1);
    pose = walkOn(w, null, pose, 1.0, (f, t) => d.teleport(f, t, { x: 0, z: 0, yaw: 0 }));
    stand(d, [pose.x, pose.z], pose.yaw, 1);
    expect(d.inPassage).toBe(b);
    // while the player is in b, nothing that b (or what it leads to) depends on may change
    const others = d.freePassages().filter((p) => p !== a && p !== b);
    // (walking back through b goes to σ⁻¹(b) = a; re-dealing a's destination changes that)
    d.trigger('relink', { passages: [a, others[0]] });
    stand(d, [pose.x, pose.z], pose.yaw, 3);
    expect(w.topo.prev(b)).toBe(a);
    // the player leaves: far away, in another zone; the pending change lands
    parkFar(d, 4);
    expect(d.zones.inPlayerZone(w.passage(b)!.region)).toBe(false);
    expect(w.topo.prev(b)).not.toBe(a);
    // walking back through b now leads elsewhere
    const pb = w.passage(b)!.p;
    let back = '';
    const p2 = inLaneB(pb, SEAM + 0.3, 0);
    walkOn(w, null, { ...p2, yaw: p2.yaw + Math.PI }, 0.6, (_, t) => (back = t));
    expect(back).not.toBe(a);
    expect(back).not.toBe('');
  });

  it('connected zones follow the logical topology, not grid adjacency', () => {
    const w = fresh();
    const g = logicalGraph(w);
    for (const [a, b] of w.topo.links()) {
      const ra = w.passage(a)!.region, rb = w.passage(b)!.region;
      expect(graphDistances(g, ra)[rb]).toBe(1);
    }
    const d = dir(3, w);
    let together = 0;
    for (const [a, b] of w.topo.links()) if (d.zones.zoneOf[w.passage(a)!.region] === d.zones.zoneOf[w.passage(b)!.region]) together++;
    expect(together).toBeGreaterThan(0);
  });

  it('a teleport within the player zone is not leaving it; arriving in another zone is', () => {
    const d = dir(5);
    const w = d.world;
    const [a, b] = w.topo.links().find(([x, y]) => d.zones.zoneOf[w.passage(x)!.region] === d.zones.zoneOf[w.passage(y)!.region] && cheb(grid(w, x), grid(w, y)) >= 2)!;
    const pa = w.passage(a)!.p, pb = w.passage(b)!.p;
    const s = inLaneB(pa, SEAM - 0.2, 0);
    stand(d, [s.x, s.z], s.yaw, 1);
    const zone = d.zones.player!.id;
    const t = inLaneB(pb, SEAM + 0.2, 0);
    d.teleport(a, b, t);
    stand(d, [t.x, t.z], t.yaw, 1);
    expect(d.zones.player!.id).toBe(zone);
    expect(d.events.some((e) => e.type === 'zone-exit')).toBe(false);
  });

  it('the destination of the passage the player stands in is protected and counts as in view', () => {
    const d = dir(9);
    const w = d.world;
    const [a, b] = w.topo.links()[0];
    const s = inLaneB(w.passage(a)!.p, SEAM - 0.2, 0);
    stand(d, [s.x, s.z], s.yaw, 1);
    expect(d.inPassage).toBe(a);
    expect(d.visible[w.passage(b)!.region]).toBe(1);
    expect(d.visible[w.passage(w.topo.prev(a))!.region]).toBe(1);
    // geometry there may not change while it could be one step away
    const target = w.regions[w.passage(b)!.region];
    const v0 = target.version;
    d.trigger('hollow', { regions: [target.index] });
    stand(d, [s.x, s.z], s.yaw, 4);
    expect(target.version).toBe(v0);
  });

  it('topology and geometry change together and separately, overlapping on the same regions without corruption', () => {
    const d = dir(21);
    parkFar(d);
    const w = d.world;
    const before = w.passages().size;
    // bore: new passage + link; expand: a hall reached through a new passage; relink and loop on top
    expect(d.trigger('bore')).not.toBeNull();
    expect(d.trigger('expand')).not.toBeNull();
    d.trigger('relink');
    d.trigger('loop');
    stand(d, [0.15, 0.9], -0.2, 12);
    expect(w.passages().size).toBeGreaterThan(before);
    expect(w.topo.valid()).toBe(true);
    expect(new Set(w.topo.ids())).toEqual(new Set(w.passages().keys()));
    // new passages are linked into the network (not left as dead ends)
    const fresh = [...w.passages().keys()].filter((p) => !p.match(/^p\d$/));
    expect(fresh.some((p) => w.topo.next(p) !== p)).toBe(true);
    // every region is still rule-abiding
    expect(findDefects(w.solids(), [])).toEqual([]);
    // the same region taking two phenomena at once
    const reg = w.regions[w.passage(fresh[0])!.region];
    d.trigger('subdivide', { regions: [reg.index] });
    d.trigger('relink', { passages: [fresh[0], w.topo.ids().find((p) => p !== fresh[0] && d.freePassages().includes(p))!] });
    stand(d, [0.15, 0.9], -0.2, 10);
    expect(w.topo.valid()).toBe(true);
    expect(new Set(w.topo.ids())).toEqual(new Set(w.passages().keys()));
    expect(findDefects(w.solids(), [])).toEqual([]);
  });

  it('a duplicated room looks like its source (same passage, same place) but is another place that leads elsewhere', () => {
    const d = dir(33);
    parkFar(d);
    const w = d.world;
    const uid = d.trigger('duplicate');
    expect(uid).not.toBeNull();
    stand(d, [0.15, 0.9], -0.2, 6);
    const commit = d.events.find((e) => e.type === 'commit' && String(e.detail.label).startsWith('duplicate'));
    expect(commit).toBeTruthy();
    const target = w.region((commit!.detail.regions as string[])[0]);
    const src = w.regions[Number(target.archetype.startsWith('echo:') ? w.region(target.archetype.slice(5)).index : -1)];
    expect(src).toBeTruthy();
    const ps = src.content.passages[0], pt = target.content.passages[0];
    expect(pt).toBeTruthy();
    expect(pt.id).not.toBe(ps.id);
    // same placement relative to its room
    if (pt.rot === ps.rot) {
      expect(pt.x - target.rect.x0).toBeCloseTo(ps.x - src.rect.x0, 6);
      expect(pt.z - target.rect.z0).toBeCloseTo(ps.z - src.rect.z0, 6);
    }
    expect(w.topo.next(pt.id)).not.toBe(w.topo.next(ps.id));
  });

  it('passages persist through ordinary reconstruction; one that is built away is spliced out of its loop', () => {
    const d = dir(41);
    parkFar(d);
    const w = d.world;
    const id = d.freePassages().find((p) => w.topo.cycle(p).length >= 2)!;
    const reg = w.passage(id)!.region;
    // ordinary turnover keeps a region's passage (maybe re-routed)
    d.trigger('elongate', { regions: [reg] });
    stand(d, [0.15, 0.9], -0.2, 6);
    expect(w.regions[reg].content.passages.map((p) => p.id)).toContain(id);
    // a rebuild that drops it: the loop closes over the gap, nothing dangles
    const cyc = w.topo.cycle(id);
    w.regions[reg].pending.push({ phId: 'drop', def: 'hollow', params: { passage: 'none' }, persistence: 'ordinary', at: d.t });
    stand(d, [0.15, 0.9], -0.2, 6);
    expect(w.passage(id)).toBeUndefined();
    expect(w.topo.has(id)).toBe(false);
    expect(w.topo.valid()).toBe(true);
    if (cyc.length >= 3) expect(w.topo.cycle(cyc.find((p) => p !== id)!).length).toBe(cyc.length - 1);
  });

  it('large-scale tangle re-deals the free network in separate waves', () => {
    const d = dir(55);
    parkFar(d);
    const w = d.world;
    const before = w.topo.digest();
    expect(d.trigger('tangle')).not.toBeNull();
    const times: number[] = [];
    for (let k = 0; k < 30 * 25; k++) {
      const n = topoEvents(d).length;
      d.update(1 / 30, { x: 0.15, z: 0.9, yaw: -0.2 }, 0);
      if (topoEvents(d).length > n) times.push(d.t);
    }
    expect(times.length).toBeGreaterThanOrEqual(2);
    expect(times[times.length - 1] - times[0]).toBeGreaterThan(1);
    expect(w.topo.digest()).not.toBe(before);
    expect(w.topo.valid()).toBe(true);
  });
});

describe('reproducibility', () => {
  it('the same seed and the same path give the same world and the same topology', () => {
    const run = () => {
      const d = dir(77);
      parkFar(d);
      d.trigger('relink'); d.trigger('bore'); d.trigger('loop');
      stand(d, [0.15, 0.9], -0.2, 8);
      stand(d, [-20, -1], 1.6, 4);
      return d.world.digest() + '|' + d.world.topo.digest();
    };
    expect(run()).toBe(run());
  });

  it('the starting world is the same for the same seed and differs for another', () => {
    expect(fresh(5).digest()).toBe(fresh(5).digest());
    expect(fresh(5).topo.digest()).not.toBe(fresh(6).topo.digest());
  });
});

describe('collision', () => {
  it('walls stop the camera (it slides along them) and passage walls cannot be walked through', () => {
    const w = fresh();
    const c = new Collider(w);
    const p = w.passage(w.topo.ids()[0])!.p;
    // try to walk from lane B straight across the septum into lane A
    const [x0, z0] = toWorld(p, SEAM, 0);
    const [x1, z1] = toWorld(p, SEAM, 1.8);
    const [x, z] = c.move(x0, z0, x1 - x0, z1 - z0);
    const [, v] = toLocal(p, x, z);
    expect(v).toBeLessThan(0.9 - 0.075);
    expect(c.blocked(x, z)).toBe(false);
  });
});

void RN; void contentSolids;
