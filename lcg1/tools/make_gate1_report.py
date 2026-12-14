"""Generate the Korean Gate-1 documents from the YAML and the result files.

    python tools/make_gate1_report.py

Writes docs/gate1_보고서.md and docs/verification_matrix.md.  Every number in
them is read from config/lcg1.yaml, config/variants/gate1_recommended.yaml or a
file in results/ (ground rule: no number without a source), so run S0, S1 and
S13 first:

    python -m sim.run s0 && python -m sim.run s1 && python -m sim.run s13
    python tools/adopt_recommended.py
    python -m sim.run s0 --variant gate1_recommended
    python -m sim.run s1 --variant gate1_recommended
"""
from __future__ import annotations

import csv
import json
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from sim.config import RESULTS_DIR, ROOT, load_config  # noqa: E402
from sim.scenarios import REGISTRY  # noqa: E402

VARIANT = "gate1_recommended"
DOCS = ROOT / "docs"


# ----------------------------------------------------------------------------
# helpers
# ----------------------------------------------------------------------------
def num(x, digits: int = 3) -> str:
    """Format a number (or a numeric string from a CSV) with ``digits`` significant figures."""
    if x is None or x == "":
        return "—"
    try:
        v = float(x)
    except (TypeError, ValueError):
        return str(x)
    if not math.isfinite(v):
        return "해당 없음"
    if v == 0:
        return "0"
    if abs(v) >= 100:
        return f"{v:.0f}"
    return f"{v:.{digits}g}"


UNIT_KO = {"m2": "m²", "N.m": "N·m", "deg/s": "°/s", "deg": "°", "+-mm": "± mm", "+-% MAC": "± % MAC",
           "g/dm2": "g/dm²", "-": "–"}


def f1(x) -> str:
    return f"{float(x):.1f}"


class Sizing:
    """results/s00_sizing*/ of one configuration."""

    def __init__(self, variant: str):
        self.dir = RESULTS_DIR / ("s00_sizing" if variant == "baseline" else f"s00_sizing__{variant}")
        with open(self.dir / "sizing_table.csv", encoding="utf-8") as fh:
            self.rows = list(csv.DictReader(fh))
        with open(self.dir / "mass_budget.csv", encoding="utf-8") as fh:
            self.budget = {r["item"]: r for r in csv.DictReader(fh)}
        self.checks = json.loads((self.dir / "checks.json").read_text(encoding="utf-8"))
        s1 = RESULTS_DIR / ("s01_trim_map" if variant == "baseline" else f"s01_trim_map__{variant}")
        self.r05 = json.loads((s1 / "r05.json").read_text(encoding="utf-8"))

    def row(self, prefix: str, unit: str | None = None) -> dict:
        for r in self.rows:
            if r["parameter"].startswith(prefix) and (unit is None or r["unit"] == unit):
                return r
        raise KeyError(prefix)

    def val(self, prefix: str, unit: str | None = None) -> str:
        return self.row(prefix, unit)["recomputed"]

    def r05_case(self, bag_mm: float) -> dict:
        return next(c for c in self.r05["cases"] if abs(c["bag_error_mm"] - bag_mm) < 1e-6)


def table(header: list[str], rows: list[list[str]]) -> str:
    out = ["| " + " | ".join(header) + " |", "|" + "|".join("---" for _ in header) + "|"]
    out += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(out)


def verdict(ok: bool) -> str:
    return "합격" if ok else "**불합격**"


# rows of the section-3 table: (label prefix in sizing_table.csv, unit filter, Korean label, Korean note)
SECTION3 = [
    ("Span", None, "날개 길이 (스팬, span)", ""),
    ("Wing area", None, "날개 면적", ""),
    ("Mean aerodynamic chord", None, "평균공력시위 (MAC)", "작업지시서는 평균 시위 0.21 m를 사용"),
    ("Take-off mass, 150", None, "이륙 질량 — 살포수 150 mL", "작업지시서 예산에는 배관 속 액체가 빠져 있음 (4장)"),
    ("Take-off mass, 200", None, "이륙 질량 — 살포수 200 mL (탱크 가득)", "D-02 상한 판정 기준"),
    ("Mass with empty spray tank", None, "살포 탱크가 비었을 때 질량", ""),
    ("Identified mass risks", None, "식별된 질량 증가 위험 (위 값에 미포함)", "모터+프로펠러 +25 g, 롤 유닛 +30 g (추정)"),
    ("Wing loading", None, "날개 하중 (150 mL)", ""),
    ("C_Lmax", None, "최대양력계수 C_Lmax", "엘레본을 올려 트림한 상태의 값. 무꼬리 날개는 트림 때문에 양력을 잃음"),
    ("Stall speed, 150", None, "실속 속도 (150 mL)", ""),
    ("Stall speed, 200", None, "실속 속도 (200 mL)", ""),
    ("Guard speed", None, "가드 속도 = 1.25 × 실속 속도 (200 mL)", "§6.3 자동 복귀 조건"),
    ("Max liquid roll moment (cells only", None, "최대 액체 롤 모멘트 (날개 셀만)", "= ρ·V_c·g·arm"),
    ("Max liquid roll moment incl", None, "최대 액체 롤 모멘트 (주사기 속 액체·캐리지 포함)", "기생 이동이 명령 방향을 도움 (7장 4번)"),
    ("Elevon roll derivative", None, "엘레본 롤 조종 미계수 C_lδa", "VLM 계산값 × 유효계수 0.8"),
    ("Roll damping", None, "롤 감쇠 미계수 C_lp", "VLM 계산값"),
    ("Elevon roll moment @16", None, "엘레본 롤 모멘트 (15°, 16 m/s)", ""),
    ("Elevon roll moment @18", None, "엘레본 롤 모멘트 (15°, 18 m/s)", ""),
    ("Steady liquid roll rate", None, "액체 조종 정상 롤 각속도 (16 m/s)", "= M / L_p"),
    ("Time for 30 deg", None, "정상 롤 각속도로 30° 기울이는 시간", ""),
    ("Liquid / elevon roll moment", None, "액체 / 엘레본 롤 모멘트 비 (16 m/s)", ""),
    ("D-09 ratio", None, "D-09 권한비 (엘레본 ÷ 액체, 1.2·V_stall)", "3 이상이어야 함"),
    ("Roll syringe stroke", None, "롤 주사기 행정 (스트로크)", "내경 32 mm 기준"),
    ("Roll line length", None, "롤 배관 길이 (한쪽)", ""),
    ("Liquid filling the roll lines", None, "롤 배관을 채우는 액체", "작업지시서 예산에 없던 항목"),
    ("Carriage force, 1.0", None, "캐리지 힘 — 1.0 s 등속 이동", "배관 손실 + 씰 마찰 (추정 계수)"),
    ("Carriage force, 0.7", None, "캐리지 힘 — 0.7 s 등속 이동", ""),
    ("Roll servo lever arm", None, "롤 서보 레버 길이 (±60°)", ""),
    ("Roll servo torque, 1.0", None, "롤 서보 필요 토크 (1.0 s 등속)", ""),
    ("Full-travel time, servo class", None, "롤 끝↔끝 이동 시간 (선택한 서보 등급, 최대 구동)", "서보 등급 사양은 일반 추정값"),
    ("Suction-side minimum", None, "롤 배관 흡입측 최저 절대압", "너무 낮으면 튜브 찌그러짐 위험 (7장 6번)"),
    ("Pitch-loop CG travel", "+-mm", "피치 루프 CG 이동량", ""),
    ("Pitch-loop CG travel", "+-% MAC", "피치 루프 CG 이동량 (MAC 대비)", ""),
    ("Static margin, pistons centred", None, "정적여유 (static margin), 피스톤 중립", ""),
    ("Static margin window", None, "정적여유 범위 (피치 피스톤 끝↔끝, 150 mL)", "전체 모서리 판정은 3장"),
    ("Pitch full-travel time", None, "피치 끝↔끝 이동 시간", "0.8 s 속도 제한(슬루) 적용"),
    ("Pitch loop suction-side", None, "피치 배관 흡입측 최저 절대압", "속도 제한이 없으면 기준 미달"),
    ("Spray duration", None, "살포 시간 (200 mL)", ""),
    ("Spray track", None, "살포 거리 (200 mL, 16 m/s)", ""),
    ("Deposition", None, "단위 거리당 살포량 (16 m/s)", ""),
    ("Static thrust (", None, "정지 추력 (일반 모터·프로펠러 모델)", "실제 부품 자료로 확인 필요"),
    ("Static thrust / weight", None, "추력 ÷ 중량 (질량 상한 기준)", "0.6 이상이어야 함"),
    ("Cruise current", None, "순항 전류 (17 m/s)", ""),
    ("Effective C_m0", None, "유효 C_m0 (엘레본 0°)", "5장 참조"),
    ("Trim speed range with C_m0", None, "작업지시서의 트림 속도 점검 (C_m0 = 0.02)", "작업지시서 계산을 그대로 재현함"),
    ("Elevon trim for", None, "17 m/s 트림 엘레본 각 (피치 피스톤 중립)", "음수 = 뒷전 올림"),
    ("LIQUID_FULL trim speed", None, "LIQUID_FULL 트림 속도 (피치 피스톤 후방 끝 / 중립 / 전방 끝)", "엘레본 고정 상태"),
]

