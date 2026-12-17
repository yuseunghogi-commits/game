// Renderer side of the service passages (see world/passage.ts).
//
// Every passage is built in its own local frame and placed with a group transform. Its surfaces
// use the canonical variants of the shared materials: texture coordinates, the camera's view term
// and (around lane B and the two turns) the light all come from the local frame, so lane B of any
// passage renders exactly like lane B of any other. Toward the mouths the light blends into the
// world's, so a passage still sits in its surroundings: lit by the room it opens on, and lighting it.
import * as THREE from 'three';
import { CEIL, Rect, WALL_T } from './layout';
import { LightField, LightView } from './lightfield';
import { MASK_N, SolidIndex, buildHousings, buildTroffers, buildWallsSteps, drain, maskData } from './geometry';
import { SharedUniforms, Textures, canonical, carpetMaterial, ceilingMaterial, housingMaterial, trofferMaterial, wallMaterial } from './materials';
import { blockRects, wallSolid } from './world/geom';
import { LB, LOCAL_INNER, P, dirToWorld, localFixtures, localWalls, rotY, toWorld } from './world/passage';
import type { Passage } from './world/types';

/** Weight of the canonical light at a local point (1 where the seam can be seen from). Same as the shader's. */
export function canonW(u: number, v: number): number {
  const ss = (a: number, b: number, x: number) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
  if (Math.abs(v) < 0.5 * P) return 1;
  if (v > 0) return u < 0 ? 1 : 1 - ss(0, 2.6, u);
  return u > LB ? 1 : ss(LB - 2.6, LB, u);
}

/**
 * Light evaluated in a passage's local frame: canonical near the seam, the world's toward the mouths.
 * (A class, not a closure per passage, so the engine compiles `direct` once.)
 */
class BlendView implements LightView {
  readonly last = { warm: 0.5, flick: 0, slot: -1 };
  constructor(private readonly p: Passage, private readonly world: LightView, private readonly canon: LightView) {}
  direct(px: number, py: number, pz: number, nx: number, ny: number, nz: number): number {
    const { p, world, canon, last } = this;
    const k = canonW(px, pz);
    let e = 0, warm = 0, flick = 0, slot = -1;
    if (k > 0) { const c = canon.direct(px, py, pz, nx, ny, nz); e += k * c; warm += k * canon.last.warm; }
    if (k < 1) {
      const [x, z] = toWorld(p, px, pz);
      const [wx, wz] = dirToWorld(p, nx, nz);
      const a = world.direct(x, py, z, wx, ny, wz);
      e += (1 - k) * a; warm += (1 - k) * world.last.warm;
      flick = (1 - k) * world.last.flick; slot = world.last.slot;
    }
    last.warm = warm; last.flick = flick; last.slot = slot;
    return e;
  }
}
const blendView = (p: Passage, world: LightView, canon: LightView): LightView => new BlendView(p, world, canon);

export interface PassageMaterials {
  wall: THREE.ShaderMaterial;
  base: THREE.ShaderMaterial;
  carpet: THREE.ShaderMaterial;
  ceiling: THREE.ShaderMaterial;
  troffer: THREE.ShaderMaterial;
  housing: THREE.ShaderMaterial;
}

/**
 * Corner shading in a passage: where the seam can be seen from, it comes from the closed template
 * (the same for every passage); toward the mouths, from the passage's real walls.
 */
class HybridIndex extends SolidIndex {
  constructor(rects: Rect[], private closed: SolidIndex) { super(rects); }
  clearance(x: number, z: number, ox: number, oz: number, nx: number, nz: number) {
    return canonW(x, z) >= 1 ? this.closed.clearance(x, z, ox, oz, nx, nz) : super.clearance(x, z, ox, oz, nx, nz);
  }
}

export class PassageKit {
  private closed = new SolidIndex(localWalls('none', 'none').map((w) => wallSolid(w, 0)).flatMap(blockRects));
  /** light of a closed passage standing at the origin: the canonical light of every passage */
  readonly template: LightField;
  readonly mats: PassageMaterials;

