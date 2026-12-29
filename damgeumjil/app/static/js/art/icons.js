// The host of the forge, a magpie called 깍지, and the hammer. Drawn with the same brush as the weapons.
import { Pen } from "./pen.js";
import { build, pixels } from "./paint.js";

const tones = { B: ["#0c0a1a", "#1d1b3a", "#34336a", "#8790d8"], W: ["#8a93b8", "#d5dbee", "#f6f8ff", "#ffffff"], T: ["#7a2d08", "#d9661a", "#ff9a3d", "#ffe0a0"], G: ["#0c3550", "#1a6f9a", "#38a8cf", "#a8efff"], J: ["#3a2408", "#8a5a10", "#ffc93c", "#fff3b8"], R: ["#7a4a12", "#d99a1c", "#ffc63d", "#fff0a8"], ink: "#120b22", glow: "#ffe9b8" };

function magpie() {
  const p = new Pen(0, 1, 1);
  // Tail, legs, body.
  p.leaf([-5, -8], [-21, -17], 2.6, "G", { bend: 1.4 }); p.leaf([-5, -6], [-22, -11], 2.6, "B", { bend: 1.4 });
  for (const x of [-1.4, 3.6]) { p.stroke([[x, -15], [x + 0.2, -20.6]], 0.7, "R"); for (const d of [-2.2, 0.6, 3]) p.stroke([[x + 0.2, -20], [x + 0.2 + d, -21.8]], 0.55, "R", "round", 0.4); }
  p.curve([[0.5, 5], [7.6, 1], [9.6, -6], [6.4, -14], [0, -16.6], [-6.4, -13], [-8.4, -5], [-5.4, 2]], "B");
  p.curve([[3.6, 3], [8.4, -1], [8.8, -7], [5.6, -13], [0.8, -14.6], [-1.6, -9], [-0.4, -2]], "W");
  // A leather apron with one pocket.
  p.poly([[-1, -5.6], [9.3, -5.6], [7.4, -13], [0.4, -15]], "T", "round", 0.8); p.mark([[1.6, -8.2], [6.8, -8.2], [6, -11.6], [2.2, -11.8], [1.6, -8.2]], "T", 0, 0.5, 0.7); p.stroke([[-0.6, -5.6], [1.6, 2.6]], 0.55, "T"); p.stroke([[8.8, -5.6], [7, 1.6]], 0.55, "T");
  // Wing: dark, a white bar, blue feathers.
  p.leaf([-3.6, 0.6], [-13.4, -12.4], 2.6, "G", { bend: -1 }); p.leaf([-3, 1], [-11.4, -9.4], 3, "G", { bend: -1 }); p.leaf([-2, 1.8], [-9.4, -6.4], 3.3, "W", { bend: -0.8, rib: false }); p.leaf([0.4, 3], [-7.6, -3.4], 3.3, "B", { bend: -0.8, rib: false });
  // Head with a tuft; the beak is a little open, mid sentence.
  p.leaf([-3, 18], [-9, 22.4], 1.3, "B", { rib: false }); p.leaf([-1.6, 19], [-5, 24.4], 1.4, "B", { rib: false });
  p.poly([[9, 8.2], [15.4, 7.2], [9.4, 5.6]], "R", "round", 0.6); p.poly([[8.4, 12.6], [13.4, 11.6], [19.4, 8.4], [14, 8.2], [8.4, 7.8]], "R", "round", 0.8);
  p.ellipse(1.6, 11.6, 9.6, 9, "B");
  p.ellipse(5.4, 11.4, 3.6, 3.9, "W", 3); p.ellipse(6.2, 11.2, 2.3, 2.7, "B", 0); p.dot(7, 12.5, "W", 3, 0.95); p.dot(5.4, 10, "W", 3, 0.42);
  p.ellipse(3, 7, 1.7, 1, "T", 2); p.stroke([[3.4, 15.8], [5.4, 16.6], [7.6, 15.6]], 0.32, "B", 3);
  // Goggles pushed up on the forehead.
  p.stroke([[-7.4, 13], [-3, 17.4], [3, 19.2], [9, 17.6]], 0.85, "T");
  for (const [x, y, r] of [[1.4, 18.9, 3], [7.4, 17.7, 2.7]]) { p.ellipse(x, y, r, r, "T"); p.ellipse(x, y, r * 0.66, r * 0.66, "G"); p.dot(x - r * 0.24, y + r * 0.26, "W", 3, 0.5); }
  return { ops: p.finish(), tones, look: "soft" };
}
const cache = new Map();
const once = (key, make) => { if (!cache.has(key)) cache.set(key, make()); return cache.get(key); };

// The whole bird, or only its head for the small round pictures.
export function host(css = 96, { head = false } = {}) {
  const c = document.createElement("canvas"), n = pixels(css), pic = once(`h${n}${head}`, () => build(magpie(), Math.round(head ? n * 1.72 : n)));
  c.width = c.height = n; c.style.width = c.style.height = `${css}px`; c.setAttribute("aria-hidden", "true");
  c.getContext("2d").drawImage(pic, head ? -Math.round(n * 0.5) : 0, head ? -Math.round(n * 0.03) : 0);
  return c;
}

// Handle at the lower right, head at the upper left, so that it can turn around the hand.
export function hammer(size) {
  return once(`m${size}`, () => {
    const p = new Pen(-45, 1, 1);
    p.lathe(-22, 12, t => 1.5 - 0.35 * t, "G", "tube"); for (const y of [-18, -15.6, -13.2]) p.mark([[-2, y], [2, y + 1.2]], "G", 0, 0.7, 0.8);
    p.rect(-9.4, 8, 9.4, 17, "B", "round", 1.4); p.rect(-11.4, 7, -8, 18, "B", "round", 1); p.rect(8, 7, 11.4, 18, "B", "round", 1); p.rect(-2.6, 7.2, 2.6, 17.8, "T", "round", 0.6); p.ellipse(0, 12.5, 1.5, 1.5, "J"); p.lathe(16.6, 19.4, 1.2, "G", "tube");
    return build({ ops: p.finish(), look: "metal", tones: { ...tones, B: ["#2a3046", "#66708c", "#a9b3c9", "#f2f6ff"], G: ["#3d1f0c", "#7c4720", "#b9763a", "#f0bd7c"], J: ["#7a2208", "#d9501a", "#ff9a3d", "#fff0b0"], T: ["#5a3208", "#b47a1c", "#f0c04a", "#fff2b8"] } }, size);
  });
}
