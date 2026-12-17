// Spatial topology: where each passage's seam leads. Independent of the room geometry.
//
// The links form a permutation σ over passages. Crossing passage p's seam towards lane A's end
// (+u) continues in passage σ(p); crossing it the other way continues in σ⁻¹(p). So a route can
// always be walked back — until σ changes. A fixed point (σ(p) = p) is an ordinary corridor that
// just leads to its own other mouth. Cycles of length 2 and more join distant places, and walking
// on through a cycle comes back round to where it began by another way (a loop).
//
// Every change is an operation on σ that keeps it a permutation (swap two destinations, take a
// passage out of its cycle, make a cycle, reverse a cycle, shuffle a set), so concurrent or
// overlapping changes compose into new configurations and can never leave a dangling link.
import { Rng, mulberry32 } from '../rng';

export type TopoOp =
  | { kind: 'swap'; a: string; b: string } // exchange where a and b lead (merges or splits cycles)
  | { kind: 'straighten'; a: string } // a becomes an ordinary corridor again
  | { kind: 'cycle'; ids: string[] } // join these into one loop, in this order
  | { kind: 'reverse'; a: string } // every link of a's cycle runs the other way
  | { kind: 'shuffle'; ids: string[]; seed: number }; // re-deal the destinations of a set

export interface TopoChange { t: number; op: TopoOp['kind']; changed: [string, string, string][] }

export class Topology {
  private fwd = new Map<string, string>();
  private inv = new Map<string, string>();
  version = 0;
  log: TopoChange[] = [];

  ids(): string[] { return [...this.fwd.keys()].sort(); }
  has(id: string) { return this.fwd.has(id); }
  next(id: string): string { return this.fwd.get(id) ?? id; }
  prev(id: string): string { return this.inv.get(id) ?? id; }
  /** destination when crossing id's seam in direction dir (+1 / -1) */
  through(id: string, dir: number): string { return dir > 0 ? this.next(id) : this.prev(id); }
  /** the cycle containing id (length 1 for an ordinary corridor) */
  cycle(id: string): string[] {
    const out = [id];
    for (let c = this.next(id); c !== id && out.length < 999; c = this.next(c)) out.push(c);
    return out;
  }
  /** links that are not ordinary (σ(p) != p) */
  links(): [string, string][] { return this.ids().filter((p) => this.next(p) !== p).map((p) => [p, this.next(p)]); }

  private set(a: string, b: string) { this.fwd.set(a, b); this.inv.set(b, a); }

  /** Keep σ a permutation over exactly `ids`: vanished passages are spliced out of their cycle, new ones start ordinary. */
  sync(ids: string[]): boolean {
    const want = new Set(ids);
    let changed = false;
    for (const p of [...this.fwd.keys()]) {
      if (want.has(p)) continue;
      const a = this.prev(p), b = this.next(p);
      this.fwd.delete(p); this.inv.delete(p);
      if (a !== p) this.set(a, b === p ? a : b);
      changed = true;
    }
    for (const p of want) if (!this.fwd.has(p)) { this.set(p, p); changed = true; }
    if (changed) this.version++;
    return changed;
  }

  /** Passages whose crossing behaviour an op changes (for eligibility checks). */
  involved(op: TopoOp): string[] {
    const s = new Set<string>();
    const add = (p: string) => { if (this.has(p)) { s.add(p); s.add(this.next(p)); s.add(this.prev(p)); } };
    switch (op.kind) {
      case 'swap': add(op.a); add(op.b); break;
      case 'straighten': add(op.a); break;
      case 'reverse': for (const p of this.cycle(op.a)) add(p); break;
      case 'cycle': case 'shuffle': for (const p of op.ids) add(p); break;
    }
    return [...s];
  }

  /** Apply one op. Invalid parts (vanished passages) are skipped. Returns the changed links. */
  apply(op: TopoOp, t = 0): [string, string, string][] {
    const before = new Map(this.fwd);
    switch (op.kind) {
      case 'swap': {
        if (!this.has(op.a) || !this.has(op.b) || op.a === op.b) break;
        const na = this.next(op.a), nb = this.next(op.b);
        this.set(op.a, nb); this.set(op.b, na);
        break;
      }
      case 'straighten': {
        if (!this.has(op.a)) break;
        const a = this.prev(op.a), b = this.next(op.a);
        if (a === op.a) break;
        this.set(a, b); this.set(op.a, op.a);
        break;
      }
      case 'cycle': {
        const ids = [...new Set(op.ids.filter((p) => this.has(p)))];
        if (ids.length < 2) break;
        for (const p of ids) this.apply({ kind: 'straighten', a: p });
        ids.forEach((p, k) => this.set(p, ids[(k + 1) % ids.length]));
        break;
      }
      case 'reverse': {
        if (!this.has(op.a)) break;
        const c = this.cycle(op.a);
        if (c.length < 3) break; // a 2-cycle reversed is itself
        c.forEach((p, k) => this.set(p, c[(k - 1 + c.length) % c.length]));
        break;
      }
      case 'shuffle': {
        const ids = [...new Set(op.ids.filter((p) => this.has(p)))];
        if (ids.length < 2) break;
        const r: Rng = mulberry32(op.seed);
        const images = ids.map((p) => this.next(p));
        for (let k = images.length - 1; k > 0; k--) { const j = Math.floor(r() * (k + 1)); [images[k], images[j]] = [images[j], images[k]]; }
        ids.forEach((p, k) => this.set(p, images[k]));
        break;
      }
    }
    const changed: [string, string, string][] = [];
    for (const [p, q] of this.fwd) if (before.get(p) !== q) changed.push([p, before.get(p) ?? p, q]);
    if (changed.length) { this.version++; this.log.push({ t, op: op.kind, changed }); if (this.log.length > 200) this.log.shift(); }
    return changed;
  }

  /** Is σ a permutation (every passage has exactly one destination and one origin)? */
  valid(): boolean {
    const seen = new Set<string>();
    for (const [p, q] of this.fwd) { if (!this.fwd.has(q) || seen.has(q) || this.inv.get(q) !== p) return false; seen.add(q); }
    return seen.size === this.fwd.size;
  }

  clone(): Topology {
    const t = new Topology();
    for (const [p, q] of this.fwd) t.set(p, q);
    t.version = this.version;
    return t;
  }
  digest(): string { return this.ids().map((p) => `${p}>${this.next(p)}`).join(','); }
}
