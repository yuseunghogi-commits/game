// Yellow Rooms — an empty, liminal office-interior study. Spectator camera only. The interior
// reconstructs itself while unobserved (see world/director.ts); everything else is static.
import * as THREE from 'three';
import { EffectComposer } from 'three/examples/jsm/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/examples/jsm/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/examples/jsm/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/examples/jsm/postprocessing/OutputPass.js';
import { buildLayout } from './layout';
import { placeFixtures, solidRects } from './lighting';
import { LightField } from './lightfield';
import { RegionRenderer } from './regions';
import { World, allFixtures } from './world/world';
import { Director } from './world/director';
import { blockRects } from './world/geom';
import { avoidIndices, buildWorld } from './world/setup';
import { Collider } from './world/collide';
import { SEAM, footprint, toWorld } from './world/passage';
import { crossSeam } from './world/traverse';
import { visibleRegions } from './world/visibility';
import { PassageKit } from './passages';
import { Ambience } from './audio';
import { carpetTexture, ceilingTexture, macroNoiseTexture, trofferTexture, wallpaperTexture } from './textures';
import { FLICKER_SLOTS, carpetMaterial, ceilingMaterial, housingMaterial, pitMaterial, sharedUniforms, trofferMaterial, wallMaterial } from './materials';
import { ceilingMask } from './geometry';
import { Spectator } from './camera';
import { VIEWS } from './views';
import { GpuTimer, ResolutionGovernor } from './quality';

const params = new URLSearchParams(location.search);
const status = document.getElementById('status')!;
const hint = document.getElementById('hint')!;

