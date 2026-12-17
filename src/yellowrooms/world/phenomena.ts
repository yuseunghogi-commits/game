// Phenomenon definitions, context-adaptive selection and composition.
// Selection: every definition scores itself against the current context; incompatible ones score
// zero; one is drawn from the rest by weight. Composition: intents from different phenomena that
// meet in the same region are resolved together into one recipe, sometimes into an architecture
// none of them makes alone (elongate + colonnade -> nave). Each region keeps the ids of every
// phenomenon that shaped it.
import { Rng, pick, range } from '../rng';
import type { Recipe } from './generate';
import type { Intent, Persistence, RegionState } from './types';
import type { Snapshot } from './world';

export type Scale = 'ordinary' | 'special' | 'large';
export type Presentation = 'instant' | 'gradual' | 'mixed';

export interface SelectionContext {
  t: number;
  /** regions that could take a change soon (hidden, not in the player's zone, unlocked) */
  hiddenCandidates: number;
  /** regions in or next to the player's sight, outside the player's own region */
  nearVisible: number;
  archetypeCounts: Record<string, number>;
  lastFired: Record<string, number>;
  active: number;
  historyAvailable: number;
  movableWalls: number;
  permanentCount: number;
  playerArchetype: string;
  /** passages whose links could change now (they and everything they lead to are out of reach) */
  freePassages: number;
  /** of those, how many are not ordinary corridors */
  freeLinked: number;
  /** cycles of length >= 3 among them */
  freeLoops: number;
  /** all passages */
  passages: number;
}

export interface PhenomenonDef {
  id: string;
  scale: Scale;
  presentation: Presentation;
  /** shape-changing tag carried into composition */
  tag: string;
  weight(c: SelectionContext): number;
  persistence(r: Rng, c: SelectionContext): Persistence;
  /** chance to give a warning sign before it lands */
  warn: number;
}

const since = (c: SelectionContext, id: string) => c.t - (c.lastFired[id] ?? -1e9);
const cool = (c: SelectionContext, id: string, s: number) => (since(c, id) < s ? 0 : 1);

