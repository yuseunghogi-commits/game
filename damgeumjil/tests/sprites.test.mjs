import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { renderSword } from "../app/static/js/art/render.js";
import { SHAPES } from "../app/static/js/art/shapes.js";
import { MOTIFS } from "../app/static/js/art/motifs.js";
import { MONTHS } from "../app/static/js/art/months.js";

const { families, weapons } = JSON.parse(readFileSync(new URL("../app/data/families.json", import.meta.url)));
const started = performance.now();
const all = new Map(families.map(f => [f.id, Array.from({ length: 21 }, (_, lv) => renderSword(f, lv))]));
for (const w of weapons) all.set(w.id, [renderSword(w, 21)]);
const elapsed = performance.now() - started;
const flat = [...all].flatMap(([id, list]) => list.map((s, lv) => ({ id, lv, ...s })));

// A tiny rasteriser: fills the outlines on a 48x48 grid. A cell holds the number of the part on top, 0 is empty.
const N = 48;
function fill(out, rings, value) {
  for (let y = 0; y < N; y++) {
    const xs = [], cy = y + 0.5;
    for (const r of rings) for (let i = 0; i < r.length; i++) {
      const [ax, ay] = r[i], [bx, by] = r[(i + 1) % r.length];
      if ((ay <= cy) !== (by <= cy)) xs.push(ax + (cy - ay) / (by - ay) * (bx - ax));
    }
    xs.sort((a, b) => a - b);
    for (let i = 0; i + 1 < xs.length; i += 2) for (let x = Math.max(0, Math.ceil(xs[i] - 0.5)); x + 0.5 < xs[i + 1] && x < N; x++) out[y * N + x] = value;
  }
}
const circle = ([x, y], r) => Array.from({ length: 24 }, (_, i) => [x + Math.cos(i / 12 * Math.PI) * r, y + Math.sin(i / 12 * Math.PI) * r]);
const code = { B: 1, T: 2, G: 3, J: 4, W: 5, R: 6 };
function raster(s) {
  const out = new Uint8Array(N * N);
  for (const o of s.ops) {
    if (o.k === "line") { for (let i = 1; i < o.pts.length; i++) for (let t = 0; t <= 1; t += 0.1) { const x = Math.floor(o.pts[i - 1][0] + (o.pts[i][0] - o.pts[i - 1][0]) * t), y = Math.floor(o.pts[i - 1][1] + (o.pts[i][1] - o.pts[i - 1][1]) * t), k = y * N + x; if (out[k]) out[k] = code[o.mat] * 8 + o.tone; } }
    else if (o.k === "spot") { const top = new Uint8Array(N * N); fill(top, [o.pts], 1); top.forEach((v, i) => { if (v && out[i]) out[i] = code[o.mat] * 8 + o.tone; }); }
    else if (o.k === "cut") fill(out, [o.pts], 0);
    else if (o.k === "motif") fill(out, [circle(o.c, o.r)], 100);
    else fill(out, o.inner ? [o.pts, o.inner] : [o.pts], code[o.mat] * 8 + 4 + (o.lit ? 1 : 0));
  }
  return out;
}
const grid = new Map(flat.map(s => [`${s.id}:${s.lv}`, raster(s)]));

test("enough silhouettes and motifs", () => {
  assert.ok(Object.keys(SHAPES).length >= 16);
  assert.ok(Object.keys(MOTIFS).length >= 24);
  assert.equal(Object.keys(MONTHS).length, 12);
  assert.equal(new Set(families.map(f => f.art.shape)).size, 60);
  assert.equal(new Set(weapons.map(w => w.art.shape)).size, 12);
  for (const f of families) assert.ok(MOTIFS[f.art.motif], f.id);
});

test("format", () => {
  assert.equal(flat.length, 60 * 21 + 12);
  const kinds = new Set(["bevel", "flat", "tube", "ball", "ridge", "line", "spot", "cut", "motif"]);
  for (const s of flat) {
    assert.equal(s.size, 48);
    for (const m of "BTGJWR") { assert.equal(s.tones[m].length, 4); assert.ok(s.tones[m].every(c => /^#[0-9a-f]{6}$/.test(c)), `${s.id} ${m}`); }
    for (const o of s.ops) {
      assert.ok(kinds.has(o.k), o.k);
      for (const k of ["pts", "inner", "right", "spine", "edge", "back"]) if (o[k]) assert.ok(o[k].length > 1 && o[k].every(p => p.length === 2 && p.every(Number.isFinite)), `${s.id} +${s.lv} ${o.k}.${k}`);
      if (o.k !== "motif") assert.ok(o.pts);
    }
  }
});

test("deterministic", () => {
  for (const f of families.slice(0, 10)) for (const lv of [0, 9, 20]) assert.deepEqual(renderSword(f, lv), all.get(f.id)[lv]);
});

test("every picture is unique, by its outlines alone", () => {
  assert.equal(new Set([...grid.values()].map(g => Buffer.from(g).toString("base64"))).size, flat.length);
});

test("neighbouring levels differ in at least 16 cells", () => {
  const bad = [];
  for (const f of families) for (let lv = 1; lv <= 20; lv++) {
    const a = grid.get(`${f.id}:${lv}`), b = grid.get(`${f.id}:${lv - 1}`), n = a.reduce((s, v, i) => s + (v !== b[i]), 0);
    if (n < 16) bad.push(`${f.id} +${lv}: ${n}`);
  }
  assert.deepEqual(bad, []);
});

test("fill between 6% and 65%, border untouched", () => {
  const bad = [];
  for (const s of flat) {
    const g = grid.get(`${s.id}:${s.lv}`), share = g.reduce((n, v) => n + (v > 0), 0) / g.length;
    if (share < 0.06 || share > 0.65) bad.push(`${s.id} +${s.lv}: ${(share * 100).toFixed(1)}%`);
    // Lines and spots only show on top of the parts below them, so they cannot leave the picture.
    for (const o of s.ops) if (!["line", "spot", "cut"].includes(o.k)) for (const [x, y] of o.k === "motif" ? circle(o.c, o.r * 1.28) : o.pts) if (Math.min(x, y) < 1 || Math.max(x, y) > 47) { bad.push(`${s.id} +${s.lv}: border`); break; }
  }
  assert.deepEqual([...new Set(bad)], []);
});

test("types stay distinct as plain silhouettes", () => {
  // Share of cells that differ between the filled masks of every pair at +12.
  const masks = families.map(f => [f.id, grid.get(`${f.id}:12`).map(v => v ? 1 : 0)]), close = [];
  for (let i = 0; i < masks.length; i++) for (let j = 0; j < i; j++) {
    let diff = 0, both = 0;
    for (let k = 0; k < N * N; k++) { diff += masks[i][1][k] !== masks[j][1][k]; both += masks[i][1][k] | masks[j][1][k]; }
    if (diff / both < 0.12) close.push(`${masks[i][0]} ~ ${masks[j][0]}: ${(diff / both).toFixed(2)}`);
  }
  assert.deepEqual(close, []);
});

test("the full set renders in under 3 seconds", () => assert.ok(elapsed < 3000, `${elapsed.toFixed(0)} ms`));
