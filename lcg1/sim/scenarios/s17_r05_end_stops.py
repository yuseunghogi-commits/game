"""S17 — R-05 by design (Gate-2 item 10): pitch end stops, battery tray and the
neutral-point measurement that allows the stops to be widened.

A. End-stop setting.  The static margin must stay inside the R-05 window with
   the pitch piston on either stop, the spray tank full or empty and the bag at
   the edge of its tolerance, for every airframe inside the as-built tolerances
   (CG after balancing, neutral point).  The largest setting that does this at
   the worst corner is the initial end-stop setting; a Monte Carlo over the
   same tolerances confirms it and shows how the pass rate falls beyond it.

B. Battery tray: what its travel can correct.

C. Neutral-point measurement with the pitch loop itself, in ELEVON mode: level
   legs at the reference speed with the pitch piston on the aft stop, centred
   and on the forward stop (a known CG shift), and legs at two more speeds
   with the piston centred.  The elevon trim is a straight line in the lift
   coefficient and in the CG shift,

       de = c0 + a (CL - CL_ref) + b dx,   a = SM / C_m,de,   b = CL_ref / (c C_m,de)

   so the distance from the CG to the neutral point is  (a / b) CL_ref  without
   knowing the elevon power.  The "truth" is the 6-DOF trim of each Monte Carlo
   airframe; measurement errors are added to the elevon reading, the airspeed
   and the calibration of the CG shift.  The stops are widened in stages: each
   stage uses the accuracy reached so far to set the stops for the next one.

   What the flight measures is the effective stability dCm/dCL, which contains
   more than the fore-aft distance: the CG lies below the wing plane, so the
   forward tilt of the lift vector adds a stabilising moment and the drag a
   destabilising one.  R-05 is written on the geometric static margin, so the
   estimate is corrected by the difference the nominal model predicts for the
   same legs (``vertical_offset_correction``); what is left of it from airframe
   to airframe is part of the reported error.

D. Trim-check tolerance against what the elevon linkage can resolve (item 11).
"""
from __future__ import annotations

import copy

from .. import montecarlo as mc
from .. import sizing
from ..aero import aero_model
from ..flight import FlightSim
from ..mass_model import MassModel
from .common import *  # noqa: F401,F403
from .s12_monte_carlo import static_r05

NAME = "s17_r05_end_stops"
LARGE_SAMPLE_UP_TO = 0.60    # the large static sample covers the settings up to this share of the stroke
ASSERTS = ["R-05"]
N_STAGE = 4


def _state(cfg, state):
    c = copy.deepcopy(cfg)
    c["pitch_loop"]["end_stop"]["state"] = state
    return c


def stop_for_error(cfg, aero, mm, err_m: float) -> float:
    """Largest end-stop setting (rounded down to the step) for a CG-to-neutral-point distance known within +-err_m."""
    c = copy.deepcopy(cfg)
    c["monte_carlo"]["cg_x_m"], c["monte_carlo"]["x_np_m"] = 0.0, float(err_m)
    return sizing.end_stop_fractions(c, aero, mm)["as_built"]["fraction"]


def compliance(cfg, state: str, fractions, n: int, seed: int) -> list[dict]:
    c = _state(cfg, state)
    smp = mc.sample(c, n, seed, nominal_first=False)
    rows = []
    for f in fractions:
        r = static_r05(c, smp["perturb"], n, stop=float(f))
        rows.append({"tolerances": state, "end_stop_fraction": float(f), "R05_pass_pct": 100.0 * float(r["R-05"].mean()),
                     "sm_lowest_pct": float(r["sm_min_pct"].min()), "sm_highest_pct": float(r["sm_max_pct"].max()),
                     "airframes": n, "airframes_outside": int((~r["R-05"]).sum())})
    return rows


def largest_full_compliance(rows) -> float | None:
    """Largest end-stop setting of ``rows`` up to which every sampled airframe is inside the R-05 window."""
    best = None
    for r in sorted(rows, key=lambda x: x["end_stop_fraction"]):
        if r["airframes_outside"] > 0:
            break
        best = float(r["end_stop_fraction"])
    return best