async function main() {
  status.textContent = 'building…';
  await new Promise((r) => setTimeout(r, 30));
  const t0 = performance.now();
  // startup phases (ms), reported in the console line below and as __yr.startup
  const phases: Record<string, number> = {};
  let pt = t0;
  const phase = (name: string) => { const t = performance.now(); phases[name] = Math.round(t - pt); pt = t; };

  const renderer = new THREE.WebGLRenderer({ antialias: false, powerPreference: 'high-performance' });
  // ?dpr=N fixes the pixel ratio; otherwise it starts at the device's (at most 1.5) and adapts
  const fixedRatio = params.has('dpr');
  const maxRatio = Math.min(window.devicePixelRatio, fixedRatio ? Number(params.get('dpr')) : 1.5);
  renderer.setPixelRatio(maxRatio);
  renderer.setSize(window.innerWidth, window.innerHeight);
  renderer.toneMapping = THREE.NeutralToneMapping;
  renderer.toneMappingExposure = 0.92;
  document.body.appendChild(renderer.domElement);
  const maxAniso = renderer.capabilities.getMaxAnisotropy();

  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0, 0, 0);
  const camera = new THREE.PerspectiveCamera(62, window.innerWidth / window.innerHeight, 0.05, 120);

  // --- environment: the initial layout, imported as the starting state of the region system
  const layout = buildLayout();
  const seed = params.has('seed') ? Number(params.get('seed')) : 20190513;
  // the authored layout, repaired to the joint/clearance rule, with service passages and their
  // initial topology (the regions the opening view looks into are left as authored)
  const { world, repair } = buildWorld(layout, placeFixtures(layout, solidRects(layout)), seed, avoidIndices(World.fromLayout(layout, [])));
  const fixtures = world.regions.flatMap((r) => r.content.fixtures);
  phase('world');
  const field = new LightField(world.solids().flatMap(blockRects), world.regions.flatMap((r) => allFixtures(r.content)));
  phase('light');
  const tex = {
    wall: wallpaperTexture(),
    carpet: carpetTexture(),
    ceiling: ceilingTexture(),
    troffer: trofferTexture(),
    macro: macroNoiseTexture(),
    light: field.texture,
    lightPrev: field.prev,
    fade: field.fadeTexture,
    flick: field.flickTexture,
  };
  // floor and ceiling at 8x: indistinguishable from 16x here (mean difference < 0.03/255) and
  // a good part of their sampling cost at grazing angles
  tex.wall.anisotropy = Math.min(16, maxAniso);
  for (const t of [tex.carpet, tex.ceiling]) t.anisotropy = Math.min(8, maxAniso);
  const U = sharedUniforms(tex);
  phase('textures');

  // floor and ceiling geometry (open over holes and passages) is made by the region renderer
  const floor = new THREE.Mesh(new THREE.BufferGeometry(), carpetMaterial(U, tex));
  scene.add(floor);
  const pitMat = pitMaterial(U);
  pitMat.side = THREE.DoubleSide;
  const mask = ceilingMask(fixtures);
  const ceiling = new THREE.Mesh(new THREE.BufferGeometry(), ceilingMaterial(U, tex, mask));
  // the floor and ceiling are drawn after everything else (see RegionRenderer.order); where a wall
  // meets them at exactly the same depth the wall keeps the pixel, as it would drawn after them
  floor.material.depthFunc = THREE.LessDepth;
  ceiling.material.depthFunc = THREE.LessDepth;
  scene.add(ceiling);
  const troffer = trofferMaterial(U, tex);
  const kit = new PassageKit(U, tex, new THREE.Color('#b9a57c'));
  phase('passageKit');
  const housing = housingMaterial(U);
  // Create every scene program now: the GPU process compiles and links them while the region
  // meshes are built, instead of the first frame waiting for the driver. A stand-in mesh per
  // material (instanced where the real meshes are) gives the programs the real meshes will use,
  // compiled for a render target as the scene pass renders into one.
  {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute([0, 0, 0, 1, 0, 0, 0, 1, 0], 3));
    const s = new THREE.Scene();
    for (const m of [floor.material, ceiling.material, housing, pitMat, wallMaterial(U, tex), kit.mats.wall, kit.mats.carpet, kit.mats.ceiling, kit.mats.housing]) s.add(new THREE.Mesh(g, m));
    for (const m of [troffer.material, kit.mats.troffer]) s.add(new THREE.InstancedMesh(g, m, 1));
    const rt = new THREE.WebGLRenderTarget(1, 1, { type: THREE.HalfFloatType, samples: 4 });
    renderer.setRenderTarget(rt);
    renderer.compile(s, camera);
    renderer.setRenderTarget(null);
    rt.dispose();
    g.dispose();
  }
  const programsEarly = renderer.info.programs?.length ?? 0;
  phase('precompile');
  const regions = new RegionRenderer(world, field, U, tex, { troffer: troffer.material, housing, pit: pitMat, ceilingMask: mask, floor, ceiling }, kit);
  regions.buildAll();
  scene.add(regions.root);
  phase('meshes');
  scene.traverse((o) => (o.frustumCulled = false));

  // --- spatial reconstruction
  const rate = params.has('fast') ? Number(params.get('fast') || 8) : 1;
  const hfov = () => 2 * Math.atan(Math.tan((camera.fov * Math.PI) / 360) * camera.aspect);
  const director = new Director(world, regions.adapter(), { seed, rate, hfov: hfov(), enabled: !params.has('still') });
  const deterministic = params.has('deterministic');
  const steady = params.has('steady');
  const ambience = new Ambience();
  renderer.domElement.addEventListener('click', () => ambience.start());
  let seenEvents = 0;
  let sag = 0, sagT = 0;

  // --- flicker state (restrained: brief irregular dips, long quiet stretches)
  const fstate = Array.from({ length: FLICKER_SLOTS }, (_, i) => ({ slot: i, next: 2 + i * 1.7 + Math.random() * 6, until: 0, g: 1, phase: i * 1.3 }));
  // --- post: tone mapping, gentle bloom on the tubes only
  const composer = new EffectComposer(renderer, new THREE.WebGLRenderTarget(1, 1, { type: THREE.HalfFloatType, samples: 4 }));
  // ?top: orthographic plan view of the whole floor (development aid)
  const top = new THREE.OrthographicCamera(-52, 52, 52, -52, 0.1, 50);
  top.position.set(0, 20, 0);
  top.up.set(0, 0, -1);
  top.lookAt(0, 0, 0);
  const useTop = params.has('top');
  if (useTop) ceiling.visible = false;
  // ?debug: small plan overlay of the region system (development aid; off by default)
  const overlay = params.has('debug') ? debugOverlay() : null;
  const renderPass = new RenderPass(scene, useTop ? top : camera);
  composer.addPass(renderPass);
  const bloom = new UnrealBloomPass(new THREE.Vector2(256, 256), 0.22, 0.5, 1.8);
  if (!params.has('nobloom')) composer.addPass(bloom);
  composer.addPass(new OutputPass());
  const resize = () => {
    renderer.setSize(window.innerWidth, window.innerHeight);
    composer.setSize(window.innerWidth, window.innerHeight);
    camera.aspect = window.innerWidth / window.innerHeight;
    const a = window.innerWidth / window.innerHeight;
    top.left = -52 * a; top.right = 52 * a; top.updateProjectionMatrix();
    camera.updateProjectionMatrix();
  };
  window.addEventListener('resize', resize);
  resize();

  // --- camera
  const spec = new Spectator(camera, renderer.domElement, (locked) => hint.classList.toggle('hidden', locked));
  const s = layout.start;
  spec.set(s.x, s.z, s.yaw, s.pitch);
  const shot = params.get('shot');
  if (shot && VIEWS[shot]) spec.set(...VIEWS[shot]);
  const v = params.get('view');
  if (v) {
    const [x, z, yaw, pitch] = v.split(',').map(Number);
    spec.set(x, z, yaw, pitch ?? 0);
  }

  // walls are walls (the passages depend on it); ?noclip for free inspection
  const collider = new Collider(world);
  if (!params.has('noclip')) spec.mover = (x, z, dx, dz) => collider.move(x, z, dx, dz);

  /**
   * After a move from (ax, az): if it crossed a passage's seam, continue in the passage the seam
   * leads to. Same local position and heading there, so the picture does not change.
   */
  let crossings = 0;
  const seam = (ax: number, az: number) => {
    const c = camera.position;
    const x = crossSeam(world, ax, az, { x: c.x, z: c.z, yaw: spec.yaw });
    if (!x) return;
    spec.carry(x.pose.x, x.pose.z, x.pose.yaw);
    director.teleport(x.from, x.to, x.pose);
    crossings++;
    cull(true);
  };

  // --- streaming: region groups outside everything the camera could see within the next moment
  // are hidden (and after a while their GPU buffers are released; logical state is untouched)
  const shown = new Map<number, number>(); // region -> last time it was needed
  const released = new Set<number>();
  let cullAcc = 0;
  const cullOn = !params.has('nocull');
  const cull = (force = false) => {
    if (!cullOn) return;
    if (!force && (cullAcc += 1 / 60) < 0.1) return;
    cullAcc = 0;
    const c = camera.position;
    const need = visibleRegions(world.occ, director.cells, { x: c.x, z: c.z, yaw: spec.yaw, hfov: Math.PI * 2 }, world.regions.length, 0);
    const here = world.regionAt(c.x, c.z);
    for (const n of [here, ...world.neighbours(here)]) need[n.index] = 1;
    // the plan camera sees the whole floor
    if (renderPass.camera === top) need.fill(1);
    // a seam can put the camera elsewhere: what is past it is preloaded
    if (director.inPassage) for (const q of [world.topo.next(director.inPassage), world.topo.prev(director.inPassage)]) {
      const r = world.passage(q)?.region;
      if (r !== undefined) { need[r] = 1; for (const n of world.neighbours(world.regions[r])) need[n.index] = 1; }
    }
    for (const [idx, g] of regions.groups) {
      if (idx < 0) continue;
      if (need[idx] || director.visible[idx]) shown.set(idx, time);
      const on = time - (shown.get(idx) ?? -1e9) < 0.5;
      g.group.visible = on;
      if (on) released.delete(idx);
      else if (time - (shown.get(idx) ?? 0) > 30 && !released.has(idx)) {
        g.group.traverse((o) => { const m = o as THREE.Mesh; if (m.geometry) m.geometry.dispose(); });
        released.add(idx);
      }
    }
  };
  let time = 0;

  director.update(0, { x: camera.position.x, z: camera.position.z, yaw: spec.yaw }, 0);

  // hooks for automated screenshots and checks
  let lastFrameMs = 0;
  let programs: { early: number; firstFrame: number } | null = null;
  (window as unknown as Record<string, unknown>).__yr = {
    setView: (x: number, z: number, yaw: number, pitch = 0) => spec.set(x, z, yaw, pitch),
    views: VIEWS,
    frame: () => composer.render(),
    stats: () => ({
      walls: world.regions.reduce((n, r) => n + r.content.walls.length, 0) + world.shell.length,
      fixtures: world.regions.reduce((n, r) => n + r.content.fixtures.length, 0),
      holes: world.regions.reduce((n, r) => n + r.content.holes.length, 0),
      tris: renderer.info.render.triangles, calls: renderer.info.render.calls, frameMs: lastFrameMs,
      pixelRatio: renderer.getPixelRatio(), gpuTimer: gpuTimer.available,
      renderer: regions.stats, director: director.status(),
    }),
    layout,
    world,
    director,
    events: () => director.events,
    trigger: (id: string, regionIds?: string[], passageIds?: string[]) => director.trigger(id, { regions: regionIds?.map((x) => world.region(x).index), passages: passageIds })?.uid ?? null,
    repair,
    passages: () => [...world.passages().values()].map(({ p, region }) => ({ ...p, region: world.regions[region].id, next: world.topo.next(p.id), prev: world.topo.prev(p.id) })),
    topology: () => ({ links: world.topo.links(), log: world.topo.log, version: world.topo.version }),
    /** stand in passage `id` at local (u, v) facing local heading `a` (0 = +u) */
    inPassage: (id: string, u = SEAM, v = 0, a = 0, pitch = 0) => {
      const p = world.passage(id)!.p;
      const [x, z] = toWorld(p, u, v);
      // local heading a -> world forward
      const [fx, fz] = toWorld({ ...p, x: 0, z: 0 }, Math.cos(a), Math.sin(a));
      spec.set(x, z, Math.atan2(-fx, -fz), pitch);
      director.teleport(id, id, { x, z, yaw: spec.yaw });
      cull(true);
    },
    /** walk: one movement step exactly as a frame does it (collision, then seam) */
    move: (dx: number, dz: number) => {
      const c = camera.position;
      const ax = c.x, az = c.z;
      const [x, z] = params.has('noclip') ? [ax + dx, az + dz] : collider.move(ax, az, dx, dz);
      c.x = x; c.z = z;
      seam(ax, az);
      cull(true);
    },
    crossings: () => crossings,
    /** turn without moving */
    look: (yaw: number, pitch = 0) => { spec.yaw = yaw; spec.pitch = pitch; camera.rotation.set(pitch, yaw, 0, 'YXZ'); },
    toWorld: (id: string, u: number, v: number) => toWorld(world.passage(id)!.p, u, v),
    /** plan overlay for the top view: passages, where their seams lead, and an optional path */
    plan: (on: boolean, path: [number, number][] = [], marks: { x: number; z: number; label: string }[] = []) => planOverlay(on, world, path, marks),
    cull: () => cull(true),
    pose: () => ({ x: camera.position.x, z: camera.position.z, yaw: spec.yaw, region: world.regionAt(camera.position.x, camera.position.z).id, inPassage: director.inPassage }),
    /** advance the simulation (and renderer work) without waiting for frames */
    step: (dt = 1 / 30, n = 1) => {
      for (let k = 0; k < n; k++) {
        director.update(dt, { x: camera.position.x, z: camera.position.z, yaw: spec.yaw }, 0);
        regions.update(dt);
      }
    },
    fading: () => regions.fading(),
    /** switch to the plan view and back (same running state) */
    topView: (on: boolean) => { renderPass.camera = on ? top : camera; ceiling.visible = !on; cull(true); },
    /** startup phases (ms) */
    startup: phases,
    /** shader programs: created before the meshes were built, and in all after the first frame */
    programs: () => programs,
    /** renderer internals, for measurement scripts */
    three: { renderer, scene, camera, composer, bloom, renderPass, floor, ceiling },
  };

  status.textContent = '';
  phase('setup');
  console.info(`[yellowrooms] built in ${(performance.now() - t0).toFixed(0)} ms (${Object.entries(phases).map(([k, v]) => `${k} ${v}`).join(', ')}): ${world.regions.length} regions, ${fixtures.length} fixtures, ${world.passages().size} passages; layout repair ${repair.before} -> ${repair.after} defects`);

  // ?prof: per-frame CPU time of each part of the frame (read with __yr.prof())
  const prof = params.has('prof') ? new Map<string, { n: number; sum: number; max: number }>() : null;
  let lapT = 0;
  const lap = (name: string) => {
    if (!prof) return;
    const t = performance.now();
    const e = prof.get(name) ?? { n: 0, sum: 0, max: 0 };
    e.n++; e.sum += t - lapT; e.max = Math.max(e.max, t - lapT);
    prof.set(name, e);
    lapT = t;
  };
  (window as unknown as { __yr: Record<string, unknown> }).__yr.prof = (reset = true) => {
    const out = Object.fromEntries([...(prof ?? new Map())].map(([k, e]) => [k, { avg: +(e.sum / e.n).toFixed(3), max: +e.max.toFixed(2), n: e.n }]));
    if (reset) prof?.clear();
    return out;
  };

  // adaptive resolution (see quality.ts): only when the pixel ratio is not fixed by ?dpr
  const gpuTimer = new GpuTimer(renderer.getContext() as WebGL2RenderingContext);
  const governor = fixedRatio ? null : new ResolutionGovernor(maxRatio, Math.max(0.5, maxRatio * 0.6), gpuTimer.available);
  let lastF = 0;

  const clock = new THREE.Clock();
  renderer.setAnimationLoop(() => {
    const f0 = performance.now();
    const interval = lastF ? f0 - lastF : 0;
    lastF = f0;
    lapT = f0;
    const dt = Math.min(0.05, clock.getDelta());
    time += dt;
    const ax = camera.position.x, az = camera.position.z;
    spec.update(dt);
    seam(ax, az);
    lap('move');
    cull();
    lap('cull');
    const c = camera.position;
    director.update(dt, { x: c.x, z: c.z, yaw: spec.yaw }, deterministic ? 0 : 7, () => performance.now());
    lap('director');
    regions.update(dt);
    regions.order(c.x, c.z);
    lap('regions');
    ambience.update(camera);
    // warning signs from the director: a supply sag, an early flicker, a sound somewhere
    const ev = director.events;
    for (let k = Math.max(0, seenEvents - (ev.length - seenEvents < 0 ? 0 : 0)); k < ev.length; k++) {
      const e = ev[k];
      if (e.t < director.t - 1 || k < seenEvents) continue;
      if (e.type === 'warning') {
        const d = e.detail as { kind: string; x: number; z: number; strength: number; sound: string };
        if (d.kind === 'sag') { sag = 0.03 + 0.03 * Math.random() * d.strength; sagT = 0.25 + Math.random() * 0.5; }
        else if (d.kind === 'flicker') { const st = fstate[Math.floor(Math.random() * fstate.length)]; st.next = time; }
        else ambience.cue(d.sound, d.x, d.z, d.strength);
      }
    }
    seenEvents = ev.length;
    if (sagT > 0) { sagT -= dt; if (sagT <= 0) sag = 0; }
    // ?steady: no flicker and no supply sag (reproducible frames for image comparisons)
    if (steady) sag = 0;
    renderer.toneMappingExposure = 0.92 * (1 - sag);
    for (const st of fstate) {
      if (steady) { U.uFlickD.value[st.slot] = 0; troffer.gains[st.slot] = 1; continue; }
      if (time > st.next && st.until === 0) st.until = time + 0.25 + Math.random() * 0.9;
      if (st.until > 0) {
        st.g = Math.random() < 0.55 ? 0.25 + Math.random() * 0.35 : 1;
        if (time > st.until) { st.until = 0; st.next = time + 6 + Math.random() * 14; st.g = 1; }
      } else st.g = 0.985 + 0.015 * Math.sin(time * 37 + st.phase);
      U.uFlickD.value[st.slot] = st.g - 1;
      troffer.gains[st.slot] = st.g;
    }
    if (overlay && Math.floor(time * 4) !== Math.floor((time - dt) * 4)) overlay(world, director, c.x, c.z, spec.yaw);
    lap('misc');
    if (governor) gpuTimer.begin();
    composer.render();
    if (governor) gpuTimer.end();
    lap('render');
    // the previous frame's own CPU time: a long one says nothing about the GPU
    const cpuBusy = lastFrameMs > 8;
    lastFrameMs = performance.now() - f0;
    if (governor && time > 2) {
      const gpu = gpuTimer.poll();
      const r = gpuTimer.available ? (gpu !== null ? governor.sample(gpu, time) : null) : cpuBusy ? null : governor.sample(interval, time);
      if (r !== null) { renderer.setPixelRatio(r); composer.setPixelRatio(r); }
    }
    if (phases.firstFrame === undefined) {
      phases.firstFrame = Math.round(lastFrameMs);
      programs = { early: programsEarly, firstFrame: renderer.info.programs?.length ?? 0 };
    }
    (window as unknown as Record<string, unknown>).__yrReady = true;
  });
}

