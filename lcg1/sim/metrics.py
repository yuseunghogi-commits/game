"""Requirement metrics computed from simulation logs (arrays of shape (N, T))."""
from __future__ import annotations

import numpy as np


def bank_step(t, phi, t0: float, target, band_deg: float) -> dict:
    """Overshoot (fraction of the step), settling time into +-band and 90 % rise
    time of a bank step commanded at ``t0`` (R-01).  ``target`` [rad] (N,)."""
    m = t >= t0
    tt = t[m] - t0
    ph = np.degrees(phi[:, m])
    tgt = np.degrees(np.broadcast_to(target, (phi.shape[0],)))
    sgn = np.sign(tgt)[:, None]
    over = np.maximum((sgn * ph).max(axis=1) - np.abs(tgt), 0.0) / np.abs(tgt)
    outside = np.abs(ph - tgt[:, None]) > band_deg
    last = np.where(outside.any(axis=1), ph.shape[1] - 1 - np.argmax(outside[:, ::-1], axis=1), -1)
    settle = np.where(last + 1 < len(tt), tt[np.minimum(last + 1, len(tt) - 1)], np.inf)
    settle = np.where(last < 0, 0.0, settle)
    reach = (sgn * ph) >= 0.9 * np.abs(tgt)[:, None]
    rise = np.where(reach.any(axis=1), tt[np.argmax(reach, axis=1)], np.inf)
    return {"overshoot": over, "settle_s": settle, "rise_s": rise}


def turn_window(t, phi, psi, t_cmd: float, target: float, tol_deg: float, heading_deg: float = 360.0) -> dict:
    """Window of a steady turn (R-02): starts when the bank first comes within
    the tolerance of the target after ``t_cmd`` and ends when the heading has
    changed by ``heading_deg`` since then.  Returns boolean mask (N,T) and flags."""
    n, nt = phi.shape
    target = np.broadcast_to(np.asarray(target, dtype=float), (n,))[:, None]
    err = np.abs(np.degrees(phi) - np.degrees(target))
    after = t >= t_cmd
    inside = (err <= tol_deg) & after[None, :]
    captured = inside.any(axis=1)
    i0 = np.where(captured, np.argmax(inside, axis=1), nt - 1)
    head = np.degrees(np.unwrap(psi.astype(float), axis=1))
    h0 = head[np.arange(n), i0]
    turned = np.abs(head - h0[:, None])
    idx = np.arange(nt)[None, :]
    done = (turned >= heading_deg) & (idx >= i0[:, None])
    completed = done.any(axis=1)
    i1 = np.where(completed, np.argmax(done, axis=1), nt - 1)
    mask = (idx >= i0[:, None]) & (idx <= i1[:, None])
    return {"mask": mask, "captured": captured, "completed": completed, "t_start": t[i0], "t_end": t[i1]}


def masked_max(x, mask):
    return np.where(mask, x, -np.inf).max(axis=1)


def masked_min(x, mask):
    return np.where(mask, x, np.inf).min(axis=1)


def turn_metrics(log: dict, t_cmd: float, target, v_cmd, h_cmd, tol_deg: float = 5.0, heading_deg: float = 360.0,
                 settle_s: float = 3.0) -> dict:
    """R-02 / R-03 numbers for every run of a turn log."""
    t = log["t"]
    w = turn_window(t, log["phi"], log["psi"], t_cmd, target, tol_deg, heading_deg)
    mask = w["mask"]
    bank_err = np.abs(np.degrees(log["phi"]) - np.degrees(np.broadcast_to(np.asarray(target, dtype=float), (log["phi"].shape[0],)))[:, None])
    v_cmd = np.broadcast_to(np.asarray(v_cmd, dtype=float), (log["phi"].shape[0],))[:, None]
    h_cmd = np.broadcast_to(np.asarray(h_cmd, dtype=float), (log["phi"].shape[0],))[:, None]
    liquid = (log["mode"] == 2)
    tripped = ~np.isnan(log["t_trip"])
    settled = mask & (t[None, :] >= (w["t_start"] + settle_s)[:, None])
    return {"captured": w["captured"], "completed": w["completed"], "t_start": w["t_start"], "t_end": w["t_end"],
            "bank_err_max": masked_max(bank_err, mask), "bank_err_settled": np.maximum(masked_max(bank_err, settled), 0.0), "v_err_max": masked_max(np.abs(log["v_f"] - v_cmd), mask),
            "v_min": masked_min(log["v_f"], mask), "h_err_max": masked_max(np.abs(log["h"] - h_cmd), mask),
            "liquid_all": np.where(mask, liquid, True).all(axis=1), "tripped": tripped, "reason": log["reason_final"],
            "xr_max": masked_max(np.abs(log["xr"]), mask), "xp_max": masked_max(np.abs(log["xp"]), mask),
            "beta_max": masked_max(np.abs(np.degrees(log["beta"])), mask)}