class Truth:
    """True elevon trims of the Monte Carlo airframes for the legs of the measurement (cached per end-stop setting)."""

    def __init__(self, cfg, n, seed):
        self.cfg, self.n = _state(cfg, "as_built"), n
        self.smp = mc.sample(self.cfg, n, seed, nominal_first=True)    # run 0 = nominal airframe (model-based correction)
        self.speeds = [float(v) for v in cfg["monte_carlo"]["np_measurement"]["speeds_mps"]]
        self.v_ref = float(cfg["flight"]["v_ref"])
        self.cache: dict[float, dict] = {}

    def legs(self, stop):
        others = [v for v in self.speeds if abs(v - self.v_ref) > 1e-9]
        return [(-stop, self.v_ref), (0.0, self.v_ref), (stop, self.v_ref)] + [(0.0, v) for v in others]

    def at(self, stop: float) -> dict:
        key = round(float(stop), 4)
        if key in self.cache:
            return self.cache[key]
        cfg = copy.deepcopy(self.cfg)
        cfg["pitch_loop"]["end_stop"]["fraction"] = key
        legs = self.legs(key)
        n, m = self.n, len(legs)
        sim = FlightSim(cfg, n=n * m, perturb=mc.tile(self.smp["perturb"], m))
        xp = np.repeat([l[0] for l in legs], n)
        v = np.repeat([l[1] for l in legs], n)
        sim.pitch.set_x(xp)
        ok = sim.trim(v, H0)
        mass, S, _ = sim.mass_props()
        x_cg = (S[:, 0] / mass).reshape(m, n)
        x_np = sim.aero.model.x_np + np.asarray(self.smp["perturb"]["xnp_shift"], dtype=float)
        out = {"legs": legs, "de": sim.trim_state[:, 1].reshape(m, n), "ok": ok.reshape(m, n).all(axis=0), "mass": mass.reshape(m, n)[1],
               "d_true": x_cg[1] - x_np, "dx_true": x_cg - x_cg[1][None, :], "xp": np.array([l[0] for l in legs]),
               "v": np.array([l[1] for l in legs]), "area": sim.aero.S, "mac": sim.aero.c}
        self.cache[key] = out
        return out


def estimate(cfg, tr: dict, rng, repeatability_deg: float, repeats: int, k_nom: float, ideal: bool = False) -> np.ndarray:
    """Distance CG -> neutral point [m] estimated from noisy leg averages, per airframe."""
    nm = cfg["monte_carlo"]["np_measurement"]
    m, n = tr["de"].shape
    k = cfg["constants"]

    def avg_uniform(half):
        return rng.uniform(-half, half, (repeats, m, n)).mean(axis=0)

    zero = 0.0 if ideal else 1.0
    de = tr["de"] + zero * avg_uniform(np.radians(repeatability_deg))
    scale = 1.0 + zero * rng.uniform(-float(nm["airspeed_scale_error"]), float(nm["airspeed_scale_error"]), n)
    v_meas = tr["v"][:, None] * scale[None, :] + zero * avg_uniform(float(nm["airspeed_noise_mps"]))
    cl = 2.0 * tr["mass"][None, :] * float(k["g"]) / (float(k["rho_air"]) * tr["area"] * v_meas**2)
    cal = 1.0 + zero * rng.uniform(-float(nm["stroke_calibration_error"]), float(nm["stroke_calibration_error"]), n)
    dx = k_nom * tr["xp"][:, None] * cal[None, :]
    cl_ref = cl[1]
    # least squares de = c0 + a (CL - CL_ref) + b dx for every airframe at once
    A = np.stack([np.ones((m, n)), cl - cl_ref[None, :], dx], axis=2).transpose(1, 0, 2)      # (n, m, 3)
    coef = np.linalg.solve(np.einsum("nmi,nmj->nij", A, A), np.einsum("nmi,nm->ni", A, de.T)[:, :, None])[:, :, 0]
    return coef[:, 1] / coef[:, 2] * cl_ref


