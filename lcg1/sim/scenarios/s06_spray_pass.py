"""S6 — straight spray pass; asserts R-04 (straight flight).

A. The whole tank is sprayed in straight LIQUID_FULL flight (R-04: altitude
   deviation <= 10 m, no guard trip) with the bag mounted 0, 5, 10 and 20 mm off
   its place (work order section 5.4), in still air and in light turbulence, plus
   LIQUID_ROLL and ELEVON for comparison and a pump that delivers 10 % more or
   less than its calibration curve (dry-run protection).
B. Droplet footprint: swath width, drift and deposition for three droplet
   sizes, the release heights of the YAML and the floor of the liquid modes.
C. A low pass in ELEVON mode through the circular spray zone (section 6.5 logic:
   zone, height window, ground speed), with a head wind, with and without
   ground-speed-proportional flow.
"""
from __future__ import annotations

from .. import spray as spraylib
from ..aero import aero_model
from ..config import deep_merge
from .common import *  # noqa: F401,F403

NAME = "s06_spray_pass"
ASSERTS = ["R-04"]
T_SPRAY = 14.0
N_GUST = 4


def fly(cfg, cases, duration=50.0, seed=606, h0=H0):
    """Fly spray cases together.  Case keys: name, level (0/1/2), phi_deg, bag (3,) [m], gust (0 = still air,
    k >= 1 = gust series k), volume [m^3] (default full), pump_scale."""
    n = len(cases)
    tank = float(cfg["spray"]["tank_nominal_m3"])
    bag = np.array([c.get("bag", (0.0, 0.0, 0.0)) for c in cases], dtype=float)
    gust = np.array([c.get("gust", 0) for c in cases])
    level = np.array([c.get("level", 2) for c in cases])
    phi = np.radians([c.get("phi_deg", 0.0) for c in cases])
    sim = start(cfg, n, h=h0, spray_volume=np.array([c.get("volume", tank) for c in cases]), turbulence_on=bool(gust.max() > 0), seed=seed,
                gust_index=gust, sigma_scale=np.where(gust > 0, 1.0, 0.0),
                perturb={"bag_error": bag, "pump_scale": np.array([c.get("pump_scale", 1.0) for c in cases])})
    ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2)),
          (T_CMD, lambda s: s.set_cmd(phi=phi)), (T_SPRAY, lambda s: s.set_cmd(spray=True))]
    log = sim.run(duration, ev)
    return sim, log


def evaluate(cfg, cases, sim, log, h0=H0) -> list[dict]:
    r4 = cfg["requirements"]["R-04"]
    t = log["t"]
    rho = float(cfg["constants"]["rho_liquid"])
    aero = aero_model(cfg)
    i0 = int(np.argmax(t >= T_SPRAY))
    v_ref = float(cfg["flight"]["v_ref"])
    rows = []
    for i, c in enumerate(cases):
        flowing = np.where(log["spray_flow"][i] > 0.05 * float(cfg["spray"]["flow_nominal_m3_s"]))[0]
        i1 = int(flowing[-1]) if len(flowing) else i0
        w = (t >= T_SPRAY) & (t <= t[i1] + 5.0)
        level = c.get("level", 2)
        tripped = bool(np.isfinite(log["t_trip"][i]))
        vol0 = float(log["v_spray"][i, i0])
        sprayed = vol0 - float(log["v_spray"][i, -1])
        dm = float(log["mass"][i, i0] - log["mass"][i, -1])
        alt_dev = float(np.abs(log["h"][i, w] - h0).max())
        north, east = log["north"][i], log["east"][i]
        track = float(np.hypot(np.diff(north[i0:i1 + 1]), np.diff(east[i0:i1 + 1])).sum()) if i1 > i0 else 0.0
        ok = (alt_dev <= r4["altitude_tol_m"]) and not tripped and int(log["mode"][i, w].min()) == level
        rows.append({"case": c["name"], "mode": ["ELEVON", "LIQUID_ROLL", "LIQUID_FULL"][level], "turbulence": bool(c.get("gust", 0) > 0),
                     "bag_dx_mm": 1e3 * c.get("bag", (0, 0, 0))[0], "bag_dy_mm": 1e3 * c.get("bag", (0, 0, 0))[1],
                     "altitude_dev_max_m": alt_dev, "airspeed_dev_max_mps": float(np.abs(log["v_f"][i, w] - v_ref).max()),
                     "bank_err_max_deg": float(np.abs(np.degrees(log["phi"][i, w] - log["phi_cmd"][i, w])).max()),
                     "pitch_piston_start": float(log["xp"][i, i0]), "pitch_piston_end": float(log["xp"][i, min(i1 + 100, len(t) - 1)]),
                     "pitch_piston_max": float(np.abs(log["xp"][i, w]).max()), "roll_piston_max": float(np.abs(log["xr"][i, w]).max()),
                     "sm_start_pct": 100 * aero.static_margin(float(log["x_cg"][i, i0])), "sm_end_pct": 100 * aero.static_margin(float(log["x_cg"][i, -1])),
                     "x_cg_shift_mm": 1e3 * float(log["x_cg"][i, -1] - log["x_cg"][i, i0]), "y_cg_shift_mm": 1e3 * float(log["y_cg"][i, -1] - log["y_cg"][i, i0]),
                     "sprayed_mL": 1e6 * sprayed, "left_in_tank_mL": 1e6 * float(log["v_spray"][i, -1]),
                     "mass_change_g": 1e3 * dm, "mass_minus_sprayed_g": 1e3 * (dm - rho * sprayed),
                     "spray_time_s": float(t[i1] - T_SPRAY), "track_m": track, "deposition_mL_per_m": 1e6 * sprayed / max(track, 1e-9),
                     "tank_emptied": bool(sprayed >= 0.99 * vol0), "guard": bool(tripped), "R-04": bool(ok)})
    return rows