export const PHENOMENA: PhenomenonDef[] = [
  { id: 'elongate', scale: 'special', presentation: 'instant', tag: 'elongate', warn: 0.5,
    weight: (c) => (c.hiddenCandidates >= 2 ? 1.2 : 0) * cool(c, 'elongate', 40) * (c.playerArchetype === 'gallery' ? 0.5 : 1),
    persistence: (r) => (r() < 0.15 ? 'permanent' : 'overwritable') },
  { id: 'hollow', scale: 'special', presentation: 'instant', tag: 'hollow', warn: 0.45,
    weight: (c) => (c.hiddenCandidates >= 2 ? 1.1 : 0) * cool(c, 'hollow', 40) * ((c.archetypeCounts.hall ?? 0) > 10 ? 0.4 : 1),
    persistence: (r) => (r() < 0.6 ? 'overwritable' : 'ordinary') },
  { id: 'subdivide', scale: 'special', presentation: 'instant', tag: 'subdivide', warn: 0.45,
    weight: (c) => (c.hiddenCandidates >= 1 ? 1.0 : 0) * cool(c, 'subdivide', 40) * ((c.archetypeCounts.cells ?? 0) > 8 ? 0.4 : 1),
    persistence: (r) => (r() < 0.5 ? 'overwritable' : 'ordinary') },
  { id: 'colonnade', scale: 'special', presentation: 'instant', tag: 'colonnade', warn: 0.4,
    // restraint: pillars are a variation, not a theme
    weight: (c) => (c.hiddenCandidates >= 1 && (c.archetypeCounts.colonnade ?? 0) + (c.archetypeCounts.hypostyle ?? 0) + (c.archetypeCounts.nave ?? 0) < 5 ? 0.55 : 0) * cool(c, 'colonnade', 90),
    persistence: (r) => (r() < 0.2 ? 'permanent' : 'overwritable') },
  { id: 'arcade', scale: 'special', presentation: 'instant', tag: 'arcade', warn: 0.4,
    weight: (c) => (c.hiddenCandidates >= 1 && (c.archetypeCounts.arcade ?? 0) + (c.archetypeCounts['arcade-gallery'] ?? 0) + (c.archetypeCounts.screens ?? 0) < 4 ? 0.45 : 0) * cool(c, 'arcade', 120),
    persistence: (r) => (r() < 0.2 ? 'permanent' : 'overwritable') },
  { id: 'echo', scale: 'special', presentation: 'instant', tag: 'echo', warn: 0.25,
    weight: (c) => (c.hiddenCandidates >= 1 && c.historyAvailable > 0 ? 1.1 : 0) * cool(c, 'echo', 30),
    persistence: (r) => (r() < 0.6 ? 'transient' : 'overwritable') },
  { id: 'rewire', scale: 'special', presentation: 'instant', tag: 'rewire', warn: 0.35,
    weight: (c) => (c.hiddenCandidates >= 3 ? 0.9 : 0) * cool(c, 'rewire', 45),
    persistence: () => 'ordinary' },
  { id: 'dim', scale: 'special', presentation: 'instant', tag: 'dim', warn: 0.6,
    weight: (c) => (c.hiddenCandidates >= 1 ? 0.6 : 0) * cool(c, 'dim', 60),
    persistence: (r) => (r() < 0.6 ? 'transient' : 'overwritable') },
  { id: 'drift', scale: 'special', presentation: 'gradual', tag: 'drift', warn: 0.3,
    weight: (c) => (c.movableWalls > 0 ? 0.9 : 0) * cool(c, 'drift', 35),
    persistence: () => 'ordinary' },
  { id: 'fade', scale: 'special', presentation: 'gradual', tag: 'fade', warn: 0.5,
    weight: (c) => (c.nearVisible > 0 ? 0.6 : 0) * cool(c, 'fade', 70),
    persistence: (r) => (r() < 0.5 ? 'transient' : 'ordinary') },
  // ---- topology: where seams lead. No geometry changes; never in or through the player's zone.
  { id: 'relink', scale: 'special', presentation: 'instant', tag: 'topology', warn: 0.3,
    weight: (c) => (c.freePassages >= 2 ? 1.0 : 0) * cool(c, 'relink', 25),
    persistence: () => 'ordinary' },
  { id: 'loop', scale: 'special', presentation: 'instant', tag: 'topology', warn: 0.3,
    weight: (c) => (c.freePassages >= 3 ? 0.7 : 0) * cool(c, 'loop', 50),
    persistence: () => 'ordinary' },
  { id: 'reverse', scale: 'special', presentation: 'instant', tag: 'topology', warn: 0.2,
    weight: (c) => (c.freeLoops > 0 ? 0.6 : 0) * cool(c, 'reverse', 50),
    persistence: () => 'ordinary' },
  { id: 'straighten', scale: 'special', presentation: 'instant', tag: 'topology', warn: 0.1,
    // ordinary corridors keep the strange ones meaningful: undo some links now and then
    weight: (c) => (c.freeLinked >= 2 && c.freeLinked > c.freePassages * 0.6 ? 0.8 : c.freeLinked > 0 ? 0.25 : 0) * cool(c, 'straighten', 40),
    persistence: () => 'ordinary' },
  // ---- passages appear: geometry and topology together
  { id: 'bore', scale: 'special', presentation: 'instant', tag: 'bore', warn: 0.35,
    weight: (c) => (c.hiddenCandidates >= 1 && c.passages < 14 ? 0.8 : 0) * cool(c, 'bore', 45),
    persistence: (r) => (r() < 0.4 ? 'overwritable' : 'ordinary') },
  { id: 'duplicate', scale: 'special', presentation: 'instant', tag: 'echo', warn: 0.2,
    // the same room again somewhere else, its passage leading somewhere else
    weight: (c) => (c.hiddenCandidates >= 1 && c.passages >= 2 && c.passages < 15 ? 0.6 : 0) * cool(c, 'duplicate', 60),
    persistence: (r) => (r() < 0.5 ? 'transient' : 'overwritable') },
  { id: 'expand', scale: 'special', presentation: 'instant', tag: 'hollow', warn: 0.35,
    // a narrow service passage out of a small room opens on a large hall
    weight: (c) => (c.hiddenCandidates >= 2 && c.passages < 15 && c.freePassages >= 1 ? 0.6 : 0) * cool(c, 'expand', 60),
    persistence: (r) => (r() < 0.5 ? 'overwritable' : 'ordinary') },
  { id: 'compress', scale: 'special', presentation: 'instant', tag: 'subdivide', warn: 0.35,
    // the same passage, from a hall, ends in a cramped warren
    weight: (c) => (c.hiddenCandidates >= 2 && c.passages < 15 && c.freePassages >= 1 ? 0.5 : 0) * cool(c, 'compress', 60),
    persistence: (r) => (r() < 0.5 ? 'overwritable' : 'ordinary') },
  { id: 'tangle', scale: 'large', presentation: 'mixed', tag: 'topology', warn: 0.7,
    weight: () => 1,
    persistence: () => 'ordinary' },
  { id: 'restructure', scale: 'large', presentation: 'mixed', tag: 'restructure', warn: 0.8,
    weight: () => 1,
    persistence: (r) => { const k = r(); return k < 0.7 ? 'overwritable' : k < 0.9 ? 'ordinary' : 'transient'; } },
];
export const DEF = Object.fromEntries(PHENOMENA.map((d) => [d.id, d])) as Record<string, PhenomenonDef>;

