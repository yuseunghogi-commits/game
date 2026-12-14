"""Variable mass model (work order section 5.1).

State
-----
``x_r`` in [-1, 1]  roll piston  (+1 = right wing cell full  -> CG moves right)
``x_p`` in [-1, 1]  pitch piston (+1 = nose cell full        -> CG moves forward)
``f_s`` in [0, 1]   spray fill, fraction of ``spray.tank_max_m3``

Returns total mass, CG vector and the full inertia tensor about the CG, in body
axes (x forward, y right, z down, origin at the ARP).

Everything is a list of point masses with an optional intrinsic inertia, so the
bookkeeping is transparent and every gram can be traced to a YAML key.
"""
from __future__ import annotations

from dataclasses import dataclass, field

import numpy as np

from . import launch as launchlib
from .geometry import WingGeom, fin_geometry, wing_geometry


@dataclass
class Item:
    name: str
    group: str
    mass: float
    pos: np.ndarray
    inertia: np.ndarray | None = None  # intrinsic inertia about the item's own centroid
    liquid: bool = False
    loop: str | None = None


@dataclass
class MassProps:
    mass: float
    cg: np.ndarray
    inertia: np.ndarray  # 3x3 about the CG, body axes
    items: list[Item] = field(repr=False, default_factory=list)

    def group_masses(self) -> dict[str, float]:
        out: dict[str, float] = {}
        for it in self.items:
            out[it.group] = out.get(it.group, 0.0) + it.mass
        return out


def _box_inertia(mass: float, size) -> np.ndarray:
    lx, ly, lz = size
    return mass / 12.0 * np.diag([ly**2 + lz**2, lx**2 + lz**2, lx**2 + ly**2])


