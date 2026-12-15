"""Lua-in-the-loop: the real ``fc/lcg1.lua`` flies the 6-DOF simulation of ``sim/flight.py``.

    PYTHONPATH=. python fc/tests/lua_in_loop.py            # writes results/lua_in_loop__np_measured/

The simulation's own controller (``sim/control.py``) is kept, but only as the stand-in for ArduPlane in FBWA with a
pilot: its switch input is held at ELEVON, so it never takes part in the liquid states.  Its elevon and throttle
demands go to the mock firmware (elevon mixer, servo outputs, override time limits of ``mock_ardupilot.lua``); the
Lua script reads the world through the mock bindings and writes PWM; the PWM is converted back to surface angles,
piston positions, throttle and pump command for the simulation.

What this adds to the pure-Python scenarios:
  * the Lua code itself is in the loop (same gains: the script parameters are generated from the same YAML);
  * PWM resolution and the firmware's elevon mixer throws;
  * the hand-back.  ``sim/control.py`` freezes its integrators in the liquid states and re-initialises them when
    it takes the elevons back, which ArduPlane does not do (fc/API_NOTES.md section 14a).  Here the stand-in runs
    freely, as the firmware would, and its integrators are held at zero only when the script has set the
    firmware's IMAX parameter to 0.

The stand-in is not ArduPlane: its gains are the simulation's (control.elevon), not the firmware defaults.  The
sizes below show the mechanism; the real numbers need SITL (work order 5.8).
"""
from __future__ import annotations

import copy
import math
import pathlib
import sys
from types import SimpleNamespace

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
for p in (str(HERE), str(ROOT)):
    if p not in sys.path:
        sys.path.insert(0, p)

from harness import ELEVON, FC, LIQUID_FULL, LIQUID_ROLL, RTL  # noqa: E402

from sim import metrics  # noqa: E402
from sim.config import load_config  # noqa: E402
from sim.scenarios.common import H0, T_CMD, T_FULL, T_ROLL, engage, start  # noqa: E402
from tools import gen_fc_params as gen  # noqa: E402

OPERATING_VARIANT = "np_measured"      # pitch end stops opened after the neutral-point measurement (Gate-2 item 10)


def script_values(cfg: dict) -> dict:
    """Script parameter values generated from this configuration (so a variant flies its own gains)."""
    return {t["prefix"] + par.name: float(par.value) for t in gen.script_tables(cfg) for par in t["params"]}


