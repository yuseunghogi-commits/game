// Moving through the world: one step, as the running page does it (collision, then seams).
import { carry, seamCrossing } from './passage';
import type { Collider } from './collide';
import type { World } from './world';

export interface Pose { x: number; z: number; yaw: number }
export interface Crossing { from: string; to: string; pose: Pose }

/**
 * Did the step from (ax, az) to `b` cross a passage's seam that leads elsewhere? Returns where it
 * continues (same local position and heading in the destination passage), or null.
 */
export function crossSeam(world: World, ax: number, az: number, b: Pose): Crossing | null {
  for (const [id, { p }] of world.passages()) {
    const dir = seamCrossing(p, ax, az, b.x, b.z);
    if (!dir) continue;
    const to = world.topo.through(id, dir);
    if (to === id) return null; // an ordinary corridor: carry straight on
    const q = world.passage(to)!.p;
    return { from: id, to, pose: carry(p, q, b.x, b.z, b.yaw) };
  }
  return null;
}

/** A full step: slide along walls (unless `free`), then continue through a seam if one was crossed. */
export function step(world: World, collider: Collider | null, from: Pose, dx: number, dz: number): { pose: Pose; crossing: Crossing | null } {
  const [x, z] = collider ? collider.move(from.x, from.z, dx, dz) : [from.x + dx, from.z + dz];
  const b = { x, z, yaw: from.yaw };
  const c = crossSeam(world, from.x, from.z, b);
  return { pose: c ? c.pose : b, crossing: c };
}
