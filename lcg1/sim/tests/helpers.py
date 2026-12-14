"""Helpers shared by the test modules (not collected by pytest)."""
from __future__ import annotations

from types import SimpleNamespace

import numpy as np

from sim.control import ELEVON, LIQUID_FULL, LIQUID_ROLL, Controller
from sim.hydraulics import LoopDynamics
from sim.spray import SprayBatch

DT = 0.02  # controller period used by the harness [s] (control.rate_hz = 50)


def level_sensors(par: dict, n: int = 1, h: float = 80.0) -> SimpleNamespace:
    """Sensor record of steady level flight at the reference speed."""
    one = np.ones(n)
    v_e = np.column_stack([par["v_ref"] * one, 0.0 * one, 0.0 * one])     # flying north, no wind
    return SimpleNamespace(phi=0.0 * one, theta=par["theta_ff"] * one, psi=0.0 * one, p=0.0 * one, q=0.0 * one, r=0.0 * one,
                           v=par["v_ref"] * one, h=h * one, h_dot=0.0 * one, agl=h * one, gs=par["v_ref"] * one,
                           xr_fb=0.0 * one, xp_fb=0.0 * one, v_e=v_e, pos_ne=np.zeros((n, 2)), wind_ne=np.zeros((n, 2)))


def pilot_command(par: dict, n: int = 1, h: float = 80.0) -> SimpleNamespace:
    """Command record with the same fields as FlightSim.cmd (switch in ELEVON, everything healthy)."""
    z, false, true = np.zeros(n), np.zeros(n, dtype=bool), np.ones(n, dtype=bool)
    return SimpleNamespace(sw=np.zeros(n, dtype=int), phi=z.copy(), h=h + z, v=par["v_ref"] + z, spray=false.copy(),
                           failsafe=false.copy(), mode_ok=true.copy(), alive=true.copy(), script_error=false.copy(),
                           flying=true.copy(), in_zone=true.copy(), on_ground=false.copy(), dump=false.copy(),
                           pitch_override=false.copy(),
                           theta=z.copy(), throttle_override=false.copy(), throttle=z.copy(), steer=z.copy())


class Bench:
    """The controller on a test bench: sensor values are set by the test, the
    two piston-position feedbacks come from the hydraulic loop models driven
    by the controller's own piston commands (so a commanded stroke is followed
    the way the modelled hardware follows it).

    ``speed_scale`` slows the roll servo (1 = nominal); ``stuck`` freezes the
    piston feedback of a loop ("roll" / "pitch") regardless of the command.
    """

    def __init__(self, cfg: dict, par: dict, n: int = 1, speed_scale: float = 1.0):
        self.cfg, self.par, self.n = cfg, par, n
        self.ctl = Controller(cfg, n, params=par)
        spray = SprayBatch(cfg, n)
        self.ctl.pump_pwm = spray.pwm_nominal
        self.ctl.pump_curve = (spray.pwm_pts, spray.flow_pts)
        self.pwm_nominal = spray.pwm_nominal
        self.roll = LoopDynamics(cfg, "roll_loop", n, speed_scale=speed_scale)
        self.pitch = LoopDynamics(cfg, "pitch_loop", n)
        self.s = level_sensors(par, n)
        self.cmd = pilot_command(par, n)
        self.stuck: set[str] = set()
        self.t = 0.0
        self.out = None
        self.history: list[dict] = []

    def step(self) -> SimpleNamespace:
        self.s.xr_fb, self.s.xp_fb = self.roll.x.copy(), self.pitch.x.copy()
        self.out = self.ctl.update(self.s, self.cmd, DT)
        for name, loop, x_cmd in (("roll", self.roll, self.out.xr), ("pitch", self.pitch, self.out.xp)):
            if name not in self.stuck:
                for _ in range(2):  # the simulation advances the loops at 100 Hz
                    loop.step(x_cmd, DT / 2)
        self.t += DT
        self.history.append({"t": self.t, "mode": self.ctl.mode.copy(), "override": np.array(self.out.override).copy(),
                             "trip": np.array(self.out.trip).copy(), "pump": np.array(self.out.pump).copy(),
                             "xr": np.array(self.out.xr).copy(), "xr_fb": self.roll.x.copy(),
                             "de_left": np.array(self.out.de_left).copy(), "de_right": np.array(self.out.de_right).copy()})
        return self.out

    def run(self, duration: float) -> SimpleNamespace:
        for _ in range(int(round(duration / DT))):
            self.step()
        return self.out

    def run_until(self, cond, timeout: float) -> float | None:
        """Step until ``cond(bench)`` is true; returns the elapsed time or None on timeout."""
        t0 = self.t
        for _ in range(int(round(timeout / DT))):
            self.step()
            if cond(self):
                return self.t - t0
        return None

    def engage(self, level: int = LIQUID_FULL) -> None:
        """Switch sequence of the flight scenarios: LIQUID_ROLL, wait for the trim capture, LIQUID_FULL."""
        self.cmd.sw[:] = LIQUID_ROLL
        self.run(float(self.cfg["control"]["capture_filter_tau_s"]) + 0.5)
        if level >= LIQUID_FULL:
            self.cmd.sw[:] = LIQUID_FULL
            self.run(0.5)

    def cycle_switch(self) -> None:
        self.cmd.sw[:] = ELEVON
        self.run(0.1)
