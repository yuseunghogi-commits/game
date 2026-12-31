// Client state. The server is the only source of truth; this is the last snapshot it sent.
export const S = { me: null, events: [], members: [], notices: [], last: 0, read: 0, offset: 0, offline: !navigator.onLine, busy: false, stale: false, trail: [] };

const listeners = new Set();
export const onChange = f => { listeners.add(f); return () => listeners.delete(f); };
export const emit = what => listeners.forEach(f => f(what));

// Requests are numbered when they start, so a slow old answer never replaces a newer one.
let started = 0, applied = 0;
export const ticket = () => ++started;

export const now = () => Math.floor(Date.now() / 1000) + S.offset;
export const feverLeft = () => S.me ? Math.max(0, S.me.fever_until - now()) : 0;

export function apply(data, no) {
  if (no < applied) return false;
  applied = no;
  S.offset = data.server_now - Math.floor(Date.now() / 1000);
  if (data.me) {
    if (S.me && S.me.season !== data.me.season) { S.events = []; S.last = 0; }
    S.me = data.me;
  }
  if (data.members) {
    S.members = data.members;
    const mine = S.members.find(m => m.id === S.me.id);
    if (mine) S.read = Math.max(S.read, mine.read);
  }
  // Only a sync answer moves S.last: it holds everything newer than what we asked for.
  if (data.events) { addEvents(data.events); S.last = Math.max(S.last, data.last_event_id); }
  if (data.notices) S.notices = data.notices;
  return true;
}
export function addEvents(list) {
  const known = new Set(S.events.map(e => e.id)), fresh = list.filter(e => !known.has(e.id));
  if (fresh.length) S.events = [...S.events, ...fresh].sort((a, b) => a.id - b.id).slice(-200);
}
// Messages from friends that this player has not looked at yet.
export const unread = () => S.me ? S.events.filter(e => e.id > S.read && e.player_id !== S.me.id).length : 0;

export function reset() { Object.assign(S, { me: null, events: [], members: [], notices: [], last: 0, read: 0 }); applied = ++started; }

// Some browsers refuse storage in private windows or inside another page.
export const stored = { get(k) { try { return localStorage.getItem(k); } catch { return null; } }, set(k, v) { try { localStorage.setItem(k, v); } catch { /* the choice lasts until the page closes */ } } };
const chosen = {};
const pref = k => chosen[k] || stored.get(k), choose = (k, v) => { chosen[k] = v ? "on" : "off"; stored.set(k, chosen[k]); };
export const prefs = {
  get sound() { return pref("sound") === "on"; },
  set sound(v) { choose("sound", v); },
  get vibrate() { return pref("vibrate") !== "off"; },
  set vibrate(v) { choose("vibrate", v); },
};
export const calm = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
