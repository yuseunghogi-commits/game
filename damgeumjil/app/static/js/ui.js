// Small DOM helpers. Text always goes through textContent, never through HTML.
import { exact, stageOf, won } from "./fmt.js";
import { paint } from "./art/paint.js";
import { S } from "./state.js";

export function h(tag, props, ...kids) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props || {})) {
    if (v === null || v === undefined || v === false) continue;
    if (k === "class") el.className = v;
    else if (k === "text") el.textContent = v;
    else if (k === "style") Object.assign(el.style, v);
    else if (k === "data") Object.assign(el.dataset, v);
    else if (k.startsWith("on")) el.addEventListener(k.slice(2), v);
    else el.setAttribute(k, v === true ? "" : v);
  }
  el.append(...kids.flat().filter(x => x !== null && x !== undefined && x !== false));
  return el;
}

export function toast(text, ms = 3200) {
  const p = h("p", { text });
  const box = document.getElementById("toasts");
  while (box.children.length > 2) box.firstChild.remove();
  box.append(p);
  setTimeout(() => p.remove(), ms);
}
export const announce = text => { document.getElementById("live").textContent = text; };

// A number in Korean units; tapping it shows the exact value.
export function num(n, { suffix = "", cls = "", prefix = "" } = {}) {
  return h("button", { type: "button", class: `num ${cls}`, "aria-label": n < 10000 ? null : `${prefix}${won(n)}${suffix}, 정확히 ${exact(n)}`, onclick: e => { e.stopPropagation(); toast(`${prefix}${exact(n)}${suffix}`); } },
    h("span", { text: `${prefix}${won(n)}${suffix}` }));
}

export function sword(s, css, opts) {
  const c = h("canvas", { class: "thumb", "aria-hidden": "true", data: { stage: stageOf(s.level) } });
  paint(c, s.family, s.art, s.level, { css, ...opts });
  return c;
}

// The reason every server action is refused while there is no network.
export const net = () => S.offline ? { message: "인터넷이 끊겨 있어요. 연결되면 다시 눌러 주세요." } : null;

// A button that explains itself instead of being silently dead.
export function button(label, { sub, cls = "", blocked, onclick, id } = {}) {
  const why = blocked ? blocked.message : null;
  return h("button", { type: "button", id, class: `btn ${cls}`, "aria-disabled": why ? "true" : null, onclick: () => why ? toast(why) : onclick() },
    label, sub && h("small", { text: sub }));
}

export function modal(build, { cls = "", label } = {}) {
  return new Promise(resolve => {
    const d = h("dialog", { class: cls, "aria-label": label });
    const close = value => { if (d.open) d.close(); d.remove(); resolve(value); };
    d.addEventListener("cancel", e => { e.preventDefault(); close(null); });
    d.addEventListener("click", e => { if (e.target === d) close(null); });
    d.append(build(close));
    document.body.append(d);
    d.showModal();
  });
}

export function ask(title, body, yes, no = "그만두기", { danger } = {}) {
  return modal(close => h("div", { class: "in" }, h("h2", { text: title }), body, h("div", { class: "two" },
    h("button", { type: "button", class: "btn", onclick: () => close(false) }, no),
    h("button", { type: "button", class: `btn ${danger ? "night" : "hot"}`, onclick: () => close(true), data: { yes: "1" } }, yes))), { label: title });
}

export const loading = () => h("p", { class: "empty", role: "status", text: "불러오는 중…" });
export const empty = (text, ...more) => h("div", { class: "empty" }, h("p", { text }), ...more);
export const failed = (err, retry) => h("div", { class: "empty" }, h("p", { text: err.message }), h("button", { type: "button", class: "btn", onclick: retry }, "다시 불러오기"));

// Fills a screen from a GET request, with loading and error states.
export async function load(root, get, draw) {
  root.replaceChildren(loading());
  try {
    const data = await get();
    if (root.isConnected) root.replaceChildren(...[draw(data)].flat());
  } catch (e) {
    if (root.isConnected) root.replaceChildren(failed(e, () => load(root, get, draw)));
  }
}
export const head = (title, ...right) => h("div", { class: "head" }, h("h1", { text: title }), ...right);
