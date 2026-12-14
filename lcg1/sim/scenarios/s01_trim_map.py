"""S1 — trim map over piston positions and spray fill; asserts R-05.

For every combination of roll piston, pitch piston and spray fill:
mass, CG, static margin, inertia; the LIQUID_FULL trim (elevons frozen at the
reference deflection, D-08) and the ELEVON-mode trim deflection at v_ref; the
1 g rolling moment of the lateral CG offset and the elevon needed to hold it.

R-05: static margin inside the allowed window and build asymmetry inside the
roll-loop authority, in all corners, with and without the spray-bag position
errors of section 5.4.
"""
from __future__ import annotations

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from .. import report, sizing
from .. import trim as trimlib
from ..aero import aero_model
from ..mass_model import MassModel

NAME = "s01_trim_map"
ASSERTS = ["R-05"]


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    aero, mm = aero_model(cfg), MassModel(cfg)
    k, lim = cfg["constants"], cfg["limits"]
    wg = aero.wing
    f_nom = sizing.nominal_fill(cfg)
    v_ref = float(cfg["flight"]["v_ref"])
    band = sizing.speed_band(cfg)

    mp_ref = mm.properties(0, 0, f_nom)
    de_ref = trimlib.trim_elevon(cfg, aero, mp_ref, v_ref)["de"]
    stall = sizing.stall_speeds(cfg, mm)  # elevon-trimmed C_Lmax basis (Gate-1 decision 5)
    v_stall_full, v_guard = stall["v_stall_full"], stall["v_guard"]
    throw = float(cfg["wing"]["elevon"]["roll_throw_deg"])

    fills = sorted({0.0, f_nom, 1.0})  # the reference fill equals the full tank when the capacity rule sets both
    stop = sizing.pitch_stop(cfg)   # mechanical end-stop setting of the pitch carriage (share of the stroke each way)
    xps = np.linspace(-stop, stop, 9)
    rows = []
    for f_s in fills:
        for x_p in xps:
            for x_r in (-1.0, 0.0, 1.0):
                mp = mm.properties(x_r, x_p, f_s)
                liq = trimlib.trim_liquid(cfg, aero, mp, de_ref)
                elv = trimlib.trim_elevon(cfg, aero, mp, v_ref)
                m_roll = mp.mass * k["g"] * mp.cg[1]
                v_use = liq["v"] if np.isfinite(liq["v"]) else v_ref
                m_el_max = sizing.elevon_roll_moment(cfg, aero, v_use, throw, liq["CL"])
                rows.append({
                    "f_s": f_s, "x_p": x_p, "x_r": x_r, "mass_kg": mp.mass,
                    "x_cg_mm": mp.cg[0] * 1e3, "y_cg_mm": mp.cg[1] * 1e3, "z_cg_mm": mp.cg[2] * 1e3,
                    "static_margin_pct": 100 * liq["static_margin"],
                    "Ixx": mp.inertia[0, 0], "Iyy": mp.inertia[1, 1], "Izz": mp.inertia[2, 2], "Ixz": mp.inertia[0, 2],
                    "liquid_trim_v": liq["v"], "liquid_trim_alpha_deg": np.degrees(liq["alpha"]), "liquid_trim_CL": liq["CL"],
                    "liquid_trim_thrust_N": liq["thrust_N"],
                    "liquid_trim_above_guard": bool(np.isfinite(liq["v"]) and liq["v"] >= v_guard),
                    "elevon_trim_de_deg_at_vref": np.degrees(elv["de"]),
                    "elevon_trim_alpha_deg_at_vref": np.degrees(elv["alpha"]),
                    "roll_moment_1g_Nm": m_roll,
                    "steady_roll_rate_dps": np.degrees(sizing.roll_rate_steady(cfg, aero, m_roll, v_use, liq["CL"])),
                    "elevon_to_hold_deg": throw * m_roll / m_el_max,
                })
    report.write_csv(out / "trim_map.csv", rows)

    # ---- R-05 corners -------------------------------------------------------
    r05 = sizing.r05_check(cfg, aero, mm)
    corners = sizing.enumerate_corners(cfg, aero, mm)
    for c in corners:
        c["static_margin_pct"] = 100 * c.pop("static_margin")
    n_corners = len({(c["f_s"], c["x_p"], c["x_r"]) for c in corners})
    report.write_csv(out / "corners.csv", corners)
    report.write_json(out / "r05.json", r05)
    passed = bool(r05["pass_nominal"])
    tol_ok = [c["bag_error_mm"] for c in r05["cases"] if c["sm_pass"] and c["lateral_pass"]]

    # ---- figures --------------------------------------------------------------
    colors = {0.0: "#d1242f", f_nom: "#1f6feb", 1.0: "#1a7f37"}
    fig, axs = plt.subplots(1, 2, figsize=(12, 4.6))
    ax = axs[0]
    for f_s in fills:
        sel = [r for r in rows if r["f_s"] == f_s and r["x_r"] == 0.0]
        ax.plot([r["x_p"] for r in sel], [r["liquid_trim_v"] for r in sel], "-o", color=colors[f_s],
                label=f"spray {f_s * cfg['spray']['tank_max_m3'] * 1e6:.0f} mL")
    ax.axhline(v_guard, color="k", ls="--", lw=1)
    ax.text(-0.98, v_guard + 0.1, f"guard {lim['guard_speed_ratio']} V_stall = {v_guard:.1f} m/s", fontsize=8)
    ax.axhline(v_stall_full, color="k", ls=":", lw=1)
    ax.text(-0.98, v_stall_full + 0.1, f"V_stall (full tank) = {v_stall_full:.1f} m/s", fontsize=8)
    ax.axhspan(band[0], band[1], color="#1f6feb", alpha=0.08)
    ax.text(0.98, band[1] + 0.1, f"liquid-mode band {band[0]:.1f}-{band[1]:.1f} m/s", fontsize=8, ha="right")
    ax.set_xlabel("pitch piston x_p  (-1 aft ... +1 forward)")
    ax.set_ylabel("LIQUID_FULL trim airspeed [m/s]")
    ax.set_title(f"Trim speed with elevons frozen at {np.degrees(de_ref):.1f} deg")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8)
    ax = axs[1]
    for f_s in fills:
        sel = [r for r in rows if r["f_s"] == f_s and r["x_r"] == 0.0]
        ax.plot([r["x_p"] for r in sel], [r["static_margin_pct"] for r in sel], "-o", color=colors[f_s],
                label=f"spray {f_s * cfg['spray']['tank_max_m3'] * 1e6:.0f} mL")
    ax.axhspan(100 * lim["static_margin_min"], 100 * lim["static_margin_max"], color="#1a7f37", alpha=0.08)
    for c in r05["cases"]:
        if c["bag_error_mm"] > 0:
            ax.plot([-stop, stop], [100 * c["sm_min"], 100 * c["sm_max"]], "x", color="#6e7781")
            ax.text(1.02 * stop, 100 * c["sm_max"], f"bag +-{c['bag_error_mm']:.0f} mm", fontsize=7, va="center")
    ax.set_xlim(-1.1, 1.35)
    ax.set_xlabel("pitch piston x_p")
    ax.set_ylabel("static margin [% MAC]")
    ax.set_title("Static margin (R-05 window shaded; x = extremes with bag error)")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8, loc="upper left")
    fig.tight_layout()
    fig.savefig(out / "trim_map.png", dpi=130)
    plt.close(fig)

    fig, axs = plt.subplots(1, 2, figsize=(12, 4.6))
    ax = axs[0]
    speeds = np.linspace(v_stall_full * 1.05, float(cfg["flight"]["v_max"]), 40)
    for x_p, ls in ((-stop, "--"), (0.0, "-"), (stop, ":")):
        mp = mm.properties(0, x_p, f_nom)
        ax.plot(speeds, [np.degrees(trimlib.trim_elevon(cfg, aero, mp, v)["de"]) for v in speeds], ls,
                color="#1f6feb", label=f"x_p = {x_p:+.2f}")
    ax.axhline(-float(cfg["wing"]["elevon"]["pitch_throw_deg"]), color="k", lw=1, ls="--")
    ax.axvline(v_ref, color="#6e7781", lw=1)
    ax.set_xlabel("airspeed [m/s]")
    ax.set_ylabel("elevon trim deflection [deg] (up negative)")
    ax.set_title("ELEVON mode: trim deflection vs speed")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8)
    ax = axs[1]
    xr = np.linspace(-1, 1, 21)
    mom = [mm.properties(x, 0, f_nom).cg[1] * mm.properties(x, 0, f_nom).mass * k["g"] for x in xr]
    ax.plot(xr, mom, color="#1f6feb")
    ax.set_xlabel("roll piston x_r  (-1 left ... +1 right)")
    ax.set_ylabel("rolling moment at 1 g [N.m]", color="#1f6feb")
    ax2 = ax.twinx()
    cl_ref = trimlib.level_cl(cfg, mp_ref, aero, v_ref)
    ax2.plot(xr, [np.degrees(sizing.roll_rate_steady(cfg, aero, m, v_ref, cl_ref)) for m in mom], color="#d1242f", ls="--")
    ax2.set_ylabel(f"steady roll rate at {v_ref:.1f} m/s [deg/s]", color="#d1242f")
    ax.set_title("Lateral authority of the roll loop")
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "trim_elevon_and_roll.png", dpi=130)
    plt.close(fig)

    # ---- report -----------------------------------------------------------------
    aft_worst = min((r for r in rows if abs(r["x_p"] + stop) < 1e-9), key=lambda r: r["liquid_trim_v"])
    aft_margin = aft_worst["liquid_trim_v"] - v_guard
    nom = r05["cases"][0]
    sel0 = {round(float(r["x_p"]) / stop): r for r in rows if r["f_s"] == f_nom and r["x_r"] == 0.0
            and min(abs(abs(r["x_p"]) - stop), abs(r["x_p"])) < 1e-9}
    es = cfg["pitch_loop"].get("end_stop", {})
    md = ["# S1 trim map", "",
          f"Configuration variant: `{cfg['meta']['variant']}`.  Elevon reference trim (v_ref = {v_ref:.1f} m/s, pistons centred, "
          f"nominal spray fill): **{np.degrees(de_ref):.2f} deg**.", "",
          f"- Pitch end stops set to {100 * stop:.0f} % of the stroke each way (`pitch_loop.end_stop`, state "
          f"`{es.get('state', 'n/a')}`; all results below are between these stops).",
          f"- LIQUID_FULL trim speed, pitch piston on the aft stop / centre / on the forward stop: {sel0[-1]['liquid_trim_v']:.1f} / "
          f"{sel0[0]['liquid_trim_v']:.1f} / {sel0[1]['liquid_trim_v']:.1f} m/s (guard {v_guard:.1f} m/s, stall {v_stall_full:.1f} m/s "
          f"on the trimmed C_Lmax {stall['cl_max']:.2f} basis; liquid-mode band {band[0]:.1f}-{band[1]:.1f} m/s).",
          f"- Trim-speed margin to the airspeed guard with the pitch piston full aft: {aft_margin:+.2f} m/s at spray fill "
          f"{aft_worst['f_s'] * cfg['spray']['tank_max_m3'] * 1e6:.0f} mL (worst fill and roll piston position; negative = "
          "the static trim speed at the aft stop is below the guard speed, so the airspeed loop must not sit on that stop).",
          f"- Static margin over all corners: {100 * nom['sm_min']:.2f} .. {100 * nom['sm_max']:.2f} % MAC "
          f"(allowed {100 * lim['static_margin_min']:.0f} .. {100 * lim['static_margin_max']:.0f} %) -> "
          f"{'PASS' if nom['sm_pass'] else 'FAIL'}.",
          f"- Lateral CG authority of the roll loop: +-{nom['lateral_authority_mm']:.1f} mm.", "",
          "## R-05 with spray-bag position error", "",
          report.md_table([{"bag error [mm]": c["bag_error_mm"], "SM min [%]": 100 * c["sm_min"], "SM max [%]": 100 * c["sm_max"],
                            "SM ok": c["sm_pass"], "lateral offset [mm]": c["lateral_asymmetry_mm"],
                            "share of roll authority [%]": 100 * c["lateral_fraction"], "lateral ok": c["lateral_pass"]}
                           for c in r05["cases"]]), "",
          f"Files: `trim_map.csv` (full grid), `corners.csv` ({n_corners} distinct corners), `r05.json`, `trim_map.png`, "
          "`trim_elevon_and_roll.png`.", ""]
    (out / "trim_map.md").write_text("\n".join(md), encoding="utf-8")
    report.update_summary(NAME, cfg, (
        f"elevon trim {np.degrees(de_ref):.1f} deg for {v_ref:.1f} m/s; LIQUID_FULL trim speed "
        f"{sel0[-1]['liquid_trim_v']:.1f}-{sel0[1]['liquid_trim_v']:.1f} m/s between the pitch end stops ({100 * stop:.0f} % of the "
        f"stroke; guard {v_guard:.1f}); "
        f"static margin {100 * nom['sm_min']:.1f}-{100 * nom['sm_max']:.1f} % over {n_corners} corners -> R-05 "
        f"{'PASS' if passed else 'FAIL'}; passes with bag error up to {max(tol_ok) if tol_ok else 'none'} mm."))
    return {"passed": passed, "requirements": {"R-05": passed}, "r05": r05, "de_ref_deg": float(np.degrees(de_ref)),
            "v_guard": v_guard, "aft_stop_margin_mps": float(aft_margin), "n_corners": n_corners, "rows": rows, "dir": str(out)}
