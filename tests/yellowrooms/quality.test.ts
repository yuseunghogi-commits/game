// Adaptive resolution: decisions from GPU times (timer query) and from frame intervals.
import { describe, expect, it } from 'vitest';
import { ResolutionGovernor } from '../../src/yellowrooms/quality';

/** Feed `seconds` of frames at `fps` with sample `ms`, starting at `t0`; returns the end time and the ratios set. */
function run(g: ResolutionGovernor, ms: number, seconds: number, t0: number, fps = 60) {
  const set: number[] = [];
  let t = t0;
  for (let k = 0; k < seconds * fps; k++) {
    t += 1 / fps;
    const r = g.sample(ms, t);
    if (r !== null) set.push(r);
  }
  return { t, set };
}

describe('adaptive resolution', () => {
  it('lowers the ratio while the GPU is over budget, never below the minimum', () => {
    const g = new ResolutionGovernor(1.5, 0.9, true);
    const { set } = run(g, 30, 20, 0);
    expect(set.length).toBeGreaterThan(0);
    expect(set.every((r, i) => i === 0 || r < set[i - 1])).toBe(true);
    expect(g.ratio).toBeCloseTo(0.9, 5);
  });

  it('raises it again only when the frame would still fit (timer)', () => {
    const g = new ResolutionGovernor(1.0, 0.6, true);
    let t = run(g, 30, 10, 0).t;
    expect(g.ratio).toBeCloseTo(0.6, 5);
    // 11 ms at 0.6 would be ~ 11 * (0.706 / 0.6)^2 = 15.2 ms a step up: over 75% of the budget, so it stays
    t = run(g, 11, 6, t).t;
    expect(g.ratio).toBeCloseTo(0.6, 5);
    // 6 ms: room for steps up, until the full ratio
    run(g, 6, 20, t);
    expect(g.ratio).toBe(1.0);
  });

  it('holds steady inside the budget', () => {
    const g = new ResolutionGovernor(1.0, 0.6, true);
    run(g, 12, 30, 0);
    expect(g.ratio).toBe(1.0);
  });

  it('without a timer: a slow second steps down, a trial step up that fails makes the next wait longer', () => {
    const g = new ResolutionGovernor(1.0, 0.6, false);
    let t = run(g, 33, 1.5, 0, 30).t;
    expect(g.ratio).toBeCloseTo(0.85, 5);
    // vsync-bound at 60 fps: after the calm period (4 s) a trial step up
    const until = (ms: number, fps: number) => { let w = 0; while (w < 60) { t += 1 / fps; w += 1 / fps; if (g.sample(ms, t) !== null) return w; } return Infinity; };
    const firstWait = until(16.7, 60);
    expect(g.ratio).toBe(1.0);
    expect(firstWait).toBeGreaterThan(3);
    expect(firstWait).toBeLessThan(6);
    // which does not hold: down again within a couple of seconds
    expect(until(33, 30)).toBeLessThan(2.5);
    expect(g.ratio).toBeCloseTo(0.85, 5);
    // and the next trial comes later than the first one did
    const secondWait = until(16.7, 60);
    expect(g.ratio).toBe(1.0);
    expect(secondWait).toBeGreaterThan(firstWait + 2);
  });

  it('ignores stalls (shader compilation, a hidden tab)', () => {
    const g = new ResolutionGovernor(1.0, 0.6, false);
    run(g, 250, 5, 0, 4);
    expect(g.ratio).toBe(1.0);
  });
});
