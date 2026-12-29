// The painted backdrops: one for every stage, one for every month. Static; effects.js adds what moves.
const PI2 = Math.PI * 2;
export const rnd = n => { const x = Math.sin(n * 127.1 + 11.7) * 43758.5453; return x - Math.floor(x); };

// [light in the middle, edge, hills, glow]
const STAGES = [
  ["#7a5138", "#1d110d", "#0e0706", "#ffb26b"], // a dim forge
  ["#3f7f78", "#0c2224", "#06100f", "#a9f0d8"], // first light outside
  ["#3a6fae", "#0a1530", "#050a18", "#8fdcff"], // a clear night
  ["#a3473f", "#230a18", "#10040b", "#ffc07a"], // the sky on fire
  ["#8140d2", "#150a35", "#0a0420", "#ffd2ff"], // beyond the sky
];
const MONTHS = [
  ["#e2764a", "#38152c", "#1a0a1c", "#ffd98a"], ["#7f9fce", "#17203f", "#0d1328", "#ffe3ee"], ["#7fae5a", "#14301f", "#0a1a10", "#f2ffb8"],
  ["#c98db4", "#3a1c40", "#1f0e26", "#ffe3ee"], ["#4d5596", "#130f33", "#0a0820", "#ffd58a"], ["#4f7fae", "#0f1f3a", "#081222", "#c9f2ff"],
  ["#4a3f9e", "#0e0b30", "#070519", "#d9ccff"], ["#d98f36", "#3a1a12", "#1c0b08", "#fff0b0"], ["#5a5f9e", "#12132f", "#0a0a1c", "#fff0c0"],
  ["#b8552f", "#2c0f12", "#160608", "#ffc27a"], ["#7c90a8", "#1a2234", "#0e131f", "#eefbff"], ["#2f4a86", "#070d24", "#040714", "#ffe0a0"],
];
export const mood = (stage, month) => stage >= 5 ? MONTHS[(month || 1) - 1] : STAGES[stage];

