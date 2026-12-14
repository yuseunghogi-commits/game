"""S14 — take-off ground run, rotation with the elevons, and landing roll
(Gate-1 decision 3), with the spray tank full and empty.

The 6-DOF model with the landing-gear contact model (spring-damper legs,
rolling and side friction, steerable nose wheel, tail bumper) is flown by a
simple pilot model in ELEVON mode:

take-off   full throttle from rest, nose-wheel steering on the runway heading,
           full aft stick from the rotation speed until the nose is up, then
           the climb attitude; paved and short-grass surface, cross wind;
landing    powered approach at 1.25 x stall, flare at low height, throttle
           closed, nose-wheel steering, no brakes.

Reported: ground run, lift-off speed, distance to 10 m height, clearances of
the propeller and the tip fins, tail-bumper contact, gear loads, landing roll
and the deviation from the runway axis.  There is no work-order requirement
for these numbers; the checks below are the lead engineer's design rules.

Not modelled: ground effect, propeller slipstream on the elevons (pusher: the
propeller is behind them), tyre dynamics, uneven ground.
"""
from __future__ import annotations

from .. import gear as gearlib
from .. import sizing
from ..dynamics import quat_from_euler, rotmat
from ..flight import FlightSim
from ..geometry import fin_geometry
from .common import *  # noqa: F401,F403

NAME = "s14_ground_roll"
ASSERTS = []
SURFACES = ("paved", "short_grass")


def _height(sim, point):
    """Height above ground of a body point (N,)."""
    r = rotmat(sim.quat)
    return -(sim.pos[:, 2] + np.einsum("nj,j->n", r[:, 2, :], point))


def _points(cfg):
    fin = fin_geometry(cfg)
    geo_pts = {"fin_right": np.array([fin.x_trailing_edge, fin.y, fin.z_bottom]), "fin_left": np.array([fin.x_trailing_edge, -fin.y, fin.z_bottom])}
    return geo_pts


class Recorder:
    def __init__(self, sim, cfg):
        self.sim, self.rows = sim, []
        self.pts = _points(cfg)
        geo = sim.gear
        self.prop_tip = geo.prop_tip
        self.wheel = geo.main[0].copy()
        self.wheel[1] = 0.0
        n = sim.n
        self.min_prop, self.min_fin = np.full(n, np.inf), np.full(n, np.inf)
        self.max_load, self.max_bumper, self.max_steer = np.zeros(n), np.zeros(n), np.zeros(n)
        self.max_bank = np.zeros(n)

    def __call__(self, sim, sens, on_ground_like):
        loads = getattr(sim, "last_loads", None)
        hp = _height(sim, self.prop_tip)
        hf = np.minimum(_height(sim, self.pts["fin_right"]), _height(sim, self.pts["fin_left"]))
        m = on_ground_like
        self.min_prop = np.where(m, np.minimum(self.min_prop, hp), self.min_prop)
        self.min_fin = np.where(m, np.minimum(self.min_fin, hf), self.min_fin)
        self.max_bank = np.where(m, np.maximum(self.max_bank, np.abs(sens.phi)), self.max_bank)
        if loads is not None:
            self.max_load = np.maximum(self.max_load, loads[:, :3].sum(axis=1))
            self.max_bumper = np.maximum(self.max_bumper, loads[:, 3])
        self.max_steer = np.maximum(self.max_steer, np.abs(sim.steer))
        self.rows.append((sim.t, sens.v.copy(), sens.theta.copy(), _height(sim, self.wheel), 0.5 * (sim.de_left + sim.de_right), sim.pos[:, 0].copy(),
                          sim.pos[:, 1].copy(), sens.psi.copy(), sens.phi.copy(), sim.steer.copy(), sim.throttle.copy(),
                          np.zeros((sim.n, 4)) if loads is None else loads.copy()))

    def arrays(self):
        keys = ("t", "v", "theta", "h_wheel", "de", "x", "y", "psi", "phi", "steer", "throttle", "loads")
        out = {k: np.array([r[i] for r in self.rows]) for i, k in enumerate(keys)}
        return out


def _steer(cfg, sens, cross, chi):
    lim = np.radians(float(cfg["landing_gear"]["nose"]["steer_max_deg"]))
    gs = cfg["landing_gear"]["steering"]
    return np.clip(-float(gs["k_heading"]) * (sens.psi - chi) - float(gs["k_cross_track_per_m"]) * cross - float(gs["k_yaw_rate_s"]) * sens.r, -lim, lim)


