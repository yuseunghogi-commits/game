"""S3 — 360 deg turn at 25 deg bank in light turbulence; asserts R-02 and R-03.

LIQUID_FULL (roll and pitch by liquid, elevons frozen).  A set of Dryden gust
series (sigma_w from flight.turbulence_sigma_w) is flown in both turn
directions, plus still air.  For every run:

  R-02  the bank stays within 25 +- 5 deg from the moment it first enters the
        band until the heading has changed by 360 deg;
  R-03  during that window the filtered airspeed stays within +-1.5 m/s of the
        reference and the altitude within +-10 m; no guard trip.

The scenario passes when every run passes.  Pass rates over the uncertain
airframe are the job of S12.
"""
from __future__ import annotations

from .. import metrics
from .common import *  # noqa: F401,F403

NAME = "s03_turn"
ASSERTS = ["R-02", "R-03"]
N_GUST = 20
DURATION = 42.0


def fly(cfg, n_gust: int = N_GUST, seed: int = 303, level: int = 2, sigma: float = 1.0, **kw):
    """Runs: [right still, left still] + n_gust x [right, left]."""
    n = 2 + 2 * n_gust
    direction = np.array([+1.0, -1.0] * (1 + n_gust))
    gust_idx = np.repeat(np.arange(1 + n_gust), 2)
    sig = np.where(gust_idx == 0, 0.0, sigma)
    bank = np.radians(float(cfg["requirements"]["R-02"]["bank_deg"]))
    target = direction * bank
    sim = start(cfg, n, turbulence_on=True, seed=seed, gust_index=gust_idx, sigma_scale=sig, **kw)
    ev = engage(level) + [(T_CMD, lambda s: s.set_cmd(phi=target))]
    log = sim.run(DURATION, ev)
    return sim, log, target, sig


