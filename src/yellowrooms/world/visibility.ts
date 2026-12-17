// What the camera can see, solved in 2D on the coarse occupancy grid (every partition is
// full height, so this is exact up to the grid resolution). Rays cover the view frustum plus a
// safety margin; every region whose bounds a ray crosses, or whose wall a ray stops on, is visible.
import { ON, OCC, OccGrid, cellOf } from './geom';
import type { RegionState } from './types';
import { HALF } from '../layout';
import type { Rect } from '../layout';

export interface Camera2D { x: number; z: number; yaw: number; hfov: number }

/** Map from grid cell to the regions whose bounds cover it (rebuilt when bounds change). */
export class CellRegions {
  data: Int16Array;
  constructor(regions: RegionState[], private readonly margin = 0.8) {
    this.data = new Int16Array(ON * ON * 4).fill(-1);
    for (const r of regions) this.add(r, margin);
  }
  private range(b: Rect, margin: number) {
    return { i0: Math.max(0, cellOf(b.x0 - margin)), i1: Math.min(ON - 1, cellOf(b.x1 + margin)), j0: Math.max(0, cellOf(b.z0 - margin)), j1: Math.min(ON - 1, cellOf(b.z1 + margin)) };
  }
  /**
   * Bring the index up to date after the bounds of some regions changed (`areas`: their bounds
   * before and after). Only the cells under those areas are redone, from all regions in the same
   * order as the constructor, so the result is exactly what a new index would hold.
   */
  update(regions: RegionState[], areas: Rect[]) {
    const m = this.margin;
    for (const a of areas) {
      const w = this.range(a, m);
      for (let j = w.j0; j <= w.j1; j++) this.data.fill(-1, (j * ON + w.i0) * 4, (j * ON + w.i1 + 1) * 4);
      for (const r of regions) {
        const c = this.range(r.bounds, m);
        this.add(r, m, Math.max(c.i0, w.i0), Math.min(c.i1, w.i1), Math.max(c.j0, w.j0), Math.min(c.j1, w.j1));
      }
    }
  }
  private add(r: RegionState, margin: number, ...clip: number[]) {
    let { i0, i1, j0, j1 } = this.range(r.bounds, margin);
    if (clip.length) [i0, i1, j0, j1] = clip;
    for (let j = j0; j <= j1; j++)
      for (let i = i0; i <= i1; i++) {
        const base = (j * ON + i) * 4;
        for (let k = 0; k < 4; k++) {
          if (this.data[base + k] === r.index) break;
          if (this.data[base + k] < 0) { this.data[base + k] = r.index; break; }
        }
      }
  }
}

/** Ray cast across the frustum (+margin). Returns a flag per region. */
export function visibleRegions(occ: OccGrid, cells: CellRegions, cam: Camera2D, nRegions: number, marginDeg = 14, maxDist = 2 * HALF * 1.42): Uint8Array {
  const vis = new Uint8Array(nRegions);
  const mark = (ci: number, cj: number) => {
    if (ci < 0 || cj < 0 || ci >= ON || cj >= ON) return;
    const base = (cj * ON + ci) * 4;
    for (let k = 0; k < 4; k++) {
      const r = cells.data[base + k];
      if (r < 0) break;
      vis[r] = 1;
    }
  };
  const half = cam.hfov / 2 + (marginDeg * Math.PI) / 180;
  const step = (0.22 * Math.PI) / 180;
  const fx = -Math.sin(cam.yaw), fz = -Math.cos(cam.yaw); // camera forward (three.js: -Z at yaw 0)
  const base = Math.atan2(fz, fx);
  const ox = (cam.x + HALF) / OCC + 1, oz = (cam.z + HALF) / OCC + 1; // grid coordinates
  const sx = Math.floor(ox), sz = Math.floor(oz);
  for (let di = -1; di <= 1; di++) for (let dj = -1; dj <= 1; dj++) mark(sx + di, sz + dj);
  const maxT = maxDist / OCC;
  for (let a = -half; a <= half + 1e-9; a += step) {
    const dx = Math.cos(base + a), dz = Math.sin(base + a);
    // Amanatides–Woo traversal
    let ci = sx, cj = sz;
    const stepI = dx > 0 ? 1 : -1, stepJ = dz > 0 ? 1 : -1;
    const tdx = Math.abs(1 / (dx || 1e-12)), tdz = Math.abs(1 / (dz || 1e-12));
    let tmx = dx > 0 ? (ci + 1 - ox) * tdx : (ox - ci) * tdx;
    let tmz = dz > 0 ? (cj + 1 - oz) * tdz : (oz - cj) * tdz;
    let t = 0;
    while (t < maxT) {
      if (tmx < tmz) { ci += stepI; t = tmx; tmx += tdx; } else { cj += stepJ; t = tmz; tmz += tdz; }
      if (ci < 0 || cj < 0 || ci >= ON || cj >= ON) break;
      mark(ci, cj);
      if (occ.data[cj * ON + ci]) break; // the wall itself is seen; nothing behind it
    }
  }
  return vis;
}

export { cellOf };
