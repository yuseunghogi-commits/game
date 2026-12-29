// Every sound is synthesised. Nothing plays until the player turns sound on.
import { prefs } from "./state.js";
let ac = null;

function tone(freq, at, len, { type = "square", vol = 0.08, to = freq } = {}) {
  const o = ac.createOscillator(), g = ac.createGain(), t = ac.currentTime + at;
  o.type = type;
  o.frequency.setValueAtTime(freq, t);
  o.frequency.exponentialRampToValueAtTime(Math.max(20, to), t + len);
  g.gain.setValueAtTime(vol, t);
  g.gain.exponentialRampToValueAtTime(0.0001, t + len);
  o.connect(g).connect(ac.destination);
  o.start(t); o.stop(t + len);
}
function noise(at, len, vol = 0.12, cut = 2400) {
  const n = Math.floor(ac.sampleRate * len), buf = ac.createBuffer(1, n, ac.sampleRate), d = buf.getChannelData(0);
  for (let i = 0; i < n; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / n);
  const s = ac.createBufferSource(), f = ac.createBiquadFilter(), g = ac.createGain();
  s.buffer = buf; f.type = "lowpass"; f.frequency.value = cut; g.gain.value = vol;
  s.connect(f).connect(g).connect(ac.destination); s.start(ac.currentTime + at);
}
const sounds = {
  hammer: () => { noise(0, 0.05, 0.2, 5000); tone(1150, 0, 0.12, { type: "triangle", vol: 0.12, to: 700 }); },
  success: lv => { const up = [0, 4, 7, 12, 16, 19].slice(0, lv >= 15 ? 6 : lv >= 10 ? 5 : 3); up.forEach((s, i) => tone(440 * 2 ** (s / 12), i * 0.07, 0.22)); },
  keep: () => { tone(220, 0, 0.18, { type: "triangle", vol: 0.16, to: 150 }); },
  destroy: () => { noise(0, 0.5, 0.25, 1600); tone(300, 0, 0.5, { type: "sawtooth", to: 45 }); },
  coin: () => { tone(988, 0, 0.08); tone(1319, 0.08, 0.3); },
  win: () => [523, 659, 784, 1047].forEach((f, i) => tone(f, i * 0.09, 0.2)),
  loss: () => [392, 349, 311].forEach((f, i) => tone(f, i * 0.14, 0.24, { type: "triangle", vol: 0.12 })),
  fever: () => [440, 554, 659, 880, 1109].forEach((f, i) => tone(f, i * 0.06, 0.3, { type: "sawtooth", vol: 0.05 })),
};
const buzz = { hammer: 12, success: 40, keep: 20, destroy: [60, 40, 120], win: [30, 40, 30], loss: 60, fever: [40, 40, 40, 40, 80], coin: 15 };

export function play(name, arg) {
  if (prefs.vibrate && navigator.vibrate) navigator.vibrate(buzz[name] || 0);
  if (!prefs.sound) return;
  try {
    ac = ac || new AudioContext();
    if (ac.state === "suspended") ac.resume();
    sounds[name](arg);
  } catch { /* sound is optional */ }
}
