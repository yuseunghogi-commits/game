// Thin canvas layer over the pure renderer: caching and integer-scale painting.
import { SIZE, } from "./pen.js";
import { renderSword } from "./render.js";

const cache = new Map();

function bitmap(sprite, silhouette) {
  const c = document.createElement("canvas");
  c.width = c.height = SIZE;
  const g = c.getContext("2d"), img = g.createImageData(SIZE, SIZE);
  const colours = sprite.palette.map(h => h && [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16)));
  sprite.pixels.forEach((v, i) => {
    if (!v) return;
    const [r, gr, b] = silhouette || colours[v];
    img.data.set([r, gr, b, 255], i * 4);
  });
  g.putImageData(img, 0, 0);
  return c;
}

export function sprite(family, art, level) {
  const key = `${family}:${level}`;
  let s = cache.get(key);
  if (!s) {
    s = renderSword({ id: family, art }, level);
    s.canvas = bitmap(s);
    cache.set(key, s);
  }
  return s;
}

const shadows = new Map();
function shadow(family, art, level) {
  const key = `${family}:${level}`;
  if (!shadows.has(key)) shadows.set(key, bitmap(sprite(family, art, level), [58, 50, 84]));
  return shadows.get(key);
}

// A profile picture: the whole sword, centred, small enough for the rounded corners not to cut its tips.
export function portrait(canvas, family, art, level, css) {
  const { pixels, canvas: whole } = sprite(family, art, level), dpr = window.devicePixelRatio || 1, size = Math.round(css * dpr);
  let x0 = SIZE, y0 = SIZE, x1 = 0, y1 = 0;
  pixels.forEach((v, i) => { if (v) { const x = i % SIZE, y = Math.floor(i / SIZE); x0 = Math.min(x0, x); x1 = Math.max(x1, x + 1); y0 = Math.min(y0, y); y1 = Math.max(y1, y + 1); } });
  const fit = size * 0.78 / Math.max(36, x1 - x0, y1 - y0), scale = fit >= 3 ? Math.floor(fit) : fit;   // 36: a young sword stays small
  // Between whole numbers, enlarge first and then shrink smoothly, so that no pixel row gets lost.
  const big = document.createElement("canvas"), up = scale >= 3 ? scale : 6;
  big.width = big.height = SIZE * up;
  const b = big.getContext("2d");
  b.imageSmoothingEnabled = false;
  b.drawImage(whole, 0, 0, big.width, big.height);
  canvas.width = canvas.height = size;
  canvas.style.width = canvas.style.height = `${css}px`;
  const g = canvas.getContext("2d"), at = (lo, hi) => Math.round(size / 2 - (lo + hi) / 2 * scale);
  g.imageSmoothingEnabled = scale < 3;
  g.imageSmoothingQuality = "high";
  g.drawImage(big, at(x0, x1), at(y0, y1), SIZE * scale, SIZE * scale);
}

// Paint into a canvas at the largest whole-number scale that fits its CSS size.
export function paint(canvas, family, art, level, { css = 48, locked = false } = {}) {
  const dpr = Math.max(1, Math.round(window.devicePixelRatio || 1));
  const scale = Math.max(1, Math.floor(css * dpr / SIZE));
  canvas.width = canvas.height = SIZE * scale;
  canvas.style.width = canvas.style.height = `${SIZE * scale / dpr}px`;
  const g = canvas.getContext("2d");
  g.imageSmoothingEnabled = false;
  g.drawImage(locked ? shadow(family, art, level) : sprite(family, art, level).canvas, 0, 0, SIZE * scale, SIZE * scale);
}