def cases_straight(cfg, phi_deg=0.0):
    err = [float(e) for e in cfg["spray"]["position_error_cases_m"]]
    cs = [{"name": "bag in place", "phi_deg": phi_deg}]
    for e in err:
        for sgn in (+1, -1):
            cs.append({"name": f"bag {sgn * e * 1e3:+.0f} mm fore-aft", "bag": (sgn * e, 0.0, 0.0), "phi_deg": phi_deg})
    for e in err[1:]:
        for sgn in (+1, -1):
            cs.append({"name": f"bag {sgn * e * 1e3:+.0f} mm sideways", "bag": (0.0, sgn * e, 0.0), "phi_deg": phi_deg})
    tol = float(cfg["spray"]["bag"]["position_tolerance_m"])
    for g in range(1, N_GUST + 1):
        for dx in (0.0, tol, -tol):
            cs.append({"name": f"bag {dx * 1e3:+.0f} mm fore-aft, gust series {g}", "bag": (dx, 0.0, 0.0), "gust": g, "phi_deg": phi_deg})
    cs.append({"name": "half tank", "volume": 0.5 * float(cfg["spray"]["tank_nominal_m3"]), "phi_deg": phi_deg})
    cal = float(cfg["spray"]["logic"]["pump_calibration_error"])
    cs.append({"name": f"pump delivers {100 * cal:.0f} % more than its curve", "pump_scale": 1 + cal, "phi_deg": phi_deg})
    cs.append({"name": f"pump delivers {100 * cal:.0f} % less than its curve", "pump_scale": 1 - cal, "phi_deg": phi_deg})
    cs.append({"name": "LIQUID_ROLL, bag in place", "level": 1, "phi_deg": phi_deg})
    cs.append({"name": "ELEVON, bag in place", "level": 0, "phi_deg": phi_deg})
    return cs


def footprint_table(cfg) -> list[dict]:
    sp = cfg["spray"]
    v = float(cfg["flight"]["v_ref"])
    heights = [float(h) for h in sp["droplets"]["release_agl_m"]] + [float(cfg["flight"]["agl_liquid_min_m"])]
    rows = []
    for agl in heights:
        for wind in sp["droplets"]["crosswind_mps"]:
            fp = spraylib.footprint(cfg, v, agl, float(wind))
            for sz in fp["sizes"]:
                rows.append({"release_height_m": agl, "crosswind_mps": float(wind), "droplet_um": sz["diameter_um"], "volume_share": sz["volume_fraction"],
                             "fall_time_s": sz["fall_time_s"], "drift_m": sz["drift_m"], "swath_m": sz["swath_m"],
                             "swath_volume_weighted_m": fp["swath_volume_weighted_m"], "deposition_mL_per_m": fp["deposition_ml_per_m"],
                             "deposition_mL_per_m2": fp["deposition_ml_per_m2_in_swath"], "footprint_all_sizes_m": fp["footprint_width_all_sizes_m"]})
    return rows


