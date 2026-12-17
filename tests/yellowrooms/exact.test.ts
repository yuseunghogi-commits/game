// The optimized light and layout code must give exactly what the straightforward versions gave:
// each shortcut is checked against the original implementation (kept here as the reference).
import { describe, expect, it } from 'vitest';
import * as THREE from 'three';
import { CEIL, HALF, buildLayout } from '../../src/yellowrooms/layout';
import { Fixture, placeFixtures, solidRects } from '../../src/yellowrooms/lighting';
import { LightField, LightPatch, LightView, freeField } from '../../src/yellowrooms/lightfield';
import { World, allFixtures } from '../../src/yellowrooms/world/world';
import { ON, OccGrid, blockRects, sealedPockets } from '../../src/yellowrooms/world/geom';
import { avoidIndices, buildWorld } from '../../src/yellowrooms/world/setup';
import { CellRegions } from '../../src/yellowrooms/world/visibility';
import { mulberry32 } from '../../src/yellowrooms/rng';
import type { Rect } from '../../src/yellowrooms/layout';

const RADIUS = 9.5, NRAYS = 384, OCC_RES = 0.1;
const OCC_N = Math.round((2 * HALF) / OCC_RES) + 2;
const fkey = (f: Fixture) => `${f.x.toFixed(3)},${f.z.toFixed(3)},${f.alongX ? 1 : 0}`;

// ------------------------------------------------------------------ reference implementations
function refSolveVis(f: Fixture, occ: Uint8Array): Float32Array {
  const occAt = (x: number, z: number) => {
    const i = Math.floor((x + HALF) / OCC_RES), j = Math.floor((z + HALF) / OCC_RES);
    if (i < 0 || j < 0 || i >= OCC_N || j >= OCC_N) return 1;
    return occ[j * OCC_N + i];
  };
  const v = new Float32Array(2 * NRAYS);
  for (let o = 0; o < 2; o++) {
    const off = o === 0 ? -0.35 : 0.35;
    const ox = f.x + (f.alongX ? off : 0), oz = f.z + (f.alongX ? 0 : off);
    for (let k = 0; k < NRAYS; k++) {
      const a = (k / NRAYS) * Math.PI * 2;
      const dx = Math.cos(a), dz = Math.sin(a);
      let t = 0.05;
      while (t < RADIUS && !occAt(ox + dx * t, oz + dz * t)) t += 0.07;
      v[o * NRAYS + k] = t;
    }
  }
  return v;
}

function refMakeView(fixtures: Fixture[], vis: Map<string, Float32Array>): LightView {
  const lit = fixtures.filter((f) => !f.off && f.intensity > 0);
  const tabs = lit.map((f) => vis.get(fkey(f))!);
  const CELL = 4;
  const GN = Math.ceil((2 * HALF) / CELL);
  const buckets: number[][] = Array.from({ length: GN * GN }, () => []);
  lit.forEach((f, i) => {
    const ci = Math.min(GN - 1, Math.max(0, Math.floor((f.x + HALF) / CELL))), cj = Math.min(GN - 1, Math.max(0, Math.floor((f.z + HALF) / CELL)));
    buckets[cj * GN + ci].push(i);
  });
  const span = Math.ceil(RADIUS / CELL);
  const visible = (fi: number, o: number, x: number, z: number) => {
    const f = lit[fi];
    const off = o === 0 ? -0.35 : 0.35;
    const ox = f.x + (f.alongX ? off : 0), oz = f.z + (f.alongX ? 0 : off);
    const dx = x - ox, dz = z - oz;
    const d = Math.hypot(dx, dz);
    let a = Math.atan2(dz, dx);
    if (a < 0) a += Math.PI * 2;
    const fk = (a / (Math.PI * 2)) * NRAYS;
    const k0 = Math.floor(fk) % NRAYS, k1 = (k0 + 1) % NRAYS;
    const t = tabs[fi];
    const hit = Math.min(t[o * NRAYS + k0], t[o * NRAYS + k1]);
    return d < hit + 0.1 ? 1 : 0;
  };
  const last = { warm: 0, flick: 0, slot: -1 };
  const soft = 0.15;
  const direct = (px: number, py: number, pz: number, nx: number, ny: number, nz: number) => {
    const ci = Math.floor((px + HALF) / CELL), cj = Math.floor((pz + HALF) / CELL);
    let e = 0, ew = 0, fl = 0, fs = -1;
    for (let j = Math.max(0, cj - span); j <= Math.min(GN - 1, cj + span); j++)
      for (let i = Math.max(0, ci - span); i <= Math.min(GN - 1, ci + span); i++)
        for (const fi of buckets[j * GN + i]) {
          const f = lit[fi];
          const dx = f.x - px, dz = f.z - pz, dy = CEIL - 0.01 - py;
          const r2 = dx * dx + dz * dz + dy * dy + soft;
          if (r2 > RADIUS * RADIUS) continue;
          const rr = Math.sqrt(r2);
          const cosR = (nx * dx + ny * dy + nz * dz) / rr;
          if (cosR <= 0) continue;
          const cosE = Math.pow(Math.max(0, dy / rr), 0.62);
          const v = 0.5 * (visible(fi, 0, px, pz) + visible(fi, 1, px, pz));
          if (v === 0) continue;
          const c = (f.intensity * cosE * cosR) / r2 * v;
          e += c;
          ew += c * f.warmth;
          if (f.flicker >= 0 && c > fl) { fl = c; fs = f.flicker; }
        }
    last.warm = e > 1e-6 ? ew / e : 0.5;
    last.flick = fl;
    last.slot = fs;
    return e;
  };
  return { direct, last };
}

