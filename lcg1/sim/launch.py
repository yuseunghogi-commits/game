"""Launch and landing hardware (Gate-2 decision A): bungee launch and belly
landing on grass.  There is no wheeled gear.

Everything is derived from the ``launch_landing`` block of the YAML:

* the belly line: replaceable skid plate, tail bumper under the motor mount,
  nose point, and the lowest outboard points (tip-fin bottoms or wing tips);
* mass items (skid plate from its size and density) and the drag area of the
  hook pocket;
* the belly-landing protection checks of Gate-2 item 6: roll angle before a
  fin touches, pitch attitude before the folded propeller touches, nozzle
  clearance, every liquid item above the skid surface, hook not proud of it;
* CALC helpers: tip-fin split above/below the wing (tip-strike rule), tail
  bumper depth (tail-strike rule), hook station;
* the sliding ground-contact set for the 6-DOF model and the bungee model.

Geometry convention: body axes x forward, y right, z down, origin at the ARP.
The skid running surface is the plane z = ``z_skid``.
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np

from .geometry import fin_geometry, wing_geometry


def enabled(cfg: dict) -> bool:
    return bool(cfg.get("launch_landing", {}).get("enabled", False))


def z_belly(cfg: dict) -> float:
    """Body z of the pod's outer belly."""
    pod = cfg["pod"]
    return float(pod["z_centre"]) + 0.5 * float(pod["height"])


def z_skid(cfg: dict) -> float:
    """Body z of the skid running surface (belly + plate thickness)."""
    return z_belly(cfg) + float(cfg["launch_landing"]["skid"]["thickness_m"])


def prop_points(cfg: dict) -> dict:
    """Lowest points of the propeller: spinning disc, and folded blades trailing aft."""
    p = cfg["propulsion"]
    t = np.array(p["thrust_pos_m"], dtype=float)
    radius = 0.5 * float(p["prop"]["diameter_m"])
    out = {"disc_bottom": t + np.array([0.0, 0.0, radius])}
    if p["prop"].get("folding", False):
        out["folded_low"] = t + np.array([-radius, 0.0, float(p["prop"]["folded_radius_m"])])
    return out


@dataclass
class BellyGeom:
    z_skid: float
    half_width: float
    skid_front: np.ndarray
    skid_rear: np.ndarray
    tail: np.ndarray       # tail bumper tip
    nose: np.ndarray
    tip_right: np.ndarray  # lowest outboard point on the right side (fin bottom, or the wing tip without fins)
    hook: np.ndarray

    @property
    def tip_left(self) -> np.ndarray:
        return self.tip_right * np.array([1.0, -1.0, 1.0])

    @property
    def contacts(self) -> np.ndarray:
        """(8,3): skid front R/L, skid rear R/L, tail bumper, nose, tip right, tip left."""
        w = np.array([0.0, self.half_width, 0.0])
        return np.vstack([self.skid_front + w, self.skid_front - w, self.skid_rear + w, self.skid_rear - w,
                          self.tail, self.nose, self.tip_right, self.tip_left])

    names = ("skid_front_right", "skid_front_left", "skid_rear_right", "skid_rear_left", "tail_bumper", "nose",
             "tip_right", "tip_left")


def belly_geometry(cfg: dict) -> BellyGeom:
    ll = cfg["launch_landing"]
    zs = z_skid(cfg)
    sk = ll["skid"]
    fin = fin_geometry(cfg)
    wing = wing_geometry(cfg)
    if fin.area > 0:
        tip = np.array([fin.x_trailing_edge, fin.y, fin.z_bottom])
    else:
        tip = wing.station(1.0, 1.0, +1, 0.0)
    return BellyGeom(
        z_skid=zs, half_width=0.5 * float(sk["width_m"]),
        skid_front=np.array([float(sk["x_front_m"]), 0.0, zs]), skid_rear=np.array([float(sk["x_rear_m"]), 0.0, zs]),
        tail=np.array([float(ll["tail_bumper"]["x_m"]), 0.0, zs + float(ll["tail_bumper"]["drop_below_skid_m"])]),
        nose=np.array([float(ll["nose_point"]["x_m"]), 0.0, zs - float(ll["nose_point"]["rise_m"])]),
        tip_right=tip, hook=np.array([float(ll["hook"]["x_m"]), 0.0, z_belly(cfg)]))


