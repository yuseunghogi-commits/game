"""Landing gear (Gate-1 decision 3): tricycle with a steerable nose wheel and a
tail bumper under the pusher propeller.

Everything is derived from the ``landing_gear`` block of the YAML:

* contact points (body axes) of the two main wheels, the nose wheel and the
  tail bumper;
* mass items (wires from length x linear density, wheels, steering servo,
  mounts) for the mass model;
* drag area and its line of action for the aerodynamic model;
* the layout checks: propeller clearance, tip-back, nose-wheel load share,
  overturn angle, tip-fin clearance.

Geometry convention: with all three wheels on level ground the wing chord plane
is pitched nose-up by ``ground_incidence_deg``.  A body point (x, z) lies
``h = (z_g - z) cos(theta) + (x - x_m) sin(theta)`` above the ground, where
(x_m, z_g) is the main-wheel contact point.
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np


@dataclass
class GearGeom:
    enabled: bool
    ground_incidence: float  # rad
    main: np.ndarray  # (2,3) right, left contact points
    nose: np.ndarray  # (3,)
    bumper: np.ndarray  # (3,) tip of the tail bumper
    prop_tip: np.ndarray  # (3,) lowest point of the propeller disc
    k_main: float  # N/m per wheel
    k_nose: float
    c_main: float  # N s/m per wheel
    c_nose: float

    @property
    def contacts(self) -> np.ndarray:
        """(4,3): right main, left main, nose, bumper."""
        return np.vstack([self.main, self.nose[None, :], self.bumper[None, :]])

    def height(self, point, theta: float) -> float:
        """Height of a body point above level ground at pitch attitude ``theta``
        while the main wheels are on the ground (wings level)."""
        xm, zm = self.main[0, 0], self.main[0, 2]
        return (zm - point[2]) * np.cos(theta) + (point[0] - xm) * np.sin(theta)

    @property
    def bumper_attitude(self) -> float:
        """Pitch attitude at which the tail bumper touches (main wheels on the ground)."""
        return float(np.arctan2(self.main[0, 2] - self.bumper[2], self.main[0, 0] - self.bumper[0]))


def _prop_tip(cfg: dict) -> np.ndarray:
    p = cfg["propulsion"]
    t = np.array(p["thrust_pos_m"], dtype=float)
    return t + np.array([0.0, 0.0, 0.5 * float(p["prop"]["diameter_m"])])


def gear_geometry(cfg: dict, mass_kg: float | None = None) -> GearGeom:
    g = cfg["landing_gear"]
    th = np.radians(float(g["ground_incidence_deg"]))
    xm, zm, half = float(g["main"]["x_m"]), float(g["main"]["z_m"]), 0.5 * float(g["main"]["track_m"])
    xn = float(g["nose"]["x_m"])
    zn = zm + (xn - xm) * np.tan(th)
    tip = _prop_tip(cfg)
    bump = np.array([float(g["bumper"]["x_m"]), 0.0, tip[2] + float(g["bumper"]["below_prop_tip_m"])])
    m = float(mass_kg) if mass_kg else float(cfg["limits"]["mass_cap_kg"])
    grav = float(cfg["constants"]["g"])
    defl = float(g["stiffness_static_deflection_m"])
    zeta = float(g["damping_ratio"])
    k_main = 0.45 * m * grav / defl
    k_nose = 0.25 * m * grav / defl  # stiffer than its static share: carries braking / landing loads
    return GearGeom(
        enabled=bool(g.get("enabled", True)), ground_incidence=th,
        main=np.array([[xm, half, zm], [xm, -half, zm]]), nose=np.array([xn, 0.0, zn]), bumper=bump, prop_tip=tip,
        k_main=k_main, k_nose=k_nose, c_main=2 * zeta * np.sqrt(k_main * 0.45 * m), c_nose=2 * zeta * np.sqrt(k_nose * 0.25 * m))


def _legs(cfg: dict) -> dict:
    """Wire runs outside the pod: (length, diameter, mid-point) per leg."""
    g, pod = cfg["landing_gear"], cfg["pod"]
    geo = gear_geometry(cfg)
    z_belly = float(pod["z_centre"]) + 0.5 * float(pod["height"])
    half_pod = 0.5 * float(pod["width"])
    out = {}
    rm = 0.5 * float(g["main"]["wheel_diameter_m"])
    for tag, cp in (("main_right", geo.main[0]), ("main_left", geo.main[1])):
        axle = cp - np.array([0.0, 0.0, rm])
        top = np.array([cp[0], np.sign(cp[1]) * half_pod, z_belly])
        out[tag] = {"length": float(np.linalg.norm(axle - top)), "d": float(g["main"]["wire_diameter_m"]),
                    "mid": 0.5 * (axle + top), "axle": axle, "extra": float(g["main"]["wire_extra_length_m"])}
    rn = 0.5 * float(g["nose"]["wheel_diameter_m"])
    axle = geo.nose - np.array([0.0, 0.0, rn])
    top = np.array([geo.nose[0], 0.0, z_belly])
    out["nose"] = {"length": float(np.linalg.norm(axle - top)), "d": float(g["nose"]["wire_diameter_m"]),
                   "mid": 0.5 * (axle + top), "axle": axle, "extra": float(g["nose"]["wire_extra_length_m"])}
    return out


def gear_items(cfg: dict) -> list[tuple[str, float, np.ndarray]]:
    """Mass items (name, mass [kg], position) of the landing gear."""
    g = cfg["landing_gear"]
    if not g.get("enabled", True):
        return []
    rho = float(g["wire_density"])
    legs = _legs(cfg)
    geo = gear_geometry(cfg)
    z_belly = float(cfg["pod"]["z_centre"]) + 0.5 * float(cfg["pod"]["height"])
    items = []
    for tag, leg in legs.items():
        lin = rho * np.pi / 4 * leg["d"] ** 2
        items.append((f"gear.{tag}_wire", lin * (leg["length"] + leg["extra"]), leg["mid"]))
        wheel = float(g["nose"]["wheel_mass_kg"]) if tag == "nose" else float(g["main"]["wheel_mass_each_kg"])
        items.append((f"gear.{tag}_wheel", wheel, leg["axle"]))
    nose_top = np.array([geo.nose[0], 0.0, z_belly])
    items.append(("gear.steering_servo", float(g["nose"]["steering_servo_mass_kg"]) + float(g["nose"]["steering_linkage_mass_kg"]),
                  nose_top + np.array([-0.03, 0.0, -0.02])))
    items.append(("gear.tail_bumper", float(g["bumper"]["mass_kg"]), 0.5 * (geo.bumper + np.array([geo.bumper[0], 0.0, z_belly]))))
    mount = float(g["mount_mass_kg"])
    items.append(("gear.mounts_main", 0.6 * mount, np.array([geo.main[0, 0], 0.0, z_belly])))
    items.append(("gear.mounts_nose", 0.4 * mount, nose_top))
    return items


def gear_mass(cfg: dict) -> float:
    return float(sum(m for _, m, _ in gear_items(cfg)))


def gear_drag(cfg: dict) -> dict:
    """Drag area [m^2] of the gear and the body-axis point where it acts."""
    g = cfg["landing_gear"]
    if not g.get("enabled", True):
        return {"cd_area": 0.0, "pos": np.zeros(3)}
    parts = []
    for tag, leg in _legs(cfg).items():
        parts.append((float(g["wire_cd"]) * leg["d"] * leg["length"], leg["mid"]))
        key = "nose" if tag == "nose" else "main"
        parts.append((float(g["wheel_cd"]) * float(g[key]["wheel_diameter_m"]) * float(g[key]["wheel_width_m"]), leg["axle"]))
    area = sum(a for a, _ in parts)
    pos = sum(a * p for a, p in parts) / area
    return {"cd_area": float(area), "pos": pos}


def layout_checks(cfg: dict, cg_aft: np.ndarray, cg_fwd: np.ndarray, mass_kg: float, fin_bottom: np.ndarray | None = None) -> dict:
    """Static layout checks of the tricycle gear.

    ``cg_aft`` / ``cg_fwd``: aft-most and forward-most CG positions (body axes).
    ``fin_bottom``: lowest trailing point of the right tip fin, if fitted.
    """
    g = cfg["landing_gear"]
    geo = gear_geometry(cfg, mass_kg)
    th_g, th_b = geo.ground_incidence, geo.bumper_attitude
    xm, zm = geo.main[0, 0], geo.main[0, 2]

    def ahead(cg, theta):  # horizontal distance of the CG ahead of the main contact
        return (cg[0] - xm) * np.cos(theta) + (cg[2] - zm) * np.sin(theta)

    def cg_height(cg, theta):
        return (zm - cg[2]) * np.cos(theta) + (cg[0] - xm) * np.sin(theta)

    wheelbase = (geo.nose[0] - xm) / np.cos(th_g)
    nose_frac = [ahead(cg, th_g) / wheelbase for cg in (cg_aft, cg_fwd)]
    tipback = np.degrees(np.arctan2(ahead(cg_aft, 0.0), cg_height(cg_aft, 0.0)))  # attitude at which the CG is over the mains
    half = 0.5 * float(g["main"]["track_m"])
    # overturn: distance from the CG ground projection to the nose-wheel / main-wheel line
    d_nose = wheelbase - ahead(cg_fwd, th_g)
    side = half * d_nose / np.hypot(half, wheelbase)
    overturn = np.degrees(np.arctan2(cg_height(cg_fwd, th_g), side))
    out = {
        "ground_incidence_deg": float(np.degrees(th_g)), "bumper_attitude_deg": float(np.degrees(th_b)),
        "prop_clearance_static_m": float(geo.height(geo.prop_tip, th_g)),
        "prop_clearance_at_bumper_m": float(geo.height(geo.prop_tip, th_b)),
        "tipback_angle_deg": float(tipback), "tipback_margin_deg": float(tipback - np.degrees(th_b)),
        "nose_load_fraction_aft_cg": float(nose_frac[0]), "nose_load_fraction_fwd_cg": float(nose_frac[1]),
        "wheelbase_m": float(wheelbase), "overturn_angle_deg": float(overturn),
        "cg_height_m": float(cg_height(cg_aft, th_g)), "gear_mass_kg": gear_mass(cfg),
        "main_contact_below_belly_m": float(zm - (cfg["pod"]["z_centre"] + 0.5 * cfg["pod"]["height"])),
    }
    lo, hi = (float(v) for v in g["nose_load_fraction_range"])
    out["checks"] = {
        "prop_clearance_static": bool(out["prop_clearance_static_m"] >= float(g["prop_clearance_static_min_m"])),
        "prop_clear_at_bumper": bool(out["prop_clearance_at_bumper_m"] > 0.0),
        "rotation_attitude": bool(np.degrees(th_b) >= float(g["rotation_attitude_deg"]) - 1e-6),
        "tipback": bool(out["tipback_margin_deg"] >= float(g["tipback_margin_deg"]) - 1e-6),
        "nose_load": bool(lo <= min(nose_frac) and max(nose_frac) <= hi),
        "overturn": bool(overturn <= float(g["overturn_angle_max_deg"])),
    }
    if fin_bottom is not None:
        clr_static = geo.height(fin_bottom, th_g)
        clr_rot = geo.height(fin_bottom, th_b)
        lever = abs(fin_bottom[1]) - half
        out.update({"fin_clearance_static_m": float(clr_static), "fin_clearance_at_bumper_m": float(clr_rot),
                    "roll_to_fin_strike_static_deg": float(np.degrees(np.arctan2(clr_static, lever))),
                    "roll_to_fin_strike_at_bumper_deg": float(np.degrees(np.arctan2(clr_rot, lever)))})
        out["checks"]["fin_clearance"] = bool(clr_rot > 0.03)
    out["pass"] = bool(all(out["checks"].values()))
    return out


def solve_layout(cfg: dict, cg_aft: np.ndarray) -> dict:
    """CALC values of the gear block: main-wheel station and height.

    * height: the tail bumper must not touch before ``rotation_attitude_deg``;
    * station: at that attitude the aft-most CG is still ahead of the main
      wheels by ``tipback_margin_deg``.
    Solved by fixed-point iteration (the two conditions are coupled)."""
    g = cfg["landing_gear"]
    th = np.radians(float(g["rotation_attitude_deg"]))
    th_tb = th + np.radians(float(g["tipback_margin_deg"]))
    tip = _prop_tip(cfg)
    zb = tip[2] + float(g["bumper"]["below_prop_tip_m"])
    xb = float(g["bumper"]["x_m"])
    xm = float(g["main"]["x_m"])
    for _ in range(20):
        zm = zb + (xm - xb) * np.tan(th)
        xm = cg_aft[0] - (zm - cg_aft[2]) * np.tan(th_tb)
    xm = np.floor(float(xm) * 1e3) / 1e3  # round aft (keeps the tip-back margin)
    return {"main_x_m": float(xm), "main_z_m": float(np.ceil((zb + (xm - xb) * np.tan(th)) * 1e3) / 1e3)}
