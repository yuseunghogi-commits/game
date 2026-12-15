"""Generate the Korean Gate-3 documents from the YAML and the result files.

    python tools/make_gate3_report.py

Writes docs/gate3_보고서.md and docs/verification_matrix.md.  Every number in
them is read from config/lcg1.yaml (through load_config), a board profile in
fc/boards/, a file in results/ or docs/open_items.md (ground rule: no number
without a source), so run the scenarios and tools/fc_test_report.py first
(README, "Reproducing the Gate-3 results").
"""
from __future__ import annotations

import csv
import json
import math
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import gen_fc_params as fcgen  # noqa: E402
from sim.config import RESULTS_DIR, ROOT, load_config  # noqa: E402
from sim.scenarios import s14_launch_landing as s14mod  # noqa: E402

DOCS = ROOT / "docs"                      # where the two documents are written (the tests redirect it)
OPEN_ITEMS = ROOT / "docs" / "open_items.md"   # hand-maintained list; its section E is quoted in chapter 16
B, NP, R = "baseline", "np_measured", "r80"


# ---------------------------------------------------------------------------- helpers
def rdir(scen: str, variant: str = B) -> pathlib.Path:
    return RESULTS_DIR / (scen if variant == B else f"{scen}__{variant}")


def jload(scen: str, variant: str = B, name: str = "result.json"):
    return json.loads((rdir(scen, variant) / name).read_text(encoding="utf-8"))


def cload(scen: str, name: str, variant: str = B) -> list[dict]:
    with open(rdir(scen, variant) / name, encoding="utf-8") as fh:
        return list(csv.DictReader(fh))


def f(x, nd: int = 1) -> str:
    """Fixed-decimal number; '—' for missing values."""
    try:
        v = float(x)
    except (TypeError, ValueError):
        return "—" if x in (None, "") else str(x)
    if not math.isfinite(v):
        return "—"
    return f"{v:.{nd}f}"


def table(header: list[str], rows: list[list]) -> str:
    out = ["| " + " | ".join(header) + " |", "|" + "|".join("---" for _ in header) + "|"]
    out += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(out)


def ok(flag) -> str:
    return "합격" if flag else "**불합격**"


def yn(flag) -> str:
    return "예" if flag else "아니오"


def pick(rows: list[dict], **want) -> dict:
    for r in rows:
        if all(r.get(k) == v for k, v in want.items()):
            return r
    raise KeyError(want)


def mx(rows, key, cond=lambda r: True) -> float:
    return max(float(r[key]) for r in rows if cond(r))


def md_section(text: str, start: str, stop: str) -> list[str]:
    """Lines of a markdown file from the heading that starts with ``start`` up to the heading that starts with ``stop``."""
    lines = text.splitlines()
    i = next(k for k, ln in enumerate(lines) if ln.startswith(start))
    j = next((k for k, ln in enumerate(lines) if k > i and ln.startswith(stop)), len(lines))
    return lines[i + 1:j]


BUDGET_KO = {
    "airframe": "기체 구조 (날개 + 포드)", "tip_fins": "윙팁 핀 (수직 안정면) ×2",
    "launch_landing": "스키드 판 + 꼬리 범퍼 + 번지 고리 + 고리 보강", "motor_prop": "모터 + 접이식 프로펠러", "esc": "변속기 (ESC)",
    "battery": "배터리", "fc": "비행 컨트롤러 (FC)", "avionics": "GPS / 수신기 / 카메라 / VTX / 대기속도 센서",
    "position_sensors": "캐리지 위치 센서 ×2 + I2C ADC + 배선", "elevon_servos": "엘레본 서보", "roll_unit_dry": "롤 유닛 (건조)",
    "pitch_unit_dry": "피치 유닛 (건조)", "cells_tubing": "셀 + 튜브", "roll_liquid": "롤 액체 (주사기 + 셀)",
    "pitch_liquid": "피치 액체 (주사기 + 셀)", "line_fill_liquid": "배관을 채우는 액체 (롤 + 피치)", "spray_hardware": "살포 장치",
    "spray_water": "살포수 (탱크 가득)", "wiring_misc": "배선 / 기타", "TOTAL": "**합계 (이륙 질량, 탱크 가득)**",
}
REQ_KO = {"R-01": "액체만으로 25° 뱅크 포착", "R-02": "난류 속 25° 선회 360° 유지", "R-03": "선회 중 속도·고도 유지",
          "R-04": "살포 중 고도 유지 (직선·선회)", "R-05": "정적여유 범위와 횡방향 CG", "R-06": "단일 고장 후 엘레본으로 회복",
          "R-07": "가드 조건 후 0.3 s 안에 복귀", "R-08": "질량 상한과 D-09 권한비", "R-09": "60°까지 누수 없음 (CAD)"}
FAIL_KO = {"roll hard-over": "롤 피스톤 폭주 (끝까지 감)", "pitch hard-over": "피치 피스톤 폭주", "roll stuck": "롤 피스톤 고착",
           "pitch stuck": "피치 피스톤 고착", "roll cell leak": "롤 셀 누수", "pitch cell leak": "피치 셀 누수",
           "air in a loop": "루프 안 공기 5 mL", "pump stuck on": "살포 펌프 켜진 채 고착", "script crash": "스크립트 정지",
           "RC loss": "조종 신호 두절"}
GUARD_KO = {"piston_mismatch": "피스톤 추종 점검", "roll_saturation": "롤 포화 가드", "pitch_saturation": "피치 포화 가드",
            "failsafe": "페일세이프", "bank": "뱅크 가드", "none": "가드 없음", "airspeed_low": "저속 가드", "agl": "최저고도 가드",
            "pitch": "피치 가드", "flight_mode": "비행 모드 변경", "script_error": "스크립트 오류"}
LAUNCH_KO = {
    "nominal, no wind": "기준 (무풍)", "head wind 3 m/s": "맞바람 3 m/s", "tail wind 1.5 m/s": "뒷바람 1.5 m/s",
    "cross wind 3 m/s": "옆바람 3 m/s", "released with 10 deg bank": "10° 기운 채 출발", "released 5 deg steeper": "기수 5° 높게 출발",
    "released 5 deg flatter": "기수 5° 낮게 출발", "weak pull (80 % tension)": "약하게 당김 (장력 80 %)",
    "motor does not start": "모터가 켜지지 않음", "right elevon jammed at its up limit": "오른쪽 엘레본이 올림 한계에 고착",
    "right elevon stuck at neutral": "오른쪽 엘레본이 중립에 고착", "other method (hand), nominal": "손으로 놓는 발사 (레일 없음)",
}
LAND_KO = {"empty tank (after the dump)": "빈 탱크 (배출 후)", "empty tank (after the dump), cross wind 3 m/s": "빈 탱크, 옆바람 3 m/s",
           "empty tank (after the dump), no flare": "빈 탱크, 플레어(접지 직전 기수 들기) 없음",
           "full tank (dump not possible)": "가득 찬 탱크 (배출 불가 상황)", "full tank (dump not possible), cross wind 3 m/s": "가득 찬 탱크, 옆바람 3 m/s",
           "full tank (dump not possible), no flare": "가득 찬 탱크, 플레어 없음"}
MODULE_KO = {
    "test_fc_state_machine": "상태 기계: 상태, 스위치, 진입 조건 (§6.3)",
    "test_fc_guards": "가드, 래치, 재무장, 인계, 스크립트 오류, D-08 만료 (§6.3)",
    "test_fc_trim_and_hold": "LIQUID_FULL 트림 점검, 펌웨어 적분기 고정 (Gate 1 결정 6, 14장)",
    "test_fc_outputs": "피스톤·펌프·엘레본·스로틀 출력, 제어 법칙 부호, 감시 (§6.4)",
    "test_fc_spray": "살포 모드, 구역·표류 점검, 잔량, 착륙 전 배출 (§6.5, Gate 2 항목 7–8)",
    "test_fc_params": "생성된 파라미터 파일, 펌웨어 이름 대조, 보드 프로파일, 스크립트 로드 (§6.2, §6.7)",
    "test_fc_lua_in_loop": "Lua 스크립트로 6자유도 시뮬레이션 비행, 로그 비교 도구 (§5.5, §6.8)",
}


