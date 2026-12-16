// Procedural surface textures, drawn per pixel at startup.
// All patterns are original: a faded striped wallpaper with a small repeating motif,
// a tight loop-pile carpet, fissured acoustic ceiling tiles and prismatic light lenses.
import * as THREE from 'three';
import { fbmTile, hash2, tileNoise } from './rng';

type PixelFn = (x: number, y: number) => [number, number, number];

function makeCanvasTexture(w: number, h: number, fn: PixelFn, srgb = true): THREE.CanvasTexture {
  const cv = document.createElement('canvas');
  cv.width = w;
  cv.height = h;
  const ctx = cv.getContext('2d')!;
  const img = ctx.createImageData(w, h);
  const d = img.data;
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const [r, g, b] = fn(x, y);
      const i = (y * w + x) * 4;
      d[i] = clamp255(r);
      d[i + 1] = clamp255(g);
      d[i + 2] = clamp255(b);
      d[i + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
  const tex = new THREE.CanvasTexture(cv);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.colorSpace = srgb ? THREE.SRGBColorSpace : THREE.NoColorSpace;
  tex.generateMipmaps = true;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.magFilter = THREE.LinearFilter;
  tex.anisotropy = 8;
  tex.needsUpdate = true;
  return tex;
}

const clamp255 = (v: number) => (v < 0 ? 0 : v > 255 ? 255 : v | 0);
const smooth = (a: number, b: number, x: number) => {
  const t = Math.min(1, Math.max(0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
};

/**
 * Wallpaper: one tile = 0.5 m x 0.5 m.
 * Six vertical bands per tile; alternate bands carry a narrow chain of small
 * pointed ovals. Very low contrast, so at a distance it reads as faint striping.
 */
export function wallpaperTexture(): THREE.CanvasTexture {
  const S = 512;
  const bands = 6;
  const bw = S / bands;
  const base: [number, number, number] = [200, 186, 136];
  return makeCanvasTexture(S, S, (x, y) => {
    const u = x / S, v = y / S;
    const band = Math.floor(x / bw);
    const bx = (x % bw) / bw; // 0..1 across band
    let k = 1.0;
    // alternating band tone + thin separating lines
    k *= band % 2 === 0 ? 1.0 : 0.975;
    const edge = Math.min(bx, 1 - bx) * bw;
    k *= 1 - 0.05 * (1 - smooth(0.6, 2.2, edge));
    // motif: chain of pointed ovals in the lighter bands
    if (band % 2 === 0) {
      const rep = S / 12; // 12 motifs per tile vertically (~4 cm)
      const cy = ((y + (band % 4 === 0 ? 0 : rep / 2)) % rep) / rep - 0.5; // -0.5..0.5
      const cx = bx - 0.5;
      // pointed oval (vesica-like): |x| < w(y)
      const halfH = 0.36;
      const t = Math.abs(cy) / halfH;
      if (t < 1) {
        const wv = 0.12 * Math.sqrt(1 - t * t) * (1 - 0.35 * t);
        const dd = Math.abs(cx) - wv;
        // outline + faint fill
        const outline = 1 - smooth(0.0, 0.035, Math.abs(dd));
        const fill = dd < 0 ? 1 : 0;
        k *= 1 - 0.045 * outline - 0.015 * fill;
      }
      // tiny dot between ovals
      const dy = Math.abs(Math.abs(cy) - 0.5) * rep, dx = Math.abs(cx) * bw;
      const dot = 1 - smooth(1.2, 2.6, Math.hypot(dx, dy));
      k *= 1 - 0.05 * dot;
    } else {
      // dark bands: fine vertical pin-stripe pair
      const s1 = 1 - smooth(0.4, 1.4, Math.abs(bx - 0.3) * bw);
      const s2 = 1 - smooth(0.4, 1.4, Math.abs(bx - 0.7) * bw);
      k *= 1 - 0.035 * (s1 + s2);
    }
    // paper fibre and print unevenness
    const fib = fbmTile(u, v, 64, 3, 11) - 0.5;
    const blot = fbmTile(u, v, 4, 3, 12) - 0.5;
    k *= 1 + 0.05 * fib + 0.05 * blot;
    const warm = 1 + 0.03 * blot;
    return [base[0] * k * warm, base[1] * k, base[2] * k * (2 - warm)];
  });
}

/**
 * Carpet: one tile = 0.4 m. Tight loop pile: staggered rows of small elongated loops,
 * multi-tone fibre flecks, brownish beige.
 */
export function carpetTexture(): THREE.CanvasTexture {
  const S = 512;
  const rows = 64; // loops per tile vertically (~6 mm)
  const cols = 80;
  return makeCanvasTexture(S, S, (x, y) => {
    const u = x / S, v = y / S;
    const ry = v * rows;
    const row = Math.floor(ry);
    const off = row % 2 === 0 ? 0 : 0.5;
    const rx = u * cols + off;
    const col = Math.floor(rx);
    const fx = rx - col - 0.5, fy = ry - row - 0.5;
    // each loop: rounded bump, lighter top, dark gaps between loops
    const dist = Math.hypot(fx * 1.25, fy * 1.6);
    const loop = 1 - smooth(0.25, 0.62, dist);
    const h = hash2(((col % cols) + cols) % cols, row % rows, 3);
    const fleck = h < 0.08 ? 0.78 : h > 0.93 ? 1.18 : 1.0;
    const fiber = fbmTile(u, v, 128, 2, 21) - 0.5;
    const mottle = fbmTile(u, v, 4, 3, 22) - 0.5;
    const k = (0.62 + 0.48 * loop) * fleck * (1 + 0.22 * fiber + 0.12 * mottle);
    // brown-beige base with slightly greyer flecks
    const grey = h > 0.5 && h < 0.56 ? 1 : 0;
    const r = 138 - grey * 10, g = 120 - grey * 4, b = 88 + grey * 6;
    return [r * k, g * k, b * k];
  });
}

/**
 * Acoustic ceiling tile, one tile = 0.6 m incl. half of the T-bar on each edge.
 * Fissured mineral-fibre surface with pinholes.
 */
export function ceilingTexture(): THREE.CanvasTexture {
  const S = 512;
  const bar = 11; // px of T-bar (≈ 13 mm at each edge → 25 mm bar)
  // pre-generate fissure "worms"
  const fis = new Float32Array(S * S);
  let seed = 7;
  const rnd = () => ((seed = (seed * 16807) % 2147483647) / 2147483647);
  for (let n = 0; n < 700; n++) {
    let x = rnd() * S, y = rnd() * S, a = rnd() * Math.PI * 2;
    const len = 4 + rnd() * 12;
    for (let s = 0; s < len; s++) {
      a += (rnd() - 0.5) * 0.9;
      x += Math.cos(a);
      y += Math.sin(a);
      const xi = ((Math.round(x) % S) + S) % S, yi = ((Math.round(y) % S) + S) % S;
      fis[yi * S + xi] = Math.max(fis[yi * S + xi], 0.5 + rnd() * 0.5);
    }
  }
  return makeCanvasTexture(S, S, (x, y) => {
    const u = x / S, v = y / S;
    const ex = Math.min(x, S - 1 - x), ey = Math.min(y, S - 1 - y);
    const e = Math.min(ex, ey);
    if (e < bar) {
      // painted steel T-bar, slightly warmer/darker than tile; thin shadow line at tile edge
      const shade = e > bar - 2.5 ? 0.62 : 0.96 + 0.02 * Math.sin(e);
      return [228 * shade, 222 * shade, 205 * shade];
    }
    let k = 1;
    k *= 1 - 0.16 * fis[y * S + x];
    const pin = hash2(x, y, 5) < 0.012 ? 0.75 : 1;
    k *= pin;
    k *= 1 + 0.05 * (fbmTile(u, v, 32, 3, 31) - 0.5);
    // bevel: slightly darker band right inside the bar
    k *= 0.9 + 0.1 * smooth(bar, bar + 7, e);
    return [218 * k, 208 * k, 178 * k];
  });
}

/** Troffer lens (0.6 x 1.2 m): steel frame, prismatic acrylic, two lamp lines behind it. */
export function trofferTexture(): THREE.CanvasTexture {
  const W = 128, H = 256;
  return makeCanvasTexture(W, H, (x, y) => {
    const u = (x + 0.5) / W, v = (y + 0.5) / H;
    const fx = Math.min(x, W - 1 - x), fy = Math.min(y, H - 1 - y);
    const f = Math.min(fx, fy);
    if (f < 5) return [150, 148, 140]; // frame (stays dim; multiplied by emission scale)
    if (f < 6.5) return [70, 68, 62];
    // lamp lines
    const l1 = Math.exp(-Math.pow((u - 0.33) / 0.09, 2));
    const l2 = Math.exp(-Math.pow((u - 0.67) / 0.09, 2));
    const ends = smooth(0.0, 0.12, Math.min(v, 1 - v));
    const prism = (x + y) % 4 < 2 !== (x - y + 400) % 4 < 2 ? 0.96 : 1.0;
    const k = (0.86 + 0.14 * (l1 + l2) * ends) * prism * (0.9 + 0.1 * ends);
    return [255 * k, 252 * k, 236 * k];
  });
}

/**
 * Low-frequency tileable noise, 256 px, used in world space (several metres per tile)
 * for ageing, damp patches and per-area tint variation. R,G,B = three independent fields.
 */
export function macroNoiseTexture(): THREE.CanvasTexture {
  const S = 256;
  return makeCanvasTexture(
    S,
    S,
    (x, y) => {
      const u = x / S, v = y / S;
      return [
        fbmTile(u, v, 4, 4, 41) * 255,
        fbmTile(u, v, 6, 4, 42) * 255,
        (0.5 + 0.5 * (tileNoise(u * 24, v * 24, 24, 43) - 0.5) + 0.5 * (fbmTile(u, v, 3, 3, 44) - 0.5)) * 255,
      ];
    },
    false,
  );
}
