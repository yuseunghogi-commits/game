// Service worker registration, update button and install guide.
import { S, onChange } from "./state.js";
import { h, modal } from "./ui.js";

let prompt = null;
addEventListener("beforeinstallprompt", e => { e.preventDefault(); prompt = e; });

export async function register() {
  if (!("serviceWorker" in navigator)) return;
  let reloading = false, asked = false;
  navigator.serviceWorker.addEventListener("controllerchange", () => { if (asked && !reloading) { reloading = true; location.reload(); } });
  try {
    const reg = await navigator.serviceWorker.register("/sw.js");
    const offer = worker => {
      if (document.querySelector(".update")) return;
      const b = h("button", { type: "button", class: "btn hot update", onclick: () => { if (S.busy) return; asked = true; (reg.waiting || worker).postMessage("update"); } }, "새 버전");
      const sync = () => { b.hidden = S.busy; }; onChange(sync); sync();
      document.body.append(b);
    };
    if (reg.waiting && navigator.serviceWorker.controller) offer(reg.waiting);
    reg.addEventListener("updatefound", () => { const w = reg.installing; w.addEventListener("statechange", () => { if (w.state === "installed" && navigator.serviceWorker.controller) offer(w); }); });
    document.addEventListener("visibilitychange", () => { if (!document.hidden) reg.update().catch(() => {}); });
  } catch { /* the game also works without a service worker */ }
}

export async function installGuide() {
  if (matchMedia("(display-mode: standalone)").matches || navigator.standalone) return modal(close => h("div", { class: "in" }, h("h2", { text: "이미 설치했어요" }), h("p", { text: "지금 앱으로 열려 있어요." }), h("button", { type: "button", class: "btn wide", style: { marginTop: "12px" }, onclick: () => close() }, "닫기")));
  if (prompt) { const p = prompt; prompt = null; p.prompt(); await p.userChoice; return; }
  const ios = /iphone|ipad|ipod/i.test(navigator.userAgent) || (navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1);
  const steps = ios ? ["사파리로 이 주소를 열어요.", "화면 아래(또는 위)의 공유 버튼을 눌러요. 네모에서 화살표가 나가는 모양이에요.", "목록을 내려 '홈 화면에 추가'를 눌러요.", "오른쪽 위 '추가'를 누르면 끝이에요."]
    : ["크롬이나 삼성 인터넷으로 이 주소를 열어요.", "오른쪽 위(또는 아래) 메뉴 버튼을 눌러요.", "'앱 설치' 또는 '홈 화면에 추가'를 눌러요.", "'설치'를 누르면 끝이에요."];
  return modal(close => h("div", { class: "in" }, h("h2", { text: "홈 화면에 설치" }), h("ol", { style: { listStyle: "decimal", paddingLeft: "22px" } }, steps.map(s => h("li", { style: { padding: "4px 0" }, text: s }))), h("button", { type: "button", class: "btn wide", style: { marginTop: "12px" }, onclick: () => close() }, "닫기")), { label: "설치 방법" });
}
