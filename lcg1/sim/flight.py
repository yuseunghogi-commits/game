"""Flight simulation runner: N simultaneous 6-DOF runs with the liquid loops,
the spray system, the propulsion model, turbulence and the controller.

    sim = FlightSim(cfg, n=20, seed=1, turbulence=True)
    sim.trim(v=17.5, h=80.0)
    log = sim.run(60.0, events=[(5.0, lambda s: s.set_cmd(sw=2)), (10.0, lambda s: s.set_cmd(phi=np.radians(25)))])

Time stepping: rigid body RK4 at ``dt`` (default 0.01 s); servos, hydraulics,
propeller and spray are advanced once per step; the controller runs at
``control.rate_hz``.  Mass properties are recomputed every step and their rates
obtained by finite differences (see sim/dynamics.py for how they enter).

Per-run perturbations for Monte Carlo are passed as ``perturb`` (see
sim/montecarlo.py).
"""
from __future__ import annotations

from types import SimpleNamespace

import numpy as np

from . import control as ctl
from . import launch as launchlib
from . import turbulence
from .aero import AeroBatch, aero_model
from .dynamics import Dynamics, Frozen, TERMS_ALL, cg_inertia_inverse, cross, euler_from_quat, quat_from_euler, rotmat
from .hydraulics import LoopDynamics
from .mass_model import FastMass, MassModel
from .propulsion import PropBatch
from .spray import SprayBatch

LOG_FIELDS = ("phi", "theta", "psi", "v", "v_f", "h", "north", "east", "p", "q", "r", "alpha", "beta", "xr", "xp", "xr_cmd",
              "xp_cmd", "de_left", "de_right", "throttle", "thrust", "mode", "reason", "mass", "x_cg", "y_cg", "v_spray",
              "spray_flow", "vr_plus", "vr_minus", "vp_plus", "vp_minus", "i_roll_servo", "i_pitch_servo", "nz", "excess",
              "phi_cmd", "h_cmd", "v_cmd", "gs", "h_dot", "override")