# ---------------------------------------------------------------------------
# mass and drag
# ---------------------------------------------------------------------------
def skid_items(cfg: dict) -> list[tuple[str, float, np.ndarray]]:
    """Mass items (name, mass [kg], position) of the replaceable skid plate and the tail bumper."""
    if not enabled(cfg):
        return []
    ll = cfg["launch_landing"]
    sk = ll["skid"]
    geo = belly_geometry(cfg)
    length = float(sk["x_front_m"]) - float(sk["x_rear_m"])
    plate = length * float(sk["width_m"]) * float(sk["thickness_m"]) * float(sk["density"])
    mid = 0.5 * (geo.skid_front + geo.skid_rear)
    return [("skid.plate", plate, mid), ("skid.fasteners", float(sk["fastener_mass_kg"]), mid),
            ("skid.tail_bumper", float(ll["tail_bumper"]["mass_kg"]), geo.tail - np.array([0.0, 0.0, 0.01]))]


def launch_drag(cfg: dict) -> dict:
    """Drag area [m^2] of the hook pocket and the tail bumper, and where it acts."""
    if not enabled(cfg):
        return {"cd_area": 0.0, "pos": np.zeros(3)}
    ll = cfg["launch_landing"]
    geo = belly_geometry(cfg)
    parts = [(float(ll["hook"]["cd_area_m2"]), geo.hook), (float(ll["tail_bumper"]["cd_area_m2"]), geo.tail)]
    area = sum(a for a, _ in parts)
    return {"cd_area": float(area), "pos": sum(a * p for a, p in parts) / area if area > 0 else np.zeros(3)}


# ---------------------------------------------------------------------------
# CALC helpers
# ---------------------------------------------------------------------------
def solve_fin_split(cfg: dict) -> float:
    """Share of the tip-fin height above the wing plane such that, lying on the
    skid, the aircraft can roll ``rules.tip_strike_roll_min_deg`` before a fin
    touches the ground (rounded up to 0.01)."""
    ll = cfg["launch_landing"]
    fin = fin_geometry(cfg)
    if fin.area <= 0:
        return float(cfg["tip_fins"]["fraction_above"])
    lever = fin.y - 0.5 * float(ll["skid"]["width_m"])
    z_allow = z_skid(cfg) - lever * np.tan(np.radians(float(ll["rules"]["tip_strike_roll_min_deg"])))
    frac = 1.0 - max(z_allow, 0.0) / fin.height
    return float(min(1.0, np.ceil(frac * 100.0 - 1e-9) / 100.0))


def solve_tail_bumper(cfg: dict) -> float:
    """Depth of the tail bumper below the skid surface such that the folded
    propeller stays clear of the ground up to ``rules.tail_strike_pitch_min_deg``
    nose-up with the bumper on the ground (rounded up to 1 mm, never negative)."""
    ll = cfg["launch_landing"]
    pp = prop_points(cfg)
    low = pp.get("folded_low", pp["disc_bottom"])
    xb = float(ll["tail_bumper"]["x_m"])
    need = low[2] + (xb - low[0]) * np.tan(np.radians(float(ll["rules"]["tail_strike_pitch_min_deg"])))
    return float(max(0.0, np.ceil((need - z_skid(cfg)) * 1e3 - 1e-9) / 1e3))


