// Draws the app icons from our own renderer. Usage: node tools/make_icons.mjs
import { readFileSync, writeFileSync } from "node:fs";
import { crc32, deflateSync } from "node:zlib";
import { renderSword } from "../app/static/js/art/render.js";

const { families } = JSON.parse(readFileSync(new URL("../app/data/families.json", import.meta.url)));
const s = renderSword(families.find(f => f.id === "ember"), 12);
const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));

function png(size, fill, cells) {
  const raw = Buffer.alloc((size * 3 + 1) * size), k = Math.floor(size * fill / cells), pad = Math.floor((size - k * 48) / 2);
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const px = Math.floor((x - pad) / k), py = Math.floor((y - pad) / k), v = px >= 0 && py >= 0 && px < 48 && py < 48 ? s.pixels[py * 48 + px] : 0;
    const d = Math.hypot(x - size / 2, y - size / 2) / size;
    rgb(v ? s.palette[v] : d < 0.3 ? "#6a3585" : "#241a3a").forEach((c, i) => { raw[y * (size * 3 + 1) + 1 + x * 3 + i] = c; });
  }
  const chunk = (type, data) => { const b = Buffer.concat([Buffer.from(type), data]), len = Buffer.alloc(4), crc = Buffer.alloc(4); len.writeUInt32BE(data.length); crc.writeUInt32BE(crc32(b)); return Buffer.concat([len, b, crc]); };
  const head = Buffer.alloc(13); head.writeUInt32BE(size, 0); head.writeUInt32BE(size, 4); head.set([8, 2, 0, 0, 0], 8);
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", head), chunk("IDAT", deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}
for (const [name, size, fill] of [["icon-192", 192, 1], ["icon-512", 512, 0.95], ["maskable-512", 512, 0.76]]) writeFileSync(new URL(`../app/static/icons/${name}.png`, import.meta.url), png(size, fill, 48));