class LoopGeometry:
    """Geometry and liquid bookkeeping of one closed twin-syringe loop."""

    def __init__(self, cfg: dict, key: str, wing: WingGeom):
        self.key = key
        self.c = cfg[key]
        self.rho = float(cfg["constants"]["rho_liquid"])
        c = self.c
        self.v_c = float(c["displaced_volume_m3"])
        self.bore = float(c["syringe"]["bore_m"])
        self.area = np.pi / 4.0 * self.bore**2
        self.stroke = self.v_c / self.area
        self.dead = float(c["syringe"]["dead_volume_m3"])
        self.residual = float(c["cells"]["residual_volume_m3"])
        self.unit_pos = np.array(c["unit"]["pos_m"], dtype=float)
        axis = np.array(c["unit"]["axis"], dtype=float)
        self.axis = axis / np.linalg.norm(axis)
        self.face_offset = float(c["unit"]["piston_face_offset_m"])
        self.full_offset = np.array(c["unit"]["full_syringe_offset_m"], dtype=float)
        self.carriage_mass = float(c["unit"]["carriage_mass_kg"])
        # dry mass of the unit = structure (barrels, carriage, guide, frame) + the servo class of the loop
        self.servo_mass = float(cfg["servo_classes"][c["servo"]["class"]]["mass_kg"])
        self.dry_mass = float(c["unit"]["structure_mass_kg"]) + self.servo_mass
        if key == "roll_loop":
            eta = float(c["cells"]["arm_frac"])
            xc = float(c["cells"]["xc"])
            z = float(c["cells"]["z"])
            # "plus" cell is the one that is full at x = +1
            self.cell_plus = wing.station(eta, xc, +1, z)
            self.cell_minus = wing.station(eta, xc, -1, z)
            self.arm = eta * wing.span / 2.0
        else:
            self.cell_plus = np.array(c["cells"]["nose_pos_m"], dtype=float)
            self.cell_minus = np.array(c["cells"]["tail_pos_m"], dtype=float)
            self.arm = 0.5 * abs(self.cell_plus[0] - self.cell_minus[0])
        ln = c["lines"]
        allow = float(ln["length_allowance_m"])
        if ln.get("routing", "direct") == "along_spar" and key == "roll_loop":
            self.line_len_plus = self.line_len_minus = self.arm / np.cos(wing.sweep_c4) + allow
        else:  # straight run from the unit to the cell
            self.line_len_plus = float(np.linalg.norm(self.cell_plus - self.unit_pos)) + allow
            self.line_len_minus = float(np.linalg.norm(self.cell_minus - self.unit_pos)) + allow
        self.line_id = float(ln["id_m"])
        self.line_od = self.line_id + 2.0 * float(ln["wall_m"])
        self.line_area = np.pi / 4.0 * self.line_id**2
        self.tube_mass_per_m = np.pi / 4.0 * (self.line_od**2 - self.line_id**2) * float(ln["tube_density"])
        # wall compliance of one line [m^3/Pa]: dV/dp = V D / (E t) (thin-walled tube)
        self.line_compliance = tuple(self.line_area * L * self.line_id / (float(ln["tube_modulus_Pa"]) * float(ln["wall_m"]))
                                     for L in (self.line_len_plus, self.line_len_minus))
        self.cell_compliance = float(c["cells"]["compliance_m3_per_Pa"])
        self.half_volume = self.v_c + self.residual + self.dead  # liquid in one cell + its syringe (constant when bled and tight)

    # -- liquid volumes -----------------------------------------------------
    def volumes(self, x: float) -> dict[str, float]:
        """Liquid volume in every compartment of the loop [m^3].

        The two half-loops (plus cell + its syringe, minus cell + its syringe)
        are hydraulically separate; each conserves its own volume.
        """
        x = float(np.clip(x, -1.0, 1.0))
        half = 0.5 * self.v_c
        return {
            "cell_plus": half * (1 + x) + self.residual,
            "cell_minus": half * (1 - x) + self.residual,
            # the syringe feeding the plus cell is EMPTY when the plus cell is full
            "syringe_plus": half * (1 - x) + self.dead,
            "syringe_minus": half * (1 + x) + self.dead,
            "line_plus": self.line_area * self.line_len_plus,
            "line_minus": self.line_area * self.line_len_minus,
        }

    def total_liquid_volume(self) -> float:
        return sum(self.volumes(0.0).values())

    # -- mass items -----------------------------------------------------------
    def items(self, x: float) -> list[Item]:
        x = float(np.clip(x, -1.0, 1.0))
        vol = self.volumes(x)
        rho, key = self.rho, self.key
        liquid_group = "roll_liquid" if key == "roll_loop" else "pitch_liquid"
        dry_group = "roll_unit_dry" if key == "roll_loop" else "pitch_unit_dry"
        out: list[Item] = []
        s = x * self.stroke / 2.0  # carriage displacement along the unit axis
        # fixed part of the unit and the moving carriage
        out.append(Item(f"{key}.unit_fixed", dry_group, self.dry_mass - self.carriage_mass, self.unit_pos))
        out.append(Item(f"{key}.carriage", dry_group, self.carriage_mass, self.unit_pos + self.axis * s))
        # syringe liquid columns.  Syringe "minus" is the one that is FULL at
        # x = +1 (it has drawn the liquid out of the minus cell): piston face at
        # u_a = -offset/2 + s with its outlet behind it; the other is mirrored.
        l_dead = self.dead / self.area
        u_a = -self.face_offset / 2.0 + s
        u_out_a = -self.face_offset / 2.0 - self.stroke / 2.0 - l_dead
        u_b = self.face_offset / 2.0 + s
        u_out_b = self.face_offset / 2.0 + self.stroke / 2.0 + l_dead
        out.append(Item(f"{key}.syringe_minus_liquid", liquid_group, rho * vol["syringe_minus"],
                        self.unit_pos + self.axis * 0.5 * (u_a + u_out_a) + self.full_offset, liquid=True, loop=key))
        out.append(Item(f"{key}.syringe_plus_liquid", liquid_group, rho * vol["syringe_plus"],
                        self.unit_pos + self.axis * 0.5 * (u_b + u_out_b) - self.full_offset, liquid=True, loop=key))
        # cells (dry + liquid)
        dry_cell = float(self.c["cells"]["dry_mass_each_kg"])
        for tag, pos in (("plus", self.cell_plus), ("minus", self.cell_minus)):
            out.append(Item(f"{key}.cell_{tag}_dry", "cells_tubing", dry_cell, pos))
            out.append(Item(f"{key}.cell_{tag}_liquid", liquid_group, rho * vol[f"cell_{tag}"], pos, liquid=True, loop=key))
        # lines: tube wall + liquid fill, spread along the straight run
        for tag, pos, length in (("plus", self.cell_plus, self.line_len_plus),
                                 ("minus", self.cell_minus, self.line_len_minus)):
            n = 5
            for k in range(n):
                frac = (k + 0.5) / n
                p = self.unit_pos + frac * (pos - self.unit_pos)
                out.append(Item(f"{key}.line_{tag}_tube", "cells_tubing", self.tube_mass_per_m * length / n, p))
                out.append(Item(f"{key}.line_{tag}_liquid", "line_fill_liquid", rho * vol[f"line_{tag}"] / n, p,
                                liquid=True, loop=key))
        return out

    def parasitic_moment(self) -> np.ndarray:
        """First mass moment [kg m] added at x = +1 by everything except the cells."""
        def moment(x):
            its = [i for i in self.items(x) if ".cell_" not in i.name]
            return sum(i.mass * i.pos for i in its)
        return moment(1.0) - moment(0.0)

    def cell_moment(self) -> np.ndarray:
        """First mass moment [kg m] added at x = +1 by the two cells alone."""
        def moment(x):
            its = [i for i in self.items(x) if ".cell_" in i.name]
            return sum(i.mass * i.pos for i in its)
        return moment(1.0) - moment(0.0)


