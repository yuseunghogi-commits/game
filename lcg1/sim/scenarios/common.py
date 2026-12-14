"""Shared helpers for the 6-DOF flight scenarios (S2-S12, S14).

Timeline used by all in-flight scenarios unless stated otherwise:
t = 0 trimmed level flight in ELEVON mode -> T_ROLL switch to LIQUID_ROLL ->
T_FULL switch to LIQUID_FULL -> T_CMD the scenario's manoeuvre starts.
"""
from __future__ import annotations

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from .. import report
from ..flight import FlightSim

T_ROLL, T_FULL, T_CMD = 1.0, 3.5, 8.0
H0 = 80.0
C = {"liquid": "#1f6feb", "elevon": "#d1242f", "grey": "#6e7781", "green": "#1a7f37", "orange": "#bc4c00",
     "purple": "#8250df", "light": "#afb8c1", "black": "#1f2328"}

CSV_FIELDS = (("phi", "phi_deg", 57.29578), ("theta", "theta_deg", 57.29578), ("psi", "psi_deg", 57.29578), ("v", "airspeed_mps", 1.0),
              ("v_f", "airspeed_filtered_mps", 1.0), ("h", "altitude_m", 1.0), ("north", "north_m", 1.0), ("east", "east_m", 1.0),
              ("p", "p_dps", 57.29578), ("q", "q_dps", 57.29578), ("r", "r_dps", 57.29578), ("alpha", "alpha_deg", 57.29578),
              ("beta", "beta_deg", 57.29578), ("xr", "roll_piston", 1.0), ("xp", "pitch_piston", 1.0), ("xr_cmd", "roll_piston_cmd", 1.0),
              ("xp_cmd", "pitch_piston_cmd", 1.0), ("de_left", "elevon_left_deg", 57.29578), ("de_right", "elevon_right_deg", 57.29578),
              ("throttle", "throttle", 1.0), ("mode", "mode", 1.0), ("reason", "guard_reason", 1.0), ("mass", "mass_kg", 1.0),
              ("x_cg", "x_cg_mm", 1e3), ("y_cg", "y_cg_mm", 1e3), ("v_spray", "spray_volume_mL", 1e6), ("spray_flow", "spray_flow_mLps", 1e6),
              ("vr_plus", "roll_cell_right_mL", 1e6), ("vr_minus", "roll_cell_left_mL", 1e6), ("vp_plus", "pitch_cell_nose_mL", 1e6),
              ("vp_minus", "pitch_cell_tail_mL", 1e6), ("i_roll_servo", "roll_servo_A", 1.0), ("i_pitch_servo", "pitch_servo_A", 1.0),
              ("nz", "load_factor", 1.0), ("phi_cmd", "phi_cmd_deg", 57.29578))


def engage(level: int = 2, t_roll: float = T_ROLL, t_full: float = T_FULL, idx=None) -> list:
    """Switch events: ELEVON -> LIQUID_ROLL (-> LIQUID_FULL) for the runs ``idx`` (default all)."""
    ev = [(t_roll, lambda s: s.set_cmd(idx, sw=1))]
    if level >= 2:
        ev.append((t_full, lambda s: s.set_cmd(idx, sw=2)))
    return ev


def start(cfg: dict, n: int, v=None, h: float = H0, spray_volume=None, setup=None, **kw) -> FlightSim:
    """Simulation trimmed in level flight (ELEVON mode).  ``setup(sim)`` is called before trimming
    (e.g. to put air into a loop)."""
    sim = FlightSim(cfg, n=n, **kw)
    if spray_volume is not None:
        sim.spray.volume[:] = spray_volume
        sim.ctl.spray_remaining[:] = spray_volume
    if setup is not None:
        setup(sim)
    sim.trim(float(cfg["flight"]["v_ref"]) if v is None else v, h)
    return sim


def save_run_csv(path, log: dict, run: int = 0, step: int = 2) -> None:
    """Time history of one run in engineering units."""
    t = log["t"][::step]
    cols = ["t_s"] + [name for _, name, _ in CSV_FIELDS]
    data = np.column_stack([t] + [log[key][run, ::step] * scale for key, _, scale in CSV_FIELDS])
    np.savetxt(path, data, delimiter=",", header=",".join(cols), comments="", fmt="%.5g")


def timeplot(path, t, panels: list, title: str, vlines=(), figsize=None, xlim=None) -> None:
    """Stacked time-history figure.  ``panels``: list of dicts with ``ylabel``,
    ``lines`` = [(y, label, color, linestyle)], optional ``hlines`` = [(y, color)],
    ``band`` = (lo, hi, color) and ``ylim``."""
    fig, axs = plt.subplots(len(panels), 1, figsize=figsize or (10, 2.2 * len(panels) + 0.8), sharex=True)
    axs = np.atleast_1d(axs)
    for ax, pn in zip(axs, panels):
        if "band" in pn:
            lo, hi, col = pn["band"]
            ax.axhspan(lo, hi, color=col, alpha=0.12, lw=0)
        for y, label, color, ls in pn["lines"]:
            ax.plot(t, y, ls, color=color, label=label, lw=1.3)
        for y, color in pn.get("hlines", ()):
            ax.axhline(y, color=color, lw=0.9, ls="--")
        for x in vlines:
            ax.axvline(x, color=C["light"], lw=0.8)
        ax.set_ylabel(pn["ylabel"])
        if pn.get("ylim"):
            ax.set_ylim(*pn["ylim"])
        ax.grid(alpha=0.3)
        if any(label for _, label, _, _ in pn["lines"]):
            ax.legend(fontsize=7, ncol=pn.get("ncol", 4), loc=pn.get("loc", "best"))
    axs[-1].set_xlabel("time [s]")
    if xlim:
        axs[-1].set_xlim(*xlim)
    axs[0].set_title(title, fontsize=10)
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)


def pf(ok) -> str:
    return "PASS" if bool(ok) else "FAIL"


def pct(x) -> str:
    return f"{100.0 * float(x):.1f} %"


def header(title: str, cfg: dict) -> list[str]:
    return [f"# {title}", "",
            f"Configuration variant: `{cfg['meta']['variant']}`.  Model outputs based on the estimates in `config/lcg1.yaml` — "
            "not measurements.", ""]


def write_md(out, name: str, lines: list[str]) -> None:
    (out / name).write_text("\n".join(lines) + "\n", encoding="utf-8")


__all__ = ["T_ROLL", "T_FULL", "T_CMD", "H0", "C", "engage", "start", "save_run_csv", "timeplot", "pf", "pct", "header", "write_md",
           "report", "plt", "np"]