# ---------------------------------------------------------------------------
# protection checks (Gate-2 item 6)
# ---------------------------------------------------------------------------
def protection_checks(cfg: dict, mm, alpha_stall: float | None = None) -> dict:
    """Belly-landing protection: what touches the ground first.

    ``mm``: MassModel (for the positions of the liquid-carrying items)."""
    ll, rules = cfg["launch_landing"], cfg["launch_landing"]["rules"]
    geo = belly_geometry(cfg)
    zs = geo.z_skid
    lever = abs(geo.tip_right[1]) - geo.half_width
    roll_tip = np.degrees(np.arctan2(zs - geo.tip_right[2], lever))
    wing = wing_geometry(cfg)
    roll_wing_tip = np.degrees(np.arctan2(zs, wing.span / 2 - geo.half_width))
    pp = prop_points(cfg)
    low = pp.get("folded_low", pp["disc_bottom"])
    pitch_prop = np.degrees(np.arctan2(geo.tail[2] - low[2], geo.tail[0] - low[0]))
    # pitch attitude at which the tail bumper touches with the rear end of the skid on the ground
    pitch_bumper = np.degrees(np.arctan2(geo.tail[2] - zs, geo.skid_rear[0] - geo.tail[0]))
    # nozzles: lowest point of the right nozzle
    nz = cfg["spray"]["nozzle"]
    comp = next((c for c in cfg["mass"]["components"] if c["name"] == "spray_nozzles"), None)
    nozzle = wing.station(float(nz["eta"]), float(comp["wing_station"]["xc"]) if comp else 0.6, +1,
                          float(comp["wing_station"].get("z", 0.0)) if comp else 0.0)
    nozzle = nozzle + np.array([0.0, 0.0, float(nz["body_below_mount_m"])])
    nozzle_level = zs - nozzle[2]
    # height of the nozzle above the ground when the aircraft has rolled until the tip touches
    phi = np.radians(roll_tip)
    nozzle_at_tip_strike = (zs - nozzle[2]) * np.cos(phi) - (abs(nozzle[1]) - geo.half_width) * np.sin(phi)
    # liquid-carrying items: bottom of every loop unit, cell, line and spray item vs the skid surface
    items = mm.items(0.0, 0.0, 1.0)
    liquid = [(i.name, float(i.pos[2])) for i in items if i.liquid or i.group in ("cells_tubing", "spray_hardware")]
    extent = {"roll_loop": 0.5 * float(cfg["roll_loop"]["syringe"]["bore_m"]),
              "pitch_loop": 0.5 * float(cfg["pitch_loop"]["syringe"]["bore_m"])}
    lowest_name, lowest_z = None, -np.inf
    for name, z in liquid:
        if "nozzle" in name:
            continue                       # external by design, checked above
        half = extent.get(name.split(".")[0], 0.0) if ".syringe" in name else 0.0
        if name == "spray_water":
            half = 0.5 * float(cfg["spray"]["bag"]["size_m"][2])
        if z + half > lowest_z:
            lowest_name, lowest_z = name, z + half
    floor = z_belly(cfg) - float(cfg["pod"]["wall_m"])
    out = {
        "z_skid_m": float(zs), "roll_to_tip_strike_deg": float(roll_tip), "roll_to_bare_wing_tip_deg": float(roll_wing_tip),
        "pitch_to_prop_strike_deg": float(pitch_prop), "pitch_to_bumper_contact_deg": float(pitch_bumper),
        "prop_low_point": "folded blades" if "folded_low" in pp else "propeller disc (fixed propeller)",
        "prop_disc_below_skid_m": float(pp["disc_bottom"][2] - zs),
        "nozzle_above_ground_level_m": float(nozzle_level), "nozzle_above_ground_at_tip_strike_m": float(nozzle_at_tip_strike),
        "lowest_liquid_item": lowest_name, "lowest_liquid_above_skid_m": float(zs - lowest_z),
        "lowest_liquid_above_floor_m": float(floor - lowest_z),
        "hook_above_skid_m": float(zs - geo.hook[2]),
        "tail_bumper_below_skid_m": float(geo.tail[2] - zs),
    }
    if alpha_stall is not None:
        out["alpha_stall_deg"] = float(np.degrees(alpha_stall))
    out["checks"] = {
        "tip_strike_roll": bool(roll_tip >= float(rules["tip_strike_roll_min_deg"]) - 1e-6),
        "prop_protected_in_pitch": bool(pitch_prop >= float(rules["tail_strike_pitch_min_deg"]) - 1e-6),
        "folding_propeller": bool("folded_low" in pp),
        "nozzle_clear": bool(min(nozzle_level, nozzle_at_tip_strike) >= float(rules["nozzle_clearance_min_m"])),
        "liquid_above_skid": bool(out["lowest_liquid_above_floor_m"] >= float(rules["liquid_above_floor_min_m"]) - 1e-9),
        "hook_not_proud": bool(geo.hook[2] <= zs + 1e-9),
    }
    if alpha_stall is not None:
        out["checks"]["prop_rule_covers_stall_attitude"] = bool(
            float(rules["tail_strike_pitch_min_deg"]) >= np.degrees(alpha_stall) + float(rules["attitude_margin_deg"]) - 1e-6)
    out["pass"] = bool(all(out["checks"].values()))
    return out


