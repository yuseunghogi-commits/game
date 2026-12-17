// Spatial reconstruction system (headless: no renderer, same logic as the running page).
import { describe, expect, it } from 'vitest';
import { buildLayout } from '../../src/yellowrooms/layout';
import { placeFixtures, solidRects } from '../../src/yellowrooms/lighting';
import { World, RN } from '../../src/yellowrooms/world/world';
import { Director, nullAdapter } from '../../src/yellowrooms/world/director';
import { HIDE_TIME, instantEligible } from '../../src/yellowrooms/world/eligibility';
import { contentSolids, findDefects, occFromSolids, sealedPockets } from '../../src/yellowrooms/world/geom';
import { generateTx, sharedParams } from '../../src/yellowrooms/world/generate';
import { compose } from '../../src/yellowrooms/world/phenomena';
import { mulberry32 } from '../../src/yellowrooms/rng';

const L = buildLayout();
const FX = placeFixtures(L, solidRects(L));
const freshWorld = () => World.fromLayout(L, FX.map((f) => ({ ...f })));
const dir = (seed = 7, rate = 1, enabled = false) => new Director(freshWorld(), nullAdapter, { seed, rate, enabled });

type P = [number, number];
/** Walk through waypoints at 3 m/s, simulated at 30 Hz, looking where it goes (with a slow sway). */
function walk(d: Director, wps: P[], sway = 0.6) {
  let n = 0;
  for (let k = 0; k < wps.length - 1; k++) {
    const [ax, az] = wps[k], [bx, bz] = wps[k + 1];
    const steps = Math.ceil(Math.hypot(bx - ax, bz - az) / 0.1);
    const yaw = Math.atan2(-(bx - ax), -(bz - az));
    for (let i = 0; i < steps; i++, n++) {
      const u = i / steps;
      d.update(1 / 30, { x: ax + (bx - ax) * u, z: az + (bz - az) * u, yaw: yaw + sway * Math.sin(n / 40) }, 0);
    }
  }
}
function stand(d: Director, p: P, yaw: number, seconds: number) {
  for (let i = 0; i < seconds * 30; i++) d.update(1 / 30, { x: p[0], z: p[1], yaw }, 0);
}
const LOOP: P[] = [[0.15, 0.9], [0, -8], [-5, -14], [-20, -1], [-36, -1], [-40, 20], [-10, 30], [10, 25], [30, 20], [40, 0], [20, -20], [0, -30], [-30, -35], [-35, -10], [-5, -3], [0.15, 0.9]];

/** Every element of the given regions obeys the joint/clearance rule against everything. */
function defectsIn(w: World, regions: number[]) {
  const fresh = regions.flatMap((i) => contentSolids(w.regions[i].content, i));
  const others = [...w.shellSolids(), ...w.regions.filter((g) => !regions.includes(g.index)).flatMap((g) => contentSolids(g.content, g.index))];
  return findDefects(fresh, others, (o) => (regions.includes(o) ? w.regions[o].rect : null));
}
const commits = (d: Director) => d.events.filter((e) => e.type === 'commit' || e.type === 'motion-end');

describe('reconstruction eligibility', () => {
  it('requires the region to be out of sight now and for a while, away from the player and outside their zone', () => {
    const d = dir();
    stand(d, [0.15, 0.9], -0.2, 0.5);
    const o = d.observer();
    const here = d.world.regionAt(0.15, 0.9);
    expect(instantEligible(here, o)).toBe(false); // player's own region
    const seen = d.world.regions.filter((r) => d.visible[r.index]);
    expect(seen.length).toBeGreaterThan(2);
    for (const r of seen) expect(instantEligible(r, o)).toBe(false);
    // turn around: what was seen is hidden now, but only recently
    stand(d, [0.15, 0.9], -0.2 + Math.PI, 0.3);
    const o2 = d.observer();
    const justHidden = seen.filter((r) => !d.visible[r.index] && !d.zones.inPlayerZone(r.index));
    expect(justHidden.length).toBeGreaterThan(0);
    for (const r of justHidden) expect(instantEligible(r, o2)).toBe(false);
    stand(d, [0.15, 0.9], -0.2 + Math.PI, HIDE_TIME + 0.3);
    const o3 = d.observer();
    expect(justHidden.some((r) => !d.visible[r.index] && instantEligible(r, o3))).toBe(true);
    // a locked or moving region is never eligible
    const r0 = justHidden.find((r) => instantEligible(r, o3))!;
    r0.lock = 'other-job';
    expect(instantEligible(r0, o3)).toBe(false);
  });

  it('ordinary reconstruction only follows observation: unseen regions are not reshuffled', () => {
    const d = dir(3, 6, true);
    stand(d, [0.15, 0.9], -0.2, 20);
    // standing still: nothing passed out of sight through movement, so nothing ordinary happens
    expect(commits(d).filter((e) => e.detail.label === 'ordinary').length).toBe(0);
    walk(d, LOOP);
    const ord = commits(d).filter((e) => e.detail.label === 'ordinary');
    expect(ord.length).toBeGreaterThan(3);
  });
});

