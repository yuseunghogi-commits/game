"""Aerodynamic derivatives of the LCG-1 wing (work order section 5.3).

Backends
--------
``asb``      AeroSandbox ``VortexLatticeMethod`` (preferred when installed).
``builtin``  :mod:`sim.vlm_builtin` — documented fallback, always available.

Both backends analyse the *flat* (symmetric-section) twisted wing.  Section
camber is superposed analytically because the lattice converges very slowly on
the small zero-lift moment of a reflexed section:

    dCL0 = -CL_alpha * alpha_L0            (uniform incidence shift)
    dCm0 = cm_c4_section - Cm_alpha * alpha_L0

All moment coefficients are about the ARP (origin of the body axes), reference
lengths: MAC for Cm, span for Cl / Cn.  Control derivatives are returned
inviscid; the viscous effectiveness factor from the YAML is applied by
:class:`AeroModel`.

Pod (fuselage) effect: destabilising Cm_alpha increment from the
Gilruth/Multhopp correlation (see :func:`pod_cm_alpha`) — an estimate that must
be confirmed by a CG-sweep glide test.

Yaw due to differential elevon (C_n_delta_a) is always taken from the built-in
lattice: the AeroSandbox lattice deflects the surface geometrically and its
induced yawing moment for a deflected surface is two to three times what
lifting-line theory and the built-in lattice give (see sim/checks.py and
results/s16_adverse_yaw).

Axes of the lateral derivatives: the lattice works on the flat wing, which
needs the angle of attack ``alpha - alpha_L0`` to carry the lift the cambered
wing carries at ``alpha``.  Its body axes are therefore pitched nose-up by
``-alpha_L0`` relative to the aircraft's body axes at the same lift.  The
rolling / yawing moments and the roll / yaw rates are rotated by that angle
once (:func:`to_body_axes`) so that every derivative used by the models is in
aircraft body axes.  The raw lattice values stay available as
``AeroModel.lat_raw``.

Tip fins, pod and the launch hardware (hook pocket, tail bumper) are added analytically (:func:`appendages`).
"""
from __future__ import annotations

import json
import warnings
from dataclasses import dataclass

import numpy as np

from . import vlm_builtin
from .config import CACHE_DIR, config_hash
from . import launch as launchlib
from .geometry import WingGeom, fin_geometry, wing_geometry

_FD_ALPHA = np.radians(4.0)
_FD_DELTA = np.radians(5.0)
_FD_BETA = np.radians(4.0)
_FD_RATE_HAT = 0.05  # non-dimensional rate used for the rate derivatives


def have_asb() -> bool:
    try:
        import aerosandbox  # noqa: F401
        return True
    except Exception:
        return False


def _planform(cfg: dict) -> vlm_builtin.Planform:
    wg = wing_geometry(cfg)
    el = cfg["wing"]["elevon"]
    return vlm_builtin.Planform(
        span=wg.span, c_root=wg.c_root, c_tip=wg.c_tip, sweep_c4=wg.sweep_c4,
        twist_tip=-wg.washout, eta_in=float(el["eta_in"]), eta_out=float(el["eta_out"]),
        hinge_xc=float(el["hinge_xc"]),
    )


# ---------------------------------------------------------------------------
# backend runners: f(alpha, beta, p, q, r, de_left, de_right) -> coefficient dict
# rates are non-dimensional: p_hat = p b / 2V, q_hat = q c / 2V, r_hat = r b / 2V
# ---------------------------------------------------------------------------
def _runner_builtin(cfg: dict):
    pf = _planform(cfg)
    v = cfg["aero"]["vlm"]
    lat = vlm_builtin.build_lattice(pf, n_span=int(v["n_span"]), n_chord=int(v["n_chord"]))

    def run(alpha=0.0, beta=0.0, p_hat=0.0, q_hat=0.0, r_hat=0.0, de_left=0.0, de_right=0.0):
        vel = 1.0
        res = vlm_builtin.solve(
            lat, alpha=alpha, beta=beta, p=p_hat * 2 * vel / pf.span, q=q_hat * 2 * vel / pf.mac,
            r=r_hat * 2 * vel / pf.span, de_left=de_left, de_right=de_right, velocity=vel)
        return res

    return run


