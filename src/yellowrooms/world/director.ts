// The director: observes the player, decides when and where reconstruction happens, schedules
// phenomena (including multi-wave large-scale ones), and runs every change as a transaction:
//   generate (logical) -> prepare (renderer: light + meshes, time-sliced) -> commit (atomic).
// Only one transaction is prepared at a time and each records the versions it was built against,
// so overlapping phenomena can never commit on top of stale state; a stale one is regenerated.
import { Rect, WALL_T, Wall } from '../layout';
import { Rng, hash2, mulberry32, pick, range } from '../rng';
import { CLEAR, contentSolids, findDefects, grow, rectGap, rectOf, wallSolid } from './geom';
import { Recipe, generateTxSteps, sharedParams } from './generate';
import { HIDE_TIME, ObserverState, gradualEligible, instantEligible, ordinaryChance } from './eligibility';
import { DEF, PhenomenonDef, SelectionContext, compose, restructurePlan, selectPhenomenon } from './phenomena';
import { CellRegions, visibleRegions } from './visibility';
import { Zones, graphDistances, logicalGraph } from './zones';
import { insideFootprint } from './passage';
import type { TopoOp } from './topology';
import { Proposal, RN, World, cloneContent } from './world';
import type { Intent, Motion, WorldEvent } from './types';

export type JobKind = 'rebuild' | 'light' | 'motion-start' | 'motion-end' | 'topology';

export interface Job {
  id: string;
  kind: JobKind;
  regions: number[];
  props: Map<number, Proposal>;
  deps: Map<number, number>;
  gradual: boolean;
  fade: number; // light cross-fade, seconds
  phIds: string[];
  label: string;
  created: number;
  motion?: Motion;
  /** topology operations committed with this job (a 'topology' job has nothing else) */
  ops: TopoOp[];
  /** not started before this time (waves of a large topology change) */
  notBefore?: number;
  state: 'new' | 'generating' | 'preparing' | 'prepared';
  it?: Generator<void, unknown>;
  /** logical generation in progress (spread over frames like the preparation) */
  gen?: Generator<void, boolean>;
  prepared?: unknown;
  preparedEpoch?: number;
  waitingSince?: number;
  failures: number;
}

/** Renderer side of a transaction. The headless adapter does nothing. */
export interface Adapter {
  prepare(job: Job): Generator<void, unknown>;
  commit(job: Job, prepared: unknown): void;
  /** a light cross-fade is still running (commits wait for it) */
  busy(): boolean;
}
export const nullAdapter: Adapter = { *prepare() { return null; }, commit() {}, busy: () => false };

export interface Instance {
  uid: string;
  def: PhenomenonDef;
  started: number;
  regions: number[];
  done: boolean;
}

export interface DirectorOptions {
  seed: number;
  /** multiplies how often things happen (debug / tests) */
  rate?: number;
  hfov?: number;
  /** first large-scale transformation after this much movement time (s) */
  firstLarge?: number;
  enabled?: boolean;
}

export class Director {
  world: World;
  zones = new Zones();
  adapter: Adapter;
  jobs: Job[] = [];
  instances: Instance[] = [];
  events: WorldEvent[] = [];
  visible: Uint8Array;
  cells: CellRegions;
  graph: Map<number, number>[];
  dist: Int32Array;
  t = 0;
  moveTime = 0;
  traveled = 0;
  enabled: boolean;
  private rng: Rng;
  private seq = 0;
  private visAcc = 0;
  private decideAcc = 0;
  private px = 0;
  private pz = 0;
  private yaw = 0;
  private lastPlayerRegion = -1;
  private moving = false;
  private nextSpecial: number;
  private nextLarge: number;
  private nextFalseAlarm: number;
  private lastOrdinary = -1e9;
  private lastFired: Record<string, number> = {};
  private rate: number;
  private hfov: number;
  readonly seed: number;
  commits = 0;
  /** the passage the player stands in, if any */
  inPassage: string | null = null;

  constructor(world: World, adapter: Adapter, o: DirectorOptions) {
    this.world = world;
    this.adapter = adapter;
    this.seed = o.seed;
    this.rng = mulberry32(o.seed);
    this.rate = o.rate ?? 1;
    this.hfov = o.hfov ?? 1.64;
    this.enabled = o.enabled ?? true;
    this.visible = new Uint8Array(world.regions.length);
    this.cells = new CellRegions(world.regions);
    this.graph = logicalGraph(world);
    this.dist = new Int32Array(world.regions.length).fill(99);
    this.zones.recluster(world, this.rng);
    this.nextSpecial = range(this.rng, 45, 100) / this.rate;
    this.nextLarge = (o.firstLarge ?? range(this.rng, 150, 240)) / this.rate;
    this.nextFalseAlarm = range(this.rng, 80, 160) / this.rate;
  }

  private emit(type: WorldEvent['type'], detail: Record<string, unknown>) {
    const e = { t: this.t, type, detail };
    this.events.push(e);
    if (this.events.length > 400) this.events.shift();
  }

  observer(): ObserverState {
    return {
      t: this.t, x: this.px, z: this.pz, visible: this.visible, playerRegion: this.world.regionAt(this.px, this.pz).index,
      inPlayerZone: (i) => this.zones.inPlayerZone(i), graphDist: this.dist, moving: this.moving,
    };
  }

  /** Advance the simulation. `budgetMs` bounds the renderer work done this frame. */
  update(dt: number, cam: { x: number; z: number; yaw: number }, budgetMs = 6, now: () => number = () => 0) {
    this.t += dt;
    this.world.time = this.t;
    const moved = Math.hypot(cam.x - this.px, cam.z - this.pz);
    this.moving = moved / Math.max(dt, 1e-3) > 0.4;
    if (this.moving) { this.moveTime += dt; this.traveled += moved; }
    this.px = cam.x; this.pz = cam.z; this.yaw = cam.yaw;
    for (const r of this.world.regions) if (!this.visible[r.index]) r.travelSinceSeen += moved;

    this.visAcc += dt;
    if (this.visAcc >= 0.1) { this.visAcc = 0; this.observe(); }
    this.advanceMotions();
    this.decideAcc += dt;
    // pending intents (including ones started by hand) always land; spontaneous decisions only when enabled
    if (this.decideAcc >= 0.25) { this.decideAcc = 0; if (this.enabled) this.decide(); else this.schedulePending(this.observer()); }
    this.runJobs(budgetMs, now);
  }

