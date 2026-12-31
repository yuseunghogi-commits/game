import { NetError, post } from "../api.js";
import { host } from "../art/icons.js";
import { stored } from "../state.js";
import { h } from "../ui.js";

export function gate(root, onDone) {
  let mode = stored.get("played") ? "login" : "join", again = null;
  const error = h("p", { class: "error", role: "alert" });
  const field = (label, name, attrs) => h("label", null, label, h("input", { name, required: true, ...attrs }));
  const form = h("form", { onsubmit: submit });
  const seg = h("div", { class: "seg" });
  root.append(h("section", { class: "gate" }, h("h1", { text: document.title }),
    h("div", { class: "host" }, host(112), h("p", { text: "깍! 저는 깍지예요. 검은 제가 두드릴게요. 이름만 알려 주세요." })), seg, form));

  function draw() {
    seg.replaceChildren(...[["join", "처음 왔어요"], ["login", "다시 왔어요"]].map(([m, t]) => h("button", { type: "button", "aria-pressed": String(m === mode), onclick: () => { mode = m; again = null; draw(); } }, t)));
    const old = Object.fromEntries(new FormData(form));
    form.replaceChildren(...[
      mode === "join" && field("초대 코드", "invite_code", { autocomplete: "off", autocapitalize: "off" }),
      field("이름 (한글·영문·숫자 2~10자)", "name", { autocomplete: "username", minlength: 2, maxlength: 10 }),
      field("PIN 숫자 6자리", "pin", { type: "password", inputmode: "numeric", pattern: "[0-9]{6}", maxlength: 6, autocomplete: mode === "join" ? "new-password" : "current-password", title: "숫자 6자리" }),
      error, h("button", { class: "btn hot wide", type: "submit" }, mode === "join" ? "대장간 들어가기" : "들어가기")].filter(Boolean));
    error.textContent = "";
    for (const i of form.querySelectorAll("input")) { i.value = old[i.name] || ""; i.addEventListener("input", () => { again = null; }); }
  }

  async function submit(e) {
    e.preventDefault();
    const go = form.querySelector("[type=submit]");
    if (go.disabled) return;
    go.disabled = true; error.textContent = "";
    try {
      const data = await (again ? again() : post(`/auth/${mode}`, Object.fromEntries(new FormData(form))));
      stored.set("played", "1");
      onDone(data);
    } catch (err) {
      again = err instanceof NetError ? err.again : null;
      error.textContent = err.message;
    } finally { go.disabled = false; }
  }
  draw();
  return { update() {}, close() {} };
}
