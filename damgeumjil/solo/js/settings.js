// Takes the place of app/static/js/screens/settings.js: no accounts and no administrator here.
import { get, hooks, post } from "../api.js";
import { S, apply, emit, ticket } from "../state.js";
import { ask, h, page, toast } from "../ui.js";
import { prompt, toggle } from "./switches.js";

export function settings(root) {
  const row = (label, sub, onclick, id) => h("li", null, h("button", { type: "button", class: "item", id, onclick }, h("div", null, h("b", { text: label }), sub)));
  const name = h("small", { text: `지금 이름은 ${S.me.name}` }), place = h("p", { class: "soft", style: { padding: "14px 16px" } });
  root.append(page("설정"), h("ul", { class: "rows" }, toggle("소리", "sound"), "vibrate" in navigator ? toggle("진동", "vibrate") : null,
    row("이름 바꾸기", name, async () => {
      const v = await prompt("이름 바꾸기", "이름 (한글·영문·숫자 2~10자)", { minlength: 2, maxlength: 10, value: S.me.name }, "바꾸기");
      if (v === null) return;
      try { apply(await post("/solo/name", { name: v.trim() }), ticket()); emit("sync"); name.textContent = `지금 이름은 ${S.me.name}`; toast("이름을 바꿨어요."); } catch (e) { toast(e.message); }
    }, "rename"),
    row("처음부터 다시", h("small", { text: "골드, 검, 도감, 배지가 모두 사라져요" }), async () => {
      if (!await ask("처음부터 다시 할까요?", h("p", { text: "지금까지 모은 골드, 별조각, 검, 도감, 배지가 모두 지워지고 되돌릴 수 없어요." }), "모두 지우기", "그만두기", { danger: true })) return;
      try { await post("/solo/reset"); location.hash = "room"; hooks.restart(); toast("새로 시작했어요."); } catch (e) { toast(e.message); }
    }, "restart")), place);
  get("/solo").then(d => { place.textContent = d.cloud ? "기록은 내 claude.ai 계정에 저장돼요. 다른 기기에서 열어도 이어져요." : "기록은 지금 쓰는 브라우저에만 저장돼요. 브라우저 기록을 지우면 함께 사라져요."; });
  return { update() {}, close() {} };
}
