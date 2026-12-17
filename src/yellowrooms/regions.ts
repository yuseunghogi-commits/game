// Renderer side of the region system: one mesh group per region (plus the outer shell), built
// from the logical state, swapped atomically when a transaction commits. Relit neighbours get
// new meshes too, carrying both the old and the new light so the change cross-fades.
import * as THREE from 'three';
import type { Fixture } from './lighting';
import { LightField, LightPatch, LightView } from './lightfield';
import { Moving, SolidIndex, buildFloor, buildHousings, buildPits, buildTroffers, buildWalls, maskData } from './geometry';
import { SharedUniforms, Textures, wallMaterial } from './materials';
import { Adapter, Job, movedWall } from './world/director';
import { blockRects, grow, rectsOverlap } from './world/geom';
import { contentBounds, World } from './world/world';
import type { Motion, RegionContent } from './world/types';

interface Group {
  group: THREE.Group;
  move: { value: THREE.Vector4 };
  motion: Motion | null;
  /** built with old != new light (needs settling after the fade) */
  fading: boolean;
}

interface Prepared {
  patch: LightPatch | null;
  groups: Map<number, Group>;
  mask: Uint8Array | null;
  floor: THREE.BufferGeometry | null;
}

export interface SharedMaterials {
  troffer: THREE.Material;
  housing: THREE.Material;
  pit: THREE.Material;
  ceilingMask: THREE.DataTexture;
  floor: THREE.Mesh;
}

const SHELL = -1;
const baseColor = new THREE.Color('#b9a57c');

export class RegionRenderer {
  groups = new Map<number, Group>();
  private fadeT = 1;
  private fadeDur = 1;
  root = new THREE.Group();
  stats = { prepares: 0, lastPrepareMs: 0, rebuilt: 0 };

  constructor(private world: World, private field: LightField, private U: SharedUniforms, private tex: Textures, private m: SharedMaterials) {}

  private contentOf(idx: number, replace?: Map<number, RegionContent>): RegionContent {
    if (idx === SHELL) return { walls: this.world.shell, archWalls: [], pillars: [], holes: [], fixtures: [], rooms: [] };
    return replace?.get(idx) ?? this.world.regions[idx].content;
  }

  /** Vertex tag + start-position mapping for a creeping wall. */
  private moving(content: RegionContent, m: Motion | null, finalOnly = false): Moving | null {
    if (!m || finalOnly) return null;
    const w = content.walls[m.wall];
    if (!w) return null;
    const len = w.x1 - w.x0 + (w.z1 - w.z0);
    const horiz = w.z0 === w.z1;
    return {
      wall: m.wall,
      tag: m.kind === 'slide' ? () => [1, 0] : (p) => [1, Math.max(0, (horiz ? Math.abs(p[0] - m.anchor) : Math.abs(p[2] - m.anchor)) / Math.max(0.01, len))],
      map0: null,
    };
  }

  private buildGroup(idx: number, content: RegionContent, lv: LightView, lv0: LightView | null, si: SolidIndex, motion: Motion | null, moving: Moving | null, before: Fixture[] | null): Group {
    const move = { value: new THREE.Vector4() };
    const group = new THREE.Group();
    const { walls, baseboards } = buildWalls(content, lv, lv0, si, moving);
    const wm = new THREE.Mesh(walls, wallMaterial(this.U, this.tex, null, move));
    const bm = new THREE.Mesh(baseboards, wallMaterial(this.U, this.tex, baseColor, move));
    group.add(wm, bm);
    if (content.fixtures.length) {
      group.add(buildHousings(content.fixtures, this.m.housing));
      group.add(buildTroffers(content.fixtures, this.m.troffer, before));
    }
    if (content.holes.length) {
      const pm = new THREE.Mesh(buildPits(content), this.m.pit);
      group.add(pm);
    }
    group.userData.region = idx;
    return { group, move, motion, fading: !!lv0 };
  }