describe('connected-zone exit', () => {
  it('the player leaves a zone only when clear of every one of its regions', () => {
    const d = dir();
    stand(d, [0.15, 0.9], 0, 0.2);
    const zone = d.zones.player!;
    expect(zone.regions).toContain(d.world.regionAt(0.15, 0.9).index);
    // move around inside the zone: still inside
    for (const i of zone.regions) {
      const r = d.world.regions[i].rect;
      stand(d, [(r.x0 + r.x1) / 2, (r.z0 + r.z1) / 2], 0, 0.2);
      expect(d.zones.player).toBe(zone);
    }
    // step just outside one region of the zone (less than 1 m): not yet left
    const outside = d.world.regions.find((g) => !zone.regions.includes(g.index) && zone.regions.some((i) => Math.abs(d.world.regions[i].i - g.i) + Math.abs(d.world.regions[i].j - g.j) === 1))!;
    const near = zone.regions.map((i) => d.world.regions[i]).find((z) => Math.abs(z.i - outside.i) + Math.abs(z.j - outside.j) === 1)!;
    const edge: P = outside.i !== near.i ? [outside.i > near.i ? outside.rect.x0 + 0.5 : outside.rect.x1 - 0.5, (outside.rect.z0 + outside.rect.z1) / 2] : [(outside.rect.x0 + outside.rect.x1) / 2, outside.j > near.j ? outside.rect.z0 + 0.5 : outside.rect.z1 - 0.5];
    stand(d, edge, 0, 0.3);
    expect(d.zones.player).toBe(zone);
    expect(d.events.some((e) => e.type === 'zone-exit')).toBe(false);
    // well clear of the zone
    stand(d, [(outside.rect.x0 + outside.rect.x1) / 2 + (outside.i - near.i) * 3, (outside.rect.z0 + outside.rect.z1) / 2 + (outside.j - near.j) * 3], 0, 0.3);
    const exit = d.events.find((e) => e.type === 'zone-exit');
    expect(exit?.detail.zone).toBe(zone.id);
    expect(d.zones.player).not.toBe(zone);
  });

  it('phenomena never change the zone the player is in until they leave it', () => {
    const d = dir(11, 4);
    stand(d, [0.15, 0.9], -0.2, 0.3);
    const zone = d.zones.player!.regions.slice();
    const before = zone.map((i) => d.world.regions[i].version);
    d.trigger('restructure');
    // look away and wait: everything else may land, the player's zone may not
    stand(d, [0.15, 0.9], -0.2 + Math.PI, 40);
    expect(zone.map((i) => d.world.regions[i].version)).toEqual(before);
    expect(zone.some((i) => d.world.regions[i].pending.some((p) => p.def === 'restructure'))).toBe(true);
    // walk well away, out of the zone, and keep moving
    walk(d, [[0.15, 0.9], [0, -8], [-20, -1], [-36, -1], [-40, 20], [-10, 30]]);
    stand(d, [-10, 30], 0, 10);
    const changed = zone.filter((i, k) => d.world.regions[i].version !== before[k]);
    expect(changed.length).toBeGreaterThan(0);
  });
});

