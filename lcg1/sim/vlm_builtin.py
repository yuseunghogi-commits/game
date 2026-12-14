"""Built-in planar vortex-lattice method (fallback / cross-check backend).

This is the documented fallback required by the work order (section 5) for
machines where AeroSandbox cannot be installed, and it is also used as an
independent cross-check of the AeroSandbox backend (see sim/tests/test_aero.py).

Method
------
* The wing is a flat lattice in the z = 0 plane (dihedral is ignored).
* Each panel carries one horseshoe vortex: bound segment on the panel
  quarter-chord line, control point at three-quarter chord, trailing legs
  running straight aft to infinity (classical Weissinger / Hedman layout).
* Local incidence (twist, section zero-lift angle, control deflection behind
  the hinge line) enters only through the panel normal, i.e. the lattice is
  linearised in geometry but uses the full boundary condition
  ``(V_rel + V_induced) . n = 0``.
* Forces come from Kutta-Joukowski on the bound segments using the local
  velocity *including* induced velocity, so induced drag and the lateral
  derivatives that depend on lift (Cl_beta, Cn_p, Cl_r) are captured.

Axes
----
Internally "geometry" axes are used: x aft, y right, z up, origin at the wing
aerodynamic reference point (ARP).  Results are returned as coefficients in
the usual stability-axis / body-axis sense (see :func:`solve`).

Limits: inviscid, attached flow, thin wing, no fuselage.  Viscous effects
(section moment, flap effectiveness, stall) are added by :mod:`sim.aero`.
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np


@dataclass(frozen=True)
class Planform:
    """Trapezoidal swept wing with a trailing-edge control surface per side."""

    span: float
    c_root: float
    c_tip: float
    sweep_c4: float  # rad
    twist_tip: float  # rad, linear from 0 at root (negative = washout)
    eta_in: float  # control surface inboard edge, fraction of semi-span
    eta_out: float  # control surface outboard edge
    hinge_xc: float  # hinge line, fraction of local chord from the leading edge

    @property
    def area(self) -> float:
        return 0.5 * self.span * (self.c_root + self.c_tip)

    @property
    def taper(self) -> float:
        return self.c_tip / self.c_root

    @property
    def mac(self) -> float:
        lam = self.taper
        return (2.0 / 3.0) * self.c_root * (1 + lam + lam**2) / (1 + lam)

    @property
    def y_mac(self) -> float:
        lam = self.taper
        return self.span / 6.0 * (1 + 2 * lam) / (1 + lam)

    def chord(self, y):
        eta = np.abs(y) / (self.span / 2)
        return self.c_root + (self.c_tip - self.c_root) * eta

    def x_le(self, y):
        """Leading-edge x (geometry axes, aft positive, origin at the ARP)."""
        x_c4 = (np.abs(y) - self.y_mac) * np.tan(self.sweep_c4)
        return x_c4 - 0.25 * self.chord(y)


@dataclass
class Lattice:
    planform: Planform
    a: np.ndarray  # (N,3) bound vortex left end
    b: np.ndarray  # (N,3) bound vortex right end
    cp: np.ndarray  # (N,3) control points
    twist: np.ndarray  # (N,) local geometric twist [rad]
    on_flap: np.ndarray  # (N,) +1 right flap, -1 left flap, 0 otherwise
    strip: np.ndarray  # (N,) spanwise strip index
    strip_y: np.ndarray  # (Ns,) strip mid y
    strip_chord: np.ndarray  # (Ns,)
    strip_width: np.ndarray  # (Ns,)
    aic: np.ndarray  # (N,N,3) induced velocity at control points per unit gamma
    aic_bound: np.ndarray  # (N,N,3) induced velocity at bound mid points


def _spanwise_edges(pf: Planform, n_span: int) -> np.ndarray:
    """Panel edges on the right semi-span with breaks at the control edges."""
    breaks = [0.0, pf.eta_in, pf.eta_out, 1.0]
    edges = [0.0]
    for lo, hi in zip(breaks[:-1], breaks[1:]):
        if hi - lo < 1e-9:
            continue
        n = max(1, int(round(n_span * (hi - lo))))
        edges.extend(np.linspace(lo, hi, n + 1)[1:].tolist())
    return np.array(edges) * pf.span / 2


def _horseshoe(points: np.ndarray, a: np.ndarray, b: np.ndarray, skip_bound_self: bool) -> np.ndarray:
    """Velocity at ``points`` (M,3) induced by unit horseshoes a->b (N,3).

    Trailing legs leave ``a`` and ``b`` in the +x direction.  Returns (M,N,3).
    """
    xhat = np.array([1.0, 0.0, 0.0])
    ra = points[:, None, :] - a[None, :, :]
    rb = points[:, None, :] - b[None, :, :]
    na = np.linalg.norm(ra, axis=2)
    nb = np.linalg.norm(rb, axis=2)
    cross_ab = np.cross(ra, rb)
    dot_ab = np.einsum("ijk,ijk->ij", ra, rb)
    denom = na * nb * (na * nb + dot_ab)
    with np.errstate(divide="ignore", invalid="ignore"):
        bound = cross_ab * ((na + nb) / denom)[:, :, None]
    bound = np.where(np.isfinite(bound), bound, 0.0)
    if skip_bound_self:
        idx = np.arange(min(points.shape[0], a.shape[0]))
        bound[idx, idx, :] = 0.0
    ta = np.cross(ra, xhat) / (na * (na - ra[:, :, 0]))[:, :, None]
    tb = np.cross(rb, xhat) / (nb * (nb - rb[:, :, 0]))[:, :, None]
    return (bound + ta - tb) / (4 * np.pi)


def build_lattice(pf: Planform, n_span: int = 16, n_chord: int = 8) -> Lattice:
    """Create the lattice.  ``n_chord`` should make the hinge fall on an edge."""
    edges_r = _spanwise_edges(pf, n_span)
    edges = np.concatenate([-edges_r[:0:-1], edges_r])  # left tip .. right tip
    n_strips = len(edges) - 1
    # chordwise edges: uniform, with the hinge snapped onto the nearest edge
    xc_edges = np.linspace(0.0, 1.0, n_chord + 1)
    if n_chord >= 2:
        k_h = 1 + int(np.argmin(np.abs(xc_edges[1:-1] - pf.hinge_xc)))  # interior edges only
        xc_edges[k_h] = pf.hinge_xc

    a, b, cp, twist, on_flap, strip = [], [], [], [], [], []
    strip_y, strip_c, strip_w = [], [], []
    for j in range(n_strips):
        yl, yr = edges[j], edges[j + 1]
        ym = 0.5 * (yl + yr)
        eta_m = abs(ym) / (pf.span / 2)
        flap = (pf.eta_in - 1e-9 <= eta_m <= pf.eta_out + 1e-9)
        strip_y.append(ym)
        strip_c.append(float(pf.chord(ym)))
        strip_w.append(yr - yl)
        for i in range(n_chord):
            x0, x1 = xc_edges[i], xc_edges[i + 1]
            xb = x0 + 0.25 * (x1 - x0)
            xcp = x0 + 0.75 * (x1 - x0)
            a.append([pf.x_le(yl) + xb * pf.chord(yl), yl, 0.0])
            b.append([pf.x_le(yr) + xb * pf.chord(yr), yr, 0.0])
            cp.append([pf.x_le(ym) + xcp * pf.chord(ym), ym, 0.0])
            twist.append(pf.twist_tip * eta_m)
            behind_hinge = flap and (x0 >= pf.hinge_xc - 1e-9)
            on_flap.append((1 if ym > 0 else -1) if behind_hinge else 0)
            strip.append(j)
    a = np.array(a)
    b = np.array(b)
    cp = np.array(cp)
    mid = 0.5 * (a + b)
    aic = _horseshoe(cp, a, b, skip_bound_self=False)
    aic_bound = _horseshoe(mid, a, b, skip_bound_self=True)
    return Lattice(
        planform=pf,
        a=a,
        b=b,
        cp=cp,
        twist=np.array(twist),
        on_flap=np.array(on_flap),
        strip=np.array(strip),
        strip_y=np.array(strip_y),
        strip_chord=np.array(strip_c),
        strip_width=np.array(strip_w),
        aic=aic,
        aic_bound=aic_bound,
    )


def solve(
    lat: Lattice,
    alpha: float = 0.0,
    beta: float = 0.0,
    p: float = 0.0,
    q: float = 0.0,
    r: float = 0.0,
    de_left: float = 0.0,
    de_right: float = 0.0,
    incidence_offset: float = 0.0,
    velocity: float = 1.0,
) -> dict:
    """Solve one flight condition.

    Parameters
    ----------
    alpha, beta : rad
    p, q, r : body-axis rates [rad/s] (body axes: x forward, y right, z down)
    de_left, de_right : control deflections [rad], trailing edge down positive
    incidence_offset : uniform incidence added to every panel [rad]
        (use ``-alpha_L0`` of the section to represent camber lift).
    velocity : free-stream speed [m/s]

    Returns
    -------
    dict with CL, CD, CY (wind axes), Cl, Cm, Cn (body axes, about the ARP,
    reference lengths: span for Cl/Cn, MAC for Cm) and the spanwise section
    lift coefficient distribution ``cl_section`` at ``strip_y``.
    """
    pf = lat.planform
    v_inf = velocity * np.array(
        [np.cos(alpha) * np.cos(beta), -np.sin(beta), np.sin(alpha) * np.cos(beta)]
    )
    omega_g = np.array([-p, q, -r])  # body rates expressed in geometry axes

    theta = lat.twist + incidence_offset
    theta = theta + np.where(lat.on_flap > 0, de_right, 0.0) + np.where(lat.on_flap < 0, de_left, 0.0)
    normals = np.stack([np.sin(theta), np.zeros_like(theta), np.cos(theta)], axis=1)

    v_cp = v_inf[None, :] - np.cross(omega_g[None, :], lat.cp)
    lhs = np.einsum("ijk,ik->ij", lat.aic, normals)
    rhs = -np.einsum("ik,ik->i", v_cp, normals)
    gamma = np.linalg.solve(lhs, rhs)

    mid = 0.5 * (lat.a + lat.b)
    seg = lat.b - lat.a
    v_mid = v_inf[None, :] - np.cross(omega_g[None, :], mid) + np.einsum("ijk,j->ik", lat.aic_bound, gamma)
    rho = 1.0
    f = rho * gamma[:, None] * np.cross(v_mid, seg)
    force = f.sum(axis=0)
    moment = np.cross(mid, f).sum(axis=0)

    qdyn = 0.5 * rho * velocity**2
    s_ref, b_ref, c_ref = pf.area, pf.span, pf.mac
    lift_dir = np.array([-np.sin(alpha), 0.0, np.cos(alpha)])
    drag_dir = np.array([np.cos(alpha) * np.cos(beta), -np.sin(beta), np.sin(alpha) * np.cos(beta)])
    side_dir = np.cross(lift_dir, drag_dir)  # right-handed: positive to the right for small angles
    # section lift coefficient per strip (lift per unit span / (q c))
    fz = f @ lift_dir
    n_strips = len(lat.strip_y)
    strip_lift = np.bincount(lat.strip, weights=fz, minlength=n_strips)
    cl_section = strip_lift / (qdyn * lat.strip_chord * lat.strip_width)
    return {
        "CL": float(force @ lift_dir / (qdyn * s_ref)),
        "CD": float(force @ drag_dir / (qdyn * s_ref)),
        "CY": float(force @ side_dir / (qdyn * s_ref)),
        "Cl": float(-moment[0] / (qdyn * s_ref * b_ref)),
        "Cm": float(moment[1] / (qdyn * s_ref * c_ref)),
        "Cn": float(-moment[2] / (qdyn * s_ref * b_ref)),
        "cl_section": cl_section,
        "strip_y": lat.strip_y,
    }
