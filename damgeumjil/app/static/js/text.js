// Words for feed rows, badges and results.
import { josa, won } from "./fmt.js";

export const BADGES = {
  level_10: ["첫 +10", "+10 검을 만들었어요"], level_15: ["첫 +15", "+15 검을 만들었어요"], level_20: ["첫 +20", "+20 검을 만들었어요"], level_21: ["첫 +21", "합성으로 열두 달 무기를 얻었어요"],
  first_hidden: ["숨은 손님", "숨은 검을 처음 만났어요"],
  codex_10: ["도감 10칸", "도감을 10칸 채웠어요"], codex_100: ["도감 100칸", "도감을 100칸 채웠어요"], codex_300: ["도감 300칸", "도감을 300칸 채웠어요"], codex_600: ["도감 600칸", "도감을 절반 채웠어요"], codex_1200: ["도감 완성", "1,200칸을 모두 채웠어요"],
  family_complete: ["한 우물", "한 종류를 +1부터 +20까지 모았어요"],
  wins_10: ["10승", "배틀에서 10번 이겼어요"], wins_50: ["50승", "배틀에서 50번 이겼어요"], wins_100: ["100승", "배틀에서 100번 이겼어요"],
  upset: ["뒤집기", "3단계 이상 높은 상대를 이겼어요"], broke_15: ["큰 조각", "+15 이상 검이 부서졌어요"], fever_5: ["불씨 배달부", "피버를 5번 일으켰어요"],
};

export function feedRow(e) {
  const who = e.name || "대장간", me = josa(who, "이/가"), it = e.sword && `+${e.level} ${e.sword}`;
  switch (e.kind) {
    case "join": return ["입장", "", `${me} 대장간에 들어왔어요.`];
    case "success": return ["성공", "good", `${me} ${e.advanced ? "상급강화로 " : ""}${josa(it, "을/를")} 만들었어요.`];
    case "destroy": return ["파괴", "lost", `${who}의 ${josa(it, "이/가")} 부서졌어요.`];
    case "hidden": return ["숨은", "warm", `${who}의 숨은 검이 ${it}까지 자랐어요.`];
    case "sell": return ["판매", "", `${me} ${josa(it, "을/를")} ${won(e.price)} 골드에 팔았어요.`];
    case "battle": return [e.won ? "승리" : "패배", e.won ? "good" : "", `+${e.my_level} ${me} +${e.foe_level} ${e.opponent}에게 도전해 ${e.won ? (e.upset ? "뒤집기로 이겼어요!" : "이겼어요.") : "졌어요. 상금은 " + e.opponent + "에게!"} ${won(e.reward)} 골드`];
    case "fusion_success": return ["합성", "warm", `${me} 합성에 성공해 ${josa(it, "을/를")} 깨웠어요!`];
    case "fusion_fail": return ["합성", "", `${who}의 합성이 실패했어요. +${e.material} 재료 검이 사라졌어요.`];
    case "fever": return ["피버", "warm", `${who}의 부서진 검에서 불이 옮겨 붙었어요! ${e.minutes}분 동안 모두 피버!`];
    case "badge": return ["배지", "", `${me} '${(BADGES[e.badge] || [e.badge])[0]}' 배지를 받았어요.`];
    case "admin": return ["관리", "", { unlock: `${me} 관리자가 됐어요.`, reset_pin: `관리자 ${me} ${e.target}의 PIN을 초기화했어요.`, fever: `관리자 ${me} 피버를 ${e.minutes}분 켰어요.`, backup: `관리자 ${me} 백업을 내려받았어요.`, season: `관리자 ${me} 시즌 ${josa(String(e.season), "을/를")} 시작했어요.` }[e.action]];
    default: return ["소식", "", who];
  }
}
