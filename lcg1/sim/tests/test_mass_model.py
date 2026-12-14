"""Mass model: analytic checks of work order section 5.7 and bookkeeping."""
from __future__ import annotations

import copy

import numpy as np
import pytest

from sim import sizing
from sim.config import nested, load_config
from sim.mass_model import MassModel


def test_roll_moment_equals_rho_vc_g_arm(any_cfg):
    """M = rho * V_c * g * arm for the cells (section 5.7)."""
    mm = MassModel(any_cfg)
    rm = sizing.roll_moment(any_cfg, mm)
    k = any_cfg["constants"]
    expected = k["rho_liquid"] * any_cfg["roll_loop"]["displaced_volume_m3"] * k["g"] * mm.roll.arm
    assert rm["cell_Nm"] == pytest.approx(expected, rel=1e-9)
    assert rm["analytic_rho_Vc_g_arm_Nm"] == pytest.approx(expected, rel=1e-12)


def test_roll_moment_from_cg_offset_matches(any_cfg):
    """The moment follows from the CG offset: m * g * y_cg at full travel."""
    mm = MassModel(any_cfg)
    g = any_cfg["constants"]["g"]
    f = sizing.nominal_fill(any_cfg)
    for x in (1.0, -1.0, 0.5):
        mp = mm.properties(x, 0.0, f)
        assert mp.mass * g * mp.cg[1] == pytest.approx(x * sizing.roll_moment(any_cfg, mm)["total_Nm"], rel=1e-9)


def test_parasitic_shift_aids_the_commanded_moment(any_cfg):
    """Section 5.1: the unit is oriented so syringe liquid and carriage help."""
    rm = sizing.roll_moment(any_cfg, MassModel(any_cfg))
    assert 0.0 <= rm["parasitic_fraction"] < 0.15
    # the roll piston must not disturb pitch trim: the carriage is mass-balanced
    assert abs(rm["pitch_coupling_kgm"]) < 2e-5


def test_sign_conventions(mm, cfg):
    f = sizing.nominal_fill(cfg)
    c0 = mm.properties(0, 0, f).cg
    assert mm.properties(1, 0, f).cg[1] > c0[1]  # x_r = +1 -> CG to the right (+y)
    assert mm.properties(0, 1, f).cg[0] > c0[0]  # x_p = +1 -> CG forward (+x)
    assert mm.properties(0, 0, f).cg[1] == pytest.approx(0.0, abs=1e-9)


@pytest.mark.parametrize("key", ["roll_loop", "pitch_loop"])
def test_volume_is_conserved_in_each_loop(any_cfg, key):
    mm = MassModel(any_cfg)
    loop = mm.roll if key == "roll_loop" else mm.pitch
    total = loop.total_liquid_volume()
    for x in np.linspace(-1, 1, 21):
        v = loop.volumes(x)
        assert sum(v.values()) == pytest.approx(total, rel=1e-12)
        assert min(v.values()) > 0.0  # no compartment is ever sucked dry
        # each half loop (cell + its syringe + its line) is closed on its own
        assert v["cell_plus"] + v["syringe_plus"] == pytest.approx(loop.v_c + loop.residual + loop.dead, rel=1e-12)
        assert v["cell_minus"] + v["syringe_minus"] == pytest.approx(loop.v_c + loop.residual + loop.dead, rel=1e-12)
    # displaced volume between the end stops
    assert loop.volumes(1)["cell_plus"] - loop.volumes(-1)["cell_plus"] == pytest.approx(loop.v_c, rel=1e-12)


def test_mass_does_not_depend_on_piston_positions(any_cfg):
    mm = MassModel(any_cfg)
    m0 = mm.properties(0, 0, 0.5).mass
    for xr in (-1, -0.3, 1):
        for xp in (-1, 0.4, 1):
            assert mm.properties(xr, xp, 0.5).mass == pytest.approx(m0, rel=1e-12)


def test_mass_decreases_only_by_sprayed_volume(any_cfg):
    mm = MassModel(any_cfg)
    rho, tank = any_cfg["constants"]["rho_liquid"], any_cfg["spray"]["tank_max_m3"]
    full = mm.properties(0.3, -0.2, 1.0).mass
    for f in (0.75, 0.5, 0.1, 0.0):
        assert full - mm.properties(0.3, -0.2, f).mass == pytest.approx(rho * tank * (1 - f), rel=1e-9)


