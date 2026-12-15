"""S0 — sizing re-check (work order section 3 table, R-08, D-09, thrust) and
the configuration rules added by the gate decisions: margin to the mass cap
(Gate-2 item 2), spray capacity, bungee-launch and belly-landing hardware and
its clearances (Gate-2 decision A and item 6), trim-check tolerance,
directional-stability target.

Writes <results>/s00_sizing[__variant]/: sizing.md, sizing_table.csv,
mass_budget.csv, checks.json, mass_budget.png.
"""
from __future__ import annotations

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from .. import report, sizing

NAME = "s00_sizing"
ASSERTS = ["R-08"]


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    res = sizing.recompute(cfg)
    report.write_csv(out / "sizing_table.csv", res["rows"])
    report.write_csv(out / "mass_budget.csv", res["budget"])
    report.write_json(out / "checks.json", {k: res[k] for k in res if k not in ("rows", "budget")})
    chk = res["checks"]
    nom_ml = float(cfg["spray"]["tank_nominal_m3"]) * 1e6
    max_ml = float(cfg["spray"]["tank_max_m3"]) * 1e6
    md: list[str] = ["# S0 sizing re-check", "",
          f"Configuration variant: `{cfg['meta']['variant']}` — aero backend: `{res['aero_backend']}`.",
          "Work-order values are first-pass estimates; recomputed values are model outputs, not measurements.", "",
          "## Section 3 table", "", report.md_table(res["rows"], ["parameter", "unit", "work_order", "recomputed", "note"]), "",
          f"## Mass budget ({nom_ml:.0f} mL spray), g", "", report.md_table(res["budget"], digits=5), "",
          "## Checks", "",
          f"- R-08 mass, full tank: {chk['R-08_mass']['mass_full_kg'] * 1e3:.0f} g vs cap {chk['R-08_mass']['cap_kg'] * 1e3:.0f} g "
          f"-> {'PASS' if chk['R-08_mass']['pass'] else 'FAIL'} (margin {chk['R-08_mass']['margin_kg'] * 1e3:+.0f} g; "
          f"identified risks {chk['R-08_mass']['risk_kg'] * 1e3:.0f} g -> {'PASS' if chk['R-08_mass']['pass_with_risk'] else 'FAIL'} with risks)",
          f"- D-09 authority ratio at {cfg['limits']['d09_speed_ratio']} V_stall: {chk['D-09']['ratio_1g']:.2f} (1 g), {chk['D-09']['ratio_at_n_max']:.2f} "
          f"(n = {chk['D-09']['n_max']:.2f}) vs >= {chk['D-09']['required']:.0f} -> {'PASS' if chk['D-09']['pass'] else 'FAIL'}",
          f"- Thrust/weight at the cap: {chk['thrust_to_weight']['value']:.2f} vs >= {chk['thrust_to_weight']['required']} "
          f"-> {'PASS' if chk['thrust_to_weight']['pass'] else 'FAIL'}",
          f"- R-05 (see S1): nominal corners {'PASS' if chk['R-05']['pass_nominal'] else 'FAIL'}", ""]
    md += _gate1_rules(cfg, res)
    md += ["## Balance", "",
          f"- CG target x = {res['balance']['x_cg_target'] * 1e3:.1f} mm (static margin {res['balance']['static_margin_target'] * 100:.1f} %), "
          f"current x = {res['balance']['x_cg_now'] * 1e3:.1f} mm (static margin {res['balance']['static_margin_now'] * 100:.2f} %).",
          f"- {res['balance']['balance_component']} station required: x = {res['balance']['x_required'] * 1e3:.1f} mm "
          f"(YAML: {res['balance']['x_now'] * 1e3:.1f} mm).", ""]
    (out / "sizing.md").write_text("\n".join(md), encoding="utf-8")

    # figure: work-order budget vs recomputed
    b = [r for r in res["budget"] if r["item"] != "TOTAL"]
    fig, ax = plt.subplots(figsize=(9, 5))
    y = np.arange(len(b))
    ax.barh(y - 0.2, [r["work_order_g"] for r in b], 0.4, label="work order", color="#9aa5b1")
    ax.barh(y + 0.2, [r["recomputed_g"] for r in b], 0.4, label="recomputed", color="#1f6feb")
    ax.set_yticks(y, [r["item"] for r in b])
    ax.invert_yaxis()
    ax.set_xlabel("mass [g]")
    tot = res["budget"][-1]
    ax.set_title(f"Mass budget, {nom_ml:.0f} mL spray: work order {tot['work_order_g']:.0f} g -> recomputed {tot['recomputed_g']:.0f} g "
                 f"(cap {chk['R-08_mass']['cap_kg'] * 1e3:.0f} g with full tank)")
    ax.legend()
    ax.grid(axis="x", alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "mass_budget.png", dpi=130)
    plt.close(fig)

    m = chk["R-08_mass"]
    passed = bool(m["pass"] and chk["D-09"]["pass"])
    report.update_summary(NAME, cfg, (
        f"take-off mass {m['mass_full_kg'] * 1e3:.0f} g with the full {max_ml:.0f} mL tank vs cap {m['cap_kg'] * 1e3:.0f} g "
        f"(margin {m['margin_kg'] * 1e3:+.0f} g) -> R-08 mass {'PASS' if m['pass'] else 'FAIL'}; "
        + (f"{m['required_margin_kg'] * 1e3:.0f} g margin rule {'met' if m['pass_margin_rule'] else 'NOT met'}; " if m["required_margin_kg"] > 0 else "")
        + f"D-09 ratio {chk['D-09']['ratio_1g']:.1f} -> {'PASS' if chk['D-09']['pass'] else 'FAIL'}; "
        f"stall {res['stall']['v_stall_full']:.1f} m/s (full tank, trimmed C_Lmax {res['stall']['cl_max_design']:.2f}); "
        f"T/W {chk['thrust_to_weight']['value']:.2f}."))
    return {"passed": passed, "requirements": {"R-08": passed}, "margin_rule_met": bool(m["pass_margin_rule"]),
            "result": res, "dir": str(out)}


