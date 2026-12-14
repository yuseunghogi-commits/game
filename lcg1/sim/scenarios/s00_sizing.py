"""S0 — Phase-1 sizing re-check (work order section 3 table, R-08, D-09, thrust).

Writes results/s00_sizing/: sizing_table.csv/.md, mass_budget.csv, checks.json,
mass_budget.png.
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
    md = ["# S0 sizing re-check", "",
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
          f"- R-05 (see S1): nominal corners {'PASS' if chk['R-05']['pass_nominal'] else 'FAIL'}", "",
          "## Balance", "",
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
        f"take-off mass {m['mass_nominal_kg'] * 1e3:.0f} g ({nom_ml:.0f} mL) / {m['mass_full_kg'] * 1e3:.0f} g (full tank) vs cap "
        f"{m['cap_kg'] * 1e3:.0f} g -> R-08 mass {'PASS' if m['pass'] else 'FAIL'}; D-09 ratio {chk['D-09']['ratio_1g']:.1f} "
        f"-> {'PASS' if chk['D-09']['pass'] else 'FAIL'}; stall {res['stall']['v_stall_full']:.1f} m/s (full tank); "
        f"T/W {chk['thrust_to_weight']['value']:.2f}."))
    return {"passed": passed, "requirements": {"R-08": passed}, "result": res, "dir": str(out)}
