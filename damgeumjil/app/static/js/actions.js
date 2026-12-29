// Runs one server action at a time: lock, wait, reveal, unlock.
import { NetError, post } from "./api.js";
import { S, apply, emit, ticket } from "./state.js";
import { ask, h, toast } from "./ui.js";
import { play } from "./sound.js";
import { BADGES } from "./text.js";

export function lock(on) { S.busy = on; document.body.classList.toggle("busy", on); if (!on) emit("idle"); }

// Keeps asking with the same request id until the server answers.
async function settle(path, body, opts) {
  let go = () => post(path, body, opts);
  for (;;) {
    try { return await go(); } catch (e) {
      if (!(e instanceof NetError)) throw e;
      go = e.again;
      await ask("결과를 아직 몰라요", h("p", { text: "요청이 서버에 닿았는지 확인하지 못했어요. 다시 확인해도 두 번 처리되지 않아요." }), "다시 확인", "다시 확인");
    }
  }
}

// reveal(data, commit) may delay commit() until its animation is over.
export async function act(path, body, { wait, reveal, raw } = {}) {
  if (S.busy) return null;
  if (S.offline) { toast("인터넷이 끊겨 있어요. 연결되면 다시 눌러 주세요."); return null; }
  lock(true);
  const no = ticket();
  try {
    const [data] = await Promise.all([settle(path, body, { raw }), wait ? wait() : null]);
    if (raw) return data;
    const commit = () => { if (apply(data, no)) emit("me"); };
    if (reveal) await reveal(data, commit); else commit();
    after(data.result);
    return data;
  } catch (e) {
    if (e instanceof NetError || e.status) toast(e.message, 4500); else { console.error(e); toast("화면에 문제가 생겼어요. 새로고침해 주세요."); }
    emit("failed");
    return null;
  } finally { lock(false); }
}

function after(result) {
  if (!result) return;
  for (const b of result.new_badges || []) toast(`배지를 받았어요: ${(BADGES[b] || [b])[0]}`, 4500);
  if (result.fever_started) { play("fever"); toast("피버 시작! 10분 동안 모두의 성공 확률이 1.5배예요.", 5000); }
}