const cache = new Map();
export function scene(w, h, stage, { month = 0, seed = 1, hidden = false } = {}) {
  const key = `${w}x${h}:${stage}:${month}:${hidden}:${seed % 3}`;
  let c = cache.get(key);
  if (c) return c;
  c = document.createElement("canvas"); c.width = w; c.height = h;
  const g = c.getContext("2d"), [mid, edge, hill, glow] = mood(stage, month), u = Math.min(w, h) / 100, cx = w / 2, cy = h * 0.47, R = Math.hypot(w, h) / 2, s0 = (seed % 3) * 40 + stage * 9 + month;
  let q = g.createRadialGradient(cx, cy, 0, cx, cy, R * 1.05); q.addColorStop(0, mid); q.addColorStop(1, edge); g.fillStyle = q; g.fillRect(0, 0, w, h);
  // Far hills, painted tiny and enlarged so that they stay out of focus.
  const t = document.createElement("canvas"); t.width = 40; t.height = 26; const b = t.getContext("2d");
  for (let k = 0; k < 3; k++) { b.globalAlpha = 0.3 + k * 0.18; b.fillStyle = k ? hill : edge; b.beginPath(); b.moveTo(0, 26); for (let x = 0; x <= 40; x += 2) b.lineTo(x, 15 + k * 3.4 - 3 * Math.sin(x * 0.27 + s0 + k * 2) - 2.4 * rnd(s0 + k * 31 + x)); b.lineTo(40, 26); b.fill(); }
  g.imageSmoothingEnabled = true; g.imageSmoothingQuality = "high"; g.drawImage(t, -w * 0.03, h * 0.02, w * 1.06, h * 1.02);
  // Shafts of light: from above at +10, all around from +15.
  if (stage >= 2) {
    const all = stage >= 3, n = all ? 11 : 5;
    for (let i = 0; i < n; i++) {
      g.save(); g.translate(cx, all ? cy : -h * 0.12); g.rotate(all ? i / n * PI2 + 0.2 : (i - 2) * 0.3); const l = R * (all ? 1.1 : 2), wide = l * (all ? 0.09 + 0.05 * rnd(i + s0) : 0.1);
      q = g.createLinearGradient(0, 0, 0, l); q.addColorStop(0, all ? "rgb(255 255 255 / .22)" : "rgb(255 255 255 / .24)"); q.addColorStop(1, "rgb(255 255 255 / 0)"); g.fillStyle = q;
      g.beginPath(); g.moveTo(-1, 0); g.lineTo(1, 0); g.lineTo(wide, l); g.lineTo(-wide, l); g.fill(); g.restore();
    }
  }
  // The light the weapon stands in.
  q = g.createRadialGradient(cx, cy, 0, cx, cy, u * 52); const a = [0.3, 0.34, 0.46, 0.5, 0.58, 0.6][stage]; q.addColorStop(0, glow); q.addColorStop(1, `${glow}00`); g.globalAlpha = a; g.fillStyle = q; g.fillRect(0, 0, w, h); g.globalAlpha = 1;
  // Floor and corners fall into the dark.
  q = g.createLinearGradient(0, h * 0.62, 0, h); q.addColorStop(0, "rgb(0 0 0 / 0)"); q.addColorStop(1, "rgb(0 0 0 / .5)"); g.fillStyle = q; g.fillRect(0, h * 0.6, w, h);
  for (let i = 0; i < (u < 1 ? 7 : 16 + stage * 5); i++) {
    const x = rnd(i + s0) * w, y = rnd(i * 3 + s0 + 5) * h, r = u * (0.35 + rnd(i * 7 + s0) * (stage ? 0.75 : 0.6)), far = Math.hypot(x - cx, (y - cy) * 1.2) > u * 34;
    g.globalAlpha = 0.3 + rnd(i + 90) * 0.55; g.fillStyle = i % 2 && stage > 1 ? "#ffffff" : glow;
    if (stage > 1 && i % 5 === 0 && far) twinkle(g, x, y, r * 4); else { g.beginPath(); g.arc(x, y, r, 0, PI2); g.fill(); }
  }
  g.globalAlpha = 1;
  if (hidden) frame(g, w, h, u, glow);
  if (cache.size > 40) cache.delete(cache.keys().next().value);
  cache.set(key, c);
  return c;
}

export function twinkle(g, x, y, r) {
  g.beginPath(); g.moveTo(x, y - r);
  for (const [a, b] of [[1, 0], [0, 1], [-1, 0], [0, -1]]) g.quadraticCurveTo(x, y, x + a * r, y + b * r);
  g.fill();
}

// Hidden types carry their own frame at every level.
function frame(g, w, h, u, glow) {
  const m = u * 3.4, l = u * 17;
  g.lineCap = "round"; g.lineJoin = "round";
  for (const [x, y, dx, dy] of [[m, m, 1, 1], [w - m, m, -1, 1], [m, h - m, 1, -1], [w - m, h - m, -1, -1]]) {
    for (const [wide, colour] of [[2.6, "rgb(20 8 40 / .55)"], [1.3, "#f4cf7a"], [0.45, "#fff6da"]]) {
      g.strokeStyle = colour; g.lineWidth = u * wide;
      g.beginPath(); g.moveTo(x, y + dy * l); g.lineTo(x, y + dy * u * 5); g.quadraticCurveTo(x, y, x + dx * u * 5, y); g.lineTo(x + dx * l, y);
      g.moveTo(x + dx * u * 3.4, y + dy * l * 0.72); g.quadraticCurveTo(x + dx * u * 3.4, y + dy * u * 3.4, x + dx * l * 0.72, y + dy * u * 3.4); g.stroke();
    }
    g.fillStyle = glow; twinkle(g, x + dx * u * 7, y + dy * u * 7, u * 3.2);
  }
}