class LuaController:
    """Stands where ``FlightSim.ctl`` stood (one aircraft)."""

    def __init__(self, sim, hold: bool = True, board: str = "h743wing", settle_s: float = 16.0, extra: dict | None = None):
        assert sim.n == 1, "one aircraft per Lua runtime"
        self.sim, self.base = sim, sim.ctl
        values = script_values(sim.cfg)
        values.update({"LCG_FW_IHOLD": 1.0 if hold else 0.0, "LCG_V_REF": float(sim.cmd.v[0]), "SPR_RADIUS": 1.0e6, "SPR_MARGIN": 0.0})
        values.update(extra or {})
        self.fc = FC(board=board, stored=values, auto_feedback=False)
        self.fc.set(SPR_LAT=self.fc.W.lat * 1e-7, SPR_LNG=self.fc.W.lng * 1e-7)
        self.t = 0.0
        self.t_trip = np.full(1, np.nan)
        self.theta_hold = None
        self._mode_prev = ELEVON
        # let the script's filters settle on the trimmed state before the clock of the scenario starts
        s = sim.sensors(np.zeros((1, 4)))
        self._world(s, sim.cmd)
        de, da = 0.5 * float(sim.de_left[0] + sim.de_right[0]), 0.5 * float(sim.de_left[0] - sim.de_right[0])
        self.fc.demand(de=de, da=da, throttle=float(sim.throttle[0]))
        self.fc.S.spray_remaining = float(self.base.spray_remaining[0]) * 1.0e6
        self.fc.run(settle_s)
        self.fc.S.spray_remaining = float(self.base.spray_remaining[0]) * 1.0e6
        self.fc.clear_messages()

    # ---- what the simulation and the scenarios read from the controller ----------------------------------------
    @property
    def mode(self):
        return np.array([int(self.fc.S.mode)])

    @property
    def reason(self):
        return np.array([int(self.fc.S.reason)])

    @property
    def refused(self):
        return np.array([bool(self.fc.S.refused)])

    @property
    def v_f(self):
        return np.array([float(self.fc.S.v_f)])

    @property
    def spray_remaining(self):
        return np.array([float(self.fc.S.spray_remaining) * 1.0e-6])

    def __getattr__(self, name):               # parameters and anything else: the stand-in's
        return getattr(self.base, name)

    # ---- one control cycle ------------------------------------------------------------------------------------
    def _world(self, s, cmd) -> None:
        fc, w = self.fc, self.fc.W
        w.armed, w.likely_flying = True, bool(cmd.flying[0])
        w.time_flying_ms = max(int(w.time_flying_ms), 30000) if w.likely_flying else 0
        w.rc_valid = not bool(cmd.failsafe[0])
        w.mode = 5 if bool(cmd.mode_ok[0]) else RTL
        w.rel_d_valid = not bool(cmd.script_error[0])
        w.roll, w.pitch, w.yaw = float(s.phi[0]), float(s.theta[0]), float(s.psi[0])
        w.gyro[1], w.gyro[2], w.gyro[3] = float(s.p[0]), float(s.q[0]), float(s.r[0])
        w.eas = float(s.v[0])
        w.rel_d = -float(s.h[0])
        for i in range(3):
            w.vel[i + 1] = float(s.v_e[0, i])
        w.gs[1], w.gs[2] = float(s.v_e[0, 0]), float(s.v_e[0, 1])
        w.wind[1], w.wind[2] = float(s.wind_ne[0, 0]), float(s.wind_ne[0, 1])
        if bool(cmd.in_zone[0]):
            fc.position(float(s.pos_ne[0, 0]), float(s.pos_ne[0, 1]))
        else:
            fc.position(5.0e6, 0.0)
        fc.switch(int(cmd.sw[0]))
        fc.spray_switch(2 if bool(cmd.dump[0]) else (1 if bool(cmd.spray[0]) else 0))
        fc.roll_stick(math.degrees(float(cmd.phi[0])))
        fc.feedback(float(s.xr_fb[0]), float(s.xp_fb[0]))

    def update(self, s, cmd, dt: float) -> SimpleNamespace:
        fc, base = self.fc, self.base
        self.t += dt
        mode = int(fc.S.mode)
        # --- firmware stand-in: FBWA and the pilot, never in a liquid state -------------------------------------
        c0 = copy.copy(cmd)
        c0.sw = np.zeros(1, dtype=int)
        c0.alive = np.ones(1, dtype=bool)
        c0.spray, c0.dump = np.zeros(1, dtype=bool), np.zeros(1, dtype=bool)
        if mode == LIQUID_FULL:                 # the pilot leaves pitch stick and throttle where they were on entry
            if self.theta_hold is None:
                self.theta_hold = float(fc.S.theta_cap)
            c0.pitch_override, c0.theta = np.ones(1, dtype=bool), np.full(1, self.theta_hold)
            i_thr = base.i_thr.copy()
        else:
            self.theta_hold = None
        b = base.update(s, c0, dt)
        if mode == LIQUID_FULL:
            base.i_thr = i_thr
        # AC_PID clamps the integrator to +-IMAX every loop: IMAX = 0 holds it at zero
        if fc.param("RLL_RATE_IMAX") <= 0.0:
            base.i_roll[:] = 0.0
        if fc.param("PTCH_RATE_IMAX") <= 0.0:
            base.i_pitch[:] = 0.0
        fc.demand(de=float(b.de_base[0]), da=float(b.da_base[0]), throttle=float(b.throttle[0]))
        # --- the script ------------------------------------------------------------------------------------------
        self._world(s, cmd)
        fc.W.script_dead = bool(fc.W.script_dead) or not bool(cmd.alive[0])
        fc.step(1, int(round(1000.0 * dt)))
        new = int(fc.S.mode)
        trip = (self._mode_prev > ELEVON) and new == ELEVON and bool(fc.S.latch)
        if trip and np.isnan(self.t_trip[0]):
            self.t_trip[0] = self.t
        self._mode_prev = new
        left, right = fc.elevons()
        xr, xp = fc.pistons()
        one = np.ones(1)
        return SimpleNamespace(de_left=left * one, de_right=right * one, throttle=fc.throttle() * one, xr=xr * one, xp=xp * one,
                               pump=fc.pump() * one, mode=np.array([new]), trip=np.array([trip]), da_base=b.da_base, de_base=b.de_base,
                               override=np.array([bool(fc.S.override)]))


# ---------------------------------------------------------------------------------------------------------------
def fly(cfg: dict, controller: str, events: list, duration: float, v: float | None = None, extra: dict | None = None, **kw):
    """One flight.  controller: 'python' (sim/control.py alone), 'lua' (script, integrator hold on),
    'lua_free' (script, hold off: the stand-in's integrators run while the elevons are overridden)."""
    sim = start(cfg, 1, v=v, **kw)
    if controller != "python":
        sim.ctl = LuaController(sim, hold=(controller == "lua"), extra=extra)
    log = sim.run(duration, events=events)
    return sim, log