def measurement_study(cfg, aero, mm, stop0: float) -> dict:
    nm = cfg["monte_carlo"]["np_measurement"]
    n, seed = int(nm["n_airframes"]), int(cfg["monte_carlo"]["seed"]) + 170
    truth = Truth(cfg, n, seed)
    k_nom = float(mm.properties(0, 1.0, sizing.nominal_fill(cfg)).cg[0] - mm.properties(0, 0.0, sizing.nominal_fill(cfg)).cg[0])
    tray = sizing.battery_tray(cfg, mm)
    rng = np.random.default_rng(seed + 1)
    tr0 = truth.at(stop0)
    raw = estimate(cfg, tr0, rng, 0.0, 1, k_nom, ideal=True) - tr0["d_true"]
    corr0 = float(raw[0])                       # nominal airframe: effective minus geometric distance
    bias = raw - corr0
    rows, hist = [], {}
    for rep_deg in nm["elevon_repeatability_deg"]:
        for repeats in nm["repeats"]:
            stop, err = stop0, None
            for stage in range(1, N_STAGE + 1):
                tr = truth.at(stop)
                corr = float((estimate(cfg, tr, rng, 0.0, 1, k_nom, ideal=True) - tr["d_true"])[0])
                e = estimate(cfg, tr, rng, float(rep_deg), int(repeats), k_nom) - corr - tr["d_true"]
                e = e[tr["ok"]]
                bound = float(np.percentile(np.abs(e), 99.7))
                nxt = stop_for_error(cfg, aero, mm, bound + 0.5 * tray["cg_step_m"])
                nxt = max(nxt, stop)       # the stops are never narrowed by a later stage
                legs = len(tr["legs"])
                rows.append({"elevon_repeatability_deg": float(rep_deg), "repeats": int(repeats), "stage": stage,
                             "end_stops_during_stage": stop, "cg_shift_available_mm": 1e3 * 2 * k_nom * stop,
                             "flight_time_min": legs * repeats * float(nm["leg_time_s"]) / 60.0,
                             "np_error_rms_mm": 1e3 * float(np.sqrt(np.mean(e**2))), "np_error_95_mm": 1e3 * float(np.percentile(np.abs(e), 95)),
                             "np_error_997_mm": 1e3 * bound, "end_stops_allowed_after": nxt})
                hist[(float(rep_deg), int(repeats), stage)] = e
                if nxt <= stop + 1e-9:
                    break
                stop = nxt
    return {"rows": rows, "hist": hist, "bias_mm": 1e3 * float(np.abs(bias[tr0["ok"]]).max()), "bias_mean_mm": 1e3 * float(bias[tr0["ok"]].mean()),
            "vertical_offset_correction_mm": 1e3 * corr0,
            "k_nom": k_nom, "n": n, "not_trimmed": int((~tr0["ok"]).sum()), "legs": tr0["legs"]}


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    aero, mm = aero_model(cfg), MassModel(cfg)
    mcfg, es, lim = cfg["monte_carlo"], cfg["pitch_loop"]["end_stop"], cfg["limits"]
    after = mcfg["after_np_measurement"]
    stops = sizing.end_stop_fractions(cfg, aero, mm)
    f0, f1, state = stops["as_built"]["fraction"], stops["np_measured"]["fraction"], es.get("state", "as_built")
    n_static = int(mcfg["np_measurement"]["n_airframes"])
    fractions = [round(x, 2) for x in np.arange(0.20, 1.0001, 0.05)]
    comp = compliance(cfg, "as_built", fractions, n_static, int(mcfg["seed"]) + 171) \
        + compliance(cfg, "np_measured", fractions, n_static, int(mcfg["seed"]) + 172)
    report.write_csv(out / "end_stop_compliance.csv", comp)
    # The tolerances are bounded (uniform), so the share of airframes outside the window above the worst-corner setting is
    # small but not zero: whether a Monte Carlo shows "100 %" there depends on its size.  A large static sample shows it.
    n_large = int(mcfg["np_measurement"].get("n_compliance_large", 0))
    comp_large = compliance(cfg, "as_built", [f for f in fractions if f <= LARGE_SAMPLE_UP_TO + 1e-9], n_large,
                            int(mcfg["seed"]) + 173) if n_large else []
    if comp_large:
        report.write_csv(out / "end_stop_compliance_large_sample.csv", comp_large)
    full_ok = {"sample": {"airframes": n_static, "fraction": largest_full_compliance([r for r in comp if r["tolerances"] == "as_built"])},
               "large_sample": {"airframes": n_large, "fraction": largest_full_compliance(comp_large) if comp_large else None}}

    def rate(state_, f):
        return next(r["R05_pass_pct"] for r in comp if r["tolerances"] == state_ and abs(r["end_stop_fraction"] - f) < 1e-9)

    tray = sizing.battery_tray(cfg, mm)
    study = measurement_study(cfg, aero, mm, f0)
    report.write_csv(out / "np_measurement.csv", study["rows"])
    tol = sizing.trim_check_tolerance(cfg, aero, mm)
    cfg_full = copy.deepcopy(cfg)
    cfg_full["pitch_loop"]["end_stop"]["fraction"] = f1
    tol_full = sizing.trim_check_tolerance(cfg_full, aero, mm)
    report.write_json(out / "end_stops.json", {"stops": stops, "battery_tray": tray, "trim_check": tol, "trim_check_after_np": tol_full,
                                               "np_measurement_bias_mm": study["bias_mm"],
                                               "vertical_offset_correction_mm": study["vertical_offset_correction_mm"]})

    need_mm = 1e3 * (float(after["cg_x_m"]) + float(after["x_np_m"]))
    reach = [r for r in study["rows"] if r["end_stops_allowed_after"] >= f1 - 1e-9]
    best = {}
    for r in study["rows"]:
        key = (r["elevon_repeatability_deg"], r["repeats"])
        best[key] = r            # last stage of each combination
    final = [{"elevon_repeatability_deg": k[0], "repeats": k[1], "stages": r["stage"],
              "total_flight_time_min": sum(x["flight_time_min"] for x in study["rows"]
                                           if (x["elevon_repeatability_deg"], x["repeats"]) == k),
              "np_error_997_mm": r["np_error_997_mm"], "end_stops_reached": r["end_stops_allowed_after"],
              "full_travel": bool(r["end_stops_allowed_after"] >= f1 - 1e-9),
              "within_assumed_accuracy": bool(r["np_error_997_mm"] + 0.5e3 * tray["cg_step_m"] <= need_mm + 1e-9)}
             for k, r in best.items()]
    report.write_csv(out / "np_measurement_summary.csv", final)

    checks = {
        "initial_stops_100pct_as_built": bool(rate("as_built", f0) >= 100.0 - 1e-9),
        "yaml_setting_matches_state": bool(abs(float(es["fraction"]) - stops[state]["fraction"]) < 1e-9),
        "widened_stops_100pct_after_measurement": bool(rate("np_measured", f1) >= 100.0 - 1e-9),
        "battery_tray_fits": bool(tray["fits"]),
        "battery_tray_covers_np_tolerance": bool(tray["covers_np_tolerance"]),
        "np_measurement_can_reach_widened_stops": bool(reach),
        "np_method_error_small": bool(study["bias_mm"] <= 1.0),
    }
    passed = bool(all(checks.values()))

    # ---- figure ----------------------------------------------------------------------------------
    fig, axs = plt.subplots(1, 2, figsize=(12.5, 4.6))
    for st_, col_, lab in (("as_built", C["elevon"], f"as built: CG +-{1e3 * float(mcfg['cg_x_m']):.0f} mm, NP +-{1e3 * float(mcfg['x_np_m']):.0f} mm"),
                           ("np_measured", C["liquid"], f"after the measurement: +-{1e3 * float(after['cg_x_m']):.0f} mm, +-{1e3 * float(after['x_np_m']):.0f} mm")):
        sel = [r for r in comp if r["tolerances"] == st_]
        axs[0].plot([100 * r["end_stop_fraction"] for r in sel], [r["R05_pass_pct"] for r in sel], "-o", color=col_, label=lab)
    axs[0].axvline(100 * f0, color=C["elevon"], ls="--", lw=0.9)
    axs[0].axvline(100 * f1, color=C["liquid"], ls="--", lw=0.9)
    axs[0].set_xlabel("pitch end-stop setting [% of the stroke each way]")
    axs[0].set_ylabel(f"airframes inside the R-05 window [%] ({n_static} per point)")
    axs[0].set_title("R-05 pass rate against the end-stop setting (dashed = chosen settings)", fontsize=9)
    axs[0].legend(fontsize=8)
    axs[0].grid(alpha=0.3)
    cols = [C["green"], C["orange"], C["purple"]]
    reps_all = sorted({r["repeats"] for r in study["rows"]})
    for col_, rep_deg in zip(cols, sorted({r["elevon_repeatability_deg"] for r in study["rows"]})):
        sel = [best[(rep_deg, n_)] for n_ in reps_all]
        axs[1].plot(reps_all, [r["np_error_997_mm"] for r in sel], "-o", color=col_, label=f"elevon reading +-{rep_deg:g} deg")
    axs[1].axhline(need_mm, color=C["grey"], ls="--", lw=0.9)
    axs[1].set_xlabel("number of times the set of legs is flown (last stage)")
    axs[1].set_ylabel("error of the measured CG-to-NP distance, 99.7 % [mm]")
    axs[1].set_title(f"Neutral-point measurement (dashed = accuracy assumed for the widened stops, {need_mm:.0f} mm)", fontsize=9)
    axs[1].set_yscale("log")
    axs[1].legend(fontsize=8)
    axs[1].grid(alpha=0.3, which="both")
    fig.suptitle(f"S17 R-05 by design: end stops and neutral-point measurement ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "end_stops.png", dpi=130)
    plt.close(fig)

    mac = aero.wing.mac
    legs_txt = ", ".join(f"x_p {xp:+.2f} at {v:g} m/s" for xp, v in study["legs"])
    terms = tol["error_terms_deg"]
    md = header("S17 R-05 by design: end stops, battery tray, neutral-point measurement (Gate-2 items 10 and 11)", cfg) + [
        "## Verdict", "", "; ".join(f"{k} {pf(v)}" for k, v in checks.items()) + ".", "",
        "## A. Pitch end-stop setting", "",
        f"Full stroke of the pitch piston moves the static margin by +-{100 * stops['sm_per_full_travel']:.2f} % MAC "
        f"(+-{1e3 * stops['sm_per_full_travel'] * mac:.1f} mm of CG); the R-05 window is {100 * lim['static_margin_min']:.0f}-"
        f"{100 * lim['static_margin_max']:.0f} % around the nominal {100 * float(cfg['mass']['cg_target']['static_margin_nominal']):.1f} %.", "",
        report.md_table([
            {"tolerances": "as built", "CG + NP error [mm]": 1e3 * stops["as_built"]["error_m"], "largest setting": stops["as_built"]["fraction_unrounded"],
             f"rounded down to {stops['step']:g}": f0, "SM at the worst corners [%]": f"{100 * stops['as_built']['sm_min']:.2f} .. {100 * stops['as_built']['sm_max']:.2f}",
             "Monte Carlo pass rate [%]": rate("as_built", f0)},
            {"tolerances": "after the NP measurement", "CG + NP error [mm]": 1e3 * stops["np_measured"]["error_m"],
             "largest setting": stops["np_measured"]["fraction_unrounded"], f"rounded down to {stops['step']:g}": f1,
             "SM at the worst corners [%]": f"{100 * stops['np_measured']['sm_min']:.2f} .. {100 * stops['np_measured']['sm_max']:.2f}",
             "Monte Carlo pass rate [%]": rate("np_measured", f1)}], digits=3), "",
        f"- **Initial end-stop setting: {100 * f0:.0f} % of the stroke each way** ({1e3 * study['k_nom'] * f0:.1f} mm of CG travel each way).  "
        f"This is the fraction of pitch travel with 100 % compliance for the as-built tolerances (worst corner; confirmed with {n_static} "
        "Monte Carlo airframes).  Worst corner = piston on a stop, tank full or empty, bag at the edge of its "
        f"+-{1e3 * float(cfg['spray']['bag']['position_tolerance_m']):.0f} mm tolerance, CG and neutral point at the unfavourable ends, lightest airframe.",
        f"- Setting allowed once the CG-to-neutral-point distance is known within +-{need_mm:.0f} mm: {100 * f1:.0f} %.",
        f"- This configuration (`{cfg['meta']['variant']}`) has the stops at {100 * float(es['fraction']):.0f} % (state `{state}`).", "",
        "Pass rate against the setting:", "", report.md_table(comp, digits=4), "",
        f"Largest setting at which every airframe of the sample complies: {100 * full_ok['sample']['fraction']:.0f} % with {n_static} airframes"
        + (f"; {100 * full_ok['large_sample']['fraction']:.0f} % with {n_large} airframes (static check only, same tolerances):"
           if comp_large and full_ok["large_sample"]["fraction"] is not None else "."), "",
        *( [report.md_table(comp_large, digits=5), "",
            "- The tolerances are bounded, so above the worst-corner setting the share of airframes outside the window is small but not zero; "
            "a larger sample finds them.  \"100 % of a Monte Carlo sample\" therefore tends to the worst-corner setting as the sample grows, "
            "and the worst-corner value is the one that holds for every airframe within tolerance.", ""] if comp_large else [] ),
        "## B. Battery tray", "",
        f"- Travel +-{1e3 * tray['travel_m']:.0f} mm in {1e3 * tray['step_m']:.1f} mm steps; battery {1e3 * tray['battery_mass_kg']:.0f} g.  "
        f"CG correction +-{1e3 * tray['cg_shift_full_m']:.2f} mm (full tank; +-{1e3 * tray['cg_shift_empty_m']:.2f} mm empty) = "
        f"+-{100 * tray['cg_shift_full_m'] / mac:.2f} % MAC, in steps of {1e3 * tray['cg_step_m']:.2f} mm ({100 * tray['cg_step_m'] / mac:.2f} % MAC).",
        f"- It covers the neutral-point tolerance of +-{1e3 * float(mcfg['x_np_m']):.0f} mm ({pf(tray['covers_np_tolerance'])}) and leaves "
        f"+-{1e3 * tray['left_for_build_trim_m']:.2f} mm for trimming the build.  A larger build error must be taken out with the equipment layout "
        "or ballast before the first flight (the mass margin covers it; balance jig in the test plan).",
        f"- Space: front face of the battery at the forward end of the travel at x = {1e3 * tray['battery_front_max_m']:.0f} mm, "
        f"{1e3 * tray['nose_room_m']:.0f} mm short of the {1e3 * float(cfg['mass']['cg_target']['battery_tray']['nose_clearance_min_m']):.0f} mm "
        f"nose clearance line ({pf(tray['fits'])}; pod dimensions are estimates until Phase 4).", "",
        "## C. Neutral-point measurement with the pitch loop, ELEVON mode", "",
        "Procedure (calm air, FBWA, ELEVON state; the script holds the pitch piston at a test position, `LCG_TEST_XP`):", "",
        f"1. Level legs of {mcfg['np_measurement']['leg_time_s']:g} s each: {legs_txt}.  The piston positions are the end stops in force.",
        "2. For each leg note the mean elevon command (collective part, from the log), the mean airspeed and the aircraft mass.",
        "3. Fit `de = c0 + a (CL - CL_ref) + b dx` with `dx` = known CG shift of the piston position; CG-to-neutral-point distance = `(a / b) CL_ref`.",
        "4. Move the battery tray so that this distance is the nominal static margin, repeat the centre legs as a check.",
        "5. Widen the stops only as far as the accuracy reached allows (table); repeat with the wider stops for a better lever.", "",
        f"- The flight measures the effective stability dCm/dCL.  On the nominal model it corresponds to a CG-to-neutral-point distance "
        f"{study['vertical_offset_correction_mm']:+.2f} mm ({100e-3 * study['vertical_offset_correction_mm'] / mac:+.2f} % MAC) larger than the "
        "geometric one of R-05, because the CG lies below the wing plane (forward tilt of the lift vector: stabilising; drag: destabilising).  "
        "The estimate is corrected by this model value.",
        f"- Method check without measurement errors on {study['n']} airframes, after the correction: largest error {study['bias_mm']:.2f} mm, "
        f"mean {study['bias_mean_mm']:+.2f} mm ({study['not_trimmed']} airframes could not be trimmed on every leg and are left out).",
        f"- Errors added: elevon reading as listed; airspeed scale +-{100 * float(mcfg['np_measurement']['airspeed_scale_error']):.0f} % (constant) and "
        f"+-{mcfg['np_measurement']['airspeed_noise_mps']} m/s per leg; CG shift per unit travel +-{100 * float(mcfg['np_measurement']['stroke_calibration_error']):.0f} %.  "
        "All EST.", "",
        report.md_table(study["rows"], digits=3), "",
        "Result per combination (last stage):", "", report.md_table(final, digits=3), "",
        f"- `within_assumed_accuracy`: the 99.7 % error plus half a battery-tray step is within the {need_mm:.0f} mm assumed for the widened stops "
        "(`monte_carlo.after_np_measurement`).",
        "- The lever is short at first (the stops are narrow), so the first stage needs a good elevon reading or several repeats; "
        "the elevon repeatability of the built aircraft is a value to measure on the bench before these flights.", "",
        "## D. Trim check on entry to LIQUID_FULL against what the elevons can resolve (Gate-2 item 11)", "",
        report.md_table([{"error source": k, "+- [deg]": v} for k, v in terms.items()]
                        + [{"error source": "combined (root sum square)", "+- [deg]": tol["error_rss_deg"]}], digits=3), "",
        f"- Elevon command resolution {tol['resolution_deg']:.2f} deg per microsecond; 1 mm of CG error moves the elevon trim by "
        f"{tol['de_per_mm_cg_deg']:.3f} deg at {cfg['flight']['v_ref']} m/s, so the comparison resolves about +-{tol['cg_resolution_mm']:.1f} mm of CG.",
        f"- Stops at {100 * float(es['fraction']):.0f} %: design tolerance {tol['design_tolerance_deg']:.2f} deg (static-margin reserve "
        f"{tol['tol_sm_deg']:.2f} deg, authority share {tol['tol_authority_deg']:.2f} deg); floor {tol['floor_deg']:.2f} deg "
        f"({cfg['control']['trim_check']['error_budget']['floor_factor']} x combined error) -> tolerance **{tol['tolerance_deg']:.2f} deg**, set by the "
        f"{tol['set_by']}; comparison meaningful at the design tolerance: {'yes' if tol['meaningful'] else 'NO — the tolerance is set from the measurement error'}.",
        f"- Stops at {100 * f1:.0f} % (after the measurement): design tolerance {tol_full['design_tolerance_deg']:.2f} deg, floor {tol_full['floor_deg']:.2f} deg "
        f"-> tolerance **{tol_full['tolerance_deg']:.2f} deg**, set by the {tol_full['set_by']}; meaningful: {'yes' if tol_full['meaningful'] else 'NO'}.  "
        f"It stays meaningful as long as the free play of the elevon linkage is below {tol_full['free_play_allowed_deg']:.1f} deg at the surface "
        "(value to measure).", "",
        "Files: `end_stop_compliance.csv`, `end_stop_compliance_large_sample.csv`, `np_measurement.csv`, `np_measurement_summary.csv`, `end_stops.json`, `end_stops.png`.", ""]
    write_md(out, "s17.md", md)
    ok_final = [r for r in final if r["full_travel"]]
    report.update_summary(NAME, cfg, (
        f"pitch end stops: {100 * f0:.0f} % of the stroke as built (R-05 100 % of {n_static} airframes), {100 * f1:.0f} % once the CG-to-NP distance is "
        f"known within {need_mm:.0f} mm; battery tray +-{1e3 * tray['travel_m']:.0f} mm = +-{1e3 * tray['cg_shift_full_m']:.1f} mm of CG; NP measurement reaches "
        f"the widened stops in {len(ok_final)} of {len(final)} error/repeat combinations; trim-check tolerance {tol['tolerance_deg']:.2f} deg "
        f"(set by the {tol['set_by']})."))
    return {"passed": passed, "requirements": {"R-05": bool(checks["initial_stops_100pct_as_built"] and checks["yaml_setting_matches_state"])},
            "checks": checks, "stops": stops, "compliance": comp, "compliance_large_sample": comp_large, "full_compliance_up_to": full_ok,
            "battery_tray": tray, "np_measurement": study["rows"], "np_summary": final,
            "np_bias_mm": study["bias_mm"], "vertical_offset_correction_mm": study["vertical_offset_correction_mm"], "trim_check": tol, "trim_check_after_np": tol_full, "dir": str(out)}