main().catch((e) => {
  status.textContent = 'Error: ' + (e as Error).message;
  console.error(e);
});

let planCanvas: HTMLCanvasElement | null = null;
/** Drawn over the orthographic plan camera (same mapping: 104 m across the height, z downward). */
function planOverlay(on: boolean, world: World, path: [number, number][], marks: { x: number; z: number; label: string }[]) {
  if (!planCanvas) {
    planCanvas = document.createElement('canvas');
    Object.assign(planCanvas.style, { position: 'fixed', left: '0', top: '0', pointerEvents: 'none' });
    document.body.appendChild(planCanvas);
  }
  const cv = planCanvas;
  cv.style.display = on ? 'block' : 'none';
  if (!on) return;
  cv.width = window.innerWidth; cv.height = window.innerHeight;
  const g = cv.getContext('2d')!;
  const k = cv.height / 104, X = (x: number) => cv.width / 2 + x * k, Z = (z: number) => cv.height / 2 + z * k;
  const ps = world.passages();
  g.lineWidth = 2;
  for (const [a, b] of world.topo.links()) {
    const pa = ps.get(a)!.p, pb = ps.get(b)!.p;
    // a curved arrow a -> b (both directions of a 2-cycle stay apart)
    const mx = (pa.x + pb.x) / 2, mz = (pa.z + pb.z) / 2, nx = -(pb.z - pa.z) * 0.12, nz = (pb.x - pa.x) * 0.12;
    g.strokeStyle = 'rgba(20,150,255,0.85)';
    g.beginPath(); g.moveTo(X(pa.x), Z(pa.z)); g.quadraticCurveTo(X(mx + nx), Z(mz + nz), X(pb.x), Z(pb.z)); g.stroke();
    const t = 0.9, qx = (1 - t) ** 2 * pa.x + 2 * (1 - t) * t * (mx + nx) + t * t * pb.x, qz = (1 - t) ** 2 * pa.z + 2 * (1 - t) * t * (mz + nz) + t * t * pb.z;
    g.fillStyle = 'rgba(20,150,255,0.95)'; g.beginPath(); g.arc(X(qx), Z(qz), 4, 0, 7); g.fill();
  }
  g.font = 'bold 13px sans-serif';
  for (const { p } of ps.values()) {
    const fp = footprint(p);
    g.fillStyle = world.topo.next(p.id) === p.id ? 'rgba(255,255,255,0.9)' : 'rgba(20,150,255,0.9)';
    g.fillRect(X(fp.x0), Z(fp.z0), (fp.x1 - fp.x0) * k, (fp.z1 - fp.z0) * k);
    g.fillStyle = '#000'; g.fillText(p.id.length > 4 ? '+' : p.id, X(fp.x1) + 2, Z(fp.z0) + 10);
  }
  if (path.length > 1) {
    g.strokeStyle = 'rgba(230,30,30,0.95)'; g.lineWidth = 3;
    g.beginPath();
    path.forEach(([x, z], i) => { if (i && Math.hypot(x - path[i - 1][0], z - path[i - 1][1]) > 2) g.moveTo(X(x), Z(z)); else if (i) g.lineTo(X(x), Z(z)); else g.moveTo(X(x), Z(z)); });
    g.stroke();
  }
  for (const m of marks) { g.fillStyle = 'rgba(230,30,30,1)'; g.beginPath(); g.arc(X(m.x), Z(m.z), 6, 0, 7); g.fill(); g.fillStyle = '#000'; g.font = 'bold 15px sans-serif'; g.fillText(m.label, X(m.x) + 8, Z(m.z) - 6); }
}