  // ---------------------------------------------------------------- observation
  observe() {
    const prev = this.visible;
    this.visible = visibleRegions(this.world.occ, this.cells, { x: this.px, z: this.pz, yaw: this.yaw, hfov: this.hfov }, this.world.regions.length);
    // Inside a service passage, the places its seam leads to are as good as in view: the next step
    // can put the player there. They are protected (and preloaded) like visible regions.
    this.inPassage = null;
    for (const [id, { p }] of this.world.passages()) {
      if (!insideFootprint(p, this.px, this.pz)) continue;
      this.inPassage = id;
      for (const q of [this.world.topo.next(id), this.world.topo.prev(id)]) {
        const reg = this.world.passage(q)?.region;
        if (reg !== undefined) this.visible[reg] = 1;
      }
    }
    const fx = -Math.sin(this.yaw), fz = -Math.cos(this.yaw);
    for (const r of this.world.regions) {
      if (this.visible[r.index]) { r.lastSeen = this.t; r.seenEver = true; r.travelSinceSeen = 0; continue; }
      if (prev[r.index]) {
        // it vanished while still in front of the camera: something now hides it
        const cx = (r.rect.x0 + r.rect.x1) / 2 - this.px, cz = (r.rect.z0 + r.rect.z1) / 2 - this.pz;
        const d = Math.hypot(cx, cz) || 1;
        if ((cx * fx + cz * fz) / d > Math.cos(this.hfov / 2)) r.occlusions++;
      }
    }
    const here = this.world.regionAt(this.px, this.pz);
    if (here.index !== this.lastPlayerRegion) {
      if (this.lastPlayerRegion >= 0) this.world.remember(this.world.regions[this.lastPlayerRegion], this.t);
      here.visitedEver = true;
      this.lastPlayerRegion = here.index;
      this.dist = graphDistances(this.graph, here.index);
    }
    const left = this.zones.update(this.world, this.px, this.pz);
    if (left) {
      this.emit('zone-exit', { zone: left.id, regions: left.regions });
      // transient layouts give way once the player has left them
      for (const i of left.regions) {
        const r = this.world.regions[i];
        if (r.persistence === 'transient' && !r.pending.some((p) => p.def === 'reshuffle'))
          r.pending.push({ phId: `revert-${this.seq++}`, def: 'reshuffle', params: {}, persistence: 'ordinary', at: this.t + range(this.rng, 2, 12) / this.rate });
      }
    }
  }

  // ---------------------------------------------------------------- decisions
  private selectionContext(): SelectionContext {
    const o = this.observer();
    const counts: Record<string, number> = {};
    let hidden = 0, near = 0, perm = 0, movable = 0;
    for (const r of this.world.regions) {
      counts[r.archetype] = (counts[r.archetype] ?? 0) + 1;
      if (r.persistence === 'permanent') perm++;
      if (instantEligible(r, o) && r.persistence !== 'permanent') hidden++;
      if (this.visible[r.index] && r.index !== o.playerRegion && gradualEligible(r, o)) near++;
    }
    movable = this.findDrift(true) ? 1 : 0;
    const free = this.freePassages(o);
    const loops = new Set(free.filter((p) => this.world.topo.cycle(p).length >= 3).map((p) => this.world.topo.cycle(p).sort()[0]));
    return {
      freePassages: free.length, freeLinked: free.filter((p) => this.world.topo.next(p) !== p).length, freeLoops: loops.size,
      passages: this.world.topo.ids().length,
      t: this.t, hiddenCandidates: hidden, nearVisible: near, archetypeCounts: counts, lastFired: this.lastFired,
      active: this.instances.filter((i) => !i.done).length, historyAvailable: this.world.history.length,
      movableWalls: movable, permanentCount: perm, playerArchetype: this.world.regions[o.playerRegion].archetype,
    };
  }

  private decide() {
    const o = this.observer();
    // pending intents whose time has come: group them per phenomenon instance (one wave commits together)
    this.schedulePending(o);
    // ordinary reconstruction
    const ordinaryOpen = this.jobs.some((j) => j.label === 'ordinary');
    if (!ordinaryOpen && this.t - this.lastOrdinary > 3 / this.rate) {
      const cands = this.world.regions.filter((r) => !r.pending.length && this.rng() < ordinaryChance(r, o, hash2(r.i, r.j, this.seed & 0xffff)) * this.rate);
      if (cands.length) {
        const r = pick(this.rng, cands);
        this.lastOrdinary = this.t;
        this.post([r.index], { phId: `ord-${this.seq++}`, def: 'reshuffle', params: {}, persistence: 'ordinary', at: this.t }, 'ordinary');
      }
    }
    if (!this.moving) return;
    // special phenomena, large-scale transformations, and the odd warning that announces nothing
    if (this.moveTime >= this.nextSpecial) {
      this.nextSpecial = this.moveTime + range(this.rng, 40, 100) / this.rate;
      const d = selectPhenomenon(this.selectionContext(), this.rng);
      if (d) this.trigger(d.id);
    }
    if (this.moveTime >= this.nextLarge) {
      this.nextLarge = this.moveTime + range(this.rng, 240, 420) / this.rate;
      // the large change is either architectural (with passages re-placed) or topological
      if (!(this.rng() < 0.4 && this.trigger('tangle'))) this.trigger('restructure');
    }
    if (this.moveTime >= this.nextFalseAlarm) {
      this.nextFalseAlarm = this.moveTime + range(this.rng, 70, 180) / this.rate;
      this.warn(null, 1);
    }
  }