class MassModel:
    def __init__(self, cfg: dict):
        self.cfg = cfg
        self.wing = wing_geometry(cfg)
        self.rho_liquid = float(cfg["constants"]["rho_liquid"])
        self.roll = LoopGeometry(cfg, "roll_loop", self.wing)
        self.pitch = LoopGeometry(cfg, "pitch_loop", self.wing)
        self.spray_max = float(cfg["spray"]["tank_max_m3"])
        self.bag_pos = np.array(cfg["spray"]["bag"]["pos_m"], dtype=float)
        self.bag_size = np.array(cfg["spray"]["bag"]["size_m"], dtype=float)
        self._static = self._static_items()

    # -- static (state independent) items ------------------------------------
    def _static_items(self) -> list[Item]:
        cfg, wing = self.cfg, self.wing
        out: list[Item] = []
        for comp in cfg["mass"]["components"]:
            name, group = comp["name"], comp["group"]
            if comp.get("distributed") == "wing":
                out.extend(self._wing_structure(name, group, float(cfg["wing"]["structure_mass_kg"])))
                continue
            if comp.get("distributed") == "pod":
                out.extend(self._pod_structure(name, group, float(cfg["pod"]["structure_mass_kg"])))
                continue
            if comp.get("distributed") == "skid":
                out.extend(Item(n, group, m, np.asarray(pos, dtype=float)) for n, m, pos in launchlib.skid_items(cfg))
                continue
            if comp.get("distributed") == "fins":
                out.extend(self._tip_fins(name, group))
                continue
            mass = float(comp["mass_kg"])
            if comp.get("at") == "balance_station":
                pos = np.array(comp.get("offset_m", [0.0, 0.0, 0.0]), dtype=float)
                pos[0] += float(cfg["mass"]["cg_target"]["balance_x_m"])
                inertia = _box_inertia(mass, comp["size_m"]) if "size_m" in comp else None
                out.append(Item(name, group, mass, pos, inertia))
            elif "wing_station" in comp:
                ws = comp["wing_station"]
                sides = (+1, -1) if comp.get("mirror") else (+1,)
                for side in sides:
                    pos = wing.station(float(ws["eta"]), float(ws["xc"]), side, float(ws.get("z", 0.0)))
                    out.append(Item(name, group, mass / len(sides), pos))
            elif comp.get("at") == "spray_bag":
                out.append(Item(name, group, mass, self.bag_pos.copy()))
            elif comp.get("at") == "thrust_line":  # motor and propeller sit on the thrust line
                pos = np.array(cfg["propulsion"]["thrust_pos_m"], dtype=float) + np.array(comp.get("offset_m", [0, 0, 0]), dtype=float)
                out.append(Item(name, group, mass, pos))
            elif comp.get("at") in ("bungee_hook", "roll_unit", "pitch_unit"):
                base = {"bungee_hook": lambda: launchlib.belly_geometry(cfg).hook,
                        "roll_unit": lambda: np.array(cfg["roll_loop"]["unit"]["pos_m"], dtype=float),
                        "pitch_unit": lambda: np.array(cfg["pitch_loop"]["unit"]["pos_m"], dtype=float)}[comp["at"]]()
                out.append(Item(name, group, mass, base + np.array(comp.get("offset_m", [0, 0, 0]), dtype=float)))
            else:
                inertia = _box_inertia(mass, comp["size_m"]) if "size_m" in comp else None
                out.append(Item(name, group, mass, np.array(comp["pos_m"], dtype=float), inertia))
        return out

    def _wing_structure(self, name: str, group: str, mass: float) -> list[Item]:
        """Wing structural mass in spanwise strips, weight ~ chord^2."""
        wing = self.wing
        n = 12
        etas = (np.arange(n) + 0.5) / n
        w = wing.chord(etas) ** 2
        w = w / w.sum() / 2.0
        xc = float(self.cfg["wing"]["structure_xc"])
        items = []
        for eta, wi in zip(etas, w):
            for side in (+1, -1):
                c = float(wing.chord(eta))
                strip = mass * wi
                inertia = _box_inertia(strip, (0.6 * c, wing.span / 2 / n, 0.05 * c))
                items.append(Item(name, group, strip, wing.station(float(eta), xc, side), inertia))
        return items

    def _tip_fins(self, name: str, group: str) -> list[Item]:
        f = self.cfg["tip_fins"]
        fin = fin_geometry(self.cfg)
        if fin.area <= 0:
            return []
        mass = fin.area * float(f["areal_density_kg_m2"]) + float(f["mount_mass_each_kg"])
        inertia = _box_inertia(mass, (fin.mean_chord, 0.003, fin.height))
        return [Item(name, group, mass, np.array([fin.x_centroid, side * fin.y, fin.z_centroid]), inertia) for side in (+1, -1)]

    def _pod_structure(self, name: str, group: str, mass: float) -> list[Item]:
        pod = self.cfg["pod"]
        n = 8
        xs = np.linspace(pod["nose_x"], pod["tail_x"], 2 * n + 1)[1::2]
        seg = abs(pod["nose_x"] - pod["tail_x"]) / n
        inertia = _box_inertia(mass / n, (seg, pod["width"], pod["height"]))
        return [Item(name, group, mass / n, np.array([x, 0.0, pod["z_centre"]]), inertia) for x in xs]

    # -- state dependent ----------------------------------------------------
    def items(self, x_r: float = 0.0, x_p: float = 0.0, f_s: float = 1.0,
              spray_pos_error=(0.0, 0.0, 0.0)) -> list[Item]:
        f_s = float(np.clip(f_s, 0.0, 1.0))
        items = list(self._static)
        items += self.roll.items(x_r)
        items += self.pitch.items(x_p)
        m_spray = self.rho_liquid * self.spray_max * f_s
        if m_spray > 0:
            # the bag keeps its footprint and gets thinner as it empties
            size = self.bag_size * np.array([1.0, 1.0, max(f_s, 1e-3)])
            pos = self.bag_pos + np.array(spray_pos_error, dtype=float)
            items.append(Item("spray_water", "spray_water", m_spray, pos, _box_inertia(m_spray, size), liquid=True,
                              loop="spray"))
        return items

    def properties(self, x_r: float = 0.0, x_p: float = 0.0, f_s: float = 1.0,
                   spray_pos_error=(0.0, 0.0, 0.0)) -> MassProps:
        items = self.items(x_r, x_p, f_s, spray_pos_error)
        m = np.array([it.mass for it in items])
        r = np.array([it.pos for it in items])
        mass = float(m.sum())
        cg = (m[:, None] * r).sum(axis=0) / mass
        d = r - cg
        inertia = np.zeros((3, 3))
        d2 = np.einsum("ij,ij->i", d, d)
        inertia += np.einsum("i,i,jk->jk", m, d2, np.eye(3)) - np.einsum("i,ij,ik->jk", m, d, d)
        for it in items:
            if it.inertia is not None:
                inertia += it.inertia
        return MassProps(mass=mass, cg=cg, inertia=inertia, items=items)

    # -- conveniences ---------------------------------------------------------
    def spray_fill_for_volume(self, volume_m3: float) -> float:
        return float(volume_m3) / self.spray_max

    def risk_total(self) -> float:
        """Sum of the identified mass risks in the YAML [kg] (reported separately)."""
        total = sum(float(c.get("risk_kg", 0.0)) for c in self.cfg["mass"]["components"])
        for key in ("roll_loop", "pitch_loop"):
            total += float(self.cfg[key]["unit"].get("dry_mass_risk_kg", 0.0))
        return total

    def risk_items(self) -> list[tuple[str, float, str]]:
        out = []
        for c in self.cfg["mass"]["components"]:
            if float(c.get("risk_kg", 0.0)) > 0:
                out.append((c["name"], float(c["risk_kg"]), c.get("risk_note", "")))
        for key in ("roll_loop", "pitch_loop"):
            u = self.cfg[key]["unit"]
            if float(u.get("dry_mass_risk_kg", 0.0)) > 0:
                out.append((f"{key}.unit", float(u["dry_mass_risk_kg"]), u.get("dry_mass_risk_note", "")))
        return out


