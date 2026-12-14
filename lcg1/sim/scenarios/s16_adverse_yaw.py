"""S16 — elevon adverse yaw: which sign is right (Gate-1 decision 4).

At Gate 1 the two lattice methods disagreed on the sign of the yawing moment
produced by differential elevon, C_n_delta_a.  This scenario documents the
resolution:

1. Hand checks in STABILITY axes (x along the flight path), independent of both
   lattices: strip theory and Glauert lifting-line theory, first for the plain
   elliptic wing (closed form) and then with this wing's washout and elevon
   span (sim/checks.py).
2. Both lattices against the lifting-line result — on the design wing and on
   the same wing without sweep, where lifting-line theory is valid.
3. The conversion to aircraft BODY axes (what the 6-DOF model uses) and the
   profile-drag part with the elevons trimmed up.
4. Flight check: bank steps with the derivative multiplied by -1, 0, 1 and 2 —
   ELEVON mode reacts, LIQUID_FULL does not (frozen elevons).
"""
from __future__ import annotations

import copy

from .. import checks, metrics
from .. import trim as trimlib
from ..aero import AeroBatch, aero_model, have_asb, lattice_derivatives
from ..mass_model import MassModel
from ..sizing import nominal_fill
from .common import *  # noqa: F401,F403

NAME = "s16_adverse_yaw"
ASSERTS: list[str] = []
CLS = (0.0, 0.2, 0.3, None, 0.6, 0.8)   # None = cruise


def estimates(cfg) -> dict:
    aero = aero_model(cfg)
    raw_b = lattice_derivatives(cfg, "builtin")
    asb = have_asb()
    raw_a = lattice_derivatives(cfg, "asb") if asb else None
    ar = aero.wing.aspect_ratio
    mm = MassModel(cfg)
    mp = mm.properties(0, 0, nominal_fill(cfg))
    v_ref = float(cfg["flight"]["v_ref"])
    tr = trimlib.trim_elevon(cfg, aero, mp, v_ref)
    batch = AeroBatch(cfg, 1, model=aero)
    bs = checks.glauert_basis(cfg)
    flat = copy.deepcopy(cfg)
    flat["wing"]["sweep_c4_deg"] = 0.0
    raw_b0 = lattice_derivatives(flat, "builtin")
    raw_a0 = lattice_derivatives(flat, "asb") if asb else None
    bs0 = checks.glauert_basis(flat)
    rows, rows0, body = [], [], []
    for cl in CLS:
        cl = float(tr["CL"]) if cl is None else cl
        ll = checks.yaw_roll_ratio(cfg, cl, bs)
        row = {"CL": cl, "strip_elliptic": -cl / (np.pi * ar), "lifting_line_elliptic": -3.0 * cl / (np.pi * ar),
               "strip_with_washout": ll["strip"], "lifting_line_with_washout": ll["ratio"],
               "builtin_lattice": checks.lattice_yaw_roll_ratio(raw_b, cl)}
        row0 = {"CL": cl, "lifting_line": checks.yaw_roll_ratio(flat, cl, bs0)["ratio"], "builtin_lattice": checks.lattice_yaw_roll_ratio(raw_b0, cl)}
        if asb:
            row["aerosandbox_lattice"] = checks.lattice_yaw_roll_ratio(raw_a, cl, backend_raw=True)
            row0["aerosandbox_lattice"] = checks.lattice_yaw_roll_ratio(raw_a0, cl, backend_raw=True)
        rows.append(row)
        rows0.append(row0)
        alpha = (cl - aero.CL0) / aero.CLa
        cl_b, cn_b = aero.lat["Clda_k0"] + aero.lat["Clda_k1"] * cl, aero.lat["Cnda_k0"] + aero.lat["Cnda_k1"] * cl
        body.append({"CL": cl, "alpha_body_deg": float(np.degrees(alpha)), "Cl_da_body": cl_b, "Cn_da_body": cn_b,
                     "Cn_da_stability": cn_b * np.cos(alpha) - cl_b * np.sin(alpha)})
    de = float(tr["de"])
    # profile-drag part at the trimmed elevon angle: Cn = (dCd_right - dCd_left) y_f / b with dCd = k delta^2 * area fraction
    cn_profile = -4.0 * batch.k_flap * batch.flap_area_frac * de * batch.flap_y / batch.b
    i_cr = CLS.index(None)
    cruise = rows[i_cr]
    total_body = aero.eta_ctl * body[i_cr]["Cn_da_body"] + cn_profile
    dev_b = max(abs(r["builtin_lattice"] - r["lifting_line"]) for r in rows0)
    dev_a = max(abs(r["aerosandbox_lattice"] - r["lifting_line"]) for r in rows0) if asb else None
    return {"rows": rows, "unswept": rows0, "body": body, "aspect_ratio": ar, "de_trim_deg": float(np.degrees(de)),
            "Cn_da_profile": float(cn_profile), "Cn_da_model_body": float(total_body),
            "Cl_da_model": float(aero.eta_ctl * body[i_cr]["Cl_da_body"]), "eta_ctl": aero.eta_ctl, "cruise": cruise,
            "cruise_body": body[i_cr], "asb_available": bool(asb), "dev_builtin_unswept": dev_b, "dev_asb_unswept": dev_a,
            "alpha_l0_deg": float(np.degrees(aero.alpha_l0)), "washout_A3": checks.yaw_roll_ratio(cfg, 0.0, bs)["A3"]}


