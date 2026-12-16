// Mesh construction: partitions, baseboards, arcade walls, pillars, carpet with floor holes,
// suspended ceiling and troffer lenses. Walls carry per-vertex baked direct light (aLight).
import * as THREE from 'three';
import { ArchWall, CEIL, HALF, Layout, WALL_T } from './layout';
import { Bake, Fixture } from './lighting';

type V3 = [number, number, number];
const BASE_H = 0.1; // baseboard height
const BASE_T = 0.012; // baseboard projection from the wall face

class Builder {
  pos: number[] = [];
  nor: number[] = [];
  light: number[] = [];
  idx: number[] = [];
  constructor(private bake: Bake) {}

  private lightAt(x: number, y: number, z: number, n: V3) {
    const py = Math.min(CEIL - 0.03, Math.max(0.02, y));
    return this.bake.direct(x + n[0] * 0.05, py, z + n[2] * 0.05, n[0], n[1], n[2]);
  }

  vert(p: V3, n: V3) {
    this.pos.push(p[0], p[1], p[2]);
    this.nor.push(n[0], n[1], n[2]);
    this.light.push(this.lightAt(p[0], p[1], p[2], n));
    return this.pos.length / 3 - 1;
  }

  /** Planar grid: origin o, edge vectors u (length uLen) and v (length vLen), outward normal n. */
  grid(o: V3, u: V3, v: V3, uLen: number, vLen: number, n: V3, nu: number, vs: number[]) {
    const base = this.pos.length / 3;
    for (let i = 0; i <= nu; i++) {
      const a = (i / nu) * uLen;
      for (const b0 of vs) {
        const b = b0 * vLen;
        this.vert([o[0] + u[0] * a + v[0] * b, o[1] + u[1] * a + v[1] * b, o[2] + u[2] * a + v[2] * b], n);
      }
    }
    const R = vs.length;
    for (let i = 0; i < nu; i++)
      for (let j = 0; j < R - 1; j++) {
        const a = base + i * R + j, b = a + R;
        // winding chosen so that n faces the camera
        const cross = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]];
        const same = cross[0] * n[0] + cross[1] * n[1] + cross[2] * n[2] > 0;
        if (same) this.idx.push(a, b, a + 1, b, b + 1, a + 1);
        else this.idx.push(a, a + 1, b, b, a + 1, b + 1);
      }
  }

  quad(p: V3[], n: V3[]) {
    const i0 = this.vert(p[0], n[0]), i1 = this.vert(p[1], n[1]), i2 = this.vert(p[2], n[2]), i3 = this.vert(p[3], n[3]);
    this.idx.push(i0, i1, i2, i0, i2, i3);
  }

  geometry() {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(this.pos, 3));
    g.setAttribute('normal', new THREE.Float32BufferAttribute(this.nor, 3));
    g.setAttribute('aLight', new THREE.Float32BufferAttribute(this.light, 1));
    g.setIndex(this.idx);
    g.computeBoundingSphere();
    return g;
  }
}

const WALL_ROWS = [0, 0.04, 0.15, 0.4, 0.62, 0.84, 0.95, 1];
const cols = (len: number) => Math.max(1, Math.ceil(len / 0.45));

/** Axis-aligned box sides (no top/bottom), with grid subdivision. */
function boxSides(b: Builder, x0: number, z0: number, x1: number, z1: number, y0: number, y1: number, rows: number[], caps = true) {
  const h = y1 - y0;
  const lx = x1 - x0, lz = z1 - z0;
  b.grid([x0, y0, z1], [1, 0, 0], [0, 1, 0], lx, h, [0, 0, 1], cols(lx), rows);
  b.grid([x0, y0, z0], [1, 0, 0], [0, 1, 0], lx, h, [0, 0, -1], cols(lx), rows);
  if (caps || lz > 0.3) {
    b.grid([x0, y0, z0], [0, 0, 1], [0, 1, 0], lz, h, [-1, 0, 0], cols(lz), rows);
    b.grid([x1, y0, z0], [0, 0, 1], [0, 1, 0], lz, h, [1, 0, 0], cols(lz), rows);
  }
}