# ---------------------------------------------------------------------------
# Batch evaluation for the 6-DOF simulation
# ---------------------------------------------------------------------------
class FastMass:
    """Vectorised mass properties for N simultaneous simulation runs.

    The state-independent items are condensed once into (mass, first moment,
    second-moment matrix about the body origin).  The state-dependent items
    (carriages, syringe liquid columns, cell liquid, spray water, optional
    per-run error mass) are added per call.  Results are identical to
    :meth:`MassModel.properties` when the cell volumes follow the pistons
    (checked in sim/tests/test_mass_model.py).

    Returns mass (N,), first moment S = sum(m r) (N,3) and the inertia tensor
    about the body ORIGIN J_O (N,3,3).  The dynamics module shifts to the CG.
    """

    def __init__(self, mm: MassModel, n: int, extra_mass=None, extra_pos=None, bag_error=None, cg_shift=None):
        self.mm, self.n = mm, n
        # build error: the whole mass distribution displaced by cg_shift (N,3) relative to the aerodynamic reference
        self.cg_shift = None if cg_shift is None else np.asarray(cg_shift, dtype=float)
        static = list(mm._static)
        for loop in (mm.roll, mm.pitch):
            static += [i for i in loop.items(0.0) if not i.liquid and ".carriage" not in i.name]
            static += [i for i in loop.items(0.0) if i.liquid and ".line_" in i.name]
        m = np.array([i.mass for i in static])
        r = np.array([i.pos for i in static])
        self.m0 = float(m.sum())
        self.s0 = (m[:, None] * r).sum(axis=0)
        p0 = np.einsum("i,ij,ik->jk", m, r, r)
        self.j0 = np.trace(p0) * np.eye(3) - p0 + sum(i.inertia for i in static if i.inertia is not None)
        self.rho = mm.rho_liquid
        self.extra_mass = np.zeros(n) if extra_mass is None else np.asarray(extra_mass, dtype=float)
        self.extra_pos = np.zeros((n, 3)) if extra_pos is None else np.asarray(extra_pos, dtype=float)
        self.bag_pos = mm.bag_pos[None, :] + (np.zeros((n, 3)) if bag_error is None else np.asarray(bag_error, dtype=float))
        self.bag_size = mm.bag_size
        self.spray_max = mm.spray_max

    def _loop_items(self, loop: LoopGeometry, x, v_plus, v_minus, half_plus, half_minus):
        """Masses (N,K) and positions (N,K,3) of the state-dependent items of one loop."""
        s = x * loop.stroke / 2.0
        l_dead = loop.dead / loop.area
        u_a = -loop.face_offset / 2.0 + s
        u_out_a = -loop.face_offset / 2.0 - loop.stroke / 2.0 - l_dead
        u_b = loop.face_offset / 2.0 + s
        u_out_b = loop.face_offset / 2.0 + loop.stroke / 2.0 + l_dead
        ax = loop.axis[None, :]
        pos = np.stack([
            loop.unit_pos[None, :] + ax * s[:, None],
            loop.unit_pos[None, :] + ax * (0.5 * (u_a + u_out_a))[:, None] + loop.full_offset[None, :],
            loop.unit_pos[None, :] + ax * (0.5 * (u_b + u_out_b))[:, None] - loop.full_offset[None, :],
            np.broadcast_to(loop.cell_plus, (len(x), 3)),
            np.broadcast_to(loop.cell_minus, (len(x), 3)),
        ], axis=1)
        mass = np.stack([
            np.full(len(x), loop.carriage_mass),
            self.rho * np.maximum(half_minus - v_minus, 0.0),  # syringe paired with the minus cell
            self.rho * np.maximum(half_plus - v_plus, 0.0),
            self.rho * v_plus,
            self.rho * v_minus,
        ], axis=1)
        return mass, pos

    def props(self, x_r, vr_plus, vr_minus, x_p, vp_plus, vp_minus, v_spray, half_r=None, half_p=None):
        """All arguments (N,).  ``half_*``: (plus, minus) total liquid volume of
        each half loop (cell + syringe); default = bled and tight."""
        mm = self.mm
        hr = half_r if half_r is not None else (mm.roll.half_volume, mm.roll.half_volume)
        hp = half_p if half_p is not None else (mm.pitch.half_volume, mm.pitch.half_volume)
        m1, r1 = self._loop_items(mm.roll, x_r, vr_plus, vr_minus, hr[0], hr[1])
        m2, r2 = self._loop_items(mm.pitch, x_p, vp_plus, vp_minus, hp[0], hp[1])
        m_spray = self.rho * v_spray
        mass = np.concatenate([m1, m2, m_spray[:, None], self.extra_mass[:, None]], axis=1)
        pos = np.concatenate([r1, r2, self.bag_pos[:, None, :], self.extra_pos[:, None, :]], axis=1)
        total = self.m0 + mass.sum(axis=1)
        first = self.s0[None, :] + np.einsum("nk,nkj->nj", mass, pos)
        p = np.einsum("nk,nki,nkj->nij", mass, pos, pos)
        j = self.j0[None, :, :] + np.einsum("nii->n", p)[:, None, None] * np.eye(3) - p
        # intrinsic inertia of the spray water (bag keeps its footprint, thickness ~ fill)
        lx, ly = self.bag_size[0], self.bag_size[1]
        lz = self.bag_size[2] * np.clip(v_spray / self.spray_max, 1e-3, 1.0)
        j[:, 0, 0] += m_spray / 12.0 * (ly**2 + lz**2)
        j[:, 1, 1] += m_spray / 12.0 * (lx**2 + lz**2)
        j[:, 2, 2] += m_spray / 12.0 * (lx**2 + ly**2)
        if self.cg_shift is not None:
            d = self.cg_shift
            rd = np.einsum("ni,nj->nij", first, d)                       # M r_c d^T
            dd = total[:, None, None] * np.einsum("ni,nj->nij", d, d)
            tr = 2.0 * np.einsum("ni,ni->n", first, d) + total * np.einsum("ni,ni->n", d, d)
            j = j + tr[:, None, None] * np.eye(3) - (rd + np.swapaxes(rd, 1, 2) + dd)
            first = first + total[:, None] * d
        return total, first, j