def takeoff(cfg, cases, surface):
    n = len(cases)
    g = cfg["landing_gear"]
    tank = float(cfg["spray"]["tank_nominal_m3"])
    wind = np.array([[0.0, c.get("crosswind", 0.0), 0.0] for c in cases])
    sim = FlightSim(cfg, n=n, ground=True, surface=surface, wind=wind)
    vol = np.array([c.get("volume", tank) for c in cases])
    sim.spray.volume[:] = vol
    sim.ctl.spray_remaining[:] = vol
    geo = sim.gear
    mass = sim.mass_props()[0]
    st = sizing.stall_speeds(cfg)
    vs = st["v_stall_full"] * np.sqrt(mass / st["mass_full"])
    sim.wind[:] = 0.0
    sim.trim(float(g["v_climb_ratio"]) * vs, 20.0)          # feed-forward values of the baseline controller for the climb
    sim.wind[:] = wind
    th0 = geo.ground_incidence
    xm, zm = geo.main[0, 0], geo.main[0, 2]
    sim.quat = quat_from_euler(np.zeros(n), np.full(n, th0), np.zeros(n))
    sim.pos[:] = [0.0, 0.0, -(-xm * np.sin(th0) + zm * np.cos(th0)) + float(g["stiffness_static_deflection_m"])]
    sim.vb[:] = 0.0
    sim.om[:] = 0.0
    sim.prop.set_steady(np.zeros(n), np.zeros(n))
    sim.throttle[:] = 0.0
    sim.ctl.v_f[:] = 0.0
    sim.ctl.pitch_up_throw = np.radians(np.array([c.get("up_throw_deg", float(cfg["wing"]["elevon"]["pitch_up_throw_deg"])) for c in cases]))
    sim.set_cmd(on_ground=True, pitch_override=True, theta=th0, throttle_override=True, throttle=0.0, flying=False)
    v_r = float(g["v_rotate_ratio"]) * vs
    th_rot = min(np.radians(float(g["rotation_attitude_deg"])), geo.bumper_attitude) - np.radians(1.0)
    th_climb = np.radians(float(g["climb_attitude_deg"]))
    s = {"air": np.zeros(n, bool), "rot": np.zeros(n, bool), "t_rot": np.full(n, np.nan), "t_lo": np.full(n, np.nan), "x_lo": np.full(n, np.nan),
         "v_lo": np.full(n, np.nan), "x10": np.full(n, np.nan), "t_up": np.full(n, np.nan), "y_max": np.zeros(n), "psi_max": np.zeros(n)}
    rec = Recorder(sim, cfg)
    t_go = 1.0

    def hook(sm, sens):
        t = sm.t
        sm.cmd.throttle[:] = np.clip((t - t_go) / 1.0, 0.0, 1.0)
        rot = (sens.v >= v_r) & (t > t_go)
        s["t_rot"] = np.where(rot & ~s["rot"], t, s["t_rot"])
        s["rot"] |= rot
        up = s["rot"] & (sens.theta >= th_rot - np.radians(2.0))
        s["t_up"] = np.where(up & np.isnan(s["t_up"]), t, s["t_up"])
        pull = np.where(sens.theta < th_rot - np.radians(2.0), th_rot + np.radians(20.0), th_rot)   # full aft stick until the nose is up
        sm.cmd.theta[:] = np.where(s["air"], th_climb, np.where(s["rot"], pull, th0))
        loads = getattr(sm, "last_loads", None)
        if loads is not None:
            air = (loads[:, :3].sum(axis=1) <= 0.0) & s["rot"] & (_height(sm, rec.wheel) > 0.02)
            new = air & ~s["air"]
            for key, val in (("t_lo", t), ("x_lo", sm.pos[:, 0]), ("v_lo", sens.v)):
                s[key] = np.where(new, val, s[key])
            s["air"] |= air
            sm.cmd.on_ground[:] = ~s["air"]
            sm.cmd.flying[:] = s["air"]
        s["x10"] = np.where((_height(sm, rec.wheel) >= 10.0) & np.isnan(s["x10"]), sm.pos[:, 0], s["x10"])
        sm.cmd.steer[:] = np.where(s["air"], 0.0, _steer(cfg, sens, sm.pos[:, 1], 0.0))
        s["y_max"] = np.where(~s["air"], np.maximum(s["y_max"], np.abs(sm.pos[:, 1])), s["y_max"])
        s["psi_max"] = np.where(~s["air"], np.maximum(s["psi_max"], np.abs(sens.psi)), s["psi_max"])
        rec(sm, sens, ~s["air"] | (_height(sm, rec.wheel) < 0.5))

    log = sim.run(float(g["takeoff_sim_time_s"]), hooks=[hook])
    tr = rec.arrays()
    rows = []
    for i, c in enumerate(cases):
        w = float(mass[i] * sim.g)
        static = tr["loads"][int(0.8 * 50), i]
        rows.append({"case": c["name"], "surface": surface, "mass_g": 1e3 * float(mass[i]), "crosswind_mps": c.get("crosswind", 0.0),
                     "elevon_up_throw_deg": float(np.degrees(sim.ctl.pitch_up_throw[i])), "stall_speed_mps": float(vs[i]),
                     "rotation_started_mps": float(v_r[i]), "nose_up_after_s": float(s["t_up"][i] - s["t_rot"][i]),
                     "lift_off": bool(s["air"][i]), "lift_off_speed_mps": float(s["v_lo"][i]), "lift_off_speed_ratio": float(s["v_lo"][i] / vs[i]),
                     "ground_run_m": float(s["x_lo"][i]), "ground_run_time_s": float(s["t_lo"][i] - t_go), "distance_to_10m_m": float(s["x10"][i]),
                     "nose_load_share_static": float(static[2] / max(static[:3].sum(), 1e-9)),
                     "tail_bumper_load_max_N": float(rec.max_bumper[i]), "prop_clearance_min_m": float(rec.min_prop[i]),
                     "fin_clearance_min_m": float(rec.min_fin[i]), "bank_max_deg": float(np.degrees(rec.max_bank[i])),
                     "cross_track_max_m": float(s["y_max"][i]), "heading_dev_max_deg": float(np.degrees(s["psi_max"][i])),
                     "steer_max_deg": float(np.degrees(rec.max_steer[i])), "gear_load_max_over_weight": float(rec.max_load[i] / w)})
    return rows, tr, log


