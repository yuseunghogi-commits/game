// Procedural sound: a quiet fluorescent hum, and the occasional electrical warning sound placed in
// space (sometimes in the wrong place). Everything is synthesized; no sound files.
// Audio starts on the first click (browsers require a user gesture).
import * as THREE from 'three';

export class Ambience {
  private ctx: AudioContext | null = null;
  private hum: GainNode | null = null;
  private humFilter: BiquadFilterNode | null = null;
  private humPan: PannerNode | null = null;

  start() {
    if (this.ctx) return;
    const AC = window.AudioContext ?? (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
    if (!AC) return;
    const ctx = new AC();
    this.ctx = ctx;
    const out = ctx.createGain();
    out.gain.value = 0.9;
    out.connect(ctx.destination);
    // ballast hum: 120 Hz and harmonics, low-passed, very quiet
    const hum = ctx.createGain();
    hum.gain.value = 0.018;
    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.value = 900;
    const pan = ctx.createPanner();
    pan.panningModel = 'HRTF';
    pan.distanceModel = 'inverse';
    pan.refDistance = 4;
    for (const [f, g] of [[120, 1], [240, 0.45], [360, 0.2], [600, 0.06]]) {
      const o = ctx.createOscillator();
      o.type = 'sine';
      o.frequency.value = f + (Math.random() - 0.5) * 0.4;
      const gg = ctx.createGain();
      gg.gain.value = g;
      o.connect(gg).connect(lp);
      o.start();
    }
    lp.connect(hum).connect(pan).connect(out);
    this.hum = hum;
    this.humFilter = lp;
    this.humPan = pan;
  }

  /** Keep the listener on the camera; the hum hangs just above it (the nearest tubes). */
  update(cam: THREE.Camera) {
    const ctx = this.ctx;
    if (!ctx) return;
    const l = ctx.listener;
    const p = cam.position;
    const f = new THREE.Vector3(0, 0, -1).applyQuaternion(cam.quaternion);
    if (l.positionX) {
      l.positionX.value = p.x; l.positionY.value = p.y; l.positionZ.value = p.z;
      l.forwardX.value = f.x; l.forwardY.value = f.y; l.forwardZ.value = f.z;
      l.upX.value = 0; l.upY.value = 1; l.upZ.value = 0;
    }
    if (this.humPan) { this.humPan.positionX.value = p.x; this.humPan.positionY.value = p.y + 1.2; this.humPan.positionZ.value = p.z; }
  }

  /** A warning sound at a world position. 'hum-shift' changes where the hum seems to come from. */
  cue(kind: string, x: number, z: number, strength = 1) {
    const ctx = this.ctx;
    if (!ctx) return;
    const t = ctx.currentTime;
    if (kind === 'hum-shift' && this.humFilter && this.hum && this.humPan) {
      // the hum briefly thins and drifts as if the nearest tubes were elsewhere
      this.humFilter.frequency.setTargetAtTime(420, t, 0.4);
      this.humFilter.frequency.setTargetAtTime(900, t + 3, 1.5);
      this.hum.gain.setTargetAtTime(0.03, t, 0.5);
      this.hum.gain.setTargetAtTime(0.018, t + 3, 1.5);
      return;
    }
    const pan = ctx.createPanner();
    pan.panningModel = 'HRTF';
    pan.distanceModel = 'exponential';
    pan.refDistance = 3;
    pan.rolloffFactor = 0.8;
    pan.positionX.value = x; pan.positionY.value = 2.4; pan.positionZ.value = z;
    const g = ctx.createGain();
    g.gain.value = 0;
    // distant sounds lose their top end
    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.value = 2200;
    g.connect(lp).connect(pan).connect(ctx.destination);
    const amp = 0.25 * strength;
    if (kind === 'buzz') {
      const o = ctx.createOscillator();
      o.type = 'sawtooth';
      o.frequency.value = 120;
      o.connect(g);
      g.gain.setValueAtTime(0, t);
      g.gain.linearRampToValueAtTime(amp * 0.5, t + 0.08);
      g.gain.setValueAtTime(amp * 0.5, t + 0.5);
      g.gain.linearRampToValueAtTime(0, t + 0.9);
      o.start(t); o.stop(t + 1);
    } else if (kind === 'click') {
      const n = noise(ctx, 0.05);
      n.connect(g);
      g.gain.setValueAtTime(amp, t);
      g.gain.exponentialRampToValueAtTime(0.001, t + 0.05);
      n.start(t);
    } else {
      // thud: something large settling far away
      const o = ctx.createOscillator();
      o.type = 'sine';
      o.frequency.setValueAtTime(70, t);
      o.frequency.exponentialRampToValueAtTime(32, t + 0.6);
      o.connect(g);
      lp.frequency.value = 400;
      g.gain.setValueAtTime(0, t);
      g.gain.linearRampToValueAtTime(amp * 1.4, t + 0.03);
      g.gain.exponentialRampToValueAtTime(0.001, t + 0.9);
      o.start(t); o.stop(t + 1);
    }
  }
}

function noise(ctx: AudioContext, dur: number) {
  const b = ctx.createBuffer(1, Math.ceil(ctx.sampleRate * dur), ctx.sampleRate);
  const d = b.getChannelData(0);
  for (let i = 0; i < d.length; i++) d[i] = (Math.random() * 2 - 1) * (1 - i / d.length);
  const s = ctx.createBufferSource();
  s.buffer = b;
  return s;
}
