// Number and text formatting. won() mirrors app/rules.py.
export function won(n) {
  if (n < 10000) return n.toLocaleString("ko-KR");
  const eok = Math.floor(n / 1e8), rest = n % 1e8, man = Math.floor(rest / 1e4), one = rest % 1e4;
  const out = [];
  if (eok) out.push(eok.toLocaleString("ko-KR") + "억");
  if (man) out.push(man.toLocaleString("ko-KR") + "만");
  if (one && n < 1e6) out.push(one.toLocaleString("ko-KR"));
  return out.join(" ");
}
// "600개", but "1만 개".
export const pieces = n => won(n) + (n >= 10000 && n % 10000 === 0 || n >= 1e6 ? " 개" : "개");
export const exact = n => n.toLocaleString("ko-KR");
// Never rounds an uncertain result to a certain 0% or 100%.
export const pct = n => `${n > 0 && n < 100 ? Math.min(99.99, Math.max(0.01, +(+n).toFixed(2))) : +n}%`;

// "이/가", "을/를" ... by the last syllable.
export function josa(word, pair) {
  const [withEnd, without] = pair.split("/");
  const code = word.charCodeAt(word.length - 1);
  let end;
  if (code >= 0xac00 && code <= 0xd7a3) end = (code - 0xac00) % 28 > 0;
  else end = /[013678lmnrLMNR]/.test(word[word.length - 1]);
  return word + (end ? withEnd : without);
}

export function ago(at, now) {
  const s = Math.max(0, now - at);
  if (s < 60) return "방금";
  if (s < 3600) return `${Math.floor(s / 60)}분 전`;
  if (s < 86400) return `${Math.floor(s / 3600)}시간 전`;
  return `${Math.floor(s / 86400)}일 전`;
}
const TIME = new Intl.DateTimeFormat("ko-KR", { timeZone: "Asia/Seoul", hour: "numeric", minute: "2-digit", hour12: true });
const DAY = new Intl.DateTimeFormat("ko-KR", { timeZone: "Asia/Seoul", dateStyle: "full" });
export const timeOf = at => TIME.format(at * 1000);
export const dayOf = at => DAY.format(at * 1000);
export const clock = s => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
export const stageOf = lv => lv >= 21 ? 5 : lv >= 19 ? 4 : lv >= 15 ? 3 : lv >= 10 ? 2 : lv >= 5 ? 1 : 0;