def test_spray_bag_sits_at_the_loaded_cg(any_cfg):
    """D-06: emptying the bag changes mass but not the CG (pistons centred)."""
    mm = MassModel(any_cfg)
    x_full, x_empty = mm.properties(0, 0, 1.0).cg[0], mm.properties(0, 0, 0.0).cg[0]
    assert abs(x_full - x_empty) < 2e-4


def test_group_masses_sum_to_total(mm):
    mp = mm.properties(0.2, -0.4, 0.75)
    assert sum(mp.group_masses().values()) == pytest.approx(mp.mass, rel=1e-12)


def test_inertia_tensor_is_physical(any_cfg):
    mm = MassModel(any_cfg)
    for state in ((0, 0, 1.0), (1, -1, 0.0), (-1, 1, 0.5)):
        inertia = mm.properties(*state).inertia
        assert np.allclose(inertia, inertia.T, atol=1e-12)
        ev = np.linalg.eigvalsh(inertia)
        assert ev.min() > 0
        # triangle inequalities of a rigid body
        ixx, iyy, izz = np.diag(inertia)
        assert ixx + iyy >= izz * 0.999 and ixx + izz >= iyy and iyy + izz >= ixx
    # With the roll piston centred the aircraft is left/right symmetric except for the two antiparallel
    # syringe barrels (side by side, liquid columns at different x): a tiny Ixy remains, no CG offset.
    sym = mm.properties(0, 0, 1.0)
    assert abs(sym.cg[1]) < 1e-9
    assert abs(sym.inertia[0, 1]) < 2e-3 * sym.inertia[0, 0] and abs(sym.inertia[1, 2]) < 2e-3 * sym.inertia[0, 0]


def test_parallel_axis_bookkeeping_on_two_point_masses():
    """Independent check of the inertia sum with a hand-computable case."""
    from sim.mass_model import Item, MassProps

    mm = MassModel(load_config())
    mm._static = [Item("a", "t", 1.0, np.array([0.0, 0.5, 0.0])), Item("b", "t", 1.0, np.array([0.0, -0.5, 0.0]))]
    mm.roll.items = lambda x: []
    mm.pitch.items = lambda x: []
    mp = mm.properties(0, 0, 0.0)
    assert isinstance(mp, MassProps)
    assert mp.mass == pytest.approx(2.0)
    assert np.allclose(mp.cg, 0.0)
    assert np.allclose(np.diag(mp.inertia), [0.5, 0.0, 0.5])


def test_yaml_is_the_single_source_for_mass(cfg):
    """Changing a number in the configuration changes the model by exactly that amount."""
    base = MassModel(cfg).properties(0, 0, 1.0).mass
    comps = copy.deepcopy(cfg["mass"]["components"])
    for c in comps:
        if c["name"] == "battery":
            c["mass_kg"] += 0.050
    heavier = load_config(overrides={"mass": {"components": comps}})
    assert MassModel(heavier).properties(0, 0, 1.0).mass - base == pytest.approx(0.050, rel=1e-9)

    half = load_config(overrides=nested("roll_loop.displaced_volume_m3", 0.5 * cfg["roll_loop"]["displaced_volume_m3"]))
    m_full, m_half = sizing.roll_moment(cfg, MassModel(cfg)), sizing.roll_moment(half, MassModel(half))
    assert m_half["cell_Nm"] == pytest.approx(0.5 * m_full["cell_Nm"], rel=1e-9)

    longer = load_config(overrides=nested("wing.span_m", 1.3))
    assert MassModel(longer).roll.arm == pytest.approx(MassModel(cfg).roll.arm * 1.3 / cfg["wing"]["span_m"], rel=1e-9)


def test_recomputed_budget_explains_the_difference_to_the_work_order(cfg):
    """The work-order budget omitted the liquid that fills the lines."""
    mp = MassModel(cfg).properties(0, 0, sizing.nominal_fill(cfg))
    groups = mp.group_masses()
    wo = cfg["work_order_baseline"]["mass_budget_g"]
    assert groups["roll_liquid_lines"] > 0.040 and groups["pitch_liquid_lines"] > 0.010
    for key in ("airframe", "motor_prop", "esc", "battery", "fc", "avionics", "elevon_servos", "roll_unit_dry",
                "pitch_unit_dry", "spray_hardware", "spray_water", "wiring_misc"):
        assert groups[key] * 1e3 == pytest.approx(wo[key], abs=0.5), key