  constructor(U: SharedUniforms, tex: Textures, baseColor: THREE.Color) {
    const solids = localWalls('none', 'none').map((w) => wallSolid(w, 0));
    this.template = new LightField(solids.flatMap(blockRects), localFixtures());
    U.uCanon.value = this.template.texture;
    const mask = new THREE.DataTexture(maskData(localFixtures().map((f) => ({ ...f, z: f.z + 0.3 }))), MASK_N, MASK_N, THREE.RedFormat, THREE.UnsignedByteType);
    mask.magFilter = mask.minFilter = THREE.NearestFilter;
    mask.needsUpdate = true;
    const keep = (m: THREE.ShaderMaterial) => { m.userData.shared = true; return m; };
    this.mats = {
      wall: keep(canonical(wallMaterial(U, tex))),
      base: keep(canonical(wallMaterial(U, tex, baseColor))),
      carpet: keep(canonical(carpetMaterial(U, tex))),
      ceiling: keep(canonical(ceilingMaterial(U, tex, mask))),
      troffer: keep(canonical(trofferMaterial(U, tex).material)),
      housing: keep(canonical(housingMaterial(U))),
    };
  }

  /**
   * Meshes for one passage, lit by `lv` (and `lv0` before the latest change, cross-faded by the
   * owning region group's `mix`).
   */
  build(p: Passage, lv: LightView, lv0: LightView | null, mix: { value: number } = { value: 1 }): THREE.Group {
    return drain(this.buildSteps(p, lv, lv0, mix));
  }

  /** The same, in slices (see buildWallsSteps). */
  *buildSteps(p: Passage, lv: LightView, lv0: LightView | null, mix: { value: number } = { value: 1 }): Generator<void, THREE.Group> {
    const g = new THREE.Group();
    g.position.set(p.x, 0, p.z);
    g.rotation.y = rotY(p);
    const walls = localWalls(p.mouthA, p.mouthC);
    const si = new HybridIndex(walls.map((w) => wallSolid(w, 0)).flatMap(blockRects), this.closed);
    const canon = this.template.view;
    const built = yield* buildWallsSteps({ walls, archWalls: [], pillars: [] }, blendView(p, lv, canon), lv0 ? blendView(p, lv0, canon) : null, si);
    const own = (m: THREE.ShaderMaterial) => new THREE.ShaderMaterial({ uniforms: { ...m.uniforms, uLightMix: mix }, vertexShader: m.vertexShader, fragmentShader: m.fragmentShader, defines: m.defines });
    g.add(new THREE.Mesh(built.walls, own(this.mats.wall)), new THREE.Mesh(built.baseboards, own(this.mats.base)));
    const R = LOCAL_INNER;
    const floor = new THREE.PlaneGeometry(R.x1 - R.x0, R.z1 - R.z0, 1, 1);
    floor.rotateX(-Math.PI / 2);
    floor.translate((R.x0 + R.x1) / 2, 0, (R.z0 + R.z1) / 2);
    const ceil = new THREE.PlaneGeometry(R.x1 - R.x0, R.z1 - R.z0, 1, 1);
    ceil.rotateX(Math.PI / 2);
    ceil.translate((R.x0 + R.x1) / 2, CEIL, (R.z0 + R.z1) / 2);
    g.add(new THREE.Mesh(floor, this.mats.carpet), new THREE.Mesh(ceil, this.mats.ceiling));
    const fx = localFixtures();
    g.add(buildHousings(fx, this.mats.housing), buildTroffers(fx, this.mats.troffer));
    // a metal edge strip where the passage's carpet meets the room's
    const strip = (u0: number, v0: number, u1: number, v1: number) => {
      const s = new THREE.PlaneGeometry(Math.max(0.05, u1 - u0), Math.max(0.05, v1 - v0), 1, 1);
      s.rotateX(-Math.PI / 2);
      s.translate((u0 + u1) / 2, 0.004, (v0 + v1) / 2);
      g.add(new THREE.Mesh(s, this.mats.housing));
    };
    const H = 1.5 * P, h = 0.5 * P, t = WALL_T / 2;
    if (p.mouthA === 'end') strip(LB + P - 0.025, h + t, LB + P + 0.025, H - t); else strip(LB + t, H - 0.025, LB + P - t, H + 0.025);
    if (p.mouthC === 'end') strip(-P - 0.025, -H + t, -P + 0.025, -h - t); else strip(-P + t, -H - 0.025, -t, -H + 0.025);
    g.userData.passage = p.id;
    return g;
  }
}
