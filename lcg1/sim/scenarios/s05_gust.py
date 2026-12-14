"""S5 — gust rejection: liquid steering vs elevons.

Part A (stochastic): straight and level for 50 s through the same Dryden gust
series with the three controllers (ELEVON, LIQUID_ROLL, LIQUID_FULL) at the
R-02 intensity and at twice that intensity.

Part B (discrete): single (1 - cos) gusts in still air — side gust, rolling
gust, up-gust and head-gust — and a sweep of the side-gust amplitude to find
where the liquid modes run out of authority (bank guard, 45 deg).

No requirement is asserted; the scenario quantifies how much worse (or not)
liquid steering holds the wings level, and what it costs in actuator activity.
"""
from __future__ import annotations

from .common import *  # noqa: F401,F403

NAME = "s05_gust"
ASSERTS: list[str] = []
CONTROLLERS = (("ELEVON", 0), ("LIQUID_ROLL", 1), ("LIQUID_FULL", 2))
N_SEED = 10
T_A = 50.0
T_B = 22.0
T_GUST = 6.0


def _shape(t, rise=0.5, hold=2.0):
    """(1 - cos) rise, hold, (1 - cos) fall; starts at T_GUST."""
    x = t - T_GUST
    if x <= 0 or x >= 2 * rise + hold:
        return 0.0
    if x < rise:
        return 0.5 * (1 - np.cos(np.pi * x / rise))
    if x < rise + hold:
        return 1.0
    return 0.5 * (1 + np.cos(np.pi * (x - rise - hold) / rise))


def part_a(cfg):
    scales = (1.0, 2.0)
    combos = [(name, level, sc, seed) for sc in scales for seed in range(N_SEED) for name, level in CONTROLLERS]
    n = len(combos)
    level = np.array([c[1] for c in combos])
    sig = np.array([c[2] for c in combos])
    gust_idx = np.array([c[3] for c in combos])
    sim = start(cfg, n, turbulence_on=True, seed=505, gust_index=gust_idx, sigma_scale=sig)
    ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2))]
    log = sim.run(T_A, ev)
    t = log["t"]
    w = t >= T_CMD
    dt = t[1] - t[0]
    v_ref = float(cfg["flight"]["v_ref"])
    deg = np.degrees
    rows = []
    for sc in scales:
        for name, lv in CONTROLLERS:
            idx = np.where((level == lv) & (sig == sc))[0]
            phi = deg(log["phi"][idx][:, w])
            rows.append({
                "sigma_w_mps": sc * float(cfg["flight"]["turbulence_sigma_w"]), "controller": name,
                "bank_rms_deg": float(np.sqrt((phi**2).mean())), "bank_max_deg": float(np.abs(phi).max()),
                "sideslip_rms_deg": float(np.sqrt((deg(log["beta"][idx][:, w]) ** 2).mean())),
                "airspeed_err_rms_mps": float(np.sqrt(((log["v_f"][idx][:, w] - v_ref) ** 2).mean())),
                "airspeed_err_max_mps": float(np.abs(log["v_f"][idx][:, w] - v_ref).max()),
                "altitude_err_max_m": float(np.abs(log["h"][idx][:, w] - H0).max()),
                "heading_drift_max_deg": float(np.abs(deg(np.unwrap(log["psi"][idx].astype(float), axis=1))[:, w]).max()),
                "roll_piston_rms": float(np.sqrt((log["xr"][idx][:, w] ** 2).mean())),
                "roll_piston_saturated_pct": float(100 * (np.abs(log["xr_cmd"][idx][:, w]) > 0.98).mean()),
                "pitch_piston_rms": float(np.sqrt((log["xp"][idx][:, w] ** 2).mean())),
                "pitch_piston_saturated_pct": float(100 * (np.abs(log["xp_cmd"][idx][:, w]) > 0.98).mean()),
                "roll_piston_travel_per_s": float(np.abs(np.diff(log["xr"][idx][:, w], axis=1)).sum(axis=1).mean() / (w.sum() * dt)),
                "pitch_piston_travel_per_s": float(np.abs(np.diff(log["xp"][idx][:, w], axis=1)).sum(axis=1).mean() / (w.sum() * dt)),
                "roll_servo_current_mean_A": float(log["i_roll_servo"][idx][:, w].mean()),
                "pitch_servo_current_mean_A": float(log["i_pitch_servo"][idx][:, w].mean()),
                "elevon_travel_deg_per_s": float(np.abs(np.diff(deg(log["de_left"][idx][:, w]), axis=1)).sum(axis=1).mean() / (w.sum() * dt)),
                "guard_trips": int((log["reason_final"][idx] != 0).sum()),
                "saturation_guard_trips": int(np.isin(log["reason_final"][idx], (10, 11)).sum()), "runs": int(len(idx))})
    return rows, log, combos