def _runner_asb(cfg: dict):
    import aerosandbox as asb
    import aerosandbox.numpy as anp

    pf = _planform(cfg)
    v = cfg["aero"]["vlm"]
    half = pf.span / 2
    sym = asb.Airfoil("naca0010")
    n_chord = int(v["n_chord"])
    # sections per semi-span segment so the total matches n_span
    sub = max(1, int(round(int(v["n_span"]) / 4)))

    def airplane(de_left, de_right):
        def xsec(y, defl_deg):
            c = float(pf.chord(y))
            af = sym if defl_deg == 0 else sym.add_control_surface(deflection=defl_deg, hinge_point_x=pf.hinge_xc)
            return asb.WingXSec(xyz_le=[float(pf.x_le(y)), y, 0.0], chord=c,
                                twist=float(np.degrees(pf.twist_tip) * abs(y) / half), airfoil=af)
        e = 1e-3
        dl, dr = float(np.degrees(de_left)), float(np.degrees(de_right))
        yi, yo = pf.eta_in * half, pf.eta_out * half
        stations = [(-half, 0.0), (-yo - e, 0.0), (-yo + e, dl), (-yi - e, dl), (-yi + e, 0.0), (0.0, 0.0),
                    (yi - e, 0.0), (yi + e, dr), (yo - e, dr), (yo + e, 0.0), (half, 0.0)]
        wing = asb.Wing(name="wing", symmetric=False, xsecs=[xsec(y, d) for y, d in stations])
        return asb.Airplane(name="lcg1", xyz_ref=[0.0, 0.0, 0.0], wings=[wing],
                            s_ref=pf.area, c_ref=pf.mac, b_ref=pf.span)

    def run(alpha=0.0, beta=0.0, p_hat=0.0, q_hat=0.0, r_hat=0.0, de_left=0.0, de_right=0.0):
        vel = 20.0
        op = asb.OperatingPoint(velocity=vel, alpha=float(np.degrees(alpha)), beta=float(np.degrees(beta)),
                                p=p_hat * 2 * vel / pf.span, q=q_hat * 2 * vel / pf.mac, r=r_hat * 2 * vel / pf.span)
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            vlm = asb.VortexLatticeMethod(airplane=airplane(de_left, de_right), op_point=op,
                                          spanwise_resolution=sub, chordwise_resolution=n_chord,
                                          chordwise_spacing_function=anp.linspace)
            res = vlm.run()
        return {k: float(res[k]) for k in ("CL", "CD", "CY", "Cl", "Cm", "Cn")}

    return run


def resolve_backend(cfg: dict, backend: str | None = None) -> str:
    backend = backend or cfg["aero"]["vlm"].get("backend", "auto")
    if backend == "auto":
        return "asb" if have_asb() else "builtin"
    if backend == "asb" and not have_asb():
        raise RuntimeError("backend 'asb' requested but AeroSandbox is not installed")
    return backend


def pod_cm_alpha(cfg: dict) -> float:
    """Destabilising pitching-moment slope of the pod [1/rad], about any point.

    Gilruth & White / Multhopp correlation as tabulated in Perkins & Hage:
    ``Cm_alpha = K_f * w_f^2 * L_f / (S * c)`` with K_f a function of the
    position of the wing root quarter chord along the body.  The table values
    are quoted from memory of the textbook (TODO-VERIFY, see docs/open_items.md);
    the result is an estimate with roughly +-50 % uncertainty.
    """
    wg = wing_geometry(cfg)
    pod = cfg["pod"]
    length = float(pod["nose_x"]) - float(pod["tail_x"])
    width = float(pod["width"])
    pos = (float(pod["nose_x"]) - float(wg.x_c4(0.0))) / length
    table_pos = np.array([0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7])
    table_k = np.array([0.115, 0.172, 0.344, 0.487, 0.688, 0.888, 1.146])
    k_f = float(np.interp(pos, table_pos, table_k))
    return k_f * width**2 * length / (wg.area * wg.mac)