def landing(cfg, cases, surface):
    n = len(cases)
    g = cfg["landing_gear"]
    tank = float(cfg["spray"]["tank_nominal_m3"])
    wind = np.array([[0.0, c.get("crosswind", 0.0), 0.0] for c in cases])
    sim = FlightSim(cfg, n=n, ground=True, surface=surface, wind=wind)
    vol = np.array([c.get("volume", tank) for c in cases])
    sim.spray.volume[:] = vol
    sim.ctl.spray_remaining[:] = vol
    geo = sim.gear
    mass = sim.mass_props()[0]
    st = sizing.stall_speeds(cfg)
    vs = st["v_stall_full"] * np.sqrt(mass / st["mass_full"])
    v_app = float(g["v_approach_ratio"]) * vs
    h0 = float(g["approach_start_height_m"])
    sim.trim(v_app, h0)
    th_app = sim.ctl.theta_ff.copy()
    thr_app = sim.ctl.thr_ff.copy()
    chi = np.arctan2(wind[:, 1], v_app)               # ground track = runway axis (the aircraft arrives crabbed: no rudder)
    xm, zm = geo.main[0, 0], geo.main[0, 2]
    wheel = np.array([xm, 0.0, zm])
    sim.pos[:, 2] = -(h0 + (-xm * np.sin(th_app) + zm * np.cos(th_app)))    # main wheels h0 above the ground
    glide = np.radians(float(g["approach_glide_deg"]))
    sim.set_cmd(on_ground=False, pitch_override=True, theta=th_app - glide, throttle_override=True, throttle=float(g["approach_throttle_factor"]) * thr_app)
    th_td = min(np.radians(float(g["touchdown_attitude_deg"])), geo.bumper_attitude - np.radians(1.5))
    s = {"td": np.zeros(n, bool), "t_td": np.full(n, np.nan), "x_td": np.full(n, np.nan), "y_td": np.full(n, np.nan), "v_td": np.full(n, np.nan),
         "sink_td": np.full(n, np.nan), "crab_td": np.full(n, np.nan), "stop": np.zeros(n, bool), "t_stop": np.full(n, np.nan), "x_stop": np.full(n, np.nan),
         "y_stop": np.full(n, np.nan), "bounce": np.zeros(n), "cross_max": np.zeros(n), "psi_max": np.zeros(n), "flare": np.zeros(n, bool), "x5": np.full(n, np.nan), "v_last": np.zeros(n), "sink_hold": np.zeros(n), "psi_fast": np.zeros(n)}
    rec = Recorder(sim, cfg)
    h_flare = float(g["flare_height_m"])

    def cross_track(sm):
        dx, dy = sm.pos[:, 0] - np.nan_to_num(s["x_td"]), sm.pos[:, 1] - np.nan_to_num(s["y_td"])
        return -np.sin(chi) * dx + np.cos(chi) * dy

    def hook(sm, sens):
        t = sm.t
        hw = _height(sm, wheel)
        s["flare"] |= hw < h_flare
        loads = getattr(sm, "last_loads", None)
        if loads is not None:
            touch = loads[:, :2].sum(axis=1) > 0.0
            new = touch & ~s["td"]
            for key, val in (("t_td", t), ("x_td", sm.pos[:, 0]), ("y_td", sm.pos[:, 1]), ("v_td", s["v_last"]), ("sink_td", s["sink_hold"]), ("crab_td", sens.psi - chi)):
                s[key] = np.where(new, val, s[key])
            s["td"] |= touch
            s["bounce"] = np.where(s["td"] & ~touch & ~s["stop"], np.maximum(s["bounce"], hw), s["bounce"])
        sm.cmd.on_ground[:] = s["td"]
        th_flare = (th_app - glide) + (th_td - (th_app - glide)) * np.clip(1.0 - hw / h_flare, 0.0, 1.0)
        # speed and sink just before the wheels touch (the gear loads are sampled every 0.05 s)
        s["v_last"] = np.where(s["td"], s["v_last"], sens.v)
        s["sink_hold"] = np.where(s["td"], s["sink_hold"], np.where(hw < 0.15, np.maximum(s["sink_hold"], -sens.h_dot), -sens.h_dot))
        s["psi_fast"] = np.where(s["td"] & (sens.gs > 5.0), np.maximum(s["psi_fast"], np.abs(sens.psi - chi)), s["psi_fast"])
        sm.cmd.theta[:] = np.where(s["td"], geo.ground_incidence - np.radians(float(g["rollout_nose_down_deg"])), np.where(s["flare"], th_flare, th_app - glide))
        sm.cmd.throttle[:] = np.where(s["flare"], 0.0, float(g["approach_throttle_factor"]) * thr_app)
        ct = cross_track(sm)
        sm.cmd.steer[:] = np.where(s["td"], _steer(cfg, sens, ct, chi), 0.0)
        s["cross_max"] = np.where(s["td"], np.maximum(s["cross_max"], np.abs(ct)), s["cross_max"])
        s["psi_max"] = np.where(s["td"], np.maximum(s["psi_max"], np.abs(sens.psi - chi)), s["psi_max"])
        stop = s["td"] & (sens.gs < 1.0)
        new = stop & ~s["stop"]
        for key, val in (("t_stop", t), ("x_stop", sm.pos[:, 0]), ("y_stop", sm.pos[:, 1])):
            s[key] = np.where(new, val, s[key])
        s["stop"] |= stop
        s["x5"] = np.where(s["td"] & (sens.gs < 5.0) & np.isnan(s["x5"]), np.hypot(sm.pos[:, 0] - s["x_td"], sm.pos[:, 1] - s["y_td"]), s["x5"])
        rec(sm, sens, s["td"] | (hw < 0.5))

    log = sim.run(float(g["landing_sim_time_s"]), hooks=[hook])
    tr = rec.arrays()
    rows = []
    for i, c in enumerate(cases):
        w = float(mass[i] * sim.g)
        roll = float(np.hypot(s["x_stop"][i] - s["x_td"][i], s["y_stop"][i] - s["y_td"][i])) if s["stop"][i] else float("nan")
        rows.append({"case": c["name"], "surface": surface, "mass_g": 1e3 * float(mass[i]), "crosswind_mps": c.get("crosswind", 0.0),
                     "approach_speed_mps": float(v_app[i]), "touchdown": bool(s["td"][i]), "touchdown_speed_mps": float(s["v_td"][i]),
                     "touchdown_speed_ratio": float(s["v_td"][i] / vs[i]), "sink_rate_at_touchdown_mps": float(s["sink_td"][i]),
                     "crab_at_touchdown_deg": float(np.degrees(s["crab_td"][i])), "gear_load_max_over_weight": float(rec.max_load[i] / w),
                     "bounce_height_m": float(s["bounce"][i]), "tail_bumper_load_max_N": float(rec.max_bumper[i]),
                     "prop_clearance_min_m": float(rec.min_prop[i]), "fin_clearance_min_m": float(rec.min_fin[i]),
                     "bank_max_deg": float(np.degrees(rec.max_bank[i])), "stopped": bool(s["stop"][i]), "landing_roll_m": roll,
                     "roll_to_5mps_m": float(s["x5"][i]), "landing_roll_time_s": float(s["t_stop"][i] - s["t_td"][i]),
                     "cross_track_max_m": float(s["cross_max"][i]),
                     "heading_dev_above_5mps_deg": float(np.degrees(s["psi_fast"][i])), "heading_dev_max_deg": float(np.degrees(s["psi_max"][i])),
                     "steer_max_deg": float(np.degrees(rec.max_steer[i]))})
    return rows, tr, log