function refSealedPockets(g: OccGrid, win: Rect, cellOf: (v: number) => number): number[] {
  const lab = new Int32Array(ON * ON);
  const sizes: number[] = [0];
  const touches: boolean[] = [false];
  const stack = new Int32Array(ON * ON);
  const wi0 = cellOf(win.x0), wi1 = cellOf(win.x1), wj0 = cellOf(win.z0), wj1 = cellOf(win.z1);
  for (let s = 0; s < ON * ON; s++) {
    if (g.data[s] || lab[s]) continue;
    const id = sizes.length;
    let sp = 0, n = 0, t = false;
    stack[sp++] = s;
    lab[s] = id;
    while (sp) {
      const c = stack[--sp];
      n++;
      const ci = c % ON, cj = (c / ON) | 0;
      if (!t && ci >= wi0 && ci <= wi1 && cj >= wj0 && cj <= wj1) t = true;
      for (const d of [1, -1, ON, -ON]) {
        const e = c + d;
        if (!g.data[e] && !lab[e]) { lab[e] = id; stack[sp++] = e; }
      }
    }
    sizes.push(n);
    touches.push(t);
  }
  let big = 1;
  for (let k = 1; k < sizes.length; k++) if (sizes[k] > sizes[big]) big = k;
  const out: number[] = [];
  for (let k = 1; k < sizes.length; k++) if (k !== big && touches[k]) out.push(sizes[k] * 0.2 * 0.2);
  return out;
}

// ------------------------------------------------------------------ fixtures
const L = buildLayout();
const { world } = buildWorld(L, placeFixtures(L, solidRects(L)), 20190513, avoidIndices(World.fromLayout(L, [])));
const field = new LightField(world.solids().flatMap(blockRects), world.regions.flatMap((r) => allFixtures(r.content)));

