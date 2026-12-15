"""Failure injection and recovery metrics for S8-S11 (requirements R-06, R-07).

A *case* is a dict:

    name        label
    level       controller state before the failure (2 = LIQUID_FULL, 1 = LIQUID_ROLL)
    phi_deg     bank command flown before and after the failure (0 = straight)
    inject      function(sim, idx) applied at T_FAIL to the run(s) ``idx``
    overrides   optional nested dict merged into the configuration (e.g. no feedback pot)
    h0          optional start height [m]

Cases with the same ``overrides`` are flown together in one batch.

Recovery (R-06): after the failure the aircraft must end up in controlled
flight on the elevons (or stay in controlled liquid flight if no guard trips).
"Controlled" = bank within +-5 deg of the command, vertical speed within
+-1.5 m/s, airspeed above the guard speed and no stall, continuously for 3 s.
Reported:

* detect_time_s    failure -> guard trip (nan if no guard trips);
* recover_time_s   guard trip (or the failure, if no guard trips) -> start of
                   the first 3 s of controlled flight that follows an upset
                   (0 if the flight never leaves the controlled band);
* altitude_loss_m  height at the failure minus the lowest height afterwards;
* largest bank / pitch excursion, lowest airspeed, the share of the elevon
  roll throw used at the end.

Pass criteria (EST, set in the YAML): altitude loss and recovery time limits,
no stall, controlled flight at the end of the run.

Revert (R-07): ``handback_delay_s`` is the time from the guard condition to
the end of the elevon override, i.e. until the baseline controller moves the
elevons again.  The guard condition is timed on the sensor signals for bank,
pitch, height and RC failsafe, and at the event for a flight-mode change, a
script error and a script crash (where the override simply expires, D-08).
The airspeed guards act on the low-pass filtered airspeed; for them the
delay behind the unfiltered airspeed is reported separately
(``airspeed_filter_lag_s``).  It must be <= 0.3 s.  The pistons must get a
centre command in the same cycle, without the slew limit; the time until both
are within 0.05 of centre is reported.
"""
from __future__ import annotations

import numpy as np

from . import control as ctl
from .config import deep_merge
from .scenarios.common import H0, T_FULL, T_ROLL, start

T_BANK = 6.0     # bank command applied
T_FAIL = 14.0
DURATION = 40.0


def fly(cfg: dict, cases: list[dict], duration: float = DURATION, turbulence: bool = False, seed: int = 808) -> list[dict]:
    """Fly all cases; returns one result dict per case (metrics + its log slice index)."""
    results: list[dict] = [None] * len(cases)
    groups: dict[str, list[int]] = {}
    for i, c in enumerate(cases):
        groups.setdefault(repr(sorted((c.get("overrides") or {}).items(), key=str)) + f"|{c.get('h0', H0)}", []).append(i)
    for idxs in groups.values():
        sub = [cases[i] for i in idxs]
        c0 = deep_merge(cfg, sub[0].get("overrides") or {})
        c0["meta"] = dict(cfg["meta"])
        n = len(sub)
        h0 = float(sub[0].get("h0", H0))
        tank = float(c0["spray"]["tank_nominal_m3"])
        sim = start(c0, n, h=h0, turbulence_on=turbulence, seed=seed, gust_index=np.zeros(n, dtype=int),
                    spray_volume=np.array([c.get("spray_volume", tank) for c in sub]))
        level = np.array([c.get("level", 2) for c in sub])
        phi = np.radians([c.get("phi_deg", 0.0) for c in sub])
        ev = [(T_ROLL, lambda s: s.set_cmd(level >= 1, sw=1)), (T_FULL, lambda s: s.set_cmd(level >= 2, sw=2)),
              (T_BANK, lambda s: s.set_cmd(phi=phi))]
        for k, c in enumerate(sub):
            for t_pre, fn in c.get("pre", ()):      # extra events before the failure (e.g. start spraying)
                ev.append((float(t_pre), (lambda s, k=k, fn=fn: fn(s, k))))
            if c.get("inject") is not None:
                ev.append((float(c.get("t_fail", T_FAIL)), (lambda s, k=k, fn=c["inject"]: fn(s, k))))
        log = sim.run(duration, ev)
        for k, i in enumerate(idxs):
            results[i] = recovery_metrics(c0, log, k, float(sub[k].get("t_fail", T_FAIL)), h0)
            results[i].update({"case": sub[k]["name"], "_log": log, "_k": k, "level": int(level[k]), "phi_cmd_deg": float(np.degrees(phi[k]))})
    return results


