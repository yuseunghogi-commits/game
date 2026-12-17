// Walking into walls. Without it the camera could step through a passage wall and around the
// topology, so the spectator now slides along solids (?noclip turns this off). A circle against the
// axis-aligned footprints of every solid; a creeping wall is where it is at this moment.
import type { Rect } from '../layout';
import { blockRects, wallSolid } from './geom';
import { movedWall } from './director';
import type { World } from './world';

export const RADIUS = 0.25;

export class Collider {
  private rects: Rect[] = [];
  private epoch = -1;
  private cell = 2;
  private grid = new Map<number, number[]>();
  constructor(private world: World) {}

  private key(i: number, j: number) { return j * 4096 + i; }
  private rebuild() {
    this.epoch = this.world.epoch;
    this.rects = [];
    const moving = new Set<string>();
    for (const g of this.world.regions) if (g.motion) { const w = g.content.walls[g.motion.wall]; if (w) moving.add(`${g.index}:${w.x0},${w.z0},${w.x1},${w.z1}`); }
    for (const s of this.world.solids()) {
      if (s.kind === 'wall' && moving.has(`${s.owner}:${s.x0},${s.z0},${s.x1},${s.z1}`)) continue;
      this.rects.push(...blockRects(s));
    }
    this.grid.clear();
    this.rects.forEach((r, k) => {
      for (let j = Math.floor(r.z0 / this.cell) - 1; j <= Math.floor(r.z1 / this.cell) + 1; j++)
        for (let i = Math.floor(r.x0 / this.cell) - 1; i <= Math.floor(r.x1 / this.cell) + 1; i++) {
          const kk = this.key(i + 2048, j + 2048);
          if (!this.grid.has(kk)) this.grid.set(kk, []);
          this.grid.get(kk)!.push(k);
        }
    });
  }

  /** Solids near (x, z), including creeping walls at their current position. */
  near(x: number, z: number): Rect[] {
    if (this.epoch !== this.world.epoch || this.world.regions.some((g) => g.motion && !this.hadMotion.has(g.index)) || this.hadMotion.size !== this.world.regions.filter((g) => g.motion).length) {
      this.hadMotion = new Set(this.world.regions.filter((g) => g.motion).map((g) => g.index));
      this.rebuild();
    }
    const out = (this.grid.get(this.key(Math.floor(x / this.cell) + 2048, Math.floor(z / this.cell) + 2048)) ?? []).map((k) => this.rects[k]);
    for (const g of this.world.regions) {
      const m = g.motion;
      if (!m) continue;
      const w = g.content.walls[m.wall];
      if (!w) continue;
      const end = movedWall(w, m);
      const t = m.progress;
      const cur = { x0: w.x0 + (end.x0 - w.x0) * t, z0: w.z0 + (end.z0 - w.z0) * t, x1: w.x1 + (end.x1 - w.x1) * t, z1: w.z1 + (end.z1 - w.z1) * t };
      out.push(...blockRects(wallSolid(cur, g.index)));
    }
    return out;
  }
  private hadMotion = new Set<number>();

  /** Move from (x, z) by (dx, dz), sliding along whatever is in the way. */
  move(x: number, z: number, dx: number, dz: number): [number, number] {
    // sub-steps keep fast frames from tunnelling through 15 cm walls
    const n = Math.max(1, Math.ceil(Math.hypot(dx, dz) / 0.08));
    for (let k = 0; k < n; k++) {
      x = this.axis(x, z, dx / n, 0)[0];
      z = this.axis(x, z, 0, dz / n)[1];
    }
    return [x, z];
  }

  /** One axis of one sub-step: taken if it leaves the circle clear (or no worse than before), else not. */
  private axis(x: number, z: number, dx: number, dz: number): [number, number] {
    const nx = x + dx, nz = z + dz;
    if (!this.blocked(nx, nz)) return [nx, nz];
    // already overlapping (a creeping wall arrived): allow only moves that increase clearance
    if (this.blocked(x, z) && this.clearance(nx, nz) > this.clearance(x, z)) return [nx, nz];
    return [x, z];
  }

  private clearance(x: number, z: number): number {
    let best = 9;
    for (const r of this.near(x, z)) best = Math.min(best, Math.hypot(x - Math.max(r.x0, Math.min(x, r.x1)), z - Math.max(r.z0, Math.min(z, r.z1))));
    return best;
  }

  /** Is a circle at (x, z) inside any solid? */
  blocked(x: number, z: number): boolean {
    for (const r of this.near(x, z)) {
      const qx = Math.max(r.x0, Math.min(x, r.x1)), qz = Math.max(r.z0, Math.min(z, r.z1));
      if ((qx - x) ** 2 + (qz - z) ** 2 < RADIUS * RADIUS - 1e-6) return true;
    }
    return false;
  }
}
