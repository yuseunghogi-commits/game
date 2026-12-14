"""S15 — tip-fin sizing sweep (Gate-1 decision 4): the directional-stability
target and why.

The plain swept wing is close to directionally neutral, and liquid steering has
little rolling moment to spare: its maximum rolling-moment coefficient equals
the dihedral effect of only a few degrees of sideslip.  Sideslip therefore has
to be removed quickly by weathercock stability, not fought with the roll loop.

The sweep varies the total fin height.  How much of the fin hangs below the
wing is set by the belly-landing tip-strike rule (Gate-2 decision A), so the
taller fins are mostly above the wing and add dihedral effect; the flights of
the sweep include it.  For every height the aircraft is re-balanced and flown
in LIQUID_FULL:

  * a 4 m/s side gust (0.5 s rise, 2 s hold) in still air,
  * straight flight in turbulence at 1x and 2x the R-02 intensity,
  * the R-01 bank step and R-02/R-03 turns in both directions.

Sizing rule (stated in the report):

1. Functional minimum: the smallest C_n_beta in the sweep at which R-01..R-03
   are met, the bank excursion in the 4 m/s side gust stays within a third of
   the 45 deg guard, and the roll piston is at its end stop less than 10 % of
   the time at twice the R-02 turbulence.
2. Robustness: the fin and pod contributions are estimates.  The chosen height
   must still reach the functional minimum when the fins deliver only
   ``aero.fin_effectiveness_low`` of their estimated C_n_beta and the pod's
   destabilising moment is ``aero.pod_cn_beta_high`` times the estimate.
3. Lying on the belly skid, the aircraft must be able to roll
   ``launch_landing.rules.tip_strike_roll_min_deg`` before a fin touches.

The nominal C_n_beta of the chosen height, rounded down, is the design target.

The flights use the pitch end stops at their operating setting
(``pitch_loop.end_stop.fraction_after_np``) in every variant.  With the
commissioning setting the pitch loop runs out of travel in the 25 deg turn and
the pitch-saturation guard ends the turn (S17); that is a property of the stop
setting, not of the fins, and would hide what the sweep is looking for.
"""
from __future__ import annotations

import copy

from .. import metrics, sizing
from .. import trim as trimlib
from ..aero import aero_model
from .. import launch as launchlib
from ..geometry import fin_geometry
from ..mass_model import MassModel
from .common import *  # noqa: F401,F403
from .s05_gust import _shape

NAME = "s15_fin_sizing"
ASSERTS: list[str] = []
HEIGHTS = (0.0, 0.06, 0.10, 0.14, 0.17, 0.20, 0.24, 0.28)
N_SEED = 4
DURATION = 42.0
GUST = 4.0


