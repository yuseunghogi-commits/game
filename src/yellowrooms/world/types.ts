// Logical spatial state. Nothing in world/ touches three.js: the rendered geometry is derived
// from this state by the region renderer, so the state can be simulated and tested headless.
import type { ArchWall, Hole, Pillar, Rect, Wall } from '../layout';
import type { Fixture } from '../lighting';

export type RegionId = string;

/** Persistence of a region's current layout (decided by the phenomenon that produced it). */
export type Persistence =
  | 'ordinary' // may be reconstructed by ordinary reconstruction
  | 'overwritable' // kept until a later special phenomenon targets it
  | 'transient' // reconstructed once the player has left its zone
  | 'permanent'; // never changes again

/**
 * A folded service passage: mouth A -> lane A -> U-turn -> lane B -> U-turn -> lane C -> mouth C.
 * Every passage has the same interior, so the middle of lane B (the seam) can lead into another
 * passage's lane B without anything visible changing; where it leads is topology, not geometry.
 */
export interface Passage {
  id: string;
  /** world position of the local origin (lane B starts at u = 0) */
  x: number;
  z: number;
  /** quarter turns: local (u, v) -> world */
  rot: 0 | 1 | 2 | 3;
  /** where each mouth opens: at the end of its lane, or in the long side wall */
  mouthA: 'end' | 'side';
  mouthC: 'end' | 'side';
}

export interface RegionContent {
  walls: Wall[];
  /** service passages (their walls are part of the region's solids) */
  passages: Passage[];
  archWalls: ArchWall[];
  pillars: Pillar[];
  holes: Hole[];
  fixtures: Fixture[];
  /** Room rectangles used for fixture layout and for echo copies. */
  rooms: Rect[];
}

/** A wall that is creeping (gradual transformation). Rendered by offsetting its vertices. */
export interface Motion {
  id: string;
  wall: number; // index into content.walls
  kind: 'slide' | 'extend';
  /** slide: offset (dx, dz); extend: axis direction (from the fixed end) and length change. */
  dx: number;
  dz: number;
  ext: number;
  /** fixed end of an extending wall (world coordinates along the wall axis) */
  anchor: number;
  start: number;
  duration: number;
  progress: number; // eased 0..1
}

export interface Intent {
  phId: string; // phenomenon instance id
  def: string; // phenomenon definition id
  params: Record<string, number | string>;
  persistence: Persistence;
  at: number;
}

export interface RegionState {
  index: number;
  id: RegionId;
  i: number;
  j: number;
  rect: Rect;
  content: RegionContent;
  /** rect grown to cover everything the region owns (imported walls may overhang) */
  bounds: Rect;
  version: number;
  archetype: string;
  /** phenomenon definition ids that shaped the current layout (identity is kept when they combine) */
  tags: string[];
  persistence: Persistence;
  pending: Intent[];
  motion: Motion | null;
  /** tx id holding this region (generated/prepared transaction), or null */
  lock: string | null;
  // observation bookkeeping
  lastSeen: number;
  seenEver: boolean;
  visitedEver: boolean;
  occlusions: number;
  travelSinceSeen: number;
  changedAt: number;
  changeCount: number;
}

export interface WorldEvent {
  t: number;
  type: 'commit' | 'warning' | 'phenomenon' | 'motion-start' | 'motion-end' | 'zone-exit' | 'abort' | 'topology' | 'teleport';
  detail: Record<string, unknown>;
}