def _aero_cache_key(cfg: dict, backend: str) -> str:
    sub = {k: cfg["wing"][k] for k in ("span_m", "mean_chord_m", "taper_ratio", "sweep_c4_deg", "washout_deg")}
    sub["elevon"] = {k: cfg["wing"]["elevon"][k] for k in ("eta_in", "eta_out", "hinge_xc")}
    sub["vlm"] = {k: cfg["aero"]["vlm"][k] for k in ("n_span", "n_chord")}
    sub["backend"] = backend
    sub["schema"] = 5
    return config_hash(sub)


def lattice_derivatives(cfg: dict, backend: str | None = None, use_cache: bool = True) -> dict:
    """Inviscid flat-wing derivatives at alpha = 0 and their variation with alpha.

    Returns a dict of plain floats (JSON-serialisable).  Lateral derivatives
    that depend on lift (Cl_beta, Cn_beta, Cn_p, Cl_r, Cn_r, Cn_da, CY_beta)
    are given as ``value = k0 + k1 * CL_flat`` where CL_flat is the lattice lift
    coefficient, evaluated at two angles of attack.
    """
    backend = resolve_backend(cfg, backend)
    key = _aero_cache_key(cfg, backend)
    cache_file = CACHE_DIR / "aero" / f"{key}.json"
    if use_cache and cache_file.exists():
        return json.loads(cache_file.read_text())

    run = _runner_asb(cfg) if backend == "asb" else _runner_builtin(cfg)
    a0, a1 = 0.0, _FD_ALPHA
    base0, base1 = run(alpha=a0), run(alpha=a1)
    out: dict = {"backend": backend}
    out["CL0_twist"] = base0["CL"]
    out["Cm0_twist"] = base0["Cm"]
    out["CLa"] = (base1["CL"] - base0["CL"]) / (a1 - a0)
    out["Cma"] = (base1["Cm"] - base0["Cm"]) / (a1 - a0)
    # induced drag polar of the twisted flat wing: CD = c0 + c1 CL + c2 CL^2
    # (three-point fit; the linear term is the twist/lift coupling)
    base2 = run(alpha=2 * a1)
    cls = np.array([base0["CL"], base1["CL"], base2["CL"]])
    cds = np.array([base0["CD"], base1["CD"], base2["CD"]])
    c2, c1, c0 = np.polyfit(cls, cds, 2)
    out["cdi_c0"], out["cdi_c1"], out["k_induced"] = float(c0), float(c1), float(c2)

    def two_point(fn):
        """Evaluate fn at both alphas and return (k0, k1) of value = k0 + k1*CL."""
        v0, v1 = fn(a0, base0), fn(a1, base1)
        k1 = (v1 - v0) / (base1["CL"] - base0["CL"])
        return v0 - k1 * base0["CL"], k1

    def d_beta(name):
        def fn(a, base):
            return (run(alpha=a, beta=_FD_BETA)[name] - base[name]) / _FD_BETA
        return fn

    def d_rate(name, which):
        def fn(a, base):
            return (run(alpha=a, **{which: _FD_RATE_HAT})[name] - base[name]) / _FD_RATE_HAT
        return fn

    # symmetric control (both surfaces trailing-edge down)
    e0 = run(alpha=a0, de_left=_FD_DELTA, de_right=_FD_DELTA)
    out["CLde"] = (e0["CL"] - base0["CL"]) / _FD_DELTA
    out["Cmde"] = (e0["Cm"] - base0["Cm"]) / _FD_DELTA
    # antisymmetric control: positive = roll right = left surface down, right up
    def d_ail(name):
        def fn(a, base):
            return (run(alpha=a, de_left=_FD_DELTA, de_right=-_FD_DELTA)[name] - base[name]) / _FD_DELTA
        return fn

    for label, fn in (
        ("CYb", d_beta("CY")), ("Clb", d_beta("Cl")), ("Cnb", d_beta("Cn")),
        ("Clp", d_rate("Cl", "p_hat")), ("Cnp", d_rate("Cn", "p_hat")), ("CYp", d_rate("CY", "p_hat")),
        ("CLq", d_rate("CL", "q_hat")), ("Cmq", d_rate("Cm", "q_hat")),
        ("Clr", d_rate("Cl", "r_hat")), ("Cnr", d_rate("Cn", "r_hat")), ("CYr", d_rate("CY", "r_hat")),
        ("Clda", d_ail("Cl")), ("Cnda", d_ail("Cn")),
    ):
        k0, k1 = two_point(fn)
        out[label + "_k0"], out[label + "_k1"] = float(k0), float(k1)
    if backend != "builtin":
        # C_n_delta_a from the built-in lattice (see module docstring)
        brun = _runner_builtin(cfg)
        vals = []
        for a in (a0, a1):
            base = brun(alpha=a)
            vals.append((base["CL"], (brun(alpha=a, de_left=_FD_DELTA, de_right=-_FD_DELTA)["Cn"] - base["Cn"]) / _FD_DELTA))
        k1 = (vals[1][1] - vals[0][1]) / (vals[1][0] - vals[0][0])
        out["Cnda_k0_backend"], out["Cnda_k1_backend"] = out["Cnda_k0"], out["Cnda_k1"]
        out["Cnda_k0"], out["Cnda_k1"] = vals[0][1] - k1 * vals[0][0], k1
    out = {k: (float(v) if not isinstance(v, str) else v) for k, v in out.items()}
    if use_cache:
        cache_file.parent.mkdir(parents=True, exist_ok=True)
        cache_file.write_text(json.dumps(out, indent=1))
    return out