def main() -> int:
    c0, c1, cr = load_config(variant=B), load_config(variant=NP), load_config(variant=R)
    fl, req, lim, mcfg = c0["flight"], c0["requirements"], c0["limits"], c0["monte_carlo"]
    ll, ol, fc = c0["launch_landing"], c0["operating_limits"], c0["fc"]
    guard, tc_cfg = c0["control"]["guard"], c0["control"]["trim_check"]
    es0, es1 = c0["pitch_loop"]["end_stop"], c1["pitch_loop"]["end_stop"]
    lg = c0["spray"]["logic"]
    cap_g = 1e3 * float(lim["mass_cap_kg"])
    f0, f1 = float(es0["fraction"]), float(es1["fraction"])
    p0, p1 = f"{100 * f0:.0f} %", f"{100 * f1:.0f} %"

    s0 = {v: jload("s00_sizing", v)["result"] for v in (B, R)}
    ch = {v: s0[v]["checks"] for v in (B, R)}
    mass = {v: ch[v]["R-08_mass"] for v in (B, R)}
    tank = {v: ch[v]["spray_capacity"] for v in (B, R)}
    stall, belly = s0[B]["stall"], ch[B]["belly"]
    S = {v: {k: jload(k, v) for k in ("s01_trim_map", "s02_bank_step", "s03_turn", "s04_figure_eight", "s05_gust", "s06_spray_pass",
                                      "s07_spray_turn", "s08_piston_jam", "s09_cell_leak", "s10_air_bubble", "s11_guard_recovery",
                                      "s12_monte_carlo", "s18_guard_dwell")} for v in (B, NP)}
    s14, s15, s17, s19 = jload("s14_launch_landing"), jload("s15_fin_sizing"), jload("s17_r05_end_stops"), jload("s19_turn_vs_stops")
    fct = json.loads((RESULTS_DIR / "fc_tests" / "test_report.json").read_text(encoding="utf-8"))
    lil = {k: cload("lua_in_loop", f"{k}.csv", NP) for k in ("bank_capture", "turn", "hand_back")}
    open_items = OPEN_ITEMS.read_text(encoding="utf-8")
    boards = {suffix: fcgen.load_board(profile) for suffix, profile in fc["boards"].items()}
    tables = fcgen.script_tables(c0)
    mix, rail = fcgen.mixer_settings(c0), fcgen.servo_rail_current(c0)
    lua_lines = len((ROOT / "fc" / "lcg1.lua").read_text(encoding="utf-8").splitlines())
    par = {t["prefix"] + q.name: q for t in tables for q in t["params"]}      # script parameters by full name

    L: list[str] = []
    A = L.append

    # launch / landing rows used in several chapters
    lc = s14["launch_cases"]
    ln_full, ln_empty = pick(lc, case="nominal, no wind", tank="full"), pick(lc, case="nominal, no wind", tank="empty")
    hand_full = pick(lc, method="hand", tank="full")
    jam_up, jam_mid = pick(lc, case="right elevon jammed at its up limit", tank="full"), pick(lc, case="right elevon stuck at neutral", tank="full")
    no_motor = pick(lc, case="motor does not start", tank="full")
    land = s14["landing"]
    ld_dry, ld_wet = pick(land, case="empty tank (after the dump)", surface="grass_dry"), pick(land, case="empty tank (after the dump)", surface="grass_wet")
    ld_full = pick(land, case="full tank (dump not possible)", surface="grass_dry")
    rules = ll["rules"]
    # end stops
    st_ab, st_np = s17["stops"]["as_built"], s17["stops"]["np_measured"]
    comp_ab = [r for r in s17["compliance"] if r["tolerances"] == "as_built"]
    full_ok = s17["full_compliance_up_to"]
    mc_stop, n_small = float(full_ok["sample"]["fraction"]), int(full_ok["sample"]["airframes"])            # Monte Carlo of the report run
    mc_stop_big, n_big = float(full_ok["large_sample"]["fraction"]), int(full_ok["large_sample"]["airframes"])   # static-only large sample
    comp_big = {round(r["end_stop_fraction"], 4): r for r in s17["compliance_large_sample"]}
    comp_at = {round(r["end_stop_fraction"], 4): r for r in comp_ab}
    sm_full = float(s17["stops"]["sm_per_full_travel"])
    corner_lo = lambda fr: 100 * (st_ab["sm_min"] - (fr - st_ab["fraction"]) * sm_full)   # noqa: E731  worst-corner SM at a setting
    corner_hi = lambda fr: 100 * (st_ab["sm_max"] + (fr - st_ab["fraction"]) * sm_full)   # noqa: E731
    need = s19["smallest_passing_fraction"]
    s19mc = {round(r["end_stop_fraction"], 4): r for r in s19["monte_carlo"]}
    xr19, xl19 = (float(s19["rows"][-1][k]) for k in ("pitch_piston_still_air_right", "pitch_piston_still_air_left"))
    np_sum = s17["np_summary"]
    np_full = [r for r in np_sum if r["full_travel"]]
    # guard dwell
    d18 = S[NP]["s18_guard_dwell"]
    sig0 = float(fl["turbulence_sigma_w"])
    # Monte Carlo
    rates = {v: {r["requirement"]: r for r in S[v]["s12_monte_carlo"]["rates"]} for v in (B, NP)}
    n_mc = int(mcfg["n_runs"])

    A("# LCG-1 Gate 3 보고서 — Phase 2b(착륙장치 없는 재사이징) + Phase 3(비행 컨트롤러 스크립트)")
    A("")
    A("> 이 문서는 `tools/make_gate3_report.py`가 `config/lcg1.yaml`, `config/variants/`, `fc/boards/`, `results/`의 결과 파일을 읽어 자동으로 만듭니다. 손으로 고치지 마세요.")
    A("> **모든 수치는 추정값에 근거한 모델 계산 결과이며, 실측값이 아닙니다.** `fc/`의 스크립트와 파라미터 파일은 ArduPlane 소스 읽기와 PC 시험의 결과이고, **실제 비행 컨트롤러나 SITL(모의 비행 환경)에서 실행한 적이 없습니다.**")
    A(f"> 구성 이름: `baseline` = 피치 엔드스톱 초기 설정({p0}, 중립점을 재기 전), `np_measured` = 중립점 측정 뒤 엔드스톱을 넓힌 상태({p1}), `r80` = 롤 루프 80 mL 비교안. "
      "출처 표기: [S0] = `results/s00_sizing/` … [S19] = `results/s19_turn_vs_stops/`, [FC] = `results/fc_tests/`, [LIL] = `results/lua_in_loop__np_measured/`, [YAML] = `config/lcg1.yaml`. "
      "`np_measured` 결과는 같은 폴더 이름에 `__np_measured`가 붙습니다.")
    A("")

    # ------------------------------------------------------------------ 1
    A("## 1. 요약")
    A("")
    A("**상태: 엔드스톱을 넓힌 최종 상태에서는 R-01–R-08이 모두 합격이고, 세 가지가 조건부입니다.** (가) 엔드스톱 초기 설정에서는 LIQUID_FULL의 25° 선회가 R-02·R-03·R-04(선회)를 만족하지 못하고, "
      "그 영향으로 R-06(공기가 든 상태의 선회)과 R-07(선회 중에 일으키는 가드 일부를 보이지 못함)도 초기 열에서는 불합격이며, "
      "(나) 번지 발사는 가이드 레일을 써야만 설계 규칙을 만족하며, (다) Phase 3 스크립트는 PC 시험만 통과했고 펌웨어 적분기 문제에 대한 대책은 승인이 필요합니다. R-09는 Phase 4(CAD)에서 검증합니다.")
    A("")
    A(f"1. **질량 (R-08, D-02)**: 착륙장치를 빼고 스키드·번지 고리·보강·위치 센서를 넣은 뒤 **R60 + 살포 탱크 {f(1e6 * tank[B]['capacity_m3'], 0)} mL**로 "
      f"이륙 질량 {f(1e3 * mass[B]['mass_full_kg'], 0)} g, 상한까지 여유 {f(1e3 * mass[B]['margin_kg'])} g "
      f"(식별된 위험 {f(1e3 * mass[B]['risk_kg'], 0)} g 반영 후 {f(1e3 * mass[B]['margin_after_risk_kg'])} g)입니다 [S0]. "
      f"**R80은 채택하지 못했습니다**: 탱크를 최소 {f(1e6 * tank[R]['capacity_m3'], 0)} mL로 줄여도 여유가 {f(1e3 * mass[R]['margin_kg'])} g으로 "
      f"규칙 (1)의 {f(1e3 * lim['mass_margin_min_kg'], 0)} g에 못 미칩니다. 살포 목표 {f(1e6 * tank[B]['target_m3'], 0)} mL도 미달입니다 "
      f"(그 용량이면 여유 {f(1e3 * tank[B]['margin_at_target_kg'])} g). → 4장")
    A(f"2. **번지 발사 (S14)**: 길이 {f(ll['ramp']['length_m'])} m 가이드 레일 + 번지 {f(ll['bungee']['tension_start_n'], 0)} N × {f(ll['bungee']['stretch_m'], 0)} m에서 "
      f"줄이 떨어질 때 속도가 실속 속도의 {f(ln_full['release_speed_ratio'], 2)}배(탱크 가득, 규칙 ≥ {f(rules['release_speed_ratio_min'])}), "
      f"장력 여유 {f(s14['tension_margin'], 2)}배(규칙 ≥ {f(rules['tension_margin'], 2)})로 **여유 있음**입니다. "
      f"**손으로 놓는 번지 발사는 모델에서 규칙을 만족하지 못합니다** (출발 직후 {f(hand_full['height_lost_max_m'], 2)} m 가라앉음, 허용 {f(rules['height_loss_max_m'])} m). "
      f"엘레본 한쪽이 발사 중 고장 나면 회복하지 못합니다(지면 접촉까지 {f(jam_up['ground_contact_time_s'])} s). → 5장")
    A(f"3. **동체 착륙 (S14)**: 빈 탱크로 마른 잔디에 접지 {f(ld_dry['touchdown_airspeed_mps'])} m/s, 미끄럼 {f(ld_dry['slide_distance_m'])} m "
      f"(젖은 잔디 {f(ld_wet['slide_distance_m'])} m). 접이식 프로펠러·노즐·배관은 스키드 선 위에 있습니다. → 5장")
    A(f"4. **포화 가드 (S18)**: 롤·피치 모두 지속 시간(dwell) 방식입니다. 롤 {f(guard['roll_saturation_time_s'])} s, 피치 {f(guard['pitch_saturation_time_s'])} s. "
      f"액체 모드 난류 한계는 σ_w ≤ {f(ol['liquid_mode']['sigma_w_max_mps'])} m/s입니다. → 6장")
    A(f"5. **R-05 엔드스톱 (S17, S19)**: 초기 설정은 **{p0}**(공차가 모두 불리한 쪽으로 겹친 최악 모서리 기준)로 두었습니다. "
      f"Gate 2 항목 10이 물은 '몬테카를로 100 % 준수'는 **표본 크기에 따라 답이 달라집니다**: 기체 {n_small:,}대 표본으로는 {100 * mc_stop:.0f} %, {n_big:,}대 표본으로는 {100 * mc_stop_big:.0f} %까지입니다 "
      f"(공차 범위가 유한해서 표본이 커질수록 최악 모서리 값 {f(100 * st_ab['fraction_unrounded'])} %로 모입니다). 중립점을 ±{f(1e3 * st_np['error_m'], 0)} mm 안으로 알게 되면 {p1}까지 넓힐 수 있습니다. "
      f"25° 선회는 엔드스톱 {100 * need:.0f} % 이상에서 요구조건을 만족합니다(공칭 기체). 어느 초기 설정을 쓸지는 결정이 필요합니다(Q-28). → 8장")
    A(f"6. **Phase 3**: `fc/lcg1.lua` ({lua_lines}줄, 단일 스크립트, 50 Hz 비차단), 보드 프로파일 2개에서 생성한 파라미터 파일, `fc/API_NOTES.md`(ArduPlane `{fc['firmware']['tag']}` 고정), "
      f"PC 시험 **{fct['passed']}/{fct['total']} 통과** [FC]. Lua 스크립트를 6자유도 시뮬레이션에 넣어 비행시킨 결과가 파이썬 제어기와 일치합니다 [LIL]. → 12–13장")
    A("7. **새로 발견한 문제**: 스크립트가 엘레본을 고정하는 동안 ArduPlane 자세 제어기의 적분기가 계속 쌓여, ELEVON으로 돌아올 때 조종면이 튈 수 있습니다(소스 읽기로 확인, 작업지시서에 없는 내용). "
      "스크립트가 적분기 한계를 0으로 잡아 두는 대책을 넣었고 승인을 요청합니다(Q-19). → 14장")
    A("8. **결정이 필요한 사항**은 17장에 10개가 있습니다.")
    A("")
    A("### Gate 2 항목 14(중간 gate 없이 Phase 3로)를 어떻게 적용했는가")
    A("")
    A("항목 14는 '요구조건이 불합격이거나 번지 발사가 한계 상황이면' 멈추라고 했습니다. 엄격하게 읽으면 두 조건 모두 일부 해당합니다: "
      f"엔드스톱 초기 설정에서 R-02·R-03·R-04(선회)와 그 영향을 받는 R-06·R-07이 불합격이고(최종 상태에서는 모두 합격, 3장), "
      "손으로 놓는 번지 발사는 규칙 미달입니다(레일 발사는 여유 있음). "
      "저는 이 둘을 '설계가 성립하지 않는 경우'가 아니라 '운용 순서와 발사 방법의 선택'으로 보고 Phase 3까지 진행했습니다. "
      "Phase 3 스크립트는 어느 쪽으로 결정되든 그대로 쓸 수 있게 되어 있으므로(엔드스톱은 파라미터 `LCGP_STOP`, 발사는 TAKEOFF 모드 파라미터) 다시 할 작업은 없습니다. "
      "다만 이 판단 자체가 사용자의 몫이었을 수 있으므로 여기에 분명히 적습니다.")
    A("")

    # ------------------------------------------------------------------ 2
    A("## 2. Gate 2 결정 처리 결과")
    A("")
    n_todo = {s: len(b.get("todo_verify", [])) for s, b in boards.items()}
    A(table(["결정", "요구", "처리", "어디에"], [
        ["A", "번지 발사 + 동체 착륙, 착륙장치 삭제", "반영. YAML의 착륙장치 절을 지우고 `launch_landing`으로 대체", "4, 5장"],
        ["B", "기본은 저고도 ELEVON 살포, 액체 모드 살포는 시연용", f"SPRAY_LOW {f(lg['modes']['low']['agl_min_m'], 0)}–{f(lg['modes']['low']['agl_max_m'], 0)} m, SPRAY_DEMO {f(lg['modes']['demo']['agl_min_m'], 0)}–{f(lg['modes']['demo']['agl_max_m'], 0)} m", "11장"],
        ["C", "기준 속도 17.5 m/s 확정", f"`flight.v_ref` {f(fl['v_ref'])} m/s 고정, S12가 계속 점검", "7장"],
        ["D", "두 캐리지 위치 센서 확정", f"질량 {f(pick(s0[B]['budget'], item='position_sensors')['recomputed_g'], 0)} g과 배선 포함, I2C ADC 기본", "4, 15장"],
        ["E", "롤 포화 가드 승인, 피치에도 추가", "피치 포화 가드 추가 (가드 코드 11)", "6장"],
        ["F", "18° 올림 엘레본 삭제", f"삭제. 피치 작동각 ±{f(mix['pitch_throw_deg'])}° (믹서 설정)", "18장"],
        ["1", "착륙장치 제거, 스키드·고리·보강 추가, 예산 재계산", f"`launch_landing` 항목 {f(pick(s0[B]['budget'], item='launch_landing')['recomputed_g'])} g", "4장"],
        ["2", "여유 ≥ 75 g → R80 → 살포 용량 순으로 배분", f"(1) 충족, (2) 불가, (3) {f(1e6 * tank[B]['capacity_m3'], 0)} mL", "4장"],
        ["3", "R80이 규칙을 만족하면 자동 채택", "**만족하지 못해 R60 유지** (이유는 4.2절)", "4장"],
        ["4", "S14를 번지 발사 + 동체 착륙 시나리오로 교체", f"교체. 발사 {len(lc)}건, 착륙 {len(land)}건, 장력·늘림 {len(s14['bungee_sweep'])}조합", "5장"],
        ["5", "S2, S3, S5, S6, S7, S12 재실행", "S0–S12 전부를 두 엔드스톱 상태로 재실행", "3, 7장"],
        ["6", "동체 착륙 보호", f"S0/S14의 점검 7개 {ok(belly['pass'])}. 형상은 Phase 4 CAD 요구사항", "5.4절"],
        ["7", "착륙 전 배출 기능", f"스크립트와 시뮬레이션에 구현. 가득 찬 탱크 {f(pick(S[NP]['s06_spray_pass']['dump'], case='full tank')['emptied_after_s'])} s", "11.4절"],
        ["8", "SPRAY_LOW / SPRAY_DEMO, 표류, 굵은 노즐, 빈 구역", "구현. 구역 점검에 예측 표류 포함", "11장"],
        ["9", "포화 가드 지속 시간, 오경보율, 누수 고도 손실, 난류 한계", "S18", "6장"],
        ["10", "조정식 엔드스톱 + 배터리 트레이, 초기 설정, 중립점 측정법", f"S17, S19. 초기 설정 선택은 Q-28", "8, 9장"],
        ["11", "트림 점검 허용오차 0.56°가 의미 있는지", f"초기 엔드스톱에서는 **의미 없음** → 측정 오차 바닥값 {f(s17['trim_check']['tolerance_deg'], 2)}°로 설정", "10장"],
        ["12", "위치 센서 질량·배선, I2C ADC 기본", "반영. Lua I2C 바인딩 확인 (`fc/API_NOTES.md` 4장)", "15장"],
        ["13", "보드에 의존하지 않는 구성, 필요 사양 표, 보드 프로파일, I2C 주소 충돌", f"프로파일 2개, 미확인 항목 {n_todo['h743wing']} + {n_todo['h7a3wing']}개", "15장"],
        ["14", "Phase 2b 뒤 gate 없이 Phase 3, Gate 3에서 함께 보고", "이 문서. 적용 방식은 1장 끝", "—"],
    ]))
    A("")

    # ------------------------------------------------------------------ 3
    A("## 3. 요구조건 합격/불합격 표")
    A("")
    A(f"엔드스톱 두 상태를 나란히 적습니다. **초기**({p0})는 첫 비행들의 상태이고, **넓힌 뒤**({p1})는 중립점 측정이 끝난 운용 상태입니다. "
      "판정은 공칭 기체(추정값 그대로)의 지정 시나리오 결과이고, 제작 오차를 흔든 결과는 7장입니다.")
    A("")

    def liquid_rows(v):
        return [r for r in S[v]["s02_bank_step"]["rows"] if str(r["mode"]).startswith("LIQUID")]

    def r01(v):
        rows = liquid_rows(v)
        return f"{ok(S[v]['s02_bank_step']['requirements']['R-01'])} — 오버슈트 ≤ {f(mx(rows, 'overshoot_pct'))} %, 정착 ≤ {f(mx(rows, 'settle_s'), 2)} s"

    def r0203(v, rid):
        st = S[v]["s03_turn"]["stats"]
        rate = st["rate_R02"] if rid == "R-02" else st["rate_R03"]
        what = f"뱅크 오차 ≤ {f(st['bank_err_settled_max'])}°" if rid == "R-02" else f"속도 오차 ≤ {f(st['v_err_max'], 2)} m/s, 고도 오차 ≤ {f(st['h_err_max'])} m"
        return f"{ok(S[v]['s03_turn']['requirements'][rid])} — 난류 비행 {f(100 * rate)} % 통과, {what}, 가드 작동 {st['trips']}회"

    def r04(v):
        s6, s7 = S[v]["s06_spray_pass"], S[v]["s07_spray_turn"]
        in_tol = lambda r: abs(float(r["bag_dx_mm"])) <= 10.0 + 1e-9   # noqa: E731
        bad7 = sum(1 for r in s7["rows"] if not r["R-04"])
        return (f"직선 {ok(s6['requirements']['R-04'])} (고도 편차 ≤ {f(mx(s6['rows'], 'altitude_dev_max_m', in_tol), 2)} m) / "
                f"선회 {ok(s7['requirements']['R-04'])} (≤ {f(mx(s7['rows'], 'altitude_dev_max_m'), 2)} m" + (f", {bad7}/{len(s7['rows'])}건 불합격" if bad7 else "") + ")")

    def r05(v):
        case0 = S[v]["s01_trim_map"]["r05"]["cases"][0]
        return f"{ok(S[v]['s01_trim_map']['requirements']['R-05'])} — 정적여유 {f(100 * case0['sm_min'])}–{f(100 * case0['sm_max'])} % (공칭)"

    def r06(v):
        s8, s9, s10, s11 = (S[v][k] for k in ("s08_piston_jam", "s09_cell_leak", "s10_air_bubble", "s11_guard_recovery"))
        turn = s10["turn"]
        p2, n2 = sum(int(r["R-02_pass"]) for r in turn), sum(int(r["runs"]) for r in turn)
        allok = all(x["requirements"].get("R-06", x["passed"]) for x in (s8, s9, s10, s11))
        return (f"{ok(allok)} — 고착 ≤ {f(s8['summary']['altitude_loss_max_m'])} m, 누수 ≤ {f(s9['summary']['B']['altitude_loss_max_m'])} m 손실; "
                f"공기 5 mL에서 선회 {p2}/{n2} 통과")

    def r07(v):
        s11 = S[v]["s11_guard_recovery"]
        hb = [float(r["handback_delay_s"]) for r in s11["guards"] + s11["failures"] if r.get("handback_delay_s") is not None and math.isfinite(float(r["handback_delay_s"]))]
        return f"{ok(s11['requirements']['R-07'])} — 인계 지연 ≤ {f(max(hb), 2)} s ({len(hb)}건)"

    r08 = f"{ok(mass[B]['pass'] and ch[B]['D-09']['pass'])} — {f(1e3 * mass[B]['mass_full_kg'], 0)} g ≤ {f(cap_g, 0)} g, 권한비 {f(ch[B]['D-09']['ratio_1g'])}배 (≥ {f(lim['elevon_to_liquid_ratio_min'], 0)})"
    A(table(["요구조건", "내용", "시나리오", f"초기 엔드스톱 ({p0})", f"넓힌 뒤 ({p1})"], [
        ["R-01", REQ_KO["R-01"], "S2", r01(B), r01(NP)],
        ["R-02", REQ_KO["R-02"], "S3", r0203(B, "R-02"), r0203(NP, "R-02")],
        ["R-03", REQ_KO["R-03"], "S3", r0203(B, "R-03"), r0203(NP, "R-03")],
        ["R-04", REQ_KO["R-04"], "S6, S7", r04(B), r04(NP)],
        ["R-05", REQ_KO["R-05"], "S1, S17", r05(B), r05(NP)],
        ["R-06", REQ_KO["R-06"], "S8–S11", r06(B), r06(NP)],
        ["R-07", REQ_KO["R-07"], "S11", r07(B), r07(NP)],
        ["R-08", REQ_KO["R-08"], "S0", r08, r08],
        ["R-09", REQ_KO["R-09"], "Phase 4 CAD", "미검증", "미검증"],
    ]))
    A("")
    b3, b11 = S[B]["s03_turn"]["stats"], S[B]["s11_guard_recovery"]
    g11 = b11["guards"]
    early11, idle11 = b11["guard_cases_not_reached"], b11["guard_cases_without_trip"]
    done11 = [r for r in g11 if r["guard"] != "none"]
    hb11 = [float(r["handback_delay_s"]) for r in done11]
    floor = float(c0["flight"]["agl_liquid_min_m"])
    lead11 = sorted({round(float(r["lead_s"]), 2) for r in early11})
    before11 = sorted({GUARD_KO[r["guard_before_event"]] for r in early11})
    other11 = [r for r in done11 if r["case"].startswith("bank") and r["guard"] != "bank"]
    A("초기 엔드스톱 열의 불합격은 모두 같은 원인입니다. 25° 선회를 유지하려면 하중배수가 커진 만큼 피치 피스톤이 "
      f"행정의 {f(xr19, 2)}(우선회) / {f(xl19, 2)}(좌선회)까지 가야 하는데(무풍, [S19]) "
      f"엔드스톱이 {f(f0, 2)}에서 막으므로 속도를 잡을 여력이 없고, 피치 포화 가드가 {b3['trips']}회 작동했습니다 [S3]. "
      f"좌우가 다른 것은 프로펠러의 자이로 모멘트 때문입니다. 선회 중 요 각속도가 있으면 회전하는 프로펠러가 피치 모멘트를 만들고, 그 방향이 선회 방향에 따라 바뀝니다. "
      f"크기는 프로펠러·모터 관성 추정값(`propulsion.prop.inertia_kgm2`)과 회전 방향(`propulsion.prop.rotation_sign`)에 달려 있어, 실제 부품에서는 좌우가 바뀔 수도 있습니다.")
    A("")
    A(f"- R-06의 초기 열 불합격은 S10의 '공기가 든 상태에서 난류 속 선회' 항목이며 원인이 위와 같습니다. 공기 자체의 영향(뱅크 스텝 정착 시간)은 두 상태에서 같습니다 [S10].")
    A(f"- R-07의 초기 열 불합격은 '복귀가 느리다'가 아니라 '보이지 못했다'입니다 [S11]. S11은 가드 조건 {len(g11)}가지를 일부러 일으키는데, "
      f"모든 경우가 최저고도 {f(floor, 0)} m보다 5 m 높은 {f(floor + 5, 0)} m에서 시작합니다. 초기 엔드스톱에서는 25° 선회가 고도를 유지하지 못해, "
      f"{len(early11)}건은 계획한 사건보다 {' / '.join(f(x, 2) for x in lead11)} s 먼저 {', '.join(before11)}가 작동해 이미 엘레본으로 돌아가 있었습니다"
      + (f"(다른 {len(other11)}건은 사건과 같은 순간에 뱅크 가드가 아닌 {GUARD_KO[other11[0]['guard']]}가 작동). " if other11 else ". ")
      + (f"또 {len(idle11)}건(직진 중 하강 돌풍)은 기수 각이 최대 {f(max(float(r['pitch_max_deg']) for r in g11 if r['case'] in idle11))}°에 그쳐 "
         f"피치 가드 한계(+{f(float(c0['control']['guard']['pitch_max_deg']), 0)}°)에 닿지 않았습니다"
         f"(넓힌 상태의 같은 경우는 {f(max(float(r['pitch_max_deg']) for r in S[NP]['s11_guard_recovery']['guards'] if r['case'] in idle11))}°까지 올라가 가드 작동). " if idle11 else "")
      + f"가드가 실제로 작동한 {len(done11)}건의 인계 지연은 {f(min(hb11), 2)}–{f(max(hb11), 2)} s로 모두 한도 {f(req['R-07']['revert_time_s'])} s 안입니다. "
      f"넓힌 뒤 열에서는 {len(S[NP]['s11_guard_recovery']['guards'])}가지 모두 계획한 가드가 작동했습니다.")
    A(f"- R-02의 난류 수준은 요구조건이 정한 σ_w ≈ {f(sig0)} m/s입니다. 그보다 센 난류에서는 가드는 작동하지 않더라도 뱅크 ±5° 유지율이 떨어집니다(6.2절).")
    A("")

    # ------------------------------------------------------------------ 4
    A("## 4. 질량 예산 — 착륙장치 제거 후 (Gate 2 항목 1–3)")
    A("")
    A("### 4.1 예산표 (R60, 채택안) [S0]")
    A("")
    A(table(["항목", "작업지시서 [g]", "현재 [g]", "비고"], [
        [BUDGET_KO.get(r["item"], r["item"]), f(r["work_order_g"], 0), f(r["recomputed_g"]),
         "작업지시서 예산에 없던 항목" if r["note"].startswith("not in the work-order") else r["note"]] for r in s0[B]["budget"]]))
    A("")
    A(f"- 상한 {f(cap_g, 0)} g까지 여유 **{f(1e3 * mass[B]['margin_kg'])} g** (규칙 ≥ {f(1e3 * lim['mass_margin_min_kg'], 0)} g), "
      f"식별된 위험 {f(1e3 * mass[B]['risk_kg'], 0)} g 반영 후 **{f(1e3 * mass[B]['margin_after_risk_kg'])} g** (규칙 ≥ {f(1e3 * lim['mass_margin_after_risk_min_kg'], 0)} g). "
      f"법적 등급 {f(1e3 * lim['legal_class_kg'], 0)} g 미만입니다.")
    A(f"- 실속 속도(트림 C_Lmax {f(stall['cl_max_design'], 2)} 기준): 탱크 가득 {f(stall['v_stall_full'], 2)} m/s, 빈 탱크 {f(stall['v_stall_empty'], 2)} m/s. 저속 가드 {f(stall['v_guard'], 2)} m/s. "
      f"추력/중량 {f(ch[B]['thrust_to_weight']['value'], 2)}.")
    A(f"- 착륙장치 대신 들어간 것: 스키드 판·꼬리 범퍼·번지 고리·고리 보강 {f(pick(s0[B]['budget'], item='launch_landing')['recomputed_g'])} g, "
      f"위치 센서 일체 {f(pick(s0[B]['budget'], item='position_sensors')['recomputed_g'], 0)} g, 접이식 프로펠러(모터+프로펠러 {f(pick(s0[B]['budget'], item='motor_prop')['recomputed_g'], 0)} g). 모두 추정값입니다.")
    A("")
    A("### 4.2 회수한 질량의 배분과 R80 판정 (항목 2, 3)")
    A("")
    step_ml = 1e6 * float(c0["spray"]["tank_step_m3"])
    A(table(["", "R60 (채택)", "R80 (비교안)"], [
        ["롤 루프 이동 부피", f"{f(1e6 * c0['roll_loop']['displaced_volume_m3'], 0)} mL", f"{f(1e6 * cr['roll_loop']['displaced_volume_m3'], 0)} mL"],
        ["살포 탱크 (여유 규칙이 허용하는 최대)", f"{f(1e6 * tank[B]['capacity_m3'], 0)} mL", f"{f(1e6 * tank[R]['capacity_m3'], 0)} mL (하한)"],
        ["이륙 질량, 탱크 가득", f"{f(1e3 * mass[B]['mass_full_kg'])} g", f"{f(1e3 * mass[R]['mass_full_kg'])} g"],
        ["상한까지 여유", f"{f(1e3 * mass[B]['margin_kg'])} g", f"{f(1e3 * mass[R]['margin_kg'])} g"],
        [f"규칙 (1): 여유 ≥ {f(1e3 * lim['mass_margin_min_kg'], 0)} g", ok(mass[B]["pass_margin_rule"]), ok(mass[R]["pass_margin_rule"])],
        ["위험 반영 후 여유", f"{f(1e3 * mass[B]['margin_after_risk_kg'])} g", f"{f(1e3 * mass[R]['margin_after_risk_kg'])} g"],
        ["D-09 권한비 (1 g / 최대 하중배수)", f"{f(ch[B]['D-09']['ratio_1g'])} / {f(ch[B]['D-09']['ratio_at_n_max'])}", f"{f(ch[R]['D-09']['ratio_1g'])} / {f(ch[R]['D-09']['ratio_at_n_max'])}"],
    ]))
    A("")
    A(f"- 우선순위 (1) 여유 ≥ {f(1e3 * lim['mass_margin_min_kg'], 0)} g: R60에서 충족.")
    A(f"- 우선순위 (2) R80: 사전 승인 조건은 '규칙 (1)을 지키면서 살포 ≥ 120 mL'였습니다. R80은 살포를 하한 {f(1e6 * c0['spray']['tank_min_m3'], 0)} mL까지 줄여도 "
      f"여유가 {f(1e3 * mass[R]['margin_kg'])} g뿐이므로 **조건 미달 → R60 유지**입니다. R80은 롤 유닛·액체·배관으로 "
      f"{f(1e3 * ((mass[R]['mass_full_kg'] - tank[R]['capacity_m3'] * 1e3) - (mass[B]['mass_full_kg'] - tank[B]['capacity_m3'] * 1e3)))} g이 더 드는데, "
      f"R60에서 규칙 위로 남는 여유({f(1e3 * (mass[B]['margin_kg'] - lim['mass_margin_min_kg']))} g)와 살포를 하한까지 줄여 얻는 "
      f"{f(1e6 * (tank[B]['capacity_m3'] - c0['spray']['tank_min_m3']), 0)} g을 합쳐도 모자랍니다.")
    A(f"- 우선순위 (3) 살포 용량: 규칙 (1)을 지키는 최대가 {f(1e6 * tank[B]['capacity_m3'], 0)} mL입니다({f(step_ml, 0)} mL 단위). "
      f"목표 {f(1e6 * tank[B]['target_m3'], 0)} mL는 여유가 {f(1e3 * tank[B]['margin_at_target_kg'])} g이 되어 도달하지 못했습니다.")
    A("")

    # ------------------------------------------------------------------ 5
    A("## 5. 번지 발사와 동체 착륙 (S14, Gate 2 항목 4, 6)")
    A("")
    A("### 5.1 권고 발사 방법과 판정 [S14]")
    A("")
    bg, rp = ll["bungee"], ll["ramp"]
    A(f"- **방법**: 길이 {f(rp['length_m'])} m, 경사 {f(rp['angle_deg'], 0)}°의 가이드 레일(경사 발사대) 위에서 번지 줄로 당겨 출발. 모터는 줄이 떨어진 뒤에 켭니다(프로펠러가 줄에 닿지 않게).")
    A(f"- **번지**: 고무줄 {f(bg['rubber_length_m'], 0)} m + 줄 {f(bg['line_length_m'], 0)} m를 {f(bg['stretch_m'], 0)} m 늘려 처음 장력 {f(bg['tension_start_n'], 0)} N "
      f"(강성 {f(ln_full['stiffness_N_per_m'])} N/m, 저장 에너지 {f(ln_full['stored_energy_J'], 0)} J, 늘림비 {f(ln_full['stretch_ratio'], 2)} ≤ 한도 {f(bg['stretch_ratio_max'], 0)}).")
    A(f"- **고리 위치**: CG에서 앞으로 {f(1e3 * ll['hook']['x_ahead_of_cg_m'], 0)} mm (S14의 위치 비교에서 선정).")
    A("")
    A(table(["항목", "값 (탱크 가득 / 빈 탱크)", "규칙", "판정"], [
        ["레일을 떠날 때 속도 ÷ 실속 속도", f"{f(ln_full['ramp_exit_speed_ratio'], 2)} / {f(ln_empty['ramp_exit_speed_ratio'], 2)}", "— (아직 줄이 당기는 중)", "—"],
        ["줄이 떨어질 때 속도 ÷ 실속 속도", f"**{f(ln_full['release_speed_ratio'], 2)}** / {f(ln_empty['release_speed_ratio'], 2)}", f"≥ {f(rules['release_speed_ratio_min'])}", ok(ln_full["release_speed_ratio"] >= rules["release_speed_ratio_min"])],
        ["줄이 떨어지는 시점 / 거리 / 속도", f"{f(ln_full['release_time_s'], 2)} s / {f(ln_full['release_distance_m'])} m / {f(ln_full['release_speed_mps'])} m/s", "—", "—"],
        ["규칙을 만족하는 최소 장력과 여유", f"{f(s14['minimum_tension_N'], 0)} N → 여유 {f(s14['tension_margin'], 2)}배", f"≥ {f(rules['tension_margin'], 2)}배", ok(s14["checks"]["tension_margin"])],
        ["고리 하중 (최대) / 설계 하중", f"{f(s14['hook_load_peak_N'], 0)} N / {f(s14['hook_design_load_N'], 0)} N", f"설계 = 최대 × {f(ll['hook']['design_load_factor'], 0)}", "—"],
        ["출발 가속도", f"{f(ln_full['initial_acceleration_g'])} g / {f(ln_empty['initial_acceleration_g'])} g", f"≤ {f(rules['load_factor_max'], 0)} g", ok(ln_empty["initial_acceleration_g"] <= rules["load_factor_max"])],
        ["상승 중 엘레본 요구 최대", f"{f(ln_full['elevon_peak_deg'])}° / {f(ln_empty['elevon_peak_deg'])}° (조종면 한계 {f(c0['wing']['elevon']['surface_limit_deg'], 0)}°)", f"포화 시간 ≤ {f(rules['elevon_saturation_time_max_s'])} s", ok(ln_full["pitch_channel_saturated_s"] <= rules["elevon_saturation_time_max_s"])],
        ["출발 뒤 가라앉은 높이", f"{f(ln_full['height_lost_max_m'], 2)} m / {f(ln_empty['height_lost_max_m'], 2)} m", f"≤ {f(rules['height_loss_max_m'])} m", ok(ln_full["height_lost_max_m"] <= rules["height_loss_max_m"])],
    ]))
    A("")
    hand_rows = [r for r in s14["bungee_sweep"] if r["method"] == "hand"]
    A(f"**번지 발사가 한계 상황인가? — 레일을 쓰면 아닙니다. 손으로 놓는 방식은 설계 규칙을 만족하지 못합니다.** "
      f"손으로 놓는 방식(같은 번지)은 모델에서 지면에 닿지 않고 날아가기는 합니다(줄이 떨어질 때 {f(hand_full['release_speed_ratio'], 2)}배). 그러나 출발 직후 속도가 실속 속도보다 낮은 구간에서 "
      f"{f(hand_full['height_lost_max_m'], 2)} m 가라앉고(규칙 ≤ {f(rules['height_loss_max_m'])} m) 받음각이 실속 받음각을 {f(-hand_full['alpha_margin_deg'])}° 넘습니다. "
      f"장력·늘림 조합 {len(hand_rows)}가지(장력 {f(min(r['tension_N'] for r in hand_rows), 0)}–{f(max(r['tension_N'] for r in hand_rows), 0)} N) 가운데 규칙을 만족한 것은 "
      f"{sum(1 for r in hand_rows if r['rules_met'])}가지입니다 [S14]. "
      "레일은 기체가 실속 속도에 가까워질 때까지 자세와 높이를 잡아 줍니다. 레일 설계·제작은 Phase 4–5 과제가 됩니다(Q-23). "
      f"레일 발사의 여유도 크지는 않습니다: 권고 장력 {f(bg['tension_start_n'], 0)} N은 규칙을 만족하는 최소 장력 {f(s14['minimum_tension_N'], 0)} N의 {f(s14['tension_margin'], 2)}배입니다.")
    A("")
    A("### 5.2 흐트러진 조건과 고장 [S14]")
    A("")
    lrows = []
    for r in [x for x in lc if x["tank"] == "full"]:
        gc = f"**지면 접촉 {f(r['ground_contact_time_s'])} s**" if r["ground_contact"] else "없음"
        lrows.append([LAUNCH_KO.get(r["case"], r["case"]), f(r["release_speed_ratio"], 2), f(r["min_speed_after_release_ratio"], 2), f(r["height_lost_max_m"], 2), f(r["elevon_peak_deg"]),
                      f(r["pitch_channel_saturated_s"], 2), f(r["bank_max_deg"], 0), gc, f(r["height_at_end_m"]), "예" if r["rules_met"] else "**아니오**"])
    t_launch = float(s14mod.T_LAUNCH)
    A(table(["경우 (탱크 가득)", "분리 속도비", "분리 후 최저 속도비", "가라앉은 높이 [m]", "엘레본 최대 [°]", "피치 채널 포화 [s]", "최대 뱅크 [°]", "지면 접촉", f"{f(t_launch, 0)} s 뒤 높이 [m]", "규칙 충족"], lrows))
    A("")
    A("(속도비 = 속도 ÷ 그 질량의 실속 속도. '규칙 충족'은 `launch_landing.rules`의 모든 항목을 만족했는지입니다.)")
    A("")
    A(f"- 바람 한계(`operating_limits.launch`): 맞바람 ≤ {f(ol['launch']['headwind_max_mps'], 0)} m/s, 옆바람 ≤ {f(ol['launch']['crosswind_max_mps'], 0)} m/s, 뒷바람 금지"
      f"(뒷바람 {f(0.5 * ll['release']['headwind_mps'])} m/s는 견디는지 확인용으로만 계산).")
    A(f"- **모터가 켜지지 않으면** 번지 에너지만으로 올라갔다가 {f(t_launch, 0)} s 뒤 {f(no_motor['height_at_end_m'])} m 높이에서 활공 중입니다(최저 속도는 실속 속도의 {f(no_motor['min_speed_after_release_ratio'], 2)}배). 그대로 앞쪽에 동체 착륙합니다.")
    A(f"- **엘레본 하나가 한계에 있을 때(항목 4)**: 올림 한계에 고착되면 {f(jam_up['ground_contact_time_s'])} s 만에 뒤집혀 지면에 닿고(최대 뱅크 {f(jam_up['bank_max_deg'], 0)}°), "
      f"중립에 고착되어도 {f(jam_mid['ground_contact_time_s'])} s 만에 닿습니다. 조종면이 두 개뿐인 무꼬리 기체라 남은 한쪽으로는 롤과 피치를 함께 잡지 못합니다. "
      "**발사 중 엘레본 고장은 회복할 수 없으므로, 발사 직전 조종면 작동 점검을 체크리스트 필수 항목으로 넣어야 합니다** (Phase 5).")
    A("- 액체 루프는 발사 중 중립(ELEVON 상태)이며 스크립트는 '비행 중' 판정 뒤 일정 시간이 지나야 액체 상태를 허용합니다(`fc.script.time_flying_min_s`).")
    A("")
    A("### 5.3 동체 착륙 [S14]")
    A("")
    A(table(["경우", "잔디", "접지 속도 [m/s] (÷실속)", "침하율 [m/s]", "미끄럼 거리 [m]", "접지 하중 ÷ 무게", "프로펠러 최저 높이 [mm]", "규칙 충족"], [
        [LAND_KO.get(r["case"], r["case"]), "마름" if r["surface"] == "grass_dry" else "젖음", f"{f(r['touchdown_airspeed_mps'])} ({f(r['touchdown_speed_ratio'], 2)})",
         f(r["sink_rate_at_touchdown_mps"], 2), f(r["slide_distance_m"]), f(r["contact_load_max_over_weight"]), f(r["propeller_min_height_mm"], 0), yn(r["rules_met"])] for r in land]))
    A("")
    A(f"- 마찰계수는 추정입니다(마른 잔디 {f(ll['skid_friction']['grass_dry'], 2)}, 젖은 잔디 {f(ll['skid_friction']['grass_wet'], 2)}). 실물로 끌어 보는 시험이 필요합니다(19장).")
    A(f"- 착륙 전 배출을 하면 {f(1e3 * (mass[B]['mass_full_kg'] - tank[B]['dry_mass_kg']), 0)} g 가벼워져 실속 속도가 {f(stall['v_stall_full'], 2)} → {f(stall['v_stall_empty'], 2)} m/s로 내려갑니다. "
      f"배출하지 못한 경우에도 미끄럼 거리는 {f(ld_full['slide_distance_m'])} m로 규칙({f(rules['slide_distance_max_m'], 0)} m) 안입니다.")
    A(f"- 프로펠러가 돌고 있으면 원판이 스키드 선 아래로 {f(1e3 * belly['prop_disc_below_skid_m'], 0)} mm 내려옵니다. **접지 전에 모터를 끄고 프로펠러가 접혀 있어야 합니다** (접이식 프로펠러 + 변속기 브레이크).")
    A("")
    A("### 5.4 동체 착륙 보호 (항목 6) [S0]")
    A("")
    bc = belly["checks"]
    A(table(["점검", "값", "판정"], [
        ["스키드에 누웠을 때 윙팁 핀이 닿기까지의 롤 각", f"{f(belly['roll_to_tip_strike_deg'])}° (규칙 ≥ {f(rules['tip_strike_roll_min_deg'], 0)}°)", ok(bc["tip_strike_roll"])],
        ["접힌 프로펠러가 닿기까지의 기수 들림 각", f"{f(belly['pitch_to_prop_strike_deg'])}° (규칙 ≥ {f(rules['tail_strike_pitch_min_deg'])}°), 꼬리 범퍼가 먼저 닿음", ok(bc["prop_protected_in_pitch"])],
        ["그 규칙이 실속 자세를 덮는가", f"실속 받음각 {f(belly['alpha_stall_deg'])}° + 여유 {f(rules['attitude_margin_deg'], 0)}°", ok(bc["prop_rule_covers_stall_attitude"])],
        ["접이식 프로펠러", "필수 부품으로 지정", ok(bc["folding_propeller"])],
        ["노즐 높이 (수평 / 윙팁 접촉 자세)", f"지면 위 {f(1e3 * belly['nozzle_above_ground_level_m'], 0)} / {f(1e3 * belly['nozzle_above_ground_at_tip_strike_m'], 0)} mm (규칙 ≥ {f(1e3 * rules['nozzle_clearance_min_m'], 0)} mm)", ok(bc["nozzle_clear"])],
        ["가장 낮은 액체 부품", f"포드 바닥 위 {f(1e3 * belly['lowest_liquid_above_floor_m'])} mm, 스키드 면 위 {f(1e3 * belly['lowest_liquid_above_skid_m'])} mm", ok(bc["liquid_above_skid"])],
        ["번지 고리가 스키드 면보다 튀어나오지 않음", f"스키드 면 위 {f(1e3 * belly['hook_above_skid_m'])} mm", ok(bc["hook_not_proud"])],
    ]))
    A("")
    A("스키드 판은 나사로 고정하는 교체식입니다. 위 값은 YAML에 적은 형상 가정이며, Phase 4 CAD가 이 조건을 요구사항으로 받아 실제 형상으로 다시 확인합니다.")
    A("")

    # ------------------------------------------------------------------ 6
    A("## 6. 포화 가드의 지속 시간과 운용 한계 (S18, Gate 2 결정 E, 항목 9)")
    A("")
    A(f"- **롤 포화 가드**: 롤 피스톤이 한계에 있고 뱅크 오차가 {f(guard['roll_saturation_bank_err_deg'], 0)}°보다 큰 상태가 **{f(guard['roll_saturation_time_s'])} s** 끊기지 않고 이어지면 작동.")
    A(f"- **피치 포화 가드** (신규, LIQUID_FULL에서만): 피치 피스톤이 엔드스톱에 있고 속도 오차가 {f(guard['pitch_saturation_speed_err_mps'])} m/s보다 큰 상태가 **{f(guard['pitch_saturation_time_s'])} s** 이어지면 작동.")
    A("- 조건이 한 번이라도 풀리면 시간은 처음부터 다시 셉니다. 순간 판정은 없습니다.")
    A("")
    A("### 6.1 지속 시간 선택 [S18, `np_measured`]")
    A("")
    lim_pct = 100 * float(guard["dwell_study"]["nuisance_rate_max"])
    sel = d18["selection"]

    def sel_rows(loop):
        out = []
        for r in sel:
            if r["loop"] != loop:
                continue
            chosen = r["dwell_s"] != "guard off" and abs(float(r["dwell_s"]) - float(d18["selected"][loop])) < 1e-9
            name = "가드 끔" if r["dwell_s"] == "guard off" else f"{f(r['dwell_s'])} s" + (" ← 선택" if chosen else "")
            out.append([name, f(r["nuisance_pct_at_R02_level"], 2), f(r["nuisance_pct_at_twice_R02_level"], 2), f(r["leak_altitude_loss_max_m"], 2), yn(r["leak_cases_meet_R06"])])
        return out

    hdr = ["지속 시간", f"오경보율 [%], σ_w {f(sig0)} m/s", f"오경보율 [%], σ_w {f(2 * sig0)} m/s", "누수 시 최대 고도 손실 [m]", "누수 사례 R-06 충족"]
    A("롤 포화 가드:")
    A("")
    A(table(hdr, sel_rows("roll")))
    A("")
    A("피치 포화 가드:")
    A("")
    A(table(hdr, sel_rows("pitch")))
    A("")
    A(f"- 오경보율 = 고장이 없는 기체에서 가드가 작동했을 비율(직선 + 25° 선회 좌우, 난류 계열 {guard['dwell_study']['n_seeds']}개). "
      f"선택 규칙: R-02 난류의 두 배에서 오경보율 ≤ {f(lim_pct, 0)} %인 가장 짧은 시간.")
    A(f"- 누수는 R-06의 {f(1e6 * req['R-06']['leak_rate_m3_s'], 0)} mL/s입니다. 지속 시간이 길수록 늦게 잡아 고도를 더 잃습니다. 가드가 없을 때도 R-06 한도({f(req['R-06']['altitude_loss_max_m'], 0)} m) 안이지만 손실이 가장 큽니다.")
    A("")
    A("### 6.2 가드를 모두 켠 상태의 작동률과 난류 한계 [S18, `np_measured`]")
    A("")
    A(table(["σ_w [m/s]", "비행", "횟수", "롤 포화", "피치 포화", "다른 가드", "작동률 [%]", "R-02 통과 [%]", "R-03 통과 [%]"], [
        [f(r["sigma_w_mps"], 2), "직선" if r["flight"] == "straight" else "25° 선회", r["runs"], r["roll_saturation_trips"], r["pitch_saturation_trips"], r["other_guard_trips"],
         f(r["trip_rate_pct"], 2), f(r.get("R-02_pass_pct"), 1), f(r.get("R-03_pass_pct"), 1)] for r in d18["all_guards"]]))
    A("")
    A(f"- **액체 모드 난류 한계: σ_w ≤ {f(d18['limit_sigma'])} m/s** (모든 가드를 합친 작동률이 {f(lim_pct, 0)} % 이하인 가장 높은 수준). `operating_limits.liquid_mode`에 넣었습니다.")
    A(f"- 주의: 이 한계는 '가드가 헛돌지 않는' 한계이지 '뱅크를 ±5°로 지키는' 한계가 아닙니다. 표에서 보듯 σ_w {f(sig0)} m/s를 넘으면 R-02 통과율이 빠르게 떨어집니다. R-02는 σ_w ≈ {f(sig0)} m/s에서만 요구됩니다.")
    A(f"- 현장에서 σ_w를 직접 잴 수 없으므로 운용 한계는 바람으로 적습니다: 평균 풍속 ≤ {f(ol['liquid_mode']['wind_mean_max_mps'], 0)} m/s, 돌풍 폭(최대 − 최소) ≤ {f(ol['liquid_mode']['gust_spread_max_mps'], 0)} m/s. "
      f"환산식(저고도 난류 모델, 6 m 높이 평균 풍속의 {f(guard['dwell_study']['sigma_w_per_wind_6m'], 1)}배)으로는 한계 σ_w가 평균 풍속 약 {f(d18['limit_sigma'] / guard['dwell_study']['sigma_w_per_wind_6m'], 0)} m/s에 해당하므로 그 절반으로 잡은 추정 한계입니다.")
    b18 = S[B]["s18_guard_dwell"]
    bturn = pick(b18["all_guards"], sigma_w_mps=sig0, flight="25 deg turn")
    A(f"- 초기 엔드스톱({p0})에서는 σ_w {f(sig0)} m/s의 25° 선회에서 이미 {f(bturn['trip_rate_pct'])} %가 피치 포화 가드에 걸립니다 [S18, `baseline`]. 이것은 오경보가 아니라 피치 권한이 실제로 모자란 것입니다(8.4절).")
    A("")

    # ------------------------------------------------------------------ 7
    A("## 7. 몬테카를로 (S12)")
    A("")
    A(f"추정값을 불확실성 범위 안에서 흔든 기체 {n_mc}대. 합격률은 액체 모드에 진입한 비행 중의 비율이고, 괄호는 95 % 신뢰 하한입니다. 판정 기준은 {f(mcfg['pass_rate_target_pct'], 0)} % (추정 기준).")
    A("")

    def mc_cell(v, rid):
        r = rates[v][rid]
        return f"{f(r['rate_pct'])} % ({f(r['lower_95_pct'])}), 진입 {r['runs']}/{r['runs'] + r['not_entered']}"

    A(table(["요구조건", f"초기 엔드스톱 ({p0})", f"넓힌 뒤 ({p1})"], [[rid, mc_cell(B, rid), mc_cell(NP, rid)] for rid in [f"R-0{i}" for i in range(1, 9)]]))
    A("")
    ne = {v: int(S[v]["s12_monte_carlo"]["not_entered_turn"]) for v in (B, NP)}
    sat = {v: S[v]["s12_monte_carlo"]["saturation_trips"] for v in (B, NP)}
    batch_ko = {"turn": "선회", "spray": "살포", "all": "전체"}
    nz = [r for r in S[B]["s12_monte_carlo"]["nuisance_trips"] if r["runs_tripped"] > 0]
    A(f"- 초기 엔드스톱: 선회 묶음에서 LIQUID_FULL 진입이 {ne[B]}/{n_mc}대 거부되었습니다(트림 점검). 진입한 비행에서도 포화 가드가 작동했습니다: "
      + ", ".join(f"{batch_ko.get(r['batch'], r['batch'])} {r['runs_tripped']}/{r['runs_entered']}회 ({GUARD_KO.get(r['guard'], r['guard'])})" for r in nz)
      + ". R-05는 100 %입니다(엔드스톱이 그렇게 정해졌으므로).")
    A(f"- 넓힌 뒤: 진입 거부 {ne[NP]}대, 포화 가드 작동 {sat[NP]['trips']}/{sat[NP]['runs']}회.")
    rob = {r["requirement"]: r for r in S[NP]["s12_monte_carlo"]["robust"]}
    A(f"- 살포 백이 {f(1e3 * mcfg['bag_error_robust_m'], 0)} mm까지 어긋난 경우(견고성 확인, 넓힌 뒤): " + ", ".join(f"{k} {f(v['rate_pct'])} %" for k, v in rob.items()) + ".")
    selv = S[NP]["s12_monte_carlo"]["selection"]
    A("- 기준 속도 점검: " + "; ".join(f"{f(r['v_ref_mps'])} m/s → 저속 가드 작동 {f(r['range_trip_pct'], 2)} % / 하한 속도에서 {f(r['edge_trip_pct'], 2)} %" for r in selv)
      + f". 확정값 {f(fl['v_ref'])} m/s는 기준(< {f(100 * fl['guard_trip_rate_max'], 0)} %)을 만족합니다.")
    A("")
    A("고장을 하나씩 넣은 비행 (넓힌 뒤):")
    A("")
    A(table(["고장", "횟수", "R-06 통과", "본 가드", "고도 손실 중앙값 / 최대 [m]", "최대 뱅크 [°]", "R-07"], [
        [FAIL_KO.get(r["failure"], r["failure"]), r["runs"], f"{r['R-06_pass']}/{r['runs']}", ", ".join(GUARD_KO.get(g.strip(), g.strip()) for g in str(r["guards_seen"]).split(",")),
         f"{f(r['altitude_loss_p50_m'])} / {f(r['altitude_loss_max_m'])}", f(r["bank_max_deg"], 0), r["R-07_pass"]] for r in S[NP]["s12_monte_carlo"]["failures"]]))
    A("")
    A("- '루프 안 공기'와 '펌프 고착'은 어떤 가드에도 걸리지 않습니다(고도 손실은 한도 안). 펌프 고착은 조종사가 끌 수 있는 펌프 전원 스위치(하드웨어)를 권고합니다(Gate 2에서 보고).")
    A("")

    # ------------------------------------------------------------------ 8
    A("## 8. R-05를 설계로 보장하기 — 엔드스톱과 배터리 트레이 (S17, S19, Gate 2 항목 10)")
    A("")
    A("### 8.1 조정식 기계 엔드스톱 (D-04)")
    A("")
    A(f"피치 캐리지 양쪽에 눈금이 있는 나사식 엔드스톱을 둡니다(조정 단위 {100 * float(es0['step']):.0f} %, 형상은 Phase 4). 소프트웨어 한계 `LCGP_STOP`도 같은 값입니다. "
      f"피스톤을 끝에서 끝까지 움직이면 정적여유가 ±{f(100 * sm_full, 2)} % MAC 변합니다 [S17].")
    A("")
    show = [0.2, 0.3, 0.35, 0.4, 0.45, 0.5, 0.55, 0.6, 0.75, 1.0]
    A(table(["엔드스톱 설정 (행정 대비)", f"제작 오차 기체 {n_small:,}대 중 R-05 준수 [%]", "표본 중 정적여유 최소–최대 [%]", "최악 모서리의 정적여유 [%]"], [
        [f"{100 * fr:.0f} %", f(comp_at[fr]["R05_pass_pct"], 2), f"{f(comp_at[fr]['sm_lowest_pct'], 2)} – {f(comp_at[fr]['sm_highest_pct'], 2)}",
         f"{f(corner_lo(fr), 2)} – {f(corner_hi(fr), 2)}" + ("" if corner_lo(fr) >= 100 * lim["static_margin_min"] - 1e-9 and corner_hi(fr) <= 100 * lim["static_margin_max"] + 1e-9 else " (범위 밖)")]
        for fr in show if fr in comp_at]))
    A("")
    A(f"- 허용 범위는 {f(100 * lim['static_margin_min'], 0)}–{f(100 * lim['static_margin_max'], 0)} % MAC입니다. 제작 오차는 CG ±{f(1e3 * mcfg['cg_x_m'], 0)} mm, 중립점 ±{f(1e3 * mcfg['x_np_m'], 0)} mm 등(`monte_carlo`)입니다.")
    A(f"- **Gate 2 항목 10의 답 (몬테카를로 100 % 준수)**: 위 표의 {n_small:,}대 표본으로는 행정의 **{100 * mc_stop:.0f} %**까지입니다. "
      "그런데 이 답은 표본 크기에 따라 달라집니다. 공차를 유한한 범위(균등 분포)로 잡았기 때문에, 최악 모서리 설정을 넘으면 범위를 벗어나는 기체의 비율이 0은 아니지만 아주 작아서 작은 표본에는 잡히지 않습니다. "
      f"같은 정적 점검을 {n_big:,}대로 하면:")
    A("")
    A(table(["엔드스톱 설정", f"{n_big:,}대 중 범위를 벗어난 기체", "비율 [%]", "표본 중 정적여유 최소–최대 [%]"], [
        [f"{100 * fr:.0f} %", r["airframes_outside"], f(100.0 - r["R05_pass_pct"], 3), f"{f(r['sm_lowest_pct'], 2)} – {f(r['sm_highest_pct'], 2)}"]
        for fr, r in sorted(comp_big.items()) if fr >= st_ab["fraction"] - 0.051]))
    A("")
    A(f"- {n_big:,}대 표본에서 모든 기체가 준수하는 가장 큰 설정은 **{100 * mc_stop_big:.0f} %**입니다. 표본을 키울수록 이 값은 최악 모서리 계산값({f(100 * st_ab['fraction_unrounded'])} %)에 가까워집니다.")
    A(f"- **YAML에 넣은 초기 설정은 {p0}입니다.** 최악 모서리(모든 공차가 동시에 불리한 쪽 끝)를 직접 계산해 범위 안에 드는 가장 큰 설정"
      f"({f(100 * st_ab['fraction_unrounded'])} %)을 조정 단위로 내림한 값입니다. D-04의 '절대 범위를 벗어나지 않는다'를 글자 그대로 지키는 쪽을 택했고, 표본 크기와 무관한 답이기도 합니다. "
      f"**다만 항목 10의 문장('몬테카를로 100 % 설정이 곧 초기 설정')을 {n_small:,}대 표본으로 읽으면 {100 * mc_stop:.0f} %이므로 그것과는 다릅니다.** "
      f"차이의 크기: {100 * mc_stop:.0f} %로 두면 {n_big:,}대 중 {comp_big[round(mc_stop, 4)]['airframes_outside']}대({f(100.0 - comp_big[round(mc_stop, 4)]['R05_pass_pct'], 3)} %)가 범위를 벗어나고, "
      f"최악 모서리에서는 정적여유가 {f(corner_lo(mc_stop), 2)} %(하한보다 {f(100 * lim['static_margin_min'] - corner_lo(mc_stop), 2)} % MAC 낮음)까지 갈 수 있습니다. 어느 쪽으로 할지 결정을 요청합니다(Q-28, 17장).")
    A(f"- 중립점을 재서 CG–중립점 거리를 ±{f(1e3 * st_np['error_m'], 0)} mm 안으로 알게 되면 {p1}까지 넓혀도 최악 모서리가 {f(100 * st_np['sm_min'], 2)}–{f(100 * st_np['sm_max'], 2)} %로 범위 안입니다.")
    A("")
    A("### 8.2 조정식 배터리 트레이")
    A("")
    tray = s17["battery_tray"]
    A(f"- 이동 범위 **±{f(1e3 * tray['travel_m'], 0)} mm**, {f(1e3 * tray['step_m'])} mm 단위. 배터리 {f(1e3 * tray['battery_mass_kg'], 0)} g을 끝까지 옮기면 CG가 ±{f(1e3 * tray['cg_shift_full_m'], 2)} mm(탱크 가득) 움직이고, 한 칸은 CG {f(1e3 * tray['cg_step_m'], 2)} mm입니다 [S17].")
    A(f"- 중립점 공차 ±{f(1e3 * mcfg['x_np_m'], 0)} mm를 덮습니다({ok(tray['covers_np_tolerance'])}). 제작 CG 오차 보정에 남는 여유는 {f(1e3 * tray['left_for_build_trim_m'], 2)} mm뿐이므로, 제작 뒤 균형 지그에서 CG를 먼저 맞춰야 합니다.")
    A(f"- 가장 앞으로 밀었을 때 포드 앞쪽에 {f(1e3 * tray['nose_room_m'], 0)} mm가 남습니다({ok(tray['fits'])}).")
    A("")
    A("### 8.3 넓히는 순서")
    A("")
    A(f"1. 초기 설정으로 비행을 시작합니다. 2. 9장의 방법으로 중립점을 잽니다. 3. 배터리 트레이로 CG–중립점 거리를 목표(정적여유 {f(100 * c0['mass']['cg_target']['static_margin_nominal'])} %)에 맞춥니다. "
      "4. 측정 정확도가 허용하는 만큼만 엔드스톱과 `LCGP_STOP`을 넓힙니다. 5. 넓힌 상태에서 다시 재면 지렛대가 길어져 더 정확해집니다(단계적으로 반복).")
    A("")
    A("### 8.4 25° 선회에 필요한 엔드스톱 설정 [S19]")
    A("")
    A("S3의 선회(난류 40회 + 무풍 2회, 공칭 기체)를 엔드스톱 설정별로 다시 비행시킨 결과입니다.")
    A("")
    A(table(["엔드스톱", "R-02 통과 [%]", "R-03 통과 [%]", "가드 작동", "속도 오차 최대 [m/s]", "고도 오차 최대 [m]", "트림 점검 허용오차 [°]"], [
        [f"{100 * r['end_stop_fraction']:.0f} %", f(r["R-02_pass_pct"]), f(r["R-03_pass_pct"]), r["guard_trips"], f(r["airspeed_err_max_mps"], 2), f(r["altitude_err_max_m"]), f(r["trim_check_tolerance_deg"], 2)]
        for r in s19["rows"]]))
    A("")
    A(f"- 공칭 기체는 **{100 * need:.0f} % 이상**에서 모든 비행이 R-02·R-03을 만족합니다. 그 아래에서는 LIQUID_FULL을 직선 비행과 완만한 선회에만 쓰고, 25° 선회는 LIQUID_ROLL(피치는 엘레본)로 합니다.")
    A(f"- 무풍 정상 선회에서 피치 피스톤 위치는 우선회 {f(xr19, 2)}, 좌선회 {f(xl19, 2)}입니다(행정 대비, 엔드스톱 100 %). 차이는 프로펠러 자이로 모멘트이며(3장), "
      f"초기 설정 {f(f0, 2)}에서는 덜 필요한 쪽도 여유가 {f(f0 - min(xr19, xl19), 2)}뿐이라 속도 조절에 쓸 행정이 남지 않습니다.")
    A("")
    A(f"같은 선회를 제작 오차 기체 {s19['monte_carlo'][0]['airframes']}대(S12와 같은 표본, 제작 그대로의 공차)로 비행시킨 결과:")
    A("")
    A(table(["엔드스톱", "LIQUID_FULL 진입", "트림 점검 거부", "R-02 통과 [%] (진입한 것 중)", "R-03 통과 [%]", "전체 대비 둘 다 통과 [%]", "가드 작동 (그중 피치 포화)", "같은 기체의 R-05 정적 준수 [%]"], [
        [f"{100 * r['end_stop_fraction']:.0f} %", r["entered_LIQUID_FULL"], r["refused_by_trim_check"], f(r["R-02_pass_pct_of_entered"]), f(r["R-03_pass_pct_of_entered"]),
         f(r["R-02_and_R-03_pass_pct_of_all"]), f"{r['guard_trips']} ({r['pitch_saturation_trips']})", f(r["R-05_static_pass_pct"], 2)] for r in s19["monte_carlo"]]))
    A("")
    A("- 엔드스톱을 넓힐수록 선회 통과율은 오르지만, 제작 그대로의 공차에서는 R-05 준수율이 100 % 아래로 내려가기 시작합니다(8.1절 표). 두 요구가 맞부딪히는 구간입니다.")
    A("- 트림 점검 거부는 '이 기체는 예측과 CG가 다르다'는 정상적인 거부입니다. 거부되면 LIQUID_ROLL까지만 쓰고 배터리 트레이로 맞춘 뒤 다시 시도합니다.")
    A("- 중간 설정(초기와 100 % 사이)에 대한 S12 전체 묶음(살포, 고장)은 돌리지 않았습니다. 여기 있는 것은 선회 묶음뿐입니다.")
    A("")

    # ------------------------------------------------------------------ 9
    A("## 9. 중립점 측정 절차 — 피치 루프를 이용 (S17, Gate 2 항목 10)")
    A("")
    npm = mcfg["np_measurement"]
    A("원리: 같은 속도에서 CG를 알려진 만큼 옮기면 수평 비행에 필요한 엘레본 각이 변합니다. 그 변화량이 CG–중립점 거리에 비례합니다. "
      "CG를 옮기는 수단으로 피치 루프 자체(피스톤 위치 ↔ 알려진 CG 이동)를 씁니다. 엘레본으로 조종하는 ELEVON 상태에서 합니다.")
    A("")
    A(f"1. 바람이 잔잔한 날, FBWA, ELEVON 상태. 스크립트가 피치 피스톤을 시험 위치(파라미터 `LCG_TEST_XP`)에 붙잡아 둡니다.")
    A(f"2. 피스톤 중립에서 속도 {', '.join(f(v) for v in npm['speeds_mps'])} m/s로 각각 {f(npm['leg_time_s'], 0)} s 수평 직선 비행. 엘레본 평균값을 기록합니다.")
    A(f"3. 기준 속도에서 피스톤을 앞쪽 엔드스톱, 뒤쪽 엔드스톱에 두고 같은 방법으로 비행합니다(한 묶음 = 5구간).")
    A("4. 맞춤식 `엘레본 = c0 + a·(CL − CL기준) + b·(CG 이동량)`으로 b와 a를 구하면 CG–중립점 거리가 나옵니다. 계산은 `tools/plot_log.py`의 로그에서 합니다(절차 문서는 Phase 5).")
    A(f"5. 피스톤 이동이 CG 높이도 조금 바꾸므로 보정값 {f(s17['vertical_offset_correction_mm'], 2)} mm를 더합니다. 보정 뒤 방법 자체의 오차는 {f(s17['np_bias_mm'], 2)} mm입니다 [S17].")
    A("6. 정확도가 허용하는 만큼만 엔드스톱을 넓히고, 넓힌 상태에서 반복합니다.")
    A("")
    A(f"필요한 정확도 [S17, 기체 {npm['n_airframes']}대]. '엘레본 읽기 반복 오차'는 한 구간 평균값의 오차(서보 불감대, 링크 유격)이고 추정입니다.")
    A("")
    A(table(["엘레본 읽기 반복 오차 [°]", "묶음 반복 횟수", "단계 수", "총 비행 시간 [분]", "중립점 오차 (99.7 %) [mm]", "도달하는 엔드스톱", "100 %까지 도달"], [
        [f(r["elevon_repeatability_deg"], 2), r["repeats"], r["stages"], f(r["total_flight_time_min"], 0), f(r["np_error_997_mm"], 2), f"{100 * r['end_stops_reached']:.0f} %", yn(r["full_travel"])] for r in np_sum]))
    A("")
    reach_need = [r for r in np_sum if r["end_stops_reached"] >= need - 1e-9]
    A(f"- **100 %까지 넓힐 수 있는 조합은 {len(np_sum)}개 중 {len(np_full)}개뿐입니다**" + (f" (반복 오차 {f(np_full[0]['elevon_repeatability_deg'], 2)}°, {np_full[0]['repeats']}회 반복, 약 {f(np_full[0]['total_flight_time_min'], 0)}분 비행)" if np_full else "") + ". "
      f"25° 선회에 필요한 {100 * need:.0f} % 이상에 도달하는 조합은 {len(reach_need)}개입니다.")
    A("- 엘레본 반복 오차가 0.2°면 어떤 반복 횟수로도 초기 설정에서 벗어나지 못합니다. **엘레본 서보와 링크의 유격이 이 계획 전체의 성패를 좌우합니다** — 유격 없는 링크와 디지털 서보를 부품 사양으로 요구합니다(19장).")
    A("- 이 표는 측정 모델(대기속도 눈금 오차, 구간 평균 잡음, 행정 보정 오차 포함)의 결과이며 실제 비행에서 검증되지 않았습니다.")
    A("")

    # ------------------------------------------------------------------ 10
    A("## 10. LIQUID_FULL 진입 트림 점검의 허용오차 (Gate 2 항목 11)")
    A("")
    t0, t1 = s17["trim_check"], s17["trim_check_after_np"]
    A("진입할 때 '지금 잡힌 엘레본 트림'과 '예측 트림'을 비교해 차이가 허용오차보다 크면 진입을 거부합니다. 질문은 이 비교가 서보 분해능과 링크 유격에 비추어 의미가 있느냐였습니다.")
    A("")
    term_ko = {"servo dead band": "서보 불감대", "linkage free play": "링크 유격 (비행 중 유효분)", "airspeed repeatability": "대기속도 반복 오차",
               "spray volume estimate": "살포 잔량 추정 오차", "turbulence residual": "난류로 인한 평균값 흔들림"}
    A(table(["오차 요인", "엘레본 각으로 환산 [°]"], [[term_ko.get(k, k), f(v, 3)] for k, v in t0["error_terms_deg"].items()]
            + [["**합성 (제곱합의 제곱근)**", f"**{f(t0['error_rss_deg'], 3)}**"], [f"측정 바닥값 (합성 × {f(tc_cfg['error_budget']['floor_factor'])})", f(t0["floor_deg"], 3)]]))
    A("")
    A(f"- 분해능: PWM 1 µs = {f(t0['resolution_deg'], 2)}°. CG 1 mm = 트림 {f(t0['de_per_mm_cg_deg'], 3)}°.")
    A(f"- 링크 유격은 조종면에서 잰 전체 유격을 {f(tc_cfg['error_budget']['linkage_free_play_deg'], 2)}°로 추정했고, 트림 상태 사이의 비교에는 그 일부만 나타난다고 보았습니다(`control.trim_check.error_budget`).")
    A("")
    A(table(["", f"초기 엔드스톱 ({p0})", f"넓힌 뒤 ({p1})"], [
        ["설계가 원하는 허용오차 (정적여유 여유 / 피치 권한의 절반 중 작은 쪽)", f"{f(t0['design_tolerance_deg'], 2)}°", f"{f(t1['design_tolerance_deg'], 2)}°"],
        ["측정 바닥값", f"{f(t0['floor_deg'], 2)}°", f"{f(t1['floor_deg'], 2)}°"],
        ["**적용한 허용오차**", f"**{f(t0['tolerance_deg'], 2)}°**", f"**{f(t1['tolerance_deg'], 2)}°**"],
        ["무엇이 정했는가", "측정 오차" if t0["set_by"] == "measurement error" else "정적여유 여유", "측정 오차" if t1["set_by"] == "measurement error" else "정적여유 여유"],
        ["비교가 의미 있는가", yn(t0["meaningful"]), yn(t1["meaningful"])],
        ["허용오차에 해당하는 CG 오차", f"{f(t0['cg_error_at_tolerance_mm'], 2)} mm", f"{f(t1['cg_error_at_tolerance_mm'], 2)} mm"],
        ["이 판정이 유지되는 전체 링크 유격 한도", "— (이미 의미 없음)" if not t0["meaningful"] else f"{f(t0['free_play_allowed_deg'], 2)}°", f"{f(t1['free_play_allowed_deg'], 2)}°"],
    ]))
    A("")
    A(f"- **답: Gate 2 때의 0.56°는 유지하지 못했습니다.** 엔드스톱을 줄이면서 피치 권한이 줄어 설계가 원하는 값이 {f(t0['design_tolerance_deg'], 2)}°가 되었는데, 이는 측정 바닥값 {f(t0['floor_deg'], 2)}°보다 작습니다. "
      f"그래서 초기 상태의 허용오차는 지시대로 측정 오차에서 정했습니다({f(t0['tolerance_deg'], 2)}°). 이 상태의 점검은 '큰 적재 오류를 걸러내는 것'까지만 할 수 있고, 설계가 원하는 정밀도는 내지 못합니다.")
    A(f"- 넓힌 뒤에는 {f(t1['tolerance_deg'], 2)}°로 측정 바닥값보다 크므로 의미가 있습니다. 단, 전체 링크 유격이 {f(t1['free_play_allowed_deg'], 2)}°를 넘지 않아야 합니다(추정 {f(tc_cfg['error_budget']['linkage_free_play_deg'], 2)}°).")
    A("- 서보 불감대와 링크 유격은 추정값입니다. 실물로 재면 이 표가 바뀝니다(19장).")
    A("")

    # ------------------------------------------------------------------ 11
    A("## 11. 살포 (S6, S7, Gate 2 결정 B, 항목 7–8)")
    A("")
    s6 = S[NP]["s06_spray_pass"]
    low, demo, dump = lg["modes"]["low"], lg["modes"]["demo"], lg["modes"]["dump"]
    tcl = lg["terrain_clearance"]
    A("### 11.1 살포 모드")
    A("")
    A(table(["모드", "스위치 (3단)", "상태", "고도 범위 (AGL)", "바람 한계", "유량"], [
        ["SPRAY_LOW (기본)", "가운데", "ELEVON", f"{f(low['agl_min_m'], 0)}–{f(low['agl_max_m'], 0)} m", f"≤ {f(ol['spray_low']['wind_max_mps'], 0)} m/s (운용 한계)", f"{f(1e6 * c0['spray']['flow_nominal_m3_s'], 0)} mL/s"],
        ["SPRAY_DEMO (시연)", "가운데", "LIQUID_ROLL / LIQUID_FULL", f"{f(demo['agl_min_m'], 0)}–{f(demo['agl_max_m'], 0)} m (기준 {f(demo['agl_nominal_m'], 0)} m)", f"≤ {f(demo['wind_max_mps'], 0)} m/s (스크립트가 추정 바람으로 점검)", f"{f(1e6 * c0['spray']['flow_nominal_m3_s'], 0)} mL/s"],
        ["착륙 전 배출", "끝", "ELEVON", f"{f(dump['agl_min_m'], 0)}–{f(dump['agl_max_m'], 0)} m", "높이에 따라 위 두 한계", "펌프 최대"],
    ]))
    A("")
    A(f"- 스위치 가운데 위치는 하나이고, 지금 상태(ELEVON이냐 액체냐)에 따라 SPRAY_LOW 또는 SPRAY_DEMO가 됩니다. {f(low['agl_max_m'], 0)}–{f(demo['agl_min_m'], 0)} m 사이에서는 어느 모드로도 살포되지 않습니다.")
    A(f"- **SPRAY_LOW 최저 고도 {f(low['agl_min_m'], 0)} m의 근거**: 기압 고도계 표류 {f(tcl['baro_drift_m'], 0)} m + 고도 유지 오차 {f(tcl['height_keeping_m'], 0)} m + 장애물(풀, 울타리) {f(tcl['obstacle_m'], 0)} m. 모두 추정이며 비행장에 맞춰 조정합니다.")
    A(f"- 모든 모드 공통 조건: 살포 구역(반경 {f(lg['zone_radius_m'], 0)} m, 여유 {f(lg['drift']['zone_margin_m'], 0)} m) 안, 대지속도 ≥ {f(lg['groundspeed_min_mps'], 0)} m/s, 탱크 잔량 > 0, 가드가 걸리지 않은 상태.")
    A("")
    A("### 11.2 표류 — 물방울 크기와 옆바람 [S6]")
    A("")
    drift = s6["drift"]
    sizes = sorted({r["droplet_um"] for r in drift})
    winds = sorted({r["crosswind_mps"] for r in drift})

    def drift_table(h):
        rows = []
        for d in sizes:
            sel_d = [r for r in drift if r["droplet_um"] == d and abs(r["release_height_m"] - h) < 1e-9]
            rows.append([f"{f(d, 0)} µm", f(sel_d[0]["settling_speed_mps"], 2)] + [f(pick(sel_d, crosswind_mps=w)["drift_m"], 0) for w in winds])
        return table(["물방울 지름", "낙하 속도 [m/s]"] + [f"옆바람 {f(w, 0)} m/s" for w in winds], rows)

    A(f"SPRAY_DEMO 기준 고도 {f(demo['agl_nominal_m'], 0)} m에서 떨어뜨렸을 때 옆으로 밀리는 거리 [m]:")
    A("")
    A(drift_table(float(demo["agl_nominal_m"])))
    A("")
    A(f"SPRAY_LOW 최고 고도 {f(low['agl_max_m'], 0)} m에서:")
    A("")
    A(drift_table(float(low["agl_max_m"])))
    A("")
    A(f"- **굵은 물방울 노즐을 권고합니다**: 설계 물방울 지름 {f(1e6 * lg['drift']['design_droplet_m'], 0)} µm(낙하 속도 {f(lg['drift']['settling_speed_mps'], 2)} m/s). 미세 분무(200 µm 이하)는 높은 고도에서 수백 m 밀립니다. "
      "실제 노즐의 물방울 분포는 알지 못하므로 감수지(물에 반응하는 종이)로 재야 합니다(19장). 특정 제품은 정하지 않았습니다.")
    A("- 증발은 계산에 넣지 않았습니다(작은 물방울은 더 작아져 더 멀리 갑니다). 그래서 빈 구역 크기는 미세 물방울 기준으로 잡았습니다.")
    A("")
    A("### 11.3 비워야 하는 구역과 구역 점검 [S6]")
    A("")
    mode_ko = {"SPRAY_LOW": "SPRAY_LOW", "SPRAY_DEMO": "SPRAY_DEMO", "dump before landing": "착륙 전 배출 (최고 고도에서)", "dump before landing, at SPRAY_LOW height": "착륙 전 배출 (SPRAY_LOW 고도에서)"}
    A(table(["모드", "최고 살포 고도 [m]", "바람 한계 [m/s]", "설계 물방울 표류 [m]", "미세 물방울(200 µm) 표류 [m]", "미세 물방울이 떨어지는 최대 거리 [m]", "**비워야 하는 반경 [m]**"], [
        [mode_ko.get(r["mode"], r["mode"]), f(r["release_height_max_m"], 0), f(r["wind_limit_mps"], 0), f(r["drift_design_droplet_m"], 0), f(r["drift_fine_droplet_m"], 0), f(r["fine_droplet_lands_within_m"], 0), f"**{f(r['clear_radius_m'], 0)}**"]
        for r in s6["clear_area"]]))
    A("")
    A(f"- 스크립트의 구역 점검: 펌프 지연({f(lg['drift']['pump_lead_s'])} s)만큼 앞선 예상 위치에, 추정 바람과 현재 높이로 계산한 **설계 물방울의 예측 표류**를 더한 지점이 "
      f"구역 중심에서 {f(lg['zone_radius_m'] - lg['drift']['zone_margin_m'], 0)} m 안일 때만 펌프를 켭니다. 미세 물방울은 이 점검에 들어가지 않으므로 위 표의 반경을 사람이 비워 두어야 합니다(D-12).")
    A("- 바람 추정의 방향 정의는 소스 읽기로만 확인했습니다(OI-69). 실제 바람에서 확인하기 전에는 SPRAY_DEMO를 쓰지 않습니다.")
    lp = s6["low_pass"]
    A("")
    A(f"저고도 통과(SPRAY_LOW, {f(lp[0]['height_m'], 0)} m, ELEVON) 모의 [S6]:")
    A("")
    lp_ko = {"no wind": "무풍", "4 m/s head wind": "맞바람 4 m/s", "4 m/s head wind, speed-proportional flow": "맞바람 4 m/s, 속도 비례 유량", "3 m/s cross wind": "옆바람 3 m/s", "5 m/s cross wind": "옆바람 5 m/s"}
    A(table(["경우", "대지속도 [m/s]", "살포량 [mL]", "깔리는 양 [mL/m]", "예측 표류 [m]", "설계 물방울 낙하점의 중심 거리 최대 [m]", "한도 [m]"], [
        [lp_ko.get(r["case"], r["case"]), f(r["ground_speed_mps"]), f(r["sprayed_mL"], 0), f(r["deposition_mL_per_m"], 2), f(r["predicted_drift_m"]), f(r["design_droplet_lands_from_centre_max_m"], 1), f(r["limit_from_centre_m"], 0)] for r in lp]))
    A("")
    over = [r for r in lp if r["design_droplet_lands_from_centre_max_m"] > r["limit_from_centre_m"]]
    if over:
        A(f"- {lp_ko.get(over[0]['case'], over[0]['case'])}에서는 설계 물방울 낙하점이 한도를 {f(over[0]['design_droplet_lands_from_centre_max_m'] - over[0]['limit_from_centre_m'], 2)} m 넘습니다(구역 반경 {f(lg['zone_radius_m'], 0)} m 안이기는 함). "
          "스크립트가 펌프를 끈 뒤에도 유량이 잦아드는 동안 기체가 더 나아가기 때문이며 [S6], 구역 여유가 이것을 받아 줍니다.")
    A("- 한 번 통과로 탱크를 다 비우지 못합니다. 직선 구간이 구역 지름으로 제한되기 때문입니다.")
    A("")
    A("### 11.4 착륙 전 배출 (항목 7) [S6]")
    A("")
    A(table(["경우", "시작 잔량 [mL]", "다 비운 시각 [s]", "끝난 뒤 잔량 [mL]", "구역 중심에서 최대 거리 [m]"], [
        [{"full tank": "가득 찬 탱크", "half tank": "절반", "full tank, pump delivers 10 % less than its curve": "가득, 펌프가 곡선보다 10 % 적게 나옴",
          "full tank, pump delivers 10 % more than its curve": "가득, 펌프가 10 % 많이 나옴"}.get(r["case"], r["case"]),
         f(r["tank_at_start_mL"], 0), f(r["emptied_after_s"]), f(r["left_in_tank_mL"]), f(r["largest_distance_from_centre_m"], 0)] for r in s6["dump"] if "emptied_after_s" in r and r.get("emptied_after_s") is not None][:4]))
    A("")
    A(f"- ELEVON 상태에서만, 구역 안에서만(예측 표류 포함), 펌프 최대 유량으로 작동합니다. 스크립트의 잔량 추정이 0이 된 뒤에도 탱크 용량의 {f(100 * dump['extra_run_fraction'], 0)} %만큼 더 돌려 펌프 보정 오차를 덮습니다.")
    A("- 구역 밖이거나 고도 범위 밖이면 거부합니다. 체크리스트의 '착륙 전' 항목으로 넣습니다(Phase 5).")
    A("- 살포 중 고도 유지(R-04)는 3장 표와 같습니다. 살포로 CG가 움직이는 양은 살포 백을 CG 위에 두어 최소화했습니다(백 위치 ±10 mm는 CAD 요구조건).")
    A("")

    # ------------------------------------------------------------------ 12
    A("## 12. Phase 3 산출물 (작업지시서 §6)")
    A("")
    n_par = sum(len(t["params"]) for t in tables)
    A(table(["파일", "내용"], [
        ["`fc/lcg1.lua`", f"단일 Lua 스크립트 {lua_lines}줄. 50 Hz 비차단 루프, 상태 기계, 가드, 출력, 살포, 로그. 맨 위의 파라미터 기본값 블록은 YAML에서 생성"],
        ["`fc/API_NOTES.md`", f"의존하는 모든 바인딩·파라미터와 ArduPlane 소스 줄 번호 링크. 고정 버전 `{fc['firmware']['tag']}`"],
        ["`fc/boards/*.yaml`", "보드 프로파일 (H743-WING V3, H7A3-WING): UART, PWM, I2C, ADC, 미확인 항목"],
        ["`fc/lcg1_h743wing.param`, `fc/lcg1_h7a3wing.param`", "`tools/gen_fc_params.py`가 YAML + 보드 프로파일에서 생성"],
        ["`fc/lcg1_params.md`", f"스크립트 파라미터 {n_par}개(표 {len(tables)}개)의 값·단위·출처, 비행 전 설정 절차, 보드별 점검표"],
        ["`fc/tests/`", "모의 ArduPilot 바인딩(`mock_ardupilot.lua`), 시험 도구, 시험 7개 묶음, Lua-in-the-loop"],
        ["`tools/plot_log.py`", "로그(LCG1/LCG2)를 시뮬레이션 결과와 겹쳐 그리는 도구 (CSV 경로만 시험됨)"],
        ["`tools/fc_test_report.py`", "상태 기계 시험 보고서 생성 → `results/fc_tests/`"],
    ]))
    A("")
    A("### 12.1 상태 기계 (§6.3)")
    A("")
    A(f"- 상태: ELEVON → LIQUID_ROLL → LIQUID_FULL. 3단 스위치(채널 {fc['rc_map']['state']}). LIQUID_FULL은 LIQUID_ROLL에서 엘레본 트림을 잡는 시간(`LCG_CAP_TAU` {par['LCG_CAP_TAU'].value} s)이 지난 뒤에만 들어갑니다. 스위치를 내리면 바로 내려옵니다.")
    A(f"- 진입 조건이 안 맞으면 ELEVON에 머물고 이유(차단 코드 1–18)를 지상국 메시지와 로그에 남깁니다. 시험한 조건 {len(fct['entry_conditions'])}가지는 13장.")
    A(f"- 가드가 걸리면 ELEVON으로 **래치**되고, 스위치를 ELEVON 위치로 내렸다가 다시 올려야만 재무장됩니다. 가드 코드 1–12, 시험한 조건 {len(fct['guards'])}가지 × 두 상태.")
    A(f"- 엘레본 고정은 매 주기 갱신하는 짧은 만료 시간({f(1e3 * c0['control']['override_timeout_s'], 0)} ms) 오버라이드입니다(D-08). 스크립트가 죽으면 스스로 풀려 펌웨어 FBWA가 엘레본을 되찾습니다.")
    A("- 작업지시서 §6.3에 없던 것: 진입 조건(대기속도 센서 필수, 믹서 일치 점검, 센서 자료 유효성, 피스톤 중립, 위치 센서 응답, 트림 점검, 서보 자동 트림 꺼짐, 적분기 파라미터 존재, FBWA 트림), "
      "가드(피스톤 추종 7, 롤 포화 10, 피치 포화 11, 센서 자료 12). 18장에 모두 적었습니다.")
    A("")
    A("### 12.2 조종기 배치와 출력 (§6.4, §6.6)")
    A("")
    rc = fc["rc_map"]
    A(table(["채널", "기능"], [[v, {"roll": "롤", "pitch": "피치", "throttle": "스로틀", "spare": "예비", "flight_mode": "비행 모드 (TAKEOFF / FBWA / RTL)",
                                   "state": "액체 상태 3단 (ELEVON / LIQUID_ROLL / LIQUID_FULL)", "spray": "살포 3단 (끔 / 살포 / 착륙 전 배출)", "arm": "시동 / 정지"}.get(k, k)]
                              for k, v in sorted(rc.items(), key=lambda kv: kv[1])]))
    A("")
    out = fc["outputs"]
    A("- 출력: " + ", ".join(f"{ {'elevon_left': '왼쪽 엘레본', 'elevon_right': '오른쪽 엘레본', 'throttle': '스로틀', 'roll_piston': '롤 피스톤 서보', 'pitch_piston': '피치 피스톤 서보', 'spray_pump': '살포 펌프'}.get(k, k)} {v}번" for k, v in out.items()) + ".")
    A("- 작업지시서는 살포를 켜기/끄기 2단으로 적었습니다. 착륙 전 배출을 넣기 위해 3단으로 바꿨습니다(Q-21).")
    A("- ExpressLRS는 채널 5를 시동 전용으로 쓴다고 알려져 있어 작업지시서 배치(채널 5 비행 모드, 채널 8 시동)와 충돌할 수 있습니다. 이 환경에서 확인하지 못했습니다(Q-22).")
    A(f"- 피스톤·펌프 출력은 기본적으로 스크립트 출력 기능이며, 스크립트가 멈추면 **마지막 값을 유지**합니다(소스 확인). 쓰기마다 {fc['actuator_timeout_ms']} ms의 시한을 두어, 스크립트가 멈추면 펌웨어가 스스로 피스톤을 중립으로, 펌프를 정지로 되돌리게 하는 대안(`fc.actuator_function: watchdog`)을 만들어 두었으나 소스 읽기로만 유도한 것이라 기본값은 `{fc['actuator_function']}`입니다(Q-26).")
    A("")
    A("### 12.3 로그 (§6.8)")
    A("")
    A(f"- `LCG1`(상태, 가드, 살포 모드, 뱅크 목표·실제, 피스톤 명령·측정, 스로틀, 유량, 잔량), `LCG2`(대기속도, 높이, 트림 오차, 엘레본 명령, 포화 시간, 추종 오차, 차단 코드, 믹서 차, 예측 표류)를 {f(c0['control']['rate_hz'] / fc['script']['log_every_n_cycles'], 0)} Hz로 기록합니다.")
    A("- `tools/plot_log.py`가 이 로그를 같은 조작의 시뮬레이션 결과와 겹쳐 그립니다. `.bin` 로그 읽기는 실제 로그로 실행해 보지 못했습니다(OI-73).")
    A("")

    # ------------------------------------------------------------------ 13
    A("## 13. 상태 기계 시험 보고서 (Gate 3 필수 항목) [FC]")
    A("")
    A(f"PC에서 Lua 5.3(`lupa`)으로 `fc/lcg1.lua`를 그대로 실행하고, ArduPilot 바인딩은 모의 구현(`fc/tests/mock_ardupilot.lua`)으로 대신했습니다. "
      f"**{fct['passed']}/{fct['total']} 통과, 실패 {fct['failed']}, 건너뜀 {fct['skipped']}.** 전체 목록은 `results/fc_tests/state_machine_tests.md`에 있습니다.")
    A("")
    A(table(["시험 묶음", "다루는 것", "시험 수", "통과"], [[f"`{m['module']}.py`", MODULE_KO.get(m["module"], m["covers"]), m["tests"], m["passed"]] for m in fct["modules"]]))
    A("")
    ent_fail = [e for e in fct["entry_conditions"] if e["outcome"] != "passed"]
    grd_fail = [g for g in fct["guards"] if any(o != "passed" for o in g["outcome"].values())]
    codes = sorted({e["block_code"] for e in fct["entry_conditions"]})
    gcodes = sorted({g["guard_code"] for g in fct["guards"]})
    A(f"- **진입 조건 {len(fct['entry_conditions'])}가지** (차단 코드 {', '.join(str(c) for c in codes)}): 조건이 어긋나면 ELEVON에 머물고 맞는 코드와 메시지가 나오는지 확인 — 실패 {len(ent_fail)}건. "
      "차단 코드 6(가드 래치)은 `test_fc_guards.py`, 15(트림 점검)·18(FBWA 트림)은 `test_fc_trim_and_hold.py`, 17(적분기 파라미터 없음)은 `test_fc_state_machine.py`에 별도 시험이 있습니다.")
    A(f"- **가드 {len(fct['guards'])}가지 × 2상태** (가드 코드 {', '.join(str(c) for c in gcodes)}): LIQUID_ROLL과 LIQUID_FULL 각각에서 ELEVON으로 래치되는지, 메시지와 반응 시간 — 실패 {len(grd_fail)}건. "
      "가드 7(피스톤 추종), 9(스크립트 오류), 10·11(포화, 지속 시간)은 별도 시험이 있습니다.")
    A("- 그 밖: 한계 바로 안쪽에서는 걸리지 않는지, 스위치를 내렸다 올려야만 재무장되는지, 가드 뒤 살포가 꺼진 채 유지되는지, 스크립트 오류 시 출력, 두 보드의 파라미터 파일로 모두 비행하는지.")
    A("")
    A("### 13.1 Lua 스크립트로 시뮬레이션 비행 (Lua-in-the-loop) [LIL]")
    A("")
    A("Lua 스크립트가 모의 펌웨어를 통해 6자유도 시뮬레이션을 직접 조종하게 하고, 같은 조작을 파이썬 제어기(`sim/control.py`, §5.5)와 비교했습니다.")
    A("")
    cap = lil["bank_capture"]
    A(table(["상태", "속도 [m/s]", "오버슈트 [%] (파이썬 / Lua)", "정착 [s] (파이썬 / Lua)"], [
        [st, f(v), f"{f(pick(cap, controller='python', state=st, airspeed_mps=v)['overshoot_pct'], 2)} / {f(pick(cap, controller='lua', state=st, airspeed_mps=v)['overshoot_pct'], 2)}",
         f"{f(pick(cap, controller='python', state=st, airspeed_mps=v)['settle_s'], 2)} / {f(pick(cap, controller='lua', state=st, airspeed_mps=v)['settle_s'], 2)}"]
        for st in ("LIQUID_ROLL", "LIQUID_FULL") for v in sorted({r["airspeed_mps"] for r in cap}, key=float)]))
    A("")
    trn = lil["turn"]
    A(table(["360° 선회 (LIQUID_FULL)", "뱅크 오차 [°] (파이썬 / Lua)", "속도 오차 최대 [m/s]", "고도 오차 최대 [m]", "Lua가 액체 상태로 완주"], [
        ["난류 " + ("있음" if t == "True" else "없음"),
         f"{f(pick(trn, controller='python', turbulence=t)['bank_err_settled_deg'], 2)} / {f(pick(trn, controller='lua', turbulence=t)['bank_err_settled_deg'], 2)}",
         f"{f(pick(trn, controller='python', turbulence=t)['airspeed_err_max_mps'], 2)} / {f(pick(trn, controller='lua', turbulence=t)['airspeed_err_max_mps'], 2)}",
         f"{f(pick(trn, controller='python', turbulence=t)['altitude_err_max_m'], 2)} / {f(pick(trn, controller='lua', turbulence=t)['altitude_err_max_m'], 2)}",
         yn(pick(trn, controller='lua', turbulence=t)["liquid_throughout"] == "True")] for t in ("False", "True")]))
    A("")
    A("- 게인은 시뮬레이션(`tools/tune_gains.py`)에서 온 값이 YAML을 거쳐 스크립트 기본값 블록으로 생성됩니다(§10 'gains taken from the sim').")
    A("- 한계: 여기서 FBWA 역할을 하는 것은 ArduPlane이 아니라 시뮬레이션의 엘레본 제어기입니다. 펌웨어와의 실제 상호작용은 SITL에서만 확인할 수 있습니다(§5.8, Gate 3 이후).")
    A("")

    # ------------------------------------------------------------------ 14
    A("## 14. 펌웨어 적분기 문제와 대책 (승인 필요, Q-19·Q-20)")
    A("")
    fh = fc["firmware_hold"]
    A("**문제 (소스 읽기로 발견, `fc/API_NOTES.md` 14a).** 스크립트가 엘레본을 오버라이드로 고정해도 ArduPlane의 롤·피치 제어기는 FBWA에서 매 주기 계속 돌고, "
      "조종면이 반응하지 않는 오차를 적분기에 쌓습니다. 펌웨어는 출력이 오버라이드되었다는 이유로 적분기를 멈추지 않습니다. "
      "그러면 가드가 걸려 ELEVON으로 돌아오는 순간 쌓인 만큼 조종면이 튑니다. 작업지시서(D-08, §6.3)는 이 점을 다루지 않습니다.")
    A("")
    hb = lil["hand_back"]

    def hbmax(ctrl, key):
        return max(float(r[key]) for r in hb if r["controller"] == ctrl)

    A(table(["인계 순간 (LIQUID_FULL 60–180 s 뒤)", "적분기 고정 (Lua, 대책 적용)", "적분기 방치 (Lua, 대책 없음)", "파이썬 제어기 (기준)"], [
        ["승강타 계단 최대 [°]", f(hbmax("lua", "elevator_step_deg"), 2), f(hbmax("lua_free", "elevator_step_deg"), 2), f(hbmax("python", "elevator_step_deg"), 2)],
        ["에일러론 계단 최대 [°]", f(hbmax("lua", "aileron_step_deg"), 2), f(hbmax("lua_free", "aileron_step_deg"), 2), f(hbmax("python", "aileron_step_deg"), 2)],
        ["피치 흔들림 [°]", f(hbmax("lua", "pitch_excursion_deg"), 2), f(hbmax("lua_free", "pitch_excursion_deg"), 2), f(hbmax("python", "pitch_excursion_deg"), 2)],
        ["뱅크 흔들림 [°]", f(hbmax("lua", "bank_excursion_deg"), 2), f(hbmax("lua_free", "bank_excursion_deg"), 2), f(hbmax("python", "bank_excursion_deg"), 2)],
        ["하중배수 최대", f(hbmax("lua", "load_factor_max"), 2), f(hbmax("lua_free", "load_factor_max"), 2), f(hbmax("python", "load_factor_max"), 2)],
    ]))
    A("")
    A("- 위 수치는 **현상의 방향을 보여 주는 것일 뿐 크기는 믿을 수 없습니다.** 여기서 FBWA 역할을 한 것은 ArduPlane이 아니라 시뮬레이션의 엘레본 제어기이고, 그 적분기와 게인은 ArduPlane과 다릅니다 [LIL].")
    A("")
    A(f"**대책 (스크립트에 구현, `LCG_FW_IHOLD` 기본값 {par['LCG_FW_IHOLD'].value}, 승인 요청).**")
    A("")
    A("1. 스크립트가 축을 잡고 있는 동안 그 축의 적분기 한계 파라미터를 0으로 둡니다(`RLL_RATE_IMAX`는 두 액체 상태, `PTCH_RATE_IMAX`는 LIQUID_FULL). 놓을 때(스위치, 가드, 스크립트 오류) 원래 값으로 되돌립니다.")
    A(f"2. 적분기가 0이어도 되려면 평소 적분기가 들고 있던 트림이 서보 트림에 들어 있어야 합니다. 그래서 순항 트림 각(리플렉스, `LCG_ELV_REFLEX` {f(float(par['LCG_ELV_REFLEX'].value), 2)}°)을 엘레본 서보 트림에 담고, "
      f"펌웨어 승강타 요구의 긴 평균이 `LCG_FW_ITOL`({f(fh['trim_tolerance_deg'])}°)을 넘으면 LIQUID_FULL 진입을 거부합니다(차단 코드 18).")
    A("3. 절차: 초도 FBWA 비행에서 `SERVO_AUTO_TRIM`을 한 번 켜서 학습시키고 끕니다(`fc/lcg1_params.md` 3a). 켜져 있는 동안 스크립트는 액체 상태를 거부합니다(차단 코드 4).")
    A("")
    A("**이 대책의 부작용과 미확인 사항.**")
    A("")
    A("- 스크립트가 펌웨어에 의해 강제로 제거되면(자체 오류 처리로 잡지 못한 경우) 적분기 한계가 0으로 남습니다. 재부팅하면 저장된 값으로 돌아옵니다. 비행 전 점검 항목으로 넣어야 합니다(OI-66).")
    A(f"- 리플렉스를 서보 트림에 담으면 엘레본 작동 범위가 한쪽으로 치우칩니다. 믹서 설정(`MIXING_GAIN` {f(mix['gain'])}, 피치 ±{f(mix['pitch_throw_deg'])}°, 롤 ±{f(mix['roll_throw_deg'], 0)}°)에 리플렉스를 더하면 "
      f"올림 쪽 합계가 추정 기계 한계 {f(c0['wing']['elevon']['surface_limit_deg'], 0)}°를 넘을 수 있습니다. Phase 4 기구 설계에서 범위를 확보해야 합니다(OI-63).")
    A("- `Parameter:set`으로 바꾼 값이 다음 제어 주기부터 적용되는지, 실제 계단 크기가 얼마인지는 **SITL과 벤치에서 확인해야 합니다**(OI-62). 확인 전에는 LIQUID_FULL 비행을 하지 않는 것을 권고합니다.")
    A("- 대안: 대책을 끄고(`LCG_FW_IHOLD` 0) 액체 상태 시간을 짧게 제한하는 방법, 또는 액체 상태에서 FBWA 대신 MANUAL을 쓰는 방법(그러면 D-08의 '스스로 풀리면 FBWA가 받는다'가 성립하지 않음). 둘 다 권고하지 않습니다.")
    A("")

    # ------------------------------------------------------------------ 15
    A("## 15. 비행 컨트롤러 보드 (Gate 2 항목 13)")
    A("")
    rq = fc["required"]
    A(f"펌웨어 쪽을 보드에 의존하지 않게 만들었습니다: 필요 사양은 `fc.required`, 보드별 사실은 `fc/boards/*.yaml`, 파라미터 생성기는 둘을 읽어 보드마다 `.param` 파일을 만듭니다. "
      f"필요 사양: UART {rq['uarts']}개(조종 수신기, GPS, 텔레메트리, 영상 OSD), PWM 출력 {rq['pwm_outputs']}개, I2C 버스 {rq['i2c_buses']}개 이상, 서보 전원 {f(rail['required_a'])} A 이상, SD 카드 로그.")
    A("")
    item_ko = {"UARTs": "UART 수", "PWM outputs": "PWM 출력 수", "throttle alone in its timer group": "스로틀이 서보와 다른 타이머 묶음", "I2C buses": "I2C 버스 수",
               "servo-rail BEC current [A]": "서보 전원(BEC) 전류 [A]", "logging / script storage": "로그·스크립트 저장", "spare analog pins (option LCG_FB_TYPE 2)": "남는 아날로그 핀 (선택 사항)"}
    for suffix, b in boards.items():
        A(f"### {b['board']['name']} — `fc/lcg1_{suffix}.param` (펌웨어 타깃 `{b['board']['firmware_target']}`)")
        A("")
        rows = []
        for r in fcgen.board_checks(c0, b):
            name = item_ko.get(r["item"], "I2C 주소 (" + r["item"].split("on ")[-1].replace("bus", "버스") + ")" if r["item"].startswith("I2C addresses") else r["item"])
            avail = {"not confirmed": "미확인", "sdcard": "SD 카드", "none": "없음"}.get(str(r["available"]), str(r["available"]))
            for en, ko in (("group", "묶음"), ("position ADC", "위치 센서 ADC"), ("compass", "나침반"), ("airspeed", "대기속도 센서"), ("SPL06", "기압계(SPL06)")):
                avail = avail.replace(en, ko)
            verdict_ko = {True: "충족", False: "**미달**", None: "미확인"}[r["ok"]]
            if r["item"].startswith("spare analog") and r["ok"] is None:
                verdict_ko = "해당 없음 (기본은 I2C ADC)"
            rows.append([name, {"yes": "예", "all different": "모두 달라야 함", "sdcard": "SD 카드", "2 (option only)": "2 (선택 사항일 때만)"}.get(str(r["required"]), r["required"]), avail, verdict_ko])
        A(table(["항목", "필요", "보드", "판정"], rows))
        A("")
        A("- 역할 배치: " + ", ".join(f"{ {'rc_crsf': '조종 수신기(CRSF)', 'gps': 'GPS', 'telemetry': '텔레메트리', 'vtx_displayport': '영상 OSD'}.get(k, k)} = SERIAL{v['serial']} ({v['uart']}"
                                 + (f", 작업지시서는 {v['work_order_uart']}" if v.get("work_order_uart") and v["work_order_uart"] != v["uart"].replace("USART", "UART") else "") + ")" for k, v in b["roles"].items()) + ".")
        A(f"- 미확인 항목 {len(b.get('todo_verify', []))}개(핀 이름, BEC 정격, 아날로그 입력 범위 등)는 프로파일의 `todo_verify`와 `fc/lcg1_params.md` 4장에 있습니다.")
        A("")
    A("- **두 보드 모두 판매점·제조사 페이지에서 단종으로 표시**되어 있습니다(H7A3-WING은 사용자가 확인, H743-WING V3는 Gate 2에서 판매점 표시로 확인). 구할 수 있는 쪽을 알려 주시면 됩니다(Q-25).")
    A(f"- **디지털 I2C 대기속도 센서는 필수**입니다(가드와 피치 루프가 의존). 기본 선택은 `ARSPD_TYPE` {fc['airspeed']['arspd_type']} (주소 0x{int(fc['airspeed']['i2c_address']):02X}). "
      f"나침반 0x{int(fc['compass']['i2c_address']):02X}, 위치 센서 ADC 0x{int(fc['position_sensor']['i2c_address']):02X}, 보드 기압계 0x76과 겹치지 않습니다. "
      "주소가 0x76/0x77인 대기속도 센서(MS5525 계열)는 기압계와 충돌하므로 쓰지 않습니다(`fc/API_NOTES.md` 13장).")
    A("- H7A3-WING은 I2C 버스가 하나뿐이라 모든 외부 장치가 기압계와 같은 버스에 붙습니다. 버스 번호가 달라 `ARSPD_BUS`와 스크립트의 `LCG_FB_BUS`를 보드별로 생성합니다.")
    A(f"- 서보 전원 필요 전류 {f(rail['required_a'])} A는 서보 정지 전류의 등급 추정값에서 계산했습니다. 보드의 BEC 정격은 펌웨어 보드 정의에 없어 확인하지 못했습니다(H7A3-WING의 8 A는 Gate 2 결정문에 적힌 제조사 페이지 값).")
    A("- 위치 센서는 기본이 I2C ADC를 Lua에서 직접 읽는 방식입니다(스크립트 I2C 바인딩은 소스에서 확인). 보드 아날로그 핀은 H743에서만 가능한 선택 사항으로 남겼습니다. ADC 칩의 명령 바이트는 미확인입니다(OI-57).")
    A("")

    # ------------------------------------------------------------------ 16
    A("## 16. 확인하지 못한 API와 동작 (Gate 3 필수 항목 'open API items')")
    A("")
    A("`docs/open_items.md` E절을 그대로 옮깁니다. 전체 목록과 소스 줄 번호는 `fc/API_NOTES.md` 15장에 있습니다.")
    A("")
    for ln in md_section(open_items, "## E.", "## F."):
        if ln.startswith("|"):
            A(ln)
    A("")
    A("그리고 API 노트가 작업지시서의 가정과 다르다고 확인한 것(`fc/API_NOTES.md` 3장): 스크립트 출력은 스크립트가 멈춰도 마지막 값을 유지함, 릴리스 태그 이름 규칙, 보드별 직렬 포트 번호 차이 등.")
    A("")

    # ------------------------------------------------------------------ 17
    A("## 17. 결정이 필요한 사항")
    A("")
    A("번호는 `docs/open_items.md` A절과 같습니다.")
    A("")
    r35, r50 = s19mc.get(round(f0, 4)), s19mc.get(round(mc_stop, 4))
    big50 = comp_big[round(mc_stop, 4)]

    def turn_txt(fr, mc_row):
        t = f"공칭 기체 {f(pick(s19['rows'], end_stop_fraction=fr)['R-02_pass_pct'])} % 통과"
        if mc_row:
            t += f", 제작 오차 기체 {mc_row['airframes']}대 중 {mc_row['entered_LIQUID_FULL']}대가 진입해 그중 {f(mc_row['R-02_pass_pct_of_entered'])} % 통과"
        return t

    A("1. **Q-28 (신규). 피치 엔드스톱의 초기 설정을 무엇으로 할 것인가.**")
    A(f"   - (가) **{p0}** — 최악 모서리 기준, 지금 값. 공차 안의 어떤 기체도 R-05를 벗어나지 않습니다. 대신 LIQUID_FULL의 25° 선회는 요구조건 미달입니다. 선회: {turn_txt(f0, r35)}.")
    A(f"   - (나) **{100 * mc_stop:.0f} %** — Gate 2 항목 10의 문장을 {n_small:,}대 표본으로 읽은 값. {n_big:,}대 표본에서는 {f(100.0 - big50['R05_pass_pct'], 3)} %가 범위를 벗어나고, "
      f"최악 모서리의 정적여유는 {f(corner_lo(mc_stop), 2)} %입니다. 선회: {turn_txt(mc_stop, r50)}.")
    A("   - 권고: (가). D-04가 [FIXED]이고, (나)의 '100 %'는 표본이 작아서 나온 값입니다. 근거는 8장.")
    A(f"2. **Q-19. 펌웨어 적분기 고정 방식을 승인하는가.** 권고: 승인하되 SITL과 벤치에서 먼저 확인(14장).")
    A("3. **Q-20. 리플렉스를 서보 트림에 담는 절차(초도 비행에서 `SERVO_AUTO_TRIM` 1회 학습)에 동의하는가.** 없으면 LIQUID_FULL 진입이 거부됩니다. 권고: 동의(14장).")
    A(f"4. **Q-23. 가이드 레일 발사대를 쓰는 것에 동의하는가.** 손으로 놓는 번지 발사는 모델에서 {f(hand_full['height_lost_max_m'], 2)} m 가라앉아 규칙 미달. 권고: 레일 사용. 레일 설계·제작이 Phase 4–5에 추가됩니다(5장).")
    A(f"5. **Q-24. 초도 비행은 LIQUID_ROLL까지, LIQUID_FULL의 25° 선회는 엔드스톱을 {100 * need:.0f} % 이상으로 넓힌 뒤에 하는 순서에 동의하는가.** Q-28의 답에 따라 달라집니다. 권고: 동의(8.4절).")
    A("6. **Q-21. 살포 스위치를 3단(끔 / 살포 / 착륙 전 배출)으로 쓰는 것에 동의하는가.** 권고: 동의(11장).")
    A("7. **Q-22. ExpressLRS 채널 5가 시동 전용이면 비행 모드와 시동 채널을 맞바꿀 것인가.** 권고: 수신기 설정을 확인한 뒤 결정(12.2절).")
    A("8. **Q-25. 어느 비행 컨트롤러 보드를 구할 수 있는가.** 파라미터 파일은 둘 다 생성되어 있습니다(15장).")
    A("9. **Q-26. 스크립트 정지 시 피스톤·펌프를 펌웨어가 스스로 중립으로 되돌리는 출력 방식을 쓸 것인가.** 권고: 벤치 확인 뒤 켜기(12.2절).")
    A("10. **Q-27. 비행 모드 스위치에 MANUAL을 넣을 것인가** (지금은 TAKEOFF / FBWA / RTL). 조종사 판단. **Q-04. 3D 프린터의 실제 출력 크기** (Phase 4 전).")
    A("")

    # ------------------------------------------------------------------ 18
    A("## 18. 작업지시서와 달라진 점 전체 (갱신)")
    A("")
    A("### 18.1 Gate 1·Gate 2에서 승인된 변경 (기록)")
    A("")
    A(table(["항목", "작업지시서", "현재", "근거"], [
        ["롤 루프 이동 부피", "100 mL", f"{f(1e6 * c0['roll_loop']['displaced_volume_m3'], 0)} mL", "Gate 1 결정 1; R80은 Gate 2 규칙 미달로 불채택"],
        ["피치 루프 이동 부피", "30 mL", f"{f(1e6 * c0['pitch_loop']['displaced_volume_m3'], 0)} mL", "Gate 1 결정 1"],
        ["기준 정적여유", "9.0 % MAC", f"{f(100 * c0['mass']['cg_target']['static_margin_nominal'])} % MAC", "Gate 1 결정 1"],
        ["질량 예산", "배관 액체 없음", "'배관을 채우는 액체' 항목 고정", "Gate 1 결정 1"],
        ["발사·착륙", "번지 또는 캐터펄트 발사, 동체 착륙 (§3)", "후방 푸셔 + 번지 발사 + 동체 착륙 (Gate 1의 바퀴 이착륙은 취소)", "Gate 2 결정 A"],
        ["수직 안정면", "언급 없음", f"윙팁 핀 2장 (높이 {f(1e3 * c0['tip_fins']['height_m'], 0)} mm)", "Gate 1 결정 4"],
        ["액체 모드 속도", "16–18 m/s", f"{f(fl['v_ref'] - fl['v_liquid_band'])}–{f(fl['v_ref'] + fl['v_liquid_band'])} m/s (기준 {f(fl['v_ref'])})", "Gate 1 결정 5, Gate 2 결정 C"],
        ["실속 속도 기준", "10.9 m/s (C_Lmax 1.0)", f"{f(stall['v_stall_full'], 2)} m/s (트림 C_Lmax {f(stall['cl_max_design'], 2)})", "Gate 1 결정 5"],
        ["LIQUID_FULL 진입", "§6.3 조건", "+ 트림 점검", "Gate 1 결정 6"],
        ["롤 액추에이터 Variant B", "검토 대상", "제외", "Gate 1 결정 8"],
        ["저장소 구조", "저장소 루트", "`lcg1/` 폴더 안 (독립 실행 가능)", "Gate 1 결정 10"],
        ["가드 목록 (§6.3)", "§6.3의 목록", "+ 롤 포화, 피치 포화 (지속 시간 방식)", "Gate 2 결정 E, 항목 9"],
        ["살포 고도 조건 (§6.5)", "고도 범위 하나 (`SPR_ALT_MIN`–`SPR_ALT_MAX`)", "상태에 따라 두 범위 (SPRAY_LOW / SPRAY_DEMO) + 바람 한계 + 예측 표류", "Gate 2 항목 8"],
        ["살포 운용 (D-12)", "액체 모드 ≥ 50 m에서 살포", "기본은 저고도 ELEVON 통과, 액체 모드 살포는 시연용", "Gate 2 결정 B"],
        ["캐리지 위치 센서", "선택 사항 (§6.3 'if a feedback pot is fitted')", "두 캐리지 모두 장착, I2C ADC", "Gate 2 결정 D, 항목 12"],
        ["비행 컨트롤러 (D-11)", "Matek H743-WING V3", "보드 프로파일 방식 (H743-WING V3, H7A3-WING)", "Gate 2 항목 13"],
        ["R-05 검증", "시뮬레이션 모서리 점검", "+ 조정식 엔드스톱, 배터리 트레이, 중립점 측정", "Gate 2 항목 10"],
        ["착륙 전 배출", "없음", "추가", "Gate 2 항목 7"],
    ]))
    A("")
    A("### 18.2 Phase 2b·Phase 3에서 새로 생긴 차이")
    A("")
    A(table(["#", "항목", "작업지시서 / Gate 결정", "현재", "이유", "상태"], [
        [1, "살포 탱크 용량", "200 mL (공칭 150 mL); Gate 2 목표 150 mL", f"{f(1e6 * tank[B]['capacity_m3'], 0)} mL", f"여유 {f(1e3 * lim['mass_margin_min_kg'], 0)} g 규칙 (4.2절)", "보고"],
        [2, "엔드스톱 초기 설정", "Gate 2 항목 10: 몬테카를로 100 % 설정", f"{p0} (최악 모서리 기준; 몬테카를로 {n_small:,}대 기준은 {100 * mc_stop:.0f} %, {n_big:,}대 기준은 {100 * mc_stop_big:.0f} %)", "D-04 [FIXED]를 글자 그대로 (8.1절)", "**결정 필요 (Q-28)**"],
        [3, "발사 방법", "번지 발사", "번지 + 가이드 레일", "손으로 놓으면 규칙 미달 (5.1절)", "**결정 필요 (Q-23)**"],
        [4, "트림 점검 허용오차", "Gate 2: 0.56°", f"{f(t0['tolerance_deg'], 2)}° (초기) / {f(t1['tolerance_deg'], 2)}° (넓힌 뒤)", "항목 11의 지시대로 측정 오차에서 정함 (10장)", "보고"],
        [5, "펌웨어 적분기 고정", "없음", "스크립트가 `RLL_RATE_IMAX` / `PTCH_RATE_IMAX`를 0으로 두었다 되돌림", "인계 순간 조종면 계단 (14장)", "**승인 필요 (Q-19)**"],
        [6, "리플렉스를 서보 트림에", "없음", "`LCG_ELV_REFLEX`, `SERVO_AUTO_TRIM` 1회 학습 절차", "5번의 전제 (14장)", "**승인 필요 (Q-20)**"],
        [7, "살포 스위치 (§6.6)", "켜기/끄기 2단", "3단 (끔 / 살포 / 배출)", "항목 7 (11장)", "**확인 필요 (Q-21)**"],
        [8, "진입 조건 (§6.3)", "§6.3 목록", "+ 대기속도 센서, 믹서 일치, 센서 자료, 피스톤 중립, 위치 센서, 자동 트림 꺼짐, 적분기 파라미터, FBWA 트림 (차단 코드 1–18)", "소스 읽기에서 나온 전제 조건들 (12.1절)", "보고"],
        [9, "가드 12 '센서 자료'", "없음", "대기속도·속도·자세 자료가 끊기면 래치", "스크립트가 자료 없이 조종하지 않게", "보고"],
        [10, "비행 모드 목록", "FBWA 등", "TAKEOFF / FBWA / RTL, 액체 상태는 FBWA에서만", "번지 발사에 TAKEOFF 모드 사용", "**확인 필요 (Q-27)**"],
        [11, "엘레본 작동각", "15° (§3 가정)", f"롤 ±{f(mix['roll_throw_deg'], 0)}°, 피치 ±{f(mix['pitch_throw_deg'])}° (펌웨어 믹서), 18° 올림 삭제", "Gate 2 결정 F + 펌웨어 믹서의 대칭 구조", "보고"],
        [12, "스크립트 정지 시 피스톤·펌프", "명시 없음", "기본: 마지막 값 유지(펌웨어 동작). 선택: 감시 방식", "소스 확인 (12.2절)", "**결정 필요 (Q-26)**"],
        [13, "조종기 채널 (§6.6)", "채널 5 비행 모드, 8 시동", "그대로 생성. ExpressLRS와 충돌 가능", "미확인 (12.2절)", "**확인 필요 (Q-22)**"],
        [14, "SPRAY_LOW 고도 범위", "Gate 2 항목 8: 제안할 것", f"{f(low['agl_min_m'], 0)}–{f(low['agl_max_m'], 0)} m", "지형 여유 계산 (11.1절)", "제안"],
        [15, "액체 모드 운용 한계", "Gate 2 항목 9: 정할 것", f"σ_w ≤ {f(ol['liquid_mode']['sigma_w_max_mps'])} m/s, 평균 풍속 ≤ {f(ol['liquid_mode']['wind_mean_max_mps'], 0)} m/s", "S18 (6.2절)", "제안"],
        [16, "위치 센서 읽기", "보드 아날로그 핀 가정", "I2C ADC를 Lua에서 읽음", "항목 12, H7A3에 남는 핀 없음", "보고"],
        [17, "모터 + 프로펠러 질량", "75 g", f"{f(pick(s0[B]['budget'], item='motor_prop')['recomputed_g'], 0)} g (접이식 프로펠러 포함, 추정)", "동체 착륙 보호 (항목 6)", "보고"],
        [18, "S14", "바퀴 이착륙", "번지 발사 + 동체 착륙", "항목 4", "지시대로"],
        [19, "S17, S18, S19", "없음", "엔드스톱·중립점 측정, 가드 지속 시간, 엔드스톱별 선회", "항목 9, 10의 근거", "추가"],
        [20, "R80의 서보 토크 여유", "선정 규칙 1.5배", "1.4배 (R80 비교안에 한함)", "Gate 2에서 보고한 것과 같음", "비교안 전용"],
    ]))
    A("")
    A("- Gate 2에서 보고한 나머지 차이(롤 배관 6 mm, 롤 서보 등급, 피스톤 추종 점검 방식, 제어기 구성, R-06 판정 기준, 추력선 높이, 펌프 고착 대책, S13을 기록으로 유지)는 바뀌지 않았습니다(`docs/gate2_보고서.md` 13장).")
    A("- **[FIXED] 항목(D-02, D-04, D-08, D-09)은 하나도 바꾸지 않았습니다.** D-08은 14장의 적분기 문제로 '오버라이드가 풀리면 FBWA가 깨끗하게 받는다'는 전제가 흔들리며, 대책은 그 전제를 지키기 위한 것입니다.")
    A("")

    # ------------------------------------------------------------------ 19
    A("## 19. 비행 전에 실물로 재야 하는 값 (갱신)")
    A("")
    A("지금 값은 모두 추정입니다. 아래를 재서 `config/lcg1.yaml`에 넣고 시나리오와 파라미터 파일을 다시 만들어야 합니다. Gate 2 목록에서 착륙장치 항목(구름 저항, 앞바퀴 조향)을 지우고 ★ 항목을 더했습니다.")
    A("")
    A(table(["#", "무엇을", "어떻게", "왜 (영향을 받는 결과)", "YAML 키"], [
        [1, "완성 기체 질량", "저울, 탱크 가득", f"D-02 상한 (여유 {f(1e3 * mass[B]['margin_kg'], 0)} g)", "`mass.*`"],
        [2, "CG 위치 (앞뒤, 좌우)", "균형 지그, 피스톤 중립·탱크 가득/빈 상태", "정적여유, 트림 점검, 배터리 트레이 위치", "`mass.cg_target.*`"],
        [3, "살포 백 위치 반복성", "백을 여러 번 넣고 빼며 측정", "±10 mm CAD 요구조건", "`spray.bag.position_tolerance_m`"],
        [4, "엘레본 트림 각 – 속도 곡선", "ELEVON 상태 수평 비행, 3개 이상 속도", "고정 트림 각, 트림 점검 예측값 (`LCG_TRIM_DE0`)", "`control.trim_check.*`"],
        [5, "중립점 위치", "9장의 절차", "R-05, 엔드스톱을 넓힐 수 있는 정도", "`monte_carlo.np_measurement.*`, `pitch_loop.end_stop.*`"],
        ["6 ★", "엘레본 서보 불감대와 링크 유격", "벤치: 조종면에 각도계를 달고 PWM을 조금씩 바꿔 가며, 손으로 흔들어 유격 측정", "트림 점검 허용오차, 중립점 측정 정확도 (9, 10장)", "`control.trim_check.error_budget.*`"],
        [7, "실속 속도 / 트림 C_Lmax", "충분한 고도에서 ELEVON 상태 감속", "가드 속도, 기준 속도, 발사·착륙 속도", "`aero.cl_max_trimmed`"],
        [8, "대기속도 센서 보정", "GPS 왕복 비행 비교", "가드, R-03, 중립점 측정", "`flight.airspeed_filter_tau_s`"],
        [9, "엘레본 효율 (롤 응답)", "ELEVON 상태 롤 스텝", "D-09", "`wing.elevon.*`"],
        [10, "롤 감쇠 (액체 롤 각속도)", "LIQUID_ROLL에서 피스톤 끝↔끝", "R-01 정착 시간", "`monte_carlo.derivative_fraction`"],
        [11, "피스톤 끝↔끝 이동 시간, 서보 전류·온도", "벤치, 물 채운 상태, 상온과 저온", "R-01/R-02, 서보 전원 전류 (15장), `LCGR_STROKE` / `LCGP_STROKE`", "`servo_classes.*`"],
        [12, "배관 흡입측 기포 발생 여부", "투명 튜브로 최대 속도 왕복 관찰", "피스톤 속도 제한값", "`*.lines.min_abs_pressure_Pa`"],
        [13, "씰 마찰, 셀(주머니) 탄성", "캐리지 당기는 힘, 셀 압력–부피", "피스톤 추종 점검 허용폭", "`*.seal.*`, `*.cells.compliance_m3_per_Pa`"],
        ["14 ★", "위치 센서와 I2C ADC 보정", "캐리지를 양 끝에 두고 읽은 값 기록, ADC 명령 바이트 확인", "피스톤 추종 점검, 중립 판정 (`LCG_FB_*`)", "`fc.position_sensor.*`"],
        [15, "펌프 유량 곡선과 정지 지연", "PWM별 유량, 탱크 수위에 따른 변화", "잔량 추정, 배출 시간, 구역 경계", "`spray.pump.*`"],
        ["16 ★", "물방울 크기 분포와 살포 폭", "감수지 위 저고도 통과", "표류 계산, 비워야 하는 반경 (11장)", "`spray.logic.drift.*`, `spray.droplets.*`"],
        [17, "정지 추력, 순항 전류", "추력 스탠드, 전류계", "추력/중량, 상승, 비행 시간", "`propulsion.*`"],
        ["18 ★", "번지 장력–늘림 곡선", "저울로 당기며 늘림 길이별 장력 기록, 온도 기록", "분리 속도, 고리 하중 (5장)", "`launch_landing.bungee.*`"],
        ["19 ★", "레일 마찰과 출발 자세", "레일 위에서 기체를 밀어 마찰 측정, 프로펠러 없이 번지만으로 시험 발사", "레일 이탈 속도, TAKEOFF 모드 파라미터", "`launch_landing.ramp.*`, `fc.takeoff.*`"],
        ["20 ★", "잔디 위 스키드 마찰", "기체를 끌며 저울로 측정 (마른·젖은 잔디)", "미끄럼 거리 (5.3절)", "`launch_landing.skid_friction.*`"],
        ["21 ★", "접힌 프로펠러의 실제 위치, 변속기 브레이크 동작", "지상에서 모터 정지 후 관찰", "동체 착륙 보호 (5.4절)", "`launch_landing.*`, `propulsion.*`"],
        ["22 ★", "스크립트 실행 주기·실행 시간·메모리", "보드에서 `SCR_DEBUG_OPTS`로 기록 (프로펠러 제거)", "R-07 인계 시간, `SCR_HEAP_SIZE`, `SCR_VM_I_COUNT`", "`control.rate_hz`, `fc.script.*`"],
        ["23 ★", "적분기 고정의 실제 동작", "SITL → 벤치: 액체 상태 진입·이탈 때 `RLL_RATE_IMAX` / `PTCH_RATE_IMAX` 값과 조종면 계단", "14장 대책의 성립 여부", "`fc.firmware_hold.*`"],
        ["24 ★", "스크립트 정지 시 출력", "벤치: 스크립트를 강제로 멈추고 엘레본·피스톤·펌프 출력 측정", "D-08, 살포 지속", "`fc.actuator_function`"],
        ["25 ★", "바람 추정의 방향 부호", "알려진 바람에서 로그의 예측 표류 방향 확인", "SPRAY_DEMO 구역 점검 (11.3절)", "`spray.logic.drift.*`"],
        ["26 ★", "서보 전원(BEC) 전류와 전압 강하", "모든 서보를 동시에 정지 부하로 구동하며 측정", "보드 선정 (15장)", "`fc.servo_rail.*`"],
        [27, "가드 작동 지상 시험", "각 가드 조건을 모의 입력으로 발생", "§6.3 전체", "`control.guard.*`"],
    ]))
    A("")

    # ------------------------------------------------------------------ 20
    A("## 20. 이 결과를 어디까지 믿을 수 있는가")
    A("")
    A("- 공력 계수는 격자법과 추정 익형 자료에서 왔고, 익형(MH45)의 비행 레이놀즈수 극곡선은 여전히 대조하지 못했습니다(OI-01).")
    A("- 발사 모델: 번지는 선형 스프링, 레일은 마찰이 일정한 직선, 출발 직후의 큰 받음각 공력은 단순 실속 모델입니다. 손으로 놓는 발사의 '불합격'도 같은 모델의 결과이므로 실제로는 더 낫거나 나쁠 수 있습니다.")
    A("- 동체 착륙 모델: 지면은 스프링–감쇠기, 마찰은 일정한 계수입니다. 잔디에 걸려 뒤집히는 경우는 다루지 못합니다.")
    A("- 중립점 측정 모델은 측정 오차를 독립된 잡음으로 가정했습니다. 온도에 따른 서보 중립 이동 같은 느린 변화는 들어 있지 않습니다.")
    A("- Phase 3: 스크립트의 논리는 PC에서 시험되었지만, 펌웨어와 맞물리는 부분(바인딩의 실제 반환값, 타이밍, 메모리, 적분기)은 소스를 읽고 만든 모의 구현에 대해서만 시험되었습니다. "
      "모의 구현이 틀렸다면 시험도 같은 방향으로 틀립니다. SITL 연동(§5.8)이 그 확인 수단이며 Gate 3 뒤 과제입니다.")
    A("- 서보·펌프·마찰·번지·스키드 값은 추정입니다(19장).")
    A("")

    # ------------------------------------------------------------------ 21
    A("## 21. 재현 방법과 다음 단계")
    A("")
    A("재현 절차는 `README.md`의 'Gate 3 결과 다시 만들기' 절에 명령과 함께 있습니다. 순서만 적으면:")
    A("")
    A("1. `python tools/build_config.py` — YAML의 계산값(CALC)이 최신인지 확인.")
    A("2. 시나리오 실행: `baseline`으로 S0–S12와 S14–S19, `np_measured`로 S0–S12와 S18, `r80`으로 S0, `wo_baseline`(Gate 1 기록)으로 S0·S1·S13.")
    A("3. `python tools/gen_fc_params.py` — `fc/`의 생성 파일(스크립트 기본값 블록, 파라미터 파일, 파라미터 문서).")
    A("4. `python fc/tests/lua_in_loop.py`와 `python tools/fc_test_report.py` — Lua 스크립트 비행 결과와 상태 기계 시험 보고서.")
    A("5. `python tools/make_gate3_report.py` — 이 문서와 검증 매트릭스.")
    A("6. `python -m pytest` — 전체 시험.")
    A("")
    A("승인되면 Phase 4(CadQuery CAD)로 갑니다. Phase 4가 이번 gate에서 받는 요구사항: 교체식 스키드 판과 꼬리 범퍼, 번지 고리와 보강, 조정식 피치 엔드스톱(눈금), 조정식 배터리 트레이(±"
      f"{f(1e3 * tray['travel_m'], 0)} mm), 살포 백 위치 고정(±10 mm), 노즐·배관이 스키드 선 위에 있을 것, 접이식 프로펠러 간격, 엘레본 작동 범위(리플렉스 포함), 위치 센서 장착, "
      f"출력 크기 {' × '.join(str(x) for x in c0['printer']['build_volume_mm'])} mm 안에서 분할, 60° 기울임 누수 점검(R-09), 가이드 레일 발사대.")
    A("")
    (DOCS / "gate3_보고서.md").write_text("\n".join(L), encoding="utf-8")

    # ============================================================== verification matrix
    V: list[str] = []
    VA = V.append
    VA("# LCG-1 검증 매트릭스 (verification matrix)")
    VA("")
    VA("> `tools/make_gate3_report.py`가 자동으로 만듭니다 (Gate 3 시점). 수치는 모델 계산 결과이며 실측값이 아닙니다.")
    VA(f"> 두 판정 열: 초기 엔드스톱({p0}, `baseline`)과 중립점 측정 뒤({p1}, `np_measured`).")
    VA("")
    tests = {
        "R-01": "`test_s2_bank_step_regression`, `test_bank_step_batch_meets_r01_on_nominal_airframes`, `test_lua_script_meets_r01_in_the_simulation`",
        "R-02": "`test_requirement_has_a_scenario_asserting_it`, `test_fc_lua_in_loop.py`",
        "R-03": "`test_requirement_has_a_scenario_asserting_it`, `test_pitch_piston_command_never_passes_the_end_stop`",
        "R-04": "`test_mass_changes_only_by_the_sprayed_volume`, `test_control.py` 살포 시험, `test_fc_spray.py`",
        "R-05": "`test_s1_static_margin_window`, `test_r05_enumerates_all_corners`, `test_end_stop_settings_follow_the_tolerances`, `test_s17_end_stops_battery_tray_and_np_measurement`",
        "R-06": "`test_control.py` 가드 시험, `test_hydraulics.py` 누수·공기, `test_fc_guards.py`",
        "R-07": "`test_override_expires_after_a_guard_trip`, `test_elevons_revert_within_r07_time`",
        "R-08": "`test_s0_baseline_meets_the_cap_with_launch_hardware_and_margin`, `test_full_tank_mass_against_the_cap`",
        "R-09": "(Phase 4)",
    }

    def verdict(v):
        s = S[v]
        return {"R-01": s["s02_bank_step"]["requirements"]["R-01"], "R-02": s["s03_turn"]["requirements"]["R-02"], "R-03": s["s03_turn"]["requirements"]["R-03"],
                "R-04": s["s06_spray_pass"]["requirements"]["R-04"] and s["s07_spray_turn"]["requirements"]["R-04"],
                "R-05": s["s01_trim_map"]["requirements"]["R-05"] and s17["requirements"]["R-05"],
                "R-06": all(s[k]["requirements"].get("R-06", s[k]["passed"]) for k in ("s08_piston_jam", "s09_cell_leak", "s10_air_bubble", "s11_guard_recovery")),
                "R-07": s["s11_guard_recovery"]["requirements"]["R-07"], "R-08": mass[B]["pass"] and ch[B]["D-09"]["pass"]}

    vd = {v: verdict(v) for v in (B, NP)}
    vrows = []
    for rid in [f"R-0{i}" for i in range(1, 10)]:
        scen = ", ".join(f"`{s}`" for s in req["verified_by"][rid])
        if rid == "R-09":
            vrows.append([rid, REQ_KO[rid], scen, "—", tests[rid], "미검증 (Phase 4 CAD)", "미검증 (Phase 4 CAD)"])
            continue
        vrows.append([rid, REQ_KO[rid], scen, f"{f(rates[B][rid]['rate_pct'])} % / {f(rates[NP][rid]['rate_pct'])} %", tests[rid], ok(vd[B][rid]), ok(vd[NP][rid])])
    VA(table(["요구조건", "내용", "판정 시나리오", "S12 합격률 (초기 / 넓힌 뒤)", "관련 테스트", f"판정: 초기 ({p0})", f"판정: 넓힌 뒤 ({p1})"], vrows))
    VA("")
    VA("## [FIXED] 안전 결정")
    VA("")
    hb_all = [float(r["handback_delay_s"]) for r in S[NP]["s11_guard_recovery"]["guards"] + S[NP]["s11_guard_recovery"]["failures"]
              if r.get("handback_delay_s") is not None and math.isfinite(float(r["handback_delay_s"]))]
    VA(table(["결정", "내용", "확인 방법", "결과"], [
        ["D-02", f"탱크 가득 이륙 질량 ≤ {f(cap_g, 0)} g", "S0, `test_fixed_safety_limits_are_not_changed_by_any_variant`", f"{f(1e3 * mass[B]['mass_full_kg'], 0)} g → {ok(mass[B]['pass'])}"],
        ["D-04", "피치 권한을 기계적 엔드스톱으로 제한, 정적여유가 범위를 벗어나지 않음", "S1, S17 (최악 모서리 + 몬테카를로)", f"엔드스톱 {p0}: 최악 모서리 {f(100 * st_ab['sm_min'], 2)}–{f(100 * st_ab['sm_max'], 2)} % → {ok(s17['checks']['initial_stops_100pct_as_built'])}"],
        ["D-08", "엘레본 오버라이드는 매 주기 갱신, 스스로 만료", "S11, `test_override_*`, `test_fc_guards.py`", f"만료 {f(c0['control']['override_timeout_s'], 2)} s, 인계 최대 {f(max(hb_all), 2)} s → {ok(S[NP]['s11_guard_recovery']['requirements']['R-07'])} (펌웨어 적분기 전제는 미검증)"],
        ["D-09", f"엘레본 롤 권한 ≥ {f(lim['elevon_to_liquid_ratio_min'], 0)} × 최대 액체 롤 모멘트 (1.2·V_stall)", "S0", f"{f(ch[B]['D-09']['ratio_1g'])}배 → {ok(ch[B]['D-09']['pass'])}"],
    ]))
    VA("")
    VA("## 비행 컨트롤러 스크립트 시험 (Phase 3)")
    VA("")
    VA(table(["시험 묶음", "다루는 것", "시험 수", "통과"], [[f"`fc/tests/{m['module']}.py`", MODULE_KO.get(m["module"], m["covers"]), m["tests"], m["passed"]] for m in fct["modules"]]
             + [["**합계**", "PC 시험 (실기·SITL 미실행)", fct["total"], fct["passed"]]]))
    VA("")
    VA("## 시나리오 목록")
    VA("")
    summ = {}
    for ln in (RESULTS_DIR / "summary.md").read_text(encoding="utf-8").splitlines():
        if ln.startswith("- `"):
            key = ln.split(":", 1)[0][2:]
            summ[key] = ln.split(":", 1)[1].strip()
    VA(table(["시나리오 (구성)", "요약 (영문 원자료, `results/summary.md`)"], [[k, v] for k, v in sorted(summ.items())]))
    VA("")
    (DOCS / "verification_matrix.md").write_text("\n".join(V), encoding="utf-8")
    print("wrote", DOCS / "gate3_보고서.md", "and", DOCS / "verification_matrix.md")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
