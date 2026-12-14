"""6-DOF rigid-body dynamics with time-varying mass properties (work order
section 5.3), vectorised over N simultaneous runs.

Axes: body x forward, y right, z down; origin O = wing aerodynamic reference
point (ARP).  Earth: north-east-down, flat, ground at z = 0.

Equations of motion
-------------------
The aircraft is a rigid airframe carrying masses that move relative to it
(liquid, carriages, propeller).  With total mass M, first mass moment
S = M r_c (r_c = CG position from O), inertia tensor J_O about O, velocity v of
O and angular velocity w (all body axes):

  M (v' + w x v) + w' x S + w x (w x S) + 2 w x S'_int + S''_int        = F
  J_O w' + w x (J_O w) + J_O' w + h_rel' + w x h_rel + S x (v' + w x v) = M_O

S'_int is the rate of change of S caused by internal motion (liquid transfer,
carriage), h_rel the angular momentum about O of everything that moves relative
to the airframe (line flow rho Q (a x b), carriage and syringe columns,
propeller I*Omega).  F and M_O are the external forces and their moments about
O: aerodynamic force at O with the lattice moments about O, thrust at the
propeller, weight at the instantaneous CG (moment S x g), ground reactions at
the wheels, nozzle reaction.

Eliminating v' gives the familiar form *about the instantaneous CG*:

  J_cg w' = tau - r_c x f,       v' = f / M + r_c x w'

with f, tau the right-hand sides after moving all velocity-dependent terms
over, and J_cg = J_O - M (|r_c|^2 I - r_c r_c^T).  So the moments act about the
moving CG and a CG offset produces the steering moment without any special
term — while S'_int, S''_int, J_O' and h_rel are the "reaction terms of
internal mass motion" and the "I-dot omega" term of the work order.  They can
be switched off individually (``terms``) to measure their size: see
sim/tests/test_dynamics.py and results/s02_bank_step/internal_terms.md.

Mass leaving the aircraft (spray, leak) takes its momentum with it; only the
nozzle jet reaction is an external force.
"""
from __future__ import annotations

from dataclasses import dataclass, field

import numpy as np


# ---------------------------------------------------------------------------
# quaternion helpers (q = [w, x, y, z], rotation body -> earth)
# ---------------------------------------------------------------------------
def quat_from_euler(phi, theta, psi):
    cr, sr = np.cos(phi / 2), np.sin(phi / 2)
    cp, sp = np.cos(theta / 2), np.sin(theta / 2)
    cy, sy = np.cos(psi / 2), np.sin(psi / 2)
    return np.stack([cr * cp * cy + sr * sp * sy, sr * cp * cy - cr * sp * sy,
                     cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy], axis=-1)


def rotmat(q):
    """Rotation matrices body -> earth, (N,3,3)."""
    w, x, y, z = q[:, 0], q[:, 1], q[:, 2], q[:, 3]
    r = np.empty((q.shape[0], 3, 3))
    r[:, 0, 0] = 1 - 2 * (y * y + z * z)
    r[:, 0, 1] = 2 * (x * y - w * z)
    r[:, 0, 2] = 2 * (x * z + w * y)
    r[:, 1, 0] = 2 * (x * y + w * z)
    r[:, 1, 1] = 1 - 2 * (x * x + z * z)
    r[:, 1, 2] = 2 * (y * z - w * x)
    r[:, 2, 0] = 2 * (x * z - w * y)
    r[:, 2, 1] = 2 * (y * z + w * x)
    r[:, 2, 2] = 1 - 2 * (x * x + y * y)
    return r


def euler_from_quat(q):
    w, x, y, z = q[:, 0], q[:, 1], q[:, 2], q[:, 3]
    phi = np.arctan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y))
    theta = np.arcsin(np.clip(2 * (w * y - z * x), -1.0, 1.0))
    psi = np.arctan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))
    return phi, theta, psi


def cross(a, b):
    return np.stack([a[:, 1] * b[:, 2] - a[:, 2] * b[:, 1], a[:, 2] * b[:, 0] - a[:, 0] * b[:, 2],
                     a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]], axis=1)


def _mv(m, v):
    return np.einsum("nij,nj->ni", m, v)


def _mtv(m, v):  # transpose(m) @ v
    return np.einsum("nji,nj->ni", m, v)


# ---------------------------------------------------------------------------
@dataclass
class Frozen:
    """Quantities held constant over one integration step."""

    mass: np.ndarray          # (N,)
    S: np.ndarray             # (N,3) first mass moment about O
    J: np.ndarray             # (N,3,3) inertia about O
    J_cg_inv: np.ndarray      # (N,3,3)
    S_dot: np.ndarray         # (N,3) internal first-moment rate
    S_ddot: np.ndarray        # (N,3)
    J_dot: np.ndarray         # (N,3,3)
    h_rel: np.ndarray         # (N,3)
    h_rel_dot: np.ndarray     # (N,3)
    de_left: np.ndarray       # (N,) elevon deflections [rad], trailing edge down positive
    de_right: np.ndarray
    thrust: np.ndarray        # (N,)
    prop_torque: np.ndarray   # (N,) shaft torque magnitude
    f_extra: np.ndarray       # (N,3) extra body force (nozzle reaction)
    r_extra: np.ndarray       # (3,) its point of action
    gust: np.ndarray          # (N,4) body-axis gust u, v, w [m/s] and roll gust p [rad/s]
    wind: np.ndarray          # (N,3) steady wind, earth axes
    steer: np.ndarray         # (N,) nose-wheel steering angle [rad]
    brake: np.ndarray = field(default=None)  # unused (no brakes fitted)