@dataclass
class AeroModel:
    """Linear aerodynamic model about the ARP with viscous corrections."""

    wing: WingGeom
    lat: dict
    alpha_l0: float
    cm_section: float
    eta_ctl: float
    cd0: float
    cm_alpha_pod: float
    cl_max_trimmed: float
    oswald_e: float
    extra: dict  # appendage increments (tip fins, pod, launch hardware), see appendages()
    lat_raw: dict = None  # lattice derivatives in the lattice's own axes

    # ---- longitudinal -----------------------------------------------------
    @property
    def CLa(self) -> float:
        return self.lat["CLa"]

    @property
    def CL0(self) -> float:
        return self.lat["CL0_twist"] - self.lat["CLa"] * self.alpha_l0

    @property
    def Cma_wing(self) -> float:
        return self.lat["Cma"]

    @property
    def Cma(self) -> float:
        """Cm_alpha about the ARP including the pod."""
        return self.lat["Cma"] + self.cm_alpha_pod

    @property
    def Cm0(self) -> float:
        return self.lat["Cm0_twist"] - self.lat["Cma"] * self.alpha_l0 + self.cm_section + self.extra.get("Cm0", 0.0)

    @property
    def cd0_total(self) -> float:
        """Zero-lift drag including the launch hardware and the tip fins."""
        return self.cd0 + self.extra.get("CD0", 0.0)

    @property
    def CLde(self) -> float:
        return self.eta_ctl * self.lat["CLde"]

    @property
    def Cmde(self) -> float:
        return self.eta_ctl * self.lat["Cmde"]

    @property
    def x_np(self) -> float:
        """Neutral point, body x [m] (forward positive) relative to the ARP."""
        return self.Cma / self.CLa * self.wing.mac

    @property
    def x_np_wing(self) -> float:
        return self.Cma_wing / self.CLa * self.wing.mac

    def static_margin(self, x_cg: float) -> float:
        return (x_cg - self.x_np) / self.wing.mac

    def CL(self, alpha: float, de: float = 0.0) -> float:
        return self.CL0 + self.CLa * alpha + self.CLde * de

    def Cm_arp(self, alpha: float, de: float = 0.0) -> float:
        return self.Cm0 + self.Cma * alpha + self.Cmde * de

    def CD(self, cl: float) -> float:
        """Drag polar: profile drag + induced drag with the YAML Oswald factor.

        The lattice's own induced-drag fit (``k_induced``, ``cdi_c*``) is kept
        in the derivative table for reference; a coarse lattice is optimistic
        (span efficiency > 1), so performance numbers use the YAML estimate.
        """
        return self.cd0_total + cl**2 / (np.pi * self.wing.aspect_ratio * self.oswald_e)

    # ---- lateral / directional (functions of CL) -----------------------------
    def lateral(self, name: str, cl: float = 0.0) -> float:
        val = self.lat[name + "_k0"] + self.lat[name + "_k1"] * cl
        if name in ("Clda", "Cnda"):
            val *= self.eta_ctl
        return val + self.extra.get(name, 0.0)

    def as_table(self, cl: float) -> dict:
        names = ("CYb", "Clb", "Cnb", "Clp", "Cnp", "CYp", "CLq", "Cmq", "Clr", "Cnr", "CYr", "Clda", "Cnda")
        out = {"CL0": self.CL0, "CLa": self.CLa, "Cm0": self.Cm0, "Cma": self.Cma, "Cma_wing": self.Cma_wing,
               "CLde": self.CLde, "Cmde": self.Cmde, "x_np_m": self.x_np, "x_np_wing_m": self.x_np_wing}
        out.update({n: self.lateral(n, cl) for n in names})
        return out