  private post(regions: number[], intent: Intent, label = 'phenomenon') {
    for (const i of regions) this.world.regions[i].pending.push({ ...intent });
    void label;
  }

  /** Create jobs for due intents, one per phenomenon instance, from the regions that may change now. */
  private schedulePending(o: ObserverState) {
    const groups = new Map<string, number[]>();
    for (const r of this.world.regions) {
      if (r.lock || r.motion || !r.pending.length) continue;
      const due = r.pending.filter((p) => p.at <= this.t);
      if (!due.length) continue;
      if (!instantEligible(r, o)) continue;
      // light-only phenomena (fade) never wait here: they are separate gradual jobs
      const ph = due[0].phId;
      if (!groups.has(ph)) groups.set(ph, []);
      groups.get(ph)!.push(r.index);
    }
    for (const [ph, regions] of groups) {
      if (this.jobs.some((j) => j.phIds.includes(ph) && j.state === 'new')) continue;
      this.jobs.push(this.newJob('rebuild', regions, ph.startsWith('ord-') ? 'ordinary' : ph, [ph]));
    }
  }

  private newJob(kind: JobKind, regions: number[], label: string, phIds: string[], extra: Partial<Job> = {}): Job {
    return { id: `job-${this.seq++}`, kind, regions, props: new Map(), deps: new Map(), ops: [], gradual: false, fade: 1.2, phIds, label, created: this.t, state: 'new', failures: 0, ...extra };
  }

  // ---------------------------------------------------------------- topology
  /** Passages whose region could change unseen now. */
  freePassages(o: ObserverState = this.observer(), jobId: string | null = null): string[] {
    const out: string[] = [];
    for (const [id, { region }] of this.world.passages()) if (instantEligible(this.world.regions[region], o, jobId) && this.inPassage !== id) out.push(id);
    return out.sort();
  }

  /**
   * May this op land now? Every passage whose crossing it changes (and the ones they lead to) has to
   * be somewhere the player is not, cannot see and cannot reach in one step.
   */
  opAllowed(op: TopoOp, o: ObserverState, jobId: string | null = null): boolean {
    const ps = this.world.passages();
    for (const id of this.world.topo.involved(op)) {
      if (id === this.inPassage) return false;
      const reg = ps.get(id)?.region;
      if (reg === undefined) continue;
      if (!instantEligible(this.world.regions[reg], o, jobId)) return false;
    }
    return true;
  }

  regionsOf(ids: string[]): number[] {
    const ps = this.world.passages();
    return [...new Set(ids.map((id) => ps.get(id)?.region).filter((x): x is number => x !== undefined))];
  }

  /** The player has been carried through a seam: their position jumped, but they did not travel. */
  teleport(from: string, to: string, pose: { x: number; z: number; yaw: number }) {
    this.px = pose.x; this.pz = pose.z; this.yaw = pose.yaw;
    this.emit('teleport', { from, to, region: this.world.regionAt(pose.x, pose.z).id });
    this.observe();
  }

  private topoJob(uid: string, ops: TopoOp[], at = this.t): Job | null {
    const ids = [...new Set(ops.flatMap((op) => this.world.topo.involved(op)))];
    if (!ids.length) return null;
    const job = this.newJob('topology', this.regionsOf(ids), uid, [uid], { ops, notBefore: at });
    this.jobs.push(job);
    return job;
  }

  /** Topology phenomena: build the operation from the passages that may change now. */
  private triggerTopology(id: string, uid: string, force?: string[]): number[] {
    const r = this.rng;
    const free = force ?? this.freePassages();
    const topo = this.world.topo;
    const take = (n: number, pool = free) => { const a = [...pool]; const out: string[] = []; while (out.length < n && a.length) out.push(a.splice(Math.floor(r() * a.length), 1)[0]); return out; };
    let ops: TopoOp[] = [];
    switch (id) {
      case 'relink': {
        if (free.length < 2) return [];
        const [a, b] = take(2);
        ops = [{ kind: 'swap', a, b }];
        break;
      }
      case 'loop': {
        if (free.length < 3) return [];
        ops = [{ kind: 'cycle', ids: take(Math.min(free.length, 3 + Math.floor(r() * 2))) }];
        break;
      }
      case 'reverse': {
        const c = free.filter((p) => topo.cycle(p).length >= 3 && topo.cycle(p).every((q) => free.includes(q)));
        if (!c.length) return [];
        ops = [{ kind: 'reverse', a: pick(r, c) }];
        break;
      }
      case 'straighten': {
        const c = free.filter((p) => topo.next(p) !== p);
        if (!c.length) return [];
        ops = take(Math.min(c.length, 1 + Math.floor(r() * 2)), c).map((a) => ({ kind: 'straighten', a }));
        break;
      }
      case 'tangle': {
        // large-scale: the whole free network is re-dealt in waves (sequential), each wave in one
        // commit (simultaneous), plus a separately timed knot elsewhere (independent)
        if (free.length < 3) return [];
        const order = take(free.length);
        const half = Math.ceil(order.length / 2);
        const w1 = order.slice(0, half), w2 = order.slice(Math.max(0, half - 1));
        this.topoJob(uid, [{ kind: 'shuffle', ids: w1, seed: (r() * 1e9) | 0 }]);
        this.topoJob(`${uid}.1`, [{ kind: 'shuffle', ids: w2, seed: (r() * 1e9) | 0 }, ...(r() < 0.5 ? [{ kind: 'reverse', a: w2[0] } as TopoOp] : [])], this.t + range(r, 3, 9) / Math.max(1, this.rate / 4));
        if (order.length >= 4) this.topoJob(`${uid}.2`, [{ kind: 'straighten', a: order[order.length - 1] }], this.t + range(r, 6, 16) / Math.max(1, this.rate / 4));
        // and a couple of new passages, cut where nobody is looking
        const pool = this.world.regions.filter((g) => !g.content.passages.length && instantEligible(g, this.observer()) && g.persistence !== 'permanent');
        for (let k = 0; k < 2 && pool.length; k++) {
          const g = pool.splice(Math.floor(r() * pool.length), 1)[0];
          this.post([g.index], { phId: `${uid}.b${k}`, def: 'bore', params: { passage: 'new', link: 'auto' }, persistence: 'ordinary', at: this.t + range(r, 1, 12) });
        }
        return this.regionsOf(order);
      }
    }
    if (!ops.length) return [];
    const job = this.topoJob(uid, ops);
    return job ? job.regions : [];
  }

