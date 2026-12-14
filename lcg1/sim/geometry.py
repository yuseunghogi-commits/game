"""Wing planform geometry derived from the YAML.

Body axes (work order ground rule 5): x forward, y right, z down, origin at the
wing aerodynamic reference point (ARP).  The ARP is defined here as the
quarter-chord point of the mean aerodynamic chord, projected onto the plane of
symmetry, in the wing chord plane (z = 0).
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np


@dataclass(frozen=True)
class WingGeom:
    span: float
    mean_chord: float
    taper: float
    sweep_c4: float  # rad
    washout: float  # rad, positive = tip leading edge down

    @property
    def c_root(self) -> float:
        return 2.0 * self.mean_chord / (1.0 + self.taper)

    @property
    def c_tip(self) -> float:
        return self.c_root * self.taper

    @property
    def area(self) -> float:
        return self.span * self.mean_chord

    @property
    def aspect_ratio(self) -> float:
        return self.span**2 / self.area

    @property
    def mac(self) -> float:
        lam = self.taper
        return (2.0 / 3.0) * self.c_root * (1 + lam + lam**2) / (1 + lam)

    @property
    def y_mac(self) -> float:
        lam = self.taper
        return self.span / 6.0 * (1 + 2 * lam) / (1 + lam)

    def chord(self, eta):
        """Local chord at semi-span fraction ``eta`` (0 root .. 1 tip)."""
        return self.c_root + (self.c_tip - self.c_root) * np.abs(eta)

    def x_c4(self, eta):
        """Body-x of the local quarter-chord point (forward positive)."""
        y = np.abs(eta) * self.span / 2
        return (self.y_mac - y) * np.tan(self.sweep_c4)

    def station(self, eta: float, xc: float, side: int = 1, z: float = 0.0) -> np.ndarray:
        """Body-axis position of a point at semi-span fraction ``eta`` and
        chord fraction ``xc`` (0 = leading edge) on the right (+1) or left (-1) wing."""
        c = self.chord(eta)
        x = self.x_c4(eta) + (0.25 - xc) * c
        return np.array([x, side * abs(eta) * self.span / 2, z])

    @property
    def x_root_le(self) -> float:
        return float(self.x_c4(0.0) + 0.25 * self.c_root)

    @property
    def x_root_te(self) -> float:
        return float(self.x_c4(0.0) - 0.75 * self.c_root)


def wing_geometry(cfg: dict) -> WingGeom:
    w = cfg["wing"]
    return WingGeom(
        span=float(w["span_m"]),
        mean_chord=float(w["mean_chord_m"]),
        taper=float(w["taper_ratio"]),
        sweep_c4=np.radians(float(w["sweep_c4_deg"])),
        washout=np.radians(float(w["washout_deg"])),
    )


@dataclass(frozen=True)
class FinGeom:
    """One tip fin (the other is mirrored).  Flat plate crossed by the wing tip."""

    height: float
    c_root: float  # chord at the wing plane
    c_tip: float  # chord at the upper and lower ends
    fraction_above: float
    x_c4: float  # body x of the fin mean quarter chord
    y: float  # body y of the right fin
    ar_factor: float

    @property
    def area(self) -> float:
        return self.height * 0.5 * (self.c_root + self.c_tip)

    @property
    def mean_chord(self) -> float:
        return 0.5 * (self.c_root + self.c_tip)

    @property
    def aspect_ratio(self) -> float:
        """Effective aspect ratio (geometric x end-plate factor)."""
        return self.ar_factor * self.height**2 / self.area if self.area > 0 else 0.0

    @property
    def z_centroid(self) -> float:
        """Body z of the area centroid (z down: negative = above the wing plane)."""
        return -(self.fraction_above - 0.5) * self.height

    @property
    def z_bottom(self) -> float:
        return (1.0 - self.fraction_above) * self.height

    @property
    def x_centroid(self) -> float:
        return self.x_c4 - 0.20 * self.mean_chord

    @property
    def x_trailing_edge(self) -> float:
        return self.x_c4 - 0.75 * self.c_root

    @property
    def lift_slope(self) -> float:
        """Helmbold lift-curve slope of the fin [1/rad], referred to the fin area."""
        ar = self.aspect_ratio
        return 2.0 * np.pi * ar / (2.0 + np.sqrt(4.0 + ar**2)) if ar > 0 else 0.0


def fin_geometry(cfg: dict) -> FinGeom:
    f = cfg["tip_fins"]
    wing = wing_geometry(cfg)
    x_tip = float(wing.station(1.0, float(f["xc_on_tip"]))[0])
    return FinGeom(height=float(f["height_m"]), c_root=float(f["root_chord_m"]), c_tip=float(f["tip_chord_m"]),
                   fraction_above=float(f["fraction_above"]), x_c4=x_tip, y=wing.span / 2.0,
                   ar_factor=float(f["endplate_ar_factor"]))
