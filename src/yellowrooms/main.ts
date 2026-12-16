// Yellow Rooms — an empty, liminal office-interior study. Static environment, spectator camera only.
import * as THREE from 'three';
import { EffectComposer } from 'three/examples/jsm/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/examples/jsm/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/examples/jsm/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/examples/jsm/postprocessing/OutputPass.js';
import { buildLayout } from './layout';
import { bake, placeFixtures, solidRects } from './lighting';
import { carpetTexture, ceilingTexture, macroNoiseTexture, trofferTexture, wallpaperTexture } from './textures';
import { FLICKER_SLOTS, carpetMaterial, ceilingMaterial, housingMaterial, pitMaterial, sharedUniforms, trofferMaterial, wallMaterial } from './materials';
import { buildCeiling, buildFloor, buildHousings, buildPits, buildTroffers, buildWalls, ceilingMask } from './geometry';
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

  // --- environment
  const layout = buildLayout();
  const solids = solidRects(layout);
  const fixtures = placeFixtures(layout, solids);
  const baked = bake(layout, solids, fixtures);
  const tex = {
    wall: wallpaperTexture(),
    carpet: carpetTexture(),
    ceiling: ceilingTexture(),
    troffer: trofferTexture(),
    macro: macroNoiseTexture(),
    light: baked.texture,
    flick: baked.flickTexture,
  };
  for (const t of [tex.wall, tex.carpet, tex.ceiling]) t.anisotropy = Math.min(16, maxAniso);
  const U = sharedUniforms(tex);

  const { walls, baseboards } = buildWalls(layout, baked, solids);
  scene.add(new THREE.Mesh(walls, wallMaterial(U, tex)));
  scene.add(new THREE.Mesh(baseboards, wallMaterial(U, tex, new THREE.Color('#b9a57c'))));
  scene.add(new THREE.Mesh(buildFloor(layout), carpetMaterial(U, tex)));
  const pitMat = pitMaterial(U);
  pitMat.side = THREE.DoubleSide;
  scene.add(new THREE.Mesh(buildPits(layout), pitMat));
  const ceiling = new THREE.Mesh(buildCeiling(), ceilingMaterial(U, tex, ceilingMask(fixtures)));
  scene.add(buildHousings(fixtures, housingMaterial(U)));
  scene.add(ceiling);
  const troffer = trofferMaterial(U, tex);
  scene.add(buildTroffers(fixtures, troffer.material));
  scene.traverse((o) => (o.frustumCulled = false));

  // --- flicker state (restrained: brief irregular dips, long quiet stretches)
  const flickers = fixtures.filter((f) => f.flicker >= 0);
  const fstate = flickers.map((f, i) => ({ f, next: 2 + i * 1.7 + Math.random() * 6, until: 0, g: 1 }));

  // --- post: tone mapping, gentle bloom on the tubes only
  const composer = new EffectComposer(renderer, new THREE.WebGLRenderTarget(1, 1, { type: THREE.HalfFloatType, samples: 4 }));
  // ?top: orthographic plan view of the whole floor (development aid)
  const top = new THREE.OrthographicCamera(-52, 52, 52, -52, 0.1, 50);
  top.position.set(0, 20, 0);
  top.up.set(0, 0, -1);
  top.lookAt(0, 0, 0);
  const useTop = params.has('top');
  if (useTop) ceiling.visible = false;
  composer.addPass(new RenderPass(scene, useTop ? top : camera));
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

  // hooks for automated screenshots
  (window as unknown as Record<string, unknown>).__yr = {
    setView: (x: number, z: number, yaw: number, pitch = 0) => spec.set(x, z, yaw, pitch),
    views: VIEWS,
    frame: () => composer.render(),
    stats: () => ({ walls: layout.walls.length, fixtures: fixtures.length, holes: layout.holes.length, tris: renderer.info.render.triangles }),
    layout,
  };

  status.textContent = '';
  console.info(`[yellowrooms] built in ${(performance.now() - t0).toFixed(0)} ms: ${layout.walls.length} walls, ${fixtures.length} fixtures`);

  const clock = new THREE.Clock();
  let time = 0;
  renderer.setAnimationLoop(() => {
    const dt = Math.min(0.05, clock.getDelta());
    time += dt;
    spec.update(dt);
    for (const st of fstate) {
      if (time > st.next && st.until === 0) st.until = time + 0.25 + Math.random() * 0.9;
      if (st.until > 0) {
        st.g = Math.random() < 0.55 ? 0.25 + Math.random() * 0.35 : 1;
        if (time > st.until) { st.until = 0; st.next = time + 6 + Math.random() * 14; st.g = 1; }
      } else st.g = 0.985 + 0.015 * Math.sin(time * 37 + st.f.x);
      U.uFlickD.value[st.f.flicker] = st.g - 1;
      troffer.gains[st.f.flicker] = st.g;
    }
    composer.render();
    (window as unknown as Record<string, unknown>).__yrReady = true;
  });
}

main().catch((e) => {
  status.textContent = 'Error: ' + (e as Error).message;
  console.error(e);
});

void FLICKER_SLOTS;
