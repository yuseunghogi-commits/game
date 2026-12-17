// Ceiling-fixture placement and a one-time light bake.
// Every troffer is treated as a downward Lambertian emitter. Visibility is solved in 2D
// (all partitions run floor-to-ceiling), using a per-fixture polar visibility table.
// Results: a floor/bounce/wall-distance map (world XZ) and a function for per-vertex wall light.
import * as THREE from 'three';
import { ArchWall, CEIL, HALF, Layout, Pillar, Rect, WALL_T, Wall, inside, reservedZones } from './layout';
import { hash2, mulberry32, range } from './rng';

export interface Fixture {
  x: number;
  z: number;
  alongX: boolean; // long (1.2 m) axis along X
  intensity: number;
  off: boolean;
  flicker: number; // -1 = steady, otherwise index into flicker slots
  warmth: number; // 0 = cooler tube, 1 = warmer / older tube
}

export const TILE = 0.6;
const RADIUS = 9.5;
const NRAYS = 384;

// --------------------------------------------------------------------------- occupancy
const OCC_RES = 0.1;
const OCC_N = Math.round((2 * HALF) / OCC_RES) + 2;

function rasterRect(occ: Uint8Array, x0: number, z0: number, x1: number, z1: number) {
  const i0 = Math.max(0, Math.floor((x0 + HALF) / OCC_RES)), i1 = Math.min(OCC_N - 1, Math.floor((x1 + HALF) / OCC_RES));
  const j0 = Math.max(0, Math.floor((z0 + HALF) / OCC_RES)), j1 = Math.min(OCC_N - 1, Math.floor((z1 + HALF) / OCC_RES));
  for (let j = j0; j <= j1; j++) for (let i = i0; i <= i1; i++) occ[j * OCC_N + i] = 1;
}

/** Solid footprints (x0,z0,x1,z1) of everything that blocks light. */
export function solidRects(L: Layout): Rect[] {
  const h = WALL_T / 2;
  const out: Rect[] = L.walls.map((w: Wall) => ({ x0: w.x0 - h, z0: w.z0 - h, x1: w.x1 + h, z1: w.z1 + h }));
  for (const aw of L.archWalls) {
    const ht = aw.t / 2;
    for (const [p, q] of archSolids(aw)) out.push(aw.axis === 'x' ? { x0: p, z0: aw.at - ht, x1: q, z1: aw.at + ht } : { x0: aw.at - ht, z0: p, x1: aw.at + ht, z1: q });
  }
  for (const p of L.pillars as Pillar[]) out.push({ x0: p.x - p.s / 2, z0: p.z - p.s / 2, x1: p.x + p.s / 2, z1: p.z + p.s / 2 });
  return out;
}

/** Full-height solid intervals of an arch wall (between the openings). */
export function archSolids(aw: ArchWall): [number, number][] {
  const out: [number, number][] = [];
  let cur = aw.a;
  for (const ar of aw.arches) {
    out.push([cur, ar.c - ar.w / 2]);
    cur = ar.c + ar.w / 2;
  }
  out.push([cur, aw.b]);
  return out;
}

