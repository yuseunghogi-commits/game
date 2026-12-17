// Adaptive render resolution, for integrated GPUs that cannot hold the frame rate at the full pixel
// ratio. The GPU time of each frame is measured with a timer query where the browser offers one;
// otherwise the frame interval stands in for it (counted only when the frame's own CPU work was
// small, so a CPU-heavy frame does not lower the resolution). A slow second lowers the pixel ratio
// by a step; a step back up is taken when the frame would still fit (timer) or, without a timer,
// after a calm period, waiting longer each time such a step had to be taken back.

/** Pure decision logic (testable without a GPU). */
export class ResolutionGovernor {
  ratio: number;
  private samples: number[] = [];
  private windowStart = -1;
  private lastChange = 0;
  private wait = 4;
  private lastUp = -1e9;

  /**
   * @param max   highest pixel ratio (the device's, capped)
   * @param min   lowest pixel ratio it may drop to
   * @param timed true when samples are measured GPU times, false when they are frame intervals
   */
  constructor(readonly max: number, readonly min: number, readonly timed: boolean, readonly budgetMs = 1000 / 60) {
    this.ratio = max;
  }

  /** Add one frame's sample (ms) at time `now` (s); returns the new ratio when it changes. */
  sample(ms: number, now: number): number | null {
    if (!(ms > 0) || ms > 100) return null; // stalls (shader compile, GC, hidden tab) say nothing
    if (this.windowStart < 0) this.windowStart = now;
    this.samples.push(ms);
    if (now - this.windowStart < 1 || this.samples.length < 20) return null;
    const s = this.samples.sort((a, b) => a - b);
    const med = s[s.length >> 1];
    this.samples = [];
    this.windowStart = now;
    const down = Math.max(this.min, this.ratio * 0.85), up = Math.min(this.max, this.ratio / 0.85);
    if (this.timed) {
      // GPU time grows with the pixel count: keep it under 90% of the frame budget
      if (med > 0.9 * this.budgetMs && this.ratio > this.min) return this.set(down, now);
      if (this.ratio < this.max && med * (up / this.ratio) ** 2 < 0.75 * this.budgetMs && now - this.lastChange > 2) return this.set(up, now);
      return null;
    }
    // frame interval: below ~48 fps is too slow; a step up is only a trial, after a calm period
    if (med > 1.25 * this.budgetMs && this.ratio > this.min) {
      // the last step up did not hold (a window or two of latency included)
      if (now - this.lastUp < 5) this.wait = Math.min(60, this.wait * 2);
      return this.set(down, now);
    }
    if (this.ratio < this.max && med < 1.05 * this.budgetMs && now - this.lastChange > this.wait) {
      this.lastUp = now;
      return this.set(up, now);
    }
    return null;
  }

  private set(r: number, now: number) {
    if (Math.abs(r - this.ratio) < 1e-6) return null;
    this.ratio = r;
    this.lastChange = now;
    return r;
  }
}

interface TimerExt { TIME_ELAPSED_EXT: number; GPU_DISJOINT_EXT: number }

/** GPU time per frame from EXT_disjoint_timer_query_webgl2 (null where unavailable). */
export class GpuTimer {
  private ext: TimerExt | null;
  private pending: WebGLQuery[] = [];
  private active: WebGLQuery | null = null;

  constructor(private gl: WebGL2RenderingContext) {
    this.ext = gl.getExtension('EXT_disjoint_timer_query_webgl2') as TimerExt | null;
  }

  get available() { return this.ext !== null; }

  begin() {
    if (!this.ext || this.active || this.pending.length > 4) return;
    const q = this.gl.createQuery();
    if (!q) return;
    this.gl.beginQuery(this.ext.TIME_ELAPSED_EXT, q);
    this.active = q;
  }

  end() {
    if (!this.ext || !this.active) return;
    this.gl.endQuery(this.ext.TIME_ELAPSED_EXT);
    this.pending.push(this.active);
    this.active = null;
  }

  /** The newest finished measurement (ms), if any finished since the last call. */
  poll(): number | null {
    if (!this.ext) return null;
    const gl = this.gl;
    let ms: number | null = null;
    while (this.pending.length && gl.getQueryParameter(this.pending[0], gl.QUERY_RESULT_AVAILABLE)) {
      const q = this.pending.shift()!;
      if (!gl.getParameter(this.ext.GPU_DISJOINT_EXT)) ms = gl.getQueryParameter(q, gl.QUERY_RESULT) / 1e6;
      gl.deleteQuery(q);
    }
    return ms;
  }
}
