// Hand-placed pixel art for the host and the tab icons.
const HOST = [
  "........kkkkk.......",
  ".......kbbbbbk......",
  "......kbbbbbbbk.....",
  "......kbooooobk.....",
  "......koowwoookk....",
  "......kowkkwookyk...",
  "......kowkkwookyyk..",
  "......koowwoookyk...",
  "......kbooooobkk....",
  "......kbbbbbbk......",
  ".....kwwbbbwwk......",
  "..kkkwwwwwwwwwk.....",
  ".kbbttwwwwwwwwk.....",
  "kbbbttttwwwwwwk.....",
  "kttbbttttwwwwk......",
  ".kkttttttwwwwk......",
  "...kkkttkwwwk.......",
  "......kkkkkk........",
  ".......y..y.........",
  "......yy.yy.........",
];
const COLOURS = { k: "#120b22", b: "#2b2444", w: "#ffffff", o: "#ff7a2f", y: "#ffcf4a", t: "#2f86b8" };

function draw(rows, scale, colour) {
  const c = document.createElement("canvas"), dpr = Math.max(1, Math.round(devicePixelRatio || 1)), s = scale * dpr;
  c.width = rows[0].length * s; c.height = rows.length * s;
  c.style.width = `${rows[0].length * scale}px`; c.style.height = `${rows.length * scale}px`;
  c.setAttribute("aria-hidden", "true");
  const g = c.getContext("2d");
  rows.forEach((r, y) => [...r].forEach((ch, x) => { if (ch !== ".") { g.fillStyle = colour || COLOURS[ch]; g.fillRect(x * s, y * s, s, s); } }));
  return c;
}
export const host = (scale = 3) => draw(HOST, scale);

const ICONS = {
  forge: ["...######...", "..########..", "..########..", "...######...", ".....##.....", ".....##.....", ".....##.....", ".....##.....", "############", ".##########.", "...######...", "..########.."],
  battle: ["##........##", "###......###", ".###....###.", "..###..###..", "...######...", "....####....", "....####....", "#..######..#", "##.##..##.##", ".###....###.", ".####..####.", "##..#..#..##"],
  codex: ["############", "#....##....#", "#.##.##.##.#", "#....##....#", "#.##.##.##.#", "#....##....#", "#.##.##.##.#", "#....##....#", "#....##....#", "############", "#####..#####", "............"],
  rank: ["##########..", "############", "##########.#", "##########.#", "##########.#", "############", ".########...", "...####.....", "....##......", "....##......", "..######....", ".########..."],
  more: ["............", "############", "############", "............", "............", "############", "############", "............", "............", "############", "############", "............"],
};
export const icon = (name, colour) => draw(ICONS[name], 2, colour);

export const HAMMER = ["......kkkk", ".....kgggk", "....kggggk", "...kgggggk", "..kwggggk.", ".kwwgggkk.", "..kwwgkhk.", "...kkkhhhk", "......khhhk", ".......khhh"].map(r => r.padEnd(11, "."));
export const HAMMER_COLOURS = { k: "#120b22", g: "#aeb6c6", w: "#ffffff", h: "#a8682f" };
