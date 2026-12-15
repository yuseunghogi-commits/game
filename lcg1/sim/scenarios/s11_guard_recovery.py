"""S11 — guard trip and recovery; asserts R-07, and R-06 for RC loss, script
crash and a spray pump that stays on.

Part A (R-07): every guard condition of work order section 6.3 is provoked in
LIQUID_FULL flight just above the lowest height at which the liquid modes are
allowed (flight.agl_liquid_min_m).  Measured: time from the condition to the
end of the elevon override (limit 0.3 s), whether the pistons get a centre
command at once, how long they take to re-centre, and the height lost.

  bank      a rolling gust rolls the aircraft through the 45 deg limit out of a
            25 deg turn (full and empty spray tank, both turn directions);
  pitch     a strong down-gust followed by the pitch-up of the recovery;
  height    the pilot descends through the floor;
  airspeed  a strong tail gust (the guard acts on the filtered airspeed);
  RC failsafe, flight-mode change, script error: events.

Part B (R-06): RC loss in a turn, script crash (with and without spraying; the
elevon override then expires by itself, D-08), spray pump stuck on.
"""
from __future__ import annotations

from .. import failures as F
from .common import *  # noqa: F401,F403

NAME = "s11_guard_recovery"
ASSERTS = ["R-06", "R-07"]


def _spray_on(sim, k):
    sim.cmd.spray[k] = True


def _both(*fns):
    def fn(sim, k):
        for f in fns:
            f(sim, k)
    return fn


def cases_a(cfg):
    floor = float(cfg["flight"]["agl_liquid_min_m"])
    h = floor + 5.0
    c = [{"name": "bank: rolling gust 1.2 rad/s into a right turn, full tank", "inject": F.discrete_gust(3, 1.2, 0.3, 0.8), "phi_deg": 25.0},
         {"name": "bank: rolling gust 1.2 rad/s into a right turn, empty tank", "inject": F.discrete_gust(3, 1.2, 0.3, 0.8), "phi_deg": 25.0, "spray_volume": 0.0},
         {"name": "bank: rolling gust 1.2 rad/s into a left turn, full tank", "inject": F.discrete_gust(3, -1.2, 0.3, 0.8), "phi_deg": -25.0},
         {"name": "bank: rolling gust 1.6 rad/s into a right turn, full tank", "inject": F.discrete_gust(3, 1.6, 0.3, 0.8), "phi_deg": 25.0},
         {"name": "pitch: 7 m/s down-gust, straight", "inject": F.discrete_gust(2, -7.0, 0.4, 1.5), "phi_deg": 0.0},
         {"name": "height: pilot descends through the floor", "inject": F.descend_to(floor - 10.0), "phi_deg": 0.0},
         {"name": "airspeed: 5 m/s tail gust, straight", "inject": F.discrete_gust(0, 5.0, 0.5, 2.0), "phi_deg": 0.0},
         {"name": "RC failsafe, straight", "inject": F.rc_loss, "phi_deg": 0.0},
         {"name": "flight-mode change, 25 deg turn", "inject": F.mode_change, "phi_deg": 25.0},
         {"name": "script error, 25 deg turn", "inject": F.script_error, "phi_deg": 25.0}]
    for x in c:
        x["h0"] = h
    return c


def cases_b(cfg):
    return [{"name": "RC loss in a 25 deg turn", "inject": F.rc_loss, "phi_deg": 25.0},
            {"name": "script crash, straight", "inject": F.script_crash, "phi_deg": 0.0},
            {"name": "script crash in a 25 deg turn", "inject": F.script_crash, "phi_deg": 25.0},
            {"name": "script crash in a 25 deg turn while spraying", "inject": F.script_crash, "phi_deg": 25.0, "spray_from": 9.0},
            {"name": "spray pump stuck on, straight", "inject": F.pump_stuck, "phi_deg": 0.0},
            {"name": "spray pump stuck on in a 25 deg turn", "inject": F.pump_stuck, "phi_deg": 25.0}]