// --------------------------------------------------------------------------- fixtures
export function placeFixtures(L: Layout, solids: Rect[]): Fixture[] {
  let r = mulberry32(77);
  const res = reservedZones();
  const fixtures: Fixture[] = [];
  const blocked = (x: number, z: number, alongX: boolean) => {
    const hx = (alongX ? 0.6 : 0.3) + 0.12, hz = (alongX ? 0.3 : 0.6) + 0.12;
    return solids.some((s) => x + hx > s.x0 && x - hx < s.x1 && z + hz > s.z0 && z - hz < s.z1);
  };
  for (const room of L.rooms) {
    // per-room seed: editing one area never reshuffles fixtures elsewhere
    r = mulberry32(77 + Math.round(room.x0 * 7 + room.z0 * 131 + room.x1 * 17 + room.z1 * 3));
    const handRoom = res.some((z) => room.x0 >= z.x0 - 0.01 && room.x1 <= z.x1 + 0.01 && room.z0 >= z.z0 - 0.01 && room.z1 <= z.z1 + 0.01);
    const w = room.x1 - room.x0, d = room.z1 - room.z0;
    // each room has its own character: most are ordinary, some under-lit, a few over-lit;
    // tubes in one room tend to come from the same (older or newer) batch
    const mood = r();
    // only the room the opening view stands in keeps a fixed, ordinary level
    const startRoom = room.x0 <= 0.15 && room.x1 >= 0.15 && room.z0 <= 0.9 && room.z1 >= 0.9;
    const roomGain = startRoom ? 1 : mood < 0.2 ? range(r, 0.6, 0.75) : mood > 0.9 ? range(r, 1.05, 1.15) : range(r, 0.88, 1.0);
    const skip = !startRoom && mood < 0.2 ? 0.18 : 0.07;
    const roomWarm = r();
    // irregular per-room pattern: orientation, spacing and phase all vary
    const alongX = r() < (w > d ? 0.35 : 0.65);
    const sL = [4, 4, 5, 6][Math.floor(r() * 4)];
    const sW = [4, 5, 5, 6][Math.floor(r() * 4)];
    const stepX = (alongX ? sL : sW) * TILE, stepZ = (alongX ? sW : sL) * TILE;
    const ox = Math.ceil((room.x0 + 0.9) / TILE) * TILE + Math.floor(r() * 3) * TILE;
    const oz = Math.ceil((room.z0 + 0.9) / TILE) * TILE + Math.floor(r() * 3) * TILE;
    for (let z = oz; z < room.z1 - 0.9; z += stepZ) {
      for (let x = ox; x < room.x1 - 0.9; x += stepX) {
        if (r() < skip) continue; // missing fixture
        let fx = x, fz = z;
        if (r() < 0.1) (r() < 0.5 ? (fx += TILE) : (fz += TILE)); // off-pattern
        const ax = r() < 0.06 ? !alongX : alongX; // the odd one rotated
        // snap: the long axis spans two tiles (centre on a grid line), the short axis is centred in a tile
        const cx = ax ? Math.round(fx / TILE) * TILE : (Math.floor(fx / TILE) + 0.5) * TILE;
        const cz = ax ? (Math.floor(fz / TILE) + 0.5) * TILE : Math.round(fz / TILE) * TILE;
        if (!handRoom && res.some((z2) => inside(z2, cx, cz, -0.4))) continue; // only skip well inside a hand-built zone
        if (blocked(cx, cz, ax)) continue;
        if (fixtures.some((f) => Math.abs(f.x - cx) < 1.3 && Math.abs(f.z - cz) < 1.3)) continue;
        const aged = r() < 0.12;
        fixtures.push({
          x: cx, z: cz, alongX: ax,
          intensity: roomGain * (aged ? range(r, 0.68, 0.82) : range(r, 0.9, 1.05)),
          off: false, flicker: -1,
          warmth: Math.min(1, Math.max(0, roomWarm * 0.6 + r() * 0.4 + (aged ? 0.25 : 0))),
        });
      }
    }
  }
  // unlit section; a few failing tubes near its edge
  for (const f of fixtures) if (inside(L.blackout, f.x, f.z)) f.off = true;
  let slot = 0;
  const edge = fixtures.filter((f) => !f.off && inside(L.blackout, f.x, f.z, 3.5));
  for (const f of edge.slice(0, 3)) f.flicker = slot++;
  // a handful elsewhere, never right at the opening view
  const others = fixtures.filter((f) => !f.off && f.flicker < 0 && !inside({ x0: -12, z0: -24, x1: 16, z1: 4 }, f.x, f.z));
  for (let i = 0; i < 4 && others.length; i++) {
    const f = others[Math.floor(hash2(i, 9, 1) * others.length)];
    if (f.flicker < 0) f.flicker = slot++;
  }
  // one gently unstable fixture deep in the opening view
  const deep = fixtures.find((f) => Math.abs(f.x - 3.3) < 1.5 && f.z < -18.5 && f.z > -23.5);
  if (deep && deep.flicker < 0) deep.flicker = slot++;
  return fixtures;
}

