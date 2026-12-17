// Renderer side of the region system: one mesh group per region (plus the outer shell), built
// from the logical state, swapped atomically when a transaction commits. Relit neighbours get
// new meshes too, carrying both the old and the new light so the change cross-fades.
import * as THREE from 'three';
import type { Fixture } from './lighting';
import { LightField, LightPatch, LightView } from './lightfield';
import { Moving, SolidIndex, buildCeiling, buildFloor, buildHousings, buildPits, buildTroffers, buildWallsSteps, drain, maskData } from './geometry';
import { SharedUniforms, Textures, wallMaterial } from './materials';
import { Adapter, Job, movedWall } from './world/director';
import { blockRects, grow, rectsOverlap } from './world/geom';
import { innerRect } from './world/passage';
import { HALF, Rect } from './layout';
import { allFixtures, contentBounds, World } from './world/world';
import type { PassageKit } from './passages';
import type { Motion, RegionContent } from './world/types';

interface Group {
  group: THREE.Group;
  move: { value: THREE.Vector4 };
  motion: Motion | null;
  /** this group's own cross-fade from its previous to its current light (vertex light, tubes) */
  mix: { value: number };
  fadeStart: number;
  fadeDur: number;
}

interface Prepared {
  patch: LightPatch | null;
  groups: Map<number, Group>;
  mask: Uint8Array | null;
  floor: THREE.BufferGeometry | null;
  ceiling: THREE.BufferGeometry | null;
  cutKey: string;
}

export interface SharedMaterials {
  troffer: THREE.Material;
  housing: THREE.Material;
  pit: THREE.Material;
  ceilingMask: THREE.DataTexture;
  floor: THREE.Mesh;
  ceiling: THREE.Mesh;
}

const SHELL = -1;
const baseColor = new THREE.Color('#b9a57c');

export class RegionRenderer {
  groups = new Map<number, Group>();
  /** renderer clock (s): drives every light cross-fade */
  time = 0;
  root = new THREE.Group();
  stats = { prepares: 0, lastPrepareMs: 0, rebuilt: 0 };

  constructor(private world: World, private field: LightField, private U: SharedUniforms, private tex: Textures, private m: SharedMaterials, private kit: PassageKit | null = null) {}

  /** the service passages the shared floor and ceiling are currently cut open for */
  private cutKey = '';
  private cuts(replace?: Map<number, RegionContent>): { rects: Rect[]; key: string } {
    const rects = this.world.regions.flatMap((r) => this.contentOf(r.index, replace).passages.map(innerRect));
    return { rects, key: rects.map((r) => `${r.x0},${r.z0},${r.x1},${r.z1}`).join(';') };
  }

