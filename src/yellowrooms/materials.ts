// Surface shaders. All surfaces read the baked light map (world XZ) and, for walls, per-vertex
// baked direct light, corner occlusion, tube warmth and the occluded flicker term.
import * as THREE from 'three';
import { CEIL, HALF } from './layout';

export const FLICKER_SLOTS = 8;

export interface Textures {
  wall: THREE.Texture;
  carpet: THREE.Texture;
  ceiling: THREE.Texture;
  troffer: THREE.Texture;
  macro: THREE.Texture;
  light: THREE.Texture;
  flick: THREE.Texture;
}

export interface SharedUniforms {
  uLight: { value: THREE.Texture };
  /** light before the latest change, cross-faded into uLight by uLightMix */
  uLightPrev: { value: THREE.Texture };
  /** per-texel fade (start, duration) of the light map, and the clock it runs on */
  uFade: { value: THREE.Texture };
  uTime: { value: number };
  /** vertex light / tube intensity cross-fade; each region group has its own */
  uLightMix: { value: number };
  uFlickTex: { value: THREE.Texture };
  uMacro: { value: THREE.Texture };
  /** Per flicker slot: gain - 1 (0 when steady). Applied to the baked, wall-occluded contribution. */
  uFlickD: { value: Float32Array };
  uFogColor: { value: THREE.Color };
  uFogDensity: { value: number };
  uKD: { value: number };
  uKB: { value: number };
  uKW: { value: number };
  uCool: { value: THREE.Color };
  uWarm: { value: THREE.Color };
  /** light of the canonical (closed, at the origin) service passage, in its local frame */
  uCanon: { value: THREE.Texture };
  /** floor/ceiling rectangles taken over by service passages (x0, z0, x1, z1) */
  uCut: { value: THREE.Vector4[] };
  uCutN: { value: number };
}

export const MAX_CUTS = 16;

export function sharedUniforms(t: Textures & { lightPrev?: THREE.Texture; fade?: THREE.Texture }): SharedUniforms {
  return {
    uLight: { value: t.light },
    uLightPrev: { value: t.lightPrev ?? t.light },
    uFade: { value: t.fade ?? t.light },
    uTime: { value: 0 },
    uLightMix: { value: 1 },
    uFlickTex: { value: t.flick },
    uMacro: { value: t.macro },
    uFlickD: { value: new Float32Array(FLICKER_SLOTS) },
    uFogColor: { value: new THREE.Color(0.5, 0.45, 0.28) },
    uFogDensity: { value: 0.0125 },
    uKD: { value: 6.0 }, // floor direct
    uKB: { value: 2.5 }, // bounce
    uKW: { value: 6.6 }, // wall direct
    // old tubes: between a faintly green-white and a yellowed, warmer white
    uCool: { value: new THREE.Color(0.97, 0.96, 0.84) },
    uWarm: { value: new THREE.Color(1.0, 0.88, 0.66) },
    uCanon: { value: t.light },
    uCut: { value: Array.from({ length: MAX_CUTS }, () => new THREE.Vector4()) },
    uCutN: { value: 0 },
  };
}