/**
 * Fixtures for regenerated rooms (same character rules as placeFixtures): per-room mood,
 * tube batch warmth, an irregular pattern, the odd rotated or missing tube.
 * Fixtures stay fully inside `bound` and keep clear of every blocker and placed fixture.
 */
export function placeRoomFixtures(rooms: Rect[], bound: Rect, blockers: Rect[], placed: Fixture[], r0: () => number, blackout: Rect, salt: number): Fixture[] {
  const out: Fixture[] = [];
  const blocked = (x: number, z: number, alongX: boolean) => {
    const hx = (alongX ? 0.6 : 0.3) + 0.12, hz = (alongX ? 0.3 : 0.6) + 0.12;
    return blockers.some((s) => x + hx > s.x0 && x - hx < s.x1 && z + hz > s.z0 && z - hz < s.z1);
  };
  for (const room of rooms) {
    const r = mulberry32((Math.round(room.x0 * 7 + room.z0 * 131 + room.x1 * 17 + room.z1 * 3 + salt) ^ Math.floor(r0() * 1e9)) >>> 0);
    const w = room.x1 - room.x0, d = room.z1 - room.z0;
    if (w < 1.3 || d < 1.3) continue;
    const mood = r();
    const roomGain = mood < 0.2 ? range(r, 0.6, 0.75) : mood > 0.9 ? range(r, 1.05, 1.15) : range(r, 0.88, 1.0);
    const skip = mood < 0.2 ? 0.18 : 0.07;
    const roomWarm = r();
    const alongX = r() < (w > d ? 0.35 : 0.65);
    const sL = [4, 4, 5, 6][Math.floor(r() * 4)];
    const sW = [4, 5, 5, 6][Math.floor(r() * 4)];
    const stepX = (alongX ? sL : sW) * TILE, stepZ = (alongX ? sW : sL) * TILE;
    // small rooms still get one fixture near their middle
    const small = w < 3.6 || d < 3.6;
    const ox = small ? room.x0 + w / 2 : Math.ceil((room.x0 + 0.9) / TILE) * TILE + Math.floor(r() * 3) * TILE;
    const oz = small ? room.z0 + d / 2 : Math.ceil((room.z0 + 0.9) / TILE) * TILE + Math.floor(r() * 3) * TILE;
    for (let z = oz; z < (small ? oz + 0.01 : room.z1 - 0.9); z += stepZ) {
      for (let x = ox; x < (small ? ox + 0.01 : room.x1 - 0.9); x += stepX) {
        if (r() < skip) continue;
        let fx = x, fz = z;
        if (!small && r() < 0.1) (r() < 0.5 ? (fx += TILE) : (fz += TILE));
        const ax = r() < 0.06 ? !alongX : alongX;
        const cx = ax ? Math.round(fx / TILE) * TILE : (Math.floor(fx / TILE) + 0.5) * TILE;
        const cz = ax ? (Math.floor(fz / TILE) + 0.5) * TILE : Math.round(fz / TILE) * TILE;
        const hx = ax ? 0.6 : 0.3, hz = ax ? 0.3 : 0.6;
        if (cx - hx < bound.x0 + 0.05 || cx + hx > bound.x1 - 0.05 || cz - hz < bound.z0 + 0.05 || cz + hz > bound.z1 - 0.05) continue;
        if (blocked(cx, cz, ax)) continue;
        if (out.some((f) => Math.abs(f.x - cx) < 1.3 && Math.abs(f.z - cz) < 1.3) || placed.some((f) => Math.abs(f.x - cx) < 1.3 && Math.abs(f.z - cz) < 1.3)) continue;
        const aged = r() < 0.12;
        out.push({
          x: cx, z: cz, alongX: ax,
          intensity: roomGain * (aged ? range(r, 0.68, 0.82) : range(r, 0.9, 1.05)),
          off: inside(blackout, cx, cz), flicker: -1,
          warmth: Math.min(1, Math.max(0, roomWarm * 0.6 + r() * 0.4 + (aged ? 0.25 : 0))),
        });
      }
    }
  }
  return out;
}