def to_body_axes(lat: dict, delta: float) -> dict:
    """Rotate the lateral-directional derivatives from the lattice's body axes to
    aircraft body axes pitched nose-DOWN by ``delta`` [rad] relative to them.

    Moments:  Cl_B = Cl_L cos + Cn_L sin,  Cn_B = Cn_L cos - Cl_L sin
    Rates:    p_L = p_B cos - r_B sin,     r_L = r_B cos + p_B sin
    Applied to the k0 and k1 parts alike (the map is linear)."""
    c, s = np.cos(delta), np.sin(delta)
    u = np.array([[c, s], [-s, c]])        # moments lattice -> body
    t = np.array([[c, -s], [s, c]])        # rates body -> lattice
    out = dict(lat)
    for k in ("_k0", "_k1"):
        for inp in ("b", "da"):
            v = u @ np.array([lat["Cl" + inp + k], lat["Cn" + inp + k]])
            out["Cl" + inp + k], out["Cn" + inp + k] = float(v[0]), float(v[1])
        d = u @ np.array([[lat["Clp" + k], lat["Clr" + k]], [lat["Cnp" + k], lat["Cnr" + k]]]) @ t
        out["Clp" + k], out["Clr" + k], out["Cnp" + k], out["Cnr" + k] = (float(d[0, 0]), float(d[0, 1]), float(d[1, 0]), float(d[1, 1]))
        y = np.array([lat["CYp" + k], lat["CYr" + k]]) @ t
        out["CYp" + k], out["CYr" + k] = float(y[0]), float(y[1])
    return out


def aero_model(cfg: dict, backend: str | None = None, use_cache: bool = True) -> AeroModel:
    af = cfg["wing"]["airfoil"]
    raw = lattice_derivatives(cfg, backend, use_cache)
    alpha_l0 = np.radians(float(af["alpha_l0_deg"]))
    return AeroModel(
        wing=wing_geometry(cfg),
        lat=to_body_axes(raw, -alpha_l0),
        lat_raw=raw,
        alpha_l0=alpha_l0,
        cm_section=float(af["cm_c4"]),
        eta_ctl=float(cfg["wing"]["elevon"]["effectiveness"]),
        cd0=float(cfg["aero"]["cd0"]),
        cm_alpha_pod=pod_cm_alpha(cfg),
        cl_max_trimmed=float(cfg["aero"]["cl_max_trimmed"]),
        oswald_e=float(cfg["aero"]["oswald_e"]),
        extra=appendages(cfg),
    )