const COMMON = /* glsl */ `
uniform sampler2D uLight;
uniform sampler2D uLightPrev;
uniform sampler2D uFade;
uniform float uTime;
uniform sampler2D uFlickTex;
uniform sampler2D uMacro;
uniform float uFlickD[${FLICKER_SLOTS}];
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uKD;
uniform float uKB;
uniform float uKW;
uniform vec3 uCool;
uniform vec3 uWarm;
varying vec3 vWorld;
const float CEIL = ${CEIL.toFixed(3)};
const float HALFW = ${HALF.toFixed(1)};
vec2 muv(vec2 xz) { return (xz + HALFW) / (2.0 * HALFW); }
vec4 lmapW(vec2 xz) {
  vec2 u = muv(xz);
  vec2 f = texture2D(uFade, u).rg;
  float k = f.g <= 0.0 ? 1.0 : clamp((uTime - f.r) / f.g, 0.0, 1.0);
  return mix(texture2D(uLightPrev, u), texture2D(uLight, u), k * k * (3.0 - 2.0 * k));
}
#ifdef CANON
// Service passage, shaded in its own frame: vWorld is the local position (u, y, v), vReal the
// world position, vAxes the world directions of local u and v. Light is the passage's canonical
// light wherever the seam can be seen from, blending into the world's light toward the mouths.
uniform sampler2D uCanon;
varying vec3 vReal;
varying vec4 vAxes;
vec2 toW(vec2 d) { return d.x * vAxes.xy + d.y * vAxes.zw; }
vec2 wxz(vec2 xz) { return vReal.xz + toW(xz - vWorld.xz); }
float canonW(vec2 q) {
  if (abs(q.y) < ${(0.5 * 1.8).toFixed(2)}) return 1.0;
  if (q.y > 0.0) return q.x < 0.0 ? 1.0 : 1.0 - smoothstep(0.0, 2.6, q.x);
  return q.x > ${(4.8).toFixed(2)} ? 1.0 : smoothstep(${(4.8 - 2.6).toFixed(2)}, ${(4.8).toFixed(2)}, q.x);
}
vec4 lmap(vec2 xz) {
  float k = canonW(xz);
  vec4 c = texture2D(uCanon, muv(xz));
  if (k >= 1.0) return c;
  return mix(lmapW(wxz(xz)), c, k);
}
vec3 camPos() { vec3 d = cameraPosition - vReal; return vWorld + vec3(dot(d.xz, vAxes.xy), d.y, dot(d.xz, vAxes.zw)); }
#define FOGPOS vReal
#else
vec4 lmap(vec2 xz) { return lmapW(xz); }
vec3 camPos() { return cameraPosition; }
#define FOGPOS vWorld
#endif
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * .1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec3 tint(float w) { return mix(uCool, uWarm, clamp(w, 0.0, 1.0)); }
float slotDelta(float slot1) {
  float d = 0.0;
  for (int i = 0; i < ${FLICKER_SLOTS}; i++) if (abs(slot1 - float(i + 1)) < 0.5) d = uFlickD[i];
  return d;
}
// baked, wall-occluded flicker term for a floor-level point
#ifdef CANON
float flickFloor(vec2 xz) { float k = canonW(xz); if (k >= 1.0) return 0.0; vec2 f = texture2D(uFlickTex, muv(wxz(xz))).rg; return (1.0 - k) * f.r * slotDelta(f.g); }
#else
float flickFloor(vec2 xz) { vec2 f = texture2D(uFlickTex, muv(xz)).rg; return f.r * slotDelta(f.g); }
#endif
uniform vec4 uCut[${MAX_CUTS}];
uniform float uCutN;
// the shared floor and ceiling leave the service passages to their own surfaces
void cutPassages(vec2 xz) {
#ifndef CANON
  for (int i = 0; i < ${MAX_CUTS}; i++) {
    if (float(i) >= uCutN) break;
    vec4 r = uCut[i];
    if (xz.x > r.x && xz.x < r.z && xz.y > r.y && xz.y < r.w) discard;
  }
#endif
}
vec3 fog(vec3 col) {
  float d = length(FOGPOS - cameraPosition);
  float f = 1.0 - exp(-pow(d * uFogDensity, 2.0));
  return mix(col, uFogColor, f);
}
`;

// world position, or for a service passage the local frame plus the world position and axes
const CANON_DECL = /* glsl */ `
#ifdef CANON
varying vec3 vReal;
varying vec4 vAxes;
#endif
`;
const CANON_SET = /* glsl */ `
#ifdef CANON
  vReal = wp.xyz;
  vAxes = vec4(modelMatrix[0].x, modelMatrix[0].z, modelMatrix[2].x, modelMatrix[2].z);
  vWorld = transpose(mat3(modelMatrix)) * (wp.xyz - modelMatrix[3].xyz);
  vNormal = normalize(transpose(mat3(modelMatrix)) * (mat3(modelMatrix) * normal));
#else
  vWorld = wp.xyz;
  vNormal = normalize(mat3(modelMatrix) * normal);
#endif
`;