describe('phenomena', () => {
  it('simultaneous phenomena in different places both land, and leave coherent geometry', () => {
    const d = dir(21, 4);
    stand(d, [0.15, 0.9], -0.2, 0.3);
    const a = d.trigger('elongate', { regions: [d.world.region('r0-0').index, d.world.region('r1-0').index] })!;
    const b = d.trigger('subdivide', { regions: [d.world.region('r6-7').index, d.world.region('r7-7').index] })!;
    expect(a && b).toBeTruthy();
    stand(d, [0.15, 0.9], -0.2, 6);
    const labels = commits(d).map((e) => e.detail.label);
    expect(labels).toContain(a.uid);
    expect(labels).toContain(b.uid);
    for (const id of ['r0-0', 'r1-0', 'r6-7', 'r7-7']) expect(d.world.region(id).version).toBeGreaterThan(0);
    expect(defectsIn(d.world, ['r0-0', 'r1-0', 'r6-7', 'r7-7'].map((x) => d.world.region(x).index))).toEqual([]);
    expect(sealedPockets(occFromSolids(d.world.solids()), d.world.region('r0-0').rect).filter((x) => x > 1)).toEqual([]);
  });

  it('overlapping phenomena on the same space combine into an architecture neither makes alone', () => {
    const d = dir(5, 4);
    stand(d, [0.15, 0.9], -0.2, 0.3);
    const target = [d.world.region('r0-6').index, d.world.region('r1-6').index];
    const a = d.trigger('elongate', { regions: target })!;
    const b = d.trigger('colonnade', { regions: target })!;
    stand(d, [0.15, 0.9], -0.2, 6);
    for (const i of target) {
      const r = d.world.regions[i];
      expect(r.archetype).toBe('nave');
      expect(r.tags).toEqual(expect.arrayContaining(['elongate', 'colonnade']));
      expect(r.pending.filter((p) => p.phId === a.uid || p.phId === b.uid)).toEqual([]);
      expect(r.content.pillars.length).toBeGreaterThan(2);
    }
    // both landed in one transaction
    const c = commits(d).filter((e) => (e.detail.regions as string[]).includes('r0-6'));
    expect(c.length).toBe(1);
    expect(defectsIn(d.world, target)).toEqual([]);
  });

  it('composition depends on the current state too (a gallery that is subdivided becomes corridor + cells)', () => {
    const w = freshWorld();
    const r = w.regions[10];
    r.archetype = 'gallery';
    const c = compose(r, [{ phId: 'p', def: 'subdivide', params: {}, persistence: 'ordinary', at: 0 }], sharedParams(mulberry32(1)), [], mulberry32(2));
    expect(c.recipe.archetype).toBe('gallery-cells');
  });

  it('a creeping wall moves gradually, then settles where it ended', () => {
    const d = dir(9, 1);
    stand(d, [0.15, 0.9], -0.2, 0.3);
    const inst = d.trigger('drift');
    expect(inst).toBeTruthy();
    stand(d, [0.15, 0.9], -0.2, 0.2);
    const g = d.world.regions[inst!.regions[0]];
    expect(g.motion).toBeTruthy();
    const m = g.motion!;
    // the imported starting layout is not held to the joint rule; the move must not add defects
    const before = defectsIn(d.world, [g.index]).length;
    const progress: number[] = [];
    for (let k = 0; k < 8; k++) { stand(d, [0.15, 0.9], -0.2, m.duration / 8); progress.push(g.motion?.progress ?? 1); }
    // monotonic, several intermediate states
    expect(progress.filter((p) => p > 0.05 && p < 0.95).length).toBeGreaterThan(3);
    for (let k = 1; k < progress.length; k++) expect(progress[k]).toBeGreaterThanOrEqual(progress[k - 1]);
    stand(d, [0.15, 0.9], -0.2, 3);
    expect(g.motion).toBeNull();
    expect(d.events.some((e) => e.type === 'motion-end')).toBe(true);
    expect(defectsIn(d.world, [g.index]).length).toBeLessThanOrEqual(before);
  });
});

describe('persistence', () => {
  it('permanent spaces never change; overwritable ones resist ordinary reconstruction but not later phenomena', () => {
    const d = dir(13, 8, true);
    const perm = d.world.region('r0-0');
    const over = d.world.region('r7-0');
    perm.persistence = 'permanent';
    over.persistence = 'overwritable';
    over.seenEver = true; over.occlusions = 5;
    walk(d, LOOP);
    walk(d, LOOP);
    expect(perm.version).toBe(0);
    expect(commits(d).some((e) => e.detail.label === 'ordinary' && (e.detail.regions as string[]).includes('r7-0'))).toBe(false);
    // a later special phenomenon may overwrite it
    const v = over.version;
    d.trigger('hollow', { regions: [over.index] });
    stand(d, [0.15, 0.9], -0.2, 5);
    expect(over.version).toBeGreaterThan(v);
    // a large restructure leaves the permanent one alone
    d.trigger('restructure', { regions: d.world.regions.map((g) => g.index) });
    walk(d, LOOP);
    expect(perm.version).toBe(0);
  });

  it('transient spaces are reconstructed after the player has left their zone', () => {
    const d = dir(17, 4);
    stand(d, [0.15, 0.9], -0.2, 0.3);
    const zone = d.zones.player!;
    const r = d.world.regions[zone.regions[0]];
    r.persistence = 'transient';
    const v = r.version;
    stand(d, [0.15, 0.9], -0.2, 5);
    expect(r.version).toBe(v); // still inside
    walk(d, [[0.15, 0.9], [0, -8], [-20, -1], [-36, -1], [-40, 20]]);
    stand(d, [-40, 20], 0, 15);
    expect(r.version).toBeGreaterThan(v);
    expect(r.persistence).toBe('ordinary');
  });
});

