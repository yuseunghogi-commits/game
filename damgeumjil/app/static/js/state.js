// Client state. The server is the only source of truth; this is the last snapshot it sent.
export const S = { me: null, events: [], notices: [], last: 0, offset: 0, offline: !navigator.onLine, busy: false };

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
  if (data.me) S.me = data.me;
  if (data.events) mergeEvents(data.events);
  if (data.notices) S.notices = data.notices;
  return true;
}
function mergeEvents(list) {
  const known = new Set(S.events.map(e => e.id));
  const fresh = list.filter(e => !known.has(e.id));
  if (!fresh.length) return;
  S.events = [...S.events, ...fresh].sort((a, b) => a.id - b.id).slice(-120);
  S.last = S.events[S.events.length - 1].id;
}
export function reset() { S.me = null; S.events = []; S.notices = []; S.last = 0; applied = ++started; }

export const prefs = {
  get sound() { return localStorage.getItem("sound") === "on"; },
  set sound(v) { localStorage.setItem("sound", v ? "on" : "off"); },
  get vibrate() { return localStorage.getItem("vibrate") !== "off"; },
  set vibrate(v) { localStorage.setItem("vibrate", v ? "on" : "off"); },
};
export const calm = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