def recovery_metrics(cfg: dict, log: dict, k: int, t_fail: float, h0: float, par: dict | None = None, bank_tol: float = 5.0,
                     hdot_tol: float = 1.5) -> dict:
    t = log["t"]
    dt = t[1] - t[0]
    req = cfg["requirements"]
    after = t >= t_fail
    i_f = int(np.argmax(after))
    deg = np.degrees
    phi, theta, v, h = deg(log["phi"][k]), deg(log["theta"][k]), log["v"][k], log["h"][k]
    phi_cmd = deg(log["phi_cmd"][k])
    mode = log["mode"][k]
    t_trip = float(log["t_trip"][k])
    early = bool(np.isfinite(t_trip) and t_trip < t_fail - 1e-6)     # a guard had latched ELEVON before the event: case not reached
    tripped = bool(np.isfinite(t_trip) and not early)
    par = par or ctl.controller_params(cfg)
    ok = (np.abs(phi - phi_cmd) <= bank_tol) & (np.abs(log["h_dot"][k]) <= hdot_tol) & (v >= par["v_guard"]) & (log["excess"][k] <= 0.0)
    win = int(round(3.0 / dt))
    run_ok = np.convolve(ok.astype(float), np.ones(win), mode="full")[win - 1:][: len(t)] >= win - 0.5   # ok for the next 3 s
    t_ref = t_trip if tripped else t_fail
    bad = np.where(~ok & (t >= t_ref - 1e-9))[0]
    if len(bad) == 0:
        t_rec = 0.0
    else:
        cand = np.where(run_ok & (t >= t[bad[0]]))[0]
        t_rec = float(t[cand[0]] - t_ref) if len(cand) else np.inf
    # the state must also hold at the end of the run
    stable_end = bool(ok[-win:].all())
    alt_loss = float(h[i_f] - h[after].min())
    i_low = int(np.argmin(np.where(after, h, np.inf)))
    throw = float(cfg["wing"]["elevon"]["roll_throw_deg"])
    da = 0.5 * deg(log["de_left"][k] - log["de_right"][k])
    t_cond = float(log["t_cond"][k])
    i_trip = int(np.argmax(t >= t_trip)) if tripped else None
    recentre = np.nan
    if tripped:
        centred = (np.abs(log["xr"][k]) < 0.05) & (np.abs(log["xp"][k]) < 0.05) & (t >= t_trip)
        recentre = float(t[np.argmax(centred)] - t_trip) if centred.any() else np.inf
    r6 = req["R-06"]
    reason = int(log["reason_final"][k]) if tripped else 0
    t_off = float(log["t_override_off"][k])
    off_after = bool(np.isfinite(t_off) and t_off >= t_fail - 1e-6)
    if tripped and reason in (1, 2, 5, 6) and np.isfinite(t_cond):
        handback = t_off - t_cond if off_after else np.inf
    elif tripped and reason in (8, 9):
        handback = t_off - t_fail if off_after else np.inf
    elif not tripped and off_after:      # script died: the override expired by itself
        handback = t_off - t_fail
    elif tripped and off_after:          # guards defined with a filter or a persistence time (airspeed, piston-follow,
        handback = t_off - t_trip        # roll saturation): the guard condition is the moment the guard decides
    else:
        handback = np.nan
    lag = np.nan
    if tripped and reason in (3, 4):
        raw = (v < par["v_guard"]) if reason == 3 else (v > par["v_max"])
        first = np.where(raw & after)[0]
        lag = float(t_trip - t[first[0]]) if len(first) else np.nan
    cmd_zero = np.nan
    if tripped:
        j = min(i_trip + 1, len(t) - 1)
        cmd_zero = bool(abs(log["xr_cmd"][k, j]) < 1e-6 and abs(log["xp_cmd"][k, j]) < 1e-6)
    # a guard can trip before the failure is injected (e.g. the height or the pitch-saturation guard in a turn with the
    # pitch end stops at their initial setting): the planned event then meets an aircraft that is already back on its
    # elevons.  Such a case counts as "no guard trip" for the event and is reported as not reached (guard_before_failure).
    before_guard = (t >= t_fail) & (t <= t_trip) if tripped else np.zeros(len(t), dtype=bool)
    out = {"guard_tripped": tripped, "guard": ctl.GUARD_NAMES[reason] if tripped else "none",
           "detect_time_s": (t_trip - t_fail) if tripped else np.nan,
           "handback_delay_s": handback, "airspeed_filter_lag_s": lag, "centre_cmd_immediate": cmd_zero,
           "bank_max_deg": float(np.abs(phi[after]).max()), "pitch_min_deg": float(theta[after].min()), "pitch_max_deg": float(theta[after].max()),
           "airspeed_min_mps": float(v[after].min()), "airspeed_max_mps": float(v[after].max()),
           "altitude_loss_m": alt_loss, "altitude_min_m": float(h[after].min()),
           "altitude_at_guard_m": float(h[i_trip]) if tripped else np.nan,
           "altitude_loss_before_guard_m": float(h[i_f] - h[before_guard].min()) if before_guard.any() else np.nan,
           "guard_before_failure": ctl.GUARD_NAMES[int(log["reason_final"][k])] if early else "none",
           "guard_before_failure_lead_s": (t_fail - t_trip) if early else np.nan,
           "altitude_loss_after_guard_m": float(h[i_trip] - h[t >= t_trip].min()) if tripped else np.nan,
           "bank_at_guard_deg": float(abs(phi[i_trip])) if tripped else np.nan,
           "recover_time_s": t_rec, "stable_at_end": stable_end,
           "stalled": bool((log["excess"][k, after] > 0).any()),
           "elevon_roll_share_end_pct": float(100 * np.abs(da[-win:]).mean() / throw),
           "piston_recentre_time_s": recentre, "mode_end": ctl.MODE_NAMES[int(mode[-1])],
           "elevons_live_at_end": not bool(log["override"][k, -1]),
           "roll_piston_end": float(log["xr"][k, -1]), "pitch_piston_end": float(log["xp"][k, -1])}
    out["R-06"] = bool(stable_end and np.isfinite(t_rec) and t_rec <= r6["recover_time_s"] and alt_loss <= r6["altitude_loss_max_m"]
                       and not out["stalled"])
    out["R-07"] = None if np.isnan(handback) else bool(handback <= req["R-07"]["revert_time_s"] + 1e-9
                                                       and (cmd_zero is not False))
    return out


