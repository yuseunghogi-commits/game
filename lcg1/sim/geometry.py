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