# ---------------------------------------------------------------------------
# ground contact set and bungee for the 6-DOF model
# ---------------------------------------------------------------------------
def ground_model(cfg: dict, mass_kg: float, surface: str):
    """Sliding contact points of the belly line (see :class:`sim.dynamics.Ground`)."""
    from .dynamics import Ground

    ll = cfg["launch_landing"]
    geo = belly_geometry(cfg)
    grav = float(cfg["constants"]["g"])
    ct = ll["contact"]
    k_tot = mass_kg * grav / float(ct["static_deflection_m"])
    zeta = float(ct["damping_ratio"])
    # the four skid corners share the weight; bumper, nose and tips are stiffer single points
    k = np.array([k_tot / 4] * 4 + [k_tot / 2, k_tot / 2, k_tot / 4, k_tot / 4])
    c = 2.0 * zeta * np.sqrt(k * mass_kg / 4.0)
    mu = float(ll["skid_friction"][surface])
    mu_pts = np.full(len(k), mu)
    mu_pts[6:] = mu * float(ct["tip_friction_factor"])   # a fin or wing tip digging into grass drags more than the smooth skid
    return Ground(points=geo.contacts, k=k, c=c, mu=mu_pts)


class Bungee:
    """Elastic launch line between a ground anchor and the hook.

    Linear rubber: tension = stiffness x stretch, where stretch = distance from
    the anchor to the hook minus the slack length (unstretched rubber + line).
    The ring leaves the open hook when the line goes slack; from then on the
    force is zero.  All arrays are per run (N,)."""

    def __init__(self, anchor, slack_length, stiffness, hook_pos):
        self.anchor = np.asarray(anchor, dtype=float)            # (N,3) earth axes
        self.slack = np.asarray(slack_length, dtype=float)       # (N,)
        self.k = np.asarray(stiffness, dtype=float)              # (N,)
        self.hook = np.asarray(hook_pos, dtype=float)            # (3,) body axes
        n = self.slack.shape[0]
        self.released = np.zeros(n, dtype=bool)
        self.t_release = np.full(n, np.nan)
        self.tension = np.zeros(n)
        self.tension_max = np.zeros(n)
        self.angle = np.zeros(n)                                 # line angle below the body x axis [rad]
        self.work = np.zeros(n)

    def force(self, pos, r, t: float):
        """Body-axis force (N,3) at the hook for position ``pos`` (N,3) and rotation matrices ``r`` (N,3,3)."""
        hook_e = pos + np.einsum("nij,j->ni", r, self.hook)
        d = self.anchor - hook_e
        dist = np.linalg.norm(d, axis=1)
        stretch = dist - self.slack
        slack_now = (stretch <= 0.0) & ~self.released
        self.t_release = np.where(slack_now, t, self.t_release)
        self.released |= slack_now
        tension = np.where(self.released, 0.0, self.k * np.maximum(stretch, 0.0))
        f_e = tension[:, None] * d / np.maximum(dist, 1e-6)[:, None]
        f_b = np.einsum("nji,nj->ni", r, f_e)
        self.tension = tension
        self.tension_max = np.maximum(self.tension_max, tension)
        self.angle = np.where(tension > 0, np.arctan2(f_b[:, 2], f_b[:, 0]), self.angle)
        return f_b