# ---- injectors ----------------------------------------------------------------
def roll_hardover(x: float):
    def fn(sim, k):
        sim.xr_force[k] = x
    return fn


def pitch_hardover(x: float):
    def fn(sim, k):
        sim.xp_force[k] = x
    return fn


def roll_stuck(sim, k):
    sim.roll.jam[k] = True


def pitch_stuck(sim, k):
    sim.pitch.jam[k] = True


def leak(loop: str, side: int, rate: float):
    def fn(sim, k):
        getattr(sim, loop).leak[k, side] = rate
    return fn


def air(loop: str, volume: float, side=None, in_cell: bool = False):
    def fn(sim, k):
        getattr(sim, loop).set_air(volume, side=side, in_cell=in_cell, idx=k)
    return fn


def gust_shape(x: float, rise: float, hold: float) -> float:
    """(1 - cos) rise, hold, (1 - cos) fall."""
    if x <= 0 or x >= 2 * rise + hold:
        return 0.0
    if x < rise:
        return 0.5 * (1 - np.cos(np.pi * x / rise))
    if x < rise + hold:
        return 1.0
    return 0.5 * (1 + np.cos(np.pi * (x - rise - hold) / rise))


def discrete_gust(component: int, amplitude: float, rise: float = 0.3, hold: float = 0.6):
    """Discrete gust on run k from the injection time: component 0-2 = u, v, w [m/s], 3 = rolling gust [rad/s]."""
    def fn(sim, k):
        if not hasattr(sim, "_gusts"):
            sim._gusts = []

            def extra(t):
                g = np.zeros((sim.n, 4))
                for kk, comp, amp, t0, ri, ho in sim._gusts:
                    g[kk, comp] += amp * gust_shape(t - t0, ri, ho)
                return g
            sim.gust_extra = extra
        sim._gusts.append((k, component, amplitude, sim.t, rise, hold))
    return fn