def _gate1_rules(cfg: dict, res: dict) -> list[str]:
    """Markdown for the rules that come from the Gate-1 decisions (not R-xx requirements)."""
    chk = res["checks"]
    m = chk["R-08_mass"]
    md = ["## Configuration rules from the Gate-1 and Gate-2 decisions", ""]
    if m["required_margin_kg"] > 0:
        md.append(f"- Margin to the cap with a full tank: {m['margin_kg'] * 1e3:+.1f} g vs the required "
                  f"{m['required_margin_kg'] * 1e3:.0f} g ({m['margin_after_risk_kg'] * 1e3:+.1f} g after the identified "
                  f"{m['risk_kg'] * 1e3:.0f} g of mass risks) -> the margin rule is {'met' if m['pass_margin_rule'] else 'NOT met'} "
                  "(Gate-2 decision, Phase-2b rule 1; a configuration can be within the cap and still not meet this rule).")
    else:
        md.append("- Work-order record configuration: tank sizes as written in the work order, no margin rule.")
    if "spray_capacity" in chk:
        sc = chk["spray_capacity"]
        md.append(f"- Spray capacity by the margin rule: {sc['capacity_m3'] * 1e6:.0f} mL "
                  f"({'feasible' if sc['feasible'] else 'NOT feasible at the minimum tank'}; margin with the minimum "
                  f"{float(cfg['spray']['tank_min_m3']) * 1e6:.0f} mL tank {sc['margin_at_min_kg'] * 1e3:+.1f} g; with the "
                  f"{sc['target_m3'] * 1e6:.0f} mL target {sc['margin_at_target_kg'] * 1e3:+.1f} g -> target "
                  f"{'reached' if sc['target_reached'] else 'NOT reached'}); configured tank {float(cfg['spray']['tank_max_m3']) * 1e6:.0f} mL.")
    if "belly" in chk:
        g = chk["belly"]
        failed = [k for k, ok in g["checks"].items() if not ok]
        md.append(f"- Bungee launch and belly landing hardware (Gate-2 decision A): skid, tail bumper, hook and reinforcement "
                  f"{g['mass_kg'] * 1e3:.1f} g, drag C_D0 {g['drag_cd0']:.5f}, hook {g['hook_ahead_of_cg_m'] * 1e3:.0f} mm ahead of the CG.")
        md.append(f"- Belly-landing protection (Gate-2 item 6): lying on the skid the aircraft rolls {g['roll_to_tip_strike_deg']:.1f} deg "
                  f"before a tip fin touches (bare wing tip: {g['roll_to_bare_wing_tip_deg']:.1f} deg); {g['prop_low_point']} clear of the "
                  f"ground up to {g['pitch_to_prop_strike_deg']:.1f} deg nose-up on the tail bumper (stall angle of attack "
                  f"{g.get('alpha_stall_deg', float('nan')):.1f} deg; the spinning disc would reach "
                  f"{g['prop_disc_below_skid_m'] * 1e3:.0f} mm below the skid surface); spray nozzles "
                  f"{g['nozzle_above_ground_level_m'] * 1e3:.0f} mm above the ground wings level and "
                  f"{g['nozzle_above_ground_at_tip_strike_m'] * 1e3:.0f} mm when a fin touches; lowest liquid-carrying part "
                  f"`{g['lowest_liquid_item']}` {g['lowest_liquid_above_skid_m'] * 1e3:.1f} mm above the skid surface "
                  f"({g['lowest_liquid_above_floor_m'] * 1e3:.1f} mm above the pod floor) -> protection rules "
                  + ("PASS" if not failed else "FAIL (" + ", ".join(failed) + ")") + " (launch and landing: S14).")
    t = chk["trim_check"]
    md.append(f"- LIQUID_FULL entry check (decision 6): tolerance {t['tolerance_deg']:.2f} deg = min(static-margin reserve "
              f"{t['tol_sm_deg']:.2f} deg, share of pitch-loop authority {t['tol_authority_deg']:.2f} deg); "
              f"1 mm of CG error = {t['de_per_mm_cg_deg']:.2f} deg of elevon trim; YAML value "
              f"{float(cfg['control']['trim_check']['tolerance_deg']):.2f} deg.")
    d = chk["directional"]
    md.append(f"- Directional stability about the CG at C_L {d['CL']:.2f}: C_n_beta {d['Cnb_total_cg']:+.4f} /rad "
              f"(wing {d['Cnb_wing']:+.4f}, fins {d['Cnb_fins']:+.4f}, pod {d['Cnb_pod']:+.4f}) vs target {d['target']:.3f} "
              "(decision 4; sizing sweep: S15).")
    return md + [""]
