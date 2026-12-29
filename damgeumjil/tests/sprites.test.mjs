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

test("enough silhouettes and motifs", () => {
  assert.ok(Object.keys(SHAPES).length >= 16);
  assert.ok(Object.keys(MOTIFS).length >= 24);
  assert.equal(Object.keys(MONTHS).length, 12);
  for (const rows of Object.values(MOTIFS)) assert.ok(rows.length === 7 && rows.every(r => r.length === 7));
  assert.equal(new Set(weapons.map(w => w.art.shape)).size, 12);
});

test("format", () => {
  assert.equal(flat.length, 60 * 21 + 12);
  for (const s of flat) {
    assert.equal(s.size, 48);
    assert.equal(s.pixels.length, 2304);
    assert.ok(s.pixels instanceof Uint8Array);
    assert.equal(s.palette[0], null);
    assert.ok(s.palette.slice(1).every(c => /^#[0-9a-f]{6}$/.test(c)));
    assert.ok(s.pixels.every(v => v < s.palette.length));
  }
});

test("deterministic", () => {
  for (const f of families.slice(0, 10)) for (const lv of [0, 9, 20]) assert.deepEqual(renderSword(f, lv), all.get(f.id)[lv]);
});

test("every sprite is unique, by pixels alone", () => {
  assert.equal(new Set(flat.map(s => Buffer.from(s.pixels).toString("base64"))).size, flat.length);
});

test("neighbouring levels differ by at least 16 pixels", () => {
  const bad = [];
  for (const f of families) {
    const list = all.get(f.id);
    for (let lv = 1; lv <= 20; lv++) {
      let n = 0;
      for (let i = 0; i < 2304; i++) if (list[lv].pixels[i] !== list[lv - 1].pixels[i]) n++;
      if (n < 16) bad.push(`${f.id} +${lv}: ${n}`);
    }
  }
  assert.deepEqual(bad, []);
});

test("fill between 6% and 65%, border untouched", () => {
  const bad = [];
  for (const s of flat) {
    const fill = s.pixels.reduce((n, v) => n + (v > 0), 0) / 2304;
    if (fill < 0.06 || fill > 0.65) bad.push(`${s.id} +${s.lv}: ${(fill * 100).toFixed(1)}%`);
    for (let i = 0; i < 48; i++) if (s.pixels[i] || s.pixels[2256 + i] || s.pixels[i * 48] || s.pixels[i * 48 + 47]) { bad.push(`${s.id} +${s.lv}: border`); break; }
  }
  assert.deepEqual(bad, []);
});

test("types stay distinct as plain silhouettes", () => {
  // Share of pixels that differ between the filled masks of every pair at +12.
  const masks = families.map(f => [f.id, all.get(f.id)[12].pixels.map(v => v ? 1 : 0)]);
  const close = [];
  for (let i = 0; i < masks.length; i++) for (let j = 0; j < i; j++) {
    let diff = 0, both = 0;
    for (let k = 0; k < 2304; k++) { diff += masks[i][1][k] !== masks[j][1][k]; both += masks[i][1][k] | masks[j][1][k]; }
    if (diff / both < 0.12) close.push(`${masks[i][0]} ~ ${masks[j][0]}: ${(diff / both).toFixed(2)}`);
  }
  assert.deepEqual(close, []);
});

test("the full set renders in under 3 seconds", () => assert.ok(elapsed < 3000, `${elapsed.toFixed(0)} ms`));
