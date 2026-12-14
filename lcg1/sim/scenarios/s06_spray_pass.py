"""S6 — straight spray pass; asserts R-04 (straight flight).

Gate-2 decisions B and 7, 8: the default operation is SPRAY_LOW (a low pass in
ELEVON mode); spraying in the liquid modes is a demonstration (SPRAY_DEMO, in
its height window and in light wind); the tank is dumped before landing.

A. SPRAY_DEMO: the whole tank is sprayed in straight LIQUID_FULL flight at the
   demonstration height (R-04: altitude deviation <= 10 m, no guard trip) with
   the bag mounted 0, 5, 10 and 20 mm off its place (work order section 5.4),
   in still air and in light turbulence, plus LIQUID_ROLL for comparison and a
   pump that delivers 10 % more or less than its calibration curve.
B. Droplets: footprint of the three size classes of the YAML, and the drift
   study — downwind drift against droplet size (200-1000 um), cross wind and
   release height; the nozzle recommendation and the clear area that follow.
C. SPRAY_LOW: a low pass in ELEVON mode through the circular spray zone
   (section 6.5 logic: zone including the predicted drift, height window,
   ground speed), with head wind, cross wind and ground-speed-proportional flow.
D. Dump before landing: ELEVON mode, circling inside the zone with the pump at
   full rate until the tank is empty.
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


def demo_height(cfg) -> float:
    """Height flown for SPRAY_DEMO (the pump runs only inside the height window of the mode)."""
    return float(cfg["spray"]["logic"]["modes"]["demo"]["agl_nominal_m"])


def fly(cfg, cases, duration=50.0, seed=606, h0=None):
    """Fly spray cases together.  Case keys: name, level (0/1/2), phi_deg, bag (3,) [m], gust (0 = still air,
    k >= 1 = gust series k), volume [m^3] (default full), pump_scale."""
    n = len(cases)
    h0 = demo_height(cfg) if h0 is None else h0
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


def evaluate(cfg, cases, sim, log, h0=None) -> list[dict]:
    r4 = cfg["requirements"]["R-04"]
    h0 = demo_height(cfg) if h0 is None else h0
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
    return cs


def footprint_table(cfg) -> list[dict]:
    sp = cfg["spray"]
    v = float(cfg["flight"]["v_ref"])
    heights = [float(h) for h in sp["droplets"]["release_agl_m"]]     # SPRAY_LOW heights; the drift from SPRAY_DEMO height is in the drift study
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


def drift_table(cfg) -> list[dict]:
    """Downwind drift per droplet size, cross wind and release height: ballistic trajectory from the nozzle, and the
    simple rule of the script (wind x height / settling speed)."""
    sp, k = cfg["spray"], cfg["constants"]
    st = sp["droplets"]["drift_study"]
    batch = spraylib.SprayBatch(cfg, 1)
    v0 = np.array([float(cfg["flight"]["v_ref"]), 0.0, 0.0]) + float(batch.jet_speed(np.array([batch.flow_nominal]))[0]) * batch.direction
    combos = [(float(d), float(agl), float(wind)) for d in st["diameters_m"] for agl in st["release_agl_m"] for wind in st["crosswind_mps"]]
    tr = spraylib.drift_batch([c[0] for c in combos], v0, [c[1] for c in combos], [c[2] for c in combos], k["rho_air"], k["mu_air"],
                              k["rho_liquid"], k["g"])
    vt = {float(d): spraylib.terminal_velocity(float(d), k["rho_air"], k["mu_air"], k["rho_liquid"], k["g"]) for d in st["diameters_m"]}
    return [{"droplet_um": 1e6 * d, "settling_speed_mps": vt[d], "release_height_m": agl, "crosswind_mps": wind,
             "fall_time_s": float(tr["time_s"][i]), "drift_m": float(abs(tr["y"][i])),
             "drift_simple_rule_m": spraylib.drift_distance(agl, wind, vt[d])} for i, (d, agl, wind) in enumerate(combos)]


def clear_area(cfg) -> list[dict]:
    """Radius of the area that must be empty around the zone centre, per spray mode.

    The script keeps the aircraft and the predicted landing point of the design droplet inside (zone radius - margin).
    Finer droplets land further downwind by the difference of the two drifts; the clear area must contain them."""
    lg, k = cfg["spray"]["logic"], cfg["constants"]
    dr, md = lg["drift"], lg["modes"]
    radius, margin = float(lg["zone_radius_m"]), float(dr["zone_margin_m"])
    v_design = float(dr["settling_speed_mps"])
    v_fine = spraylib.terminal_velocity(float(dr["fine_droplet_m"]), k["rho_air"], k["mu_air"], k["rho_liquid"], k["g"])
    wind_low = float(cfg["operating_limits"]["spray_low"]["wind_max_mps"])
    rows = []
    for mode, h, wind in (("SPRAY_LOW", float(md["low"]["agl_max_m"]), wind_low), ("SPRAY_DEMO", float(md["demo"]["agl_max_m"]), float(md["demo"]["wind_max_mps"])),
                          ("dump before landing", float(md["dump"]["agl_max_m"]), float(md["demo"]["wind_max_mps"])),
                          ("dump before landing, at SPRAY_LOW height", float(md["low"]["agl_max_m"]), wind_low)):
        d_design, d_fine = spraylib.drift_distance(h, wind, v_design), spraylib.drift_distance(h, wind, v_fine)
        rows.append({"mode": mode, "release_height_max_m": h, "wind_limit_mps": wind, "drift_design_droplet_m": d_design,
                     "drift_fine_droplet_m": d_fine, "aircraft_and_design_droplet_within_m": radius - margin,
                     "fine_droplet_lands_within_m": radius - margin + (d_fine - d_design),
                     "clear_radius_m": float(np.ceil((radius + d_fine - d_design) / 10.0) * 10.0)})
    return rows


def low_pass(cfg) -> list[dict]:
    """SPRAY_LOW: ELEVON pass at low height through the spray zone.  The zone check of the controller uses the position
    of the aircraft and the predicted landing point of the design droplet (wind x height / settling speed)."""
    lg = cfg["spray"]["logic"]
    radius, margin, centre = float(lg["zone_radius_m"]), float(lg["drift"]["zone_margin_m"]), 400.0
    v_set = float(lg["drift"]["settling_speed_mps"])
    agl = float(cfg["spray"]["droplets"]["release_agl_m"][1])
    rows = []
    for label, wind, prop in (("no wind", (0.0, 0.0), False), ("4 m/s head wind", (-4.0, 0.0), False),
                              ("4 m/s head wind, speed-proportional flow", (-4.0, 0.0), True), ("3 m/s cross wind", (0.0, 3.0), False),
                              ("5 m/s cross wind", (0.0, 5.0), False)):
        c2 = deep_merge(cfg, {"spray": {"logic": {"speed_proportional": prop}}})
        c2["meta"] = dict(cfg["meta"])
        sim = start(c2, 1, h=agl, wind=(wind[0], wind[1], 0.0))
        sim.ctl.zone_centre = np.array([[centre, 0.0]])

        def hold_track(s, sens):          # stand-in for the pilot: keep the ground track on the line through the zone centre
            s.cmd.phi[:] = np.clip(-0.02 * s.pos[:, 1] - 0.08 * sens.v_e[:, 1], -0.35, 0.35)
        log = sim.run(60.0, [(2.0, lambda s: s.set_cmd(spray=True))], hooks=[hold_track])
        on = np.where(log["spray_flow"][0] > 0.05 * float(cfg["spray"]["flow_nominal_m3_s"]))[0]
        i0, i1 = (int(on[0]), int(on[-1])) if len(on) else (0, 0)
        sprayed = float(log["v_spray"][0, 0] - log["v_spray"][0, -1])
        dep = 1e6 * log["spray_flow"][0, i0 + 20:i1 - 5] / log["gs"][0, i0 + 20:i1 - 5]
        drift = np.array(wind) * agl / v_set
        land0 = np.array([log["north"][0, i0], log["east"][0, i0]]) + drift
        land1 = np.array([log["north"][0, i1], log["east"][0, i1]]) + drift
        rows.append({"case": label, "height_m": agl, "ground_speed_mps": float(log["gs"][0, i0:i1].mean()), "spray_starts_at_north_m": float(log["north"][0, i0]),
                     "spray_stops_at_north_m": float(log["north"][0, i1]), "zone_from_m": centre - radius, "zone_to_m": centre + radius,
                     "predicted_drift_m": float(np.linalg.norm(drift)),
                     "design_droplet_lands_from_centre_max_m": float(max(np.hypot(land0[0] - centre, land0[1]), np.hypot(land1[0] - centre, land1[1]))),
                     "limit_from_centre_m": radius - margin,
                     "sprayed_mL": 1e6 * sprayed, "deposition_mL_per_m": float(dep.mean()) if len(dep) else float("nan"),
                     "altitude_dev_max_m": float(np.abs(log["h"][0] - agl).max()), "mode": "ELEVON"})
    return rows


def dump_test(cfg) -> list[dict]:
    """Dump before landing: ELEVON mode, 25 deg circle inside the zone, dump switch on."""
    lg = cfg["spray"]["logic"]
    tank = float(cfg["spray"]["tank_nominal_m3"])
    v, g = float(cfg["flight"]["v_ref"]), float(cfg["constants"]["g"])
    bank = np.radians(25.0)
    r_turn = v**2 / (g * np.tan(bank))
    cal = float(lg["pump_calibration_error"])
    cases = [("full tank", tank, 1.0, 30.0, True), ("half tank", 0.5 * tank, 1.0, 30.0, True),
             (f"full tank, pump delivers {100 * cal:.0f} % less than its curve", tank, 1.0 - cal, 30.0, True),
             (f"full tank, pump delivers {100 * cal:.0f} % more than its curve", tank, 1.0 + cal, 30.0, True),
             ("full tank, outside the zone", tank, 1.0, 30.0, False),
             ("full tank, below the dump height window", tank, 1.0, 0.5 * float(lg["modes"]["dump"]["agl_min_m"]) + 2.0, True)]
    rows = []
    rho = float(cfg["constants"]["rho_liquid"])
    for name, vol, scale, h, inside in cases:
        sim = start(cfg, 1, h=h, spray_volume=np.array([vol]), perturb={"pump_scale": np.array([scale])})
        sim.ctl.zone_centre = np.array([[0.0, r_turn if inside else r_turn + 400.0]])
        log = sim.run(45.0, [(1.0, lambda s: s.set_cmd(phi=bank)), (6.0, lambda s: s.set_cmd(dump=True))])
        t = log["t"]
        on = np.where(log["spray_flow"][0] > 0.02 * float(cfg["spray"]["flow_nominal_m3_s"]))[0]
        cmd_on = np.where(log["v_spray"][0] <= 1e-9)[0]
        pump = sim.ctl.pump[0]
        rows.append({"case": name, "height_m": h, "tank_at_start_mL": 1e6 * vol, "left_in_tank_mL": 1e6 * float(log["v_spray"][0, -1]),
                     "emptied_after_s": float(t[cmd_on[0]] - 6.0) if len(cmd_on) else float("nan"),
                     "flow_stops_after_s": float(t[on[-1]] - 6.0) if len(on) else float("nan"),
                     "pump_command_at_end": float(pump), "estimate_left_mL": 1e6 * float(sim.ctl.spray_remaining[0]),
                     "mass_change_g": 1e3 * float(log["mass"][0, 0] - log["mass"][0, -1]), "tank_mass_at_start_g": 1e3 * rho * vol,
                     "largest_distance_from_centre_m": float(np.hypot(log["north"][0], log["east"][0] - r_turn).max()),
                     "altitude_dev_max_m": float(np.abs(log["h"][0] - h).max()), "mode_end": int(log["mode"][0, -1])})
    return rows


def spray_plot(path, cfg, cases, log, rows, title, pick):
    t = log["t"]
    h0 = demo_height(cfg)
    pal = [C["black"], C["liquid"], C["elevon"], C["green"], C["orange"], C["purple"], C["grey"], "#0a3069"]
    fig, axs = plt.subplots(5, 1, figsize=(10, 12), sharex=True)
    for j, name in enumerate(pick):
        i = [c["name"] for c in cases].index(name)
        series = (log["h"][i], log["v_f"][i], log["xp"][i], 1e6 * log["v_spray"][i], 1e3 * (log["x_cg"][i] - log["x_cg"][i, 0]))
        for ax, y in zip(axs, series):
            ax.plot(t, y, color=pal[j % len(pal)], lw=1.1, label=name)
    r4 = cfg["requirements"]["R-04"]
    axs[0].axhspan(h0 - r4["altitude_tol_m"], h0 + r4["altitude_tol_m"], color=C["green"], alpha=0.10, lw=0)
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
    dt_rows = drift_table(cfg)
    report.write_csv(out / "drift_study.csv", dt_rows)
    ca = clear_area(cfg)
    report.write_csv(out / "clear_area.csv", ca)
    lp = low_pass(cfg)
    report.write_csv(out / "low_pass_elevon.csv", lp)
    dump = dump_test(cfg)
    report.write_csv(out / "dump_before_landing.csv", dump)
    save_run_csv(out / "timeseries_bag_in_place.csv", log, 0)
    spray_plot(out / "spray_pass.png", cfg, cases, log, rows, f"S6 straight spray pass, LIQUID_FULL (SPRAY_DEMO), still air ({cfg['meta']['variant']})",
               ["bag in place"] + [c["name"] for c in cases if "fore-aft" in c["name"] and "gust" not in c["name"]])

    lg, md_ = cfg["spray"]["logic"], cfg["spray"]["logic"]["modes"]
    dr = lg["drift"]
    sizes = sorted({r["droplet_um"] for r in dt_rows})
    winds = sorted({r["crosswind_mps"] for r in dt_rows})
    heights = sorted({r["release_height_m"] for r in dt_rows})
    pal = [C["elevon"], C["orange"], C["green"], C["liquid"], C["purple"]]
    fig, axs = plt.subplots(1, 3, figsize=(15, 4.6))
    w_demo = float(md_["demo"]["wind_max_mps"])
    for k, d in enumerate(sizes):
        sel = [r for r in dt_rows if r["droplet_um"] == d and abs(r["crosswind_mps"] - w_demo) < 1e-9]
        axs[0].plot([r["release_height_m"] for r in sel], [r["drift_m"] for r in sel], "o-", color=pal[k % 5], lw=1.3, label=f"{d:.0f} um")
        axs[0].plot([r["release_height_m"] for r in sel], [r["drift_simple_rule_m"] for r in sel], ":", color=pal[k % 5], lw=0.9)
        sel = [r for r in dt_rows if r["droplet_um"] == d and abs(r["release_height_m"] - demo_height(cfg)) < 1e-9]
        axs[1].plot([r["crosswind_mps"] for r in sel], [r["drift_m"] for r in sel], "o-", color=pal[k % 5], lw=1.3, label=f"{d:.0f} um")
        sel = [r for r in dt_rows if r["droplet_um"] == d and abs(r["release_height_m"] - float(md_["low"]["agl_max_m"])) < 1e-9]
        axs[2].plot([r["crosswind_mps"] for r in sel], [r["drift_m"] for r in sel], "o-", color=pal[k % 5], lw=1.3, label=f"{d:.0f} um")
    axs[0].set_xlabel("release height [m]")
    axs[0].set_title(f"cross wind {w_demo:g} m/s (dotted: wind x height / settling speed)", fontsize=9)
    axs[1].set_xlabel("cross wind [m/s]")
    axs[1].set_title(f"SPRAY_DEMO height {demo_height(cfg):.0f} m", fontsize=9)
    axs[2].set_xlabel("cross wind [m/s]")
    axs[2].set_title(f"top of the SPRAY_LOW window, {float(md_['low']['agl_max_m']):.0f} m", fontsize=9)
    for ax in axs:
        ax.set_ylabel("downwind drift [m]")
        ax.grid(alpha=0.3)
        ax.legend(fontsize=7)
    fig.suptitle(f"S6 droplet drift at {float(cfg['flight']['v_ref']):.1f} m/s (ballistic model, no evaporation or turbulence)", fontsize=10)
    fig.tight_layout()
    fig.savefig(out / "drift_study.png", dpi=130)
    plt.close(fig)

    def drift(d_um, h, w):
        return next(r["drift_m"] for r in dt_rows if abs(r["droplet_um"] - d_um) < 1e-6 and abs(r["release_height_m"] - h) < 1e-9
                    and abs(r["crosswind_mps"] - w) < 1e-9)

    nom = rows[0]
    still = [r for r in liquid if not r["turbulence"]]
    shift20 = float(cfg["constants"]["rho_liquid"]) * float(cfg["spray"]["tank_nominal_m3"]) * 0.020 / float(log["mass"][0, 0])
    h_demo, h_low = demo_height(cfg), float(md_["low"]["agl_max_m"])
    d_design = 1e6 * float(dr["design_droplet_m"])
    cal = [r for r in rows if "pump delivers" in r["case"]]
    worst = max(in_tol, key=lambda r: r["altitude_dev_max_m"])
    worst_r = max(robust, key=lambda r: r["altitude_dev_max_m"])
    rule_err = max(abs(r["drift_simple_rule_m"] - r["drift_m"]) / max(r["drift_m"], 1e-9) for r in dt_rows if r["release_height_m"] >= 20.0)
    tc = lg["terrain_clearance"]
    lp_ok = all(r["design_droplet_lands_from_centre_max_m"] <= r["limit_from_centre_m"] + 2.0 for r in lp if r["sprayed_mL"] > 0)
    d0 = dump[0]
    dump_ok = bool(all(r["left_in_tank_mL"] < 0.5 for r in dump[:4]) and all(r["pump_command_at_end"] == 0.0 for r in dump)
                   and all(abs(r["left_in_tank_mL"] - r["tank_at_start_mL"]) < 0.5 for r in dump[4:]))
    checks = {"R-04_straight": passed, "low_pass_design_droplet_inside_zone": bool(lp_ok), "dump_empties_the_tank_and_stops": dump_ok,
              "simple_drift_rule_within_15pct_above_20m": bool(rule_err <= 0.15)}
    md = header("S6 straight spray pass (R-04) and spray modes", cfg) + [
        f"**R-04 (straight flight): {pf(passed)}** — bag within its +-{tol:.0f} mm mounting tolerance: altitude deviation at most "
        f"{worst['altitude_dev_max_m']:.2f} m (limit {r4['altitude_tol_m']:.0f} m), no guard trip, in {len(in_tol)} cases "
        f"({sum(r['turbulence'] for r in in_tol)} in turbulence).  Other checks: "
        + ", ".join(f"`{k}` {pf(v)}" for k, v in checks.items() if k != "R-04_straight") + ".", "",
        f"## A. SPRAY_DEMO: the whole tank in LIQUID_FULL at {h_demo:.0f} m", "",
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
        "## B. Droplet drift, nozzle and clear area (Gate-2 item 8)", "",
        f"Downwind drift [m] at the SPRAY_DEMO height ({h_demo:.0f} m):", "",
        "| droplet [um] | settling speed [m/s] | " + " | ".join(f"wind {w:g} m/s" for w in winds) + " |", "|---|---|" + "---|" * len(winds),
        *[f"| {d:.0f} | {next(r['settling_speed_mps'] for r in dt_rows if r['droplet_um'] == d):.2f} | "
          + " | ".join(f"{drift(d, h_demo, w):.0f}" for w in winds) + " |" for d in sizes], "",
        f"Downwind drift [m] at the top of the SPRAY_LOW window ({h_low:.0f} m):", "",
        "| droplet [um] | " + " | ".join(f"wind {w:g} m/s" for w in winds) + " |", "|---|" + "---|" * len(winds),
        *[f"| {d:.0f} | " + " | ".join(f"{drift(d, h_low, w):.1f}" for w in winds) + " |" for d in sizes], "",
        f"- From {h_demo:.0f} m in a {w_demo:g} m/s wind a 200 um droplet lands {drift(200.0, h_demo, w_demo):.0f} m downwind and a 1000 um droplet "
        f"{drift(1000.0, h_demo, w_demo):.0f} m.  **Recommendation: a coarse nozzle** — a plain round orifice (solid stream, about 1 mm) or a "
        "low-pressure deflector type that produces drops of roughly 0.6-1 mm, instead of the 0.8 mm flat fan of the first estimate, whose spray is "
        "mostly below 400 um.  Type, pressure and the droplet size it really gives are TODO-VERIFY (bench test with water-sensitive paper).",
        f"- The script predicts the landing point as wind x height / settling speed of the design droplet ({d_design:.0f} um, "
        f"{float(dr['settling_speed_mps']):.2f} m/s).  Against the ballistic model this simple rule is within {100 * rule_err:.0f} % from 20 m upwards.",
        "- Clear area (no people, no property) around the zone centre:", "",
        report.md_table(ca, digits=3), "",
        f"  The aircraft and the predicted landing point of the design droplet are kept within {float(lg['zone_radius_m']) - float(dr['zone_margin_m']):.0f} m of the "
        f"centre (zone radius {float(lg['zone_radius_m']):.0f} m minus {float(dr['zone_margin_m']):.0f} m); the clear radius adds the extra drift of the finest "
        f"droplets considered ({1e6 * float(dr['fine_droplet_m']):.0f} um).",
        f"- SPRAY_LOW height window {float(md_['low']['agl_min_m']):.0f}-{h_low:.0f} m: the minimum is barometric drift {float(tc['baro_drift_m']):.0f} m + "
        f"height keeping {float(tc['height_keeping_m']):.0f} m + obstacles {float(tc['obstacle_m']):.0f} m (EST; no rangefinder is fitted).", "",
        "Footprint of the three size classes of the first nozzle estimate (ballistic), SPRAY_LOW heights:", "",
        report.md_table(fp, digits=3), "",
        "Not modelled: evaporation, propeller wash, wing wake, turbulent dispersion, drop break-up.  Planning numbers for the spray test only.", "",
        "## C. SPRAY_LOW: low pass in ELEVON mode through the spray zone", "",
        report.md_table(lp, digits=3), "",
        f"The pump flow dies away with a time constant of {float(cfg['spray']['pump']['tau_s']):.1f} s (EST), so the spray overruns the point where the "
        f"script switches off.  The zone check therefore also asks that the position {float(dr['pump_lead_s']):.1f} s ahead (along the ground "
        "velocity) is inside; `spray_stops_at_north_m` is where the flow has fallen below 5 %.  In a head wind the pump starts later "
        "(the droplets are carried back), in a cross wind the usable chord of the zone shrinks.", "",
        "## D. Dump before landing (Gate-2 item 7)", "",
        f"ELEVON mode, 25 deg circle inside the zone (never more than {dump[0]['largest_distance_from_centre_m']:.0f} m from its centre), pump at "
        "full rate.  The pump runs "
        f"{100 * float(md_['dump']['extra_run_fraction']):.0f} % of the tank volume past the estimated empty point, so that a pump that delivers "
        "less than its curve still empties the tank.", "",
        report.md_table(dump, digits=3), "",
        f"A full tank is emptied in {d0['emptied_after_s']:.0f} s; the aircraft then lands {d0['mass_change_g']:.0f} g lighter.  Outside the zone or "
        "below the height window nothing is released.", "",
        "Files: `spray_pass.csv/.png`, `timeseries_bag_in_place.csv`, `footprint.csv`, `drift_study.csv/.png`, `clear_area.csv`, "
        "`low_pass_elevon.csv`, `dump_before_landing.csv`.", ""]
    write_md(out, "s06.md", md)
    report.update_summary(NAME, cfg, (
        f"whole tank ({nom['sprayed_mL']:.0f} mL, {nom['track_m']:.0f} m track, {nom['deposition_mL_per_m']:.2f} mL/m) in LIQUID_FULL at {h_demo:.0f} m: "
        f"altitude deviation <= {worst['altitude_dev_max_m']:.2f} m with the bag within +-{tol:.0f} mm, {worst_r['altitude_dev_max_m']:.2f} m at +-20 mm -> "
        f"R-04 (straight) {pf(passed)}; drift from {h_demo:.0f} m in {w_demo:g} m/s: {drift(200.0, h_demo, w_demo):.0f} m (200 um) to "
        f"{drift(1000.0, h_demo, w_demo):.0f} m (1000 um); clear radius {max(r['clear_radius_m'] for r in ca):.0f} m; dump before landing empties the "
        f"tank in {d0['emptied_after_s']:.0f} s."))
    return {"passed": bool(all(checks.values())), "requirements": {"R-04": passed}, "checks": checks, "rows": rows, "footprint": fp,
            "drift": dt_rows, "clear_area": ca, "low_pass": lp, "dump": dump, "dir": str(out)}