def one_height(cfg, height: float) -> dict:
    c = copy.deepcopy(cfg)
    c["tip_fins"]["height_m"] = float(height)
    if "end_stop" in c["pitch_loop"]:         # operating setting of the pitch end stops (see the module docstring);
        c["pitch_loop"]["end_stop"]["state"] = "np_measured"   # the sizing solver below sets the fraction that goes with it
    calc = sizing.solve_calc_values(c, size_hydraulics=False)
    aero, mm = aero_model(c), MassModel(c)
    mp = mm.properties(0, 0, sizing.nominal_fill(c))
    v_ref = float(c["flight"]["v_ref"])
    cl = trimlib.level_cl(c, mp, aero, v_ref)
    d = sizing.directional_summary(c, aero, mp, cl)
    fin = fin_geometry(c)
    q = sizing.dyn_pressure(c, v_ref)
    izz = mp.inertia[2, 2]
    row = {"fin_height_m": height, "fin_area_each_cm2": fin.area * 1e4, "fin_mass_total_g": 1e3 * dict(mp.group_masses()).get("tip_fins", 0.0),
           "Cn_beta_cg": d["Cnb_total_cg"], "Cn_beta_fins": d["Cnb_fins"], "Cn_beta_pod": d["Cnb_pod"],
           "Cn_beta_cg_pessimistic": d["Cnb_total_cg"] - (1.0 - float(c["aero"]["fin_effectiveness_low"])) * d["Cnb_fins"]
           + (float(c["aero"]["pod_cn_beta_high"]) - 1.0) * d["Cnb_pod"],
           "Cl_beta": d["Clb_total"], "Cn_r": aero.lateral("Cnr", cl),
           "CD0_total": aero.cd0_total, "spray_capacity_mL": calc["tank_max_m3"] * 1e6,
           "dutch_roll_freq_hz": float(np.sqrt(max(q * aero.wing.area * aero.wing.span * d["Cnb_total_cg"] / izz, 0.0)) / (2 * np.pi)),
           "beta_that_uses_all_roll_authority_deg": float(np.degrees(
               sizing.roll_moment(c, mm)["total_Nm"] / (q * aero.wing.area * aero.wing.span) / max(abs(d["Clb_total"]), 1e-9)))}
    row["fin_fraction_above"] = float(c["tip_fins"]["fraction_above"])
    row["fin_below_wing_mm"] = 1e3 * fin.z_bottom if fin.area > 0 else 0.0
    if launchlib.enabled(c):
        row["roll_to_tip_strike_deg"] = launchlib.protection_checks(c, mm)["roll_to_tip_strike_deg"]
    # flights
    n = 1 + 2 * N_SEED + 2 + 2 * N_SEED
    i_gust, i_str, i_step, i_turn = 0, slice(1, 1 + 2 * N_SEED), slice(1 + 2 * N_SEED, 3 + 2 * N_SEED), slice(3 + 2 * N_SEED, n)
    sig = np.zeros(n)
    sig[i_str] = np.tile([1.0, 2.0], N_SEED)
    sig[i_turn] = 1.0
    gust_idx = np.zeros(n, dtype=int)
    gust_idx[i_str] = np.repeat(np.arange(N_SEED), 2)
    gust_idx[i_turn] = np.repeat(np.arange(N_SEED), 2)
    bank = np.radians(float(c["requirements"]["R-02"]["bank_deg"]))
    target = np.zeros(n)
    target[i_step] = [bank, -bank]
    target[i_turn] = np.tile([bank, -bank], N_SEED)
    sim = start(c, n, turbulence_on=True, seed=1515, gust_index=gust_idx, sigma_scale=sig)
    mask = np.zeros((n, 4))
    mask[i_gust, 1] = GUST
    from .s05_gust import T_GUST
    sim.gust_extra = lambda t: mask * _shape(t)
    log = sim.run(DURATION, engage(2) + [(T_CMD, lambda s: s.set_cmd(phi=target))])
    t = log["t"]
    deg = np.degrees
    w = t >= T_GUST
    row.update({"side_gust_bank_peak_deg": float(np.abs(deg(log["phi"][i_gust, w])).max()),
                "side_gust_sideslip_peak_deg": float(np.abs(deg(log["beta"][i_gust, w])).max()),
                "side_gust_roll_piston_peak": float(np.abs(log["xr_cmd"][i_gust, w]).max())})
    wa = t >= T_CMD
    for k, sc in enumerate((1.0, 2.0)):
        idx = np.arange(n)[i_str][k::2]
        row[f"bank_rms_x{sc:g}_deg"] = float(np.sqrt((deg(log["phi"][idx][:, wa]) ** 2).mean()))
        row[f"roll_piston_saturated_x{sc:g}_pct"] = float(100 * (np.abs(log["xr_cmd"][idx][:, wa]) > 0.98).mean())
    st = metrics.bank_step(t, log["phi"][i_step], T_CMD, target[i_step], float(c["requirements"]["R-01"]["settle_band_deg"]))
    r1 = c["requirements"]["R-01"]
    row["step_overshoot_pct"] = float(100 * st["overshoot"].max())
    row["step_settle_s"] = float(st["settle_s"].max())
    sub = {k: (v[i_turn] if isinstance(v, np.ndarray) and v.ndim >= 1 and v.shape[0] == n else v) for k, v in log.items()}
    tm = metrics.turn_metrics(sub, T_CMD, target[i_turn], v_ref, H0)
    r2, r3 = c["requirements"]["R-02"], c["requirements"]["R-03"]
    ok_turn = tm["captured"] & tm["completed"] & ~tm["tripped"] & (tm["bank_err_max"] <= r2["tolerance_deg"] + 1e-6) \
        & (tm["v_err_max"] <= r3["airspeed_tol"]) & (tm["h_err_max"] <= r3["altitude_tol_m"])
    row["turn_bank_err_deg"] = float(tm["bank_err_settled"].max())
    row["turn_airspeed_err_mps"] = float(tm["v_err_max"].max())
    row["guard_trips"] = int((log["reason_final"] != 0).sum())
    row["R-01..03_in_sweep"] = bool(ok_turn.all() and st["overshoot"].max() <= r1["overshoot_max"] and st["settle_s"].max() <= r1["settle_time_s"]
                                    and row["guard_trips"] == 0)
    return row