/** Draw one special phenomenon among the compatible ones (weight > 0). */
export function selectPhenomenon(c: SelectionContext, r: Rng): PhenomenonDef | null {
  const cands = PHENOMENA.filter((d) => d.scale === 'special').map((d) => [d, d.weight(c)] as const).filter(([, w]) => w > 0);
  const total = cands.reduce((s, [, w]) => s + w, 0);
  if (!total) return null;
  let x = r() * total;
  for (const [d, w] of cands) { if ((x -= w) <= 0) return d; }
  return cands[cands.length - 1][0];
}

// ------------------------------------------------------------------ composition
/** Pairs of shape tags that make an architecture neither makes alone. Unordered. */
const PAIRS: [string, string, string][] = [
  ['elongate', 'colonnade', 'nave'],
  ['elongate', 'arcade', 'arcade-gallery'],
  ['elongate', 'subdivide', 'gallery-cells'],
  ['hollow', 'subdivide', 'islands'],
  ['hollow', 'colonnade', 'hypostyle'],
  ['hollow', 'arcade', 'screens'],
];
const BASE: Record<string, string> = { elongate: 'gallery', hollow: 'hall', subdivide: 'cells', colonnade: 'colonnade', arcade: 'arcade', reshuffle: 'office' };
/** What the current architecture contributes when it meets a new phenomenon. */
const STATE_TAG: Record<string, string> = { gallery: 'elongate', hall: 'hollow', cells: 'subdivide', colonnade: 'colonnade', arcade: 'arcade', hypostyle: 'colonnade', islands: 'subdivide' };

export interface Composition { recipe: Recipe; tags: string[]; persistence: Persistence; consumed: string[]; linesOnly: boolean }

/** Topology-bearing phenomena borrow a shape tag for the architecture they ask for. */
const SHAPE_OF: Record<string, string> = { expand: 'hollow', compress: 'subdivide' };