describe('large-scale transformation', () => {
  it('propagates in waves: some regions together, others later, plus independent distant clusters', () => {
    const d = dir(29, 4);
    stand(d, [0.15, 0.9], -0.2, 0.3);
    const inst = d.trigger('restructure')!;
    expect(inst.regions.length).toBeGreaterThan(12);
    walk(d, LOOP);
    walk(d, LOOP);
    const rs = commits(d).filter((e) => String(e.detail.label).startsWith(inst.uid));
    const times = [...new Set(rs.map((e) => e.t.toFixed(1)))];
    expect(rs.some((e) => (e.detail.regions as string[]).length > 1)).toBe(true); // simultaneous
    expect(times.length).toBeGreaterThan(2); // sequential
    expect(rs.some((e) => String(e.detail.label).startsWith(inst.uid + '.'))).toBe(true); // independent
    const landed = new Set(rs.flatMap((e) => e.detail.regions as string[]));
    expect(landed.size).toBeGreaterThan(inst.regions.length * 0.6);
    // the whole world is still coherent
    expect(defectsIn(d.world, [...landed].map((x) => d.world.region(x).index))).toEqual([]);
    expect(sealedPockets(occFromSolids(d.world.solids()), { x0: -50, z0: -50, x1: 50, z1: 50 }).filter((a) => a > 1)).toEqual([]);
  });

  it('never commits an instant change to a region that is in view (the director refuses)', () => {
    const d = dir(31, 8, true);
    // the director throws on a visible instant commit; a long walk must not hit it
    walk(d, LOOP, 1.4);
    walk(d, LOOP, 1.4);
    const cs = commits(d).filter((e) => e.type === 'commit');
    expect(cs.length).toBeGreaterThan(10);
    for (const e of cs) if (e.detail.kind !== 'light' || !String(e.detail.label).startsWith('fade')) expect(e.detail.visible).toBe(0);
  });
});

describe('determinism', () => {
  const run = (seed: number) => {
    const d = dir(seed, 6, true);
    walk(d, LOOP);
    d.trigger('restructure');
    walk(d, LOOP);
    return { digest: d.world.digest(), seq: commits(d).map((e) => `${e.t.toFixed(2)}:${(e.detail.regions as string[]).join(',')}:${(e.detail.archetypes as string[]).join(',')}`) };
  };
  it('the same seed and the same path give the same world', () => {
    const a = run(123), b = run(123);
    expect(a.seq.length).toBeGreaterThan(5);
    expect(b).toEqual(a);
  });
  it('a different seed gives a different world', () => {
    expect(run(124).digest).not.toBe(run(123).digest);
  });
});

describe('generator', () => {
  it('every archetype produces rule-abiding, connected regions across many seeds', () => {
    const w = freshWorld();
    const arches = ['office', 'hall', 'islands', 'gallery', 'gallery-cells', 'cells', 'colonnade', 'hypostyle', 'nave', 'arcade', 'arcade-gallery', 'screens'];
    const r = mulberry32(99);
    let ok = 0;
    for (const a of arches)
      for (let k = 0; k < 6; k++) {
        const i = 1 + Math.floor(r() * (RN - 3)), j = 1 + Math.floor(r() * (RN - 3));
        const ids = [j * RN + i, j * RN + i + 1, (j + 1) * RN + i];
        const P = sharedParams(r);
        const res = generateTx(w, new Map(ids.map((x) => [x, { archetype: a, params: P, mods: [] }])), 500 + k);
        if (!res) continue;
        ok++;
        const fresh = ids.flatMap((x) => contentSolids(res.contents.get(x)!, x));
        const others = w.solids(res.contents).filter((s) => !ids.includes(s.owner));
        expect(findDefects(fresh, others, (o) => (ids.includes(o) ? w.regions[o].rect : null))).toEqual([]);
        for (const x of ids) {
          const c = res.contents.get(x)!;
          expect(c.fixtures.length).toBeGreaterThan(0);
          for (const f of c.fixtures) expect(f.x > w.regions[x].rect.x0 && f.x < w.regions[x].rect.x1).toBe(true);
        }
      }
    expect(ok).toBeGreaterThan(arches.length * 5);
  });
});