BUDGET_KO = {
    "airframe": "기체 구조", "motor_prop": "모터 + 프로펠러", "esc": "변속기 (ESC)", "battery": "배터리",
    "fc": "비행 컨트롤러 (FC)", "avionics": "GPS / 수신기 / 카메라 / VTX", "elevon_servos": "엘레본 서보",
    "roll_unit_dry": "롤 유닛 (건조)", "pitch_unit_dry": "피치 유닛 (건조)", "cells_tubing": "셀 + 튜브",
    "roll_liquid": "롤 액체 (주사기 + 셀)", "roll_liquid_lines": "롤 배관 속 액체", "pitch_liquid": "피치 액체 (주사기 + 셀)",
    "pitch_liquid_lines": "피치 배관 속 액체", "spray_hardware": "살포 장치", "spray_water": "살포수 (150 mL)",
    "wiring_misc": "배선 / 기타", "TOTAL": "**합계**",
}

REQ_KO = {
    "R-01": "액체만으로 롤: 25° 뱅크 명령을 오버슈트 20 % 이하, 6 s 이내 정착 (16–18 m/s, 무풍)",
    "R-02": "액체만으로 정상 선회: 약한 난류(Dryden, σ_w ≈ 0.5 m/s)에서 360° 동안 25° ± 5° 유지",
    "R-03": "R-02 동안 피치 루프 + 스로틀로 속도 ± 1.5 m/s, 고도 ± 10 m 유지",
    "R-04": "직선 비행과 25° 선회 중 탱크 0 → 가득 살포: 고도 편차 10 m 이하, 가드 작동 없음",
    "R-05": "모든 피스톤 위치·살포 잔량 조합에서 정적여유 5–12 % MAC, 횡방향 CG 오프셋은 액추에이터 권한 이내",
    "R-06": "단일 고장(피스톤 고착, 셀 누수 5 mL/s, 공기 5 mL, 펌프 고착, 스크립트 정지, RC 두절)을 엘레본으로 회복, 고도 손실 정량화",
    "R-07": "가드 조건 발생 후 0.3 s 이내 엘레본으로 자동 복귀, 피스톤은 최대 속도로 중립 복귀",
    "R-08": "질량 1 950 g 이하, D-09 권한비 충족",
    "R-09": "60° 자세까지 어떤 물길도 FC·ESC·배터리 커넥터에 떨어지지 않음 (CAD 점검)",
}
PHASE_KO = {"s02": 2, "s03": 2, "s06": 2, "s07": 2, "s08": 2, "s09": 2, "s10": 2, "s11": 2, "cad": 4}