  /** Initial build of every region (and the shell) from the current state. */
  buildAll() {
    const si = new SolidIndex(this.world.solids().flatMap(blockRects));
    for (const idx of [SHELL, ...this.world.regions.map((r) => r.index)]) {
      const c = this.contentOf(idx);
      const g = this.buildGroup(idx, c, this.field.view, null, si, null, null, null);
      this.groups.set(idx, g);
      this.root.add(g.group);
    }
  }

  // ------------------------------------------------------------------ transaction adapter
  adapter(): Adapter {
    return {
      prepare: (job) => this.prepare(job),
      commit: (job, p) => this.commit(job, p as Prepared),
      busy: () => this.fadeT < 1,
    };
  }

  private *prepare(job: Job): Generator<void, Prepared> {
    const t0 = performance.now();
    const replace = new Map<number, RegionContent>();
    for (const [i, p] of job.props) replace.set(i, p.content);
    const solids = this.world.solids(replace).flatMap(blockRects);
    const si = new SolidIndex(solids);
    let patch: LightPatch | null = null;
    let lv = this.field.view;
    if (job.kind !== 'motion-start') {
      const dirty = job.regions.map((i) => {
        const r = this.world.regions[i];
        const b = contentBounds(replace.get(i) ?? r.content, r.rect);
        return grow({ x0: Math.min(b.x0, r.bounds.x0), z0: Math.min(b.z0, r.bounds.z0), x1: Math.max(b.x1, r.bounds.x1), z1: Math.max(b.z1, r.bounds.z1) }, 0.2);
      });
      const fixtures: Fixture[] = [];
      for (const r of this.world.regions) fixtures.push(...(replace.get(r.index) ?? r.content).fixtures);
      patch = yield* this.field.patch(solids, fixtures, dirty, job.kind !== 'light');
      lv = patch.view;
    }
    // regions to rebuild: the changed ones, and every one whose light changed
    const rebuild = new Set<number>(job.regions);
    if (patch) for (const idx of [SHELL, ...this.world.regions.map((r) => r.index)]) {
      const b = idx === SHELL ? null : this.world.regions[idx].bounds;
      if (!b || rectsOverlap(b, patch.area)) rebuild.add(idx);
    }
    const groups = new Map<number, Group>();
    for (const idx of rebuild) {
      const inJob = job.regions.includes(idx);
      const content = this.contentOf(idx, replace);
      const reg = idx === SHELL ? null : this.world.regions[idx];
      // instant changes happen out of sight: no fade for the changed regions themselves
      const lv0 = inJob && !job.gradual ? null : this.field.view;
      let motion = reg?.motion ?? null;
      let moving = this.moving(content, motion);
      if (job.kind === 'motion-start' && inJob) { motion = job.motion!; moving = this.moving(content, motion); }
      if (job.kind === 'motion-end' && inJob) {
        // the wall now stands where it crept to; its previous light is what it showed while moving
        const m = job.motion!;
        const start = reg!.content.walls[m.wall];
        const end = movedWall(start, m);
        motion = null;
        const horiz = start.z0 === start.z1;
        const L0 = start.x1 - start.x0 + (start.z1 - start.z0), L1 = end.x1 - end.x0 + (end.z1 - end.z0);
        moving = {
          wall: m.wall, tag: null,
          map0: m.kind === 'slide'
            ? (p) => [p[0] - m.dx, p[1], p[2] - m.dz]
            : (p) => {
              const s = horiz ? p[0] : p[2];
              const s0 = m.anchor + (s - m.anchor) * (L0 / Math.max(0.01, L1));
              return horiz ? [s0, p[1], p[2]] : [p[0], p[1], s0];
            },
        };
      }
      const before = lv0 ? (reg?.content.fixtures ?? null) : null;
      groups.set(idx, this.buildGroup(idx, content, lv, lv0, si, motion, moving, before));
      yield;
    }
    let mask: Uint8Array | null = null, floor: THREE.BufferGeometry | null = null;
    if (job.kind === 'rebuild' || job.kind === 'light') {
      const fx: Fixture[] = [];
      for (const r of this.world.regions) fx.push(...this.contentOf(r.index, replace).fixtures);
      mask = maskData(fx);
      const holesChanged = job.regions.some((i) => (replace.get(i)?.holes.length ?? 0) + this.world.regions[i].content.holes.length > 0);
      if (holesChanged) floor = buildFloor({ holes: this.world.regions.flatMap((r) => this.contentOf(r.index, replace).holes) });
    }
    this.stats.prepares++;
    this.stats.lastPrepareMs = performance.now() - t0;
    this.stats.rebuilt = groups.size;
    return { patch, groups, mask, floor };
  }