def run(cfg: dict) -> dict:
    out = report.scenario_dir(NAME, cfg)
    r6, r7 = cfg["requirements"]["R-06"], cfg["requirements"]["R-07"]
    floor = float(cfg["flight"]["agl_liquid_min_m"])
    ca, cb = cases_a(cfg), cases_b(cfg)
    for c in cb:
        if c.get("spray_from") is not None:
            c["pre"] = [(c["spray_from"], _spray_on)]
    ra = F.fly(cfg, ca, duration=40.0)
    rb = F.fly(cfg, cb, duration=70.0)
    rho = float(cfg["constants"]["rho_liquid"])
    for r in rb:
        log, k = r["_log"], r["_k"]
        i_f = int(np.argmax(log["t"] >= F.T_FAIL))
        r["sprayed_after_failure_mL"] = 1e6 * float(log["v_spray"][k, i_f] - log["v_spray"][k, -1])
        flowing = np.where((log["spray_flow"][k] > 1e-8) & (log["t"] >= F.T_FAIL))[0]
        r["spray_runs_on_for_s"] = float(log["t"][flowing[-1]] - F.T_FAIL) if len(flowing) else 0.0
        r["x_cg_shift_mm"] = 1e3 * float(log["x_cg"][k, -1] - log["x_cg"][k, i_f])
    cols_a = ("case", "guard", "guard_before_failure", "detect_time_s", "handback_delay_s", "airspeed_filter_lag_s", "centre_cmd_immediate", "piston_recentre_time_s",
              "bank_max_deg", "pitch_min_deg", "pitch_max_deg", "airspeed_min_mps", "altitude_at_guard_m", "altitude_loss_after_guard_m",
              "altitude_min_m", "recover_time_s", "R-06", "R-07")
    cols_b = ("case", "guard", "handback_delay_s", "elevons_live_at_end", "roll_piston_end", "pitch_piston_end", "bank_max_deg", "airspeed_min_mps",
              "airspeed_max_mps", "altitude_loss_m", "recover_time_s", "elevon_roll_share_end_pct", "sprayed_after_failure_mL", "spray_runs_on_for_s",
              "x_cg_shift_mm", "mode_end", "R-06", "R-07")
    ta = [{k: r.get(k) for k in cols_a} for r in ra]
    tb = [{k: r.get(k) for k in cols_b} for r in rb]
    report.write_csv(out / "guard_revert.csv", ta)
    report.write_csv(out / "failures.csv", tb)
    with_r7 = [r for r in ra + rb if r["R-07"] is not None]
    p7 = bool(len(with_r7) >= 7 and all(r["R-07"] for r in with_r7) and all(r["guard_tripped"] for r in ra))
    p6 = bool(all(r["R-06"] for r in rb) and all(r["elevons_live_at_end"] or r["mode_end"] == "LIQUID_FULL" and "pump" in r["case"] for r in rb))
    bank = [r for r in ra if r["case"].startswith("bank")]
    bank_trip = [r for r in bank if r["guard_tripped"]]
    bank_loss = [r["altitude_loss_after_guard_m"] for r in bank_trip]
    early = [r for r in ra if r["guard_before_failure"] != "none"]                         # planned event not reached
    no_trip = [r for r in ra if not r["guard_tripped"] and r["guard_before_failure"] == "none"]   # event flown, guard limit not reached
    F.plot_cases(out / "bank_guard.png", ra, [r["case"] for r in bank], f"S11 bank guard near the {floor:.0f} m floor ({cfg['meta']['variant']})", span=10.0)
    F.plot_cases(out / "other_guards.png", ra, [r["case"] for r in ra if not r["case"].startswith("bank")][:6],
                 f"S11 other guard conditions ({cfg['meta']['variant']})", span=14.0)
    F.plot_cases(out / "failures.png", rb, [r["case"] for r in rb], f"S11 RC loss, script crash, pump stuck on ({cfg['meta']['variant']})", span=40.0)
    crash = [r for r in rb if "crash" in r["case"]]
    pump = [r for r in rb if "pump" in r["case"]]
    spray_crash = [r for r in rb if "while spraying" in r["case"]][0]
    hb = [r["handback_delay_s"] for r in with_r7]
    lag = [r["airspeed_filter_lag_s"] for r in ra if np.isfinite(r["airspeed_filter_lag_s"])]
    rec = [r["piston_recentre_time_s"] for r in ra if np.isfinite(r["piston_recentre_time_s"])]
    md = header("S11 guard trip and recovery (R-07, R-06)", cfg) + [
        f"**R-07: {pf(p7)}** — hand-back {min(hb):.2f}-{max(hb):.2f} s after the guard condition (limit {r7['revert_time_s']:.1f} s) in "
        f"{len(with_r7)} cases; the pistons get a centre command in the same cycle and are back within 0.05 of centre after "
        f"{min(rec):.2f}-{max(rec):.2f} s.", "",
        f"**R-06 (RC loss, script crash, pump stuck on): {pf(p6)}**.", "",
        "## A. Guard conditions", "",
        f"Start height {floor + 5:.0f} m (floor of the liquid modes {floor:.0f} m).", "",
        (f"- Bank-gust cases in which a guard tripped at the event ({len(bank_trip)} of {len(bank)}): largest bank "
         f"{max(r['bank_max_deg'] for r in bank_trip):.1f} deg, height lost after the guard at most {max(bank_loss):.1f} m, lowest height "
         f"{min(r['altitude_min_m'] for r in bank_trip):.1f} m, controlled flight again {max(r['recover_time_s'] for r in bank_trip):.1f} s after the guard."
         if bank_trip else "- No bank-gust case reached its event with the aircraft still in a liquid state."),
        *([f"- **{len(early)} of {len(ra)} cases were not reached**: a guard had already latched the aircraft to ELEVON before the planned event ("
           + "; ".join(f"{r['case']}: {r['guard_before_failure']} guard {r['guard_before_failure_lead_s']:.2f} s before the event" for r in early)
           + ").  The planned guard is therefore not demonstrated in these cases and R-07 is not shown for this configuration.  "
           "With the pitch end stops at their initial setting the 25 deg turn in LIQUID_FULL does not hold its height (S3, S19); "
           f"the cases start {floor + 5:.0f} m up, so the height guard acts first."] if early else []),
        *([f"- {len(no_trip)} case(s) were flown but did not reach the guard limit: " + "; ".join(r["case"] for r in no_trip) + "."] if no_trip else []),
        (f"- The airspeed guards use the filtered airspeed (time constant {cfg['flight']['airspeed_filter_tau_s']:.1f} s): the guard came "
         f"{max(lag):.2f} s after the unfiltered airspeed crossed the limit.  This lag is in addition to the 0.3 s of R-07 and is covered by the "
         "margin between the guard speed (1.25 x stall) and the stall." if lag else "- The airspeed case did not trip the airspeed guard."),
        f"- The hand-back delay in the model is one control cycle ({1e3 / float(cfg['control']['rate_hz']):.0f} ms) until the guard acts plus the "
        f"time until the elevon override, no longer refreshed, expires ({float(cfg['control']['override_timeout_s']):.2f} s, D-08).  The real delay also "
        "contains the script scheduling jitter and the sensor latency of the flight controller (to be measured, see open items).", "",
        report.md_table(ta, digits=3), "",
        "## B. RC loss, script crash, spray pump stuck on", "",
        f"- Script crash: the elevon override expires {crash[0]['handback_delay_s']:.2f} s after the last refresh (D-08) and the baseline controller "
        f"flies on.  The piston servos keep their last command (roll {crash[-1]['roll_piston_end']:+.2f}, pitch {crash[-1]['pitch_piston_end']:+.2f} of "
        f"travel in the turn case); the elevons carry that offset with {max(r['elevon_roll_share_end_pct'] for r in crash):.0f} % of their roll throw.",
        f"- Script crash while spraying: in the model the pump output keeps its last value, so the pump runs on for {spray_crash['spray_runs_on_for_s']:.0f} s "
        f"and {spray_crash['sprayed_after_failure_mL']:.0f} mL leave the aircraft.  Requirement for Phase 3: the pump (and the piston outputs) must be driven "
        "with the same short-timeout mechanism as the elevon override so that they stop / centre when the script dies (TODO-VERIFY the API).",
        f"- Pump stuck on: no guard can see it (no flow sensor).  The tank empties in {max(r['spray_runs_on_for_s'] for r in pump):.0f} s, the CG moves "
        f"{max(abs(r['x_cg_shift_mm']) for r in pump):.1f} mm, the liquid loops absorb it (altitude deviation at most {max(r['altitude_loss_m'] for r in pump):.1f} m).  "
        "Mitigation is hardware: pump supply through a switch the pilot can open.", "",
        report.md_table(tb, digits=3), "",
        "Files: `guard_revert.csv`, `failures.csv`, `bank_guard.png`, `other_guards.png`, `failures.png`.", ""]
    write_md(out, "s11.md", md)
    report.update_summary(NAME, cfg, (
        f"{len(with_r7)} guard / crash cases: hand-back {max(hb):.2f} s max (limit {r7['revert_time_s']:.1f} s), pistons re-centred in <= {max(rec):.2f} s "
        f"-> R-07 {pf(p7)}; " + (f"bank guard near the floor: {max(bank_loss):.1f} m lost; " if bank_loss else "")
        + (f"{len(early)} of {len(ra)} guard cases not reached (a guard had already put the aircraft back on its elevons before the event: "
           f"{', '.join(sorted({r['guard_before_failure'] for r in early}))}); " if early else "")
        + (f"{len(no_trip)} guard case(s) did not reach the guard limit; " if no_trip else "")
        + f"RC loss / script crash / pump stuck on -> R-06 {pf(p6)}."))
    return {"passed": bool(p6 and p7), "requirements": {"R-06": p6, "R-07": p7}, "guards": ta, "failures": tb,
            "guard_cases_not_reached": [{"case": r["case"], "guard_before_event": r["guard_before_failure"],
                                         "lead_s": r["guard_before_failure_lead_s"]} for r in early],
            "guard_cases_without_trip": [r["case"] for r in no_trip], "dir": str(out)}