def gate1_report() -> str:
    cfg, rec_cfg = load_config(variant="baseline"), load_config(variant=VARIANT)
    b, r = Sizing("baseline"), Sizing(VARIANT)
    s13 = json.loads((RESULTS_DIR / "s13_trade_study" / "recommended.json").read_text(encoding="utf-8"))
    lim = cfg["limits"]
    cap = lim["mass_cap_kg"] * 1e3
    mb, mr = b.checks["checks"]["R-08_mass"], r.checks["checks"]["R-08_mass"]
    db, dr = b.checks["checks"]["D-09"], r.checks["checks"]["D-09"]
    tw_b, tw_r = b.checks["checks"]["thrust_to_weight"], r.checks["checks"]["thrust_to_weight"]
    risk = mb["risk_kg"] * 1e3
    rec, base13 = s13["recommended"], s13["baseline"]
    vb, vbi = s13["variant_b"], s13["variant_b_ideal_feedback"]
    servo = s13["recommended_servo"]
    tank = s13["tank_ml"]
    sm_lo, sm_hi = 100 * lim["static_margin_min"], 100 * lim["static_margin_max"]
    wo = cfg["work_order_baseline"]
    vc_b, vc_r = cfg["roll_loop"]["displaced_volume_m3"] * 1e6, rec_cfg["roll_loop"]["displaced_volume_m3"] * 1e6
    vp_b, vp_r = cfg["pitch_loop"]["displaced_volume_m3"] * 1e6, rec_cfg["pitch_loop"]["displaced_volume_m3"] * 1e6
    smn_b = 100 * cfg["mass"]["cg_target"]["static_margin_nominal"]
    smn_r = 100 * rec_cfg["mass"]["cg_target"]["static_margin_nominal"]
    cls_b, cls_r = cfg["roll_loop"]["servo"]["class"], rec_cfg["roll_loop"]["servo"]["class"]
    sc = cfg["servo_classes"]
    bores = cfg["roll_loop"]["syringe"]["bore_m"] * 1e3
    wing = cfg["wing"]
    c_root = 2 * wing["mean_chord_m"] / (1 + wing["taper_ratio"])
    root_thick = c_root * wing["airfoil"]["thickness"] * 1e3
    pod = cfg["pod"]
    pod_len = pod["nose_x"] - pod["tail_x"]
    stroke_b, stroke_r = float(b.val("Roll syringe stroke")), float(r.val("Roll syringe stroke"))
    comps = {c["name"]: c for c in cfg["mass"]["components"]}
    fpv = (comps["camera"]["mass_kg"] + comps["vtx"]["mass_kg"]) * 1e3
    tank_opts = cfg["trade_study"]["spray_tank_options_ml"]
    tank_saving = cfg["constants"]["rho_liquid"] * (tank_opts[0] - tank_opts[1]) * 1e-6 * 1e3
    span11 = next((x for x in s13["per_span"][tank] if abs(x["span_m"] - 1.1) < 1e-9), None)
    guard_b, guard_r = float(b.val("Guard speed")), float(r.val("Guard speed"))
    tol_v = cfg["requirements"]["R-03"]["airspeed_tol"]
    v_lo, v_ref = cfg["flight"]["v_cruise_min"], cfg["flight"]["v_ref"]
    req1, req2 = cfg["requirements"]["R-01"], cfg["requirements"]["R-02"]
    aero_b = b.checks["aero"]
    pitch_slew = cfg["pitch_loop"]["servo"]["slew_time_s"]
    cl_ref = b.checks["trim_ref"]["CL"]
    cm0_needed = cl_ref * cfg["mass"]["cg_target"]["static_margin_nominal"]
    de_per_cm = math.degrees(0.02 / abs(aero_b["Cmde"]))
    barrel_gap = abs(cfg["roll_loop"]["unit"]["full_syringe_offset_m"][1]) * 1e3
    aid = 100 * b.checks["roll_moment"]["parasitic_fraction"]
    p_lim = cfg["pitch_loop"]["lines"]["min_abs_pressure_Pa"] / 1e3
    thrust_needed = lim["thrust_to_weight_min"] * lim["mass_cap_kg"] * cfg["constants"]["g"]
    with open(RESULTS_DIR / "s13_trade_study" / "trade_study.csv", encoding="utf-8") as fh:
        same = [x for x in csv.DictReader(fh) if x["actuator"] == "positional"
                and all(abs(float(x[k]) - rec[k]) < 1e-9 for k in ("span_m", "vc_ml", "arm_frac", "line_id_mm"))]
    same.sort(key=lambda x: float(x["travel_time_s"]))
    lines_b = float(b.budget["roll_liquid_lines"]["recomputed_g"]) + float(b.budget["pitch_liquid_lines"]["recomputed_g"])
    cells_diff = float(b.budget["cells_tubing"]["recomputed_g"]) - float(b.budget["cells_tubing"]["work_order_g"])
    liquid_diff = (float(b.budget["roll_liquid"]["recomputed_g"]) - float(b.budget["roll_liquid"]["work_order_g"])
                   + float(b.budget["pitch_liquid"]["recomputed_g"]) - float(b.budget["pitch_liquid"]["work_order_g"]))
    c20 = lambda s: s.r05_case(20.0)  # noqa: E731
    c10 = lambda s: s.r05_case(10.0)  # noqa: E731
    c0 = lambda s: s.r05_case(0.0)  # noqa: E731
    rng = lambda c: f"{100 * c['sm_min']:.2f} – {100 * c['sm_max']:.2f} %"  # noqa: E731

    L: list[str] = []
    A = L.append
    A("# LCG-1 Gate 1 보고서 — Phase 1 사이징 재검토")
    A("")
    A("> 이 문서는 `tools/make_gate1_report.py`가 `config/lcg1.yaml`, `config/variants/gate1_recommended.yaml`, "
      "`results/`의 결과 파일을 읽어 자동으로 만듭니다. 손으로 고치지 마세요.")
    A("> **모든 수치는 추정값에 근거한 모델 계산 결과이며, 실측값이 아닙니다.** 출처 표기: "
      "[S0] = `results/s00_sizing/`, [S1] = `results/s01_trim_map/`, [S13] = `results/s13_trade_study/`, "
      "[YAML] = `config/lcg1.yaml`. 권고안의 값은 같은 이름에 `__gate1_recommended`가 붙은 폴더에 있습니다.")
    A("")
    A("## 1. 요약")
    A("")
    A(f"1. **작업지시서 기준안(baseline)은 질량 상한을 넘습니다.** 탱크를 가득 채운 이륙 질량이 "
      f"{mb['mass_full_kg'] * 1e3:.0f} g으로, D-02의 {cap:.0f} g 상한보다 {-mb['margin_kg'] * 1e3:.0f} g 무겁고 "
      f"법적 등급 한계 {lim['legal_class_kg'] * 1e3:.0f} g도 넘습니다 [S0]. 가장 큰 원인은 작업지시서 질량 예산에 "
      f"**배관을 채우는 액체({lines_b:.0f} g)** 가 빠져 있었기 때문입니다. → **R-08 질량 불합격.**")
    A(f"2. **D-09(엘레본 권한비)는 합격**입니다: {db['ratio_1g']:.1f}배 (기준 {db['required']:.0f}배 이상) [S0].")
    A(f"3. **R-05(정적여유 범위)는 합격이지만 여유가 작습니다**: {rng(c0(b))} (허용 {sm_lo:.0f}–{sm_hi:.0f} %). "
      f"살포 백 위치가 20 mm 어긋나면 {rng(c20(b))}로 벗어납니다 [S1].")
    A(f"4. **트림 속도 문제(작업지시서 §3)는 해결 방법을 찾았습니다.** 엘레본을 "
      f"{num(b.val('Elevon trim for'), 2)}° (뒷전 올림)로 고정하면 피치 피스톤 중립에서 {v_ref:.0f} m/s로 트림되고, "
      f"피치 루프는 트림 속도를 {b.val('LIQUID_FULL trim speed')} m/s (후방 끝 / 중립 / 전방 끝) 범위에서 움직입니다 [S0]. "
      f"다만 실속 속도가 작업지시서의 {wo['stall_mps']} m/s가 아니라 약 {f1(b.val('Stall speed, 200'))} m/s로 계산되어 "
      "가드 속도와 순항 속도 사이 간격이 좁습니다 (5장).")
    A(f"5. **권고안**: 스팬 {rec['span_m']} m와 셀 위치(반스팬의 {rec['arm_frac'] * 100:.0f} %)는 그대로 두고, "
      f"롤 루프 이동 부피 V_c를 {vc_b:.0f} → {vc_r:.0f} mL, 피치 루프 V_c를 {vp_b:.0f} → {vp_r:.0f} mL, "
      f"기준 정적여유를 {smn_b:.1f} → {smn_r:.1f} %로 바꿉니다. 탱크 가득 질량 {mr['mass_full_kg'] * 1e3:.0f} g "
      f"(상한까지 여유 {mr['margin_kg'] * 1e3:.0f} g), D-09 {dr['ratio_1g']:.1f}배, R-05 {rng(c20(r))} "
      "(백 오차 20 mm 포함)로 세 조건을 모두 만족합니다 (6장).")
    A("6. **권고안이 기준안과 다르므로 승인을 기다립니다.** 9장의 질문에 답해 주시면 Phase 2(전체 시뮬레이션)를 시작합니다.")
    A("")
    A("## 2. 작업지시서 §3 수치 재계산")
    A("")
    A("작업지시서 값은 1차 추정값이고, 오른쪽 두 열은 이번에 만든 모델(질량 모델, 와류격자법(VLM) 공력 모델, 배관 유동 모델)의 "
      "계산값입니다 [S0]. 전체 표(영문)는 `results/s00_sizing/sizing.md`에 있습니다.")
    A("")
    rows = []
    for prefix, unit, label, note in SECTION3:
        rb, rr = b.row(prefix, unit), r.row(prefix, unit)
        rows.append([label, UNIT_KO.get(rb["unit"], rb["unit"]), num(rb["work_order"], 4), num(rb["recomputed"], 4), num(rr["recomputed"], 4), note])
    A(table(["항목", "단위", "작업지시서", "재계산 (기준안)", "권고안", "비고"], rows))
    A("")
    A("## 3. 요구조건 판정: R-05 / R-08 / D-09")
    A("")
    lat = lambda s: f"{100 * c20(s)['lateral_fraction']:.0f} %"  # noqa: E731
    A(table(["항목", "기준", "기준안", "권고안", "출처"], [
        ["R-08 질량 (탱크 가득)", f"≤ {cap:.0f} g",
         f"{mb['mass_full_kg'] * 1e3:.0f} g → {verdict(mb['pass'])} ({mb['margin_kg'] * 1e3:+.0f} g)",
         f"{mr['mass_full_kg'] * 1e3:.0f} g → {verdict(mr['pass'])} ({mr['margin_kg'] * 1e3:+.0f} g)", "S0"],
        [f"〃 질량 위험 {risk:.0f} g이 모두 현실이 될 때", f"≤ {cap:.0f} g",
         f"{(mb['mass_full_kg'] * 1e3 + risk):.0f} g → {verdict(mb['pass_with_risk'])}",
         f"{(mr['mass_full_kg'] * 1e3 + risk):.0f} g → {verdict(mr['pass_with_risk'])} "
         f"({(mr['margin_kg'] * 1e3 - risk):+.0f} g)", "S0"],
        ["D-09 권한비, 1 g", f"≥ {db['required']:.0f}", f"{db['ratio_1g']:.2f} → {verdict(db['pass'])}",
         f"{dr['ratio_1g']:.2f} → {verdict(dr['pass'])}", "S0"],
        [f"〃 하중배수 {db['n_max']:.2f} (참고: 액체 모멘트는 하중배수에 비례)", "참고",
         f"{db['ratio_at_n_max']:.2f}", f"{dr['ratio_at_n_max']:.2f}", "S0"],
        ["R-05 정적여유, 27개 모서리", f"{sm_lo:.0f}–{sm_hi:.0f} % MAC", f"{rng(c0(b))} → {verdict(c0(b)['sm_pass'])}",
         f"{rng(c0(r))} → {verdict(c0(r)['sm_pass'])}", "S1"],
        ["〃 살포 백 위치 오차 ±10 mm", "〃", f"{rng(c10(b))} → {verdict(c10(b)['sm_pass'])}",
         f"{rng(c10(r))} → {verdict(c10(r)['sm_pass'])}", "S1"],
        ["〃 살포 백 위치 오차 ±20 mm", "〃", f"{rng(c20(b))} → {verdict(c20(b)['sm_pass'])}",
         f"{rng(c20(r))} → {verdict(c20(r)['sm_pass'])}", "S1"],
        ["R-05 횡방향 CG: 백 오차 20 mm가 롤 권한에서 차지하는 비율",
         f"≤ {100 * lim['lateral_asymmetry_fraction_max']:.0f} % (추정 기준)", f"{lat(b)} → {verdict(c20(b)['lateral_pass'])}",
         f"{lat(r)} → {verdict(c20(r)['lateral_pass'])}", "S1"],
        ["추력 ÷ 중량 (질량 상한 기준)", f"≥ {tw_b['required']}", f"{tw_b['value']:.2f} → {verdict(tw_b['pass'])}",
         f"{tw_r['value']:.2f} → {verdict(tw_r['pass'])}", "S0"],
    ]))
    A("")
    A("- 27개 모서리 = 롤 피스톤(좌 끝·중립·우 끝) × 피치 피스톤(후방 끝·중립·전방 끝) × 살포 잔량(0·150·200 mL). "
      "목록은 `results/s01_trim_map/corners.csv`.")
    A("- 나머지 요구조건(R-01~R-04, R-06, R-07, R-09)은 Phase 2 이후에 검증합니다 (`docs/verification_matrix.md`).")
    A("")
    A("## 4. 질량이 늘어난 이유")
    A("")
    A("작업지시서 예산(1 872 g)과 같은 항목으로 다시 계산한 결과입니다 (살포수 150 mL 기준) [S0].")
    A("")
    A(table(["항목", "작업지시서 [g]", "재계산, 기준안 [g]", "권고안 [g]"],
            [[BUDGET_KO[k], num(b.budget[k]["work_order_g"], 4), num(b.budget[k]["recomputed_g"], 4),
              num(r.budget[k]["recomputed_g"], 4)] for k in BUDGET_KO]))
    A("")
    A(f"- **배관 속 액체 {lines_b:.0f} g**: 주사기에서 날개 셀까지 가는 튜브도 물로 가득 차 있어야 하는데(공기 없는 폐회로), "
      "작업지시서 예산은 '움직이는 액체'만 셌습니다.")
    A(f"- 셀 + 튜브 {cells_diff:+.0f} g: 튜브 길이와 단면에서 직접 계산한 튜브 질량.")
    A(f"- 주사기 사(死)부피와 셀 잔류 부피 {liquid_diff:+.0f} g: 피스톤이 끝까지 가도 남는 액체.")
    A(f"- 이와 별도로 **질량 증가 위험 {risk:.0f} g**을 식별했습니다 (모터+프로펠러 75 g과 롤 유닛 건조질량이 낙관적일 가능성). "
      "예산에 몰래 더하지 않고 따로 관리합니다 [YAML `risk_kg`, `dry_mass_risk_kg`].")
    A("")
    A("![질량 예산 비교](../results/s00_sizing/mass_budget.png)")
    A("")
    A("## 5. 트림 속도 문제 (작업지시서 §3의 미해결 물리 문제)")
    A("")
    A("무꼬리 날개(tailless wing)는 꼬리날개가 없어서, 수평비행 양력계수가 `C_L,trim = C_m0,eff / 정적여유`로 정해집니다. "
      "즉 **엘레본을 얼마나 올려 두었는가(C_m0,eff)** 와 **CG가 어디 있는가(정적여유)** 두 가지가 트림 속도를 결정합니다.")
    A("")
    A(f"- 작업지시서의 점검(C_m0 = 0.02 가정)은 그대로 재현됩니다: {b.val('Trim speed range with C_m0')} m/s [S0]. "
      f"{v_ref:.0f} m/s로 날려면 C_L ≈ {cl_ref:.2f}가 필요하고, 정적여유 {smn_b:.0f} %에서는 C_m0,eff ≈ {cl_ref:.2f} × "
      f"{smn_b / 100:.2f} ≈ {cm0_needed:.3f}이 있어야 합니다. 0.02로는 모자라서 '너무 빠르다'는 결과가 나온 것입니다.")
    A(f"- 엘레본 0°에서 이 날개의 유효 C_m0는 약 {num(b.val('Effective C_m0'), 2)}로 거의 0입니다 "
      "(후퇴익의 비틀림(워시아웃)이 만드는 기수 올림 모멘트와 익형 자체의 모멘트 추정값이 거의 상쇄). "
      "따라서 필요한 C_m0,eff는 전부 **엘레본을 올려서** 만들어야 하고, 트림 속도는 엘레본 고정각이 정합니다.")
    A(f"- **{v_ref:.0f} m/s 트림에 필요한 엘레본 각: {num(b.val('Elevon trim for'), 3)}° (기준안), "
      f"{num(r.val('Elevon trim for'), 3)}° (권고안)** — 음수는 뒷전 올림. LIQUID_FULL 모드에 들어갈 때 이 값으로 고정됩니다 (D-08).")
    A(f"- **피치 루프가 움직일 수 있는 트림 속도 범위**: 기준안 {b.val('LIQUID_FULL trim speed')} m/s, "
      f"권고안 {r.val('LIQUID_FULL trim speed')} m/s (피치 피스톤 후방 끝 / 중립 / 전방 끝). "
      f"순항 범위 {v_lo:.0f}–{cfg['flight']['v_cruise_max']:.0f} m/s를 덮습니다.")
    A("- 살포로 질량이 줄면 같은 피스톤 위치에서 트림 속도가 느려집니다(속도 ∝ √질량). 피치 루프가 보정해야 하며 Phase 2의 S6/S7에서 확인합니다. "
      "그림: `results/s01_trim_map/trim_map.png`.")
    A("")
    A("**함께 드러난 문제 — 실속 속도와 가드 속도**")
    A("")
    A(f"- 엘레본을 올려 트림하면 양력을 잃기 때문에 트림 상태의 C_Lmax는 약 {num(b.val('C_Lmax'), 2)} "
      f"(작업지시서 가정 {wo['assumptions']['cl_max']})이고, 실속 속도는 {f1(b.val('Stall speed, 200'))} m/s (기준안, 200 mL), "
      f"{f1(r.val('Stall speed, 200'))} m/s (권고안)입니다.")
    A(f"- 가드 속도(1.25 × 실속)는 {guard_b:.1f} m/s (기준안), {guard_r:.1f} m/s (권고안)입니다. "
      f"{v_lo:.0f} m/s로 순항하면서 R-03의 허용 오차 −{tol_v} m/s까지 내려가면 {v_lo - tol_v:.1f} m/s가 되어 "
      f"권고안에서도 가드와의 간격이 {v_lo - tol_v - guard_r:+.1f} m/s뿐입니다.")
    A(f"- **제안(가장 작은 변경)**: 액체 모드의 기준 속도를 {v_ref:.0f} m/s 이상으로 잡습니다 "
      f"(이때 간격 {v_ref - tol_v - guard_r:+.1f} m/s). 요구조건 R-01의 16–18 m/s 시험은 그대로 수행할 수 있습니다.")
    A("")
    A("## 6. 트레이드 스터디(S13)와 권고안")
    A("")
    A(f"스팬 × 롤 V_c × 셀 위치 × 배관 내경 × 액추에이터 이동 시간 조합 {s13['n_rows']}개를 질량 상한 아래에서 비교했습니다 [S13]. "
      f"'가능(feasible)' 조건은 ① 탱크 가득 질량 + 질량 위험 {risk:.0f} g ≤ {cap:.0f} g, ② D-09, ③ 흡입측 압력, "
      "④ 축소 롤 모델에서 R-01·R-02 지표 만족입니다.")
    A("")
    A(f"- 가능한 조합: 탱크 {tank} mL 기준 {s13['n_feasible'][tank]}개, 그중 파레토 최적 {s13['n_pareto']}개. "
      f"기준안 형상은 0.7 s 이동에 맞는 서보를 달면 {base13['mass_200_g']:.0f} g으로 불가능합니다.")
    A("- 선택 규칙(작업지시서 규칙 8 '가장 작은 변경'): 가능한 조합 중에서 스팬 → 셀 위치 → V_c → 배관 내경 → 이동 시간 순서로 "
      "기준안과 같은 값을 우선합니다.")
    A("")
    A("![롤 성능–질량–실속속도 파레토 그림](../results/s13_trade_study/pareto.png)")
    A("")
    A("### 6.1 권고안에서 바뀌는 것")
    A("")
    A(table(["항목", "기준안 (작업지시서)", "권고안", "이유"], [
        ["롤 루프 이동 부피 V_c", f"{vc_b:.0f} mL", f"{vc_r:.0f} mL", "질량 상한 (D-02)"],
        ["롤 주사기 행정 (내경 32 mm 유지)", f"{stroke_b:.0f} mm", f"{stroke_r:.0f} mm", "V_c에 따라 결정"],
        ["롤 서보 등급 (일반 등급, 추정 사양)",
         f"`{cls_b}` {sc[cls_b]['stall_torque_Nm']} N·m, {sc[cls_b]['mass_kg'] * 1e3:.0f} g",
         f"`{cls_r}` {sc[cls_r]['stall_torque_Nm']} N·m, {sc[cls_r]['mass_kg'] * 1e3:.0f} g",
         "필요한 힘이 줄어 작은 서보로 충분 (질문 8)"],
        ["롤 끝↔끝 이동 시간", f"목표 ≤ {wo['travel_time_target_s']} s (계산 {num(b.val('Full-travel time, servo class'), 3)} s)",
         f"목표 ≤ {rec['travel_time_s']} s (계산 {servo['travel_time_s']:.2f} s)", "축소 모델에서 성능 차이가 작음 (6.3절)"],
        ["피치 루프 이동 부피 V_c", f"{vp_b:.0f} mL", f"{vp_r:.0f} mL", "가벼워진 기체에서 R-05 여유 확보 (D-04)"],
        ["기준 정적여유", f"{smn_b:.1f} % MAC", f"{smn_r:.1f} % MAC", f"허용 범위 {sm_lo:.0f}–{sm_hi:.0f} %의 가운데"],
        ["배터리 위치 (CG 맞춤, x 전방 +)", f"{cfg['mass']['cg_target']['balance_x_m'] * 1e3:.0f} mm",
         f"{rec_cfg['mass']['cg_target']['balance_x_m'] * 1e3:.0f} mm", "CG 목표에 맞춰 계산"],
    ]))
    A("")
    A(f"바뀌지 않는 것: 스팬 {rec['span_m']} m, 셀 위치 {rec['arm_frac'] * 100:.0f} %, 배관 내경 {rec['line_id_mm']:.0f} mm, "
      f"살포 탱크 {tank} mL, 추진계, 피치 셀 위치. 피치 피스톤에는 {pitch_slew} s 속도 제한(슬루)을 두 구성 모두에 추가했습니다 (7장 6번).")
    A("")
    A("### 6.2 권고안의 대가")
    A("")
    A(f"- 액체 롤 권한이 줄어듭니다: 최대 롤 모멘트 {num(b.val('Max liquid roll moment incl'), 3)} → "
      f"{num(r.val('Max liquid roll moment incl'), 3)} N·m, 정상 롤 각속도 {f1(b.val('Steady liquid roll rate'))} → "
      f"{f1(r.val('Steady liquid roll rate'))} °/s (16 m/s), 30° 기울이는 시간 {num(b.val('Time for 30 deg'), 2)} → "
      f"{num(r.val('Time for 30 deg'), 2)} s [S0].")
    A(f"- 축소 롤 모델의 지표: 25° 뱅크 포착 정착 시간 {base13['settle_time_s']:.1f} → {rec['settle_time_s']:.1f} s "
      f"(R-01 한계 {req1['settle_time_s']:.0f} s), 난류 중 최대 뱅크 오차 {base13['gust_max_dev_deg']:.1f} → "
      f"{rec['gust_max_dev_deg']:.1f}° (R-02 한계 ±{req2['tolerance_deg']:.0f}°) [S13]. "
      "**이 모델은 롤 1자유도 선별용이며**(옆미끄럼·요·피치 연성 없음), R-01/R-02의 판정은 Phase 2의 6자유도 시뮬레이션에서 합니다.")
    A(f"- 질량 여유는 여전히 작습니다: 상한까지 {mr['margin_kg'] * 1e3:.0f} g, 질량 위험 {risk:.0f} g을 빼면 "
      f"{mr['margin_kg'] * 1e3 - risk:.0f} g. 여유를 더 확보하는 방법은 질문 7에 정리했습니다.")
    A("")
    A("### 6.3 스팬별 '가장 작은 변경' 가능 조합 (탱크 가득 " + f"{tank} mL)")
    A("")
    A(table(["스팬 [m]", "롤 V_c [mL]", "셀 위치 [%]", "배관 내경 [mm]", "이동 시간 [s]", "질량 [g]", "위험 포함 여유 [g]",
             "실속 [m/s]", "롤 각속도 [°/s]", "정착 시간 [s]"],
            [[x["span_m"], f"{x['vc_ml']:.0f}", f"{x['arm_frac'] * 100:.0f}", f"{x['line_id_mm']:.0f}", x["travel_time_s"],
              f"{x[f'mass_{tank}_g']:.0f}", f"{x[f'margin_{tank}_g']:.0f}", f"{x[f'v_stall_{tank}']:.1f}",
              f"{x['roll_rate_dps']:.0f}", f"{x['settle_time_s']:.1f}"] for x in s13["per_span"][tank]]))
    A("")
    spans = [x["span_m"] for x in s13["per_span"][tank]]
    missing = [s for s in cfg["trade_study"]["span_m"] if s not in spans]
    if missing:
        A(f"- 스팬 {', '.join(str(s) for s in missing)} m는 탱크 {tank} mL로는 가능한 조합이 없습니다 (날개 구조 질량 증가).")
    A("- 스팬을 줄이면 롤 각속도는 빨라지지만(롤 감쇠 감소) 실속 속도가 올라가 5장의 속도 여유가 더 줄어듭니다. "
      "스케치의 0.8–1.0 m 스팬에 대한 답은 질문 2를 보세요.")
    A(f"- 이동 시간의 영향은 작습니다: 권고안 형상에서 이동 시간을 {float(same[0]['travel_time_s'])} s에서 "
      f"{float(same[-1]['travel_time_s'])} s로 늘려도 25° 포착 정착 시간은 {float(same[0]['settle_time_s']):.1f} s에서 "
      f"{float(same[-1]['settle_time_s']):.1f} s로 바뀔 뿐입니다 (`results/s13_trade_study/trade_study.csv`, 그림 `travel_time.png`). "
      "축소 모델에서는 권한(롤 각속도)이 성능을 좌우하고 액추에이터 속도는 부차적입니다.")
    A("")
    A("### 6.4 Variant B (보유하신 360° 연속회전 서보)")
    A("")
    A(table(["경우 (기준안 형상)", "이동 시간 [s]", "25° 포착 정착 시간 [s]", "난류 중 최대 뱅크 오차 [°]"], [
        ["위치 서보 (기준)", base13["travel_time_s"], num(base13["settle_time_s"], 3), num(base13["gust_max_dev_deg"], 2)],
        ["Variant B + 이상적인 위치 피드백", vbi["travel_time_s"], num(vbi["settle_time_s"], 3), num(vbi["gust_max_dev_deg"], 2)],
        ["Variant B, 피드백 없음", vb["travel_time_s"], "정착하지 못함" if not math.isfinite(vb["settle_time_s"]) else num(vb["settle_time_s"], 3),
         f"{vb['gust_max_dev_deg']:.0f} (발산)" if vb["gust_max_dev_deg"] > 45 else num(vb["gust_max_dev_deg"], 2)],
    ]))
    A("")
    A(f"- 느린 이동 시간({vb['travel_time_s']} s) 자체는 치명적이지 않습니다. **문제는 위치 피드백이 없다는 점**입니다: "
      f"피스톤 위치를 '명령한 속도의 적분'으로만 알 수 있는데, 방향에 따라 속도가 "
      f"{cfg['trade_study']['variant_b']['rate_mismatch'] * 100:.0f} % 다르다고 가정하면(추정) 오차가 계속 쌓여 "
      "제어기가 피스톤 위치를 잃습니다. D-05의 결정(조종 루프에는 사용하지 않음)을 뒷받침합니다.")
    A("")
    A("## 7. 작업지시서와 어긋나거나 실현이 어려운 점 (규칙 8)")
    A("")
    A("조용히 재해석하지 않고, 문제와 가장 작은 변경안을 적습니다.")
    A("")
    A(f"1. **질량 예산 누락** — 배관 속 액체 {lines_b:.0f} g 등으로 기준안이 D-02를 넘습니다. → 6장의 권고안.")
    A(f"2. **실속·가드 속도** — C_Lmax {wo['assumptions']['cl_max']} 가정이 무꼬리 날개의 트림 손실을 반영하지 않았습니다. "
      f"→ 액체 모드 기준 속도 {v_ref:.0f} m/s 이상 (5장).")
    A(f"3. **R-05 여유** — 기체가 가벼워질수록 같은 피치 액체가 CG를 더 많이 옮깁니다. 권고안에 피치 V_c {vp_b:.0f} mL를 그대로 쓰면 "
      f"정적여유가 {s13['r05_stage'][0]['sm_min_pct_0mm']:.2f}–{s13['r05_stage'][0]['sm_max_pct_0mm']:.2f} %로 상한에 닿습니다 [S13 `r05_stage.csv`]. "
      f"→ 피치 V_c {vp_r:.0f} mL + 기준 정적여유 {smn_r:.1f} %. 기계적 엔드스톱(D-04)은 이 행정에 맞춥니다.")
    A(f"4. **롤 유닛 장착 방향** — §5.1은 기생 이동이 명령을 돕도록 유닛을 놓으라고 하지만, 좌우(횡) 방향으로 놓으려면 "
      f"행정 {stroke_b:.0f} mm(권고안 {stroke_r:.0f} mm)의 2.5–3배 길이가 필요해 폭 {pod['width'] * 1e3:.0f} mm 포드에 들어가지 않고, "
      f"날개 뿌리 두께(약 {root_thick:.0f} mm)도 주사기 내경 {bores:.0f} mm보다 얇습니다. "
      "→ 유닛을 앞뒤(종) 방향으로 놓고, 캐리지 질량과 주사기 속 액체 이동이 서로 상쇄되도록 피스톤 면 간격을 정했습니다 "
      f"(피치 트림 교란 ≈ 0). 두 주사기를 좌우로 {barrel_gap:.0f} mm씩 벌려 놓아 기생 이동이 롤 명령을 {aid:+.1f} % 돕습니다 "
      "[YAML `roll_loop.unit`, S0].")
    A("5. **D-10과 D-04의 충돌** — '전자장비 트레이는 모든 액체 배관보다 위·앞'인데 피치 루프의 기수 셀은 기체 맨 앞에 있어야 합니다. "
      "→ 트레이를 '모든 배관보다 위'에 두고, 기수 셀과 배관은 방수 격벽 아래로 지나가게 하는 것으로 해석을 제안합니다 (Phase 4 CAD에서 R-09로 검증).")
    A(f"6. **서보 속도와 흡입측 압력** — 기준안의 롤 루프는 30 kg·cm급 서보로 {num(b.val('Full-travel time, servo class'), 3)} s가 걸려 "
      f"목표 0.7 s에 못 미치고, 더 센 서보로 밀면 흡입측 튜브가 찌그러질 수 있습니다. 피치 루프(내경 5 mm 배관)는 서보가 최대 힘으로 출발하면 "
      f"흡입측 절대압이 기준({p_lim:.0f} kPa, 추정) 아래로 떨어집니다. → 스크립트에서 피스톤 명령에 속도 제한(슬루, §6.4)을 걸고 "
      f"(피치 {pitch_slew} s), 실물에서 기포 발생 여부를 확인합니다.")
    A(f"7. **피치 셀 위치 ±0.35 m** — 포드 길이가 약 {pod_len:.2f} m가 되어야 하고, CG를 맞추려면 배터리가 "
      f"x = +{rec_cfg['mass']['cg_target']['balance_x_m'] * 1e3:.0f} mm(기수 쪽)에 있어야 합니다. 가능하지만 포드가 길어집니다. "
      "→ Phase 4에서 포드 길이를 확정합니다.")
    A(f"8. **수직 안정면이 없음** — D-01에는 핀이나 윙렛이 없습니다. 날개만의 방향 안정성 C_nβ는 {aero_b['Cnb']:.4f}로 사실상 0이고 "
      "포드는 불안정 쪽으로 작용합니다. 이대로는 옆미끄럼이 잡히지 않습니다. → 윙렛(날개 끝 수직판) 또는 중앙 핀 추가를 제안합니다 "
      f"(S13은 C_nβ ≈ {cfg['aero']['cn_beta_target']}를 가정). 질량 예산에는 아직 없습니다 (질문 6).")
    A(f"9. **모터 + 프로펠러 {comps['motor_prop']['mass_kg'] * 1e3:.0f} g** — 추력/중량 {lim['thrust_to_weight_min']}이면 정지 추력 "
      f"약 {thrust_needed:.1f} N이 필요합니다 (일반 모터·프로펠러 모델의 계산값은 {f1(b.val('Static thrust ('))} N). "
      f"이 정도 추력을 내는 모터와 프로펠러는 보통 더 무겁습니다(추정). → 질량 위험 +{comps['motor_prop']['risk_kg'] * 1e3:.0f} g으로 "
      "관리하고 부품을 정하면 갱신합니다.")
    A("10. **저장소 위치** — 이 저장소에는 이미 다른 프로젝트(게임)가 있고 루트의 `README.md`, `docs/`가 겹치므로, "
       "LCG-1 전체를 `lcg1/` 폴더 아래에 두었습니다 (§9의 구조는 그 안에서 그대로). 다른 위치를 원하시면 알려 주세요 (질문 9).")
    A("")
    A("## 8. 이 결과를 어디까지 믿을 수 있는가")
    A("")
    A("- 공력 미계수는 두 가지 독립 구현(AeroSandbox VLM, 자체 VLM)이 대부분 10 % 이내로 일치합니다 (`sim/tests/test_aero.py`). "
      "익형 단면 자료(MH45)는 NeuralFoil 추정값이며 풍동 자료로 확인하지 못했습니다.")
    A(f"- 익형 모멘트 계수가 ±0.02 틀리면 트림 엘레본 각이 약 ±{de_per_cm:.1f}° 달라집니다 (0.02 ÷ C_mδe). "
      "실제 트림 각은 엘레본 모드 시험비행에서 측정해 YAML에 넣어야 합니다.")
    A("- 서보·모터·씰 마찰·튜브 한계 압력은 모두 일반적인 추정값입니다. 부품을 정하면 실측값으로 바꿉니다.")
    A("- 질량은 부품표 수준 추정입니다. Phase 4 CAD에서 다시 계산해 3 % / 3 mm 이내로 맞추는 시험을 둡니다.")
    A("- 확인이 필요한 항목 전체 목록: `docs/open_items.md`.")
    A("")
    A("## 9. 확인이 필요한 질문")
    A("")
    A("작업지시서 §11의 질문:")
    A("")
    A("1. **모터 위치와 발사 방법** — 포드 뒤쪽 푸셔(A-01)와 번지/캐터펄트 발사를 가정했습니다. 맞습니까?")
    A(f"2. **스팬 1.2 m** — 스케치는 0.8–1.0 m였습니다. 1.0 m도 가능한 조합이 있지만(6.3절) 실속 속도가 약 "
      f"{s13['per_span'][tank][0][f'v_stall_{tank}']:.1f} m/s로 올라가 속도 여유가 거의 없어집니다. 1.2 m를 권합니다. 괜찮습니까?")
    A("3. **보유 부품** — 360° 5 kg·cm 서보 2개, 40 A ESC, 4S 2000 mAh 배터리, H743 보드(정확한 모델명)를 이미 갖고 계십니까? "
      "각 부품의 실제 무게도 알려 주시면 예산에 반영합니다.")
    A("4. **3D 프린터** — 사용할 수 있는 프린터와 출력 가능 크기(가로×세로×높이)는? (CAD 부품 분할에 필요)")
    A("")
    A("이번 재검토에서 추가된 질문:")
    A("")
    A(f"5. **권고안 승인** — 롤 V_c {vc_r:.0f} mL, 피치 V_c {vp_r:.0f} mL, 기준 정적여유 {smn_r:.1f} %, "
      f"액체 모드 기준 속도 {v_ref:.0f} m/s 이상으로 Phase 2를 진행해도 됩니까?")
    A("6. **수직 안정면** — 윙렛(또는 중앙 핀)을 추가해도 됩니까? 스케치에 수직면이 있었다면 모양을 알려 주세요.")
    opts = [f"(a) 살포 탱크 상한을 {tank_opts[1]:.0f} mL로 줄이기 (+{tank_saving:.0f} g)",
            f"(b) 카메라와 VTX를 빼기 (+{fpv:.0f} g, 시야 내 비행만 한다면)"]
    if span11:
        opts.append(f"(c) 스팬 1.1 m (같은 규칙의 조합: V_c {span11['vc_ml']:.0f} mL, 실속 {span11[f'v_stall_{tank}']:.1f} m/s)")
    A(f"7. **질량 여유** — 권고안의 여유는 위험을 빼면 {mr['margin_kg'] * 1e3 - risk:.0f} g입니다. 더 확보하려면 "
      + ", ".join(opts) + " 중 어느 쪽이 좋습니까? 그대로 가도 됩니다.")
    A(f"8. **롤 서보 등급** — 권고안은 필요한 힘이 작아 9 kg·cm급 미니 서보({sc['mini_9kg']['mass_kg'] * 1e3:.0f} g, 계산 이동 시간 "
      f"{r.checks['servo_travel_times']['mini_9kg']:.2f} s)로 충분하지만, 주 조종 액추에이터이므로 20 kg·cm급 표준 서보"
      f"({sc['std_20kg']['mass_kg'] * 1e3:.0f} g, {r.checks['servo_travel_times']['std_20kg']:.2f} s)가 내구성 면에서 안전합니다. "
      f"표준 서보를 쓰면 여유가 {(sc['std_20kg']['mass_kg'] - sc['mini_9kg']['mass_kg']) * 1e3:.0f} g 줄어듭니다. 어느 쪽을 원하십니까?")
    A("9. **저장소 위치** — `lcg1/` 폴더에 두는 것으로 괜찮습니까? (별도 저장소가 좋다면 옮기겠습니다.)")
    A("")
    A("## 10. Phase 1에서 만든 것과 다음 단계")
    A("")
    A("- `config/lcg1.yaml` — 모든 치수·질량·한계의 단일 출처. 각 값에 출처 표시(WO = 작업지시서, EST = 추정, CALC = 계산, TODO-VERIFY).")
    A("- `sim/` — 질량 모델, 공력 모델(VLM 2종), 트림, 배관 유동, 추진, 난류, 축소 롤 모델, 시나리오 S0(사이징)·S1(트림 맵)·S13(트레이드 스터디).")
    A("- `sim/tests/` — pytest 시험 (해석해 비교, 부피 보존, 단일 출처, CALC 값 일치, 요구조건–시나리오 연결).")
    A("- 실행 방법은 `README.md`.")
    A("")
    A("승인 후 Phase 2: 6자유도 동역학, 배관 동특성(컴플라이언스·기포), 살포 모델, 제어기와 가드 로직, 시나리오 S2–S12, "
      "몬테카를로(500회 이상) → Gate 2에서 요구조건별 합격/불합격 표를 보고합니다.")
    A("")
    return "\n".join(L)