def low_pass(cfg) -> list[dict]:
    """ELEVON pass at low height through the spray zone, into a head wind."""
    lg = cfg["spray"]["logic"]
    radius, centre = float(lg["zone_radius_m"]), 400.0
    agl = float(cfg["spray"]["droplets"]["release_agl_m"][1])
    rows = []
    for label, wind, prop in (("no wind", 0.0, False), ("4 m/s head wind", -4.0, False), ("4 m/s head wind, speed-proportional flow", -4.0, True)):
        c2 = deep_merge(cfg, {"spray": {"logic": {"speed_proportional": prop}}})
        c2["meta"] = dict(cfg["meta"])
        sim = start(c2, 1, h=agl, wind=(wind, 0.0, 0.0))

        def zone(s, sens):
            s.cmd.in_zone[:] = np.hypot(s.pos[:, 0] - centre, s.pos[:, 1]) <= radius
        zone(sim, None)
        log = sim.run(60.0, [(2.0, lambda s: s.set_cmd(spray=True))], hooks=[zone])
        t = log["t"]
        on = np.where(log["spray_flow"][0] > 0.05 * float(cfg["spray"]["flow_nominal_m3_s"]))[0]
        i0, i1 = (int(on[0]), int(on[-1])) if len(on) else (0, 0)
        sprayed = float(log["v_spray"][0, 0] - log["v_spray"][0, -1])
        dep = 1e6 * log["spray_flow"][0, i0 + 20:i1 - 5] / log["gs"][0, i0 + 20:i1 - 5]
        rows.append({"case": label, "height_m": agl, "ground_speed_mps": float(log["gs"][0, i0:i1].mean()), "spray_starts_at_north_m": float(log["north"][0, i0]),
                     "spray_stops_at_north_m": float(log["north"][0, i1]), "zone_from_m": centre - radius, "zone_to_m": centre + radius,
                     "sprayed_mL": 1e6 * sprayed, "deposition_mL_per_m": float(dep.mean()), "altitude_dev_max_m": float(np.abs(log["h"][0] - agl).max()),
                     "mode": "ELEVON"})
    return rows