def choose(rows, cfg) -> dict:
    guard = float(cfg["control"]["guard"]["bank_max_deg"])
    ok = [r for r in rows if r["R-01..03_in_sweep"] and r["side_gust_bank_peak_deg"] <= guard / 3.0 and r["roll_piston_saturated_x2_pct"] < 10.0]
    if not ok:
        return {"minimum": None, "chosen": None}
    minimum = min(ok, key=lambda r: r["fin_height_m"])
    rule = float(cfg["launch_landing"]["rules"]["tip_strike_roll_min_deg"]) if launchlib.enabled(cfg) else 0.0
    robust = [r for r in ok if r["Cn_beta_cg_pessimistic"] >= minimum["Cn_beta_cg"] and r.get("roll_to_tip_strike_deg", 1e9) >= rule - 1e-6]
    return {"minimum": minimum, "chosen": min(robust, key=lambda r: r["fin_height_m"]) if robust else None}


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    rows = [one_height(cfg, h) for h in HEIGHTS]
    report.write_csv(out / "fin_sweep.csv", rows)
    pick = choose(rows, cfg)
    current = float(cfg["tip_fins"]["height_m"])
    cur = min(rows, key=lambda r: abs(r["fin_height_m"] - current))

    fig, axs = plt.subplots(2, 3, figsize=(15, 7.5))
    h = [r["fin_height_m"] * 1e3 for r in rows]
    plots = (("Cn_beta_cg", "C_n_beta about the CG [1/rad]", None), ("side_gust_bank_peak_deg", f"bank peak in a {GUST:.0f} m/s side gust [deg]", 15.0),
             ("roll_piston_saturated_x2_pct", "roll piston at end stop, 2x R-02 turbulence [%]", 10.0),
             ("bank_rms_x1_deg", "bank r.m.s. in R-02 turbulence [deg]", None), ("turn_bank_err_deg", "bank error in the turn [deg]", 5.0),
             ("fin_mass_total_g", "fin mass, both [g]", None))
    for ax, (key, label, lim) in zip(axs.ravel(), plots):
        ax.plot(h, [r[key] for r in rows], "o-", color=C["liquid"])
        if lim is not None:
            ax.axhline(lim, color=C["elevon"], ls="--", lw=0.9)
        if pick["chosen"]:
            ax.axvline(pick["chosen"]["fin_height_m"] * 1e3, color=C["green"], lw=1.2)
        ax.set_xlabel("total fin height [mm]")
        ax.set_ylabel(label, fontsize=8)
        ax.grid(alpha=0.3)
    fig.suptitle(f"S15 tip-fin sizing sweep in LIQUID_FULL ({cfg['meta']['variant']}); green = chosen height, dashed = limit", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "fin_sweep.png", dpi=130)
    plt.close(fig)

    cols = ["fin_height_m", "fin_area_each_cm2", "fin_mass_total_g", "Cn_beta_cg", "Cn_beta_cg_pessimistic", "Cl_beta",
            "beta_that_uses_all_roll_authority_deg",
            "dutch_roll_freq_hz", "side_gust_bank_peak_deg", "side_gust_sideslip_peak_deg", "side_gust_roll_piston_peak",
            "bank_rms_x1_deg", "roll_piston_saturated_x2_pct", "step_settle_s", "turn_bank_err_deg", "turn_airspeed_err_mps",
            "fin_fraction_above", "fin_below_wing_mm", "roll_to_tip_strike_deg", "spray_capacity_mL", "guard_trips", "R-01..03_in_sweep"]
    md = header("S15 tip-fin sizing: the directional-stability target (Gate-1 decision 4)", cfg) + [
        "## Why liquid steering needs weathercock stability", "",
        f"The roll loop's full rolling moment equals the dihedral effect of only {cur['beta_that_uses_all_roll_authority_deg']:.1f} deg of sideslip "
        f"(C_l_beta = {cur['Cl_beta']:.3f} /rad).  Elevons have about ten times that authority (D-09) and can simply hold the wings level against "
        "a sideslip; the liquid loop cannot.  The aircraft therefore has to turn its nose into a side gust by itself and quickly.  Fins "
        "placed symmetrically above and below the wing tip would add C_n_beta and yaw damping without adding dihedral effect; with "
        "belly landings most of the fin has to be above the wing (rule 3 below), which adds some.", "",
        "## Sweep", "",
        f"Flown with the pitch end stops at their operating setting ({100 * cfg['pitch_loop']['end_stop']['fraction_after_np']:.0f} % of the "
        "stroke) in every variant: with the commissioning setting the pitch loop runs out of travel in the 25 deg turn (S17), which is "
        "not a property of the fins.", "", report.md_table(rows, cols, 3), "",
        "## Sizing rule and result", "",
        f"1. Functional minimum: smallest C_n_beta in the sweep that meets R-01..R-03, keeps the bank excursion in a {GUST:.0f} m/s side gust "
        f"within one third of the {cfg['control']['guard']['bank_max_deg']:.0f} deg guard, and leaves the roll piston at its end stop less than "
        "10 % of the time at twice the R-02 turbulence.",
        f"2. Robustness: the fin and pod contributions are estimates, so the chosen height must still reach that minimum with the fins at "
        f"{100 * cfg['aero']['fin_effectiveness_low']:.0f} % of their estimated effect and the pod's destabilising moment at "
        f"{cfg['aero']['pod_cn_beta_high']:g} times the estimate (column `Cn_beta_cg_pessimistic`).",
        f"3. Belly landing (Gate-2 decision A): lying on the skid, the aircraft can roll at least "
        f"{cfg['launch_landing']['rules']['tip_strike_roll_min_deg']:g} deg before a fin touches.  This fixes how much of the fin may "
        "hang below the wing (`tip_fins.fraction_above`, CALC); the rest is above the wing and adds dihedral effect "
        "(column `Cl_beta`), which the flights of this sweep include.", ""]
    if pick["chosen"]:
        mn, ch = pick["minimum"], pick["chosen"]
        md += [f"- Functional minimum: C_n_beta = {mn['Cn_beta_cg']:.3f} /rad (reached at {mn['fin_height_m'] * 1e3:.0f} mm with nominal estimates); "
               f"without fins the aircraft is directionally unstable (C_n_beta = {rows[0]['Cn_beta_cg']:+.3f}) and departs.",
               f"- **Chosen: {ch['fin_height_m'] * 1e3:.0f} mm total height, {ch['fin_area_each_cm2']:.0f} cm2 per fin, "
               f"C_n_beta = {ch['Cn_beta_cg']:.3f} /rad about the CG (pessimistic {ch['Cn_beta_cg_pessimistic']:.3f})** — design target "
               f"`aero.cn_beta_target` = {np.floor(ch['Cn_beta_cg'] * 100) / 100:.2f} /rad.",
               f"- YAML now: height {current * 1e3:.0f} mm, target {cfg['aero']['cn_beta_target']} /rad "
               f"-> {'consistent' if abs(ch['fin_height_m'] - current) < 1e-6 else 'UPDATE tip_fins.height_m / aero.cn_beta_target'}.",
               f"- Cost of the chosen fins: {ch['fin_mass_total_g']:.0f} g, C_D0 {ch['CD0_total'] - rows[0]['CD0_total']:+.4f}; "
               f"{100 * ch['fin_fraction_above']:.0f} % of the height above the wing ({ch['fin_below_wing_mm']:.0f} mm below it): on the "
               f"skid the aircraft can roll {ch.get('roll_to_tip_strike_deg', float('nan')):.1f} deg before a fin touches.", ""]
    else:
        md += ["**No height in the sweep meets the rule.**", ""]
    md += ["The fin lift slope (Helmbold with an end-plate factor), the pod's destabilising yaw coefficient and the sidewash factor are "
           f"estimates (TODO-VERIFY); the Monte Carlo study multiplies C_n_beta by a factor sampled over {cfg['monte_carlo']['cn_beta_scale']}.", "",
           "Files: `fin_sweep.csv`, `fin_sweep.png`.", ""]
    write_md(out, "s15.md", md)
    ch = pick["chosen"]
    report.update_summary(NAME, cfg, (
        f"fin height sweep {HEIGHTS[0] * 1e3:.0f}-{HEIGHTS[-1] * 1e3:.0f} mm: without fins C_n_beta {rows[0]['Cn_beta_cg']:+.3f}, side-gust bank peak "
        f"{rows[0]['side_gust_bank_peak_deg']:.0f} deg; " + (f"chosen {ch['fin_height_m'] * 1e3:.0f} mm -> C_n_beta {ch['Cn_beta_cg']:.3f}/rad, "
        f"side-gust bank peak {ch['side_gust_bank_peak_deg']:.1f} deg, piston saturation at 2x turbulence {ch['roll_piston_saturated_x2_pct']:.1f} %."
        if ch else "no height meets the rule.")))
    return {"passed": bool(ch) and abs(ch["fin_height_m"] - current) < 1e-6, "requirements": {}, "rows": rows, "pick": pick, "dir": str(out)}