const VERT = /* glsl */ `
attribute float aLight;
attribute float aLight0;
attribute float aAO;
attribute float aWarm;
attribute vec2 aFlick;
attribute vec2 aMove;
uniform float uLightMix;
// creeping wall: (slide x, slide z, extension x, extension z) at the current progress
uniform vec4 uMove;
varying vec3 vWorld;
varying vec3 vNormal;
varying float vDirect;
varying float vAO;
varying float vWarm;
varying vec2 vFlick;
CANON_DECL
void main() {
  vec3 pos = position;
  if (aMove.x > 0.5) pos += vec3(uMove.x, 0.0, uMove.y) + vec3(uMove.z, 0.0, uMove.w) * aMove.y;
  vec4 wp = modelMatrix * vec4(pos, 1.0);
  CANON_VARYINGS
  vDirect = mix(aLight0, aLight, uLightMix);
  vAO = aAO;
  vWarm = aWarm;
  vFlick = aFlick;
  gl_Position = projectionMatrix * viewMatrix * wp;
}
`;

const PLAIN_VERT = /* glsl */ `
varying vec3 vWorld;
varying vec3 vNormal;
CANON_DECL
void main() {
  vec4 wp = modelMatrix * vec4(position, 1.0);
  CANON_VARYINGS
  gl_Position = projectionMatrix * viewMatrix * wp;
}
`;

const OUT = /* glsl */ `
  gl_FragColor = vec4(col, 1.0);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
`;

const expand = (v: string) => v.replace('CANON_DECL', CANON_DECL).replace('CANON_VARYINGS', CANON_SET);

function mat(u: Record<string, THREE.IUniform>, frag: string, vert = VERT): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({ uniforms: u, vertexShader: expand(vert), fragmentShader: frag });
}

/**
 * The same material, shaded in a service passage's local frame (see world/passage.ts). Uniform
 * objects are shared with the original, so global state (light, flicker, fades) still applies.
 */
export function canonical(m: THREE.ShaderMaterial, extra: Record<string, THREE.IUniform> = {}): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({ uniforms: { ...m.uniforms, ...extra }, vertexShader: m.vertexShader, fragmentShader: m.fragmentShader, defines: { CANON: '' } });
}

// ------------------------------------------------------------------ carpet
export function carpetMaterial(s: SharedUniforms, t: Textures) {
  return mat(
    { ...s, uMap: { value: t.carpet } },
    /* glsl */ `
${COMMON}
uniform sampler2D uMap;
varying vec3 vNormal;
void main() {
  vec3 p = vWorld;
  cutPassages(p.xz);
  vec4 L = lmap(p.xz);
  // loop pile at three scales so neither the 0.4 m tile nor one noise reads as a pattern
  vec3 c = texture2D(uMap, p.xz / 0.4).rgb;
  vec2 q = mat2(0.8, -0.6, 0.6, 0.8) * p.xz;
  c = mix(c, texture2D(uMap, q / 0.57 + 0.31).rgb, 0.4);
  float fine = texture2D(uMap, p.zx / 0.13 + 0.7).g;
  c *= 0.93 + 0.14 * fine / max(0.25, dot(c, vec3(0.333)));
  // broadloom laid in 3.66 m strips; neighbouring strips run with opposite pile direction,
  // so they shade differently with the viewing angle, with a faint seam between them
#ifdef CANON
  // a passage's carpet is laid with a strip centred on lane B (not a seam down its middle)
  float sz = (p.z + 1.83) / 3.66;
#else
  float sz = p.z / 3.66;
#endif
  float strip = floor(sz);
  float dir = mod(strip, 2.0) < 1.0 ? 1.0 : -1.0;
  vec2 view = normalize(camPos().xz - p.xz + 1e-4);
  c *= 1.0 + 0.035 * dir * view.x + 0.03 * (hash12(vec2(strip, 3.0)) - 0.5);
  float sd = min(fract(sz), 1.0 - fract(sz)) * 3.66;
  c *= 1.0 - 0.07 * (1.0 - smoothstep(0.0, 0.008, sd));
  vec3 m = texture2D(uMacro, p.xz / 11.0).rgb;
  vec3 m2 = texture2D(uMacro, p.xz / 29.0 + 0.5).rgb;
  vec3 m3 = texture2D(uMacro, p.xz / 53.0 + 0.2).rgb;
  // worn, flattened traffic areas: a little lighter and greyer
  float wear = smoothstep(0.45, 0.75, m3.r);
  c = mix(c, c * vec3(1.05, 1.03, 1.04), wear * 0.6);
  // damp, matted patches: slightly darker, never glossy
  float damp = smoothstep(0.62, 0.8, m.r) * 0.45 + smoothstep(0.64, 0.84, m2.g) * 0.35;
  c *= (1.0 - 0.16 * damp) * (0.94 + 0.12 * m.b);
  float ao = mix(0.45, 1.0, smoothstep(0.0, 0.6, L.b));
  float E = uKD * L.r + uKB * L.g + 0.03 + uKD * flickFloor(p.xz);
  vec3 col = fog(c * tint(L.a) * E * ao);
${OUT}
}`,
    PLAIN_VERT,
  );
}

