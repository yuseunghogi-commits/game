import { get } from "../api.js";
import { S } from "../state.js";
import { h, head, load, sword } from "../ui.js";

export function ranking(root) {
  let tab = "enhance", seen = S.last;
  const body = h("div");
  root.append(head("랭킹"), body);
  function draw(d) {
    const box = h("div");
    const show = () => {
      const rows = d[tab];
      box.replaceChildren(h("div", { class: "seg" }, [["enhance", "강화"], ["battle", "배틀"]].map(([k, t]) => h("button", { type: "button", "aria-pressed": String(k === tab), onclick: () => { tab = k; show(); } }, t))),
        rows.length ? h("ol", { class: "rows" }, rows.map((r, i) => h("li", { class: r.is_me ? "me" : "" }, h("a", { class: "item", href: `#more/player/${r.id}` }, h("span", { class: "big", text: `${i + 1}`, "aria-label": `${i + 1}위` }),
          tab === "enhance" && sword(r.sword, i ? 48 : 96), h("div", null, h("b", { text: r.name }), tab === "enhance" && h("small", { text: r.sword.name })),
          h("div", { class: "end big", text: tab === "enhance" ? `+${r.sword.level}` : `${r.wins}승 ${r.losses}패` }))))) : h("p", { class: "empty", text: "아직 싸운 사람이 없어요. 첫 배틀을 걸어 보세요." }),
        h("p", { class: "soft", style: { padding: "10px 16px" }, text: tab === "enhance" ? "지금 장착한 검의 단계 순서예요. 같으면 먼저 도착한 사람이 위예요." : "이긴 횟수 순서예요. 같으면 덜 진 사람이 위예요." }));
    };
    show(); return box;
  }
  const refresh = () => load(body, () => get("/ranking"), draw);
  refresh();
  return { update() { if (S.last !== seen) { seen = S.last; get("/ranking").then(d => { if (body.isConnected) body.replaceChildren(draw(d)); }).catch(() => {}); } }, close() {} };
}