export function buildWalls(L: Layout, bake: Bake) {
  const walls = new Builder(bake);
  const base = new Builder(bake);
  const h = WALL_T / 2;
  const addBase = (x0: number, z0: number, x1: number, z1: number) => {
    const t = BASE_T;
    boxSides(base, x0 - t, z0 - t, x1 + t, z1 + t, 0, BASE_H, [0, 1]);
    // top lip
    base.grid([x0 - t, BASE_H, z0 - t], [1, 0, 0], [0, 0, 1], x1 - x0 + 2 * t, z1 - z0 + 2 * t, [0, 1, 0], cols(x1 - x0), [0, 1]);
  };

  for (const w of L.walls) {
    const x0 = w.x0 - h, x1 = w.x1 + h, z0 = w.z0 - h, z1 = w.z1 + h;
    boxSides(walls, x0, z0, x1, z1, 0, CEIL, WALL_ROWS);
    addBase(x0, z0, x1, z1);
  }

  for (const p of L.pillars) {
    const s = p.s / 2;
    boxSides(walls, p.x - s, p.z - s, p.x + s, p.z + s, 0, CEIL, WALL_ROWS);
    addBase(p.x - s, p.z - s, p.x + s, p.z + s);
  }

  for (const aw of L.archWalls) buildArchWall(walls, aw, (s0, s1) => {
    const ht = aw.t / 2;
    if (aw.axis === 'x') addBase(s0, aw.at - ht, s1, aw.at + ht);
    else addBase(aw.at - ht, s0, aw.at + ht, s1);
  });

  return { walls: walls.geometry(), baseboards: base.geometry() };
}

/** Wall with round-headed openings. Built in (s along wall, y, t across wall) then mapped to world. */
function buildArchWall(b: Builder, aw: ArchWall, addBase: (s0: number, s1: number) => void) {
  const h = aw.t / 2;
  const map = (s: number, y: number, t: number): V3 => (aw.axis === 'x' ? [s, y, aw.at + t] : [aw.at + t, y, s]);
  const mapN = (ns: number, ny: number, nt: number): V3 => (aw.axis === 'x' ? [ns, ny, nt] : [nt, ny, ns]);
  const ROWS = 6;
  const column = (bottom: number) => Array.from({ length: ROWS }, (_, k) => bottom + ((CEIL - bottom) * k) / (ROWS - 1));
  const faceStrip = (ss: number[], bottoms: number[]) => {
    for (const side of [1, -1]) {
      const n = mapN(0, 0, side);
      for (let i = 0; i < ss.length - 1; i++) {
        const c0 = column(bottoms[i]), c1 = column(bottoms[i + 1]);
        for (let k = 0; k < ROWS - 1; k++) {
          const q: V3[] = [map(ss[i], c0[k], side * h), map(ss[i + 1], c1[k], side * h), map(ss[i + 1], c1[k + 1], side * h), map(ss[i], c0[k + 1], side * h)];
          // ensure outward winding
          const flip = (aw.axis === 'x' ? side > 0 : side < 0);
          if (flip) b.quad(q, [n, n, n, n]);
          else b.quad([q[0], q[3], q[2], q[1]], [n, n, n, n]);
        }
      }
    }
  };
  let cur = aw.a;
  for (const ar of aw.arches) {
    const r = ar.w / 2;
    const s0 = ar.c - r, s1 = ar.c + r;
    // solid stretch before the arch
    const nseg = cols(s0 - cur);
    const ss = Array.from({ length: nseg + 1 }, (_, i) => cur + ((s0 - cur) * i) / nseg);
    faceStrip(ss, ss.map(() => 0));
    addBase(cur, s0);
    // arch spandrel and soffit
    const N = 24;
    const as: number[] = [], tops: number[] = [];
    for (let i = 0; i <= N; i++) {
      const a = Math.PI - (Math.PI * i) / N;
      as.push(ar.c + Math.cos(a) * r);
      tops.push(ar.spring + Math.sin(a) * r);
    }
    faceStrip(as, tops);
    for (let i = 0; i < N; i++) {
      const n0 = mapN((ar.c - as[i]) / r, (ar.spring - tops[i]) / r, 0);
      const n1 = mapN((ar.c - as[i + 1]) / r, (ar.spring - tops[i + 1]) / r, 0);
      const q: V3[] = [map(as[i], tops[i], -h), map(as[i], tops[i], h), map(as[i + 1], tops[i + 1], h), map(as[i + 1], tops[i + 1], -h)];
      if (aw.axis === 'x') b.quad([q[0], q[3], q[2], q[1]], [n0, n1, n1, n0]);
      else b.quad(q, [n0, n0, n1, n1]);
    }
    // jambs below the springing line
    for (const [s, dir] of [[s0, 1], [s1, -1]] as const) {
      const n = mapN(dir, 0, 0);
      const q: V3[] = [map(s, 0, -h), map(s, 0, h), map(s, ar.spring, h), map(s, ar.spring, -h)];
      const flip = (aw.axis === 'x') === (dir > 0);
      if (flip) b.quad(q, [n, n, n, n]);
      else b.quad([q[0], q[3], q[2], q[1]], [n, n, n, n]);
    }
    cur = s1;
  }
  const nseg = cols(aw.b - cur);
  const ss = Array.from({ length: nseg + 1 }, (_, i) => cur + ((aw.b - cur) * i) / nseg);
  faceStrip(ss, ss.map(() => 0));
  addBase(cur, aw.b);
}