def bank_capture(cfg: dict, controller: str, level: int = LIQUID_FULL, bank_deg: float = 25.0, v: float | None = None) -> dict:
    target = math.radians(bank_deg)
    ev = engage(level) + [(T_CMD, lambda s: s.set_cmd(phi=target))]
    sim, log = fly(cfg, controller, ev, T_CMD + 14.0, v=v)
    st = metrics.bank_step(log["t"], log["phi"], T_CMD, np.array([target]), float(cfg["requirements"]["R-01"]["settle_band_deg"]))
    after = log["t"] >= T_CMD
    return {"controller": controller, "state": {1: "LIQUID_ROLL", 2: "LIQUID_FULL"}[level],
            "airspeed_mps": float(sim.cmd.v[0]), "overshoot_pct": 100.0 * float(st["overshoot"][0]), "settle_s": float(st["settle_s"][0]),
            "rise90_s": float(st["rise_s"][0]), "airspeed_dev_mps": float(np.abs(log["v"][0, after] - sim.cmd.v[0]).max()),
            "altitude_dev_m": float(np.abs(log["h"][0, after] - H0).max()),
            "stayed_in_state": bool(log["mode"][0, -1] == level), "guard": int(log["reason"][0, -1])}


def turn(cfg: dict, controller: str, bank_deg: float = 25.0, turbulence_on: bool = False, seed: int = 1) -> dict:
    target = math.radians(bank_deg)
    ev = engage(LIQUID_FULL) + [(T_CMD, lambda s: s.set_cmd(phi=target))]
    sim, log = fly(cfg, controller, ev, T_CMD + 48.0, turbulence_on=turbulence_on, seed=seed)
    log["t_trip"] = sim.ctl.t_trip.copy()
    log["reason_final"] = sim.ctl.reason.copy()
    m = metrics.turn_metrics(log, T_CMD, np.array([target]), sim.cmd.v, H0)
    return {"controller": controller, "turbulence": turbulence_on, "completed_360": bool(m["completed"][0]),
            "bank_err_settled_deg": float(m["bank_err_settled"][0]), "airspeed_err_max_mps": float(m["v_err_max"][0]),
            "altitude_err_max_m": float(m["h_err_max"][0]), "liquid_throughout": bool(m["liquid_all"][0]), "guard": int(log["reason"][0, -1])}


def hand_back(cfg: dict, controller: str, how: str = "switch", t_liquid: float = 60.0, bank_deg: float = 25.0, window: float = 12.0):
    """LIQUID_FULL turn for ``t_liquid`` seconds, then the elevons go back to FBWA: by the pilot's switch or by a
    guard (RC failsafe).  The bank command stays, so FBWA continues the turn."""
    target = math.radians(bank_deg)
    t_back = T_CMD + t_liquid
    ev = engage(LIQUID_FULL) + [(T_CMD, lambda s: s.set_cmd(phi=target))]
    if how == "switch":
        ev.append((t_back, lambda s: s.set_cmd(sw=0)))
    else:
        ev.append((t_back, lambda s: s.set_cmd(failsafe=True)))
        ev.append((t_back + 0.5, lambda s: s.set_cmd(failsafe=False, sw=0)))
    sim, log = fly(cfg, controller, ev, t_back + window)
    t = log["t"]
    i0 = int(np.searchsorted(t, t_back)) - 1
    w = slice(i0, None)
    de = 0.5 * np.degrees(log["de_left"][0] + log["de_right"][0])
    da = 0.5 * np.degrees(log["de_left"][0] - log["de_right"][0])
    early = slice(i0, int(np.searchsorted(t, t_back + 0.5)))
    was_full = bool(log["mode"][0, i0] == LIQUID_FULL)
    row = {"controller": controller, "hand_back": how, "liquid_s": t_liquid, "in_liquid_full_until_then": was_full,
           "elevator_step_deg": float(np.abs(de[early] - de[i0]).max()), "aileron_step_deg": float(np.abs(da[early] - da[i0]).max()),
           "pitch_excursion_deg": float(np.degrees(np.abs(log["theta"][0, w] - log["theta"][0, i0]).max())),
           "bank_excursion_deg": float(np.degrees(np.abs(log["phi"][0, w] - log["phi"][0, i0]).max())),
           "altitude_loss_m": float(max(log["h"][0, i0] - log["h"][0, w].min(), 0.0)),
           "altitude_gain_m": float(max(log["h"][0, w].max() - log["h"][0, i0], 0.0)),
           "load_factor_min": float(log["nz"][0, w].min()), "load_factor_max": float(log["nz"][0, w].max()),
           "airspeed_min_mps": float(log["v"][0, w].min()), "airspeed_max_mps": float(log["v"][0, w].max())}
    return row, log, t_back


CONTROLLERS = ("python", "lua", "lua_free")
LABEL = {"python": "simulation controller alone (clean hand-back assumed)", "lua": "Lua script, firmware integrators held",
         "lua_free": "Lua script, firmware integrators left running"}