// ------------------------------------------------------------------ wallpaper / baseboard / pillar
export function wallMaterial(s: SharedUniforms, t: Textures, flat: THREE.Color | null = null, move: { value: THREE.Vector4 } = { value: new THREE.Vector4() }) {
  return mat(
    { ...s, uMap: { value: t.wall }, uFlat: { value: flat ?? new THREE.Color(0, 0, 0) }, uUseFlat: { value: flat ? 1 : 0 }, uMove: move },
    /* glsl */ `
${COMMON}
uniform sampler2D uMap;
uniform vec3 uFlat;
uniform float uUseFlat;
varying vec3 vNormal;
varying float vDirect;
varying float vAO;
varying float vWarm;
varying vec2 vFlick;
void main() {
  vec3 p = vWorld;
  vec3 n = normalize(vNormal);
  bool xFacing = abs(n.x) > 0.5;
  float along = xFacing ? p.z : p.x;
  float perp = xFacing ? p.x : p.z;
  vec2 uv = vec2(along, p.y);
  if (abs(n.y) > 0.6) uv = p.xz;
  vec3 m = texture2D(uMacro, vec2(along, p.y * 1.3) / 6.0).rgb;
  vec3 m2 = texture2D(uMacro, vec2(along * 0.37 + p.y * 0.11, p.y) / 3.3 + 0.21).rgb;
  vec3 c;
  if (uUseFlat > 0.5) {
    c = uFlat * (0.95 + 0.08 * m.b);
    c *= mix(0.85, 1.0, smoothstep(0.0, 0.08, p.y)); // scuffed lower edge
  } else {
    // print offset per wall, so neighbouring walls are not in perfect registration
    float wallKey = hash12(vec2(floor(perp * 2.0), xFacing ? 1.0 : 2.0));
    c = texture2D(uMap, uv / 0.5 + vec2(wallKey, wallKey * 3.1)).rgb;
    // 0.53 m rolls: each drop from a slightly different batch / fade
    float roll = floor(along / 0.53 + wallKey);
    float rh = hash12(vec2(roll, floor(perp * 2.0) + 7.0));
    c *= 0.972 + 0.056 * rh;
    c = mix(c, c * vec3(1.02, 1.0, 0.93), step(0.82, rh) * 0.7);
    // butt seams: dark hairline with a faintly lifted, lighter edge beside it
    float fr = fract(along / 0.53 + wallKey);
    float sd = min(fr, 1.0 - fr) * 0.53;
    c *= 1.0 - 0.07 * (1.0 - smoothstep(0.0006, 0.0018, sd));
    c *= 1.0 + 0.025 * (1.0 - smoothstep(0.002, 0.005, sd)) * smoothstep(0.0012, 0.002, sd);
    // broad, uneven fading and yellowing toward the ceiling
    c *= 0.95 + 0.1 * m.r;
    c = mix(c, c * vec3(1.0, 0.95, 0.8), smoothstep(1.6, 2.7, p.y) * 0.18 * (0.5 + m.g));
    // occasional faint tide mark
    float stain = smoothstep(0.76, 0.9, m2.r) * smoothstep(1.7, 2.65, p.y + 0.5 * m2.g);
    c = mix(c, c * vec3(0.88, 0.82, 0.66), stain * 0.35);
    // grime and scuffs just above the baseboard
    c *= mix(0.84, 1.0, smoothstep(0.08, 0.45, p.y + 0.18 * (m.g - 0.5)));
  }
  vec4 L = lmap(p.xz + n.xz * 0.35);
  float fl = vFlick.x * slotDelta(vFlick.y);
  // mild compression of the scallops each tube throws on nearby walls (diffuser + bounce soften them in reality)
  float E = uKW * 0.72 * pow(max(vDirect + fl, 0.0), 0.82) + uKB * L.g * (0.8 + 0.3 * p.y / CEIL) + 0.03;
  float ao = mix(0.7, 1.0, smoothstep(0.0, 0.4, p.y)) * mix(0.78, 1.0, smoothstep(0.0, 0.35, CEIL - p.y));
  // inside corners and T-junctions
  ao *= mix(0.55, 1.0, smoothstep(0.0, 0.5, vAO));
  // the ceiling grid's wall angle leaves a thin shadow line at the top of every wall
  ao *= mix(0.62, 1.0, smoothstep(0.006, 0.02, CEIL - p.y));
  vec3 col = fog(c * tint(mix(vWarm, L.a, 0.3)) * E * ao);
${OUT}
}`,
  );
}