export function compose(region: RegionState, intents: Intent[], shared: Record<string, number | string>, history: Snapshot[], r: Rng): Composition {
  const defs = intents.map((i) => SHAPE_OF[i.def] ?? (i.def === 'duplicate' ? 'echo' : i.def));
  const shape = [...new Set(defs.filter((d) => d in BASE && d !== 'reshuffle'))];
  const mods: string[] = [];
  if (defs.includes('dim')) mods.push('dim');
  let archetype = 'office';
  let source: Snapshot | undefined;
  const findPair = (a: string, b: string) => PAIRS.find(([p, q]) => (p === a && q === b) || (p === b && q === a))?.[2];
  const dup = intents.find((i) => i.def === 'duplicate')?.params.copyOf;
  if (defs.includes('echo')) {
    const src = dup !== undefined ? history.filter((h) => h.from === Number(dup)).slice(-1) : history.filter((h) => h.from !== region.index && Math.abs((h.from % 8) - region.i) + Math.abs(Math.floor(h.from / 8) - region.j) > 1);
    source = src.length ? pick(r, src) : undefined;
    archetype = source ? 'echo' : 'office';
    mods.push('mirror');
    // other phenomena bend the copy instead of replacing it
    if (shape.includes('hollow')) mods.push('thin');
    if (shape.includes('subdivide')) mods.push('dense');
  } else if (shape.length >= 2) {
    let found: string | undefined;
    for (let a = 0; a < shape.length && !found; a++) for (let b = a + 1; b < shape.length && !found; b++) found = findPair(shape[a], shape[b]);
    archetype = found ?? BASE[shape[shape.length - 1]];
  } else if (shape.length === 1) {
    // the current state takes part: a gallery that is subdivided becomes corridor-and-cells
    const st = STATE_TAG[region.archetype];
    archetype = (st && st !== shape[0] ? findPair(shape[0], st) : undefined) ?? BASE[shape[0]];
  } else if (defs.includes('restructure')) {
    archetype = (intents.find((i) => i.def === 'restructure')!.params.arch as string) ?? 'office';
  } else archetype = defs.includes('dim') && !defs.includes('reshuffle') ? region.archetype : 'office';
  // restructure carries its own architecture; anything else meeting it there combines with it
  const rs = intents.find((i) => i.def === 'restructure');
  if (rs && shape.length === 1) archetype = findPair(shape[0], STATE_TAG[rs.params.arch as string] ?? '') ?? archetype;
  const linesOnly = defs.every((d) => d === 'rewire' || d === 'dim') && defs.includes('rewire');
  const keepInterior = defs.every((d) => d === 'dim');
  if (keepInterior || linesOnly) mods.push('keep-interior');
  // persistence: the strongest claim wins (permanent > overwritable > transient > ordinary)
  const rank: Record<Persistence, number> = { ordinary: 0, transient: 1, overwritable: 2, permanent: 3 };
  let persistence: Persistence = 'ordinary';
  for (const i of intents) if (rank[i.persistence] > rank[persistence]) persistence = i.persistence;
  const params: Record<string, number | string> = { ...shared };
  for (const i of intents) Object.assign(params, i.params);
  // ordinary reconstruction also re-routes: a region's passage may be relinked when it is rebuilt,
  // and now and then a passage is cut into a region that had none (linked somewhere unrelated)
  if (params.passage === undefined && !keepInterior && !linesOnly) {
    if (region.content.passages.length) { if (r() < 0.35) params.relink = 1; }
    else if (defs.every((d) => d === 'reshuffle') && r() < 0.08) { params.passage = 'new'; params.link = 'auto'; }
  }
  const tags = [...new Set(intents.map((i) => i.def))];
  return { recipe: { archetype, params, mods, source }, tags, persistence, consumed: [...new Set(intents.map((i) => i.phId))], linesOnly: linesOnly || keepInterior };
}

/** Architecture plan for a large-scale restructuring: one logic laid over a band or patch of the map. */
export function restructurePlan(r: Rng): { pattern: string; archFor: (i: number, j: number, zone: number) => string } {
  const pattern = pick(r, ['galleries', 'halls', 'cells', 'mixed']);
  const alt = range(r, 0, 1);
  return {
    pattern,
    archFor: (i, j, zone) => {
      switch (pattern) {
        case 'galleries': return (i + j) % 5 === 0 ? 'hall' : (i * 5 + j) % 7 === 0 ? 'gallery-cells' : 'gallery';
        case 'halls': return ['hall', 'islands', 'office', 'hall', 'hypostyle', 'islands'][(zone + i * 7 + j * 3) % 6];
        case 'cells': return (i * 3 + j) % 4 === 0 ? 'gallery-cells' : 'cells';
        default: return ['gallery', 'hall', 'cells', 'office'][(zone + Math.floor(alt * 4)) % 4];
      }
    },
  };
}