class FlightSim:
    def __init__(self, cfg: dict, n: int = 1, seed: int = 0, perturb: dict | None = None, turbulence_on: bool = False,
                 sigma_scale=1.0, wind=(0.0, 0.0, 0.0), ground: bool = False, surface: str = "grass_dry", dt: float = 0.01,
                 terms=TERMS_ALL, model=None, gains: dict | None = None, gust_index=None):
        self.cfg, self.n, self.dt, self.seed = cfg, n, dt, seed
        pt = perturb or {}
        k = cfg["constants"]
        self.g, self.rho_l = float(k["g"]), float(k["rho_liquid"])
        self.mm = MassModel(cfg)
        self.fast = FastMass(self.mm, n, extra_mass=pt.get("extra_mass"), extra_pos=pt.get("extra_pos"), bag_error=pt.get("bag_error"),
                             cg_shift=pt.get("cg_shift"))
        self.aero = AeroBatch(cfg, n, scales=pt.get("aero_scales"), cm0_shift=pt.get("cm0_shift"), xnp_shift=pt.get("xnp_shift"),
                              cd0_scale=pt.get("cd0_scale"), clmax_scale=pt.get("clmax_scale"), model=model or aero_model(cfg))
        self.prop = PropBatch(cfg, n, thrust_scale=pt.get("thrust_scale"))
        self.roll = LoopDynamics(cfg, "roll_loop", n, speed_scale=pt.get("servo_speed_scale", 1.0), friction_scale=pt.get("friction_scale", 1.0))
        self.pitch = LoopDynamics(cfg, "pitch_loop", n, speed_scale=pt.get("servo_speed_scale", 1.0), friction_scale=pt.get("friction_scale", 1.0))
        self.spray = SprayBatch(cfg, n)
        if pt.get("pump_scale") is not None:
            self.spray.flow_scale = np.broadcast_to(np.asarray(pt["pump_scale"], dtype=float), (n,)).copy()
        self.ctl = ctl.Controller(cfg, n, gains=gains)
        if pt.get("trim_prediction") is not None:   # per-airframe calibration of the entry check (Gate-1 decision 6)
            self.ctl.pred_de0 = np.asarray(pt["trim_prediction"]["de0"], dtype=float).copy()
            self.ctl.pred_k = np.asarray(pt["trim_prediction"]["k"], dtype=float).copy()
        self.gust_index = gust_index  # runs with the same index fly through the same gust series
        self.ctl.pump_pwm = self.spray.pwm_nominal
        self.ctl.pump_curve = (self.spray.pwm_pts, self.spray.flow_pts)
        self.ground = None
        self.tow = None                    # launch line (sim/launch.py:Bungee), set by the launch scenario
        if ground:
            self.belly = launchlib.belly_geometry(cfg)
            self.ground = launchlib.ground_model(cfg, self.mm.properties(0, 0, 1.0).mass, surface)
        self.dyn = Dynamics(self.aero, self.prop.pos, self.prop.sign, self.g, self.ground, terms)
        es = cfg["elevon_servo"]
        self.el_rate, self.el_tau = np.radians(float(es["rate_deg_s"])), float(es["tau_s"])
        self.ctl_div = max(1, int(round(1.0 / (float(cfg["control"]["rate_hz"]) * dt))))
        self.dt_ctl = self.ctl_div * dt
        self.turbulence_on = turbulence_on
        self.sigma_scale = np.broadcast_to(np.asarray(sigma_scale, dtype=float), (n,)).copy()
        self.wind = np.broadcast_to(np.asarray(wind, dtype=float), (n, 3)).copy()
        z, one = np.zeros(n), np.ones(n)
        # rigid-body state
        self.pos = np.zeros((n, 3))
        self.vb = np.zeros((n, 3))
        self.quat = quat_from_euler(z, z, z)
        self.om = np.zeros((n, 3))
        # actuators
        self.de_left, self.de_right = z.copy(), z.copy()
        self.throttle = z.copy()
        # commands
        false, true = np.zeros(n, dtype=bool), np.ones(n, dtype=bool)
        self.cmd = SimpleNamespace(sw=np.zeros(n, dtype=int), phi=z.copy(), h=z.copy(), v=float(cfg["flight"]["v_ref"]) * one,
                                   spray=false.copy(), failsafe=false.copy(), mode_ok=true.copy(), alive=true.copy(),
                                   script_error=false.copy(), flying=true.copy(), in_zone=true.copy(), on_ground=false.copy(),
                                   dump=false.copy(),
                                   pitch_override=false.copy(), theta=z.copy(), throttle_override=false.copy(), throttle=z.copy())
        self.out = None
        self.t = 0.0
        self._prev = None
        self.prop_momentum_on = True       # switch for the term-size study (S2)
        self.gust_extra = None
        # actuator failures: a finite value replaces the controller's piston command (runaway to that position)
        self.xr_force, self.xp_force = np.full(n, np.nan), np.full(n, np.nan)
        # elevon failures: a finite value holds that surface at the given angle [rad] (jammed servo)
        self.el_force = {"de_left": np.full(n, np.nan), "de_right": np.full(n, np.nan)}
        self.last_rates = None
        self.t_cond = np.full(n, np.nan)   # first time a guard condition is true on the sensor signals
        self.t_override_off = np.full(n, np.nan)   # last time the elevon override ended (hand-back to the baseline controller)
        self._override_prev = false.copy()
        self.min_loads = None
        self.trim_ok = true.copy()

    # ------------------------------------------------------------------
    def set_cmd(self, idx=None, **kw) -> None:
        for key, val in kw.items():
            arr = getattr(self.cmd, key)
            if idx is None:
                arr[...] = val
            else:
                arr[idx] = val

    def mass_props(self):
        r, p = self.roll, self.pitch
        rc, pc = r.cell_liquid, p.cell_liquid
        return self.fast.props(r.x, rc[:, 0], rc[:, 1], p.x, pc[:, 0], pc[:, 1], self.spray.volume,
                               half_r=(r.half_liq[:, 0], r.half_liq[:, 1]), half_p=(p.half_liq[:, 0], p.half_liq[:, 1]))

    def _frozen(self, mass, S, J, gust=None, rates=None):
        n = self.n
        jinv, _ = cg_inertia_inverse(mass, S, J)
        thrust, torque = self.prop.thrust_torque(self._airspeed_x())
        zero3 = np.zeros((n, 3))
        r = rates or {}
        return Frozen(mass=mass, S=S, J=J, J_cg_inv=jinv, S_dot=r.get("S_dot", zero3), S_ddot=r.get("S_ddot", zero3),
                      J_dot=r.get("J_dot", np.zeros((n, 3, 3))), h_rel=r.get("h_rel", zero3), h_rel_dot=r.get("h_rel_dot", zero3),
                      de_left=self.de_left, de_right=self.de_right, thrust=thrust, prop_torque=torque,
                      f_extra=self.spray.reaction_force(), r_extra=self.spray.nozzle_pos,
                      gust=np.zeros((n, 4)) if gust is None else gust, wind=self.wind,
                      f_tow=None if self.tow is None else self.tow.force(self.pos, rotmat(self.quat), self.t), r_tow=None if self.tow is None else self.tow.hook)

    def _airspeed_x(self):
        r = rotmat(self.quat)
        return (self.vb - np.einsum("nji,nj->ni", r, self.wind))[:, 0]

    def _h_rel(self):
        h = self.roll.relative_momentum(self.rho_l) + self.pitch.relative_momentum(self.rho_l)
        if self.prop_momentum_on:
            h[:, 0] += self.prop.momentum()
        return h

    # ------------------------------------------------------------------
    def trim(self, v, h: float, phi_cmd=0.0) -> np.ndarray:
        """Put every run in steady level flight at airspeed ``v`` and height ``h``
        in ELEVON mode (wings as needed to balance the propeller torque and any
        lateral CG offset).  Six unknowns [alpha, elevon, throttle, sideslip,
        differential elevon, bank] solved by Newton iteration on the six
        accelerations of the full model.  Returns the mask of converged runs."""
        n = self.n
        v = np.broadcast_to(np.asarray(v, dtype=float), (n,)).copy()
        self.pos = np.stack([np.zeros(n), np.zeros(n), -np.full(n, float(h))], axis=1)   # before the residuals: clear of the ground
        mass, S, J = self.mass_props()
        par = self.ctl.par
        u = np.stack([np.full(n, par["theta_ff"]), np.full(n, par["de_ff"]), np.full(n, par["thr_ff"]),
                      np.zeros(n), np.zeros(n), np.zeros(n)], axis=1)

        def residual(u):
            alpha, de, thr, beta, da, phi = (u[:, i] for i in range(6))
            d = np.stack([np.cos(alpha) * np.cos(beta), np.sin(beta), np.sin(alpha) * np.cos(beta)], axis=1)
            theta = np.arctan2(np.sin(phi) * d[:, 1] + np.cos(phi) * d[:, 2], d[:, 0])
            self.quat = quat_from_euler(phi, theta, np.zeros(n))
            r = rotmat(self.quat)
            self.vb = v[:, None] * d + np.einsum("nji,nj->ni", r, self.wind)
            self.om = np.zeros((n, 3))
            self.de_left, self.de_right = de + da, de - da
            self.prop.set_steady(thr, v)
            fz = self._frozen(mass, S, J)
            _, vb_dot, _, om_dot = self.dyn.deriv(self.pos, self.vb, self.quat, self.om, fz)
            return np.concatenate([vb_dot, om_dot], axis=1)

        eps = np.array([1e-4, 1e-4, 1e-3, 1e-4, 1e-4, 1e-4])
        for _ in range(12):
            f0 = residual(u)
            jac = np.empty((n, 6, 6))
            for j in range(6):
                du = u.copy()
                du[:, j] += eps[j]
                jac[:, :, j] = (residual(du) - f0) / eps[j]
            step = np.linalg.solve(jac, -f0[:, :, None])[:, :, 0]
            u = u + np.clip(step, -0.2, 0.2)
            u[:, 2] = np.clip(u[:, 2], 0.0, 1.0)
        f0 = residual(u)
        ok = (np.abs(f0).max(axis=1) < 1e-3) & (u[:, 2] < 0.999)
        self.trim_ok = ok
        self.trim_state = u.copy()
        self.pos = np.stack([np.zeros(n), np.zeros(n), -np.full(n, float(h))], axis=1)
        self.throttle = u[:, 2].copy()
        c = self.ctl
        c.theta_ff = euler_from_quat(self.quat)[1].copy()
        c.de_ff, c.thr_ff = u[:, 1].copy(), u[:, 2].copy()
        c.i_roll = u[:, 4].copy()
        c.i_pitch[:] = 0.0
        c.i_thr[:] = 0.0
        c.lp_de, c.lp_da, c.lp_thr, c.lp_theta = c.de_ff.copy(), u[:, 4].copy(), c.thr_ff.copy(), c.theta_ff.copy()
        c.lp_de_slow = c.de_ff.copy()
        c.lp_cl_slow = None
        c.thr_out = c.thr_ff.copy()
        c.v_f = v.copy()
        self.cmd.h[:] = h
        self.cmd.v[:] = v
        self.cmd.phi[:] = phi_cmd
        self._prev = None
        return ok

    # ------------------------------------------------------------------
    def sensors(self, gust):
        phi, theta, psi = euler_from_quat(self.quat)
        r = rotmat(self.quat)
        v_air = self.vb - np.einsum("nji,nj->ni", r, self.wind) - gust[:, :3]
        v_e = np.einsum("nij,nj->ni", r, self.vb)
        speed = np.linalg.norm(v_air, axis=1)
        return SimpleNamespace(phi=phi, theta=theta, psi=psi, p=self.om[:, 0], q=self.om[:, 1], r=self.om[:, 2], v=speed,
                               h=-self.pos[:, 2], h_dot=-v_e[:, 2], agl=-self.pos[:, 2], gs=np.hypot(v_e[:, 0], v_e[:, 1]),
                               xr_fb=self.roll.x, xp_fb=self.pitch.x, v_e=v_e, v_air=v_air,
                               pos_ne=self.pos[:, :2], wind_ne=self.wind[:, :2])

    def run(self, duration: float, events=None, log_dt: float = 0.05, hooks=None) -> dict:
        """Advance all runs by ``duration`` seconds.

        ``events``: list of (time, function(sim)) executed once when the time is
        reached.  ``hooks``: functions(sim, sensors) called every control cycle.
        Returns the log: dict of arrays (N, T) plus ``t`` (T,) and summary arrays."""
        n, dt = self.n, self.dt
        n_steps = int(round(duration / dt))
        n_ctl = n_steps // self.ctl_div + 2
        events = sorted(events or [], key=lambda e: e[0])
        ev_i = 0
        gust_tab = None
        if self.turbulence_on:
            fl = self.cfg["flight"]
            params = turbulence.dryden_params(float(fl["turbulence_sigma_w"]), float(fl["turbulence_altitude_m"]))
            idx = np.arange(n) if self.gust_index is None else np.asarray(self.gust_index)
            gs = turbulence.gust_series(params, float(np.mean(self.cmd.v)), self.aero.b, n_ctl, self.dt_ctl, self.seed,
                                        n_series=int(idx.max()) + 1)
            gust_tab = np.stack([gs["u"], gs["v"], gs["w"], gs["p"]], axis=2)[idx] * self.sigma_scale[:, None, None]
        gust = np.zeros((n, 4))
        log_div = max(1, int(round(log_dt / dt)))
        log = {k: [] for k in LOG_FIELDS}
        times = []
        t0 = self.t
        mass, S, J = self.mass_props()
        if self._prev is None:
            self._prev = {"S": S, "J": J, "S_dot": np.zeros((n, 3)), "h": self._h_rel(), "mass": mass,
                          "v_spray": self.spray.volume.copy(), "leak_r": self.roll.leaked.copy(), "leak_p": self.pitch.leaked.copy()}
        if self.out is None:
            self.out = SimpleNamespace(de_left=self.de_left.copy(), de_right=self.de_right.copy(), throttle=self.throttle.copy(),
                                       xr=np.zeros(n), xp=np.zeros(n), pump=np.zeros(n), mode=self.ctl.mode, trip=np.zeros(n, dtype=bool),
                                       override=np.zeros(n, dtype=bool))
        gd = self.cfg["control"]["guard"]
        detail = None
        for k in range(n_steps):
            t = t0 + k * dt
            self.t = t
            while ev_i < len(events) and events[ev_i][0] <= t - t0 + 1e-9:
                events[ev_i][1](self)
                ev_i += 1
            if k % self.ctl_div == 0:
                if gust_tab is not None:
                    gust = gust_tab[:, k // self.ctl_div, :]
                if self.gust_extra is not None:   # deterministic (discrete) gust on top: function(t) -> (N,4)
                    gust = (gust_tab[:, k // self.ctl_div, :] if gust_tab is not None else 0.0) + self.gust_extra(t - t0)
                sens = self.sensors(gust)
                # guard condition on the sensor signals, sampled before the controller sees them (for R-07)
                par = self.ctl.par
                cond = ((np.abs(sens.phi) > np.radians(float(gd["bank_max_deg"]))) | (sens.theta < np.radians(float(gd["pitch_min_deg"])))
                        | (sens.theta > np.radians(float(gd["pitch_max_deg"]))) | (sens.agl < par["agl_min"]) | self.cmd.failsafe)
                self.t_cond = np.where(np.isnan(self.t_cond) & cond & (self.ctl.mode > 0), t, self.t_cond)
                self.out = self.ctl.update(sens, self.cmd, self.dt_ctl)
                ended = self._override_prev & ~self.out.override
                self.t_override_off = np.where(ended, t, self.t_override_off)
                self._override_prev = self.out.override.copy()
                if hooks:
                    for hook in hooks:
                        hook(self, sens)
            out = self.out
            # actuators
            for name in ("de_left", "de_right"):
                cur = getattr(self, name)
                tgt = np.where(np.isnan(self.el_force[name]), getattr(out, name), self.el_force[name])
                rate = np.clip((tgt - cur) / self.el_tau, -self.el_rate, self.el_rate)
                setattr(self, name, cur + rate * dt)
            self.throttle = out.throttle
            self.prop.step(self.throttle, self._airspeed_x(), dt)
            self.roll.step(np.where(np.isnan(self.xr_force), out.xr, self.xr_force), dt)
            self.pitch.step(np.where(np.isnan(self.xp_force), out.xp, self.xp_force), dt)
            self.spray.step(out.pump, dt)
            # mass properties and their rates
            mass, S, J = self.mass_props()
            pv = self._prev
            dm_spray = self.rho_l * (pv["v_spray"] - self.spray.volume)
            s_loss = dm_spray[:, None] * self.fast.bag_pos
            for loop, key in ((self.roll, "leak_r"), (self.pitch, "leak_p")):
                dl = self.rho_l * (loop.leaked - pv[key])
                s_loss = s_loss + dl[:, 0:1] * loop.geo.cell_plus[None, :] + dl[:, 1:2] * loop.geo.cell_minus[None, :]
            s_dot = (S - pv["S"] + s_loss) / dt
            h_rel = self._h_rel()
            rates = {"S_dot": s_dot, "S_ddot": (s_dot - pv["S_dot"]) / dt, "J_dot": (J - pv["J"]) / dt, "h_rel": h_rel,
                     "h_rel_dot": (h_rel - pv["h"]) / dt}
            self.last_rates = rates
            self._prev = {"S": S, "J": J, "S_dot": s_dot, "h": h_rel, "mass": mass, "v_spray": self.spray.volume.copy(),
                          "leak_r": self.roll.leaked.copy(), "leak_p": self.pitch.leaked.copy()}
            fz = self._frozen(mass, S, J, gust, rates)
            if k % log_div == 0:
                _, _, detail = self.dyn.forces(self.pos, self.vb, self.quat, self.om, fz, detail=True)
                self._log(log, times, t, fz, detail, gust)
                if self.ground is not None:
                    self._track_ground(detail)
            self.pos, self.vb, self.quat, self.om = self.dyn.step(self.pos, self.vb, self.quat, self.om, fz, dt)
        self.t = t0 + n_steps * dt
        res = {k: np.array(v, dtype=np.float32).T for k, v in log.items()}
        res["t"] = np.array(times)
        res["t_trip"] = self.ctl.t_trip.copy()
        res["t_cond"] = self.t_cond.copy()
        res["t_override_off"] = self.t_override_off.copy()
        res["reason_final"] = self.ctl.reason.copy()
        res["refused"] = self.ctl.refused.copy()
        res["trim_ok"] = self.trim_ok.copy()
        res["cavitation"] = self.roll.cavitation | self.pitch.cavitation
        res["p_abs_min"] = np.minimum(self.roll.p_abs_min, self.pitch.p_abs_min)
        return res

    def _log(self, log, times, t, fz, detail, gust):
        phi, theta, psi = euler_from_quat(self.quat)
        r = detail["R"]
        v_e = np.einsum("nij,nj->ni", r, self.vb)
        c, out = self.ctl, self.out
        times.append(t)
        vals = {"phi": phi, "theta": theta, "psi": psi, "v": detail["speed"], "v_f": c.v_f, "h": -self.pos[:, 2], "north": self.pos[:, 0],
                "east": self.pos[:, 1], "p": self.om[:, 0], "q": self.om[:, 1], "r": self.om[:, 2], "alpha": detail["alpha"],
                "beta": detail["beta"], "xr": self.roll.x, "xp": self.pitch.x, "xr_cmd": out.xr, "xp_cmd": out.xp,
                "de_left": self.de_left, "de_right": self.de_right, "throttle": self.throttle, "thrust": fz.thrust, "mode": c.mode,
                "reason": c.reason, "mass": fz.mass, "x_cg": fz.S[:, 0] / fz.mass, "y_cg": fz.S[:, 1] / fz.mass,
                "v_spray": self.spray.volume, "spray_flow": self.spray.flow, "vr_plus": self.roll.cell_liquid[:, 0],
                "vr_minus": self.roll.cell_liquid[:, 1], "vp_plus": self.pitch.cell_liquid[:, 0], "vp_minus": self.pitch.cell_liquid[:, 1],
                "i_roll_servo": self.roll.current, "i_pitch_servo": self.pitch.current, "nz": detail["nz"], "excess": detail["excess"],
                "phi_cmd": self.cmd.phi, "h_cmd": self.cmd.h, "v_cmd": self.cmd.v, "gs": np.hypot(v_e[:, 0], v_e[:, 1]), "h_dot": -v_e[:, 2],
                "override": out.override}
        for key in LOG_FIELDS:
            log[key].append(np.array(vals[key], dtype=np.float32))

    def _track_ground(self, detail):
        loads = detail["loads"]
        if "ground" not in self.__dict__ or self.ground is None:
            return
        self.last_loads = loads
        self.last_depth = detail["depth"]


def trim_prediction(cfg: dict, n: int, perturb: dict | None = None, model=None) -> dict:
    """Elevon-trim prediction for the LIQUID_FULL entry check (Gate-1 decision 6).

    The prediction is what the ELEVON-mode trim flights of the test plan would
    give on THIS airframe at the NOMINAL loading: this run's aerodynamics and
    thrust, but no mass / CG / bag-position error.  It is a straight line in the
    lift coefficient, ``de = de0 + k (CL - CL_ref)``.  Loading errors of a later
    flight then show up as a difference between captured and predicted trim."""
    keep = ("aero_scales", "cm0_shift", "xnp_shift", "cd0_scale", "clmax_scale", "thrust_scale")
    twin = FlightSim(cfg, n, perturb={k: v for k, v in (perturb or {}).items() if k in keep}, model=model)
    par = twin.ctl.par
    v0 = par["v_ref"]
    twin.trim(v0, 100.0)
    de0 = twin.trim_state[:, 1].copy()
    twin.trim(0.95 * v0, 100.0)
    de1 = twin.trim_state[:, 1].copy()
    mass = twin.mass_props()[0]
    cl0 = 2 * mass * par["g"] / (par["rho_air"] * v0**2 * par["wing_area"])
    cl1 = cl0 / 0.95**2
    return {"de0": de0, "k": (de1 - de0) / (cl1 - cl0), "cl_ref": cl0}