  /** Start a phenomenon by definition id (also the debug entry point). */
  trigger(id: string, opts: { regions?: number[]; passages?: string[] } = {}): Instance | null {
    const def = DEF[id];
    if (!def) return null;
    const r = this.rng;
    const o = this.observer();
    const uid = `${id}-${this.seq++}`;
    const ctx = this.selectionContext();
    const persist = () => {
      const p = def.persistence(r, ctx);
      return p === 'permanent' && ctx.permanentCount >= 5 ? 'overwritable' : p;
    };
    const avail = (i: number) => this.world.regions[i].persistence !== 'permanent';
    let regions: number[] = [];
    if (id === 'drift') {
      const d = this.findDrift(false, opts.regions);
      if (!d) return null;
      this.jobs.push(this.newJob('motion-start', [d.region], uid, [uid], { gradual: true, motion: d.motion }));
      regions = [d.region];
    } else if (id === 'fade') {
      const zone = opts.regions ?? this.pickZone((i) => this.visible[i] === 1 && gradualEligible(this.world.regions[i], o) && !this.zones.inPlayerZone(i) && avail(i), 1, 3);
      if (!zone.length) return null;
      regions = zone;
      const props = new Map<number, Proposal>();
      const dim = r() < 0.75;
      for (const i of zone) {
        const reg = this.world.regions[i];
        const c = cloneContent(reg.content);
        for (const f of c.fixtures) {
          if (dim) { f.intensity *= range(r, 0.5, 0.75); if (r() < 0.12) f.off = true; }
          else { f.intensity = Math.min(1.1, f.intensity * range(r, 1.1, 1.3)); }
        }
        props.set(i, { content: c, archetype: reg.archetype, tags: [...new Set([...reg.tags, 'fade'])], persistence: reg.persistence === 'permanent' ? 'permanent' : persist(), consumed: [] });
      }
      this.jobs.push(this.newJob('light', zone, uid, [uid], { gradual: true, fade: range(r, 9, 16), props }));
    } else if (id === 'restructure') {
      regions = this.planRestructure(uid, def, opts.regions);
    } else if (def.tag === 'topology') {
      regions = this.triggerTopology(id, uid, opts.passages);
      if (!regions.length) return null;
    } else if (id === 'bore' || id === 'expand' || id === 'compress' || id === 'duplicate') {
      // a passage is cut into a hidden region and linked into the network. expand: the region
      // becomes a hall reached from a passage in a small room; compress: cramped cells reached
      // from a hall; duplicate: a copy of a room that has a passage, its copy leading elsewhere.
      const o2 = this.observer();
      const ok = (g: { index: number; content: { passages: unknown[] }; persistence: string; lock: string | null }) => !g.content.passages.length && g.persistence !== 'permanent' && !g.lock && instantEligible(this.world.regions[g.index], o2);
      const pool = opts.regions ?? this.world.regions.filter(ok).map((g) => g.index);
      if (!pool.length) return null;
      const free = this.freePassages(o2);
      const big = (p: string) => ['hall', 'hypostyle', 'islands', 'colonnade'].includes(this.world.regions[this.world.passage(p)!.region].archetype);
      let link: string = 'auto';
      if (id === 'expand') link = free.find((p) => !big(p)) ?? (free.length ? pick(r, free) : 'auto');
      if (id === 'compress') link = free.find((p) => big(p)) ?? (free.length ? pick(r, free) : 'auto');
      const params: Record<string, number | string> = { ...sharedParams(r), passage: 'new', link };
      if (id === 'duplicate') {
        const srcs = [...this.world.passages().values()].map((v) => v.region).filter((i) => !pool.includes(i));
        if (!srcs.length) return null;
        const src = pick(r, srcs);
        this.world.remember(this.world.regions[src], this.t);
        params.copyOf = src;
      }
      regions = [pick(r, pool)];
      this.post(regions, { phId: uid, def: id, params, persistence: persist(), at: this.t });
    } else {
      const want = id === 'echo' || id === 'arcade' || id === 'colonnade' ? [1, 2] : id === 'rewire' ? [4, 7] : [2, 4];
      if (id === 'rewire') {
        // reconnect unrelated spaces: scattered regions, each re-cut along its boundary lines
        const pool = this.world.regions.filter((g) => avail(g.index) && !this.zones.inPlayerZone(g.index) && !g.lock).map((g) => g.index);
        for (let k = 0; k < want[1] && pool.length; k++) regions.push(pool.splice(Math.floor(r() * pool.length), 1)[0]);
      } else regions = opts.regions ?? this.pickZone((i) => avail(i) && !this.zones.inPlayerZone(i) && !this.world.regions[i].lock, want[0], want[1], true);
      if (!regions.length) return null;
      const shared = sharedParams(r);
      const stagger = def.presentation === 'instant' && regions.length > 2 && r() < 0.4;
      regions.forEach((i, k) => this.post([i], { phId: uid, def: id, params: shared, persistence: persist(), at: this.t + (stagger ? k * range(r, 1.5, 4) : 0) }));
    }
    this.lastFired[id] = this.t;
    const inst = { uid, def, started: this.t, regions, done: false };
    this.instances.push(inst);
    if (this.instances.length > 60) this.instances.shift();
    this.emit('phenomenon', { uid, def: id, regions });
    if (r() < def.warn) this.warn(regions, def.scale === 'large' ? 2 : 1);
    return inst;
  }