const ARCH_COLORS: Record<string, string> = {
  office: '#9c8f5c', hall: '#c9b56a', gallery: '#6f8fb0', 'gallery-cells': '#5f7ea0', cells: '#a0705a', colonnade: '#8a6fb0',
  hypostyle: '#7a68a0', nave: '#6a5a9a', arcade: '#b07a9a', 'arcade-gallery': '#a06a8a', screens: '#c08aa0', islands: '#b0a060',
};
function debugOverlay() {
  const cv = document.createElement('canvas');
  cv.width = cv.height = 240;
  Object.assign(cv.style, { position: 'fixed', right: '10px', top: '10px', background: 'rgba(0,0,0,0.55)', pointerEvents: 'none' });
  document.body.appendChild(cv);
  const g = cv.getContext('2d')!;
  const S = 240 / 100;
  return (world: World, d: Director, x: number, z: number, yaw: number) => {
    g.clearRect(0, 0, 240, 240);
    for (const r of world.regions) {
      const a = r.archetype.startsWith('echo') ? '#50a0a0' : ARCH_COLORS[r.archetype] ?? '#888';
      g.fillStyle = a;
      g.globalAlpha = d.visible[r.index] ? 0.75 : 0.35;
      g.fillRect((r.rect.x0 + 50) * S, (r.rect.z0 + 50) * S, 12.5 * S - 1, 12.5 * S - 1);
      g.globalAlpha = 1;
      if (r.pending.length) { g.strokeStyle = '#ff4'; g.strokeRect((r.rect.x0 + 50) * S + 2, (r.rect.z0 + 50) * S + 2, 12.5 * S - 5, 12.5 * S - 5); }
      if (r.motion) { g.fillStyle = '#4ff'; g.fillRect((r.rect.x0 + 56) * S, (r.rect.z0 + 56) * S, 4, 4); }
      if (r.persistence === 'permanent') { g.fillStyle = '#fff'; g.fillRect((r.rect.x0 + 51) * S, (r.rect.z0 + 51) * S, 3, 3); }
    }
    g.strokeStyle = '#000';
    g.lineWidth = 0.6;
    for (const r of world.regions) for (const w of r.content.walls) { g.beginPath(); g.moveTo((w.x0 + 50) * S, (w.z0 + 50) * S); g.lineTo((w.x1 + 50) * S, (w.z1 + 50) * S); g.stroke(); }
    g.strokeStyle = '#fff';
    g.lineWidth = 1.5;
    for (const i of d.zones.player?.regions ?? []) { const r = world.regions[i].rect; g.strokeRect((r.x0 + 50) * S, (r.z0 + 50) * S, 12.5 * S, 12.5 * S); }
    // service passages and where their seams lead
    const ps = world.passages();
    for (const { p } of ps.values()) { g.fillStyle = '#3cf'; g.fillRect((p.x + 50) * S - 2, (p.z + 50) * S - 2, 4, 4); }
    g.strokeStyle = 'rgba(60,200,255,0.8)';
    g.lineWidth = 1;
    for (const [a, b] of world.topo.links()) {
      const pa = ps.get(a)?.p, pb = ps.get(b)?.p;
      if (!pa || !pb) continue;
      g.beginPath(); g.moveTo((pa.x + 50) * S, (pa.z + 50) * S); g.lineTo((pb.x + 50) * S, (pb.z + 50) * S); g.stroke();
    }
    g.fillStyle = '#f33';
    g.beginPath(); g.arc((x + 50) * S, (z + 50) * S, 3, 0, 7); g.fill();
    g.strokeStyle = '#f33';
    g.beginPath(); g.moveTo((x + 50) * S, (z + 50) * S); g.lineTo((x + 50 - Math.sin(yaw) * 6) * S, (z + 50 - Math.cos(yaw) * 6) * S); g.stroke();
  };
}