def appendages(cfg: dict) -> dict:
    """Analytic increments of the tip fins, the pod and the launch hardware.

    All moments about the ARP, reference lengths as in the lattice.  For a fin
    of area S_f and lift slope a_f at body position (x_f, +-y_f, z_f):

        CY_beta = -2 a_f S_f / S * k_sw
        Cn_beta = -CY_beta_fin * (-x_f) / b           (fin behind the ARP: stabilising)
        Cl_beta =  -CY_beta_fin * z_f / b ... i.e. Cl = -(z_f / b) CY   (fin above the ARP: z_f < 0 -> negative)
        rate terms from the local sideslip r x_f / V and -p z_f / V.

    The pod is destabilising in yaw: Cn_beta = -K_N S_side L / (S b)
    (fuselage correlation, K_N per degree, EST) and adds a small side force.
    Hook pocket, tail bumper and fins add profile drag; drag acting below /
    above the ARP shifts Cm0.
    """
    wg = wing_geometry(cfg)
    s_ref, b, c = wg.area, wg.span, wg.mac
    a = cfg["aero"]
    out = {k: 0.0 for k in ("CYb", "Cnb", "Clb", "CYr", "Cnr", "Clr", "CYp", "Cnp", "Clp", "CD0", "Cm0")}
    fin = fin_geometry(cfg)
    if fin.area > 0:
        f = cfg["tip_fins"]
        cyb = -2.0 * fin.lift_slope * fin.area / s_ref * float(f["sidewash_factor"])
        cnb = cyb * fin.x_c4 / b          # x_f < 0 -> positive
        clb = -cyb * fin.z_centroid / b   # fin centroid above the wing plane (z < 0) -> negative
        out["CYb"] += cyb
        out["Cnb"] += cnb
        out["Clb"] += clb
        for name, base in (("CY", cyb), ("Cn", cnb), ("Cl", clb)):
            out[name + "r"] += base * 2.0 * fin.x_c4 / b
            out[name + "p"] += -base * 2.0 * fin.z_centroid / b
        cd_fin = 2.0 * float(f["cd_profile"]) * fin.area / s_ref
        out["CD0"] += cd_fin
        out["Cm0"] += -cd_fin * fin.z_centroid / c
        out["fin_Cnb"], out["fin_CYb"], out["fin_lift_slope"], out["fin_area_each"] = cnb, cyb, fin.lift_slope, fin.area
    pod = cfg["pod"]
    length = float(pod["nose_x"]) - float(pod["tail_x"])
    side = length * float(pod["height"]) * float(a["pod_side_area_factor"])
    out["pod_Cnb"] = -float(a["pod_cn_beta_k"]) * np.degrees(1.0) * side * length / (s_ref * b)
    out["pod_CYb"] = -2.0 * 0.75 * float(pod["width"]) * float(pod["height"]) / s_ref  # slender body, hexagonal section
    out["Cnb"] += out["pod_Cnb"]
    out["CYb"] += out["pod_CYb"]
    gd = launchlib.launch_drag(cfg)
    out["launch_CD0"] = gd["cd_area"] / s_ref
    out["CD0"] += out["launch_CD0"]
    out["Cm0"] += -out["launch_CD0"] * float(gd["pos"][2]) / c
    return out


def clean_cl_max(cfg: dict, de: float = 0.0) -> dict:
    """Wing maximum lift by the critical-section method (built-in lattice).

    The wing is taken as stalled when the most heavily loaded section reaches
    ``section_margin * cl_max`` of the airfoil.  ``de`` is a symmetric elevon
    deflection [rad, trailing edge down positive] whose viscous effectiveness
    is applied here.  Returns CL_max, the angle of attack and the critical
    spanwise station.
    """
    pf = _planform(cfg)
    v = cfg["aero"]["vlm"]
    lat = vlm_builtin.build_lattice(pf, n_span=int(v["n_span"]), n_chord=int(v["n_chord"]))
    af = cfg["wing"]["airfoil"]
    a_l0 = np.radians(float(af["alpha_l0_deg"]))
    eta = float(cfg["wing"]["elevon"]["effectiveness"])
    # simple-sweep correction: the section works on the velocity component
    # normal to the quarter-chord line, so its usable streamwise cl_max is
    # reduced by cos(sweep) (conservative, DATCOM-style).
    limit = float(af["cl_max"]) * float(cfg["wing"]["stall"]["section_margin"]) * np.cos(pf.sweep_c4)
    d = eta * de
    r0 = vlm_builtin.solve(lat, alpha=0.0, incidence_offset=-a_l0, de_left=d, de_right=d)
    r1 = vlm_builtin.solve(lat, alpha=_FD_ALPHA, incidence_offset=-a_l0, de_left=d, de_right=d)
    slope = (r1["cl_section"] - r0["cl_section"]) / _FD_ALPHA
    with np.errstate(divide="ignore"):
        alpha_crit = (limit - r0["cl_section"]) / slope
    j = int(np.argmin(alpha_crit))
    alpha_s = float(alpha_crit[j])
    cl_max = r0["CL"] + (r1["CL"] - r0["CL"]) / _FD_ALPHA * alpha_s
    return {"CL_max": float(cl_max), "alpha_stall": alpha_s,
            "eta_critical": float(abs(r0["strip_y"][j]) / (pf.span / 2))}