@dataclass
class Ground:
    """Landing-gear contact model: spring-damper legs, rolling and side friction."""

    points: np.ndarray        # (K,3) body-axis contact points: right main, left main, nose, bumper
    k: np.ndarray             # (K,) stiffness N/m
    c: np.ndarray             # (K,) damping N s/m
    mu_roll: float
    mu_side: float
    mu_skid: float = 0.5      # tail bumper (sliding)
    steer_index: int = 2
    skid_index: int = 3

    def forces(self, pos, r, vb, om, steer):
        """Body-axis force (N,3), moment about O (N,3), normal loads (N,K), penetration (N,K)."""
        n, k = pos.shape[0], self.points.shape[0]
        f_tot = np.zeros((n, 3))
        m_tot = np.zeros((n, 3))
        loads = np.zeros((n, k))
        depth_all = np.zeros((n, k))
        fwd = r[:, :, 0].copy()  # body x axis in earth axes
        fwd[:, 2] = 0.0
        fwd /= np.maximum(np.linalg.norm(fwd, axis=1, keepdims=True), 1e-9)
        for i in range(k):
            c = np.broadcast_to(self.points[i], (n, 3))
            p_e = pos + _mv(r, c)
            depth = p_e[:, 2]  # ground at z = 0, z down
            depth_all[:, i] = depth
            touching = depth > 0.0
            if not touching.any():
                continue
            v_e = _mv(r, vb + cross(om, c))
            normal = np.where(touching, np.maximum(self.k[i] * depth + self.c[i] * v_e[:, 2], 0.0), 0.0)
            loads[:, i] = normal
            if i == self.skid_index:
                vh = v_e[:, :2]
                sp = np.linalg.norm(vh, axis=1)
                fr = -(self.mu_skid * normal * np.tanh(sp / 0.3) / np.maximum(sp, 1e-6))[:, None] * vh
                f_e = np.stack([fr[:, 0], fr[:, 1], -normal], axis=1)
            else:
                f_dir = fwd
                if i == self.steer_index:
                    cs, sn = np.cos(steer), np.sin(steer)
                    f_dir = np.stack([fwd[:, 0] * cs - fwd[:, 1] * sn, fwd[:, 0] * sn + fwd[:, 1] * cs, np.zeros(n)], axis=1)
                l_dir = np.stack([-f_dir[:, 1], f_dir[:, 0], np.zeros(n)], axis=1)
                v_f = np.einsum("ni,ni->n", v_e, f_dir)
                v_l = np.einsum("ni,ni->n", v_e, l_dir)
                f_e = (-(self.mu_roll * normal * np.tanh(v_f / 0.2))[:, None] * f_dir
                       - (self.mu_side * normal * np.tanh(v_l / 0.4))[:, None] * l_dir)
                f_e[:, 2] = -normal
            f_b = _mtv(r, f_e)
            f_tot += f_b
            m_tot += cross(c, f_b)
        return f_tot, m_tot, loads, depth_all


TERMS_ALL = frozenset({"S_dot", "S_ddot", "J_dot", "h_rel", "h_rel_dot"})