// ------------------------------------------------------------------ acoustic ceiling
export function ceilingMaterial(s: SharedUniforms, t: Textures, mask: THREE.Texture) {
  return mat(
    { ...s, uMap: { value: t.ceiling }, uMask: { value: mask } },
    /* glsl */ `
${COMMON}
uniform sampler2D uMap;
uniform sampler2D uMask;
varying vec3 vNormal;
void main() {
  vec3 p = vWorld;
  cutPassages(p.xz);
#ifdef CANON
  // a passage's grid is laid from its lane centrelines, so its troffers sit between the bars
  vec2 uv = (p.xz + vec2(0.0, 0.3)) / 0.6;
#else
  vec2 uv = p.xz / 0.6;
#endif
  vec2 id = floor(uv);
  // tiles replaced by a recessed troffer are open (the T-bar edge stays)
  vec2 fr = fract(uv);
  float bar = min(min(fr.x, 1.0 - fr.x), min(fr.y, 1.0 - fr.y));
  if (texture2D(uMask, (id + 84.0 + 0.5) / 168.0).r > 0.5 && bar > 0.0) discard;
  vec2 f = fract(uv);
  float h = hash12(id);
  // rotate the fissure pattern per tile so the ceiling does not read as one repeated print
  vec2 g = f;
  if (h > 0.5) g = g.yx;
  if (fract(h * 7.0) > 0.5) g.x = 1.0 - g.x;
  vec3 c = textureGrad(uMap, g, dFdx(uv), dFdy(uv)).rgb;
  float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
  vec4 L = lmap(p.xz);
  if (edge > 0.03) {
    // replaced / older tiles
    c *= 0.92 + 0.1 * fract(h * 13.7);
    c = mix(c, c * vec3(1.0, 0.95, 0.82), step(0.9, fract(h * 31.0)) * 0.6);
    // tiles beside the fixtures yellow with heat
    c = mix(c, c * vec3(1.0, 0.93, 0.75), smoothstep(0.1, 0.25, L.r) * 0.35);
    float hs = hash12(id + 17.0);
    // a few tiles sitting slightly off their grid: dark gap along one edge
    if (hs < 0.02) {
      float e1 = fract(hs * 97.0) > 0.5 ? f.x : f.y;
      c *= mix(0.55, 1.0, smoothstep(0.03, 0.06, e1)) * (0.94 + 0.06 * e1);
    }
    // rare, faint water mark
    if (hs > 0.988) {
      vec2 sc = vec2(hash12(id + 3.0), hash12(id + 5.0)) * 0.5 + 0.25;
      float wob = texture2D(uMacro, f * 0.45 + id * 0.137).g;
      float dd = length((f - sc) * vec2(1.0, 0.8)) + 0.45 * (wob - 0.5);
      c = mix(c, c * vec3(0.9, 0.83, 0.66), smoothstep(0.3, 0.18, dd) * 0.3 + smoothstep(0.05, 0.0, abs(dd - 0.26)) * 0.15);
    }
    c *= 0.97 + 0.03 * smoothstep(0.0, 0.25, edge);
  }
  float ao = mix(0.55, 1.0, smoothstep(0.0, 0.5, L.b));
  float E = (uKB * 0.68 * L.g + uKD * 0.065 * L.r + 0.022 + uKD * 0.065 * flickFloor(p.xz)) * ao;
  vec3 col = fog(c * tint(L.a) * E);
${OUT}
}`,
    PLAIN_VERT,
  );
}