  /** A connected group of regions satisfying `ok`, preferring ones the player has been to. */
  private pickZone(ok: (i: number) => boolean, min: number, max: number, preferVisited = false): number[] {
    const cands = this.world.regions.filter((g) => ok(g.index));
    if (!cands.length) return [];
    const weighted = cands.flatMap((g) => (preferVisited && g.visitedEver ? [g, g, g] : [g]));
    const start = pick(this.rng, weighted);
    const out = [start.index];
    const target = min + Math.floor(this.rng() * (max - min + 1));
    while (out.length < target) {
      const next = out.flatMap((i) => this.world.neighbours(this.world.regions[i]).map((n) => n.index)).filter((i) => !out.includes(i) && ok(i));
      if (!next.length) break;
      out.push(pick(this.rng, next));
    }
    return out;
  }

  /**
   * Large-scale restructuring: one architectural logic over a large patch of the map. Waves move
   * outward ring by ring (sequential); each ring lands together where it can (simultaneous);
   * a couple of distant clusters change on their own (independent). The player's zone is in scope
   * but waits until they have left it.
   */
  private planRestructure(uid: string, def: PhenomenonDef, force?: number[]): number[] {
    const r = this.rng;
    const pr = this.world.regionAt(this.px, this.pz);
    const far = this.world.regions.filter((g) => Math.max(Math.abs(g.i - pr.i), Math.abs(g.j - pr.j)) >= 3);
    const origin = pick(r, far.length ? far : this.world.regions);
    const plan = restructurePlan(r);
    const shared = sharedParams(r);
    const radius = 2 + Math.floor(r() * 2);
    const ctx = this.selectionContext();
    const targets = force ?? this.world.regions.filter((g) => Math.max(Math.abs(g.i - origin.i), Math.abs(g.j - origin.j)) <= radius).map((g) => g.index);
    const scope = new Set(targets);
    for (const i of this.zones.player?.regions ?? []) scope.add(i);
    const ringDelay = range(r, 1.5, 4.5);
    const out: number[] = [];
    let perm = ctx.permanentCount;
    for (const i of scope) {
      const g = this.world.regions[i];
      if (g.persistence === 'permanent') continue;
      const ring = Math.max(Math.abs(g.i - origin.i), Math.abs(g.j - origin.j));
      let p = def.persistence(r, ctx);
      if (p === 'transient' && r() < 0.5) p = 'overwritable';
      if (perm < 5 && r() < 0.04) { p = 'permanent'; perm++; }
      this.post([i], { phId: uid, def: 'restructure', params: { ...shared, arch: plan.archFor(g.i, g.j, this.zones.zoneOf[i]) }, persistence: p, at: this.t + ring * ringDelay / Math.max(1, this.rate / 4) });
      out.push(i);
    }
    // independent distant clusters with their own logic and timing
    const nInd = force ? 0 : 1 + Math.floor(r() * 2);
    for (let k = 0; k < nInd; k++) {
      const pool = this.world.regions.filter((g) => !scope.has(g.index) && g.persistence !== 'permanent');
      if (!pool.length) break;
      const s = pick(r, pool);
      const sub = [s.index, ...this.world.neighbours(s).filter((n) => !scope.has(n.index) && n.persistence !== 'permanent').slice(0, 1 + Math.floor(r() * 2)).map((n) => n.index)];
      const subUid = `${uid}.${k}`;
      const p2 = restructurePlan(r), sh2 = sharedParams(r);
      const delay = range(r, 2, 14) / Math.max(1, this.rate / 4);
      for (const i of sub) {
        scope.add(i);
        const g = this.world.regions[i];
        this.post([i], { phId: subUid, def: 'restructure', params: { ...sh2, arch: p2.archFor(g.i, g.j, this.zones.zoneOf[i]) }, persistence: def.persistence(r, ctx) === 'permanent' ? 'overwritable' : 'ordinary', at: this.t + delay });
        out.push(i);
      }
    }
    this.emit('phenomenon', { uid, def: 'restructure', pattern: plan.pattern, origin: origin.id, regions: out.length });
    return out;
  }

  /** Warning signs: light sag, an electrical sound (sometimes from the wrong side), a flicker. */
  warn(regions: number[] | null, strength: number) {
    const r = this.rng;
    const kind = pick(r, ['sag', 'sag', 'sound', 'sound', 'flicker']);
    let x = this.px + range(r, -20, 20), z = this.pz + range(r, -20, 20);
    if (regions && regions.length && r() < 0.7) {
      const g = this.world.regions[pick(r, regions)];
      x = (g.rect.x0 + g.rect.x1) / 2; z = (g.rect.z0 + g.rect.z1) / 2;
    }
    this.emit('warning', { kind, x, z, strength, sound: pick(r, ['buzz', 'click', 'thud', 'hum-shift']), real: !!regions });
  }