def spray_plot(path, cfg, cases, log, rows, title, pick):
    t = log["t"]
    pal = [C["black"], C["liquid"], C["elevon"], C["green"], C["orange"], C["purple"], C["grey"], "#0a3069"]
    fig, axs = plt.subplots(5, 1, figsize=(10, 12), sharex=True)
    for j, name in enumerate(pick):
        i = [c["name"] for c in cases].index(name)
        series = (log["h"][i], log["v_f"][i], log["xp"][i], 1e6 * log["v_spray"][i], 1e3 * (log["x_cg"][i] - log["x_cg"][i, 0]))
        for ax, y in zip(axs, series):
            ax.plot(t, y, color=pal[j % len(pal)], lw=1.1, label=name)
    r4 = cfg["requirements"]["R-04"]
    axs[0].axhspan(H0 - r4["altitude_tol_m"], H0 + r4["altitude_tol_m"], color=C["green"], alpha=0.10, lw=0)
    for ax, lab in zip(axs, ("altitude [m]", "filtered airspeed [m/s]", "pitch piston", "spray tank [mL]", "CG shift fore-aft [mm]")):
        ax.set_ylabel(lab)
        ax.grid(alpha=0.3)
        ax.axvline(T_SPRAY, color=C["light"], lw=0.8)
    axs[2].legend(fontsize=7, ncol=2)
    axs[0].set_title(title, fontsize=10)
    axs[-1].set_xlabel("time [s]")
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    r4 = cfg["requirements"]["R-04"]
    cases = cases_straight(cfg)
    sim, log = fly(cfg, cases)
    rows = evaluate(cfg, cases, sim, log)
    report.write_csv(out / "spray_pass.csv", rows)
    liquid = [r for r in rows if r["mode"] == "LIQUID_FULL"]
    tol = 1e3 * float(cfg["spray"]["bag"]["position_tolerance_m"])
    in_tol = [r for r in liquid if abs(r["bag_dx_mm"]) <= tol + 1e-6 and abs(r["bag_dy_mm"]) <= tol + 1e-6]
    passed = bool(all(r["R-04"] for r in in_tol))
    robust = [r for r in liquid if r not in in_tol]
    fp = footprint_table(cfg)
    report.write_csv(out / "footprint.csv", fp)
    lp = low_pass(cfg)
    report.write_csv(out / "low_pass_elevon.csv", lp)
    save_run_csv(out / "timeseries_bag_in_place.csv", log, 0)
    spray_plot(out / "spray_pass.png", cfg, cases, log, rows, f"S6 straight spray pass, LIQUID_FULL, still air ({cfg['meta']['variant']})",
               ["bag in place"] + [c["name"] for c in cases if "fore-aft" in c["name"] and "gust" not in c["name"]])

    # footprint figure: drift and swath per droplet size
    fig, axs = plt.subplots(1, 2, figsize=(11, 4.2))
    sizes = sorted({r["droplet_um"] for r in fp})
    winds = sorted({r["crosswind_mps"] for r in fp})
    cols = [C["liquid"], C["orange"], C["elevon"]]
    for k, d in enumerate(sizes):
        for w, ls in zip(winds[1:], ("-", "--")):
            sel = [r for r in fp if r["droplet_um"] == d and r["crosswind_mps"] == w]
            axs[0].plot([r["release_height_m"] for r in sel], [abs(r["drift_m"]) for r in sel], ls, marker="o", color=cols[k % 3], label=f"{d:.0f} um, {w:.0f} m/s")
        sel = [r for r in fp if r["droplet_um"] == d and r["crosswind_mps"] == 0.0]
        axs[1].plot([r["release_height_m"] for r in sel], [r["swath_m"] for r in sel], "-", marker="o", color=cols[k % 3], label=f"{d:.0f} um")
    axs[0].set_yscale("log")
    axs[0].set_xlabel("release height [m]")
    axs[0].set_ylabel("downwind drift [m]")
    axs[0].set_title("drift in a cross wind", fontsize=9)
    axs[1].set_xlabel("release height [m]")
    axs[1].set_ylabel("swath width, no wind [m]")
    axs[1].set_title("swath width by droplet size", fontsize=9)
    for ax in axs:
        ax.grid(alpha=0.3, which="both")
        ax.legend(fontsize=7)
    fig.suptitle(f"S6 droplet footprint estimate at {float(cfg['flight']['v_ref']):.1f} m/s (ballistic model)", fontsize=10)
    fig.tight_layout()
    fig.savefig(out / "footprint.png", dpi=130)
    plt.close(fig)

    nom = rows[0]
    still = [r for r in liquid if not r["turbulence"]]
    shift20 = float(cfg["constants"]["rho_liquid"]) * float(cfg["spray"]["tank_nominal_m3"]) * 0.020 / float(log["mass"][0, 0])
    floor = float(cfg["flight"]["agl_liquid_min_m"])
    f_floor = [r for r in fp if r["release_height_m"] == floor and r["crosswind_mps"] == 2.0]
    f_low = [r for r in fp if r["release_height_m"] == float(cfg["spray"]["droplets"]["release_agl_m"][1]) and r["crosswind_mps"] == 2.0]
    cal = [r for r in rows if "pump delivers" in r["case"]]
    worst = max(in_tol, key=lambda r: r["altitude_dev_max_m"])
    worst_r = max(robust, key=lambda r: r["altitude_dev_max_m"])
    md = header("S6 straight spray pass (R-04)", cfg) + [
        f"**R-04 (straight flight): {pf(passed)}** — bag within its +-{tol:.0f} mm mounting tolerance: altitude deviation at most "
        f"{worst['altitude_dev_max_m']:.2f} m (limit {r4['altitude_tol_m']:.0f} m), no guard trip, in {len(in_tol)} cases "
        f"({sum(r['turbulence'] for r in in_tol)} in turbulence).", "",
        "## A. Spraying the whole tank in LIQUID_FULL", "",
        f"- Nominal: {nom['sprayed_mL']:.0f} mL in {nom['spray_time_s']:.1f} s over {nom['track_m']:.0f} m of track = {nom['deposition_mL_per_m']:.3f} mL/m.  "
        f"Mass change {nom['mass_change_g']:.1f} g; difference to the sprayed mass {nom['mass_minus_sprayed_g']:.3f} g.",
        f"- Bag off its place (robustness, outside the CAD tolerance): worst altitude deviation {worst_r['altitude_dev_max_m']:.2f} m ({worst_r['case']}); "
        f"a full bag mounted 20 mm off shifts the CG by {1e3 * shift20:.2f} mm, which disappears as it empties; the pitch piston uses up to "
        f"{max(r['pitch_piston_max'] for r in liquid):.2f} of its travel and the roll piston up to {max(r['roll_piston_max'] for r in still):.2f} (still air).  "
        f"R-04 {'met in all of these' if all(r['R-04'] for r in robust) else 'NOT met in: ' + ', '.join(r['case'] for r in robust if not r['R-04'])}.",
        f"- Even with the bag exactly at the CG the pitch piston moves forward by {nom['pitch_piston_end'] - nom['pitch_piston_start']:.2f} of its travel: the lighter "
        "aircraft needs a smaller lift coefficient at the same speed, i.e. a larger static margin with the elevons frozen.",
        f"- Static margin during the pass: {min(min(r['sm_start_pct'], r['sm_end_pct']) for r in liquid):.2f} % to "
        f"{max(max(r['sm_start_pct'], r['sm_end_pct']) for r in liquid):.2f} % MAC (pistons where the controller put them).",
        "- Pump calibration error: " + "; ".join(f"{r['case']}: {r['left_in_tank_mL']:.0f} mL left in the tank, pump on for {r['spray_time_s']:.1f} s" for r in cal)
        + ".  The script integrates the commanded flow; a pump that delivers more than its curve empties the tank before the estimate reaches zero "
        "and then runs dry until it does.",
        "", report.md_table(rows, digits=3), "",
        "## B. Droplet footprint (ballistic estimate)", "",
        f"- At {f_low[0]['release_height_m']:.0f} m with a 2 m/s cross wind the droplets drift " + ", ".join(f"{abs(r['drift_m']):.1f} m ({r['droplet_um']:.0f} um)" for r in f_low) + ".",
        f"- From the floor of the liquid modes ({floor:.0f} m, D-12) they drift " + ", ".join(f"{abs(r['drift_m']):.0f} m ({r['droplet_um']:.0f} um)" for r in f_floor)
        + f" and take up to {max(r['fall_time_s'] for r in f_floor):.0f} s to reach the ground.  **Spraying from liquid-mode height does not put the liquid "
        "where the aircraft flies**; a useful spray pass is a low pass in ELEVON mode (part C).  R-04 is still demonstrated in the liquid modes as written.",
        "", report.md_table(fp, digits=3), "",
        "Not modelled: evaporation, propeller wash, wing wake, turbulent dispersion.  Planning numbers for the spray calibration test only.", "",
        "## C. Low pass in ELEVON mode through the spray zone (section 6.5 logic)", "",
        report.md_table(lp, digits=3), "",
        f"The pump flow dies away with a time constant of {float(cfg['spray']['pump']['tau_s']):.1f} s (EST), so the spray overruns the zone edge by "
        f"{max(r['spray_stops_at_north_m'] - r['zone_to_m'] for r in lp):.0f} m; the zone radius must leave that margin inside the test area.", "",
        "Files: `spray_pass.csv/.png`, `timeseries_bag_in_place.csv`, `footprint.csv/.png`, `low_pass_elevon.csv`.", ""]
    write_md(out, "s06.md", md)
    report.update_summary(NAME, cfg, (
        f"whole tank ({nom['sprayed_mL']:.0f} mL, {nom['track_m']:.0f} m track, {nom['deposition_mL_per_m']:.2f} mL/m) in LIQUID_FULL: altitude deviation "
        f"<= {worst['altitude_dev_max_m']:.2f} m with the bag within +-{tol:.0f} mm, {worst_r['altitude_dev_max_m']:.2f} m at +-20 mm, no guard trip -> "
        f"R-04 (straight) {pf(passed)}; from {floor:.0f} m a 200 um droplet drifts {abs(f_floor[1]['drift_m']):.0f} m in a 2 m/s cross wind."))
    return {"passed": passed, "requirements": {"R-04": passed}, "rows": rows, "footprint": fp, "low_pass": lp, "dir": str(out)}
