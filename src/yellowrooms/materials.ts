// Surface shaders. All surfaces read the baked light map (world XZ) and the per-vertex
// direct light on walls; a few flickering fixtures add a small dynamic term.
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
}

export interface SharedUniforms {
  uLight: { value: THREE.Texture };
  uMacro: { value: THREE.Texture };
  uFlick: { value: THREE.Vector4[] };
  uFogColor: { value: THREE.Color };
  uFogDensity: { value: number };
  uKD: { value: number };
  uKB: { value: number };
  uKW: { value: number };
  uTint: { value: THREE.Color };
}

export function sharedUniforms(t: Textures): SharedUniforms {
  return {
    uLight: { value: t.light },
    uMacro: { value: t.macro },
    uFlick: { value: Array.from({ length: FLICKER_SLOTS }, () => new THREE.Vector4(0, 0, 0, 0)) },
    uFogColor: { value: new THREE.Color(0.62, 0.55, 0.33) },
    uFogDensity: { value: 0.011 },
    uKD: { value: 6.0 }, // floor direct
    uKB: { value: 2.6 }, // bounce
    uKW: { value: 7.5 }, // wall direct
    uTint: { value: new THREE.Color(1.0, 0.93, 0.76) }, // aged fluorescent: pale yellowish white
  };
}

const COMMON = /* glsl */ `
uniform sampler2D uLight;
uniform sampler2D uMacro;
uniform vec4 uFlick[${FLICKER_SLOTS}];
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uKD;
uniform float uKB;
uniform float uKW;
uniform vec3 uTint;
varying vec3 vWorld;
const float CEIL = ${CEIL.toFixed(3)};
const float HALFW = ${HALF.toFixed(1)};
vec3 lmap(vec2 xz) { return texture2D(uLight, (xz + HALFW) / (2.0 * HALFW)).rgb; }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * .1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
// dynamic part of flickering fixtures (baked at nominal brightness; this adds the deviation)
float flick(vec3 p, vec3 n) {
  float s = 0.0;
  for (int i = 0; i < ${FLICKER_SLOTS}; i++) {
    vec4 f = uFlick[i];
    if (f.z == 0.0) continue;
    vec3 d = vec3(f.x, CEIL - 0.01, f.y) - p;
    float r2 = dot(d, d) + 0.15;
    if (r2 > 60.0) continue;
    float rr = sqrt(r2);
    float cr = max(dot(n, d) / rr, 0.0);
    float ce = pow(max(d.y / rr, 0.0), 0.8);
    s += f.z * ce * cr / r2 * (1.0 - r2 / 60.0);
  }
  return s;
}
vec3 fog(vec3 col) {
  float d = length(vWorld - cameraPosition);
  float f = 1.0 - exp(-pow(d * uFogDensity, 2.0));
  return mix(col, uFogColor, f);
}
`;

const VERT = /* glsl */ `
attribute float aLight;
varying vec3 vWorld;
varying vec3 vNormal;
varying float vDirect;
void main() {
  vec4 wp = modelMatrix * vec4(position, 1.0);
  vWorld = wp.xyz;
  vNormal = normalize(mat3(modelMatrix) * normal);
  vDirect = aLight;
  gl_Position = projectionMatrix * viewMatrix * wp;
}
`;

const OUT = /* glsl */ `
  gl_FragColor = vec4(col, 1.0);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
`;

function mat(u: Record<string, THREE.IUniform>, frag: string, vert = VERT): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({ uniforms: u, vertexShader: vert, fragmentShader: frag });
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
  vec3 L = lmap(p.xz);
  vec3 c = texture2D(uMap, p.xz / 0.4).rgb;
  vec2 q = mat2(0.8, -0.6, 0.6, 0.8) * p.xz;
  c = mix(c, texture2D(uMap, q / 0.57 + 0.31).rgb, 0.4);
  vec3 m = texture2D(uMacro, p.xz / 11.0).rgb;
  vec3 m2 = texture2D(uMacro, p.xz / 29.0 + 0.5).rgb;
  // damp, matted areas: darker, no shine
  float damp = smoothstep(0.58, 0.78, m.r) * 0.6 + smoothstep(0.6, 0.82, m2.g) * 0.45;
  c *= (1.0 - 0.2 * damp) * (0.93 + 0.14 * m.b);
  c = mix(c, c * vec3(0.95, 0.93, 0.98), smoothstep(0.4, 0.7, m2.b) * 0.5);
  float ao = mix(0.5, 1.0, smoothstep(0.0, 0.55, L.b));
  float E = uKD * L.r + uKB * L.g + 0.03 + uKD * flick(p, vec3(0.0, 1.0, 0.0));
  vec3 col = fog(c * uTint * E * ao);