  // ---------------------------------------------------------------- gradual: creeping walls
  /** Find a wall that can creep: free-standing (slides) or with one free end (extends/retracts). */
  findDrift(probe: boolean, only?: number[]): { region: number; motion: Motion } | null {
    const o = this.observer();
    const r = probe ? mulberry32(17) : this.rng;
    const regs = this.world.regions.filter((g) => (!only || only.includes(g.index)) && !g.motion && !g.lock && g.persistence !== 'permanent' && gradualEligible(g, o) && g.content.walls.length);
    if (!regs.length) return null;
    const all = this.world.solids();
    for (let tries = 0; tries < (probe ? 6 : 30); tries++) {
      const g = pick(r, regs);
      const k = Math.floor(r() * g.content.walls.length);
      const w = g.content.walls[k];
      const self = wallSolid(w, g.index);
      const len = w.x1 - w.x0 + (w.z1 - w.z0);
      if (len < 1.5) continue;
      const others = all.filter((s) => !(s.owner === g.index && s.kind === 'wall' && s.x0 === w.x0 && s.z0 === w.z0 && s.x1 === w.x1 && s.z1 === w.z1));
      const near = (x: number, z: number) => others.some((s) => rectGap(rectOf(s), { x0: x, z0: z, x1: x, z1: z }) < CLEAR + 0.1);
      const end0 = !near(w.x0, w.z0), end1 = !near(w.x1, w.z1);
      const touches = others.some((s) => rectGap(rectOf(s), rectOf(self)) < CLEAR);
      const horiz = w.z0 === w.z1;
      let moved: Wall | null = null;
      let motion: Motion | null = null;
      const id = `drift-${this.seq++}`;
      const speed = range(r, 0.035, 0.06);
      if (!touches) {
        const d = range(r, 0.8, 2.0) * (r() < 0.5 ? -1 : 1);
        moved = horiz ? { ...w, z0: w.z0 + d, z1: w.z1 + d } : { ...w, x0: w.x0 + d, x1: w.x1 + d };
        const swept = { x0: Math.min(w.x0, moved.x0) - WALL_T, z0: Math.min(w.z0, moved.z0) - WALL_T, x1: Math.max(w.x1, moved.x1) + WALL_T, z1: Math.max(w.z1, moved.z1) + WALL_T };
        if (others.some((s) => rectGap(rectOf(s), swept) < CLEAR)) continue;
        motion = { id, wall: k, kind: 'slide', dx: horiz ? 0 : d, dz: horiz ? d : 0, ext: 0, anchor: 0, start: 0, duration: Math.min(70, Math.max(18, Math.abs(d) / speed)), progress: 0 };
      } else if (end0 !== end1) {
        // the free end creeps: out into the room, or back toward the fixed end
        const ext = r() < 0.55 ? range(r, 0.6, 1.6) : -Math.min(range(r, 0.6, 1.4), len - 1.2);
        if (Math.abs(ext) < 0.4) continue;
        const freeAtHigh = end1;
        moved = horiz
          ? freeAtHigh ? { ...w, x1: w.x1 + ext } : { ...w, x0: w.x0 - ext }
          : freeAtHigh ? { ...w, z1: w.z1 + ext } : { ...w, z0: w.z0 - ext };
        if (ext < 0 && others.some((s) => rectGap(rectOf(s), rectOf(self)) < CLEAR && rectGap(rectOf(s), rectOf(wallSolid(moved!, 0))) >= CLEAR - 1e-6)) continue;
        const dir = freeAtHigh ? 1 : -1;
        motion = { id, wall: k, kind: 'extend', dx: horiz ? dir : 0, dz: horiz ? 0 : dir, ext, anchor: horiz ? (freeAtHigh ? w.x0 : w.x1) : freeAtHigh ? w.z0 : w.z1, start: 0, duration: Math.min(60, Math.max(15, Math.abs(ext) / speed)), progress: 0 };
      } else continue;
      if (findDefects([wallSolid(moved, g.index)], others, (ow) => (ow === g.index ? grow(g.rect, -0.01) : null)).length) continue;
      if (probe) return { region: g.index, motion };
      return { region: g.index, motion };
    }
    return null;
  }

  private advanceMotions() {
    for (const g of this.world.regions) {
      const m = g.motion;
      if (!m) continue;
      const u = Math.min(1, (this.t - m.start) / m.duration);
      m.progress = u * u * (3 - 2 * u);
      if (u >= 1 && !this.jobs.some((j) => j.kind === 'motion-end' && j.motion?.id === m.id)) {
        const c = cloneContent(g.content);
        c.walls[m.wall] = movedWall(c.walls[m.wall], m);
        const props = new Map<number, Proposal>([[g.index, { content: c, archetype: g.archetype, tags: [...new Set([...g.tags, 'drift'])], persistence: g.persistence, consumed: [] }]]);
        this.jobs.push(this.newJob('motion-end', [g.index], m.id, [m.id], { gradual: true, fade: 2.5, motion: m, props }));
      }
    }
  }

  // ---------------------------------------------------------------- transactions
  private *generate(job: Job): Generator<void, boolean> {
    if (job.kind === 'topology') {
      // the passages may have gone (rebuilt away) since the op was planned: keep what still applies
      job.regions = this.regionsOf([...new Set(job.ops.flatMap((op) => this.world.topo.involved(op)))]);
      return job.regions.length > 0;
    }
    if (job.kind !== 'rebuild') return true;
    const live = job.regions.filter((i) => !this.world.regions[i].lock || this.world.regions[i].lock === job.id);
    if (!live.length) return false;
    job.regions = live;
    const r = mulberry32((this.seed ^ Math.imul(this.seq + 1, 0x27d4eb2d)) >>> 0);
    // (taken now: phenomena triggered while this runs over several frames must not change it)
    const txSeed = (this.seed ^ Math.imul(this.seq + 11, 0x165667b1)) >>> 0;
    const shared = sharedParams(r);
    const recipes = new Map<number, Recipe>();
    const comps = new Map<number, ReturnType<typeof compose>>();
    let allLight = true;
    for (const i of job.regions) {
      const g = this.world.regions[i];
      // every pending intent that is due takes part: overlapping phenomena combine here
      const intents = g.pending.filter((p) => p.at <= this.t);
      if (!intents.length) intents.push({ phId: job.phIds[0], def: 'reshuffle', params: {}, persistence: 'ordinary', at: this.t });
      const c = compose(g, intents, shared, this.world.history, r);
      comps.set(i, c);
      recipes.set(i, c.recipe);
      if (!(c.recipe.mods.includes('keep-interior') && intents.every((x) => x.def === 'dim'))) allLight = false;
    }
    if (allLight) {
      // only the light changes: same rooms, dimmer and partly dead tubes
      job.kind = 'light';
      for (const i of job.regions) {
        const g = this.world.regions[i];
        const cc = comps.get(i)!;
        const c = cloneContent(g.content);
        for (const f of c.fixtures) { f.intensity *= range(r, 0.45, 0.65); if (r() < 0.3) f.off = true; }
        job.props.set(i, { content: c, archetype: g.archetype, tags: [...new Set([...g.tags, ...cc.tags])], persistence: cc.persistence, consumed: cc.consumed });
      }
    } else {
      const res = yield* generateTxSteps(this.world, recipes, txSeed);
      if (!res) return false;
      job.ops = this.linkOps(job, comps, res.contents, r);
      for (const i of job.regions) {
        const cc = comps.get(i)!;
        job.props.set(i, { content: res.contents.get(i)!, archetype: cc.recipe.archetype === 'echo' && cc.recipe.source ? `echo:${this.world.regions[cc.recipe.source.from].id}` : cc.recipe.archetype, tags: cc.tags, persistence: cc.persistence, consumed: cc.consumed });
      }
    }
    return true;
  }