// --------------------------------------------------------------------------- bake
export interface Bake {
  texture: THREE.DataTexture; // R direct floor, G bounce, B wall distance (m), A tube warmth
  flickTexture: THREE.DataTexture; // R occluded contribution of the nearest flickering tube, G its slot + 1
  direct: (px: number, py: number, pz: number, nx: number, ny: number, nz: number) => number;
  /** Side results of the last direct() call: warmth-weighted light and flicker term. */
  last: { warm: number; flick: number; slot: number };
  mapRes: number;
}

export const MAP_RES = 0.25;
export const MAP_N = Math.round((2 * HALF) / MAP_RES);

export function bake(_L: Layout, solids: Rect[], fixtures: Fixture[]): Bake {
  const occ = new Uint8Array(OCC_N * OCC_N);
  const inflate = 0.03;
  for (const s of solids) rasterRect(occ, s.x0 - inflate, s.z0 - inflate, s.x1 + inflate, s.z1 + inflate);
  const occAt = (x: number, z: number) => {
    const i = Math.floor((x + HALF) / OCC_RES), j = Math.floor((z + HALF) / OCC_RES);
    if (i < 0 || j < 0 || i >= OCC_N || j >= OCC_N) return 1;
    return occ[j * OCC_N + i];
  };

  // per-fixture polar visibility, two origins along the tube axis for soft penumbrae
  const lit = fixtures.filter((f) => !f.off);
  const vis = new Float32Array(lit.length * 2 * NRAYS);
  const origins: [number, number][] = [];
  lit.forEach((f, fi) => {
    for (let o = 0; o < 2; o++) {
      const off = o === 0 ? -0.35 : 0.35;
      const ox = f.x + (f.alongX ? off : 0), oz = f.z + (f.alongX ? 0 : off);
      origins.push([ox, oz]);
      const base = (fi * 2 + o) * NRAYS;
      for (let k = 0; k < NRAYS; k++) {
        const a = (k / NRAYS) * Math.PI * 2;
        const dx = Math.cos(a), dz = Math.sin(a);
        let t = 0.05;
        while (t < RADIUS && !occAt(ox + dx * t, oz + dz * t)) t += 0.07;
        vis[base + k] = t;
      }
    }
  });
  const visible = (fi: number, o: number, x: number, z: number) => {
    const [ox, oz] = origins[fi * 2 + o];
    const dx = x - ox, dz = z - oz;
    const d = Math.hypot(dx, dz);
    let a = Math.atan2(dz, dx);
    if (a < 0) a += Math.PI * 2;
    const fk = (a / (Math.PI * 2)) * NRAYS;
    const k0 = Math.floor(fk) % NRAYS, k1 = (k0 + 1) % NRAYS;
    const base = (fi * 2 + o) * NRAYS;
    const hit = Math.min(vis[base + k0], vis[base + k1]);
    return d < hit + 0.1 ? 1 : 0;
  };

  // spatial hash of lit fixtures
  const CELL = 4;
  const GN = Math.ceil((2 * HALF) / CELL);
  const buckets: number[][] = Array.from({ length: GN * GN }, () => []);
  lit.forEach((f, i) => {
    const ci = Math.min(GN - 1, Math.floor((f.x + HALF) / CELL)), cj = Math.min(GN - 1, Math.floor((f.z + HALF) / CELL));
    buckets[cj * GN + ci].push(i);
  });
  const near = (x: number, z: number, out: number[]) => {
    out.length = 0;
    const span = Math.ceil(RADIUS / CELL);
    const ci = Math.floor((x + HALF) / CELL), cj = Math.floor((z + HALF) / CELL);
    for (let j = Math.max(0, cj - span); j <= Math.min(GN - 1, cj + span); j++)
      for (let i = Math.max(0, ci - span); i <= Math.min(GN - 1, ci + span); i++) for (const f of buckets[j * GN + i]) out.push(f);
  };

  const soft = 0.15;
  const tmp: number[] = [];
  const last = { warm: 0, flick: 0, slot: -1 };
  const direct = (px: number, py: number, pz: number, nx: number, ny: number, nz: number) => {
    near(px, pz, tmp);
    let e = 0, ew = 0, fl = 0, fs = -1;
    for (const fi of tmp) {
      const f = lit[fi];
      const dx = f.x - px, dz = f.z - pz, dy = CEIL - 0.01 - py;
      const r2 = dx * dx + dz * dz + dy * dy + soft;
      if (r2 > RADIUS * RADIUS) continue;
      const rr = Math.sqrt(r2);
      const cosR = (nx * dx + ny * dy + nz * dz) / rr;
      if (cosR <= 0) continue;
      // troffer lens spreads a little wider than a bare Lambertian panel
      const cosE = Math.pow(Math.max(0, dy / rr), 0.62);
      const v = 0.5 * (visible(fi, 0, px, pz) + visible(fi, 1, px, pz));
      if (v === 0) continue;
      const c = f.intensity * cosE * cosR / r2 * v;
      e += c;
      ew += c * f.warmth;
      if (f.flicker >= 0 && c > fl) { fl = c; fs = f.flicker; }
    }
    last.warm = e > 1e-6 ? ew / e : 0.5;
    last.flick = fl;
    last.slot = fs;
    return e;
  };

  // floor direct map
  const N = MAP_N;
  const R = new Float32Array(N * N), W = new Float32Array(N * N), FL = new Float32Array(N * N), FS = new Float32Array(N * N);
  for (let j = 0; j < N; j++) {
    const z = -HALF + (j + 0.5) * MAP_RES;
    for (let i = 0; i < N; i++) {
      const x = -HALF + (i + 0.5) * MAP_RES;
      R[j * N + i] = direct(x, 0, z, 0, 1, 0);
      W[j * N + i] = last.warm;
      FL[j * N + i] = last.flick;
      FS[j * N + i] = last.slot + 1;
    }
  }
  // fill texels whose centre sits inside a wall from free neighbours (reduces dark seams)
  const solidTex = new Uint8Array(N * N);
  for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) solidTex[j * N + i] = occAt(-HALF + (i + 0.5) * MAP_RES, -HALF + (j + 0.5) * MAP_RES);
  dilate(R, solidTex, N);

  // bounce: occlusion-aware diffusion on a coarser grid
  const BN = N / 2;
  const src = new Float32Array(BN * BN), blk = new Uint8Array(BN * BN);
  for (let j = 0; j < BN; j++)
    for (let i = 0; i < BN; i++) {
      const a = (2 * j) * N + 2 * i;
      src[j * BN + i] = 0.25 * (R[a] + R[a + 1] + R[a + N] + R[a + N + 1]);
      blk[j * BN + i] = solidTex[a] & solidTex[a + 1] & solidTex[a + N] & solidTex[a + N + 1] ? 1 : solidTex[a] | solidTex[a + N + 1];
    }
  const k = 0.975;
  let B = new Float32Array(src.length), B2 = new Float32Array(src.length);
  for (let it = 0; it < 160; it++) {
    for (let j = 0; j < BN; j++)
      for (let i = 0; i < BN; i++) {
        const id = j * BN + i;
        if (blk[id]) { B2[id] = 0; continue; }
        let s = 0, c = 0;
        if (i > 0 && !blk[id - 1]) { s += B[id - 1]; c++; }
        if (i < BN - 1 && !blk[id + 1]) { s += B[id + 1]; c++; }
        if (j > 0 && !blk[id - BN]) { s += B[id - BN]; c++; }
        if (j < BN - 1 && !blk[id + BN]) { s += B[id + BN]; c++; }
        B2[id] = src[id] * (1 - k) + (c ? (k * s) / c : 0);
      }
    [B, B2] = [B2, B];
  }
  dilate(B, blk, BN);

  // wall distance (exact, to the nearest solid face)
  const D = new Float32Array(N * N);
  const DC = 2;
  const DN = Math.ceil((2 * HALF) / DC);
  const sb: number[][] = Array.from({ length: DN * DN }, () => []);
  solids.forEach((s, si) => {
    for (let j = Math.max(0, Math.floor((s.z0 - 1 + HALF) / DC)); j <= Math.min(DN - 1, Math.floor((s.z1 + 1 + HALF) / DC)); j++)
      for (let i = Math.max(0, Math.floor((s.x0 - 1 + HALF) / DC)); i <= Math.min(DN - 1, Math.floor((s.x1 + 1 + HALF) / DC)); i++) sb[j * DN + i].push(si);
  });
  for (let j = 0; j < N; j++) {
    const z = -HALF + (j + 0.5) * MAP_RES;
    for (let i = 0; i < N; i++) {
      const x = -HALF + (i + 0.5) * MAP_RES;
      let best = 1;
      const cell = sb[Math.min(DN - 1, Math.floor((z + HALF) / DC)) * DN + Math.min(DN - 1, Math.floor((x + HALF) / DC))];
      for (const si of cell) {
        const s = solids[si];
        const dx = Math.max(s.x0 - x, 0, x - s.x1), dz = Math.max(s.z0 - z, 0, z - s.z1);
        best = Math.min(best, Math.hypot(dx, dz));
      }
      D[j * N + i] = best;
    }
  }

  const data = new Uint16Array(N * N * 4);
  const toH = THREE.DataUtils.toHalfFloat;
  for (let j = 0; j < N; j++)
    for (let i = 0; i < N; i++) {
      const id = j * N + i;
      const b = sampleBilinear(B, BN, (i + 0.5) / 2 - 0.5, (j + 0.5) / 2 - 0.5);
      data[id * 4] = toH(R[id]);
      data[id * 4 + 1] = toH(b);
      data[id * 4 + 2] = toH(D[id]);
      data[id * 4 + 3] = toH(W[id]);
    }
  const fdata = new Uint16Array(N * N * 4);
  for (let id = 0; id < N * N; id++) {
    fdata[id * 4] = toH(FL[id]);
    fdata[id * 4 + 1] = toH(FS[id]);
  }
  const flickTexture = new THREE.DataTexture(fdata, N, N, THREE.RGBAFormat, THREE.HalfFloatType);
  flickTexture.magFilter = flickTexture.minFilter = THREE.NearestFilter;
  flickTexture.needsUpdate = true;
  const texture = new THREE.DataTexture(data, N, N, THREE.RGBAFormat, THREE.HalfFloatType);
  texture.magFilter = THREE.LinearFilter;
  texture.minFilter = THREE.LinearFilter;
  texture.wrapS = texture.wrapT = THREE.ClampToEdgeWrapping;
  texture.needsUpdate = true;
  return { texture, flickTexture, direct, last, mapRes: MAP_RES };
}

function dilate(a: Float32Array, solid: Uint8Array, n: number) {
  for (let pass = 0; pass < 2; pass++) {
    for (let j = 0; j < n; j++)
      for (let i = 0; i < n; i++) {
        const id = j * n + i;
        if (!solid[id]) continue;
        let s = 0, c = 0;
        for (const [di, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
          const ii = i + di, jj = j + dj;
          if (ii < 0 || jj < 0 || ii >= n || jj >= n) continue;
          if (solid[jj * n + ii]) continue;
          s += a[jj * n + ii];
          c++;
        }
        if (c) { a[id] = s / c; }
      }
  }
}

function sampleBilinear(a: Float32Array, n: number, x: number, y: number) {
  const xi = Math.max(0, Math.min(n - 2, Math.floor(x))), yi = Math.max(0, Math.min(n - 2, Math.floor(y)));
  const fx = Math.max(0, Math.min(1, x - xi)), fy = Math.max(0, Math.min(1, y - yi));
  const p = a[yi * n + xi], q = a[yi * n + xi + 1], s = a[(yi + 1) * n + xi], t = a[(yi + 1) * n + xi + 1];
  return (p * (1 - fx) + q * fx) * (1 - fy) + (s * (1 - fx) + t * fx) * fy;
}