def main() -> int:
    from sim import report
    from sim.scenarios.common import C, header, timeplot, write_md
    cfg = load_config(variant=OPERATING_VARIANT)
    out = report.scenario_dir("lua_in_loop", cfg)
    cap = [bank_capture(cfg, c, level, v=v) for level in (LIQUID_ROLL, LIQUID_FULL) for v in (16.5, 17.5, 18.5) for c in ("python", "lua")]
    report.write_csv(out / "bank_capture.csv", cap)
    trn = [turn(cfg, c, turbulence_on=tb) for tb in (False, True) for c in ("python", "lua")]
    report.write_csv(out / "turn.csv", trn)
    hb, logs = [], {}
    for how, t_liq in (("switch", 60.0), ("guard", 60.0), ("switch", 180.0)):
        for c in CONTROLLERS:
            row, log, t_back = hand_back(cfg, c, how, t_liq)
            hb.append(row)
            logs[(how, t_liq, c)] = (log, t_back)
    report.write_csv(out / "hand_back.csv", hb)
    col = {"python": C["grey"], "lua": C["liquid"], "lua_free": C["elevon"]}
    deg = np.degrees
    key = ("switch", 180.0)
    t_back = logs[key + ("lua",)][1]
    t = logs[key + ("lua",)][0]["t"]

    def lines(f):
        return [(f(logs[key + (c,)][0]), LABEL[c], col[c], "-") for c in CONTROLLERS]

    timeplot(out / "hand_back.png", t, [
        {"ylabel": "elevator [deg]", "lines": lines(lambda g: 0.5 * deg(g["de_left"][0] + g["de_right"][0]))},
        {"ylabel": "pitch [deg]", "lines": [(a, "", c_, s_) for a, _, c_, s_ in lines(lambda g: deg(g["theta"][0]))]},
        {"ylabel": "altitude [m]", "lines": [(a, "", c_, s_) for a, _, c_, s_ in lines(lambda g: g["h"][0])]},
        {"ylabel": "load factor", "lines": [(a, "", c_, s_) for a, _, c_, s_ in lines(lambda g: g["nz"][0])]},
        {"ylabel": "airspeed [m/s]", "lines": [(a, "", c_, s_) for a, _, c_, s_ in lines(lambda g: g["v"][0])]},
    ], f"Hand-back to FBWA after {key[1]:.0f} s of LIQUID_FULL turn ({cfg['meta']['variant']}); the stand-in is not ArduPlane",
        vlines=(t_back,), xlim=(t_back - 5.0, t_back + 12.0))
    r01 = cfg["requirements"]["R-01"]
    ok_cap = all(r["overshoot_pct"] <= 100 * r01["overshoot_max"] and r["settle_s"] <= r01["settle_time_s"] and r["stayed_in_state"]
                 for r in cap if r["controller"] == "lua")
    ok_turn = all(r["completed_360"] and r["liquid_throughout"] for r in trn if r["controller"] == "lua")
    held = [r for r in hb if r["controller"] == "lua"]
    free = [r for r in hb if r["controller"] == "lua_free"]
    md = header("Lua-in-the-loop: fc/lcg1.lua in the 6-DOF simulation", cfg) + [
        "The Lua script flies the simulation through the mock firmware (see the module text of `fc/tests/lua_in_loop.py`). "
        "The FBWA stand-in is the simulation's elevon controller, not ArduPlane: hand-back sizes show the mechanism only.", "",
        f"## Bank capture (R-01 limits: overshoot <= {100 * r01['overshoot_max']:.0f} %, settle <= {r01['settle_time_s']:.0f} s) — "
        f"Lua within limits: {ok_cap}", "", report.md_table(cap, digits=3), "",
        f"## 360 deg turn in LIQUID_FULL — Lua completes it in a liquid state: {ok_turn}", "", report.md_table(trn, digits=3), "",
        "## Hand-back of the elevons to FBWA", "",
        "The turn continues after the hand-back, so some pitch and bank movement is the turn itself; compare the three controllers.", "",
        report.md_table(hb, digits=3), "",
        f"Largest elevator step in the first 0.5 s: integrators held {max(r['elevator_step_deg'] for r in held):.2f} deg, "
        f"left running {max(r['elevator_step_deg'] for r in free):.2f} deg.  Largest altitude loss: held "
        f"{max(r['altitude_loss_m'] for r in held):.1f} m, left running {max(r['altitude_loss_m'] for r in free):.1f} m.", "",
        "Files: `bank_capture.csv`, `turn.csv`, `hand_back.csv`, `hand_back.png`.", ""]
    write_md(out, "lua_in_loop.md", md)
    print("\n".join(md))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