  /**
   * Topology that rides on a rebuild: a new passage is spliced into the network (into a chosen
   * passage's loop, or any free one's), and a kept passage may be relinked by ordinary turnover.
   * Only passages that are free now are used; at commit any op that is no longer free is dropped
   * (the new passage then simply stays an ordinary corridor).
   */
  private linkOps(job: Job, comps: Map<number, ReturnType<typeof compose>>, contents: Map<number, import('./types').RegionContent>, r: Rng): TopoOp[] {
    const ops: TopoOp[] = [];
    const o = this.observer();
    const inTx = new Set(job.regions);
    const free = this.freePassages(o, job.id).filter((p) => !inTx.has(this.world.passage(p)!.region));
    const used = new Set<string>();
    const pickFree = () => { const c = free.filter((p) => !used.has(p)); if (!c.length) return null; const p = pick(r, c); used.add(p); return p; };
    for (const i of job.regions) {
      const params = comps.get(i)!.recipe.params;
      const before = new Set(this.world.regions[i].content.passages.map((p) => p.id));
      for (const p of contents.get(i)!.passages) {
        if (!before.has(p.id) && params.link !== undefined) {
          const t = params.link === 'auto' ? pickFree() : free.includes(params.link as string) ? (used.add(params.link as string), params.link as string) : pickFree();
          if (t) ops.push({ kind: 'swap', a: p.id, b: t });
        } else if (before.has(p.id) && params.relink) {
          const t = pickFree();
          if (t) ops.push(r() < 0.3 ? { kind: 'straighten', a: p.id } : { kind: 'swap', a: p.id, b: t });
        }
      }
    }
    return ops;
  }

  private snapshotDeps(job: Job) {
    job.deps.clear();
    const touch = new Set(job.regions);
    for (const i of job.regions) for (const n of this.world.regions) if (rectGap(n.bounds, this.world.regions[i].bounds) < 2) touch.add(n.index);
    for (const i of touch) job.deps.set(i, this.world.regions[i].version);
  }
  private depsValid(job: Job) { for (const [i, v] of job.deps) if (this.world.regions[i].version !== v) return false; return true; }

  private canCommit(job: Job, o: ObserverState): boolean {
    if (job.kind === 'topology') return job.ops.every((op) => this.opAllowed(op, o, job.id));
    if (this.adapter.busy()) return false;
    if (job.gradual) return job.regions.every((i) => gradualEligible(this.world.regions[i], o, job.id) || job.kind === 'motion-end' || job.kind === 'light');
    return job.regions.every((i) => instantEligible(this.world.regions[i], o, job.id));
  }

  private release(job: Job) { for (const i of job.regions) if (this.world.regions[i].lock === job.id) this.world.regions[i].lock = null; }

  private reset(job: Job) {
    job.state = 'new'; job.it = undefined; job.gen = undefined; job.prepared = undefined; job.waitingSince = undefined;
    if (job.kind === 'rebuild') job.props.clear();
    this.release(job);
  }

  runJobs(budgetMs: number, now: () => number) {
    const o = this.observer();
    const start = now();
    // drop jobs whose regions all vanished from scope
    let active = this.jobs.find((j) => j.state !== 'new');
    if (!active) {
      // next job whose regions may change now (gradual ones may wait in view)
      active = this.jobs.find((j) => (j.notBefore ?? 0) <= this.t && (j.kind === 'motion-end' || j.kind === 'light' || j.kind === 'motion-start' || (j.kind === 'topology' ? j.ops.every((op) => this.opAllowed(op, o)) : j.regions.some((i) => instantEligible(this.world.regions[i], o)))));
      if (!active) return;
      if (active.kind === 'rebuild') active.regions = active.regions.filter((i) => instantEligible(this.world.regions[i], o));
      active.state = 'generating';
      active.gen = active.regions.length ? this.generate(active) : undefined;
    }
    if (active.state === 'generating') {
      let ok = false;
      if (active.gen)
        for (;;) {
          const s = active.gen.next();
          if (s.done) { ok = s.value; break; }
          if (budgetMs > 0 && now() - start > budgetMs) return;
        }
      active.gen = undefined;
      if (!ok) {
        active.failures++;
        this.emit('abort', { job: active.id, label: active.label, reason: 'generation' });
        this.jobs.splice(this.jobs.indexOf(active), 1);
        // the intents stay pending; a later attempt uses a different seed. Give up after a few.
        for (const i of active.regions) {
          const g = this.world.regions[i];
          for (const p of g.pending) if (active.phIds.includes(p.phId)) p.at = this.t + 3 / this.rate;
          if (active.failures > 2 || this.t - (g.pending[0]?.at ?? this.t) > 120) g.pending = g.pending.filter((p) => !active!.phIds.includes(p.phId));
        }
        return;
      }
      for (const i of active.regions) this.world.regions[i].lock = active.id;
      this.snapshotDeps(active);
      active.state = 'preparing';
      active.it = this.adapter.prepare(active);
      active.preparedEpoch = this.world.epoch;
    }
    if (active.state === 'preparing') {
      for (;;) {
        const s = active.it!.next();
        if (s.done) { active.state = 'prepared'; active.prepared = s.value; active.waitingSince = this.t; break; }
        if (budgetMs > 0 && now() - start > budgetMs) return;
      }
    }
    if (active.state === 'prepared') {
      if (!this.depsValid(active) || active.preparedEpoch !== this.world.epoch) { this.reset(active); return; }
      if (!this.canCommit(active, this.observer())) {
        // it may not land while seen: try again later instead of blocking everything else
        if (this.t - (active.waitingSince ?? this.t) > (active.gradual ? 30 : 4)) {
          this.reset(active);
          this.jobs.splice(this.jobs.indexOf(active), 1);
          this.jobs.push(active);
        }
        return;
      }
      this.commit(active);
    }
  }

