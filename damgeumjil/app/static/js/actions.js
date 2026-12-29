// Runs one server action at a time: lock, wait, reveal, unlock.
import { NetError, post } from "./api.js";
import { S, apply, emit, ticket } from "./state.js";
import { ask, h, net, toast } from "./ui.js";

export function lock(on) { S.busy = on; document.body.classList.toggle("busy", on); if (!on) emit("idle"); }

// Keeps asking with the same request id until the server answers.
async function settle(path, body, opts) {
  let go = () => post(path, body, opts);
  for (;;) {
    try { return await go(); } catch (e) {
      if (!(e instanceof NetError)) throw e;
      go = e.again;
      await ask("결과를 아직 몰라요", h("p", { text: "요청이 서버에 닿았는지 확인하지 못했어요. 다시 확인해도 두 번 처리되지 않아요." }), "다시 확인", null);
    }
  }
}

// reveal(data, commit) may delay commit() until its animation is over.
export async function act(path, body, { wait, reveal, raw } = {}) {
  if (S.busy) return null;
  if (net()) { toast(net().message); return null; }
  lock(true);
  const no = ticket();
  try {
    const [data] = await Promise.all([settle(path, body, { raw }), wait ? wait() : null]);
    if (raw) return data;
    if (data.event_ids && data.event_ids.length) S.stale = true;       // badges and fever wait in the feed
    const commit = () => { if (apply(data, no)) emit("me"); };
    if (reveal) await reveal(data, commit); else commit();
    return data;
  } catch (e) {
    if (e instanceof NetError || e.status) toast(e.message, 4500); else { console.error(e); toast("화면에 문제가 생겼어요. 새로고침해 주세요."); }
    return null;
  } finally { lock(false); }
}

// While a hammer is swinging, any tap jumps to the result. The click that belongs to that tap is swallowed.
let skip = null, swallow = false;
const free = e => e.target.closest && e.target.closest("dialog, .say, .bar");
addEventListener("pointerdown", e => { swallow = false; if (skip && !free(e)) { skip(); swallow = true; } }, true);
addEventListener("keydown", e => { if (skip && !e.repeat && !free(e) && (e.key === " " || e.key === "Enter")) { skip(); e.preventDefault(); } }, true);
addEventListener("click", e => { if (swallow) { swallow = false; e.preventDefault(); e.stopPropagation(); } }, true);
export const waitOrSkip = ms => new Promise(done => { const end = () => { clearTimeout(timer); skip = null; done(); }; const timer = setTimeout(end, ms); skip = end; });
export const noSkip = () => { skip = null; };