  private commit(job: Job, p: Prepared) {
    if (p.patch) {
      this.field.apply(p.patch, true);
      this.fadeDur = Math.max(0.1, job.fade);
      this.fadeT = 0;
      this.U.uLightMix.value = 0;
    }
    for (const [idx, g] of p.groups) {
      const old = this.groups.get(idx);
      if (old) {
        // carry the creeping offset over so the swap is seamless
        g.move.value.copy(old.move.value);
        this.root.remove(old.group);
        dispose(old.group);
      }
      this.root.add(g.group);
      this.groups.set(idx, g);
    }
    if (job.kind === 'motion-end') for (const i of job.regions) this.groups.get(i)!.move.value.set(0, 0, 0, 0);
    if (p.mask) { (this.m.ceilingMask.image.data as unknown as Uint8Array).set(p.mask); this.m.ceilingMask.needsUpdate = true; }
    if (p.floor) { this.m.floor.geometry.dispose(); this.m.floor.geometry = p.floor; }
  }

  /** Per frame: light cross-fade and creeping-wall offsets. */
  update(dt: number) {
    if (this.fadeT < 1) {
      this.fadeT = Math.min(1, this.fadeT + dt / this.fadeDur);
      const u = this.fadeT;
      this.U.uLightMix.value = u * u * (3 - 2 * u);
      if (this.fadeT >= 1) this.settle();
    }
    for (const r of this.world.regions) {
      const g = this.groups.get(r.index);
      if (!g) continue;
      const m = r.motion;
      if (!m) continue;
      if (m.kind === 'slide') g.move.value.set(m.dx * m.progress, m.dz * m.progress, 0, 0);
      else g.move.value.set(0, 0, m.dx * m.ext * m.progress, m.dz * m.ext * m.progress);
    }
  }

  /** End of a fade: previous light := current, everywhere. */
  private settle() {
    this.field.settle();
    for (const g of this.groups.values()) {
      if (!g.fading) continue;
      g.group.traverse((o) => {
        const geo = (o as THREE.Mesh).geometry as THREE.BufferGeometry | undefined;
        if (!geo) return;
        const a = geo.getAttribute('aLight'), a0 = geo.getAttribute('aLight0');
        if (a && a0) { (a0.array as Float32Array).set(a.array as Float32Array); a0.needsUpdate = true; }
        const i = geo.getAttribute('aIntensity'), i0 = geo.getAttribute('aIntensity0');
        if (i && i0) { (i0.array as Float32Array).set(i.array as Float32Array); i0.needsUpdate = true; }
      });
      g.fading = false;
    }
    this.U.uLightMix.value = 1;
  }

  fading() { return this.fadeT < 1; }
}

function dispose(g: THREE.Object3D) {
  g.traverse((o) => {
    const m = o as THREE.Mesh;
    if (m.geometry) m.geometry.dispose();
    // wall/baseboard materials are per region; the shared ones are not disposed
    if (m.material && (m.material as THREE.ShaderMaterial).uniforms?.uMove) (m.material as THREE.Material).dispose();
  });
}