// ------------------------------------------------------------------ troffer lens (instanced)
export function trofferMaterial(s: SharedUniforms, t: Textures) {
  const flickGain = { value: new Float32Array(FLICKER_SLOTS).fill(1) };
  const m = new THREE.ShaderMaterial({
    uniforms: { ...s, uMap: { value: t.troffer }, uEmit: { value: 4.3 }, uGain: flickGain },
    vertexShader: /* glsl */ `
attribute float aIntensity;
attribute float aIntensity0;
uniform float uLightMix;
attribute float aSlot;
attribute float aTubeWarm;
varying vec3 vWorld;
varying vec2 vUv;
varying float vI;
varying float vSlot;
varying float vTW;
#ifdef CANON
varying vec3 vReal;
varying vec4 vAxes;
#endif
void main() {
  vec4 wp = modelMatrix * instanceMatrix * vec4(position, 1.0);
#ifdef CANON
  vReal = wp.xyz;
  vAxes = vec4(modelMatrix[0].x, modelMatrix[0].z, modelMatrix[2].x, modelMatrix[2].z);
  vWorld = transpose(mat3(modelMatrix)) * (wp.xyz - modelMatrix[3].xyz);
#else
  vWorld = wp.xyz;
#endif
  vUv = uv;
  vI = mix(aIntensity0, aIntensity, uLightMix);
  vSlot = aSlot;
  vTW = aTubeWarm;
  gl_Position = projectionMatrix * viewMatrix * wp;
}`,
    fragmentShader: /* glsl */ `
${COMMON}
uniform sampler2D uMap;
uniform float uEmit;
uniform float uGain[${FLICKER_SLOTS}];
varying vec2 vUv;
varying float vI;
varying float vSlot;
varying float vTW;
void main() {
  vec3 tex = texture2D(uMap, vUv).rgb;
  float g = 1.0;
  for (int i = 0; i < ${FLICKER_SLOTS}; i++) if (abs(vSlot - float(i)) < 0.5) g = uGain[i];
  float frame = step(tex.g, 0.62);
  vec4 L = lmap(vWorld.xz);
  vec3 col;
  if (vI <= 0.0) {
    col = tex * vec3(0.55, 0.55, 0.52) * (uKB * L.g + 0.004);
  } else {
    // older tubes are warmer and slightly darkened toward the tube ends
    vec3 lens = mix(vec3(0.98, 1.0, 0.93), vec3(1.0, 0.9, 0.72), vTW);
    float ends = mix(1.0, 0.85 + 0.15 * smoothstep(0.0, 0.18, min(vUv.y, 1.0 - vUv.y)), vTW);
    col = mix(tex * lens * uEmit * vI * g * ends, tex * (uKB * L.g * 1.4 + 0.15 * g), frame);
  }
  col = fog(col);
${OUT}
}`,
  });
  return { material: m, gains: flickGain.value };
}

// ------------------------------------------------------------------ troffer housing (inner steel sides)
export function housingMaterial(s: SharedUniforms) {
  return mat(
    { ...s },
    /* glsl */ `
${COMMON}
varying vec3 vNormal;
void main() {
  vec3 p = vWorld;
  vec4 L = lmap(p.xz);
  // painted steel, lit by the lens right above it: brighter toward the lens
  float up = clamp((p.y - CEIL) / 0.06, 0.0, 1.0);
  float E = uKB * L.g * 0.9 + uKD * L.r * (0.25 + 0.9 * up) + 0.02;
  vec3 col = fog(vec3(0.62, 0.6, 0.55) * tint(L.a) * E);
${OUT}
}`,
    PLAIN_VERT,
  );
}

// ------------------------------------------------------------------ floor-hole pit
export function pitMaterial(s: SharedUniforms) {
  return mat(
    { ...s },
    /* glsl */ `
${COMMON}
varying vec3 vNormal;
void main() {
  vec3 p = vWorld;
  vec4 L = lmap(p.xz);
  float depth = -p.y;
  float n = texture2D(uMacro, p.xz * 1.7 + p.y * 0.8).r;
  // torn carpet lip, then subfloor and darkness
  vec3 c = depth < 0.03 ? vec3(0.3, 0.24, 0.15) : depth < 0.09 ? vec3(0.2, 0.19, 0.17) : vec3(0.09, 0.085, 0.08) * (0.7 + 0.6 * n);
  float E = (uKD * L.r + uKB * L.g) * exp(-depth * 3.2) * 0.45;
  vec3 col = fog(c * tint(L.a) * E);
${OUT}
}`,
    PLAIN_VERT,
  );
}
