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
import { World } from './world/world';
import { Director } from './world/director';
import { blockRects } from './world/geom';
import { Ambience } from './audio';
import { carpetTexture, ceilingTexture, macroNoiseTexture, trofferTexture, wallpaperTexture } from './textures';
import { FLICKER_SLOTS, carpetMaterial, ceilingMaterial, housingMaterial, pitMaterial, sharedUniforms, trofferMaterial } from './materials';
import { buildCeiling, buildFloor, ceilingMask } from './geometry';
import { Spectator } from './camera';
import { VIEWS } from './views';

const params = new URLSearchParams(location.search);
const status = document.getElementById('status')!;
const hint = document.getElementById('hint')!;

async function main() {
  status.textContent = 'building…';
  await new Promise((r) => setTimeout(r, 30));
  const t0 = performance.now();

  const renderer = new THREE.WebGLRenderer({ antialias: false, powerPreference: 'high-performance' });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, params.has('dpr') ? Number(params.get('dpr')) : 1.5));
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
  const fixtures = placeFixtures(layout, solidRects(layout));
  const world = World.fromLayout(layout, fixtures);
  const field = new LightField(world.solids().flatMap(blockRects), fixtures);
  const tex = {
    wall: wallpaperTexture(),
    carpet: carpetTexture(),
    ceiling: ceilingTexture(),
    troffer: trofferTexture(),
    macro: macroNoiseTexture(),
    light: field.texture,
    lightPrev: field.prev,
    flick: field.flickTexture,
  };
  for (const t of [tex.wall, tex.carpet, tex.ceiling]) t.anisotropy = Math.min(16, maxAniso);
  const U = sharedUniforms(tex);

  const floor = new THREE.Mesh(buildFloor(layout), carpetMaterial(U, tex));
  scene.add(floor);
  const pitMat = pitMaterial(U);
  pitMat.side = THREE.DoubleSide;
  const mask = ceilingMask(fixtures);
  const ceiling = new THREE.Mesh(buildCeiling(), ceilingMaterial(U, tex, mask));
  scene.add(ceiling);
  const troffer = trofferMaterial(U, tex);
  const regions = new RegionRenderer(world, field, U, tex, { troffer: troffer.material, housing: housingMaterial(U), pit: pitMat, ceilingMask: mask, floor });
  regions.buildAll();
  scene.add(regions.root);
  scene.traverse((o) => (o.frustumCulled = false));

  // --- spatial reconstruction
  const seed = params.has('seed') ? Number(params.get('seed')) : 20190513;
  const rate = params.has('fast') ? Number(params.get('fast') || 8) : 1;
  const hfov = () => 2 * Math.atan(Math.tan((camera.fov * Math.PI) / 360) * camera.aspect);
  const director = new Director(world, regions.adapter(), { seed, rate, hfov: hfov(), enabled: !params.has('still') });
  const deterministic = params.has('deterministic');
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

  director.update(0, { x: camera.position.x, z: camera.position.z, yaw: spec.yaw }, 0);

  // hooks for automated screenshots and checks
  let lastFrameMs = 0;
  (window as unknown as Record<string, unknown>).__yr = {
    setView: (x: number, z: number, yaw: number, pitch = 0) => spec.set(x, z, yaw, pitch),
    views: VIEWS,
    frame: () => composer.render(),
    stats: () => ({
      walls: world.regions.reduce((n, r) => n + r.content.walls.length, 0) + world.shell.length,
      fixtures: world.regions.reduce((n, r) => n + r.content.fixtures.length, 0),
      holes: world.regions.reduce((n, r) => n + r.content.holes.length, 0),
      tris: renderer.info.render.triangles, calls: renderer.info.render.calls, frameMs: lastFrameMs,
      renderer: regions.stats, director: director.status(),
    }),
    layout,
    world,
    director,
    events: () => director.events,
    trigger: (id: string, regionIds?: string[]) => director.trigger(id, { regions: regionIds?.map((x) => world.region(x).index) })?.uid ?? null,
    /** advance the simulation (and renderer work) without waiting for frames */
    step: (dt = 1 / 30, n = 1) => {
      for (let k = 0; k < n; k++) {
        director.update(dt, { x: camera.position.x, z: camera.position.z, yaw: spec.yaw }, 0);
        regions.update(dt);
      }
    },
    fading: () => regions.fading(),
    /** switch to the plan view and back (same running state) */
    topView: (on: boolean) => { renderPass.camera = on ? top : camera; ceiling.visible = !on; },
  };

  status.textContent = '';
  console.info(`[yellowrooms] built in ${(performance.now() - t0).toFixed(0)} ms: ${world.regions.length} regions, ${fixtures.length} fixtures`);

  const clock = new THREE.Clock();
  let time = 0;
  renderer.setAnimationLoop(() => {
    const f0 = performance.now();
    const dt = Math.min(0.05, clock.getDelta());
    time += dt;
    spec.update(dt);
    const c = camera.position;
    director.update(dt, { x: c.x, z: c.z, yaw: spec.yaw }, deterministic ? 0 : 7, () => performance.now());
    regions.update(dt);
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
    renderer.toneMappingExposure = 0.92 * (1 - sag);
    for (const st of fstate) {
      if (time > st.next && st.until === 0) st.until = time + 0.25 + Math.random() * 0.9;
      if (st.until > 0) {
        st.g = Math.random() < 0.55 ? 0.25 + Math.random() * 0.35 : 1;
        if (time > st.until) { st.until = 0; st.next = time + 6 + Math.random() * 14; st.g = 1; }
      } else st.g = 0.985 + 0.015 * Math.sin(time * 37 + st.phase);
      U.uFlickD.value[st.slot] = st.g - 1;
      troffer.gains[st.slot] = st.g;
    }
    if (overlay && Math.floor(time * 4) !== Math.floor((time - dt) * 4)) overlay(world, director, c.x, c.z, spec.yaw);
    composer.render();
    lastFrameMs = performance.now() - f0;
    (window as unknown as Record<string, unknown>).__yrReady = true;
  });
}

main().catch((e) => {
  status.textContent = 'Error: ' + (e as Error).message;
  console.error(e);
});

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
    g.fillStyle = '#f33';
    g.beginPath(); g.arc((x + 50) * S, (z + 50) * S, 3, 0, 7); g.fill();
    g.strokeStyle = '#f33';
    g.beginPath(); g.moveTo((x + 50) * S, (z + 50) * S); g.lineTo((x + 50 - Math.sin(yaw) * 6) * S, (z + 50 - Math.cos(yaw) * 6) * S); g.stroke();
  };
}
