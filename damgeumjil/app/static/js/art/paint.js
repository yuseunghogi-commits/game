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