describe('optimized light evaluation is exact', () => {
  it('casts the same rays (free-field skipping lands on the same steps)', () => {
    let n = 0;
    for (const f of field.fixtures) {
      if (f.off || f.intensity <= 0) continue;
      const got = field.vis.get(fkey(f))!;
      const want = refSolveVis(f, field.occ);
      expect(got.length).toBe(want.length);
      for (let k = 0; k < want.length; k++) if (got[k] !== want[k]) throw new Error(`ray ${k} of ${fkey(f)}: ${got[k]} vs ${want[k]}`);
      n++;
    }
    expect(n).toBeGreaterThan(500);
  });

  it('evaluates floor, wall and arbitrary points exactly as the reference', () => {
    const ref = refMakeView(field.fixtures, field.vis);
    const fast = field.view;
    const rnd = mulberry32(5);
    const check = (x: number, y: number, z: number, nx: number, ny: number, nz: number) => {
      const a = ref.direct(x, y, z, nx, ny, nz), b = fast.direct(x, y, z, nx, ny, nz);
      if (!Object.is(a, b) || !Object.is(ref.last.warm, fast.last.warm) || !Object.is(ref.last.flick, fast.last.flick) || ref.last.slot !== fast.last.slot)
        throw new Error(`(${x}, ${y}, ${z}) n=(${nx}, ${ny}, ${nz}): ${a}/${ref.last.warm}/${ref.last.flick}/${ref.last.slot} vs ${b}/${fast.last.warm}/${fast.last.flick}/${fast.last.slot}`);
    };
    // floor texel centres (every 3rd), as the floor map evaluates them
    for (let j = 0; j < 400; j += 3) for (let i = 1; i < 400; i += 3) check(-HALF + (i + 0.5) * 0.25, 0, -HALF + (j + 0.5) * 0.25, 0, 1, 0);
    // wall columns: the same (x, z) at several heights in a row (the visibility memo's case)
    const N4: [number, number][] = [[1, 0], [-1, 0], [0, 1], [0, -1]];
    for (let c = 0; c < 4000; c++) {
      const x = (rnd() - 0.5) * 2 * HALF, z = (rnd() - 0.5) * 2 * HALF;
      const [nx, nz] = N4[c & 3];
      for (const y of [0.02, 0.0825, 0.33, 1.1, 1.705, 2.31, 2.6125, 2.70875, 2.72]) check(x, y, z, nx, 0, nz);
    }
    // anything else: random points, normals, outside the map, at fixture origins
    for (let c = 0; c < 20000; c++) {
      const x = (rnd() - 0.5) * 2.1 * HALF, z = (rnd() - 0.5) * 2.1 * HALF, y = rnd() * CEIL;
      let nx = rnd() - 0.5, ny = rnd() - 0.5, nz = rnd() - 0.5;
      const l = Math.hypot(nx, ny, nz); nx /= l; ny /= l; nz /= l;
      check(x, y, z, nx, ny, nz);
    }
    for (const f of field.fixtures.slice(0, 200)) { check(f.x, 0, f.z, 0, 1, 0); check(f.x + (f.alongX ? 0.35 : 0), 1, f.z + (f.alongX ? 0 : 0.35), 1, 0, 0); }
  });

  it('computes exact chessboard free distances', () => {
    const occ = new Uint8Array(OCC_N * OCC_N);
    const rnd = mulberry32(11);
    const i0 = 300, j0 = 420, i1 = 389, j1 = 497;
    for (let k = 0; k < 40; k++) {
      const a = i0 - 5 + Math.floor(rnd() * 100), b = j0 - 5 + Math.floor(rnd() * 85);
      const w = 1 + Math.floor(rnd() * (k % 3 ? 3 : 12)), h = 1 + Math.floor(rnd() * (k % 3 ? 12 : 3));
      for (let j = b; j < b + h; j++) for (let i = a; i < a + w; i++) occ[j * OCC_N + i] = 1;
    }
    const ff = freeField(occ, i0, j0, i1, j1);
    for (let j = j0; j <= j1; j++)
      for (let i = i0; i <= i1; i++) {
        // nearest occupied cell in the window, or the nearest cell outside it
        let best = Math.min(i - i0 + 1, i1 - i + 1, j - j0 + 1, j1 - j + 1);
        for (let jj = j0; jj <= j1; jj++) for (let ii = i0; ii <= i1; ii++) if (occ[jj * OCC_N + ii]) best = Math.min(best, Math.max(Math.abs(ii - i), Math.abs(jj - j)));
        expect(ff.d[(j - j0) * ff.w + (i - i0)]).toBe(Math.min(255, best));
      }
  });
});

describe('optimized pocket check is exact', () => {
  it('reports the same sealed pockets as a flood fill', () => {
    const rnd = mulberry32(3);
    const cellOf = (v: number) => Math.floor((v + HALF) / 0.2) + 1;
    for (let t = 0; t < 30; t++) {
      const g = new OccGrid();
      // walls, some closing rooms, plus a few blocks
      for (let k = 0; k < 120; k++) {
        const x = (rnd() - 0.5) * 2 * HALF, z = (rnd() - 0.5) * 2 * HALF, len = 2 + rnd() * 25;
        g.rect(rnd() < 0.5 ? { x0: x, z0: z, x1: x + len, z1: z + 0.15 } : { x0: x, z0: z, x1: x + 0.15, z1: z + len });
      }
      for (let k = 0; k < 6; k++) {
        const x = (rnd() - 0.5) * 80, z = (rnd() - 0.5) * 80, s = 1 + rnd() * 6;
        g.rect({ x0: x, z0: z, x1: x + s, z1: z + 0.2 }); g.rect({ x0: x, z0: z + s, x1: x + s, z1: z + s + 0.2 });
        g.rect({ x0: x, z0: z, x1: x + 0.2, z1: z + s }); g.rect({ x0: x + s, z0: z, x1: x + s + 0.2, z1: z + s + 0.2 });
      }
      for (let w = 0; w < 6; w++) {
        const x = (rnd() - 0.5) * 90, z = (rnd() - 0.5) * 90, s = 2 + rnd() * 20;
        const win = { x0: x, z0: z, x1: x + s, z1: z + s * (0.3 + rnd()) };
        expect(sealedPockets(g, win)).toEqual(refSealedPockets(g, win, cellOf));
      }
    }
  });

  it('matches on the real layout', () => {
    const g = world.occ;
    for (const r of world.regions.slice(0, 20)) expect(sealedPockets(g, r.rect)).toEqual(refSealedPockets(g, r.rect, (v) => Math.floor((v + HALF) / 0.2) + 1));
  });
});