def _trace_plot(path, tr, names, title, idx, t_lim=None):
    fig, axs = plt.subplots(5, 1, figsize=(10, 11.5), sharex=True)
    pal = [C["black"], C["liquid"], C["elevon"], C["green"], C["orange"], C["purple"], C["grey"]]
    t = tr["t"]
    for j, i in enumerate(idx):
        col = pal[j % len(pal)]
        axs[0].plot(t, tr["v"][:, i], color=col, lw=1.2, label=names[i])
        axs[1].plot(t, np.degrees(tr["theta"][:, i]), color=col, lw=1.2)
        axs[2].plot(t, np.degrees(tr["de"][:, i]), color=col, lw=1.2)
        axs[3].plot(t, tr["h_wheel"][:, i], color=col, lw=1.2)
        axs[4].plot(t, tr["loads"][:, i, :2].sum(axis=1), color=col, lw=1.0)
        axs[4].plot(t, tr["loads"][:, i, 2], ":", color=col, lw=1.0)
    for ax, lab in zip(axs, ("airspeed [m/s]", "pitch attitude [deg]", "elevon, collective [deg]", "main-wheel height [m]",
                             "gear load [N]: mains (solid), nose (dotted)")):
        ax.set_ylabel(lab, fontsize=8)
        ax.grid(alpha=0.3)
    axs[3].set_ylim(-0.05, 3.0)
    axs[0].legend(fontsize=7, ncol=2)
    axs[0].set_title(title, fontsize=10)
    axs[-1].set_xlabel("time [s]")
    if t_lim:
        axs[-1].set_xlim(*t_lim)
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    g = cfg["landing_gear"]
    if not g.get("enabled", True):
        raise SystemExit("S14 needs landing_gear.enabled")
    up = float(cfg["wing"]["elevon"]["pitch_up_throw_deg"])
    xw = float(g["crosswind_check_mps"])
    to_cases = [{"name": "full tank"}, {"name": "empty tank", "volume": 0.0},
                {"name": f"full tank, {xw:.0f} m/s cross wind from the left", "crosswind": xw},
                {"name": f"full tank, {xw:.0f} m/s cross wind from the right", "crosswind": -xw},
                {"name": f"empty tank, {xw:.0f} m/s cross wind from the left", "volume": 0.0, "crosswind": xw}]
    for u in g["up_throw_study_deg"]:
        if abs(float(u) - up) > 1e-6:
            to_cases.append({"name": f"full tank, elevon up-throw {float(u):.0f} deg", "up_throw_deg": float(u)})
    ld_cases = [{"name": "empty tank", "volume": 0.0}, {"name": "full tank"},
                {"name": f"empty tank, {xw:.0f} m/s cross wind from the left", "volume": 0.0, "crosswind": xw},
                {"name": f"empty tank, {xw:.0f} m/s cross wind from the right", "volume": 0.0, "crosswind": -xw},
                {"name": f"full tank, {xw:.0f} m/s cross wind from the left", "crosswind": xw}]
    to_rows, ld_rows, traces = [], [], {}
    for surface in SURFACES:
        r, tr, _ = takeoff(cfg, to_cases, surface)
        to_rows += r
        traces[("to", surface)] = tr
        r, tr, _ = landing(cfg, ld_cases, surface)
        ld_rows += r
        traces[("ld", surface)] = tr
    report.write_csv(out / "takeoff.csv", to_rows)
    report.write_csv(out / "landing.csv", ld_rows)
    lay = sizing.recompute(cfg)["checks"]["gear"]
    layout_rows = [{"quantity": k, "value": v} for k, v in lay.items() if not isinstance(v, dict)] + \
                  [{"quantity": f"check: {k}", "value": pf(v)} for k, v in lay["checks"].items()]
    report.write_csv(out / "gear_layout.csv", layout_rows)
    names = [c["name"] for c in to_cases]
    _trace_plot(out / "takeoff_paved.png", traces[("to", "paved")], names, f"S14 take-off, paved ({cfg['meta']['variant']})", list(range(len(to_cases))), (0, 12))
    _trace_plot(out / "landing_paved.png", traces[("ld", "paved")], [c["name"] for c in ld_cases], f"S14 landing, paved ({cfg['meta']['variant']})",
                list(range(len(ld_cases))))

    base_to = [r for r in to_rows if abs(r["elevon_up_throw_deg"] - up) < 1e-6]
    study = [r for r in to_rows if r["surface"] == "paved" and r["crosswind_mps"] == 0 and r["mass_g"] > 1850]
    rules = g["rules"]
    checks = {
        "lift-off in every take-off case": all(r["lift_off"] for r in base_to),
        f"propeller clearance >= {1e3 * float(rules['prop_clearance_min_m']):.0f} mm in every case":
            min(r["prop_clearance_min_m"] for r in base_to + ld_rows) >= float(rules["prop_clearance_min_m"]),
        f"tip-fin clearance >= {1e3 * float(rules['fin_clearance_min_m']):.0f} mm in every case":
            min(r["fin_clearance_min_m"] for r in base_to + ld_rows) >= float(rules["fin_clearance_min_m"]),
        f"cross-track deviation <= {float(rules['cross_track_max_m']):.1f} m with {xw:.0f} m/s cross wind":
            max(r["cross_track_max_m"] for r in base_to + ld_rows) <= float(rules["cross_track_max_m"]),
        f"gear load <= {float(rules['gear_load_factor_max']):.1f} x weight": max(r["gear_load_max_over_weight"] for r in base_to + ld_rows) <= float(rules["gear_load_factor_max"]),
        "aircraft stops in every landing case": all(r["stopped"] for r in ld_rows),
        "static layout checks (propeller, tip-back, nose load, overturn, fins)": bool(lay["pass"]),
    }
    passed = bool(all(checks.values()))

    def sel(rows, surface, name):
        return [r for r in rows if r["surface"] == surface and r["case"] == name][0]

    tp, te = sel(to_rows, "paved", "full tank"), sel(to_rows, "paved", "empty tank")
    tg = sel(to_rows, "short_grass", "full tank")
    lp, lf = sel(ld_rows, "paved", "empty tank"), sel(ld_rows, "paved", "full tank")
    lg = sel(ld_rows, "short_grass", "empty tank")
    md = header("S14 take-off ground run, rotation and landing roll", cfg) + [
        f"**Design rules: {pf(passed)}**", ""] + [f"- {pf(v)} — {k}" for k, v in checks.items()] + ["",
        "## Take-off", "",
        f"- Paved, full tank ({tp['mass_g']:.0f} g): ground run {tp['ground_run_m']:.0f} m in {tp['ground_run_time_s']:.1f} s, lift-off at "
        f"{tp['lift_off_speed_mps']:.1f} m/s = {tp['lift_off_speed_ratio']:.2f} x stall, 10 m height reached {tp['distance_to_10m_m']:.0f} m from the start.  "
        f"Empty tank ({te['mass_g']:.0f} g): {te['ground_run_m']:.0f} m, {te['lift_off_speed_mps']:.1f} m/s.",
        f"- Short grass, full tank: ground run {tg['ground_run_m']:.0f} m, lift-off at {tg['lift_off_speed_mps']:.1f} m/s.",
        f"- **Rotation**: full aft stick is applied at {float(g['v_rotate_ratio']):.2f} x stall, but the nose only comes up "
        f"{tp['nose_up_after_s']:.1f} s later; the elevons (collective up-throw {up:.0f} deg) cannot lift the nose wheel earlier.  Lift-off therefore "
        f"happens at {tp['lift_off_speed_ratio']:.2f} x stall, not at the usual 1.1-1.2.  (The linear elevon model is optimistic at large deflections.)",
        "- Effect of the elevon up-throw (paved, full tank): " + "; ".join(
            f"{r['elevon_up_throw_deg']:.0f} deg -> lift-off at {r['lift_off_speed_ratio']:.2f} x stall after {r['ground_run_m']:.0f} m"
            for r in sorted(study, key=lambda r: r["elevon_up_throw_deg"])) + ".",
        f"- Cross wind {xw:.0f} m/s: largest deviation from the runway axis during the ground run {max(r['cross_track_max_m'] for r in base_to):.2f} m, "
        f"nose-wheel steering up to {max(r['steer_max_deg'] for r in base_to):.1f} deg, bank up to {max(r['bank_max_deg'] for r in base_to):.1f} deg, "
        f"smallest tip-fin clearance {1e3 * min(r['fin_clearance_min_m'] for r in base_to):.0f} mm.",
        f"- Smallest propeller clearance {1e3 * min(r['prop_clearance_min_m'] for r in base_to):.0f} mm; tail bumper load at most "
        f"{max(r['tail_bumper_load_max_N'] for r in base_to):.1f} N.", "",
        report.md_table(to_rows, digits=3), "",
        "## Landing", "",
        f"- Paved, empty tank: touchdown at {lp['touchdown_speed_mps']:.1f} m/s ({lp['touchdown_speed_ratio']:.2f} x stall) with {lp['sink_rate_at_touchdown_mps']:.2f} m/s sink, "
        f"gear load {lp['gear_load_max_over_weight']:.1f} x weight, **landing roll {lp['landing_roll_m']:.0f} m** in {lp['landing_roll_time_s']:.0f} s (no brakes; "
        f"{lp['roll_to_5mps_m']:.0f} m until below 5 m/s).  Full tank: {lf['landing_roll_m']:.0f} m.",
        f"- Short grass, empty tank: landing roll {lg['landing_roll_m']:.0f} m.",
        f"- Cross wind {xw:.0f} m/s: the aircraft has no rudder and touches down crabbed by up to {max(abs(r['crab_at_touchdown_deg']) for r in ld_rows):.0f} deg; "
        f"the gear straightens it with a deviation of at most {max(r['cross_track_max_m'] for r in ld_rows):.2f} m and a bank of at most "
        f"{max(r['bank_max_deg'] for r in ld_rows):.1f} deg (tip-fin clearance {1e3 * min(r['fin_clearance_min_m'] for r in ld_rows):.0f} mm).  Heading stays within "
        f"{max(r['heading_dev_above_5mps_deg'] for r in ld_rows):.0f} deg of the runway above 5 m/s; as the aircraft slows further it weathercocks into the wind "
        f"(up to {max(r['heading_dev_max_deg'] for r in ld_rows):.0f} deg) because the lightly loaded nose wheel cannot hold it.",
        f"- Smallest propeller clearance {1e3 * min(r['prop_clearance_min_m'] for r in ld_rows):.0f} mm; tail bumper load at most "
        f"{max(r['tail_bumper_load_max_N'] for r in ld_rows):.1f} N; bounce at most {1e3 * max(r['bounce_height_m'] for r in ld_rows):.0f} mm.", "",
        report.md_table(ld_rows, digits=3), "",
        "## Gear layout (static)", "",
        report.md_table(layout_rows, digits=4), "",
        "Files: `takeoff.csv`, `landing.csv`, `gear_layout.csv`, `takeoff_paved.png`, `landing_paved.png`.", ""]
    write_md(out, "s14.md", md)
    report.update_summary(NAME, cfg, (
        f"take-off full tank: {tp['ground_run_m']:.0f} m paved / {tg['ground_run_m']:.0f} m grass, lift-off at {tp['lift_off_speed_ratio']:.2f} x stall "
        f"(elevons lift the nose only {tp['nose_up_after_s']:.1f} s after full aft stick); landing roll without brakes {lp['landing_roll_m']:.0f} m paved / "
        f"{lg['landing_roll_m']:.0f} m grass; propeller clearance >= {1e3 * min(r['prop_clearance_min_m'] for r in base_to + ld_rows):.0f} mm -> design rules {pf(passed)}."))
    return {"passed": passed, "requirements": {}, "takeoff": to_rows, "landing": ld_rows, "layout": lay, "checks": checks, "dir": str(out)}
