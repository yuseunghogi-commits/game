import { act } from "../actions.js";
import { get, post } from "../api.js";
import { installGuide } from "../pwa.js";
import { play } from "../sound.js";
import { S, now } from "../state.js";
import { ask, h, modal, net, page, toast } from "../ui.js";
import { prompt, toggle } from "./switches.js";

export function settings(root) {
  // Everything here except the install guide talks to the server.
  const row = (label, sub, onclick, id) => h("li", null, h("button", { type: "button", class: "item", id, "aria-disabled": net() && id !== "install" ? "true" : null, onclick: () => net() && id !== "install" ? toast(net().message) : onclick() }, h("div", null, h("b", { text: label }), sub && h("small", { text: sub }))));
  const admin = h("div");
  root.append(page("설정"), h("ul", { class: "rows" }, toggle("소리", "sound"), "vibrate" in navigator ? toggle("진동", "vibrate") : null,
    row("홈 화면에 설치", "앱처럼 바로 열 수 있어요", installGuide, "install"),
    row("로그아웃", `지금 들어온 이름은 ${S.me.name}`, async () => { if (!await ask("로그아웃할까요?", h("p", { text: "다시 들어올 때 이름과 PIN이 필요해요." }), "로그아웃")) return; try { await post("/auth/logout"); location.hash = ""; location.reload(); } catch (e) { toast(e.message); } }, "logout")), admin);


  function drawAdmin() {
    if (!S.me.is_admin) {
      admin.replaceChildren(h("ul", { class: "rows" }, row("관리자 되기", "서버를 만든 사람만 쓰는 코드가 필요해요", async () => { const code = await prompt("관리자 코드", "코드", { type: "password" }, "확인"); if (code && await act("/admin/unlock", { code })) { toast("관리자가 됐어요."); drawAdmin(); } }, "admin-unlock")));
      return;
    }
    admin.replaceChildren(h("h2", { class: "part", text: "관리자" }), h("p", { class: "soft", style: { padding: "0 16px 10px" }, text: "여기서 한 일은 모두 단톡방에 올라가요. 골드, 단계, 확률은 바꿀 수 없어요." }), h("ul", { class: "rows" },
      row("친구 PIN 초기화", "새 PIN을 정하면 그 친구의 기기는 모두 로그아웃돼요", resetPin, "admin-pin"),
      row("피버 켜기", "10분 동안 모두의 성공 확률이 1.5배", async () => { if (await ask("피버를 켤까요?", h("p", { text: "단톡방에 관리자 이름이 함께 올라가요." }), "켜기")) if (await act("/admin/fever")) { play("fever"); toast("피버를 켰어요."); } }, "admin-fever"),
      row("백업 내려받기", "데이터베이스 파일을 저장해요", backup, "admin-backup"),
      row("새 시즌 시작", `지금은 시즌 ${S.me.season}이에요`, season, "admin-season")));
  }
  async function resetPin() {
    let list; try { list = (await get("/players")).players; } catch (e) { return toast(e.message); }
    const who = await modal(close => h("div", { class: "in" }, h("h2", { text: "누구의 PIN인가요?" }), h("ul", { class: "rows" }, list.map(p => h("li", null, h("button", { type: "button", class: "item", onclick: () => close(p) }, h("b", { text: p.name }))))), h("button", { type: "button", class: "btn wide", style: { marginTop: "12px" }, onclick: () => close(null) }, "그만두기")), { label: "PIN 초기화할 친구" });
    if (!who) return;
    const pin = await prompt(`${who.name}의 새 PIN`, "숫자 6자리", { inputmode: "numeric", pattern: "[0-9]{6}", maxlength: 6 }, "바꾸기", "바꾼 PIN은 친구에게 직접 알려 주세요.");
    if (pin && await act("/admin/reset-pin", { player_id: who.id, pin })) toast(`${who.name}의 PIN을 바꿨어요.`);
  }
  async function backup() {
    const blob = await act("/admin/backup", null, { raw: true });
    if (!blob) return;
    const a = h("a", { href: URL.createObjectURL(blob), download: `forge-backup-${new Date(now() * 1000).toISOString().slice(0, 10)}.db` });
    a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); toast("백업 파일을 저장했어요.");
  }
  async function season() {
    const v = await prompt("새 시즌 시작", `확인을 위해 지금 시즌 번호 ${S.me.season}을 입력해 주세요`, { inputmode: "numeric", pattern: "[0-9]+" }, "시작하기", "모두의 골드, 별조각, 검, 전적이 처음으로 돌아가요. 계정, 도감, 배지는 남고 이번 기록은 명예의 전당에 올라가요. 먼저 백업을 만들어요.");
    if (v !== null && await act("/admin/season", { season: Number(v) })) { toast(`시즌 ${S.me.season}이 시작됐어요.`); drawAdmin(); }
  }
  drawAdmin();
  return { close() {}, update(what) { if (what === "net") { root.replaceChildren(); settings(root); } } };
}