class Dynamics:
    def __init__(self, aero, thrust_pos: np.ndarray, prop_sign: float, g: float, ground: Ground | None = None,
                 terms=TERMS_ALL):
        self.aero = aero
        self.thrust_pos = np.asarray(thrust_pos, dtype=float)
        self.prop_sign = prop_sign
        self.g = g
        self.ground = ground
        self.terms = set(terms)
        self.last = {}

    def air_data(self, quat, vb, om, fz: Frozen):
        r = rotmat(quat)
        v_air = vb - _mtv(r, fz.wind) - fz.gust[:, :3]
        speed = np.maximum(np.linalg.norm(v_air, axis=1), 0.1)
        alpha = np.arctan2(v_air[:, 2], np.maximum(v_air[:, 0], 1e-3))
        beta = np.arcsin(np.clip(v_air[:, 1] / speed, -1.0, 1.0))
        return r, v_air, speed, alpha, beta

    def forces(self, pos, vb, quat, om, fz: Frozen, detail: bool = False):
        """External force (N,3) and moment about O (N,3), body axes."""
        a = self.aero
        r, v_air, speed, alpha, beta = self.air_data(quat, vb, om, fz)
        p_rel = om[:, 0] - fz.gust[:, 3]
        cl, cd, cy, c_l, cm, c_n, excess = a.coefficients(
            alpha, beta, p_rel * a.b / (2 * speed), om[:, 1] * a.c / (2 * speed), om[:, 2] * a.b / (2 * speed),
            fz.de_left, fz.de_right)
        qs = 0.5 * a.rho * speed**2 * a.S
        ca, sa = np.cos(alpha), np.sin(alpha)
        force = np.stack([qs * (-cd * ca + cl * sa), qs * cy, qs * (-cd * sa - cl * ca)], axis=1)
        moment = np.stack([qs * a.b * c_l, qs * a.c * cm, qs * a.b * c_n], axis=1)
        # thrust and propeller torque reaction
        force[:, 0] += fz.thrust
        moment[:, 1] += self.thrust_pos[2] * fz.thrust
        moment[:, 2] -= self.thrust_pos[1] * fz.thrust
        moment[:, 0] -= self.prop_sign * fz.prop_torque
        # weight at the instantaneous CG
        g_b = self.g * r[:, 2, :]  # earth z axis expressed in body axes
        force += fz.mass[:, None] * g_b
        moment += cross(fz.S, g_b)
        # nozzle reaction
        force += fz.f_extra
        moment += cross(np.broadcast_to(fz.r_extra, fz.f_extra.shape), fz.f_extra)
        loads = depth = None
        if self.ground is not None:
            f_g, m_g, loads, depth = self.ground.forces(pos, r, vb, om, fz.steer)
            force += f_g
            moment += m_g
        if detail:
            return force, moment, {"alpha": alpha, "beta": beta, "speed": speed, "CL": cl, "excess": excess,
                                   "loads": loads, "depth": depth, "R": r, "nz": -(force[:, 2] - fz.mass * g_b[:, 2]) / (fz.mass * self.g)}
        return force, moment, r

    def deriv(self, pos, vb, quat, om, fz: Frozen):
        force, moment, r = self.forces(pos, vb, quat, om, fz)
        t = self.terms
        rc = fz.S / fz.mass[:, None]
        wxv = cross(om, vb)
        f = force - fz.mass[:, None] * wxv - cross(om, cross(om, fz.S))
        tau = moment - cross(om, _mv(fz.J, om)) - cross(fz.S, wxv)
        if "S_dot" in t:
            f = f - 2.0 * cross(om, fz.S_dot)
        if "S_ddot" in t:
            f = f - fz.S_ddot
        if "J_dot" in t:
            tau = tau - _mv(fz.J_dot, om)
        if "h_rel" in t:
            tau = tau - cross(om, fz.h_rel)
        if "h_rel_dot" in t:
            tau = tau - fz.h_rel_dot
        om_dot = _mv(fz.J_cg_inv, tau - cross(rc, f))
        vb_dot = f / fz.mass[:, None] + cross(rc, om_dot)
        pos_dot = _mv(r, vb)
        w, x, y, z = quat[:, 0], quat[:, 1], quat[:, 2], quat[:, 3]
        p, q, rr = om[:, 0], om[:, 1], om[:, 2]
        quat_dot = 0.5 * np.stack([-x * p - y * q - z * rr, w * p + y * rr - z * q,
                                   w * q - x * rr + z * p, w * rr + x * q - y * p], axis=1)
        return pos_dot, vb_dot, quat_dot, om_dot

    def step(self, pos, vb, quat, om, fz: Frozen, dt: float):
        """Classical RK4 on the rigid-body states; mass properties, controls and
        gusts are frozen over the step."""
        k1 = self.deriv(pos, vb, quat, om, fz)
        k2 = self.deriv(pos + 0.5 * dt * k1[0], vb + 0.5 * dt * k1[1], quat + 0.5 * dt * k1[2], om + 0.5 * dt * k1[3], fz)
        k3 = self.deriv(pos + 0.5 * dt * k2[0], vb + 0.5 * dt * k2[1], quat + 0.5 * dt * k2[2], om + 0.5 * dt * k2[3], fz)
        k4 = self.deriv(pos + dt * k3[0], vb + dt * k3[1], quat + dt * k3[2], om + dt * k3[3], fz)
        pos = pos + dt / 6.0 * (k1[0] + 2 * k2[0] + 2 * k3[0] + k4[0])
        vb = vb + dt / 6.0 * (k1[1] + 2 * k2[1] + 2 * k3[1] + k4[1])
        quat = quat + dt / 6.0 * (k1[2] + 2 * k2[2] + 2 * k3[2] + k4[2])
        om = om + dt / 6.0 * (k1[3] + 2 * k2[3] + 2 * k3[3] + k4[3])
        quat = quat / np.linalg.norm(quat, axis=1, keepdims=True)
        return pos, vb, quat, om


def cg_inertia_inverse(mass, S, J):
    """Inverse of the inertia tensor about the instantaneous CG, from (M, S, J_O)."""
    rc = S / mass[:, None]
    r2 = np.einsum("ni,ni->n", rc, rc)
    j_cg = J - mass[:, None, None] * (r2[:, None, None] * np.eye(3)[None] - np.einsum("ni,nj->nij", rc, rc))
    return np.linalg.inv(j_cg), j_cg