def flight_check(cfg):
    scales = (-1.0, 0.0, 1.0, 2.0)
    level = np.array([0] * len(scales) + [2] * len(scales))
    n = len(level)
    sc = np.array(scales * 2)
    bank = np.radians(float(cfg["requirements"]["R-01"]["bank_deg"]))
    sim = start(cfg, n, perturb={"aero_scales": {"Cnda": sc}})
    ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2)), (T_CMD, lambda s: s.set_cmd(phi=bank))]
    log = sim.run(20.0, ev)
    st = metrics.bank_step(log["t"], log["phi"], T_CMD, np.full(n, bank), float(cfg["requirements"]["R-01"]["settle_band_deg"]))
    w = log["t"] >= T_CMD
    rows = [{"controller": "ELEVON" if level[i] == 0 else "LIQUID_FULL", "Cn_da_multiplier": sc[i],
             "sideslip_peak_deg": float(np.degrees(log["beta"][i, w]).max()), "sideslip_min_deg": float(np.degrees(log["beta"][i, w]).min()),
             "overshoot_pct": 100 * st["overshoot"][i], "settle_s": st["settle_s"][i]} for i in range(n)]
    return rows, log


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    est = estimates(cfg)
    rows_f, log = flight_check(cfg)
    report.write_csv(out / "adverse_yaw.csv", est["rows"])
    report.write_csv(out / "adverse_yaw_unswept.csv", est["unswept"])
    report.write_csv(out / "adverse_yaw_body_axes.csv", est["body"])
    report.write_csv(out / "flight_check.csv", rows_f)
    c = est["cruise"]
    asb = est["asb_available"]
    liq = [r for r in rows_f if r["controller"] == "LIQUID_FULL"]
    elv = [r for r in rows_f if r["controller"] == "ELEVON"]
    spread_liq = max(r["settle_s"] for r in liq) - min(r["settle_s"] for r in liq)
    beta_liq = max(abs(r["sideslip_peak_deg"] - liq[0]["sideslip_peak_deg"]) for r in liq)
    consistent = bool(est["dev_builtin_unswept"] <= 0.02 and all(
        np.sign(r["builtin_lattice"]) == np.sign(r["lifting_line_with_washout"]) or abs(r["lifting_line_with_washout"]) < 0.01 for r in est["rows"]))

    fig, axs = plt.subplots(1, 3, figsize=(16, 4.6))
    for ax, rows, title, key in ((axs[0], est["rows"], "Design wing (25 deg sweep)", "lifting_line_with_washout"),
                                 (axs[1], est["unswept"], "Same wing without sweep (lifting-line theory valid)", "lifting_line")):
        cls = [r["CL"] for r in rows]
        if "lifting_line_elliptic" in rows[0]:
            ax.plot(cls, [r["lifting_line_elliptic"] for r in rows], ":", color=C["grey"], label="elliptic wing  -3 CL/(pi AR)")
        ax.plot(cls, [r[key] for r in rows], "-", color=C["black"], label="lifting line with washout")
        ax.plot(cls, [r["builtin_lattice"] for r in rows], "o-", color=C["liquid"], label="built-in lattice (used)")
        if asb:
            ax.plot(cls, [r["aerosandbox_lattice"] for r in rows], "s--", color=C["elevon"], label="AeroSandbox lattice (not used)")
        ax.axhline(0, color=C["light"], lw=0.8)
        ax.set_xlabel("lift coefficient CL")
        ax.set_ylabel("C_n / C_l of differential elevon, stability axes")
        ax.set_title(title + "\nnegative = adverse yaw", fontsize=9)
        ax.legend(fontsize=7)
        ax.grid(alpha=0.3)
    ax = axs[2]
    t = log["t"]
    colr = {-1.0: C["purple"], 0.0: C["grey"], 1.0: C["liquid"], 2.0: C["orange"]}
    for i, r in enumerate(rows_f):
        ax.plot(t, np.degrees(log["beta"][i]), "-" if r["controller"] == "LIQUID_FULL" else "--", color=colr[r["Cn_da_multiplier"]], lw=1.1,
                label=f"{r['controller']} x{r['Cn_da_multiplier']:g}")
    ax.set_xlim(T_CMD - 1, T_CMD + 8)
    ax.set_xlabel("time [s]")
    ax.set_ylabel("sideslip [deg]")
    ax.set_title("25 deg bank step with C_n_delta_a x (-1, 0, 1, 2)\nsolid = LIQUID_FULL, dashed = ELEVON", fontsize=9)
    ax.legend(fontsize=6, ncol=2)
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "adverse_yaw.png", dpi=130)
    plt.close(fig)

    sign = "proverse (nose into the roll)" if est["Cn_da_model_body"] * est["Cl_da_model"] > 0 else "adverse (nose out of the roll)"
    cls_t, vals_t = [r["CL"] for r in est["rows"]], [r["builtin_lattice"] for r in est["rows"]]
    cross = float(np.interp(0.0, vals_t[::-1], cls_t[::-1]))
    md = header("S16 elevon adverse yaw — resolving the sign (Gate-1 decision 4)", cfg) + [
        "## 1. Hand check", "",
        "**Strip theory.**  Differential elevon changes the lift of each half wing by +-dL at a spanwise arm y.  The lift vector of "
        "every strip is tilted back by the induced angle alpha_i of the loading that is already there.  The half wing that gains lift "
        "gains drag dD = dL alpha_i, and the pair +-dD at +-y gives a yawing moment against the roll.  For an untwisted elliptic wing "
        "alpha_i = CL / (pi AR) everywhere, so", "",
        "    C_n / C_l = -CL / (pi AR)       (stability axes; negative = nose swings away from the roll = adverse)", "",
        "**Lifting line.**  The deflection also changes the induced angle acting on the base lift, which doubles the effect again: "
        "C_n / C_l = -3 CL / (pi AR), or with the Glauert coefficients C_n / C_l = -(3 A_1 + 5 A_3 + ...).", "",
        f"**This wing.**  The {cfg['wing']['washout_deg']:.0f} deg washout unloads the tips (A_3 = {est['washout_A3']:+.4f} < 0), and the elevons "
        "sit outboard, exactly where the base loading and its induced angle are small.  The 5 A_3 term therefore works against the adverse "
        "yaw: at low lift the yaw is even proverse, and it turns adverse as CL grows.  Numbers from sim/checks.py "
        f"(Glauert series, AR = {est['aspect_ratio']:.2f}, unswept):", "",
        report.md_table(est["rows"], digits=3), "",
        "## 2. Which lattice is right", "",
        "On the wing without sweep lifting-line theory is valid and can referee:", "",
        report.md_table(est["unswept"], digits=3), "",
        f"The built-in lattice stays within {est['dev_builtin_unswept']:.3f} of the lifting-line result over the whole range"
        + (f"; the AeroSandbox lattice is off by up to {est['dev_asb_unswept']:.3f}, with about twice the slope and a zero crossing at a much "
           "higher lift coefficient.  Its yawing moment for a deflected surface is not trustworthy (its other derivatives agree with the "
           "built-in lattice, see sim/tests/test_aero.py)." if asb else "."), "",
        f"**Resolution: the built-in lattice is right, and the sign depends on the lift coefficient.**  On the design wing the induced yaw "
        f"of differential elevon is proverse below CL = {cross:.2f} or so and adverse above; at the cruise lift coefficient {c['CL']:.2f} "
        f"it is adverse with C_n / C_l = {c['builtin_lattice']:.3f} (lifting line {c['lifting_line_with_washout']:.3f}"
        + (f", AeroSandbox {c['aerosandbox_lattice']:.3f}" if asb else "") + ").  The two Gate-1 numbers had different signs because the two "
        "lattices cross zero at different lift coefficients and because one of them was read in body axes (next section).", "",
        "## 3. Body axes and profile drag — what the 6-DOF model uses", "",
        "Rotating the moment vector by the angle of attack, C_n,body = C_n,stab cos(alpha) + C_l,stab sin(alpha).  The rolling moment is "
        "more than ten times the yawing moment, so a few degrees of alpha make the body-axis number positive although the physics in "
        "stability axes is adverse:", "",
        report.md_table(est["body"], digits=3), "",
        f"(The lattice analyses the flat wing; its axes are pitched {-est['alpha_l0_deg']:.2f} deg nose-up relative to the cambered wing at the "
        "same lift.  All lateral derivatives are rotated into aircraft body axes once, in sim/aero.py — a correction introduced with this check.)", "",
        f"Profile drag: the elevons are trimmed {est['de_trim_deg']:.1f} deg (trailing edge up) at v_ref.  Rolling right moves the right "
        "surface further up (more profile drag) and the left one towards neutral (less), which pulls the nose INTO the roll.  With the "
        f"plain-flap estimate dCd = k delta^2 (k = {cfg['aero']['elevon_profile_drag_k']}, TODO-VERIFY): C_n_delta_a,profile = {est['Cn_da_profile']:+.4f} /rad.", "",
        f"Model total at cruise, body axes: C_n_delta_a = {est['Cn_da_model_body']:+.4f} /rad with C_l_delta_a = {est['Cl_da_model']:+.4f} /rad "
        f"(control effectiveness factor {est['eta_ctl']}) -> {sign} in body axes.", "",
        "## 4. Does it matter for the liquid modes?", "",
        report.md_table(rows_f, digits=3), "",
        f"In LIQUID_FULL the elevons do not move, so the result hardly depends on this derivative: settling time changes by "
        f"{spread_liq:.2f} s and the sideslip peak by {beta_liq:.2f} deg over the whole range (-1 .. 2); the small remaining effect comes "
        f"from the frozen differential trim deflection that balances the propeller torque.  In ELEVON mode the sideslip peak moves from "
        f"{min(r['sideslip_peak_deg'] for r in elv):.2f} to {max(r['sideslip_peak_deg'] for r in elv):.2f} deg.  "
        f"The Monte Carlo study (S12) samples the multiplier over {cfg['monte_carlo']['cn_delta_a_scale']}, which covers both signs.", "",
        "Liquid steering itself produces no control-induced yaw: the lift distribution stays symmetric and the rolling moment comes from "
        "the weight offset.  What remains is the yaw due to roll rate (C_n_p), common to both methods.", "",
        "Files: `adverse_yaw.csv`, `adverse_yaw_unswept.csv`, `adverse_yaw_body_axes.csv`, `flight_check.csv`, `adverse_yaw.png`.", ""]
    write_md(out, "s16.md", md)
    report.update_summary(NAME, cfg, (
        f"C_n/C_l of differential elevon at CL {c['CL']:.2f}, stability axes: lifting line {c['lifting_line_with_washout']:.3f}, built-in lattice "
        f"{c['builtin_lattice']:.3f}" + (f", AeroSandbox {c['aerosandbox_lattice']:.3f}" if asb else "")
        + f" (adverse; proverse at low CL because of the washout); unswept check: built-in within {est['dev_builtin_unswept']:.3f} of lifting line"
        + (f", AeroSandbox off by {est['dev_asb_unswept']:.3f}" if asb else "")
        + f"; body-axis model value {est['Cn_da_model_body']:+.4f}/rad; LIQUID_FULL bank step unaffected by the sign (settle spread {spread_liq:.2f} s)."))
    return {"passed": consistent, "requirements": {}, "estimates": est, "flight": rows_f, "dir": str(out)}