describe('light commits are exact', () => {
  it('copies a finished fade exactly as the blend computes it', () => {
    const toH = THREE.DataUtils.toHalfFloat, fromH = THREE.DataUtils.fromHalfFloat;
    const finite = (h: number) => ((h >> 10) & 0x1f) !== 0x1f;
    const rnd = mulberry32(11);
    const as = [0, 0x8000, 1, 0x8001, 0x03ff, 0x0400, 0x3c00, 0xbc00, 0x7bff, 0xfbff];
    while (as.length < 60) { const h = Math.floor(rnd() * 0x10000); if (finite(h)) as.push(h); }
    let n = 0;
    for (const a of as)
      for (let b = 0; b < 0x10000; b++) {
        if (!finite(b)) continue;
        const x = fromH(a), y = fromH(b);
        const want = toH(x + (y - x) * 1), got = b === 0x8000 ? 0 : b;
        if (want !== got) throw new Error(`a=${a.toString(16)} b=${b.toString(16)}: ${want.toString(16)} vs ${got.toString(16)}`);
        n++;
      }
    expect(n).toBeGreaterThan(3_000_000);
  });

  it('writes the texels precomputed while preparing exactly as computing them at commit', () => {
    // two fields in the same state: one applies the patches' precomputed texels, the other is made
    // to compute them itself (as when another patch landed in between)
    const solids = world.solids().flatMap(blockRects), fixtures = world.regions.flatMap((r) => allFixtures(r.content));
    const a = field, b = new LightField(solids, fixtures);
    const run = (f: LightField, dirty: Rect[]) => { const it = f.patch(solids, fixtures, dirty, true); let s = it.next(); while (!s.done) s = it.next(); return s.value as LightPatch; };
    const data = (f: LightField) => [f.texture, f.prev, f.flickTexture, f.fadeTexture].map((t) => t.image.data as unknown as ArrayLike<number>);
    const same = (step: string) => {
      const da = data(a), db = data(b);
      for (let k = 0; k < da.length; k++) for (let i = 0; i < da[k].length; i++) if (!Object.is(da[k][i], db[k][i])) throw new Error(`${step}: texture ${k} index ${i}: ${da[k][i]} vs ${db[k][i]}`);
    };
    same('start');
    const r = world.regions[world.regions.length >> 1].bounds;
    // overlapping changes: the second and third land while texels of the first are still fading
    const steps: [Rect, number, number][] = [
      [r, 2, 10],
      [{ x0: r.x0 + 4, z0: r.z0 - 3, x1: r.x1 + 4, z1: r.z1 - 3 }, 2, 11],
      [{ x0: r.x0 - 6, z0: r.z0 + 2, x1: r.x0 + 1, z1: r.z0 + 8 }, 0, 11.5],
    ];
    for (const [k, [d, dur, now]] of steps.entries()) {
      const pa = run(a, [d]), pb = run(b, [d]);
      a.apply(pa, dur, now);
      b.apply({ ...pb, texVersion: -1 }, dur, now);
      same(`step ${k}`);
    }
  });
});

describe('incremental visibility index is exact', () => {
  it('matches a freshly built index after region bounds change', () => {
    const regs = world.regions.map((r) => ({ ...r }));
    const cells = new CellRegions(regs);
    const rnd = mulberry32(23);
    for (let step = 0; step < 40; step++) {
      // a commit of one to three regions: their bounds grow, shrink or move a little
      const changed = new Set<number>();
      const n = 1 + Math.floor(rnd() * 3);
      while (changed.size < n) changed.add(Math.floor(rnd() * regs.length));
      const areas: Rect[] = [];
      for (const i of changed) {
        const r = regs[i], b = r.bounds;
        areas.push(b);
        const d = () => (rnd() - 0.5) * 3;
        r.bounds = { x0: Math.max(-HALF, b.x0 + d()), z0: Math.max(-HALF, b.z0 + d()), x1: Math.min(HALF, b.x1 + d()), z1: Math.min(HALF, b.z1 + d()) };
        if (r.bounds.x1 < r.bounds.x0) r.bounds.x1 = r.bounds.x0 + 1;
        if (r.bounds.z1 < r.bounds.z0) r.bounds.z1 = r.bounds.z0 + 1;
        areas.push(r.bounds);
      }
      cells.update(regs, areas);
      const fresh = new CellRegions(regs).data;
      for (let k = 0; k < fresh.length; k++) if (cells.data[k] !== fresh[k]) throw new Error(`step ${step}: entry ${k}: ${cells.data[k]} vs ${fresh[k]}`);
    }
  });
});