def part_b(cfg):
    kinds = (("side gust 3 m/s", 1, 3.0), ("rolling gust 0.3 rad/s", 3, 0.3), ("up-gust 2 m/s", 2, -2.0), ("head-gust 2 m/s", 0, -2.0))
    sweep = (1.0, 2.0, 4.0, 5.0, 6.0, 8.0)
    combos = [(label, comp, amp, name, level) for label, comp, amp in kinds for name, level in CONTROLLERS]
    combos += [(f"side gust {a:g} m/s", 1, a, name, level) for a in sweep for name, level in CONTROLLERS]
    n = len(combos)
    level = np.array([c[4] for c in combos])
    comp = np.array([c[1] for c in combos])
    amp = np.array([c[2] for c in combos])
    sim = start(cfg, n)
    mask = np.zeros((n, 4))
    mask[np.arange(n), comp] = amp
    sim.gust_extra = lambda t: mask * _shape(t)
    ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2))]
    log = sim.run(T_B, ev)
    t = log["t"]
    w = t >= T_GUST
    deg = np.degrees
    v_ref = float(cfg["flight"]["v_ref"])
    rows = []
    for i, c in enumerate(combos):
        phi = deg(log["phi"][i])
        out_band = (np.abs(phi) > 2.0) & w
        t_back = float(t[len(t) - 1 - np.argmax(out_band[::-1])] - T_GUST) if out_band.any() else 0.0
        rows.append({"gust": c[0], "controller": c[3], "bank_peak_deg": float(np.abs(phi[w]).max()),
                     "sideslip_peak_deg": float(np.abs(deg(log["beta"][i, w])).max()),
                     "airspeed_dev_mps": float(np.abs(log["v_f"][i, w] - v_ref).max()), "altitude_dev_m": float(np.abs(log["h"][i, w] - H0).max()),
                     "heading_change_deg": float(deg(np.unwrap(log["psi"][i].astype(float))[-1])),
                     "time_back_within_2deg_s": t_back, "roll_piston_peak": float(np.abs(log["xr"][i, w]).max()),
                     "guard": int(log["reason_final"][i]), "mode_end": int(log["mode"][i, -1])})
    return rows, log, combos, len(kinds) * len(CONTROLLERS)


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    rows_a, log_a, combos_a = part_a(cfg)
    rows_b, log_b, combos_b, n_kind = part_b(cfg)
    report.write_csv(out / "turbulence.csv", rows_a)
    report.write_csv(out / "discrete_gusts.csv", rows_b)
    col = {"ELEVON": C["elevon"], "LIQUID_ROLL": C["green"], "LIQUID_FULL": C["liquid"]}
    deg = np.degrees

    # figure A: one gust series, three controllers, both intensities
    t = log_a["t"]
    fig, axs = plt.subplots(3, 2, figsize=(13, 7.5), sharex=True)
    for cidx, sc in enumerate((1.0, 2.0)):
        for i, c in enumerate(combos_a):
            if c[2] != sc or c[3] != 0:
                continue
            axs[0, cidx].plot(t, deg(log_a["phi"][i]), color=col[c[0]], lw=0.9, label=c[0])
            axs[1, cidx].plot(t, log_a["v_f"][i], color=col[c[0]], lw=0.9)
            if c[1] >= 1:
                axs[2, cidx].plot(t, log_a["xr"][i], color=col[c[0]], lw=0.7)
        axs[0, cidx].set_title(f"sigma_w = {sc * cfg['flight']['turbulence_sigma_w']:.1f} m/s (one of {N_SEED} gust series)", fontsize=9)
        axs[0, cidx].legend(fontsize=7, ncol=3)
        axs[2, cidx].set_xlabel("time [s]")
        axs[2, cidx].set_ylim(-1.05, 1.05)
    for row, lab in enumerate(("bank [deg]", "filtered airspeed [m/s]", "roll piston")):
        axs[row, 0].set_ylabel(lab)
        for ax in axs[row]:
            ax.grid(alpha=0.3)
    fig.suptitle(f"S5 straight flight in turbulence: liquid vs elevon ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "turbulence.png", dpi=130)
    plt.close(fig)

    # figure B: discrete gusts
    t = log_b["t"]
    fig, axs = plt.subplots(2, 4, figsize=(15, 6), sharex=True)
    for k in range(4):
        for j in range(3):
            i = 3 * k + j
            c = combos_b[i]
            axs[0, k].plot(t, deg(log_b["phi"][i]), color=col[c[3]], lw=1.1, label=c[3])
            axs[1, k].plot(t, deg(log_b["beta"][i]) if k < 2 else log_b["v_f"][i], color=col[c[3]], lw=1.1)
        axs[0, k].set_title(combos_b[3 * k][0], fontsize=9)
        axs[1, k].set_xlabel("time [s]")
        axs[1, k].set_ylabel("sideslip [deg]" if k < 2 else "filtered airspeed [m/s]", fontsize=8)
        for ax in axs[:, k]:
            ax.grid(alpha=0.3)
            ax.axvline(T_GUST, color=C["light"], lw=0.8)
    axs[0, 0].set_ylabel("bank [deg]")
    axs[0, 0].legend(fontsize=7)
    fig.suptitle(f"S5 discrete gusts (0.5 s rise, 2 s hold) in still air ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "discrete_gusts.png", dpi=130)
    plt.close(fig)

    def a(sc, name, key):
        return next(r[key] for r in rows_a if abs(r["sigma_w_mps"] - sc * cfg["flight"]["turbulence_sigma_w"]) < 1e-9 and r["controller"] == name)

    sweep = [r for r in rows_b[n_kind:]] + [r for r in rows_b[:3]]
    limit = {}
    for name, _ in CONTROLLERS[1:]:
        ok_amps = sorted(float(r["gust"].split()[2]) for r in sweep if r["controller"] == name and r["guard"] == 0)
        bad_amps = sorted(float(r["gust"].split()[2]) for r in sweep if r["controller"] == name and r["guard"] != 0)
        limit[name] = (max([x for x in ok_amps if not bad_amps or x < bad_amps[0]], default=0.0), bad_amps[0] if bad_amps else None)
    trips = sum(r["guard_trips"] for r in rows_a if r["controller"] != "ELEVON")
    sat_trips = sum(r["saturation_guard_trips"] for r in rows_a if r["controller"] != "ELEVON")
    cols_a = ["sigma_w_mps", "controller", "bank_rms_deg", "bank_max_deg", "sideslip_rms_deg", "airspeed_err_rms_mps", "airspeed_err_max_mps",
              "altitude_err_max_m", "roll_piston_rms", "roll_piston_saturated_pct", "pitch_piston_saturated_pct", "roll_piston_travel_per_s",
              "roll_servo_current_mean_A", "pitch_servo_current_mean_A", "guard_trips", "saturation_guard_trips"]
    md = header("S5 gust rejection: liquid vs elevon", cfg) + [
        f"## A. Straight flight through Dryden turbulence ({N_SEED} gust series x {T_A - T_CMD:.0f} s each)", "",
        report.md_table(rows_a, cols_a, 3), "",
        f"At the R-02 intensity the bank r.m.s. is {a(1.0, 'LIQUID_FULL', 'bank_rms_deg'):.2f} deg with liquid steering against "
        f"{a(1.0, 'ELEVON', 'bank_rms_deg'):.2f} deg with elevons; at twice the intensity {a(2.0, 'LIQUID_FULL', 'bank_rms_deg'):.2f} against "
        f"{a(2.0, 'ELEVON', 'bank_rms_deg'):.2f} deg, with the roll piston at its end stop "
        f"{a(2.0, 'LIQUID_FULL', 'roll_piston_saturated_pct'):.1f} % of the time.  Guard trips in liquid modes: {trips} of "
        f"{sum(r['runs'] for r in rows_a if r['controller'] != 'ELEVON')} runs, of which {sat_trips} by the saturation guards (nuisance trips; dwell "
        f"{cfg['control']['guard']['roll_saturation_time_s']:g} s roll, {cfg['control']['guard']['pitch_saturation_time_s']:g} s pitch — "
        "see S18 for the rate over more gust series and stronger turbulence).", "",
        "## B. Discrete gusts in still air", "",
        report.md_table(rows_b, digits=3), "",
        "Side-gust amplitude the liquid modes survive without a guard trip (0.5 s rise): "
        + "; ".join(f"{k}: up to {v[0]:g} m/s" + (f" (trip at {v[1]:g} m/s)" if v[1] else " (no trip up to 8 m/s)") for k, v in limit.items()) + ".", "",
        "Files: `turbulence.csv`, `discrete_gusts.csv`, `turbulence.png`, `discrete_gusts.png`.", ""]
    write_md(out, "s05.md", md)
    report.update_summary(NAME, cfg, (
        f"straight flight, sigma_w {cfg['flight']['turbulence_sigma_w']} / {2 * cfg['flight']['turbulence_sigma_w']} m/s: bank r.m.s. liquid "
        f"{a(1.0, 'LIQUID_FULL', 'bank_rms_deg'):.2f} / {a(2.0, 'LIQUID_FULL', 'bank_rms_deg'):.2f} deg vs elevon "
        f"{a(1.0, 'ELEVON', 'bank_rms_deg'):.2f} / {a(2.0, 'ELEVON', 'bank_rms_deg'):.2f} deg; 3 m/s side gust: bank peak liquid "
        f"{rows_b[2]['bank_peak_deg']:.1f} deg vs elevon {rows_b[0]['bank_peak_deg']:.1f} deg; liquid survives side gusts up to "
        f"{limit['LIQUID_FULL'][0]:g} m/s; guard trips in turbulence {trips}."))
    return {"passed": trips == 0, "requirements": {}, "turbulence": rows_a, "discrete": rows_b, "side_gust_limit": limit, "saturation_trips": sat_trips, "dir": str(out)}