def evaluate(cfg, log, target) -> dict:
    r2, r3 = cfg["requirements"]["R-02"], cfg["requirements"]["R-03"]
    m = metrics.turn_metrics(log, T_CMD, target, float(cfg["flight"]["v_ref"]), H0, float(r2["tolerance_deg"]), float(r2["heading_change_deg"]))
    ok = m["captured"] & m["completed"] & ~m["tripped"] & m["liquid_all"]
    m["R-02"] = ok & (m["bank_err_max"] <= r2["tolerance_deg"] + 1e-6)
    m["R-03"] = ok & (m["v_err_max"] <= r3["airspeed_tol"]) & (m["h_err_max"] <= r3["altitude_tol_m"])
    return m


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    r2, r3 = cfg["requirements"]["R-02"], cfg["requirements"]["R-03"]
    v_ref = float(cfg["flight"]["v_ref"])
    sim, log, target, sig = fly(cfg)
    m = evaluate(cfg, log, target)
    t = log["t"]
    n = len(target)
    rows = [{"run": i, "direction": "right" if target[i] > 0 else "left", "turbulence": bool(sig[i] > 0),
             "bank_err_max_deg": m["bank_err_max"][i], "bank_err_after_3s_deg": m["bank_err_settled"][i], "airspeed_err_max_mps": m["v_err_max"][i],
             "altitude_err_max_m": m["h_err_max"][i], "turn_time_s": m["t_end"][i] - m["t_start"][i], "roll_piston_max": m["xr_max"][i],
             "pitch_piston_max": m["xp_max"][i], "sideslip_max_deg": m["beta_max"][i], "guard": int(m["reason"][i]),
             "R-02": bool(m["R-02"][i]), "R-03": bool(m["R-03"][i])} for i in range(n)]
    report.write_csv(out / "turn.csv", rows)
    turb = sig > 0
    p2, p3 = bool(m["R-02"].all()), bool(m["R-03"].all())
    worst = int(np.argmax(np.where(turb, m["v_err_max"] / r3["airspeed_tol"] + m["bank_err_settled"] / r2["tolerance_deg"], -1)))
    save_run_csv(out / "timeseries_worst.csv", log, worst)
    save_run_csv(out / "timeseries_still_air_right.csv", log, 0)

    deg = np.degrees
    bank = float(r2["bank_deg"])
    fig, axs = plt.subplots(4, 2, figsize=(13, 10), sharex=True)
    for col, sgn, name in ((0, +1, "right turn"), (1, -1, "left turn")):
        idx = np.where((np.sign(target) == sgn) & turb)[0]
        still = np.where((np.sign(target) == sgn) & ~turb)[0][0]
        series = [(sgn * deg(log["phi"]), "bank toward the turn [deg]", (bank - r2["tolerance_deg"], bank + r2["tolerance_deg"])),
                  (log["v_f"], "filtered airspeed [m/s]", (v_ref - r3["airspeed_tol"], v_ref + r3["airspeed_tol"])),
                  (log["h"], "altitude [m]", (H0 - r3["altitude_tol_m"], H0 + r3["altitude_tol_m"])),
                  (log["xp"], "pitch piston (thin) / roll piston (dotted)", None)]
        for row, (y, label, band) in enumerate(series):
            ax = axs[row, col]
            if band:
                ax.axhspan(band[0], band[1], color=C["green"], alpha=0.10, lw=0)
            for i in idx:
                ax.plot(t, y[i], color=C["liquid"], lw=0.5, alpha=0.5)
            ax.plot(t, y[still], color=C["black"], lw=1.4, label="still air")
            if row == 3:
                for i in idx:
                    ax.plot(t, log["xr"][i], ":", color=C["orange"], lw=0.5, alpha=0.5)
                ax.set_ylim(-1.05, 1.05)
            if row == 2:
                ax.set_ylim(H0 - 12, H0 + 12)
            ax.set_ylabel(label, fontsize=8)
            ax.grid(alpha=0.3)
            ax.axvline(T_CMD, color=C["light"], lw=0.8)
        axs[0, col].set_title(f"{name}: {len(idx)} gust series (blue), still air (black); green = requirement band", fontsize=9)
        axs[0, col].set_ylim(-5, 35)
        axs[3, col].set_xlabel("time [s]")
    fig.suptitle(f"S3 360 deg turn in LIQUID_FULL, sigma_w = {cfg['flight']['turbulence_sigma_w']} m/s, v_ref = {v_ref:.1f} m/s ({cfg['meta']['variant']})",
                 fontsize=11)
    fig.tight_layout()
    fig.savefig(out / "turn.png", dpi=130)
    plt.close(fig)

    fig, ax = plt.subplots(figsize=(6.5, 6))
    for i in np.where(turb)[0]:
        ax.plot(log["east"][i], log["north"][i], color=C["liquid"] if target[i] > 0 else C["orange"], lw=0.5, alpha=0.6)
    for i in np.where(~turb)[0]:
        ax.plot(log["east"][i], log["north"][i], color=C["black"], lw=1.2)
    ax.set_aspect("equal")
    ax.set_xlabel("east [m]")
    ax.set_ylabel("north [m]")
    ax.set_title("Ground tracks (no steady wind): right turns blue, left turns orange, still air black", fontsize=9)
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out / "track.png", dpi=130)
    plt.close(fig)

    def stat(key, sel):
        a = m[key][sel]
        return f"{a.mean():.2f} / {np.percentile(a, 95):.2f} / {a.max():.2f}"

    rate2, rate3 = float(m["R-02"][turb].mean()), float(m["R-03"][turb].mean())
    md = header("S3 360 deg turn in light turbulence (R-02, R-03)", cfg) + [
        f"LIQUID_FULL at v_ref = {v_ref:.1f} m/s, bank {bank:.0f} deg, Dryden sigma_w = {cfg['flight']['turbulence_sigma_w']} m/s "
        f"(scale lengths for {cfg['flight']['turbulence_altitude_m']:.0f} m), {int(turb.sum())} turbulent runs + 2 in still air.", "",
        f"- **R-02** (bank within +-{r2['tolerance_deg']:.0f} deg over {r2['heading_change_deg']:.0f} deg of heading): **{pf(p2)}** "
        f"({pct(rate2)} of the turbulent runs).",
        f"- **R-03** (filtered airspeed +-{r3['airspeed_tol']} m/s, altitude +-{r3['altitude_tol_m']:.0f} m): **{pf(p3)}** ({pct(rate3)}).", "",
        "| quantity (turbulent runs) | mean / 95th percentile / max | limit |", "|---|---|---|",
        f"| bank error over the window [deg] | {stat('bank_err_max', turb)} | {r2['tolerance_deg']:.0f} (the window opens when the bank enters the band) |",
        f"| bank error from 3 s after capture [deg] | {stat('bank_err_settled', turb)} | {r2['tolerance_deg']:.0f} |",
        f"| filtered-airspeed error [m/s] | {stat('v_err_max', turb)} | {r3['airspeed_tol']} |",
        f"| altitude error [m] | {stat('h_err_max', turb)} | {r3['altitude_tol_m']:.0f} |",
        f"| roll piston peak [-] | {stat('xr_max', turb)} | 1 (end stop) |",
        f"| pitch piston peak [-] | {stat('xp_max', turb)} | 1 (end stop) |",
        f"| sideslip peak [deg] | {stat('beta_max', turb)} | — |", "",
        f"Still air: pitch piston settles at {log['xp'][0, -100:].mean():+.2f} in the right turn and {log['xp'][1, -100:].mean():+.2f} in the left turn "
        "(load factor, pitch damping and the propeller's gyroscopic moment; the last one makes the two directions different).",
        f"Guard trips: {int(m['tripped'].sum())}.", "",
        "Files: `turn.csv`, `timeseries_worst.csv`, `timeseries_still_air_right.csv`, `turn.png`, `track.png`.", ""]
    write_md(out, "s03.md", md)
    passed = p2 and p3
    report.update_summary(NAME, cfg, (
        f"360 deg turn at {bank:.0f} deg, sigma_w {cfg['flight']['turbulence_sigma_w']} m/s, {int(turb.sum())} runs: bank error max "
        f"{m['bank_err_settled'][turb].max():.1f} deg (3 s after capture), airspeed error max {m['v_err_max'][turb].max():.2f} m/s, altitude error max "
        f"{m['h_err_max'][turb].max():.1f} m -> R-02 {pf(p2)} ({pct(rate2)}), R-03 {pf(p3)} ({pct(rate3)}); guard trips {int(m['tripped'].sum())}."))
    return {"passed": passed, "requirements": {"R-02": p2, "R-03": p3}, "rows": rows, "dir": str(out),
            "stats": {"bank_err_settled_max": float(m["bank_err_settled"][turb].max()), "v_err_max": float(m["v_err_max"][turb].max()),
                      "v_err_p95": float(np.percentile(m["v_err_max"][turb], 95)), "h_err_max": float(m["h_err_max"][turb].max()),
                      "xr_max": float(m["xr_max"][turb].max()), "xp_max": float(m["xp_max"][turb].max()), "rate_R02": rate2, "rate_R03": rate3,
                      "trips": int(m["tripped"].sum())}}
