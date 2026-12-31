// Pieces that every settings page needs.
import { play } from "../sound.js";
import { prefs } from "../state.js";
import { h, modal } from "../ui.js";

export const toggle = (label, key) => { const b = h("button", { type: "button", class: "switch", role: "switch", "aria-checked": String(prefs[key]), onclick: () => { prefs[key] = !prefs[key]; b.setAttribute("aria-checked", String(prefs[key])); b.lastChild.textContent = prefs[key] ? "켜짐" : "꺼짐"; if (prefs[key]) play("coin"); } }, h("span", { text: label }), h("span", { text: prefs[key] ? "켜짐" : "꺼짐" })); return h("li", null, b); };
// Works without a submit event: a page shown inside another page may not be allowed to send forms.
export const prompt = (title, label, attrs, yes, note) => modal(close => {
  const input = h("input", { required: true, autocomplete: "off", ...attrs, onkeydown: e => { if (e.key === "Enter" && !e.isComposing) { e.preventDefault(); ok(); } } });
  const form = h("form", { class: "in", onsubmit: e => e.preventDefault() }, h("h2", { text: title }), note && h("p", { text: note }), h("label", null, label, input),
    h("div", { class: "two" }, h("button", { type: "button", class: "btn", onclick: () => close(null) }, "그만두기"), h("button", { class: "btn hot", type: "button", onclick: () => ok() }, yes)));
  const ok = () => form.reportValidity() && close(input.value);
  return form;
}, { label: title });
