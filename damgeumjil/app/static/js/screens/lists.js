// Friends list and chat list: the two tabs in front of the room.
import { timeOf, dayOf } from "../fmt.js";
import { preview } from "../log.js";
import { S, now, unread } from "../state.js";
import { face, h, head } from "../ui.js";

const row = (m, css) => h("li", null, h("a", { class: "item", href: `#more/player/${m.id}` }, face(m.sword, css), h("div", null, h("b", { text: m.name }), h("small", { text: `+${m.sword.level} ${m.sword.name}` }))));

export function friends(root) {
  const box = h("div");
  root.append(head("친구"), box);
  function update(what) {
    if (what && what !== "sync" && what !== "me") return;
    const me = S.members.find(m => m.id === S.me.id), others = S.members.filter(m => m !== me).sort((a, b) => a.name.localeCompare(b.name, "ko"));
    box.replaceChildren(h("ul", { class: "rows mine" }, me && row(me, 60)), h("h2", { class: "part", text: `친구 ${others.length}` }),
      others.length ? h("ul", { class: "rows" }, others.map(m => row(m, 48))) : h("p", { class: "empty", text: "아직 혼자예요. 초대 코드를 보내서 친구를 불러 보세요." }));
  }
  update();
  return { update, close() {} };
}

export function chats(root) {
  const box = h("ul", { class: "rows" });
  root.append(head("채팅"), box);
  function update(what) {
    if (what && what !== "sync" && what !== "me") return;
    const last = S.events[S.events.length - 1], n = unread(), today = last && dayOf(last.at) === dayOf(now());
    box.replaceChildren(h("li", null, h("a", { class: "item", id: "open-room", href: "#room" }, h("span", { class: "four", "aria-hidden": "true" }, S.members.slice(0, 4).map(m => face(m.sword, 24))),
      h("div", null, h("b", null, "대장간 ", h("span", { class: "count", text: S.members.length })), h("small", { class: "two-lines", text: last ? `${last.kind === "chat" ? `${last.name}: ` : ""}${preview(last)}` : "강화라고 보내 보세요." })),
      h("div", { class: "end" }, last && h("time", { text: today ? timeOf(last.at) : dayOf(last.at).replace(/^\d+년 | [가-힣]+요일$/g, "") }), n > 0 && h("span", { class: "badge", "aria-label": `안 읽은 메시지 ${n}개`, text: n > 99 ? "99+" : n })))));
  }
  update();
  return { update, close() {} };
}