def descend_to(h: float):
    def fn(sim, k):
        sim.cmd.h[k] = h
    return fn


def rc_loss(sim, k):
    sim.cmd.failsafe[k] = True


def script_crash(sim, k):
    sim.cmd.alive[k] = False


def script_error(sim, k):
    sim.cmd.script_error[k] = True


def pump_stuck(sim, k):
    sim.spray.stuck_on[k] = True


def mode_change(sim, k):
    sim.cmd.mode_ok[k] = False


PUBLIC = ("case", "guard_tripped", "guard", "detect_time_s", "handback_delay_s", "bank_max_deg", "pitch_min_deg", "pitch_max_deg",
          "airspeed_min_mps", "airspeed_max_mps", "altitude_loss_m", "recover_time_s", "elevon_roll_share_end_pct",
          "piston_recentre_time_s", "mode_end", "R-06", "R-07")


def table(results: list[dict]) -> list[dict]:
    return [{k: r.get(k) for k in PUBLIC} for r in results]


# ---- reporting ---------------------------------------------------------------------
def plot_cases(path, results: list[dict], names: list[str], title: str, t_fail: float = T_FAIL, span: float = 16.0) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    palette = ["#1f6feb", "#d1242f", "#1a7f37", "#bc4c00", "#8250df", "#6e7781", "#0a3069", "#bf3989"]
    sel = [r for r in results if r["case"] in names]
    fig, axs = plt.subplots(6, 1, figsize=(10, 13), sharex=True)
    deg = np.degrees
    for j, r in enumerate(sel):
        log, k, col = r["_log"], r["_k"], palette[j % len(palette)]
        t = log["t"]
        series = (deg(log["phi"][k]), log["h"][k], log["v"][k], log["xr"][k], log["xp"][k],
                  0.5 * deg(log["de_left"][k] - log["de_right"][k]))
        for ax, y in zip(axs, series):
            ax.plot(t, y, color=col, lw=1.1, label=r["case"])
        if r["guard_tripped"]:
            for ax in axs:
                ax.axvline(float(log["t_trip"][k]), color=col, lw=0.6, ls=":")
    for ax, lab in zip(axs, ("bank [deg]", "altitude [m]", "airspeed [m/s]", "roll piston", "pitch piston", "differential elevon [deg]")):
        ax.set_ylabel(lab, fontsize=8)
        ax.grid(alpha=0.3)
        ax.axvline(t_fail, color="#afb8c1", lw=0.8)
    axs[0].legend(fontsize=7, ncol=2)
    axs[0].set_title(title + " (dotted = guard trip)", fontsize=10)
    axs[-1].set_xlabel("time [s]")
    axs[-1].set_xlim(t_fail - 3.0, t_fail + span)
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)


def summarise(results: list[dict]) -> dict:
    r6 = [r for r in results if r["R-06"] is not None]
    r7 = [r for r in results if r["R-07"] is not None]
    return {"R-06": all(r["R-06"] for r in r6), "R-07": all(r["R-07"] for r in r7) if r7 else None,
            "altitude_loss_max_m": max(r["altitude_loss_m"] for r in results),
            "recover_time_max_s": max(r["recover_time_s"] for r in results),
            "bank_max_deg": max(r["bank_max_deg"] for r in results),
            "handback_delay_max_s": max((r["handback_delay_s"] for r in r7), default=float("nan")),
            "worst_case": max(results, key=lambda r: r["altitude_loss_m"])["case"], "n_cases": len(results),
            "n_fail_R06": sum(not r["R-06"] for r in r6)}