${OUT}
}`,
  );
}

// ------------------------------------------------------------------ wallpaper / baseboard / pillar
export function wallMaterial(s: SharedUniforms, t: Textures, flat: THREE.Color | null = null) {
  return mat(
    { ...s, uMap: { value: t.wall }, uFlat: { value: flat ?? new THREE.Color(0, 0, 0) }, uUseFlat: { value: flat ? 1 : 0 } },
    /* glsl */ `
${COMMON}
uniform sampler2D uMap;
uniform vec3 uFlat;
uniform float uUseFlat;
varying vec3 vNormal;
varying float vDirect;
void main() {
  vec3 p = vWorld;
  vec3 n = normalize(vNormal);
  float along = abs(n.x) > 0.5 ? p.z : p.x;
  vec2 uv = vec2(along, p.y);
  if (abs(n.y) > 0.6) uv = p.xz;
  vec3 c;
  vec3 m = texture2D(uMacro, vec2(along, p.y * 1.3) / 6.0).rgb;
  vec3 m2 = texture2D(uMacro, vec2(along * 0.37 + p.y * 0.11, p.y) / 3.3 + 0.21).rgb;
  if (uUseFlat > 0.5) {
    c = uFlat * (0.95 + 0.08 * m.b);
  } else {
    c = texture2D(uMap, uv / 0.5).rgb;
    // faded, uneven paper: broad tone drift, sun-faded panels, faint seams every 0.53 m roll
    c *= 0.94 + 0.12 * m.r;
    c = mix(c, c * vec3(1.03, 1.0, 0.9), smoothstep(0.45, 0.7, m.g) * 0.6);
    float seam = 1.0 - smoothstep(0.0, 0.004, abs(fract(along / 0.53) - 0.5) - 0.497);
    c *= 1.0 - 0.05 * seam;
    // water marks drifting down from the ceiling, very restrained
    float stain = smoothstep(0.7, 0.86, m2.r) * smoothstep(1.4, 2.6, p.y + 0.5 * m2.g);
    c = mix(c, c * vec3(0.86, 0.79, 0.62), stain * 0.55);
    // scuffing near the floor
    c *= mix(0.86, 1.0, smoothstep(0.08, 0.55, p.y + 0.2 * (m.g - 0.5)));
  }
  vec3 L = lmap(p.xz + n.xz * 0.35);
  float E = uKW * vDirect + uKB * L.g * (0.82 + 0.3 * p.y / CEIL) + 0.03 + uKW * flick(p, n);
  float ao = mix(0.72, 1.0, smoothstep(0.0, 0.4, p.y)) * mix(0.8, 1.0, smoothstep(0.0, 0.35, CEIL - p.y));
  ao *= mix(0.78, 1.0, smoothstep(0.06, 0.33, L.b));
  vec3 col = fog(c * uTint * E * ao);
${OUT}
}`,
  );
}

// ------------------------------------------------------------------ acoustic ceiling
export function ceilingMaterial(s: SharedUniforms, t: Textures) {
  return mat(
    { ...s, uMap: { value: t.ceiling } },
    /* glsl */ `
