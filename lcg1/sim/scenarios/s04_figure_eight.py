"""S4 — figure-eight: 360 deg right, bank reversal, 360 deg left, roll out.

LIQUID_FULL in still air and in light turbulence, with the ELEVON controller
flying the same gust series as a reference.  The bank reversal (-50 deg step)
is the largest liquid roll manoeuvre in the flight envelope.  No requirement
is asserted here; the R-02 / R-03 tolerances are used as yardsticks outside the
roll-in / reversal / roll-out transients.
"""
from __future__ import annotations

from .common import *  # noqa: F401,F403

NAME = "s04_figure_eight"
ASSERTS: list[str] = []
N_GUST = 8
DURATION = 72.0
T_TRANSIENT = 5.0


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    r2, r3 = cfg["requirements"]["R-02"], cfg["requirements"]["R-03"]
    v_ref = float(cfg["flight"]["v_ref"])
    bank = np.radians(float(r2["bank_deg"]))
    n = 2 * (1 + N_GUST)                       # [liquid, elevon] x (still air + gusts)
    level = np.tile([2, 0], 1 + N_GUST)
    gust_idx = np.repeat(np.arange(1 + N_GUST), 2)
    sig = np.where(gust_idx == 0, 0.0, 1.0)
    sim = start(cfg, n, turbulence_on=True, seed=404, gust_index=gust_idx, sigma_scale=sig)
    phase = np.zeros(n, dtype=int)
    turned = np.zeros(n)
    last_psi = np.zeros(n)
    t_phase = np.full((n, 4), np.nan)

    def hook(s, sens):
        d = np.angle(np.exp(1j * (sens.psi - last_psi)))
        last_psi[:] = sens.psi
        if s.t < T_CMD:
            return
        start_now = phase == 0
        phase[start_now] = 1
        turned[start_now] = 0.0
        t_phase[start_now, 0] = s.t
        turned[:] += d
        to2 = (phase == 1) & (turned >= 2 * np.pi)
        phase[to2] = 2
        turned[to2] = 0.0
        t_phase[to2, 1] = s.t
        to3 = (phase == 2) & (turned <= -2 * np.pi)
        phase[to3] = 3
        t_phase[to3, 2] = s.t
        s.cmd.phi[:] = np.where(phase == 1, bank, np.where(phase == 2, -bank, 0.0))

    ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2))]
    log = sim.run(DURATION, ev, hooks=[hook])
    t = log["t"]
    deg = np.degrees
    rows = []
    for i in range(n):
        steady = np.zeros(len(t), dtype=bool)
        for a, b in ((t_phase[i, 0], t_phase[i, 1]), (t_phase[i, 1], t_phase[i, 2])):
            if np.isfinite(a) and np.isfinite(b):
                steady |= (t >= a + T_TRANSIENT) & (t <= b - 0.2)
        err = np.abs(deg(log["phi"][i] - log["phi_cmd"][i]))
        rev = (t >= t_phase[i, 1]) if np.isfinite(t_phase[i, 1]) else np.zeros(len(t), dtype=bool)
        inside = rev & (np.abs(deg(log["phi"][i]) + deg(bank)) <= float(cfg["requirements"]["R-01"]["settle_band_deg"]))
        t_rev = float(t[np.argmax(inside)] - t_phase[i, 1]) if inside.any() else np.nan
        done = bool(np.isfinite(t_phase[i, 2]))
        rows.append({"run": i, "controller": "LIQUID_FULL" if level[i] == 2 else "ELEVON", "turbulence": bool(sig[i] > 0),
                     "completed": done, "bank_err_max_deg": float(err[steady].max()) if steady.any() else np.nan,
                     "bank_err_rms_deg": float(np.sqrt((err[steady] ** 2).mean())) if steady.any() else np.nan,
                     "airspeed_err_max_mps": float(np.abs(log["v_f"][i, t >= T_CMD] - v_ref).max()),
                     "altitude_err_max_m": float(np.abs(log["h"][i, t >= T_CMD] - H0).max()),
                     "reversal_time_s": t_rev, "total_time_s": float(t_phase[i, 2] - t_phase[i, 0]) if done else np.nan,
                     "roll_piston_max": float(np.abs(log["xr"][i]).max()), "pitch_piston_max": float(np.abs(log["xp"][i]).max()),
                     "guard": int(log["reason_final"][i]), "mode_end": int(log["mode"][i, -1])})
    report.write_csv(out / "figure_eight.csv", rows)
    save_run_csv(out / "timeseries_liquid_still_air.csv", log, 0)
    liq = [r for r in rows if r["controller"] == "LIQUID_FULL"]
    liq_t = [r for r in liq if r["turbulence"]]
    elv_t = [r for r in rows if r["controller"] == "ELEVON" and r["turbulence"]]
    ok = (all(r["completed"] and r["guard"] == 0 and r["mode_end"] == 2 for r in liq)
          and all(r["bank_err_max_deg"] <= r2["tolerance_deg"] and r["airspeed_err_max_mps"] <= r3["airspeed_tol"]
                  and r["altitude_err_max_m"] <= r3["altitude_tol_m"] for r in liq))

    fig = plt.figure(figsize=(13, 7.5))
    ax = fig.add_subplot(1, 2, 1)
    for i in range(2, n, 2):
        ax.plot(log["east"][i], log["north"][i], color=C["liquid"], lw=0.6, alpha=0.6)
    ax.plot(log["east"][0], log["north"][0], color=C["black"], lw=1.5, label="LIQUID_FULL, still air")
    ax.plot(log["east"][1], log["north"][1], "--", color=C["elevon"], lw=1.2, label="ELEVON, still air")
    ax.set_aspect("equal")
    ax.set_xlabel("east [m]")
    ax.set_ylabel("north [m]")
    ax.set_title(f"Figure-eight ground track ({N_GUST} gust series in blue)", fontsize=9)
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8)
    for row, (y, label) in enumerate(((deg(log["phi"]), "bank [deg]"), (log["v_f"], "filtered airspeed [m/s]"), (log["h"], "altitude [m]"),
                                      (log["xr"], "roll piston"))):
        ax = fig.add_subplot(4, 2, 2 * row + 2)
        for i in range(2, n, 2):
            ax.plot(t, y[i], color=C["liquid"], lw=0.5, alpha=0.5)
        ax.plot(t, y[0], color=C["black"], lw=1.3)
        if row == 0:
            ax.plot(t, deg(log["phi_cmd"][0]), ":", color=C["grey"], lw=1.0)
        ax.set_ylabel(label, fontsize=8)
        ax.grid(alpha=0.3)
    ax.set_xlabel("time [s]")
    fig.suptitle(f"S4 figure-eight in LIQUID_FULL at {v_ref:.1f} m/s ({cfg['meta']['variant']})", fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "figure_eight.png", dpi=130)
    plt.close(fig)

    def mx(rs, key):
        vals = [r[key] for r in rs if np.isfinite(r[key])]
        return max(vals) if vals else float("nan")

    md = header("S4 figure-eight", cfg) + [
        f"Right 360 deg at {deg(bank):.0f} deg bank, reversal, left 360 deg, roll out; v_ref = {v_ref:.1f} m/s; still air plus {N_GUST} gust "
        f"series (sigma_w {cfg['flight']['turbulence_sigma_w']} m/s).  Steady-turn statistics exclude the first {T_TRANSIENT:.0f} s after each bank command.", "",
        f"**Check (R-02/R-03 tolerances as yardstick, no guard trip): {pf(ok)}**", "",
        "| quantity | LIQUID_FULL still air | LIQUID_FULL turbulence (max) | ELEVON turbulence (max) |", "|---|---|---|---|",
        f"| bank error in the steady turns [deg] | {liq[0]['bank_err_max_deg']:.2f} | {mx(liq_t, 'bank_err_max_deg'):.2f} | {mx(elv_t, 'bank_err_max_deg'):.2f} |",
        f"| airspeed error [m/s] | {liq[0]['airspeed_err_max_mps']:.2f} | {mx(liq_t, 'airspeed_err_max_mps'):.2f} | {mx(elv_t, 'airspeed_err_max_mps'):.2f} |",
        f"| altitude error [m] | {liq[0]['altitude_err_max_m']:.2f} | {mx(liq_t, 'altitude_err_max_m'):.2f} | {mx(elv_t, 'altitude_err_max_m'):.2f} |",
        f"| bank reversal +{deg(bank):.0f} -> -{deg(bank):.0f} deg, time into +-2 deg [s] | {liq[0]['reversal_time_s']:.2f} | {mx(liq_t, 'reversal_time_s'):.2f} | {mx(elv_t, 'reversal_time_s'):.2f} |",
        f"| roll piston peak | {liq[0]['roll_piston_max']:.2f} | {mx(liq_t, 'roll_piston_max'):.2f} | — |",
        f"| pitch piston peak | {liq[0]['pitch_piston_max']:.2f} | {mx(liq_t, 'pitch_piston_max'):.2f} | — |", "",
        f"Guard trips in liquid runs: {sum(r['guard'] != 0 for r in liq)}.", "",
        "Files: `figure_eight.csv`, `timeseries_liquid_still_air.csv`, `figure_eight.png`.", ""]
    write_md(out, "s04.md", md)
    report.update_summary(NAME, cfg, (
        f"figure-eight in LIQUID_FULL, {N_GUST} gust series: steady-turn bank error max {mx(liq_t, 'bank_err_max_deg'):.1f} deg, airspeed error max "
        f"{mx(liq_t, 'airspeed_err_max_mps'):.2f} m/s, altitude error max {mx(liq_t, 'altitude_err_max_m'):.1f} m, bank reversal "
        f"{liq[0]['reversal_time_s']:.1f} s (elevon {rows[1]['reversal_time_s']:.1f} s), guard trips {sum(r['guard'] != 0 for r in liq)} -> {pf(ok)}."))
    return {"passed": ok, "requirements": {}, "rows": rows, "dir": str(out)}