# ---------------------------------------------------------------------------
# Batch coefficient model for the 6-DOF simulation
# ---------------------------------------------------------------------------
LATERAL_NAMES = ("CYb", "Clb", "Cnb", "Clp", "Cnp", "CYp", "Clr", "Cnr", "CYr", "Clda", "Cnda")
SCALABLE = ("CLa", "CLde", "Cmde", "Cmq", "CLq") + LATERAL_NAMES


class AeroBatch:
    """Aerodynamic coefficients for N simultaneous runs.

    Linear derivatives from :class:`AeroModel` (lattice at two angles of attack
    -> lift-dependent lateral derivatives ``k0 + k1 CL``), plus:

    * stall limiting: beyond the stall angle of the critical-section method the
      lift follows ``CL_stall (1 - drop * tanh((alpha - alpha_s) / 4 deg))`` and
      separation drag is added; the stall angle and C_Lmax depend on the
      symmetric elevon deflection (up-elevon lowers C_Lmax);
    * profile drag of deflected elevons (``aero.elevon_profile_drag_k``) and the
      yawing moment of its left/right difference;
    * per-run multipliers on every derivative, shifts of C_m0, neutral point,
      C_D0 and C_Lmax (Monte Carlo, S12).

    Post-stall behaviour (roll damping loss, pitch break) is NOT modelled; the
    model is meant for flight below the stall with a realistic lift limit.
    Moments are about the ARP in body axes; CL / CD are in wind axes."""

    def __init__(self, cfg: dict, n: int, scales: dict | None = None, cm0_shift=None, xnp_shift=None,
                 cd0_scale=None, clmax_scale=None, model: AeroModel | None = None):
        m = model or aero_model(cfg)
        self.model, self.n = m, n
        scales = scales or {}
        one = np.ones(n)

        def sc(name):
            return np.asarray(scales.get(name, one), dtype=float) * one

        self.S, self.b, self.c = m.wing.area, m.wing.span, m.wing.mac
        self.CL0 = m.CL0 * one
        self.CLa = m.CLa * sc("CLa")
        self.CLde = m.CLde * sc("CLde")
        self.CLq = (m.lat["CLq_k0"] + m.lat["CLq_k1"] * 0.4) * sc("CLq")
        self.Cm0 = m.Cm0 * one + (0.0 if cm0_shift is None else np.asarray(cm0_shift, dtype=float))
        dx = np.zeros(n) if xnp_shift is None else np.asarray(xnp_shift, dtype=float)
        self.Cma = (m.Cma / m.CLa + dx / self.c) * self.CLa  # neutral point kept when CLa is scaled, then shifted
        self.Cmde = m.Cmde * sc("Cmde")
        self.Cmq = (m.lat["Cmq_k0"] + m.lat["Cmq_k1"] * 0.4) * sc("Cmq")
        self.cd0 = m.cd0_total * (one if cd0_scale is None else np.asarray(cd0_scale, dtype=float))
        self.k_ind = 1.0 / (np.pi * m.wing.aspect_ratio * m.oswald_e)
        self.k0, self.k1 = {}, {}
        for name in LATERAL_NAMES:
            ctl = m.eta_ctl if name in ("Clda", "Cnda") else 1.0
            s = sc(name)
            self.k0[name] = (ctl * m.lat[name + "_k0"] + m.extra.get(name, 0.0)) * s
            self.k1[name] = ctl * m.lat[name + "_k1"] * s
        # stall data from the critical-section method at two symmetric elevon angles
        de1 = np.radians(-10.0)
        s0, s1 = clean_cl_max(cfg, 0.0), clean_cl_max(cfg, de1)
        f = float(cfg["aero"].get("cl_max_clean_factor", 1.0)) * (one if clmax_scale is None else np.asarray(clmax_scale, dtype=float))
        self.clmax0 = s0["CL_max"] * f
        self.dclmax_dde = (s1["CL_max"] - s0["CL_max"]) / de1 * f
        self.drop = float(cfg["aero"]["post_stall_cl_drop"])
        self.width = np.radians(4.0)
        # elevon profile drag
        el = cfg["wing"]["elevon"]
        eta = np.linspace(float(el["eta_in"]), float(el["eta_out"]), 21)
        chord = m.wing.chord(eta)
        self.flap_area_frac = float(np.trapezoid(chord, eta) * m.wing.span / 2 / m.wing.area)  # one side
        self.flap_y = float(np.trapezoid(chord * eta, eta) / np.trapezoid(chord, eta) * m.wing.span / 2)
        self.k_flap = float(cfg["aero"]["elevon_profile_drag_k"])
        self.rho = float(cfg["constants"]["rho_air"])

    def lateral(self, name, cl):
        return self.k0[name] + self.k1[name] * cl

    def lift(self, alpha, de, q_hat=0.0):
        """Lift coefficient with stall limiting; also returns the stall excess [rad] (>0 when stalled)."""
        cl_lin = self.CL0 + self.CLa * alpha + self.CLde * de
        cl_max = np.maximum(self.clmax0 + self.dclmax_dde * de, 0.2)
        excess = (cl_lin - cl_max) / self.CLa  # angle of attack beyond the stall
        t = np.tanh(np.maximum(excess, 0.0) / self.width)
        cl = np.where(excess > 0.0, cl_max * (1.0 - self.drop * t), cl_lin)
        # negative stall (mirror image, same magnitude limit)
        neg = (-cl_lin - 0.8 * cl_max) / self.CLa
        cl = np.where(neg > 0.0, -0.8 * cl_max * (1.0 - self.drop * np.tanh(np.maximum(neg, 0.0) / self.width)), cl)
        return cl + self.CLq * q_hat, np.maximum(excess, neg)

    def coefficients(self, alpha, beta, p_hat, q_hat, r_hat, de_left, de_right):
        de, da = 0.5 * (de_left + de_right), 0.5 * (de_left - de_right)
        cl, excess = self.lift(alpha, de, q_hat)
        ex = np.maximum(excess, 0.0)
        dcd_l = self.k_flap * de_left**2 * self.flap_area_frac
        dcd_r = self.k_flap * de_right**2 * self.flap_area_frac
        cd = self.cd0 + self.k_ind * cl**2 + dcd_l + dcd_r + 2.0 * np.sin(ex) ** 2 + 0.04 * np.tanh(ex / self.width)
        cm = self.Cm0 + self.Cma * alpha + self.Cmde * de + self.Cmq * q_hat
        lat = self.lateral
        cy = lat("CYb", cl) * beta + lat("CYp", cl) * p_hat + lat("CYr", cl) * r_hat
        c_l = lat("Clb", cl) * beta + lat("Clp", cl) * p_hat + lat("Clr", cl) * r_hat + lat("Clda", cl) * da
        c_n = (lat("Cnb", cl) * beta + lat("Cnp", cl) * p_hat + lat("Cnr", cl) * r_hat + lat("Cnda", cl) * da
               + (dcd_r - dcd_l) * self.flap_y / self.b)
        return cl, cd, cy, c_l, cm, c_n, excess
