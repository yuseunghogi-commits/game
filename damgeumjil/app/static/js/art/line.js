// Simple line icons, drawn for this game on a 24x24 grid.
const NS = "http://www.w3.org/2000/svg";
const PATHS = {
  back: ["M15 4 7 12l8 8"],
  menu: ["M4 6h16", "M4 12h16", "M4 18h16"],
  plus: ["M12 5v14", "M5 12h14"],
  close: ["M6 6l12 12", "M18 6 6 18"],
  send: ["M12 19V6", "M6 11l6-6 6 6"],
  down: ["M6 9l6 6 6-6"],
  friends: ["M12 12.5a4 4 0 1 0 0-8 4 4 0 0 0 0 8z", "M4.5 20c.6-3.6 3.600-5 7.500-5s6.900 1.400 7.500 5z"],
  chats: ["M12 4.500c-4.700 0-8.500 3-8.500 6.700 0 2.400 1.600 4.500 4 5.700L6.800 20l3.700-2.200c.5.1 1 .1 1.500.1 4.700 0 8.500-3 8.500-6.700S16.700 4.500 12 4.500z"],
  codex: ["M12 6.500C10.500 5 8 4.500 4 4.500v13.500c4 0 6.500.5 8 2 1.500-1.500 4-2 8-2V4.500c-4 0-6.500.5-8 2z", "M12 6.500V20"],
  ranking: ["M7 4h10v5a5 5 0 0 1-10 0z", "M7 5.500H4c0 3 1 4.500 3.500 5", "M17 5.500h3c0 3-1 4.500-3.500 5", "M12 14v3.500", "M8 20h8"],
  more: ["M5.500 12h.01", "M12 12h.01", "M18.500 12h.01"],
  swap: ["M5 8h13", "M14.500 4.500 18 8l-3.500 3.500", "M19 16H6", "M9.500 12.500 6 16l3.500 3.500"],
  up: ["M12 20V5", "M6 11l6-6 6 6", "M5 20h14"],
  fuse: ["M5 4l7 7 7-7", "M12 11v9", "M8.500 20h7"],
  fight: ["M5 5l12 12", "M19 5 7 17", "M4.500 15.500l4 4", "M19.500 15.500l-4 4"],
  sword: ["M19 5 9 15", "M6 12l6 6", "M8 16l-3.500 3.500"],
  odds: ["M18 6 6 18", "M7.500 9.500a2 2 0 1 0 0-4 2 2 0 0 0 0 4z", "M16.500 18.500a2 2 0 1 0 0-4 2 2 0 0 0 0 4z"],
  hall: ["M12 4l2.400 5 5.600.7-4.100 3.800 1.100 5.500-5-2.800-5 2.800 1.100-5.500L4 9.700 9.600 9z"],
  gear: ["M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6z", "M12 3.500v3", "M12 17.500v3", "M3.500 12h3", "M17.500 12h3", "M6 6l2.100 2.100", "M15.900 15.900 18 18", "M18 6l-2.100 2.100", "M8.100 15.900 6 18"],
  help: ["M9 9.500a3 3 0 1 1 4.500 2.600c-1 .6-1.500 1.200-1.500 2.400", "M12 18h.01"],
};
export function line(name, size = 24) {
  const s = document.createElementNS(NS, "svg");
  for (const [k, v] of Object.entries({ viewBox: "0 0 24 24", width: size, height: size, fill: "none", stroke: "currentColor", "stroke-width": name === "more" ? 3.2 : 1.8, "stroke-linecap": "round", "stroke-linejoin": "round", "aria-hidden": "true" })) s.setAttribute(k, v);
  for (const d of PATHS[name]) { const p = document.createElementNS(NS, "path"); p.setAttribute("d", d); s.append(p); }
  return s;
}