${COMMON}
uniform sampler2D uMap;
varying vec3 vNormal;
void main() {
  vec3 p = vWorld;
  vec2 uv = p.xz / 0.6;
  vec2 id = floor(uv);
  // rotate the fissure pattern per tile so the ceiling does not read as one repeated print
  vec2 f = fract(uv);
  float h = hash12(id);
  if (h > 0.5) f = f.yx;
  if (fract(h * 7.0) > 0.5) f.x = 1.0 - f.x;
  vec3 c = textureGrad(uMap, f, dFdx(uv), dFdy(uv)).rgb;
  float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
  bool isTile = edge > 0.03;
  // per-tile tone (replaced / older tiles), a few stained ones
  if (isTile) {
    c *= 0.93 + 0.09 * fract(h * 13.7);
    float hs = hash12(id + 17.0);
    if (hs < 0.014) {
      vec2 sc = vec2(hash12(id + 3.0), hash12(id + 5.0)) * 0.5 + 0.25;
      float wob = texture2D(uMacro, f * 0.45 + id * 0.137).g;
      float dd = length((f - sc) * vec2(1.0, 0.8)) + 0.45 * (wob - 0.5);
      float blot = smoothstep(0.3, 0.18, dd);
      float rim = smoothstep(0.05, 0.0, abs(dd - 0.26)) * 0.6;
      c = mix(c, c * vec3(0.88, 0.8, 0.62), blot * 0.35 + rim * 0.25);
    }
    // slight sag shading toward the middle of each tile
    c *= 0.97 + 0.03 * smoothstep(0.0, 0.25, edge);
  }
  vec3 L = lmap(p.xz);
  float ao = mix(0.62, 1.0, smoothstep(0.0, 0.45, L.b));
  float E = (uKB * 0.82 * L.g + uKD * 0.09 * L.r + 0.022) * ao + uKD * 0.12 * flick(p - vec3(0.0, 1.0, 0.0), vec3(0.0, 1.0, 0.0));
  vec3 col = fog(c * uTint * E);
${OUT}
}`,
  );
}

// ------------------------------------------------------------------ troffer lens (instanced)
export function trofferMaterial(s: SharedUniforms, t: Textures) {
  const flickGain = { value: new Float32Array(FLICKER_SLOTS).fill(1) };
  const m = new THREE.ShaderMaterial({
    uniforms: { ...s, uMap: { value: t.troffer }, uEmit: { value: 5.2 }, uGain: flickGain },
    vertexShader: /* glsl */ `
attribute float aIntensity;
attribute float aSlot;
varying vec3 vWorld;
varying vec2 vUv;
varying float vI;
varying float vSlot;
void main() {
  vec4 wp = modelMatrix * instanceMatrix * vec4(position, 1.0);
  vWorld = wp.xyz;
  vUv = uv;
  vI = aIntensity;
  vSlot = aSlot;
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
void main() {
  vec3 tex = texture2D(uMap, vUv).rgb;
  float g = 1.0;
  for (int i = 0; i < ${FLICKER_SLOTS}; i++) if (abs(vSlot - float(i)) < 0.5) g = uGain[i];
  float frame = step(tex.g, 0.62);
  vec3 L = lmap(vWorld.xz);
  vec3 col;
  if (vI <= 0.0) {
    col = tex * vec3(0.55, 0.55, 0.52) * (uKB * L.g + 0.004);
  } else {
    // slightly warm, slightly green-white old tubes
    vec3 tint = mix(vec3(1.0, 0.97, 0.86), vec3(1.0, 0.99, 0.92), vI);
    col = mix(tex * tint * uEmit * vI * g, tex * (uKB * L.g * 1.4 + 0.15 * g), frame);
  }
  col = fog(col);
${OUT}
}`,
  });
  return { material: m, gains: flickGain.value };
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
  vec3 L = lmap(p.xz);
  float depth = -p.y;
  float n = texture2D(uMacro, p.xz * 1.7 + p.y * 0.8).r;
  // torn carpet lip, then subfloor and darkness
  vec3 c = depth < 0.03 ? vec3(0.3, 0.24, 0.15) : depth < 0.09 ? vec3(0.2, 0.19, 0.17) : vec3(0.09, 0.085, 0.08) * (0.7 + 0.6 * n);
  float E = (uKD * L.r + uKB * L.g) * exp(-depth * 3.2) * 0.45;
  vec3 col = fog(c * uTint * E);
${OUT}
}`,
  );
}