  private contentOf(idx: number, replace?: Map<number, RegionContent>): RegionContent {
    if (idx === SHELL) return { walls: this.world.shell, archWalls: [], pillars: [], holes: [], passages: [], fixtures: [], rooms: [] };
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

  /** A region's meshes, built in slices of a few milliseconds (see buildWallsSteps). */
  private *buildGroup(idx: number, content: RegionContent, lv: LightView, lv0: LightView | null, si: SolidIndex, motion: Motion | null, moving: Moving | null, before: Fixture[] | null): Generator<void, Group> {
    const move = { value: new THREE.Vector4() };
    const mix = { value: lv0 ? 0 : 1 };
    const group = new THREE.Group();
    const { walls, baseboards } = yield* buildWallsSteps(content, lv, lv0, si, moving);
    const own = (m: THREE.ShaderMaterial) => { m.uniforms.uLightMix = mix; return m; };
    const wm = new THREE.Mesh(walls, own(wallMaterial(this.U, this.tex, null, move)));
    const bm = new THREE.Mesh(baseboards, own(wallMaterial(this.U, this.tex, baseColor, move)));
    group.add(wm, bm);
    if (content.fixtures.length) {
      group.add(buildHousings(content.fixtures, this.m.housing));
      const t = this.m.troffer as THREE.ShaderMaterial;
      const tm = new THREE.ShaderMaterial({ uniforms: { ...t.uniforms, uLightMix: mix }, vertexShader: t.vertexShader, fragmentShader: t.fragmentShader });
      tm.userData.own = true;
      group.add(buildTroffers(content.fixtures, tm, before));
    }
    if (content.holes.length) {
      const pm = new THREE.Mesh(buildPits(content), this.m.pit);
      group.add(pm);
    }
    if (this.kit) for (const p of content.passages) group.add(yield* this.kit.buildSteps(p, lv, lv0, mix));
    group.userData.region = idx;
    return { group, move, motion, mix, fadeStart: 0, fadeDur: 0 };
  }

  /** Initial build of every region (and the shell) from the current state. */
  buildAll() {
    const si = new SolidIndex(this.world.solids().flatMap(blockRects));
    for (const idx of [SHELL, ...this.world.regions.map((r) => r.index)]) {
      const c = this.contentOf(idx);
      const g = drain(this.buildGroup(idx, c, this.field.view, null, si, null, null, null));
      this.groups.set(idx, g);
      this.root.add(g.group);
    }
    // the shared floor and ceiling, open over holes and passages
    const c = this.cuts();
    this.cutKey = c.key;
    this.m.floor.geometry.dispose();
    this.m.floor.geometry = buildFloor({ holes: this.world.regions.flatMap((r) => r.content.holes) }, c.rects);
    this.m.ceiling.geometry.dispose();
    this.m.ceiling.geometry = buildCeiling(c.rects);
  }

  // ------------------------------------------------------------------ transaction adapter
  adapter(): Adapter {
    return {
      prepare: (job) => this.prepare(job),
      commit: (job, p) => this.commit(job, p as Prepared),
      // fades run per texel and per group, on their own clocks: nothing has to wait for one
      busy: () => false,
    };
  }

  private *prepare(job: Job): Generator<void, Prepared> {
    const t0 = performance.now();
    // where seams lead is not geometry: nothing to build
    if (job.kind === 'topology') return { patch: null, groups: new Map(), mask: null, floor: null, ceiling: null, cutKey: this.cutKey };
    const replace = new Map<number, RegionContent>();
    for (const [i, p] of job.props) replace.set(i, p.content);
    const solids = this.world.solids(replace).flatMap(blockRects);
    const si = new SolidIndex(solids);
    // the light already shows creeping walls where they will stop (see motion-start below)
    const lightReplace = new Map(replace);
    for (const r of this.world.regions) {
      const m = r.index === job.regions[0] && job.kind === 'motion-start' ? job.motion! : r.motion;
      if (!m || (job.kind === 'motion-end' && job.regions.includes(r.index))) continue;
      const c = lightReplace.get(r.index) ?? r.content;
      const walls = c.walls.slice();
      walls[m.wall] = movedWall(walls[m.wall], m);
      lightReplace.set(r.index, { ...c, walls });
    }
    const lightSolids = this.world.solids(lightReplace).flatMap(blockRects);
    let patch: LightPatch | null = null;
    let lv = this.field.view;
    // what is on screen now: the starting point of every cross-fade this job begins
    const shown = this.field.displayed(this.time);
    if (job.kind === 'motion-start') {
      // a creeping wall's light (its shadow on the floor, the light it blocks) is solved once for
      // where it will stop, then fades in over the whole motion, eased exactly like the motion
      const r = this.world.regions[job.regions[0]];
      const m = job.motion!;
      const w0 = r.content.walls[m.wall], w1 = movedWall(w0, m);
      const swept = grow({ x0: Math.min(w0.x0, w1.x0), z0: Math.min(w0.z0, w1.z0), x1: Math.max(w0.x1, w1.x1), z1: Math.max(w0.z1, w1.z1) }, 0.3);
      const fixtures: Fixture[] = [];
      for (const g of this.world.regions) fixtures.push(...allFixtures(g.content));
      patch = yield* this.field.patch(lightSolids, fixtures, [swept], true);
      lv = patch.view;
    } else if (job.kind !== 'motion-end') {
      const dirty = job.regions.map((i) => {
        const r = this.world.regions[i];
        const b = contentBounds(replace.get(i) ?? r.content, r.rect);
        return grow({ x0: Math.min(b.x0, r.bounds.x0), z0: Math.min(b.z0, r.bounds.z0), x1: Math.max(b.x1, r.bounds.x1), z1: Math.max(b.z1, r.bounds.z1) }, 0.2);
      });
      const fixtures: Fixture[] = [];
      for (const r of this.world.regions) fixtures.push(...allFixtures(replace.get(r.index) ?? r.content));
      patch = yield* this.field.patch(lightSolids, fixtures, dirty, job.kind !== 'light');
      lv = patch.view;
    }
    // regions to rebuild: the changed ones, and every one whose light changed
    const rebuild = new Set<number>(job.regions);
    if (patch) for (const idx of [SHELL, ...this.world.regions.map((r) => r.index)]) {
      // the outer shell (its faces within 0.2 m of the edge of the map) only where the changed
      // light reaches it: everywhere else its light, corners and joints are exactly as they were
      if (idx === SHELL) { if (patch.areas.some((a) => a.x0 < -HALF + 0.3 || a.x1 > HALF - 0.3 || a.z0 < -HALF + 0.3 || a.z1 > HALF - 0.3)) rebuild.add(idx); continue; }
      const b = this.world.regions[idx].bounds;
      if (patch.areas.some((a) => rectsOverlap(b, a))) rebuild.add(idx);
    }
    const groups = new Map<number, Group>();
    for (const idx of rebuild) {
      const inJob = job.regions.includes(idx);
      const content = this.contentOf(idx, replace);
      const reg = idx === SHELL ? null : this.world.regions[idx];
      // instant changes happen out of sight: no fade for the changed regions themselves
      let lv0: LightView | null = inJob && !job.gradual ? null : shown;
      if (job.kind === 'motion-end') lv0 = null; // the light got there while the wall moved
      let motion = reg?.motion ?? null;
      let moving = this.moving(content, motion);
      if (job.kind === 'motion-start' && inJob) {
        motion = job.motion!;
        moving = this.moving(content, motion);
        // the moving wall's vertices fade from the light where it starts to the light where it stops
        const m = motion;
        const w = content.walls[m.wall];
        const L0 = w.x1 - w.x0 + (w.z1 - w.z0), horiz = w.z0 === w.z1;
        if (moving) moving.map1 = m.kind === 'slide'
          ? (p) => [p[0] + m.dx, p[1], p[2] + m.dz]
          : (p) => {
            const s = horiz ? p[0] : p[2];
            const s1 = m.anchor + (s - m.anchor) * ((L0 + m.ext) / Math.max(0.01, L0));
            return horiz ? [s1, p[1], p[2]] : [p[0], p[1], s1];
          };
      }
      if (job.kind === 'motion-end' && inJob) {
        // the wall now stands where it crept to; its previous light is what it showed while moving
        // the wall now stands where it crept to, already lit for that place
        motion = null;
        moving = null;
      }
      const before = lv0 ? (reg?.content.fixtures ?? null) : null;
      groups.set(idx, yield* this.buildGroup(idx, content, lv, lv0, si, motion, moving, before));
      yield;
    }
    let mask: Uint8Array | null = null, floor: THREE.BufferGeometry | null = null, ceiling: THREE.BufferGeometry | null = null;
    let cutKey = this.cutKey;
    if (job.kind === 'rebuild' || job.kind === 'light') {
      const fx: Fixture[] = [];
      for (const r of this.world.regions) fx.push(...this.contentOf(r.index, replace).fixtures);
      mask = maskData(fx);
      const holesChanged = job.regions.some((i) => (replace.get(i)?.holes.length ?? 0) + this.world.regions[i].content.holes.length > 0);
      const c = this.cuts(replace);
      cutKey = c.key;
      if (holesChanged || c.key !== this.cutKey) floor = buildFloor({ holes: this.world.regions.flatMap((r) => this.contentOf(r.index, replace).holes) }, c.rects);
      if (c.key !== this.cutKey) ceiling = buildCeiling(c.rects);
    }
    this.stats.prepares++;
    this.stats.lastPrepareMs = performance.now() - t0;
    this.stats.rebuilt = groups.size;
    return { patch, groups, mask, floor, ceiling, cutKey };
  }

  private commit(job: Job, p: Prepared) {
    const dur = job.kind === 'motion-start' ? job.motion!.duration : job.fade;
    if (p.patch) this.field.apply(p.patch, dur, this.time);
    for (const [idx, g] of p.groups) {
      if (g.mix.value < 1) { g.fadeStart = this.time; g.fadeDur = Math.max(0.1, dur); }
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
    if (p.ceiling) { this.m.ceiling.geometry.dispose(); this.m.ceiling.geometry = p.ceiling; }
    this.cutKey = p.cutKey;
  }

  /** Per frame: light cross-fades and creeping-wall offsets. */
  update(dt: number) {
    this.time += dt;
    this.U.uTime.value = this.time;
    this.U.uFadeOn.value = this.time < this.field.fadeEnd ? 1 : 0;
    for (const g of this.groups.values()) {
      if (g.mix.value >= 1) continue;
      const u = Math.min(1, Math.max(0, (this.time - g.fadeStart) / g.fadeDur));
      g.mix.value = u * u * (3 - 2 * u);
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

  fading() { return this.time < this.field.fadeEnd || [...this.groups.values()].some((g) => g.mix.value < 1); }

  private orderList: { d: number; g: THREE.Group }[] = [];
  /**
   * Opaque draw order: region groups nearest the camera first; the shared floor and ceiling stay
   * at group order 0 and so come after all of them. The costly floor and ceiling shaders then
   * run only where no wall already covers the pixel (the image is the same, only less is shaded).
   */
  order(x: number, z: number) {
    const list = this.orderList;
    list.length = 0;
    for (const [idx, g] of this.groups) {
      if (!g.group.visible) continue;
      let d: number;
      if (idx === SHELL) d = Math.max(0, HALF - Math.max(Math.abs(x), Math.abs(z)));
      else {
        const r = this.world.regions[idx].rect;
        d = Math.hypot(Math.max(r.x0 - x, 0, x - r.x1), Math.max(r.z0 - z, 0, z - r.z1));
      }
      list.push({ d, g: g.group });
    }
    list.sort((a, b) => a.d - b.d);
    for (let k = 0; k < list.length; k++) {
      const g = list[k].g, o = k - 1000;
      if (g.renderOrder === o) continue;
      g.renderOrder = o;
      // a nested group (a passage) would otherwise restart the order for its own meshes
      for (const c of g.children) if ((c as THREE.Group).isGroup) c.renderOrder = o;
    }
  }
}

function dispose(g: THREE.Object3D) {
  g.traverse((o) => {
    const m = o as THREE.Mesh;
    if (m.geometry) m.geometry.dispose();
    // wall/baseboard materials are per region; the shared ones are not disposed
    const mat = m.material as THREE.ShaderMaterial | undefined;
    if (mat && (mat.uniforms?.uMove || mat.userData.own) && !mat.userData.shared) mat.dispose();
  });
}