def verification_matrix() -> str:
    cfg = load_config(variant="baseline")
    b, r = Sizing("baseline"), Sizing(VARIANT)
    req = cfg["requirements"]
    implemented = set(REGISTRY.values())
    mb, mr = b.checks["checks"]["R-08_mass"], r.checks["checks"]["R-08_mass"]
    db, dr = b.checks["checks"]["D-09"], r.checks["checks"]["D-09"]
    status = {
        "R-05": (f"기준안 {verdict(b.r05['pass_nominal'])} ({100 * b.r05['cases'][0]['sm_min']:.2f}–"
                 f"{100 * b.r05['cases'][0]['sm_max']:.2f} %), 권고안 {verdict(r.r05['pass_nominal'])} "
                 f"({100 * r.r05['cases'][0]['sm_min']:.2f}–{100 * r.r05['cases'][0]['sm_max']:.2f} %)"),
        "R-08": (f"질량: 기준안 {verdict(mb['pass'])} ({mb['mass_full_kg'] * 1e3:.0f} g), 권고안 {verdict(mr['pass'])} "
                 f"({mr['mass_full_kg'] * 1e3:.0f} g). D-09: 기준안 {db['ratio_1g']:.1f}, 권고안 {dr['ratio_1g']:.1f} "
                 f"(≥ {db['required']:.0f}) → {verdict(db['pass'] and dr['pass'])}"),
    }
    L = ["# LCG-1 검증 매트릭스 (verification matrix)", "",
         "> `tools/make_gate1_report.py`가 `config/lcg1.yaml`의 `requirements`와 `results/`에서 자동 생성합니다.",
         "> 상태는 Phase 1(Gate 1) 시점입니다. 수치는 모델 계산값이며 실측값이 아닙니다.", "",
         "각 요구조건을 어떤 시나리오(시뮬레이션) 또는 점검이 판정하는지, 그리고 현재 결과를 정리합니다. "
         "`sim/tests/test_scenarios.py`가 '모든 R-xx에 그것을 판정하는 시나리오가 있는가'를 자동으로 검사하며, "
         "아직 만들지 않은 시나리오는 '예정(xfail)'으로 표시됩니다.", ""]
    rows = []
    for rid in sorted(k for k in req if k.startswith("R-")):
        scen = req["verified_by"][rid]
        done = all(s in implemented for s in scen)
        phase = max(PHASE_KO.get(s[:3], 1) for s in scen)
        if done:
            state = status.get(rid, "구현됨")
        else:
            state = f"미검증 — Phase {phase}에서 구현 예정"
        rows.append([rid, REQ_KO[rid], ", ".join(f"`{s}`" for s in scen), "시뮬레이션" if phase < 4 else "CAD 점검", state])
    L.append(table(["ID", "요구조건", "판정 시나리오", "방법", "상태 (Gate 1)"], rows))
    L += ["", "## [FIXED] 안전 결정의 검증", "",
          table(["ID", "내용", "검증 위치", "상태 (Gate 1)"], [
              ["D-02", f"탱크 가득 이륙 질량 ≤ {cfg['limits']['mass_cap_kg'] * 1e3:.0f} g",
               "`s00_sizing` (R-08), `s13_trade_study`의 제약조건",
               f"기준안 {verdict(mb['pass'])}, 권고안 {verdict(mr['pass'])}"],
              ["D-04", "피치 권한을 기계적 엔드스톱으로 제한 (정적여유가 안전 범위를 벗어나지 않음)",
               "`s01_trim_map` (R-05, 살포 백 위치 오차 포함), Phase 4 CAD의 엔드스톱 치수",
               f"권고안: 백 오차 20 mm까지 {verdict(all(c['sm_pass'] for c in r.r05['cases']))}"],
              ["D-08", "액체 모드에서 엘레본 출력은 짧은 타임아웃 오버라이드로만 고정", "Phase 3 Lua 상태기계 시험, Phase 2 `s11_guard_recovery`",
               "미검증 — Phase 2/3 예정"],
              ["D-09", f"엘레본 롤 권한 ≥ {db['required']:.0f} × 최대 액체 롤 모멘트 (1.2·V_stall)", "`s00_sizing`, Phase 2 `s08_piston_jam`",
               f"기준안 {db['ratio_1g']:.1f}, 권고안 {dr['ratio_1g']:.1f} → {verdict(db['pass'] and dr['pass'])}"],
          ]), "",
          "## 시험으로 확인하는 해석 관계 (작업지시서 §5.7)", "",
          table(["관계", "시험"], [
              ["M = ρ·V_c·g·arm", "`sim/tests/test_mass_model.py::test_roll_moment_equals_rho_vc_g_arm`"],
              ["정상 롤 각속도 = M / L_p", "`sim/tests/test_roll_reduced.py::test_steady_roll_rate_is_moment_over_roll_damping`"],
              ["각 루프의 부피 보존", "`sim/tests/test_mass_model.py::test_volume_is_conserved_in_each_loop`"],
              ["질량은 살포한 부피만큼만 감소", "`sim/tests/test_mass_model.py::test_mass_decreases_only_by_sprayed_volume`"],
              ["모든 R-xx에 판정 시나리오가 있음", "`sim/tests/test_scenarios.py::test_requirement_has_a_scenario_asserting_it`"],
              ["S2 회귀 시험", "Phase 2 예정"],
          ]), ""]
    return "\n".join(L)


def main() -> int:
    DOCS.mkdir(exist_ok=True)
    (DOCS / "gate1_보고서.md").write_text(gate1_report(), encoding="utf-8")
    (DOCS / "verification_matrix.md").write_text(verification_matrix(), encoding="utf-8")
    print(f"wrote {DOCS / 'gate1_보고서.md'}\nwrote {DOCS / 'verification_matrix.md'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
