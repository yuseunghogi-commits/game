"""Generate the Korean Gate-2 documents from the YAML and the result files.

    python tools/make_gate2_report.py

Writes docs/gate2_보고서.md and docs/verification_matrix.md.  Every number in
them is read from config/lcg1.yaml, config/variants/r80.yaml (through
load_config) or a file in results/ (ground rule: no number without a source),
so run the scenarios first (README, "Reproducing the Gate-2 results").
"""
from __future__ import annotations

import csv
import json
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from sim.config import RESULTS_DIR, ROOT, load_config  # noqa: E402

DOCS = ROOT / "docs"
B, R = "baseline", "r80"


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


def ok(flag: bool) -> str:
    return "합격" if flag else "**불합격**"


def pick(rows: list[dict], **want) -> dict:
    for r in rows:
        if all(r.get(k) == v for k, v in want.items()):
            return r
    raise KeyError(want)


def mx(rows, key, cond=lambda r: True) -> float:
    return max(float(r[key]) for r in rows if cond(r))


BUDGET_KO = {
    "airframe": "기체 구조 (날개 + 포드)", "tip_fins": "윙팁 핀 (수직 안정면) ×2", "landing_gear": "착륙장치 (바퀴 3개 + 조향 서보 + 꼬리 범퍼)",
    "motor_prop": "모터 + 프로펠러", "esc": "변속기 (ESC)", "battery": "배터리", "fc": "비행 컨트롤러 (FC)",
    "avionics": "GPS / 수신기 / 카메라 / VTX / 대기속도 센서", "elevon_servos": "엘레본 서보", "roll_unit_dry": "롤 유닛 (건조)",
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
GUARD_KO = {"piston_mismatch": "피스톤 추종 점검", "roll_saturation": "롤 포화 가드(제안)", "failsafe": "페일세이프", "bank": "뱅크 가드",
            "none": "가드 없음", "airspeed_low": "저속 가드", "agl": "최저고도 가드", "pitch": "피치 가드", "flight_mode": "비행 모드 변경",
            "script_error": "스크립트 오류"}


def main() -> int:
    cfg = {B: load_config(variant=B), R: load_config(variant=R)}
    c0 = cfg[B]
    fl, req, mcfg, lg = c0["flight"], c0["requirements"], c0["monte_carlo"], c0["landing_gear"]
    s0 = {v: jload("s00_sizing", v, "checks.json") for v in (B, R)}
    ch = {v: s0[v]["checks"] for v in (B, R)}
    siz = {v: {r["parameter"]: r for r in cload("s00_sizing", "sizing_table.csv", v)} for v in (B, R)}
    bud = {v: {r["item"]: r for r in cload("s00_sizing", "mass_budget.csv", v)} for v in (B, R)}
    s1 = {v: jload("s01_trim_map", v) for v in (B, R)}
    s2 = {v: jload("s02_bank_step", v) for v in (B, R)}
    s3 = {v: jload("s03_turn", v) for v in (B, R)}
    s5 = {v: jload("s05_gust", v) for v in (B, R)}
    s12 = {v: jload("s12_monte_carlo", v) for v in (B, R)}
    s4, s6, s7, s8, s9 = (jload(n) for n in ("s04_figure_eight", "s06_spray_pass", "s07_spray_turn", "s08_piston_jam", "s09_cell_leak"))
    s10, s11, s14, s15, s16 = (jload(n) for n in ("s10_air_bubble", "s11_guard_recovery", "s14_ground_roll", "s15_fin_sizing", "s16_adverse_yaw"))
    wo = jload("s00_sizing", "wo_baseline", "checks.json")

    def sv(variant, prefix):
        for name, row in siz[variant].items():
            if name.startswith(prefix):
                return row
        raise KeyError(prefix)

    cap_g = 1e3 * float(c0["limits"]["mass_cap_kg"])
    v_ref, band = float(fl["v_ref"]), float(fl["v_liquid_band"])
    lo_v, hi_v = v_ref - band, v_ref + band
    st = {v: s0[v]["stall"] for v in (B, R)}
    mass = {v: ch[v]["R-08_mass"] for v in (B, R)}
    gear = ch[B]["gear"]
    tank = {v: 1e6 * float(cfg[v]["spray"]["tank_nominal_m3"]) for v in (B, R)}
    wo_tank = 1e6 * float(c0["work_order_baseline"].get("spray_tank_max_m3", 200e-6)) if "spray_tank_max_m3" in c0["work_order_baseline"] else None

    # ---- per-scenario numbers ------------------------------------------------------------
    def s2_liquid(v):
        rows = [r for r in s2[v]["rows"] if r["mode"].startswith("LIQUID")]
        return {"overshoot": mx(rows, "overshoot_pct"), "settle": mx(rows, "settle_s"), "rate": mx(rows, "max_roll_rate_dps"),
                "elevon_settle": mx(s2[v]["rows"], "settle_s", lambda r: r["mode"] == "ELEVON")}

    def s5_row(v, sigma, controller):
        return next(r for r in s5[v]["turbulence"] if abs(float(r["sigma_w_mps"]) - sigma) < 1e-6 and r["controller"] == controller)

    def s5_gust(v, gust, controller):
        return next(r for r in s5[v]["discrete"] if r["gust"] == gust and r["controller"] == controller)

    def rate_row(v, rid, idx=0, key="rates"):
        return [r for r in s12[v][key] if r["requirement"] == rid][idx]

    def sel(v):
        return next(r for r in s12[v]["selection"] if r["selected"])

    sigmas = sorted({float(r["sigma_w_mps"]) for r in s5[B]["turbulence"]})
    r1, r2, r3, r4, r5, r6, r7 = (req[f"R-0{i}"] for i in range(1, 8))
    l2 = {v: s2_liquid(v) for v in (B, R)}
    n_mc = int(mcfg["n_runs"])

    s6_in = [r for r in s6["rows"] if r["mode"] == "LIQUID_FULL" and abs(float(r["bag_dx_mm"])) <= 1e3 * float(mcfg["bag_error_m"]) + 1e-6
             and "sideways" not in r["case"] or ("sideways" in r["case"] and "10 mm" in r["case"])]
    s6_alt = mx(s6_in, "altitude_dev_max_m")
    s7_in = [r for r in s7["rows"] if "20 mm" not in r["case"]]
    s7_alt = mx(s7_in, "altitude_dev_max_m")
    s6_nom = pick(s6["rows"], case="bag in place")
    lp = {r["case"]: r for r in s6["low_pass"]}
    fp = {(float(r["release_height_m"]), float(r["crosswind_mps"]), float(r["droplet_um"])): r for r in s6["footprint"]}
    h_liq = float(fl["agl_liquid_min_m"])
    h_low = float(lp["no wind"]["height_m"])

    to = {(r["case"], r["surface"]): r for r in s14["takeoff"]}
    ld = {(r["case"], r["surface"]): r for r in s14["landing"]}
    up_now = float(c0["wing"]["elevon"]["pitch_up_throw_deg"])
    up_rows = sorted([r for r in s14["takeoff"] if r["surface"] == "paved" and float(r["crosswind_mps"]) == 0.0 and r["case"].startswith("full tank")],
                     key=lambda r: float(r["elevon_up_throw_deg"]))
    fin = s15["pick"]["chosen"]
    fin0 = s15["rows"][0]
    dirn = ch[B]["directional"]
    cruise = s16["estimates"]["cruise"]

    nopot = [r for r in s8["rows"] if "[no pot]" in r["case"]]
    pot = [r for r in s8["rows"] if "[pot]" in r["case"]]
    leak_a = [r for r in s9["rows"] if r["case"].endswith("[A]")]
    leak_b = [r for r in s9["rows"] if r["case"].endswith("[B]")]
    crash_spray = next(r for r in s11["failures"] if "while spraying" in r["case"])
    pump_on = next(r for r in s11["failures"] if r["case"].startswith("spray pump stuck on, straight"))
    g_bank = [r for r in s11["guards"] if r["guard"] == "bank"]
    g_all = s11["guards"] + [r for r in s11["failures"] if r["handback_delay_s"] is not None and math.isfinite(float(r["handback_delay_s"]))]
    hb_max = max(float(r["handback_delay_s"]) for r in g_all)
    air_step = [r for r in s10["step"] if r["case"] != "no air" and "5 mL" in r["case"]]
    fb = {r["failure"]: r for r in s12[B]["failures"]}
    tp = {r["term"]: float(r["share_of_steering_moment_pct"]) for r in s2[B]["terms"]["peaks"] if r["share_of_steering_moment_pct"] is not None}
    failing = cload("s12_monte_carlo", "failing_runs.csv")
    sens = cload("s12_monte_carlo", "sensitivity.csv")

    r05_b = {c["bag_error_mm"]: c for c in s1[B]["r05"]["cases"]}
    r05_r = {c["bag_error_mm"]: c for c in s1[R]["r05"]["cases"]}
    bag_tol = 1e3 * float(mcfg["bag_error_m"])
    bag_rob = 1e3 * float(mcfg["bag_error_robust_m"])
    r5_built, r5_meas = rate_row(B, "R-05", 0), rate_row(B, "R-05", 1)
    sm_room = 100 * min(r05_b[0.0]["sm_min"] - float(r5["sm_min"]), float(r5["sm_max"]) - r05_b[0.0]["sm_max"])
    mac_mm = 1e3 * float(sv(B, "Mean aerodynamic chord")["recomputed"])
    margin_min_risk = 1e3 * (ch[B]["spray_capacity"]["margin_at_min_kg"] - mass[B]["risk_kg"])
    flight_ids = ("R-01", "R-02", "R-03", "R-04", "R-06", "R-07")
    mc_lo = min(rate_row(B, i)["rate_pct"] for i in flight_ids)
    mc_hi = max(rate_row(B, i)["rate_pct"] for i in flight_ids)
    sb, sr = sel(B), sel(R)
    margin_b, margin_r = 1e3 * mass[B]["margin_kg"], 1e3 * mass[R]["margin_kg"]
    risk_g = 1e3 * mass[B]["risk_kg"]
    need_g = 1e3 * mass[B]["required_margin_kg"]
    gear_g = 1e3 * gear["gear_mass_kg"]
    tc = ch[B]["trim_check"]
    refused_turn = rate_row(B, "R-02")["not_entered"]
    refused_step = rate_row(B, "R-01")["not_entered"]

    L: list[str] = []
    A = L.append
    A("# LCG-1 Gate 2 보고서 — Phase 2 전체 시뮬레이션")
    A("")
    A("> 이 문서는 `tools/make_gate2_report.py`가 `config/lcg1.yaml`, `config/variants/r80.yaml`, `results/`의 결과 파일을 읽어 자동으로 만듭니다. 손으로 고치지 마세요.")
    A("> **모든 수치는 추정값에 근거한 모델 계산 결과이며, 실측값이 아닙니다.** 출처 표기: [S0]…[S16] = `results/` 아래 해당 시나리오 폴더"
      "(예: [S2] = `results/s02_bank_step/`, R80 비교안은 같은 이름에 `__r80`), [YAML] = `config/lcg1.yaml`. 용어: R60 = 승인된 기준안(롤 루프 60 mL), R80 = 비교안(80 mL).")
    A("")
    A("## 1. 요약")
    A("")
    A(f"1. **비행 요구조건 R-01~R-04, R-06, R-07은 지정 시나리오에서 모두 합격**했고, 기체·환경 불확실성을 흔든 몬테카를로 {n_mc}기에서도 합격률이 "
      f"{f(mc_lo)}–{f(mc_hi)} %입니다 (3장, 4장). R-08(질량·D-09)도 합격입니다. R-09(누수)는 Phase 4 CAD에서 검증합니다.")
    A(f"2. **R-05(정적여유 범위)는 설계 공칭값으로는 합격이지만, 제작 불확실성을 넣으면 {f(r5_built['rate_pct'], 0)} %만 합격**합니다. "
      f"중립점(neutral point) 위치를 ±{f(1e3 * float(mcfg['x_np_m']), 0)} mm까지 모른다고 가정했기 때문이며, 비행시험으로 중립점을 재고 다시 균형을 맞추면 "
      f"{f(r5_meas['rate_pct'], 0)} %가 됩니다(가정한 측정 정확도는 추정). 설계 변경이 아니라 **시험 절차로 해결해야 하는 항목**입니다 (4.3절).")
    A(f"3. **액체 모드 기준 속도는 {f(v_ref)} m/s**로 정했습니다 (속도 범위 {f(lo_v)}–{f(hi_v)} m/s). 트림 상태 최대양력계수 {f(s0[B]['cl_max']['CL_max_trimmed'], 2)} 기준 "
      f"실속 속도는 {f(st[B]['v_stall_full'], 2)} m/s(탱크 가득) / {f(st[B]['v_stall_empty'], 2)} m/s(빈 탱크), 가드 속도는 {f(st[B]['v_guard'], 2)} m/s입니다 (9장).")
    A(f"4. **바퀴 이륙용 착륙장치는 질량 상한 안에 들어갑니다**: 착륙장치 {f(gear_g)} g을 포함한 탱크 가득 질량 {f(1e3 * mass[B]['mass_full_kg'], 0)} g, "
      f"상한까지 여유 {f(margin_b)} g (요구 {f(need_g, 0)} g 이상). 대신 **살포 탱크 용량을 {f(tank[B], 0)} mL로 줄였습니다**. "
      f"여유가 빠듯해서, 식별된 질량 위험 {f(risk_g, 0)} g이 모두 현실이 되면 {f(need_g, 0)} g 규칙을 지키지 못합니다(상한은 넘지 않음, 6장). "
      f"번지 발사 + 동체 착륙은 대안으로 문서에 남깁니다.")
    A(f"5. **R80 비교안은 상한 안에는 들어가지만(여유 {f(margin_r)} g) {f(need_g, 0)} g 여유 규칙을 만족하지 못합니다.** 살포 용량을 하한인 {f(tank[R], 0)} mL까지 줄여도 그렇고, "
      f"식별된 질량 위험 {f(risk_g, 0)} g이 현실이 되면 상한을 넘습니다. 성능은 좋아집니다(롤 각속도 약 {f(100 * (ch[R]['D-09']['liquid_moment_1g_Nm'] / ch[B]['D-09']['liquid_moment_1g_Nm'] - 1), 0)} % 증가). "
      f"**권고: R60 유지** (5장).")
    A(f"6. **윙팁 핀**: 높이 {f(1e3 * fin['fin_height_m'], 0)} mm 두 장으로 방향 안정성 C_nβ = {f(fin['Cn_beta_cg'], 3)}/rad (목표 {f(dirn['target'], 2)}). "
      f"**엘레본 역요(adverse yaw) 부호 불일치는 해결**했습니다: 자체 격자법이 옳고, 부호는 양력계수에 따라 바뀝니다 (8장).")
    A(f"7. **고장 시나리오(S8–S11)는 모두 엘레본으로 회복**됩니다. 가장 큰 고도 손실은 {f(max(s8['summary']['altitude_loss_max_m'], s9['summary']['A']['altitude_loss_max_m']))} m입니다. "
      f"다만 롤 셀 누수는 작업지시서의 가드만으로는 늦게 잡히므로 **'롤 포화 가드'를 추가로 제안**합니다(승인 필요, 12장).")
    A(f"8. **살포(R-04)는 합격**이지만, 액체 모드 최저 고도 {f(h_liq, 0)} m에서 뿌린 물은 옆바람 2 m/s에서 "
      f"{f(fp[(h_liq, 2.0, 200.0)]['drift_m'], 0)} m(200 µm 물방울) 떠내려갑니다. **실제 살포는 저고도 ELEVON 모드 패스**로 하는 운용을 제안합니다 (11장).")
    A("9. 작업지시서와 달라진 점 전체는 13장, 비행 전에 실물로 재야 하는 값은 14장, **결정이 필요한 사항은 16장**에 있습니다.")
    A("")

    # ------------------------------------------------------------------ 2. Gate-1 conditions
    A("## 2. Gate 1 조건 처리 결과")
    A("")
    A(table(["조건", "처리 내용", "위치"], [
        ["1. 기준안 갱신, 배관 액체 항목", f"YAML을 R60(롤 {f(1e6 * float(c0['roll_loop']['displaced_volume_m3']), 0)} mL, 피치 {f(1e6 * float(c0['pitch_loop']['displaced_volume_m3']), 0)} mL, "
         f"기준 정적여유 {f(100 * s0[B]['balance']['static_margin_target'])} %)으로 갱신. 질량 예산에 '배관을 채우는 액체' 항목을 고정으로 추가", "6장, [YAML]"],
        ["2. R80 비교안", "내경 6 mm 직선 배관, 살포 용량 축소 규칙으로 구성. S2·S3·S5·S12를 두 구성 모두 수행", "5장"],
        ["3. 바퀴 이륙, S14", "삼륜식(앞바퀴 조향) + 꼬리 범퍼. 질량·항력을 모델에 반영, S14 추가. 여유 50 g 규칙 만족", "6장, 7장"],
        ["4. 윙렛/핀, 역요 부호", "핀 크기 결정 근거와 목표값 명시, 지상 간격 확인, 역요 부호 해결(스트립 이론 수계산 포함)", "8장"],
        ["5. 속도", f"몬테카를로로 기준 속도 {f(v_ref)} m/s 선정, 실속 수치를 트림 C_Lmax 기준으로 통일, C_Lmax ±10 %를 S12에 포함. MH45 극곡선은 미검증으로 유지", "4장, 9장"],
        ["6. 트림 고정 점검", f"LIQUID_FULL 진입 때 예측 트림과 비교, 허용오차 {f(tc['tolerance_deg'], 2)}° 밖이면 진입 거부", "9.3절"],
        ["7. 살포 백 위치", f"±{f(bag_tol, 0)} mm를 CAD 요구조건으로 기록(Phase 4), ±{f(bag_rob, 0)} mm는 S12 견고성 점검으로 유지", "4.4절, 미결 항목"],
        ["8. 부품", "Variant B는 Gate 1 기록으로만 유지. 부품은 필요 사양으로 정리. FC 보드는 판매점들이 단종으로 표시 → 후보와 핀 차이를 미결 항목에 기록", "17장, 미결 항목"],
        ["9. 3D 프린터", f"`printer.build_volume_mm` = {'×'.join(f(x, 0) for x in c0['printer']['build_volume_mm'])} (보수적 기본값). 부품 분할은 Phase 4", "[YAML]"],
        ["10. 저장소", "`lcg1/` 안에 README·requirements·테스트를 모두 두어 독립 실행 가능. PR 없음", "README"],
        ["11. Gate 2 보고서", "(a) 5장, (b) 6장, (c) 13장, (d) 14장", "이 문서"],
    ]))
    A("")

    # ------------------------------------------------------------------ 3. requirement table
    A("## 3. 요구조건 합격/불합격 표")
    A("")
    A(f"'지정 시나리오'는 공칭 기체로 정해진 경우를 날린 결과이고, '몬테카를로'는 불확실성을 흔든 {n_mc}기의 합격률(괄호 안은 95 % 신뢰 하한)입니다. "
      f"액체 모드 속도 범위는 {f(lo_v)}–{f(hi_v)} m/s입니다.")
    A("")
    rows = []

    def mc(rid, idx=0):
        r = rate_row(B, rid, idx)
        return f"{f(r['rate_pct'])} % ({f(r['lower_95_pct'])} %), {r['runs']}회"

    rows.append(["R-01 " + REQ_KO["R-01"], f"오버슈트 ≤ {f(100 * r1['overshoot_max'], 0)} %, 정착 ≤ {f(r1['settle_time_s'], 0)} s",
                 f"오버슈트 최대 {f(l2[B]['overshoot'])} %, 정착 최대 {f(l2[B]['settle'], 2)} s", mc("R-01"), ok(s2[B]["passed"]), "S2, S12"])
    rows.append(["R-02 " + REQ_KO["R-02"], f"뱅크 오차 ≤ ±{f(r2['tolerance_deg'], 0)}°",
                 f"포착 3 s 뒤 최대 {f(s3[B]['stats']['bank_err_settled_max'])}°, 가드 작동 {s3[B]['stats']['trips']}회", mc("R-02"), ok(s3[B]["requirements"]["R-02"]), "S3, S12"])
    rows.append(["R-03 " + REQ_KO["R-03"], f"속도 ±{f(r3['airspeed_tol'])} m/s, 고도 ±{f(r3['altitude_tol_m'], 0)} m",
                 f"속도 오차 최대 {f(s3[B]['stats']['v_err_max'], 2)} m/s, 고도 오차 최대 {f(s3[B]['stats']['h_err_max'])} m", mc("R-03"), ok(s3[B]["requirements"]["R-03"]), "S3, S12"])
    rows.append(["R-04 " + REQ_KO["R-04"], f"고도 편차 ≤ {f(r4['altitude_tol_m'], 0)} m, 가드 작동 없음",
                 f"직선 최대 {f(s6_alt, 2)} m, 선회 최대 {f(s7_alt, 2)} m", mc("R-04"), ok(s6["passed"] and s7["passed"]), "S6, S7, S12"])
    rows.append(["R-05 " + REQ_KO["R-05"], f"정적여유 {f(100 * r5['sm_min'], 0)}–{f(100 * r5['sm_max'], 0)} % MAC",
                 f"{f(100 * r05_b[0.0]['sm_min'], 2)}–{f(100 * r05_b[0.0]['sm_max'], 2)} % (백 ±{f(bag_tol, 0)} mm: "
                 f"{f(100 * r05_b[bag_tol]['sm_min'], 2)}–{f(100 * r05_b[bag_tol]['sm_max'], 2)} %)",
                 f"제작 그대로 {f(r5_built['rate_pct'])} %, 중립점 실측 후 {f(r5_meas['rate_pct'])} %", ok(s1[B]["requirements"]["R-05"]) + " (공칭) — 4.3절 주의", "S1, S12"])
    rows.append(["R-06 " + REQ_KO["R-06"], f"회복 가능, 고도 손실 정량화 (판정 기준 추정: ≤ {f(r6['altitude_loss_max_m'], 0)} m, ≤ {f(r6['recover_time_s'], 0)} s)",
                 f"고도 손실 최대 {f(max(s8['summary']['altitude_loss_max_m'], s9['summary']['A']['altitude_loss_max_m']))} m (12장)", mc("R-06"),
                 ok(all(x["passed"] for x in (s8, s9, s10, s11))), "S8–S11, S12"])
    rows.append(["R-07 " + REQ_KO["R-07"], f"≤ {f(r7['revert_time_s'])} s, 피스톤 최대 속도로 중립 복귀",
                 f"엘레본 인계 최대 {f(hb_max, 2)} s, 피스톤 중립 복귀 ≤ {f(mx(s11['guards'], 'piston_recentre_time_s'), 2)} s", mc("R-07"), ok(s11["requirements"]["R-07"]), "S11, S12"])
    rows.append(["R-08 " + REQ_KO["R-08"], f"≤ {f(cap_g, 0)} g, 권한비 ≥ {f(c0['limits']['elevon_to_liquid_ratio_min'], 0)}",
                 f"{f(1e3 * mass[B]['mass_full_kg'], 0)} g (여유 {f(margin_b)} g), D-09 권한비 {f(ch[B]['D-09']['ratio_1g'])} (하중배수 {f(ch[B]['D-09']['n_max'], 2)}에서 {f(ch[B]['D-09']['ratio_at_n_max'])})",
                 mc("R-08") + " (질량)", ok(mass[B]["pass"] and ch[B]["D-09"]["pass"]), "S0, S12"])
    rows.append(["R-09 " + REQ_KO["R-09"], f"{f(req['R-09']['attitude_deg'], 0)}° 자세까지", "Phase 4 CAD 점검", "—", "미검증 (Phase 4)", "—"])
    A(table(["요구조건", "기준", "지정 시나리오 결과", "몬테카를로 합격률", "판정", "출처"], rows))
    A("")
    A(f"- 몬테카를로의 합격률은 LIQUID_FULL에 실제로 진입한 비행만 셉니다. 트림 점검(조건 6)이 진입을 거부한 비행은 선회 배치에서 {refused_turn}회, "
      f"무풍 뱅크 스텝 배치에서 {refused_step}회였습니다 ({n_mc}회 중). 거부된 기체는 LIQUID_ROLL에 머무르며, 이는 실패가 아니라 점검이 의도대로 작동한 것입니다 (9.3절).")
    A("- R-06의 판정 기준(고도 손실, 회복 시간)은 작업지시서에 수치가 없어 수석 엔지니어가 정한 추정 기준입니다 [YAML `requirements.R-06`].")
    A("- 요구조건과 시나리오·테스트의 연결은 `docs/verification_matrix.md`에 있습니다.")
    A("")

    # ------------------------------------------------------------------ 4. Monte Carlo
    A("## 4. 몬테카를로 (S12)")
    A("")
    A("### 4.1 무엇을 흔들었나")
    A("")
    A(f"한 번에 {n_mc}기의 '서로 조금씩 다른 기체'를 만들어 같은 비행을 시킵니다. 흔든 범위(모두 균등분포, 추정값) [YAML `monte_carlo`]:")
    A("")
    A(table(["항목", "범위"], [
        ["질량 (모델에 없는 추가 질량)", f"±{f(1e3 * float(mcfg['mass_kg']), 0)} g"],
        ["CG 앞뒤 / 좌우", f"±{f(1e3 * float(mcfg['cg_x_m']), 0)} mm / ±{f(1e3 * float(mcfg['cg_y_m']), 0)} mm"],
        ["중립점 위치", f"±{f(1e3 * float(mcfg['x_np_m']), 0)} mm"],
        ["공력 미계수 각각", f"±{f(100 * float(mcfg['derivative_fraction']), 0)} %"],
        ["엘레본 역요 미계수 배율", f"{mcfg['cn_delta_a_scale'][0]} ~ {mcfg['cn_delta_a_scale'][1]} (부호 반전 포함)"],
        ["방향 안정성 C_nβ 배율", f"{mcfg['cn_beta_scale'][0]} ~ {mcfg['cn_beta_scale'][1]}"],
        ["익형 모멘트계수 (MH45)", f"{mcfg['cm_c4_range'][0]} ~ {mcfg['cm_c4_range'][1]}"],
        ["최대양력계수 C_Lmax", f"±{f(100 * float(mcfg['cl_max_fraction']), 0)} % (Gate 1 조건 5)"],
        ["추력 / 항력 C_D0", f"±{f(100 * float(mcfg['thrust_fraction']), 0)} % / ±{f(100 * float(mcfg['cd0_fraction']), 0)} %"],
        ["액체 서보 속도 / 씰 마찰", f"±{f(100 * float(mcfg['actuator_speed_fraction']), 0)} % / ±{f(100 * float(mcfg['friction_fraction']), 0)} %"],
        ["살포 백 위치 (앞뒤, 좌우)", f"±{f(bag_tol, 0)} mm (견고성 점검: ±{f(bag_rob, 0)} mm)"],
        ["펌프 유량 보정 오차", f"±{f(100 * float(c0['spray']['logic']['pump_calibration_error']), 0)} %"],
        ["난류 세기 배율", f"{mcfg['turbulence_sigma_scale'][0]} ~ {mcfg['turbulence_sigma_scale'][1]} × σ_w {f(fl['turbulence_sigma_w'])} m/s"],
    ]))
    A("")
    A("### 4.2 기준 속도 선정 (Gate 1 조건 5)")
    A("")
    lim = 100 * float(fl["guard_trip_rate_max"])
    A(f"후보 속도마다 R-02/R-03 선회를 (a) 속도 범위 안에서 무작위 속도로, (b) 모든 비행을 범위의 **하한 속도**로 날려 저속 가드(대기속도 < 1.25 × 실속) 작동률을 셌습니다. "
      f"시험마다 {int(mcfg['n_selection_runs'])}기입니다 [S12 `v_ref_selection.csv`].")
    A("")
    A(table(["기준 속도 [m/s]", "속도 범위 [m/s]", "(a) 가드 작동", "(a) 95 % 상한", "(b) 가드 작동", "(b) 95 % 상한", "R-03 허용폭과 가드 사이 간격 [m/s]", "R-02 / R-03 합격률", "선정"],
            [[f(r["v_ref_mps"]), r["speed_range_mps"], f"{r['range_airspeed_trips']} / {r['range_runs']}", f"{f(r['range_upper_95_pct'], 2)} %",
              f"{r['edge_airspeed_trips']} / {r['edge_runs']}", f"{f(r['edge_upper_95_pct'], 2)} %", f"{float(r['R03_band_above_guard_mps']):+.2f}",
              f"{f(r['R-02_pass_pct'])} / {f(r['R-03_pass_pct'])} %", "**선정**" if r["selected"] else ("가능" if r["qualifies"] else "제외")] for r in s12[B]["selection"]]))
    A("")
    mc_only = jload("s12_monte_carlo", B, "selection.json")["lowest_by_monte_carlo_alone"]
    A(f"- 선정 규칙: ① 가드 작동률의 95 % 신뢰 상한이 (a)(b) 모두 {f(lim, 0)} % 미만이고, ② 속도 범위 하한에서 R-03 허용오차(−{f(r3['airspeed_tol'])} m/s)만큼 느려져도 "
      f"가드 속도보다 빠른 후보 중 가장 낮은 속도. → **{f(v_ref)} m/s**.")
    A(f"- **몬테카를로(①)만 보면 {f(mc_only)} m/s도 통과합니다.** 그러나 {f(mc_only)} m/s에서는 하한 속도로 날 때 R-03이 허용하는 속도 오차 안에서 가드가 먼저 작동할 수 있어"
      f"(표의 간격이 음수), 두 요구조건이 서로 모순됩니다. ②는 이를 막기 위해 수석 엔지니어가 추가한 일관성 조건이며 [YAML `flight.v_ref_needs_r03_band_above_guard`], "
      f"원하시면 끌 수 있습니다 (16장 질문 7).")
    A(f"- 이에 따라 R-01~R-03의 속도 범위를 작업지시서의 16–18 m/s에서 **{f(lo_v)}–{f(hi_v)} m/s**로 바꿨습니다.")
    A("- 표의 분모는 LIQUID_FULL에 진입한 비행 수입니다(나머지는 트림 점검이 진입을 거부, 9.3절).")
    A("")
    A("### 4.3 요구조건별 합격률")
    A("")
    A(table(["요구조건", "비행 내용", "진입한 비행", "합격", "합격률", "95 % 하한", "진입 거부"],
            [[r["requirement"], {"bank step, still air": "무풍 뱅크 스텝 (속도·방향·살포 잔량 무작위)", "360 deg turn, turbulence": "난류 속 360° 선회 (속도·방향 무작위)",
                                 "whole tank sprayed, turbulence": "난류 속 탱크 전체 살포 (절반 직선, 절반 선회)",
                                 "static margin window and lateral balance, all corners; as built": "정적여유·횡방향 균형, 모든 모서리 — 제작 그대로",
                                 "same, after the neutral-point flight test": "같은 점검 — 중립점 비행시험 뒤",
                                 "one random failure per run": "비행마다 무작위 고장 1개 (난류 속)",
                                 "failure runs in which a guard tripped or the script stopped": "위 고장 비행 중 가드가 작동했거나 스크립트가 멈춘 경우",
                                 "full-tank mass <= cap (mass uncertainty included)": "탱크 가득 질량 ≤ 상한 (질량 불확실성 포함)"}.get(r["batch"], r["batch"]),
              r["runs"], r["passes"], f"{f(r['rate_pct'])} %", f"{f(r['lower_95_pct'])} %", r["not_entered"] if r["requirement"] not in ("R-05", "R-08", "R-07") else "—"]
             for r in s12[B]["rates"]]))
    A("")
    A(f"- **R-05에 대하여.** 공칭 설계의 정적여유 범위는 {f(100 * r05_b[0.0]['sm_min'], 2)}–{f(100 * r05_b[0.0]['sm_max'], 2)} %로, 허용 범위 양쪽에 {f(sm_room, 2)} % MAC(약 {f(sm_room / 100 * mac_mm, 1)} mm)의 여유가 있습니다 [S1]. "
      f"그런데 중립점 ±{f(1e3 * float(mcfg['x_np_m']), 0)} mm와 CG ±{f(1e3 * float(mcfg['cg_x_m']), 0)} mm의 불확실성(추정)을 합치면 이 여유보다 큽니다. "
      "기계적 엔드스톱(D-04)은 피치 루프가 CG를 옮기는 **폭**을 제한할 뿐, 그 폭이 놓인 **위치**의 불확실성은 없애지 못합니다.")
    A(f"- 해결 방법(시험 절차): ELEVON 모드에서 피치 피스톤을 두세 위치에 고정하고 속도별 트림 엘레본 각을 재면 중립점을 구할 수 있습니다(이 기체는 비행 중에 CG를 옮길 수 있어 "
      f"착륙 없이 가능). 그 결과로 배터리 위치를 다시 맞춥니다. 측정 뒤 정확도를 CG ±{f(1e3 * float(mcfg['after_np_measurement']['cg_x_m']), 0)} mm, "
      f"중립점 ±{f(1e3 * float(mcfg['after_np_measurement']['x_np_m']), 0)} mm로 가정하면(추정) 합격률은 {f(r5_meas['rate_pct'])} %입니다. 14장 측정 목록에 넣었습니다.")
    A("- 피치 루프 행정을 줄여 여유를 키우는 방법도 있지만, 선회·살포 중에 피치 피스톤이 행정의 "
      f"{f(100 * max(s3[B]['stats']['xp_max'], mx(s7_in, 'pitch_piston_max')), 0)} %까지 쓰이므로 [S3, S7] 권하지 않습니다.")
    A("")
    A("![몬테카를로 분포](../results/s12_monte_carlo/monte_carlo.png)")
    A("")
    A(f"### 4.4 견고성 점검: 살포 백이 ±{f(bag_rob, 0)} mm 어긋난 경우 (Gate 1 조건 7)")
    A("")
    A(table(["요구조건", "진입한 비행", "합격률", "95 % 하한", "진입 거부"],
            [[r["requirement"], r["runs"], f"{f(r['rate_pct'])} %", f"{f(r['lower_95_pct'])} %", r["not_entered"] if r["requirement"] != "R-05" else "—"] for r in s12[B]["robust"]]))
    A("")
    A(f"- 비행 성능(R-02~R-04)은 거의 변하지 않습니다. 달라지는 것은 **진입 거부 횟수**입니다: 백이 많이 어긋난 기체는 트림 점검에 걸려 LIQUID_FULL에 들어가지 못합니다. "
      f"공칭 기체의 정적여유 범위는 백 ±{f(bag_rob, 0)} mm에서도 {f(100 * r05_b[bag_rob]['sm_min'], 2)}–{f(100 * r05_b[bag_rob]['sm_max'], 2)} %로 허용 범위 안입니다 [S1].")
    A("")
    A("### 4.5 무작위 고장 배치 (R-06, R-07)")
    A("")
    A(table(["고장", "비행 수", "R-06 합격", "작동한 가드", "고도 손실 중앙값 / 최대 [m]", "최대 뱅크 [°]", "R-07 (인계 ≤ 0.3 s)"],
            [[FAIL_KO.get(r["failure"], r["failure"]), r["runs"], r["R-06_pass"], ", ".join(GUARD_KO.get(g.strip(), g.strip()) for g in r["guards_seen"].split(",")),
              f"{f(r['altitude_loss_p50_m'])} / {f(r['altitude_loss_max_m'])}", f(r["bank_max_deg"]), "해당 없음" if r["R-07_pass"].startswith("0/0") else r["R-07_pass"]] for r in s12[B]["failures"]]))
    A("")
    A("- R-07 열은 가드가 작동했거나 스크립트가 멈춘 비행만 셉니다('해당 없음' = 그런 비행이 없음).")
    A("- 난류 속이므로 '회복된 상태'의 판정 폭을 S8–S11보다 넓게 잡았습니다(명령 뱅크 ±10°, 수직속도 ±3 m/s). 누수율은 요구조건 상한의 20–100 % 범위에서 무작위입니다.")
    A("- 피치 셀 누수, 공기 유입, 펌프 고착은 어떤 가드도 작동시키지 않습니다. 기체는 액체 모드로 계속 날며, 피치 셀 누수의 경우 피치 피스톤이 끝에 붙은 채 "
      "명령 속도에서 1 m/s 안팎 벗어난 속도로 납니다(저속 가드가 마지막 방어선). 조종사에게 알림이 가지 않는다는 점이 약점입니다 (16장 질문 1).")
    A("")
    A("### 4.6 요구조건을 만족하지 못한 비행")
    A("")
    if failing and failing[0]["batch"] != "none":
        A(table(["배치", "번호", "내용 (영문 원자료)"], [[{"turn": "선회", "bank step": "뱅크 스텝", "spray": "살포", "failure": "고장"}.get(r["batch"], r["batch"]), r["run"], r["what"]] for r in failing]))
    else:
        A("없음.")
    A("")
    A("### 4.7 결과를 좌우하는 요인 (순위상관, 0.15 이상만)")
    A("")
    sens_ko = {"turn: airspeed error": "선회 속도 오차", "turn: bank error after 3 s": "선회 뱅크 오차", "turn: altitude error": "선회 고도 오차",
               "step: settling time": "뱅크 스텝 정착 시간", "spray: altitude deviation": "살포 중 고도 편차", "static margin, lowest corner": "최저 정적여유"}
    par_ko = {"sigma_scale": "난류 세기", "scale_Clp": "롤 감쇠 C_lp", "scale_Cnb": "방향 안정성 C_nβ", "scale_Cnp": "C_np", "xnp_shift": "중립점 위치",
              "cg_dx": "CG 앞뒤 위치", "scale_CLa": "양력기울기", "scale_Clb": "C_lβ"}
    A(table(["결과", "요인", "순위상관"], [[sens_ko.get(r["output"], r["output"]), par_ko.get(r["parameter"], r["parameter"]), f"{float(r['rank_correlation']):+.2f}"] for r in sens]))
    A("")
    A("- 난류 세기가 비행 오차를, 롤 감쇠 미계수가 뱅크 응답 속도를, 중립점 위치가 정적여유를 좌우합니다. 뒤의 두 가지는 시험비행에서 잴 수 있습니다 (14장).")
    A("")

    # ------------------------------------------------------------------ 5. R60 vs R80
    A("## 5. R60과 R80 비교 (Gate 1 조건 2)")
    A("")
    A(f"R80은 롤 루프 이동 부피만 80 mL로 키운 비교안입니다. 두 구성 모두 내경 {f(1e3 * float(c0['roll_loop']['lines']['id_m']), 0)} mm 배관을 가장 짧은 경로"
      f"(한쪽 {f(float(sv(B, 'Roll line length')['recomputed']), 2)} m)로 쓰고, 살포 용량은 '착륙장치 포함 여유 {f(need_g, 0)} g' 규칙으로 정했습니다. "
      f"R80은 하한 {f(1e6 * float(c0['spray']['tank_min_m3']), 0)} mL까지 줄여도 그 규칙을 채우지 못합니다.")
    A("")

    def row(label, fn, src):
        return [label, fn(B), fn(R), src]

    cmp_rows = [
        row("롤 루프 이동 부피", lambda v: f"{f(1e6 * float(cfg[v]['roll_loop']['displaced_volume_m3']), 0)} mL", "YAML"),
        row("살포 탱크 용량", lambda v: f"{f(tank[v], 0)} mL", "S0"),
        row("이륙 질량 (탱크 가득, 착륙장치 포함)", lambda v: f"{f(1e3 * mass[v]['mass_full_kg'], 1)} g", "S0"),
        row(f"상한 {f(cap_g, 0)} g까지 여유", lambda v: f"{1e3 * mass[v]['margin_kg']:+.1f} g", "S0"),
        row("상한 이내 (조건 2의 자격)", lambda v: ok(mass[v]["pass"]), "S0"),
        row(f"여유 {f(need_g, 0)} g 규칙 (조건 3)", lambda v: ok(mass[v]["pass_margin_rule"]), "S0"),
        row(f"식별된 질량 위험 {f(risk_g, 0)} g 반영 시", lambda v: ok(mass[v]["pass_with_risk"]), "S0"),
        row("롤 서보 등급 (일반 등급, 추정 사양)", lambda v: f"`{cfg[v]['roll_loop']['servo']['class']}`", "YAML"),
        row("롤 끝↔끝 이동 시간", lambda v: f"{f(float(sv(v, 'Full-travel time')['recomputed']), 2)} s", "S0"),
        row("롤 배관 흡입측 최저 절대압", lambda v: f"{f(float(sv(v, 'Suction-side minimum')['recomputed']), 0)} kPa", "S0"),
        row("최대 액체 롤 모멘트", lambda v: f"{f(ch[v]['D-09']['liquid_moment_1g_Nm'], 3)} N·m", "S0"),
        row("정상 롤 각속도 (16 m/s)", lambda v: f"{f(float(sv(v, 'Steady liquid roll rate')['recomputed']))} °/s", "S0"),
        row("D-09 권한비 (1 g / 최대 하중배수)", lambda v: f"{f(ch[v]['D-09']['ratio_1g'])} / {f(ch[v]['D-09']['ratio_at_n_max'])}", "S0"),
        row("실속 속도 (탱크 가득) / 가드 속도", lambda v: f"{f(st[v]['v_stall_full'], 2)} / {f(st[v]['v_guard'], 2)} m/s", "S0"),
        row("R-05 정적여유 범위 (공칭)", lambda v: f"{f(100 * s1[v]['r05']['cases'][0]['sm_min'], 2)}–{f(100 * s1[v]['r05']['cases'][0]['sm_max'], 2)} %", "S1"),
        row("**S2** 25° 포착: 오버슈트 최대", lambda v: f"{f(l2[v]['overshoot'])} %", "S2"),
        row("**S2** 정착 시간 최대 (엘레본 모드 참고값)", lambda v: f"{f(l2[v]['settle'], 2)} s ({f(l2[v]['elevon_settle'], 2)} s)", "S2"),
        row("**S2** 최대 롤 각속도", lambda v: f"{f(l2[v]['rate'])} °/s", "S2"),
        row("**S3** 선회 뱅크 오차 최대 (포착 3 s 뒤)", lambda v: f"{f(s3[v]['stats']['bank_err_settled_max'])}°", "S3"),
        row("**S3** 속도 / 고도 오차 최대", lambda v: f"{f(s3[v]['stats']['v_err_max'], 2)} m/s / {f(s3[v]['stats']['h_err_max'])} m", "S3"),
        row("**S3** 롤 피스톤 최대 사용량", lambda v: f"{f(100 * s3[v]['stats']['xr_max'], 0)} %", "S3"),
        row("**S3** R-02 / R-03 합격률", lambda v: f"{f(100 * s3[v]['stats']['rate_R02'], 0)} / {f(100 * s3[v]['stats']['rate_R03'], 0)} %", "S3"),
    ]
    for sg in sigmas:
        cmp_rows.append(row(f"**S5** 난류 σ_w {f(sg)} m/s 직선비행 뱅크 r.m.s. (엘레본 모드)",
                            lambda v, sg=sg: f"{f(s5_row(v, sg, 'LIQUID_FULL')['bank_rms_deg'], 2)}° ({f(s5_row(v, sg, 'ELEVON')['bank_rms_deg'], 2)}°)", "S5"))
    cmp_rows += [
        row(f"**S5** 난류 σ_w {f(sigmas[-1])} m/s에서 롤 피스톤 포화 시간", lambda v: f"{f(s5_row(v, sigmas[-1], 'LIQUID_FULL')['roll_piston_saturated_pct'])} %", "S5"),
        row("**S5** 롤 서보 평균 전류 (약한 난류)", lambda v: f"{f(s5_row(v, sigmas[0], 'LIQUID_FULL')['roll_servo_current_mean_A'], 2)} A", "S5"),
        row("**S5** 옆바람 돌풍 3 m/s: 뱅크 최대", lambda v: f"{f(s5_gust(v, 'side gust 3 m/s', 'LIQUID_FULL')['bank_peak_deg'])}°", "S5"),
        row("**S12** 선정된 기준 속도", lambda v: f"{f(sel(v)['v_ref_mps'])} m/s", "S12"),
    ]
    for rid in ("R-01", "R-02", "R-03", "R-04", "R-06", "R-07"):
        cmp_rows.append(row(f"**S12** {rid} 합격률 (95 % 하한)", lambda v, rid=rid: f"{f(rate_row(v, rid)['rate_pct'])} % ({f(rate_row(v, rid)['lower_95_pct'])} %)", "S12"))
    cmp_rows.append(row("**S12** R-05 제작 그대로 / 중립점 실측 후", lambda v: f"{f(rate_row(v, 'R-05', 0)['rate_pct'])} / {f(rate_row(v, 'R-05', 1)['rate_pct'])} %", "S12"))
    cmp_rows.append(row("**S12** 질량 ≤ 상한 (질량 불확실성 포함)", lambda v: f"{f(rate_row(v, 'R-08')['rate_pct'])} %", "S12"))
    cmp_rows.append(row("**S12** LIQUID_FULL 진입 거부 (선회 배치)", lambda v: f"{rate_row(v, 'R-02')['not_entered']} / {n_mc}", "S12"))
    A(table(["항목", "R60 (기준안)", "R80 (비교안)", "출처"], cmp_rows))
    A("")
    gain = 100 * (ch[R]["D-09"]["liquid_moment_1g_Nm"] / ch[B]["D-09"]["liquid_moment_1g_Nm"] - 1)
    A(f"**읽는 법.** R80은 액체 롤 권한이 {f(gain, 0)} % 커져서 뱅크 포착이 빨라지고 난류 속 피스톤 포화가 줄어듭니다. 그러나 두 구성 모두 비행 요구조건을 넉넉히 만족하므로 "
      f"요구조건 관점의 이득은 작습니다. 반면 R80은 ① 상한까지 여유가 {f(margin_r)} g뿐이어서 몬테카를로의 질량 불확실성(±{f(1e3 * float(mcfg['mass_kg']), 0)} g)만으로 "
      f"{f(100 - rate_row(R, 'R-08')['rate_pct'], 0)} %의 기체가 상한을 넘고, ② 살포 용량이 {f(tank[R], 0)} mL로 줄며, ③ 더 큰 서보가 필요하고 서보 토크 여유 규칙"
      f"({f(c0['servo_model']['torque_margin'])}배)을 {f(cfg[R]['servo_model']['torque_margin'])}배로 낮춰야 구성됩니다.")
    A("")
    A(f"**판정.** R80은 '착륙장치 포함 상한 이내'라는 조건 2의 자격은 충족하지만(여유 {f(margin_r)} g), 조건 3의 여유 {f(need_g, 0)} g 규칙은 충족하지 못합니다. "
      f"착륙장치({f(gear_g)} g)를 빼고 번지 발사 + 동체 착륙으로 가면 여유가 약 {f(margin_r + gear_g, 0)} g으로 늘지만(스키드 질량 제외), 바퀴 이륙 결정과 맞지 않습니다. **R60 유지를 권합니다.**")
    A("")
    A("![R60 뱅크 스텝](../results/s02_bank_step/bank_step.png)")
    A("")

    # ------------------------------------------------------------------ 6. mass budget
    A("## 6. 질량 예산 — 착륙장치 포함 (Gate 1 조건 1, 3)")
    A("")
    brow = []
    for item, ko in BUDGET_KO.items():
        if item not in bud[B]:
            continue
        b_, r_ = bud[B][item], bud[R][item]
        note = "작업지시서 예산에 없던 항목" if "not in the work-order" in b_["note"] else ""
        if item == "spray_water":
            note = f"작업지시서는 150 mL 기준. R60 {f(tank[B], 0)} mL, R80 {f(tank[R], 0)} mL"
        brow.append([ko, f(b_["work_order_g"], 0), f(b_["recomputed_g"], 1), f(r_["recomputed_g"], 1), note])
    A(table(["항목", "작업지시서 [g]", "R60 [g]", "R80 [g]", "비고"], brow))
    A("")
    A(f"- 상한 {f(cap_g, 0)} g 대비 여유: R60 **{margin_b:+.1f} g**, R80 {margin_r:+.1f} g. 법적 등급 한계 {f(1e3 * float(c0['limits']['legal_class_kg']), 0)} g보다는 둘 다 가볍습니다 [S0].")
    A(f"- **살포 용량 규칙** (조건 3 '초과분은 살포량에서 먼저 회수'): 살포수를 뺀 질량이 {f(1e3 * ch[B]['spray_capacity']['dry_mass_kg'], 1)} g이므로, 상한 {f(cap_g, 0)} g에서 여유 {f(need_g, 0)} g을 남기면 "
      f"물을 {f(1e3 * ch[B]['spray_capacity']['room_kg'], 0)} g까지 실을 수 있습니다. {f(1e6 * float(c0['spray']['tank_step_m3']), 0)} mL 단위로 내려 **{f(tank[B], 0)} mL**로 정했습니다. 작업지시서의 탱크 200 mL / 공칭 150 mL에서 줄어든 값입니다 [S0].")
    A(f"- **식별된 질량 증가 위험 {f(risk_g, 0)} g**(모터+프로펠러, 롤 유닛)은 예산에 넣지 않고 따로 추적합니다. 모두 현실이 되어도 R60은 상한 안이지만(여유 {f(margin_b - risk_g, 0)} g), "
      f"**{f(need_g, 0)} g 여유 규칙은 지키지 못합니다**: 살포 용량을 하한 {f(1e6 * float(c0['spray']['tank_min_m3']), 0)} mL까지 줄여도 여유가 {f(margin_min_risk, 0)} g입니다. "
      "따라서 '착륙장치가 규칙 안에 들어간다'는 결론은 모터와 롤 유닛을 예산 질량 안에서 구한다는 전제에 달려 있습니다. 제품을 고른 뒤 실제 질량으로 다시 확인하고, "
      "지키지 못하면 번지 발사 + 동체 착륙(대안)으로 돌아가거나 다른 질량을 줄여야 합니다.")
    A(f"- 작업지시서 대비 늘어난 항목: 착륙장치 {f(gear_g)} g, 윙팁 핀 {f(float(bud[B]['tip_fins']['recomputed_g']))} g, 모터+프로펠러 +{f(float(bud[B]['motor_prop']['recomputed_g']) - float(bud[B]['motor_prop']['work_order_g']), 0)} g"
      f"(작업지시서의 75 g은 모터만의 질량으로 보고 프로펠러·마운트를 더함, 추정), 대기속도 센서 +{f(float(bud[B]['avionics']['recomputed_g']) - float(bud[B]['avionics']['work_order_g']), 0)} g(가드와 R-03에 필요), "
      f"배관을 채우는 액체 {f(float(bud[B]['line_fill_liquid']['recomputed_g']))} g.")
    A(f"- 참고: 작업지시서 §3 구성 그대로(롤 100 mL, 탱크 200 mL, 착륙장치·핀 없음)는 {f(1e3 * wo['checks']['R-08_mass']['mass_full_kg'], 0)} g으로 상한을 넘습니다 — Gate 1의 결론 [S0 `__wo_baseline`].")
    A("")
    A("![질량 예산](../results/s00_sizing/mass_budget.png)")
    A("")

    # ------------------------------------------------------------------ 7. gear / S14
    A("## 7. 착륙장치와 이착륙 (S14, Gate 1 조건 3)")
    A("")
    A("### 7.1 제안하는 배치: 가장 가벼운 삼륜식")
    A("")
    mg, ng = lg["main"], lg["nose"]
    A(table(["항목", "값", "근거"], [
        ["형식", "삼륜식(tricycle): 주 바퀴 2개 + 조향 앞바퀴 1개 + 꼬리 범퍼", "후방 푸셔 프로펠러를 지면에서 보호하고, 러더 없이 지상 방향 조종 가능"],
        ["주 바퀴", f"지름 {f(1e3 * mg['wheel_diameter_m'], 0)} mm, 좌우 간격 {f(1e3 * mg['track_m'], 0)} mm, 스프링강 와이어 {f(1e3 * mg['wire_diameter_m'], 0)} mm", "추정 치수 [YAML]"],
        ["앞바퀴", f"지름 {f(1e3 * ng['wheel_diameter_m'], 0)} mm, 조향 ±{f(ng['steer_max_deg'], 0)}°, 초소형 서보 {f(1e3 * ng['steering_servo_mass_kg'], 0)} g", "지상 방향 조종. 조종기 4번 채널(작업지시서 §6.6의 예비 채널) 사용"],
        ["질량 / 항력", f"{f(gear_g)} g / C_D0 +{f(gear['drag_cd0'], 4)}", "모델에 반영 [S0]"],
        ["지상 받음각", f"{f(gear['ground_incidence_deg'])}°", ""],
        ["프로펠러 지면 간격", f"정지 {f(1e3 * gear['prop_clearance_static_m'], 0)} mm, 범퍼가 닿는 자세({f(gear['bumper_attitude_deg'])}°)에서 {f(1e3 * gear['prop_clearance_at_bumper_m'])} mm", "범퍼가 프로펠러보다 먼저 닿음"],
        ["윙팁 핀 지면 간격", f"정지 {f(1e3 * gear['fin_clearance_static_m'], 0)} mm, 범퍼 자세에서 {f(1e3 * gear['fin_clearance_at_bumper_m'], 0)} mm; 핀이 닿는 롤 각 {f(gear['roll_to_fin_strike_at_bumper_deg'])}°", "조건 4의 지상 간격 확인"],
        ["뒤로 넘어짐 여유 / 앞바퀴 하중", f"{f(gear['tipback_margin_deg'])}° / {f(100 * gear['nose_load_fraction_aft_cg'])}–{f(100 * gear['nose_load_fraction_fwd_cg'])} %", "설계 규칙(추정) 만족"],
        ["옆으로 넘어짐 각", f"{f(gear['overturn_angle_deg'])}° (규칙 ≤ {f(lg['overturn_angle_max_deg'], 0)}°)", ""],
    ]))
    A("")
    t_full, t_empty, t_grass = to[("full tank", "paved")], to[("empty tank", "paved")], to[("full tank", "short_grass")]
    l_empty, l_full, l_grass = ld[("empty tank", "paved")], ld[("full tank", "paved")], ld[("empty tank", "short_grass")]
    l_xw = ld[("empty tank, 3 m/s cross wind from the left", "paved")]
    t_xw = to[("full tank, 3 m/s cross wind from the left", "paved")]
    A("### 7.2 이륙 활주와 기수 들기")
    A("")
    A(table(["경우", "활주 거리 [m]", "활주 시간 [s]", "이륙 속도 [m/s] (실속 대비)", "10 m 고도까지 [m]", "프로펠러 최소 간격 [mm]"],
            [[k, f(r["ground_run_m"], 0), f(r["ground_run_time_s"]), f"{f(r['lift_off_speed_mps'])} ({f(r['lift_off_speed_ratio'], 2)}배)", f(r["distance_to_10m_m"], 0), f(1e3 * float(r["prop_clearance_min_m"]), 0)]
             for k, r in (("탱크 가득, 포장", t_full), ("빈 탱크, 포장", t_empty), ("탱크 가득, 짧은 잔디", t_grass), ("탱크 가득, 포장, 옆바람 3 m/s", t_xw))]))
    A("")
    A(f"- **엘레본으로 기수를 드는 힘이 약합니다.** 무꼬리 날개는 엘레본의 모멘트 팔이 짧고, 주 바퀴가 CG 뒤에 있어 기수를 들려면 그만큼 큰 모멘트가 필요합니다. "
      f"조종간을 끝까지 당겨도 실속 속도의 {f(lg['v_rotate_ratio'], 2)}배에서는 기수가 바로 들리지 않고, 실제 이륙은 {f(t_full['lift_off_speed_ratio'], 2)}배에서 일어납니다.")
    A("- 엘레본 '올림' 한계각에 따른 차이(포장, 탱크 가득) [S14]: "
      + "; ".join(f"{f(r['elevon_up_throw_deg'], 0)}° → 활주 {f(r['ground_run_m'], 0)} m, 이륙 속도 {f(r['lift_off_speed_ratio'], 2)}배" for r in up_rows) + ".")
    A(f"- 그래서 **피치용 엘레본 올림각을 {f(up_now, 0)}°로 정했습니다** [YAML `wing.elevon.pitch_up_throw_deg`]. 롤용 ±{f(c0['wing']['elevon']['roll_throw_deg'], 0)}°와 합치면 "
      f"조종면 한계 {f(c0['wing']['elevon']['surface_limit_deg'], 0)}°를 넘으므로, 끝까지 당긴 상태에서는 롤 조종이 일부 제한됩니다(이륙 순간에만 해당). 큰 각도에서의 엘레본 효율은 "
      f"선형 모델보다 떨어질 수 있어 실측이 필요합니다 (14장).")
    A(f"- 옆바람 {f(lg['crosswind_check_mps'], 0)} m/s: 활주 중 옆으로 벗어난 거리 최대 {f(mx(s14['takeoff'], 'cross_track_max_m'), 2)} m, 앞바퀴 조향이 한계({f(ng['steer_max_deg'], 0)}°)까지 쓰입니다.")
    A("")
    A("### 7.3 착륙 활주")
    A("")
    A(table(["경우", "접지 속도 [m/s] (실속 대비)", "접지 침하율 [m/s]", "착륙장치 하중 (기체 무게 대비)", "활주 거리 [m]", "5 m/s까지 [m]"],
            [[k, f"{f(r['touchdown_speed_mps'])} ({f(r['touchdown_speed_ratio'], 2)}배)", f(r["sink_rate_at_touchdown_mps"], 2), f"{f(r['gear_load_max_over_weight'])}배", f(r["landing_roll_m"], 0), f(r["roll_to_5mps_m"], 0)]
             for k, r in (("빈 탱크, 포장", l_empty), ("탱크 가득, 포장", l_full), ("빈 탱크, 짧은 잔디", l_grass), ("빈 탱크, 포장, 옆바람 3 m/s", l_xw))]))
    A("")
    A(f"- **브레이크가 없어 포장면 활주가 깁니다** ({f(l_empty['landing_roll_m'], 0)} m). 구름 저항 계수는 추정값(포장 {lg['rolling_friction']['paved']}, 짧은 잔디 {lg['rolling_friction']['short_grass']})이라 "
      f"실측이 필요합니다. 짧은 잔디에서는 {f(l_grass['landing_roll_m'], 0)} m입니다.")
    A(f"- 러더가 없어 옆바람 {f(lg['crosswind_check_mps'], 0)} m/s에서는 약 {f(abs(float(l_xw['crab_at_touchdown_deg'])), 0)}° 비스듬한 자세(crab)로 접지합니다. 속도가 5 m/s 아래로 떨어지면 "
      f"앞바퀴 하중이 작아(정지 시 약 {f(100 * gear['nose_load_fraction_aft_cg'], 0)} %) 조향이 듣지 않고 기수가 바람 쪽으로 돌아갑니다(최대 {f(mx(s14['landing'], 'heading_dev_max_deg'), 0)}°). "
      "저속이라 위험은 작지만 옆바람이 있는 날의 운용 제한으로 기록합니다.")
    A("- 지면효과(ground effect)는 모델에 없습니다. 실제 이륙 거리는 조금 짧고 착륙 때는 더 뜨려는 경향이 있을 것입니다.")
    A("")
    A("![이륙](../results/s14_ground_roll/takeoff_paved.png)")
    A("")

    # ------------------------------------------------------------------ 8. fins / adverse yaw
    A("## 8. 윙팁 핀과 엘레본 역요 (S15, S16, Gate 1 조건 4)")
    A("")
    A("### 8.1 핀 크기를 정한 목표와 이유")
    A("")
    A(f"- **목표: CG 기준 방향 안정성 C_nβ ≥ {f(dirn['target'], 2)} /rad.** 이유는 세 가지입니다. ① 핀이 없으면 C_nβ = {f(fin0['Cn_beta_cg'], 3)}로 불안정합니다(포드가 "
      f"{f(dirn['Cnb_pod'], 3)}만큼 불안정 쪽으로 기여). ② 액체 조종은 롤 권한이 작아서, 옆미끄럼각이 {f(fin['beta_that_uses_all_roll_authority_deg'])}°만 생겨도 상반각 효과(C_lβ)가 "
      "액체 롤 권한 전부를 써 버립니다. 옆미끄럼을 빨리 없애는 것이 곧 롤 권한을 지키는 것입니다. ③ 핀·포드 기여는 추정이므로, 비관적으로 잡아도(핀 효율 낮게, 포드 영향 크게) "
      f"양수여야 합니다: 선택한 크기에서 비관적 값 {f(fin['Cn_beta_cg_pessimistic'], 3)}.")
    A(f"- **결과**: 높이 {f(1e3 * fin['fin_height_m'], 0)} mm(날개 위 {f(100 * float(c0['tip_fins']['fraction_above']), 0)} %, 아래 {f(100 - 100 * float(c0['tip_fins']['fraction_above']), 0)} %), "
      f"한 장 {f(fin['fin_area_each_cm2'], 0)} cm², 두 장 합계 {f(fin['fin_mass_total_g'])} g. C_nβ = {f(fin['Cn_beta_cg'], 3)} (날개 {f(dirn['Cnb_wing'], 3)}, 핀 {f(dirn['Cnb_fins'], 3)}, 포드 {f(dirn['Cnb_pod'], 3)}) [S0, S15].")
    A(f"- 옆바람 돌풍 3 m/s: 핀이 없으면 옆미끄럼각이 {f(fin0['side_gust_sideslip_peak_deg'], 0)}°, 뱅크가 {f(fin0['side_gust_bank_peak_deg'], 0)}°까지 커지고 "
      f"시험 비행 전체에서 가드가 {fin0['guard_trips']}회 작동합니다. 선택한 핀에서는 옆미끄럼각 {f(fin['side_gust_sideslip_peak_deg'])}°, 뱅크 {f(fin['side_gust_bank_peak_deg'])}°, 가드 작동 {fin['guard_trips']}회입니다. "
      f"최소 크기({f(1e3 * s15['pick']['minimum']['fin_height_m'], 0)} mm)로도 요구조건은 만족하지만 비관적 C_nβ가 음수({f(s15['pick']['minimum']['Cn_beta_cg_pessimistic'], 3)})라 택하지 않았습니다.")
    A(f"- 지상 간격: 범퍼 자세에서 핀 아래 끝과 지면 사이 {f(1e3 * gear['fin_clearance_at_bumper_m'], 0)} mm, 활주 중 최소 {f(1e3 * min(float(r['fin_clearance_min_m']) for r in s14['takeoff'] + s14['landing']), 0)} mm [S14].")
    A("")
    A("![핀 높이 스윕](../results/s15_fin_sizing/fin_sweep.png)")
    A("")
    A("### 8.2 엘레본 역요 부호 — 어느 계산이 옳은가")
    A("")
    A("Gate 1에서 두 공력 계산(AeroSandbox 격자법, 자체 격자법)이 좌우 엘레본을 반대로 꺾을 때의 요 모멘트 부호를 다르게 냈습니다. 결론은 다음과 같습니다 [S16].")
    A("")
    A("**수계산(스트립 이론).** 엘레본을 반대로 꺾으면 한쪽 날개의 양력이 ΔL만큼 늘고 반대쪽은 줄어듭니다. 각 날개 조각의 양력은 유도각 α_i만큼 뒤로 기울어 있으므로, "
      "양력이 는 쪽은 항력도 ΔD = ΔL·α_i만큼 늘어 기수를 롤 반대쪽으로 돌립니다(역요). 비틀림 없는 타원 날개는 α_i = C_L/(π·AR)이므로")
    A("")
    A("    C_n / C_l = −C_L / (π·AR)        (안정축 기준, 음수 = 역요)")
    A("")
    A(f"순항 양력계수 {f(cruise['CL'], 2)}, 가로세로비 {f(s16['estimates']['aspect_ratio'], 2)}를 넣으면 **{f(cruise['strip_elliptic'], 3)}**입니다. 꺾임이 유도각 자체도 바꾸는 효과까지 넣은 "
      f"양력선 이론은 그 3배인 {f(cruise['lifting_line_elliptic'], 3)}, 이 날개의 워시아웃(비틀림)까지 넣으면 {f(cruise['lifting_line_with_washout'], 3)}입니다.")
    A("")
    A(table(["계산 방법", f"C_n/C_l (C_L = {f(cruise['CL'], 2)})", "비고"], [
        ["스트립 이론, 타원 날개", f(cruise["strip_elliptic"], 3), "수계산"],
        ["양력선 이론, 워시아웃 포함", f(cruise["lifting_line_with_washout"], 3), "기준(심판)"],
        ["자체 격자법 (`sim/vlm_builtin.py`)", f(cruise["builtin_lattice"], 3), f"후퇴각 없는 날개에서 양력선과 최대 {f(s16['estimates']['dev_builtin_unswept'], 3)} 차이"],
        ["AeroSandbox 격자법", f(cruise["aerosandbox_lattice"], 3), f"같은 비교에서 최대 {f(s16['estimates']['dev_asb_unswept'], 3)} 차이, 기울기가 약 2배"],
    ]))
    A("")
    A("- **자체 격자법이 옳습니다.** 양력선 이론이 유효한 '후퇴각 없는 날개'에서 비교하면 자체 격자법은 전 범위에서 양력선과 일치하고, AeroSandbox는 꺾인 조종면의 요 모멘트가 "
      "크게 어긋납니다(다른 미계수는 두 방법이 일치).")
    A("- **부호는 양력계수에 따라 바뀝니다.** 워시아웃 때문에 날개 끝 하중이 작아, 낮은 양력계수(약 0.15 아래)에서는 순요(proverse, 기수가 롤 방향으로 돎), 순항 조건에서는 역요입니다. "
      "두 계산이 0을 지나는 양력계수가 달랐던 것이 부호 불일치의 첫째 원인입니다.")
    A(f"- 둘째 원인은 **좌표축**입니다. 동체축으로 옮기면 롤 모멘트 성분이 받음각만큼 섞여 들어가 부호가 양수로 보입니다. 물리는 같습니다. 6자유도 모델이 쓰는 동체축 값은 여기에 올려 둔 엘레본의 형상항력 항"
      f"({s16['estimates']['Cn_da_profile']:+.4f} /rad, 추정)을 더한 C_nδa = {s16['estimates']['Cn_da_model_body']:+.4f} /rad입니다. "
      "이 점검을 하면서 격자법 좌표축을 기체 동체축으로 돌리는 보정을 `sim/aero.py`에 추가했습니다.")
    fl_rows = [r for r in s16["flight"] if r["controller"] == "LIQUID_FULL"]
    A(f"- **액체 모드에는 영향이 거의 없습니다.** LIQUID_FULL에서는 엘레본이 고정이라, 이 미계수를 −1배~+2배로 바꿔도 뱅크 포착 정착 시간 차이가 "
      f"{f(max(float(r['settle_s']) for r in fl_rows) - min(float(r['settle_s']) for r in fl_rows), 2)} s입니다. S12는 이 배율을 부호 반전까지 포함해 흔듭니다. "
      "액체 조종 자체는 양력 분포를 바꾸지 않으므로 조종에 의한 요 모멘트가 없습니다.")
    A("")

    # ------------------------------------------------------------------ 9. speeds
    A("## 9. 속도 정리 (Gate 1 조건 5, 6)")
    A("")
    A("### 9.1 실속·가드·기준 속도")
    A("")
    A(table(["항목", "값", "출처"], [
        ["트림 상태 최대양력계수 C_Lmax (설계값)", f"{f(st[B]['cl_max_design'], 2)} (계산 {f(s0[B]['cl_max']['CL_max_trimmed'], 3)}; 엘레본 0°의 날개만은 {f(s0[B]['cl_max']['CL_max_clean'], 2)})", "S0"],
        ["실속 속도, 탱크 가득", f"{f(st[B]['v_stall_full'], 2)} m/s", "S0"],
        ["실속 속도, 빈 탱크", f"{f(st[B]['v_stall_empty'], 2)} m/s", "S0"],
        ["가드 속도 (1.25 × 실속, 탱크 가득)", f"{f(st[B]['v_guard'], 2)} m/s", "S0"],
        ["액체 모드 기준 속도 / 범위", f"{f(v_ref)} m/s / {f(lo_v)}–{f(hi_v)} m/s", "S12, YAML"],
        ["기준 속도 트림 엘레본 각 (피치 피스톤 중립)", f"{f(s0[B]['trim_ref']['de_ref_deg'], 2)}° (음수 = 뒷전 올림)", "S0"],
        ["LIQUID_FULL 트림 속도 범위 (피치 피스톤 후방 끝 / 중립 / 전방 끝)", sv(B, "LIQUID_FULL trim speed")["recomputed"] + " m/s", "S0"],
        ["가드 상한 속도 V_max", f"{f(fl['v_max'], 0)} m/s (추정, 구조·플러터 검토 전)", "YAML"],
    ]))
    A("")
    A(f"- 작업지시서의 실속 속도 10.9 m/s는 C_Lmax 1.0을 가정한 값입니다. 무꼬리 날개는 트림을 위해 엘레본을 올려야 하고 그만큼 양력을 잃으므로, 이 문서와 코드의 모든 실속 수치는 "
      f"트림 C_Lmax {f(st[B]['cl_max_design'], 2)} 기준입니다. Gate 1 보고서의 0.89는 Phase 2에서 모델을 갱신한 뒤 {f(s0[B]['cl_max']['CL_max_trimmed'], 3)}으로 다시 계산되어, 설계값을 {f(st[B]['cl_max_design'], 2)}로 두었습니다.")
    A("- 피치 피스톤이 후방 끝에 있어도 트림 속도는 가드 속도보다 높습니다. 즉 **엘레본이 고정된 LIQUID_FULL에서는 피치 루프만으로 날개를 실속시킬 수 없습니다** [S0].")
    A("- **MH45 익형 극곡선은 여전히 미검증**입니다. 비행 레이놀즈수에서의 값은 신경망 익형 해석(NeuralFoil) 추정이며, 이 환경에서는 공개 풍동 자료나 XFOIL에 접근하지 못했습니다. "
      "미결 항목으로 유지하고, S12에서 C_Lmax ±10 %와 익형 모멘트계수 범위를 흔들어 영향을 확인했습니다.")
    A("")
    A("### 9.2 속도 요구조건의 측정 기준")
    A("")
    A(f"가드와 R-03 판정은 필터된 대기속도(시정수 {f(fl['airspeed_filter_tau_s'])} s, 추정)를 씁니다. 이 필터 때문에 저속 가드는 실제 속도가 한계 아래로 내려간 뒤 "
      f"약 {f(next(float(r['airspeed_filter_lag_s']) for r in s11['guards'] if r['guard'] == 'airspeed_low'), 2)} s 늦게 작동합니다 [S11]. 대기속도 센서(피토관)가 반드시 필요합니다.")
    A("")
    A("### 9.3 LIQUID_FULL 진입 트림 점검 (조건 6)")
    A("")
    A(f"- 진입 순간 포착한 엘레본 트림(시정수 {f(c0['control']['trim_check']['filter_tau_s'], 0)} s 평균)을 예측값(속도와 살포 잔량으로 보정)과 비교해, 차이가 **{f(tc['tolerance_deg'], 2)}°**를 넘으면 진입을 거부합니다.")
    A(f"- **허용오차의 근거**: 엘레본 트림 1°는 CG 오차 약 {f(1 / tc['de_per_mm_cg_deg'], 1)} mm에 해당합니다. 허용오차는 두 한계 중 작은 값입니다 — ① 그 CG 오차가 있어도 피치 행정 끝에서 "
      f"정적여유가 R-05 범위를 벗어나지 않는 한계({f(tc['tol_sm_deg'], 2)}°), ② 피치 루프 권한의 {f(100 * float(c0['control']['trim_check']['tolerance_fraction']), 0)} %({f(tc['tol_authority_deg'], 2)}°; 나머지는 속도 조절에 남김) [S0].")
    A(f"- 몬테카를로에서 진입이 거부된 비율은 무풍 {f(100 * refused_step / n_mc)} %, 난류 속 {f(100 * refused_turn / n_mc)} %입니다(난류 속에서는 평균값이 흔들려 경계 근처 기체가 통과하기도 함). "
      "CG가 5 mm 어긋난 기체는 난류 속에서도 항상 거부됩니다(테스트 `test_trim_check_in_turbulence_refuses_a_gross_loading_error`).")
    A("- 예측값은 그 기체의 ELEVON 모드 트림 비행에서 얻는 보정값이어야 합니다 (14장).")
    A("")

    # ------------------------------------------------------------------ 10. handling
    A("## 10. 조종 성능 (S2–S5)")
    A("")
    A(table(["시나리오", "결과", "출처"], [
        ["S2 25° 뱅크 스텝, 무풍", f"{f(lo_v)}–{f(hi_v)} m/s, 좌우, 탱크 가득/빈 탱크: 오버슈트 최대 {f(l2[B]['overshoot'])} %, 정착 최대 {f(l2[B]['settle'], 2)} s (엘레본 모드 {f(l2[B]['elevon_settle'], 2)} s)", "S2"],
        ["S3 360° 선회, 난류", f"뱅크 오차 최대 {f(s3[B]['stats']['bank_err_settled_max'])}°, 속도 오차 최대 {f(s3[B]['stats']['v_err_max'], 2)} m/s, 고도 오차 최대 {f(s3[B]['stats']['h_err_max'])} m, 피치 피스톤 최대 {f(100 * s3[B]['stats']['xp_max'], 0)} %", "S3"],
        ["S4 8자 비행", f"LIQUID_FULL로 완주, 뱅크 반전 {f(mx(s4['rows'], 'reversal_time_s', lambda r: r['controller'] == 'LIQUID_FULL'))} s (엘레본 {f(mx(s4['rows'], 'reversal_time_s', lambda r: r['controller'] == 'ELEVON'))} s), 가드 작동 {sum(1 for r in s4['rows'] if r['guard'] not in (0, '0', 'none'))}회", "S4"],
        ["S5 돌풍 억제", "; ".join(f"σ_w {f(sg)} m/s: 뱅크 r.m.s. 액체 {f(s5_row(B, sg, 'LIQUID_FULL')['bank_rms_deg'], 2)}° / 엘레본 {f(s5_row(B, sg, 'ELEVON')['bank_rms_deg'], 2)}°" for sg in sigmas), "S5"],
    ]))
    A("")
    ratio = float(s5_row(B, sigmas[0], "LIQUID_FULL")["bank_rms_deg"]) / float(s5_row(B, sigmas[0], "ELEVON")["bank_rms_deg"])
    A(f"- **액체 조종은 엘레본보다 느리고 약합니다.** 난류 속 뱅크 흔들림이 엘레본의 약 {f(ratio)}배이고, 뱅크 반전도 약 3배 걸립니다. 요구조건 안이지만, 이 기체의 조종 여유가 "
      "작다는 점은 운용 한계(약한 바람, 완만한 기동)로 이어집니다.")
    A(f"- 옆바람 돌풍은 {f(s5[B]['side_gust_limit']['LIQUID_FULL'][0], 0)} m/s까지 가드 작동 없이 견딥니다(시험한 최대값) [S5].")
    A(f"- 롤 서보는 약한 난류에서 평균 {f(s5_row(B, sigmas[0], 'LIQUID_FULL')['roll_servo_current_mean_A'], 2)} A를 씁니다(서보 모델 추정). 계속 움직이므로 발열과 수명을 벤치에서 확인해야 합니다.")
    A(f"- 액체가 움직일 때 생기는 내부 항(작업지시서 §5.3): 관성 변화율 항과 자이로 항은 조종 모멘트의 {f(max(tp['J_dot * omega (all axes)'], tp['omega x h_rel, liquid + carriage']), 1)} % 이하입니다. "
      f"피스톤이 가속하는 수백분의 1초 동안의 반작용 항은 순간적으로 조종 모멘트의 {f(tp['h_rel_dot, liquid + carriage'], 0)} %에 이르지만, 이 항들을 끄고 날려도 뱅크 응답 차이는 "
      f"최대 {f(max(float(r['max_bank_difference_deg']) for r in s2[B]['terms']['switch_off']), 2)}°입니다. 어느 항도 모델에서 빼지 않았습니다 [S2 `internal_terms.md`].")
    A("")
    A("![선회](../results/s03_turn/turn.png)")
    A("")

    # ------------------------------------------------------------------ 11. spray
    A("## 11. 살포 (S6, S7)")
    A("")
    A(table(["항목", "결과", "출처"], [
        ["직선 살포 (LIQUID_FULL), 백 ±10 mm 이내", f"고도 편차 최대 {f(s6_alt, 2)} m (난류 포함), 가드 작동 없음", "S6"],
        ["선회 살포 (25°, 좌우)", f"고도 편차 최대 {f(s7_alt, 2)} m, 뱅크 오차 최대 {f(mx(s7_in, 'bank_err_max_deg'), 2)}°", "S7"],
        ["백 ±20 mm (견고성)", f"직선 {f(mx(s6['rows'], 'altitude_dev_max_m', lambda r: '20 mm' in r['case']), 2)} m, 선회 {f(mx(s7['rows'], 'altitude_dev_max_m', lambda r: '20 mm' in r['case']), 2)} m (무풍)", "S6, S7"],
        ["탱크 전체 살포", f"{f(s6_nom['sprayed_mL'], 0)} mL를 {f(s6_nom['spray_time_s'])} s 동안 {f(s6_nom['track_m'], 0)} m에 걸쳐: {f(s6_nom['deposition_mL_per_m'], 2)} mL/m", "S6"],
        ["질량 변화", f"{f(abs(float(s6_nom['mass_change_g'])), 1)} g = 살포한 물의 질량 (차이 {f(abs(float(s6_nom['mass_minus_sprayed_g'])), 3)} g)", "S6"],
        ["살포 중 정적여유", f"{f(s6_nom['sm_start_pct'], 2)} → {f(s6_nom['sm_end_pct'], 2)} % MAC, 피치 피스톤 {f(s6_nom['pitch_piston_start'], 2)} → {f(s6_nom['pitch_piston_end'], 2)}", "S6"],
    ]))
    A("")
    A("- 백이 정확히 CG에 있어도 탱크가 비면 피치 피스톤이 앞으로 움직입니다. 기체가 가벼워지면 같은 속도에서 필요한 양력계수가 줄고, 엘레본이 고정된 상태에서는 "
      "정적여유를 키워야 그 양력계수로 트림되기 때문입니다. 피치 루프의 여유 안입니다.")
    A(f"- **살포 고도 문제 (규칙 8에 따른 보고).** D-12는 액체 모드를 {f(h_liq, 0)} m 이상에서만 허용합니다. 그런데 그 높이에서 뿌린 물방울은 옆바람 2 m/s에서 "
      f"{f(fp[(h_liq, 2.0, 400.0)]['drift_m'], 0)} m(400 µm) / {f(fp[(h_liq, 2.0, 200.0)]['drift_m'], 0)} m(200 µm) / {f(fp[(h_liq, 2.0, 100.0)]['drift_m'], 0)} m(100 µm) 떠내려가고, "
      f"땅에 닿는 데 {f(fp[(h_liq, 2.0, 400.0)]['fall_time_s'], 0)}–{f(fp[(h_liq, 2.0, 100.0)]['fall_time_s'], 0)} s가 걸립니다(증발 무시). "
      f"같은 조건에서 {f(h_low, 0)} m 높이라면 {f(fp[(h_low, 2.0, 400.0)]['drift_m'], 0)} / {f(fp[(h_low, 2.0, 200.0)]['drift_m'], 0)} / {f(fp[(h_low, 2.0, 100.0)]['drift_m'], 0)} m입니다 [S6 `footprint.csv`]. "
      "즉 **액체 모드 고도에서 뿌린 물은 비행 경로 아래에 떨어지지 않습니다.**")
    A(f"- **가장 작은 변경안**: R-04(액체 모드 살포)는 요구조건대로 시연하되, 실제로 땅에 뿌리는 패스는 ELEVON 모드로 낮게({f(c0['spray']['logic']['agl_min_m'], 0)}–{f(c0['spray']['logic']['agl_max_m'], 0)} m 창 안에서) 비행합니다. "
      f"살포 로직은 모든 모드에서 동작하므로(§6.5) 코드 변경은 없습니다. {f(h_low, 0)} m ELEVON 패스 결과: 지름 {f(2 * float(c0['spray']['logic']['zone_radius_m']), 0)} m 살포 구역에 "
      f"{f(lp['no wind']['sprayed_mL'], 0)} mL, {f(lp['no wind']['deposition_mL_per_m'], 2)} mL/m. 맞바람 4 m/s에서는 고정 유량이면 {f(lp['4 m/s head wind']['deposition_mL_per_m'], 2)} mL/m로 늘고, "
      f"대지속도 비례 유량 옵션을 켜면 {f(lp['4 m/s head wind, speed-proportional flow']['deposition_mL_per_m'], 2)} mL/m로 유지됩니다.")
    A(f"- 펌프가 멈추는 데 시간이 걸려 구역 경계를 약 {f(float(lp['no wind']['spray_stops_at_north_m']) - float(lp['no wind']['zone_to_m']), 0)} m 지나서 살포가 끝납니다(펌프 시정수 추정). 구역 반경에 그만큼 여유를 두어야 합니다.")
    A("")

    # ------------------------------------------------------------------ 12. failures
    A("## 12. 고장과 가드 (S8–S11)")
    A("")
    A(table(["고장 (R-06 목록)", "어떻게 잡히는가", "고도 손실 [m]", "비고", "출처"], [
        ["피스톤 고착·폭주, 피드백 포텐셔미터 있음", f"피스톤 추종 점검이 {f(min(float(r['detect_time_s']) for r in pot if r['guard'] == 'piston_mismatch'), 2)}–{f(max(float(r['detect_time_s']) for r in pot if r['guard'] == 'piston_mismatch'), 2)} s 안에 감지",
         f"≤ {f(mx(pot, 'altitude_loss_m'))}", f"최대 뱅크 {f(mx(pot, 'bank_max_deg'))}°", "S8"],
        ["같은 고장, 포텐셔미터 없음", f"롤: 뱅크 가드(45°)나 롤 포화 가드(제안)가 {f(min(float(r['detect_time_s']) for r in nopot if r['guard'] != 'none'), 1)}–"
         f"{f(max(float(r['detect_time_s']) for r in nopot if r['guard'] != 'none'), 1)} s 뒤에야 감지. 피치: **어떤 가드도 작동하지 않음**", f"≤ {f(mx(nopot, 'altitude_loss_m'))}",
         f"최대 뱅크 {f(mx(nopot, 'bank_max_deg'))}°. 포텐셔미터 장착을 권하는 근거", "S8"],
        [f"롤 셀 누수 {f(1e6 * float(r6['leak_rate_m3_s']), 0)} mL/s, 작업지시서 가드만", "뱅크 가드. 누수 시작 "
         f"{f(min(float(r['detect_time_s']) for r in leak_a if r['guard'] == 'bank'), 0)}–{f(max(float(r['detect_time_s']) for r in leak_a if r['guard'] == 'bank'), 0)} s 뒤", f"≤ {f(s9['summary']['A']['altitude_loss_max_m'])}",
         "제어기가 새는 쪽으로 계속 펌핑해 그 반쪽 루프의 액체를 모두 잃음. 롤 권한이 조용히 사라짐", "S9"],
        ["같은 누수, 롤 포화 가드(제안) 추가", f"누수 시작 {f(min(float(r['detect_time_s']) for r in leak_b if r['guard'] == 'roll_saturation'), 0)}–{f(max(float(r['detect_time_s']) for r in leak_b if r['guard'] == 'roll_saturation'), 0)} s 뒤",
         f"≤ {f(s9['summary']['B']['altitude_loss_max_m'])}", "", "S9"],
        ["피치 셀 누수", "가드 작동 없음. 속도가 명령에서 벗어난 채 비행 지속", f"≤ {f(mx(s9['rows'], 'altitude_loss_m', lambda r: r['case'].startswith('pitch')))}", "저속/고속 가드가 마지막 방어선", "S9"],
        [f"공기 {f(1e6 * float(r6['air_volume_m3']), 0)} mL", "영향 미미, 가드 불필요", "—",
         f"뱅크 스텝 정착 최대 {f(mx(air_step, 'settle_s'), 2)} s (공기 없음 {f(pick(s10['step'], case='no air', direction='right')['settle_s'], 2)} s). 셀이 부드러운 주머니라 압력이 거의 안 오름", "S10"],
        ["살포 펌프 켜진 채 고착", "감지 불가", f"{f(pump_on['altitude_loss_m'])}", f"{f(pump_on['spray_runs_on_for_s'], 0)} s 만에 탱크가 빔. 조종사용 펌프 전원 스위치(하드웨어) 필요", "S11"],
        ["스크립트 정지", f"엘레본 오버라이드가 {f(crash_spray['handback_delay_s'], 2)} s 뒤 스스로 만료 (D-08)", f"{f(mx([r for r in s11['failures'] if 'script crash' in r['case']], 'altitude_loss_m'))}",
         f"피스톤과 펌프 출력은 마지막 값에 머묾: 살포 중이었다면 {f(crash_spray['spray_runs_on_for_s'], 0)} s 더 뿌림({f(crash_spray['sprayed_after_failure_mL'], 0)} mL)", "S11"],
        ["조종 신호 두절", "페일세이프 가드 → 즉시 ELEVON", f"{f(next(r for r in s11['failures'] if r['case'].startswith('RC loss'))['altitude_loss_m'])}", "", "S11"],
    ]))
    A("")
    A(f"- **가드 복귀(R-07, S11)**: 가드 조건부터 엘레본이 다시 살아나기까지 최대 {f(hb_max, 2)} s. 가드가 서면 스크립트는 오버라이드 갱신을 멈추고, 오버라이드는 마지막 갱신에서 "
      f"{f(c0['control']['override_timeout_s'], 2)} s 안에 스스로 만료됩니다(D-08; {f(c0['control']['rate_hz'], 0)} Hz 이산 모델). "
      f"피스톤은 {f(mx(s11['guards'], 'piston_recentre_time_s'), 2)} s 안에 중립 복귀. 실제 스크립트 주기 지터와 센서 지연은 포함되지 않았습니다 (14장).")
    A(f"- **{f(h_liq, 0)} m 근처에서 45° 뱅크 가드가 작동한 경우**: 최대 뱅크 {f(mx(g_bank, 'bank_max_deg'))}°, 가드 뒤 고도 손실 {f(mx(g_bank, 'altitude_loss_after_guard_m'))} m, "
      f"{f(mx(g_bank, 'recover_time_s'))} s 안에 회복. 피치 가드(급강하 돌풍)는 {f(mx(s11['guards'], 'altitude_loss_after_guard_m', lambda r: r['guard'] == 'pitch'))} m를 잃었습니다 [S11].")
    sat = c0["control"]["guard"]
    A(f"- **제안: 롤 포화 가드** (§6.3 목록에 없는 추가 가드, 승인 필요). 조건: 롤 피스톤 명령이 끝에 붙어 있고 뱅크 오차가 {f(sat['roll_saturation_bank_err_deg'], 0)}°를 넘는 상태가 "
      f"{f(sat['roll_saturation_time_s'])} s 지속. 피스톤은 명령을 잘 따라가므로 추종 점검으로는 누수를 볼 수 없다는 것이 이유입니다. 정상 비행(S3·S4·S5·S12의 고장 없는 배치)에서 "
      f"이 가드가 잘못 작동한 경우는 {sum(int(r['runs']) for r in cload('s12_monte_carlo', 'guard_trips_without_failure.csv') if 'roll_saturation' in r['batch_and_guard'])}회입니다. "
      "현재 기준 YAML에서는 켜져 있습니다.")
    A("- **Phase 3 요구사항으로 넘기는 것**: 스크립트가 멈추면 펌프와 피스톤 출력도 스스로 안전한 값으로 돌아가도록, 엘레본 오버라이드와 같은 '짧은 만료 시간' 방식으로 구동해야 합니다. "
      "ArduPilot Lua에서 가능한 방법은 Phase 3에서 공식 문서로 확인합니다(TODO-VERIFY).")
    A("")

    # ------------------------------------------------------------------ 13. deviations
    A("## 13. 작업지시서와 달라진 점 전체 (Gate 1 조건 11-c)")
    A("")
    A("### 13.1 Gate 1에서 승인된 변경 (기록)")
    A("")
    wb = c0["work_order_baseline"]
    A(table(["항목", "작업지시서", "현재", "근거"], [
        ["롤 루프 이동 부피", "100 mL", f"{f(1e6 * float(c0['roll_loop']['displaced_volume_m3']), 0)} mL", "Gate 1 결정 1 (질량 상한)"],
        ["피치 루프 이동 부피", "30 mL", f"{f(1e6 * float(c0['pitch_loop']['displaced_volume_m3']), 0)} mL", "Gate 1 결정 1 (R-05 여유)"],
        ["기준 정적여유", "9.0 % MAC", f"{f(100 * s0[B]['balance']['static_margin_target'])} % MAC", "Gate 1 결정 1"],
        ["질량 예산", "배관 액체 없음", "'배관을 채우는 액체' 항목 고정", "Gate 1 결정 1"],
        ["발사·착륙", "번지 발사 가정", "후방 푸셔 + 바퀴 이착륙", "Gate 1 결정 3 (사용자 변경)"],
        ["수직 안정면", "언급 없음 (D-01: 무꼬리 후퇴익)", "윙팁 핀 2장", "Gate 1 결정 4"],
        ["액체 모드 속도", "16–18 m/s", f"{f(lo_v)}–{f(hi_v)} m/s (기준 {f(v_ref)})", "Gate 1 결정 5 + S12"],
        ["실속 속도 기준", f"{f(wb['stall_mps'])} m/s (C_Lmax 1.0)", f"{f(st[B]['v_stall_full'], 2)} m/s (트림 C_Lmax {f(st[B]['cl_max_design'], 2)})", "Gate 1 결정 5"],
        ["LIQUID_FULL 진입", "§6.3 조건", "+ 트림 점검", "Gate 1 결정 6"],
        ["롤 액추에이터 Variant B (360° 서보)", "검토 대상", "제외 (Gate 1 발견만 기록: 위치 피드백 없이는 발산)", "Gate 1 결정 8"],
        ["저장소 구조", "저장소 루트", "`lcg1/` 폴더 안", "Gate 1 결정 10"],
    ]))
    A("")
    A("### 13.2 Phase 2에서 새로 생긴 차이 (확인 필요)")
    A("")
    dev = [
        ["1", "살포 탱크 용량", "200 mL (공칭 150 mL)", f"{f(tank[B], 0)} mL", f"착륙장치 포함 여유 {f(need_g, 0)} g 규칙 (결정 3). 살포 시간·거리가 줄어듦", "보고"],
        ["2", "롤 배관", "내경 8 mm, 한쪽 0.55 m", f"내경 {f(1e3 * float(c0['roll_loop']['lines']['id_m']), 0)} mm, 한쪽 {f(float(sv(B, 'Roll line length')['recomputed']), 2)} m (직선 경로)",
         f"배관 속 액체 질량 절감. 흡입측 최저 절대압 {f(float(sv(B, 'Suction-side minimum')['recomputed']), 0)} kPa로 기준({f(1e-3 * float(c0['roll_loop']['lines']['min_abs_pressure_Pa']), 0)} kPa) 이상", "보고"],
        ["3", "롤 서보 등급", "30 kg·cm급 가정", f"`{c0['roll_loop']['servo']['class']}` (일반 등급, 추정 사양)", "필요한 힘 감소. 주 조종 액추에이터라 미니급 대신 표준급", "보고"],
        ["4", "모터+프로펠러, 대기속도 센서", "75 g, 센서 없음", f"{f(float(bud[B]['motor_prop']['recomputed_g']), 0)} g, 센서 +{f(float(bud[B]['avionics']['recomputed_g']) - float(bud[B]['avionics']['work_order_g']), 0)} g",
         "75 g을 모터만의 질량으로 보고 프로펠러·마운트를 더함(추정). 가드와 R-03에 대기속도 센서 필수", "보고"],
        ["5", "엘레본 작동각", "15° (§3의 가정값)", f"롤 ±{f(c0['wing']['elevon']['roll_throw_deg'], 0)}°, 피치 올림 {f(up_now, 0)}° / 내림 {f(c0['wing']['elevon']['pitch_throw_deg'], 0)}°, "
         f"조종면 한계 {f(c0['wing']['elevon']['surface_limit_deg'], 0)}°", "이륙 기수 들기 (7.2절)", "**승인 필요**"],
        ["6", "가드 목록 (§6.3)", "8개 조건", "+ 롤 포화 가드", "롤 셀 누수를 조기에 감지 (12장)", "**승인 필요**"],
        ["7", "피스톤 불일치 가드", "'피드백 불일치 (포텐셔미터가 있으면)'", "'가장 느린 정상 응답'과 비교하는 추종 점검, 포텐셔미터 장착 전제",
         f"정상적인 끝↔끝 이동 중 오경보를 막기 위함. 허용폭 {sat['piston_mismatch']} (행정 대비), 지속 {sat['piston_mismatch_time_s']} s", "보고"],
        ["8", "제어기 구성", "§5.5 기본 루프", "선회 피드포워드(하중배수·피치 감쇠·프로펠러 자이로), 스로틀 교차 보정, 피치 피스톤 포화 시 스로틀 보조, 피치 피스톤 속도 제한(슬루)",
         "R-02/R-03 만족과 피치 배관 흡입측 압력 보호. 게인은 `tools/tune_gains.py`로 탐색", "보고"],
        ["9", "살포 고도와 D-12", f"액체 모드 ≥ {f(h_liq, 0)} m, 살포는 빈 시험장 위", "실제 살포는 저고도 ELEVON 패스", "표류 (11장)", "**승인 필요**"],
        ["10", "R-06 판정 기준", "'회복 가능, 고도 손실 정량화'", f"고도 손실 ≤ {f(r6['altitude_loss_max_m'], 0)} m, 회복 ≤ {f(r6['recover_time_s'], 0)} s (추정 기준)", "합격/불합격을 가리려면 수치가 필요", "보고"],
        ["11", "R-05의 검증 방법", "시뮬레이션 모서리 점검", "+ 중립점 비행 실측 절차", "제작 불확실성 (4.3절)", "보고"],
        ["12", "기준 속도 선정 규칙", "몬테카를로 가드 작동률 < 1 %", "+ 하한 속도 시험, + R-03 허용폭이 가드 위에 있을 것", "요구조건 간 일관성 (4.2절)", "**확인 필요**"],
        ["13", "추력선 높이", "명시 없음", "CG 높이를 지나도록 배치", "스로틀 변화가 피치 트림을 흔들지 않게 (엘레본 고정 상태에서 중요)", "보고"],
        ["14", "스크립트 정지 시 펌프·피스톤 출력", "명시 없음", "짧은 만료 시간 방식 구동을 Phase 3 요구사항으로 추가", "스크립트 정지 후 살포 지속 (12장)", "보고"],
        ["15", "펌프 고착", "R-06 목록에 포함", "감지 불가 → 조종사용 펌프 전원 스위치(하드웨어) 권고", "12장", "보고"],
        ["16", "R80의 서보 토크 여유", f"선정 규칙 {f(c0['servo_model']['torque_margin'])}배", f"{f(cfg[R]['servo_model']['torque_margin'])}배 (R80에 한함)", "80 mL를 6 mm 배관으로 시간 안에 옮기는 가장 가벼운 등급", "비교안 전용"],
        ["17", "트레이드 스터디 S13", "현재 설계에 대해 수행", "Gate 1 기록으로 유지 (`--variant wo_baseline`)", "Gate 1 결정으로 형상이 확정됨", "보고"],
        ["18", "비행 컨트롤러 (D-11)", "Matek H743-WING V3", "미정", "판매점들이 단종으로 표시(제조사 공식 공지는 이 환경에서 확인 못 함). 후보와 핀 차이는 미결 항목", "**확인 필요**"],
    ]
    A(table(["#", "항목", "작업지시서", "현재", "이유", "상태"], dev))
    A("")
    A("- [FIXED] 항목(D-02, D-04, D-08, D-09)은 하나도 바꾸지 않았습니다.")
    A("")

    # ------------------------------------------------------------------ 14. hardware measurements
    A("## 14. 비행 전에 실물로 재야 하는 값 (Gate 1 조건 11-d)")
    A("")
    A("지금 값은 모두 추정입니다. 아래를 재서 `config/lcg1.yaml`에 넣고 시나리오를 다시 돌려야 시뮬레이션 결과를 비행 계획에 쓸 수 있습니다.")
    A("")
    A(table(["#", "무엇을", "어떻게", "왜 (영향을 받는 결과)", "YAML 키"], [
        ["1", "완성 기체 질량", "저울, 탱크 가득", "D-02 상한 (여유 " + f(margin_b, 0) + " g)", "`mass.*`"],
        ["2", "CG 위치 (앞뒤, 좌우)", "균형 지그, 피스톤 중립·탱크 가득/빈 상태", "정적여유, 트림 점검", "`mass.cg_target.*`"],
        ["3", "살포 백 위치 반복성", "백을 여러 번 넣고 빼며 측정", f"±{f(bag_tol, 0)} mm CAD 요구조건", "`spray.bag.position_tolerance_m`"],
        ["4", "엘레본 트림 각 – 속도 곡선", "ELEVON 모드 수평비행, 3개 이상 속도", "고정 트림 각, 트림 점검 예측값", "`control.trim_check.*`"],
        ["5", "중립점 위치", "ELEVON 모드에서 피치 피스톤을 2–3개 위치에 고정하고 4번 반복", "R-05 (4.3절)", "`monte_carlo.x_np_m`, `aero.*`"],
        ["6", "실속 속도 / 트림 C_Lmax", "충분한 고도에서 ELEVON 모드 감속", "가드 속도, 기준 속도", "`aero.cl_max_trimmed`"],
        ["7", "대기속도 센서 보정", "GPS 왕복 비행 비교", "가드, R-03", "`flight.airspeed_filter_tau_s`"],
        ["8", "엘레본 효율 (롤 응답, 큰 각도 피치)", "ELEVON 모드 롤 스텝, 지상 활주 중 기수 들기 속도", "D-09, 이륙 속도", "`wing.elevon.*`"],
        ["9", "롤 감쇠 (액체 롤 각속도)", "LIQUID_ROLL에서 피스톤 끝↔끝, 롤 각속도 기록", "R-01 정착 시간", "`monte_carlo.derivative_fraction`"],
        ["10", "피스톤 끝↔끝 이동 시간, 서보 전류·온도", "벤치, 물 채운 상태, 상온과 저온", "R-01/R-02, 배터리 소모, 서보 수명", "`servo_classes.*`, `roll_loop.servo.*`"],
        ["11", "배관 흡입측 기포 발생 여부", "투명 튜브로 최대 속도 왕복 관찰", "슬루 제한값", "`*.lines.min_abs_pressure_Pa`"],
        ["12", "씰 마찰, 셀(주머니) 탄성", "캐리지 당기는 힘 측정, 셀 압력–부피", "피스톤 추종 점검 허용폭", "`*.seal.*`, `*.cells.compliance_m3_per_Pa`"],
        ["13", "피드백 포텐셔미터 보정", "끝↔끝 전압 기록", "피스톤 추종 점검, 중립 판정", "`control.guard.piston_*`"],
        ["14", "펌프 유량 곡선과 감쇠", "PWM별 유량, 탱크 수위에 따른 변화, 정지 지연", "잔량 추정, 구역 경계 초과", "`spray.*`"],
        ["15", "물방울 크기와 살포 폭", "감수지(물에 반응하는 종이) 위 저고도 통과", "표류 계산 (11장)", "`spray.*`"],
        ["16", "정지 추력, 순항 전류", "추력 스탠드, 전류계", "추력/중량, 이륙 거리, 비행 시간", "`propulsion.*`"],
        ["17", "구름 저항, 착륙 활주 거리", "포장·잔디에서 밀어 굴리기, 고속 활주 시험", "필요한 활주로 길이 (7장)", "`landing_gear.rolling_friction`"],
        ["18", "앞바퀴 조향 권한", "저속·고속 활주, 옆바람 조건", "지상 방향 조종", "`landing_gear.nose.*`, `landing_gear.side_friction`"],
        ["19", "스크립트 실행 주기와 오버라이드 만료 시간", "FC 로그 (지상, 프로펠러 제거)", "R-07 인계 시간", "`control.rate_hz`, `control.override_timeout_s`"],
        ["20", "가드 작동 지상 시험", "각 가드 조건을 모의 입력으로 발생", "§6.3 전체", "`control.guard.*`"],
    ]))
    A("")

    # ------------------------------------------------------------------ 15. limits
    A("## 15. 이 결과를 어디까지 믿을 수 있는가")
    A("")
    A("- **모두 모델 계산입니다.** 공력은 격자법 + 익형 추정값, 서보·펌프·마찰은 일반적인 추정값입니다. 몬테카를로의 합격률은 '가정한 불확실성 범위 안에서'의 합격률이지 실제 성공 확률이 아닙니다.")
    A("- 모델에 없는 것: 지면효과, 큰 각도에서의 엘레본 비선형, 실속 뒤 거동(실속각을 넘으면 '실속'으로만 표시), 프로펠러 후류가 엘레본에 미치는 영향, 구조 탄성·플러터, "
      "셀 안에서 액체가 출렁이는 효과(슬로싱), 공기 방울의 이동, 물방울 증발, 센서 잡음과 지연(대기속도 필터만 있음), 실제 FBWA 제어기의 세부 동작(대체 제어기 사용).")
    A("- 난류는 저고도 Dryden 모델의 σ_w 0.5 m/s(약한 난류)입니다. 더 거친 날은 S5의 1.0 m/s 결과를 참고하되, 운용 한계는 시험비행으로 정해야 합니다.")
    A("- 제어기 게인은 이 모델에 맞춰 찾은 값입니다. 실기에서는 14장의 측정값을 넣은 뒤 다시 찾아야 합니다.")
    A("- 확인하지 못한 항목 전체는 `docs/open_items.md`에 있습니다.")
    A("")

    # ------------------------------------------------------------------ 16. questions
    A("## 16. 결정이 필요한 사항")
    A("")
    A(f"1. **롤 포화 가드** — §6.3에 없는 가드를 추가해도 됩니까? (권고: 추가. 롤 셀 누수 때 고도 손실 {f(s9['summary']['A']['altitude_loss_max_m'], 0)} m → {f(s9['summary']['B']['altitude_loss_max_m'], 0)} m.) "
      "같은 원리를 피치 루프에도 적용해 '피치 피스톤이 끝에 붙은 채 속도 오차가 지속되면 복귀'하는 가드를 Phase 3에서 함께 넣을지도 정해 주세요(피치 셀 누수를 조종사에게 알리는 수단이 지금은 없음. 다만 정상 선회에서도 피치 피스톤이 잠깐씩 끝에 닿으므로 [S3] 지속 시간 조건을 시뮬레이션으로 정해야 함).")
    A(f"2. **엘레본 피치 올림각 {f(up_now, 0)}°** — 이륙 기수 들기를 위해 올림각을 키우는 데 동의하십니까? (조종면 기구가 올림 {f(c0['wing']['elevon']['surface_limit_deg'], 0)}°까지 움직여야 합니다.)")
    A(f"3. **살포 용량 {f(tank[B], 0)} mL** — 바퀴 이륙의 대가로 받아들이시겠습니까? 더 필요하면 카메라·VTX 제외 등 질량 절감이 필요합니다.")
    A("4. **R80** — 5장의 비교를 보고 R60을 유지할지 정해 주세요. (권고: R60 유지.)")
    A(f"5. **살포 운용** — 실제 살포를 저고도 ELEVON 패스로 하는 해석에 동의하십니까? 액체 모드 살포는 {f(h_liq, 0)} m 이상에서 시연용으로만 남습니다.")
    A("6. **피드백 포텐셔미터** — 두 캐리지에 위치 센서를 다는 것을 확정해도 됩니까? (권고: 장착. 없으면 피치 피스톤 고장이 가드에 잡히지 않음.)")
    A(f"7. **기준 속도** — {f(v_ref)} m/s로 확정해도 됩니까? 몬테카를로 조건만 적용하면 {f(mc_only)} m/s도 가능합니다 (4.2절).")
    A(f"8. **활주로** — 브레이크 없이 포장면 착륙 활주가 약 {f(l_empty['landing_roll_m'], 0)} m(추정)입니다. 쓸 수 있는 활주로의 길이와 표면(포장/잔디)을 알려 주세요. 짧다면 잔디 운용이나 간단한 브레이크를 검토합니다.")
    A("9. **비행 컨트롤러** — H743-WING V3가 단종으로 보입니다. 구할 수 있는 보드를 알려 주시거나, 제조사·ArduPilot 공식 문서 사이트 접근을 허용해 주시면 Phase 3에서 후보를 확정하겠습니다.")
    A("")

    # ------------------------------------------------------------------ 17. parts by required spec
    sc = c0["servo_classes"]
    rs, ps = sc[c0["roll_loop"]["servo"]["class"]], sc[c0["pitch_loop"]["servo"]["class"]]
    tw = ch[B]["thrust_to_weight"]
    A("## 17. 부품 필요 사양 (Gate 1 조건 8)")
    A("")
    A("가진 부품이 없으므로 특정 제품이 아니라 **필요 사양**으로 적습니다. 서보 등급 수치는 일반적인 등급 추정값이며 제품을 고른 뒤 데이터시트와 벤치 측정으로 바꿔야 합니다 (14장).")
    A("")
    A(table(["부품", "필요 사양", "근거 / 출처"], [
        ["롤 서보", f"표준 크기 디지털 위치 서보(D-05), 정지 토크 ≥ {f(rs['stall_torque_Nm'], 2)} N·m, 무부하 {f(rs['noload_s_per_60deg'], 2)} s/60° 이하, 질량 ≤ {f(1e3 * rs['mass_kg'], 0)} g, 행정 ±{f(c0['roll_loop']['servo']['travel_deg'], 0)}°",
         f"1.0 s 행정에 필요한 토크 {f(float(sv(B, 'Roll servo torque')['recomputed']), 2)} N·m × 여유 {f(c0['servo_model']['torque_margin'])}; 레버 팔 {f(float(sv(B, 'Roll servo lever arm')['recomputed']), 0)} mm [S0]"],
        ["피치 서보", f"소형 디지털 위치 서보, 정지 토크 ≥ {f(ps['stall_torque_Nm'], 2)} N·m, 무부하 {f(ps['noload_s_per_60deg'], 2)} s/60° 이하, 질량 ≤ {f(1e3 * ps['mass_kg'], 0)} g",
         f"끝↔끝 {f(float(sv(B, 'Pitch full-travel time')['recomputed']), 2)} s (소프트웨어 슬루 제한 포함) [S0]"],
        ["엘레본 서보 ×2", f"조종면 속도 ≥ {f(c0['elevon_servo']['rate_deg_s'], 0)} °/s, 두 개 합계 ≤ {f(float(bud[B]['elevon_servos']['recomputed_g']), 0)} g", "모델 가정 [YAML `elevon_servo`], 작업지시서 질량 예산"],
        ["피드백 포텐셔미터 ×2", "두 캐리지의 위치 측정용, FC 아날로그 입력 2개 사용", "피스톤 추종 점검 (12장)"],
        ["모터 + 프로펠러", f"정지 추력 ≥ {f(float(c0['limits']['thrust_to_weight_min']) * cap_g / 1e3 * float(c0['constants']['g']), 1)} N (상한 질량의 {f(c0['limits']['thrust_to_weight_min'], 1)}배), "
         f"합계 질량 ≤ {f(float(bud[B]['motor_prop']['recomputed_g']), 0)} g; 모델은 {f(c0['propulsion']['motor']['kv_rpm_per_v'], 0)} KV + {f(c0['propulsion']['prop']['diameter_m'] / 0.0254, 0)}×{f(c0['propulsion']['prop']['pitch_m'] / 0.0254, 0)} 프로펠러 가정",
         f"일반 모터·프로펠러 모델로 정지 추력 {f(float(sv(B, 'Static thrust (generic')['recomputed']), 1)} N, 추력/중량 {f(tw['value'], 2)} [S0]"],
        ["변속기 / 배터리", f"{f(c0['propulsion']['esc']['max_current_a'], 0)} A급 / {c0['propulsion']['battery']['cells']}셀 {f(1e3 * c0['propulsion']['battery']['capacity_ah'], 0)} mAh, {f(float(bud[B]['battery']['recomputed_g']), 0)} g",
         f"작업지시서 §3; 순항 전류 {f(float(sv(B, 'Cruise current')['recomputed']), 1)} A [S0]"],
        ["살포 펌프", f"유량 {f(1e6 * float(c0['spray']['flow_nominal_m3_s']), 0)} mL/s ({f(6e7 * float(c0['spray']['flow_nominal_m3_s']), 0)} mL/min), PWM으로 유량 조절 가능, 역류 방지 밸브 포함", "작업지시서 §3, [YAML `spray`]"],
        ["대기속도 센서", f"디지털 피토 센서 + 관, 약 {f(1e3 * next(c['mass_kg'] for c in c0['mass']['components'] if c['name'] == 'airspeed_sensor'), 0)} g", "가드와 R-03 (9.2절)"],
        ["비행 컨트롤러", "H7급, ArduPlane + Lua 스크립트 지원. PWM 출력 ≥ 7 (엘레본 2, 모터, 롤 피스톤, 피치 피스톤, 펌프, 앞바퀴 조향), UART ≥ 3 (수신기, GPS, 텔레메트리), "
         "아날로그 입력 ≥ 2 (포텐셔미터; 배터리 전압·전류 측정과 별도), I2C (나침반, 대기속도 센서), 서보 전원 BEC", "설계의 출력 목록, 작업지시서 §6.6–6.7, D-11"],
        ["서보 전원", f"롤 {f(rs['stall_current_a'], 1)} A + 피치 {f(ps['stall_current_a'], 1)} A (정지 전류, 등급 추정값)에 엘레본·조향 서보 전류를 더해 감당할 것. 보드 내장 BEC로 부족하면 외장 BEC", "[YAML `servo_classes`]"],
    ]))
    A("")
    A("- **비행 컨트롤러 재고.** 웹 검색 결과 여러 판매점이 Matek H743-WING V3를 단종으로 표시하고 있습니다. 제조사의 공식 단종 공지는 찾지 못했고, 이 작업 환경에서는 제조사와 ArduPilot 문서 사이트에 "
      "직접 접속할 수 없어 확인하지 못했습니다. 판매점들이 대체품으로 안내하는 같은 제조사의 H7A3-WING이 후보이지만, Lua 스크립트 지원 여부, 핀 배치, UART·PWM·아날로그 입력 번호가 "
      "작업지시서 §6.7의 설정과 어떻게 다른지는 **미확인**입니다. 출처와 확인할 항목은 `docs/open_items.md`에 있습니다. 보드 선정은 Phase 3 시작 전에 끝나야 합니다 (16장 질문 9).")
    A("- Variant B(360° 연속회전 서보)는 Gate 1 발견(위치 피드백이 없으면 모델에서 발산)만 기록으로 남기고 더 다루지 않습니다.")
    A("")

    # ------------------------------------------------------------------ 18. deliverables
    A("## 18. Phase 2에서 만든 것과 다음 단계")
    A("")
    A("- `sim/` — 6자유도 동역학(질량 변화·내부 액체 이동 포함), 배관 동특성(누수·공기), 살포 모델, 제어기와 가드 로직(`control.py`, Phase 3 Lua의 기준), 착륙장치 접지 모델, "
      "시나리오 S0–S16, 몬테카를로.")
    A("- `sim/tests/` — pytest (해석해 비교, 부피·질량 보존, 가드·살포 로직 단위 시험, S2 회귀 시험, 요구조건–시나리오 연결). R-09만 '미구현'으로 표시됩니다.")
    A("- `results/` — 시나리오별 CSV·PNG·요약(`summary.md`), `tools/` — CALC 값 갱신(`build_config.py`), 게인 탐색, 이 보고서 생성기.")
    A("- 실행 방법은 `README.md`.")
    A("")
    A("승인 후 Phase 3: ArduPlane 버전 고정과 Lua API 확인(`fc/API_NOTES.md`), 스크립트와 파라미터 파일, 스크립트 단위 시험 → Gate 3.")
    A("")
    (DOCS / "gate2_보고서.md").write_text("\n".join(L), encoding="utf-8")

    # ------------------------------------------------------------------ verification matrix
    V: list[str] = []
    VA = V.append
    VA("# LCG-1 검증 매트릭스 (verification matrix)")
    VA("")
    VA("> `tools/make_gate2_report.py`가 자동으로 만듭니다 (Gate 2 시점). 수치는 모델 계산 결과이며 실측값이 아닙니다.")
    VA("")
    tests = {"R-01": "`test_s2_bank_step_regression`, `test_bank_step_batch_meets_r01_on_nominal_airframes`", "R-02": "`test_requirement_has_a_scenario_asserting_it`",
             "R-03": "`test_requirement_has_a_scenario_asserting_it`", "R-04": "`test_mass_changes_only_by_the_sprayed_volume`, `test_control.py` 살포 로직",
             "R-05": "`test_s1_static_margin_window`, `test_r05_enumerates_all_corners`, `test_static_r05_*`", "R-06": "`test_control.py` 가드 시험, `test_hydraulics.py` 누수·공기",
             "R-07": "`test_override_expires_after_a_guard_trip`, `test_override_expires_by_itself_when_the_script_dies`",
             "R-08": "`test_s0_baseline_meets_the_cap_with_gear_and_margin`, `test_full_tank_mass_against_the_cap`", "R-09": "(Phase 4)"}
    verdict = {"R-01": s2[B]["passed"], "R-02": s3[B]["requirements"]["R-02"], "R-03": s3[B]["requirements"]["R-03"], "R-04": s6["passed"] and s7["passed"],
               "R-05": s1[B]["requirements"]["R-05"], "R-06": all(x["passed"] for x in (s8, s9, s10, s11)), "R-07": s11["requirements"]["R-07"],
               "R-08": mass[B]["pass"] and ch[B]["D-09"]["pass"]}
    vrows = []
    for rid in [f"R-0{i}" for i in range(1, 10)]:
        scen = ", ".join(f"`{s}`" for s in req["verified_by"][rid])
        if rid == "R-09":
            vrows.append([rid, REQ_KO[rid], scen, "—", tests[rid], "미검증 (Phase 4 CAD)"])
            continue
        mcr = rate_row(B, rid)
        mc_txt = f"{f(mcr['rate_pct'])} %" if rid != "R-05" else f"{f(rate_row(B, 'R-05', 0)['rate_pct'])} % (제작 그대로) / {f(rate_row(B, 'R-05', 1)['rate_pct'])} % (중립점 실측 후)"
        vrows.append([rid, REQ_KO[rid], scen, mc_txt, tests[rid], ok(verdict[rid]) + (" (공칭)" if rid == "R-05" else "")])
    VA(table(["요구조건", "내용", "판정 시나리오", "S12 합격률", "관련 테스트 (`sim/tests/`)", "Gate 2 판정"], vrows))
    VA("")
    VA("## [FIXED] 안전 결정")
    VA("")
    VA(table(["결정", "내용", "확인 방법", "결과"], [
        ["D-02", f"탱크 가득 이륙 질량 ≤ {f(cap_g, 0)} g", "S0, `test_fixed_safety_limits_are_not_changed_by_any_variant`", f"{f(1e3 * mass[B]['mass_full_kg'], 0)} g → {ok(mass[B]['pass'])}"],
        ["D-04", "피치 권한을 기계적 엔드스톱으로 제한, 정적여유가 범위를 벗어나지 않음", "S1 (모서리 전체), S12 R-05", f"공칭 {ok(s1[B]['requirements']['R-05'])}; 제작 불확실성은 중립점 실측 절차로 관리"],
        ["D-08", "엘레본 오버라이드는 매 주기 갱신, 스스로 만료", "S11, `test_override_*`", f"만료 {f(c0['control']['override_timeout_s'], 2)} s, 인계 최대 {f(hb_max, 2)} s → {ok(s11['requirements']['R-07'])}"],
        ["D-09", f"엘레본 롤 권한 ≥ {f(c0['limits']['elevon_to_liquid_ratio_min'], 0)} × 최대 액체 롤 모멘트 (1.2·V_stall)", "S0", f"{f(ch[B]['D-09']['ratio_1g'])}배 → {ok(ch[B]['D-09']['pass'])}"],
    ]))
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
    print("wrote", DOCS / "gate2_보고서.md", "and", DOCS / "verification_matrix.md")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