export function buildFloor(L: Layout) {
  const shape = new THREE.Shape();
  const E = HALF + 0.2;
  shape.moveTo(-E, E);
  shape.lineTo(E, E);
  shape.lineTo(E, -E);
  shape.lineTo(-E, -E);
  shape.closePath();
  for (const hole of L.holes) {
    const path = new THREE.Path();
    hole.pts.forEach(([x, z], i) => (i === 0 ? path.moveTo(x, -z) : path.lineTo(x, -z)));
    path.closePath();
    shape.holes.push(path);
  }
  const g = new THREE.ShapeGeometry(shape, 1);
  g.rotateX(-Math.PI / 2);
  return g;
}

export function buildPits(L: Layout) {
  const pos: number[] = [], nor: number[] = [];
  const DEPTH = 3.5;
  for (const hole of L.holes) {
    const n = hole.pts.length;
    for (let k = 0; k < n; k++) {
      const [ax, az] = hole.pts[k], [bx, bz] = hole.pts[(k + 1) % n];
      let nx = -(bz - az), nz = bx - ax;
      const len = Math.hypot(nx, nz);
      nx /= len; nz /= len;
      const mx = (ax + bx) / 2, mz = (az + bz) / 2;
      if ((hole.cx - mx) * nx + (hole.cz - mz) * nz < 0) { nx = -nx; nz = -nz; }
      const quad = [[ax, 0, az], [bx, 0, bz], [bx, -DEPTH, bz], [ax, 0, az], [bx, -DEPTH, bz], [ax, -DEPTH, az]];
      for (const p of quad) { pos.push(...p); nor.push(nx, 0, nz); }
    }
    // bottom
    for (let k = 0; k < n; k++) {
      const [ax, az] = hole.pts[k], [bx, bz] = hole.pts[(k + 1) % n];
      pos.push(hole.cx, -DEPTH, hole.cz, ax, -DEPTH, az, bx, -DEPTH, bz);
      nor.push(0, 1, 0, 0, 1, 0, 0, 1, 0);
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
  return g;
}

export function buildCeiling() {
  const g = new THREE.PlaneGeometry(2 * HALF + 0.4, 2 * HALF + 0.4, 1, 1);
  g.rotateX(Math.PI / 2);
  g.translate(0, CEIL, 0);
  return g;
}

export function buildTroffers(fixtures: Fixture[], material: THREE.Material) {
  const g = new THREE.PlaneGeometry(0.6, 1.2);
  g.rotateX(Math.PI / 2); // face down; local v along +Z
  const n = fixtures.length;
  const intensity = new Float32Array(n), slot = new Float32Array(n);
  const mesh = new THREE.InstancedMesh(g, material, n);
  const m = new THREE.Matrix4();
  const q = new THREE.Quaternion();
  const up = new THREE.Vector3(0, 1, 0);
  fixtures.forEach((f, i) => {
    q.setFromAxisAngle(up, f.alongX ? Math.PI / 2 : 0);
    m.compose(new THREE.Vector3(f.x, CEIL - 0.004, f.z), q, new THREE.Vector3(1, 1, 1));
    mesh.setMatrixAt(i, m);
    intensity[i] = f.off ? 0 : f.intensity;
    slot[i] = f.flicker;
  });
  g.setAttribute('aIntensity', new THREE.InstancedBufferAttribute(intensity, 1));
  g.setAttribute('aSlot', new THREE.InstancedBufferAttribute(slot, 1));
  mesh.frustumCulled = false;
  return mesh;
}