  private commit(job: Job) {
    const o = this.observer();
    if (job.kind === 'topology') {
      const changed = this.world.applyTopology(job.ops, this.t);
      this.afterTopology();
      this.emit('topology', { job: job.id, label: job.label, ops: job.ops.map((x) => x.kind), changed, regions: job.regions.map((i) => this.world.regions[i].id) });
      this.commits++;
      this.release(job);
      this.jobs.splice(this.jobs.indexOf(job), 1);
      this.finishInstances(job);
      return;
    }
    if (job.kind === 'motion-start') {
      const g = this.world.regions[job.regions[0]];
      this.adapter.commit(job, job.prepared);
      g.motion = { ...job.motion!, start: this.t, progress: 0 };
      this.emit('motion-start', { region: g.id, kind: g.motion.kind, duration: g.motion.duration });
    } else {
      // record which of the committed regions were visible: instant changes must never be
      if (!job.gradual) for (const i of job.regions) if (this.visible[i] || this.t - this.world.regions[i].lastSeen < HIDE_TIME) throw new Error(`visible commit ${this.world.regions[i].id}`);
      // ops that would now touch something in reach are dropped; the rest land with the geometry
      const ops = job.ops.filter((op) => this.opAllowed(op, o, job.id));
      const moved = [...job.props.keys()].map((i) => this.world.regions[i].bounds);
      this.world.apply(job.props, this.t, ops);
      for (const i of job.props.keys()) moved.push(this.world.regions[i].bounds);
      for (const i of job.regions) { if (job.kind === 'motion-end') this.world.regions[i].motion = null; }
      this.adapter.commit(job, job.prepared);
      // (only the cells under the changed regions' old and new bounds are redone)
      this.cells.update(this.world.regions, moved);
      this.afterTopology();
      if (ops.length) this.emit('topology', { job: job.id, label: job.label, ops: ops.map((x) => x.kind), with: 'geometry', regions: job.regions.map((i) => this.world.regions[i].id) });
      this.commits++;
      this.emit(job.kind === 'motion-end' ? 'motion-end' : 'commit', {
        job: job.id, label: job.label, kind: job.kind, regions: job.regions.map((i) => this.world.regions[i].id),
        archetypes: job.regions.map((i) => this.world.regions[i].archetype), tags: job.regions.map((i) => this.world.regions[i].tags.join('+')),
        visible: job.regions.filter((i) => this.visible[i]).length,
      });
      this.finishInstances(job);
    }
    this.release(job);
    const k = this.jobs.indexOf(job);
    if (k >= 0) this.jobs.splice(k, 1);
  }

  private afterTopology() {
    this.graph = logicalGraph(this.world);
    this.dist = graphDistances(this.graph, this.world.regionAt(this.px, this.pz).index);
  }

  /** A large change that has fully landed re-groups the zones (by the new logical connectivity). */
  private finishInstances(job: Job) {
    for (const ph of job.phIds) {
      const inst = this.instances.find((x) => x.uid === ph || ph.startsWith(x.uid + '.'));
      if (!inst) continue;
      const open = this.world.regions.some((g) => g.pending.some((p) => p.phId === inst.uid || p.phId.startsWith(inst.uid + '.')))
        || this.jobs.some((j) => j !== job && j.phIds.some((x) => x === inst.uid || x.startsWith(inst.uid + '.')));
      if (!open) {
        inst.done = true;
        if (inst.def.scale === 'large') this.zones.recluster(this.world, this.rng);
      }
    }
  }

  /** Pending work summary (debug overlay, tests). */
  status() {
    return {
      t: this.t, moveTime: this.moveTime, commits: this.commits, jobs: this.jobs.map((j) => `${j.label}:${j.state}`),
      pending: this.world.regions.filter((g) => g.pending.length).map((g) => `${g.id}:${g.pending.map((p) => p.def).join('+')}`),
      playerZone: this.zones.player?.regions.map((i) => this.world.regions[i].id),
      motions: this.world.regions.filter((g) => g.motion).map((g) => g.id),
      topology: this.world.topo.links().map(([a, b]) => `${a}>${b}`),
      inPassage: this.inPassage,
    };
  }
}

/** Wall at the end of a motion. */
export function movedWall(w: Wall, m: Motion): Wall {
  if (m.kind === 'slide') return { x0: w.x0 + m.dx, z0: w.z0 + m.dz, x1: w.x1 + m.dx, z1: w.z1 + m.dz };
  if (m.dx > 0) return { ...w, x1: w.x1 + m.ext };
  if (m.dx < 0) return { ...w, x0: w.x0 - m.ext };
  if (m.dz > 0) return { ...w, z1: w.z1 + m.ext };
  return { ...w, z0: w.z0 - m.ext };
}

export { RN, contentSolids };
export type { Rect };
