// Talks to the server. An action keeps ONE request id until its result is known.
// solo/js/api.js takes this file's place in the version that runs without a server.
export const SOLO = false;
const TIMEOUT = 10000, WAITS = [500, 1200, 2500];

export class ApiError extends Error {
  constructor(status, error) { super(error.message); this.status = status; this.code = error.code; this.details = error.details; }
}
export class NetError extends Error {
  constructor() { super("서버에 연결하지 못했어요. 인터넷 상태를 확인해 주세요."); this.code = "NETWORK"; }
}

export const hooks = { waiting: () => {}, online: () => {}, signedOut: () => {}, restart: () => {} };
const sleep = ms => new Promise(r => setTimeout(r, ms));
export const uuid = () => crypto.randomUUID ? crypto.randomUUID() : "10000000-1000-4000-8000-100000000000".replace(/[018]/g, c => (+c ^ crypto.getRandomValues(new Uint8Array(1))[0] & 15 >> +c / 4).toString(16));

async function once(path, options) {
  const stop = new AbortController(), timer = setTimeout(() => stop.abort(), TIMEOUT);
  let res, data;
  try {
    res = await fetch("/api" + path, { credentials: "same-origin", cache: "no-store", ...options, signal: stop.signal });
    data = options && options.raw && res.ok ? await res.blob() : await res.json();
  } catch { throw new NetError(); } finally { clearTimeout(timer); }
  if ([502, 503, 504].includes(res.status)) throw new NetError();
  hooks.online(true);
  if (res.ok) return data;
  if (res.status === 401 && data.error.code === "AUTH_REQUIRED") hooks.signedOut();
  throw new ApiError(res.status, data.error);
}

export async function get(path) {
  try { return await once(path); } catch (e) { if (e instanceof NetError) hooks.online(false); throw e; }
}

// Sends an action. If every try fails, the error carries again(), which reuses the same id.
export async function post(path, body, { raw } = {}) {
  const options = { method: "POST", raw, headers: { "X-Request-Id": uuid(), ...(body ? { "Content-Type": "application/json" } : {}) }, body: body ? JSON.stringify(body) : undefined };
  const attempt = async () => {
    for (let i = 0; ; i++) {
      try {
        const data = await once(path, options);
        hooks.waiting(false);
        return data;
      } catch (e) {
        if (!(e instanceof NetError)) { hooks.waiting(false); throw e; }
        if (i === WAITS.length) { hooks.waiting(false); hooks.online(false); e.again = attempt; throw e; }
        hooks.waiting(true);
        await sleep(WAITS[i]);
      }
    }
  };
  return attempt();
}
