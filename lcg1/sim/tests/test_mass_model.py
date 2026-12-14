"""Mass model: analytic checks of work order section 5.7, the mass budget and
the batch model used by the 6-DOF simulation (FastMass)."""
from __future__ import annotations

import copy

import numpy as np
import pytest

from sim import launch as launchlib
from sim import sizing
from sim.config import nested, load_config
from sim.mass_model import FastMass, MassModel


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


# ---------------------------------------------------------------------------
# mass budget
# ---------------------------------------------------------------------------
def test_recomputed_budget_explains_the_difference_to_the_work_order(cfg_wo):
    """Gate-1 finding: the work-order budget omitted the liquid that fills the lines."""
    mm = MassModel(cfg_wo)
    groups = mm.properties(0, 0, sizing.nominal_fill(cfg_wo)).group_masses()
    wo = cfg_wo["work_order_baseline"]["mass_budget_g"]
    rho = cfg_wo["constants"]["rho_liquid"]
    # lines that are entered exactly as the work order has them
    for key in ("airframe", "motor_prop", "esc", "battery", "fc", "avionics", "elevon_servos", "roll_unit_dry",
                "pitch_unit_dry", "spray_hardware", "spray_water", "wiring_misc"):
        assert groups[key] * 1e3 == pytest.approx(wo[key], abs=0.5), key
    # the loop liquid is the displaced volume twice plus what never leaves the cells and syringes
    for key, loop in (("roll_liquid", mm.roll), ("pitch_liquid", mm.pitch)):
        assert groups[key] * 1e3 == pytest.approx(wo[key] + 2 * (loop.dead + loop.residual) * rho * 1e3, abs=0.5), key
    # ... and the lines are full of liquid, which the work order did not count
    assert "line_fill_liquid" not in wo
    assert groups["line_fill_liquid"] * 1e3 > 60.0
    full = mm.properties(0, 0, 1.0).mass
    assert full > cfg_wo["limits"]["mass_cap_kg"]              # over the D-02 cap with the 200 mL tank
    assert full * 1e3 == pytest.approx(2029.0, abs=1.5)        # the Gate-1 figure


def test_budget_lines_sum_to_the_total(any_cfg):
    mm = MassModel(any_cfg)
    mp = mm.properties(0, 0, sizing.nominal_fill(any_cfg))
    rows = sizing.budget_table(any_cfg, mp)
    lines, total = rows[:-1], rows[-1]
    assert total["item"] == "TOTAL"
    assert [r["item"] for r in lines] == list(any_cfg["mass"]["budget_lines"])       # nothing outside the list
    assert sum(r["recomputed_g"] for r in lines) == pytest.approx(total["recomputed_g"], rel=1e-12)
    assert total["recomputed_g"] == pytest.approx(mp.mass * 1e3, rel=1e-12)
    assert total["work_order_g"] == pytest.approx(sum(any_cfg["work_order_baseline"]["mass_budget_g"].values()))
    assert all(r["recomputed_g"] >= 0.0 for r in lines)


def test_budget_has_the_line_fill_liquid_and_the_launch_hardware(flying_cfg):
    """Gate-1 decision 1 (line-fill liquid) and the Gate-2 decisions A, D (belly skid, bungee hook, local
    reinforcement, carriage position sensors with their wiring) are permanent lines of the budget."""
    mm = MassModel(flying_cfg)
    rows = {r["item"]: r for r in sizing.budget_table(flying_cfg, mm.properties(0, 0, sizing.nominal_fill(flying_cfg)))}
    rho = flying_cfg["constants"]["rho_liquid"]
    line_volume = sum(loop.volumes(0.0)[k] for loop in (mm.roll, mm.pitch) for k in ("line_plus", "line_minus"))
    assert rows["line_fill_liquid"]["recomputed_g"] == pytest.approx(rho * line_volume * 1e3, rel=1e-9)
    assert rows["line_fill_liquid"]["recomputed_g"] > 20.0
    assert "landing_gear" not in rows                                     # Gate-2 decision A
    names = {i.name: i.mass for i in mm.items(0, 0, 1.0) if i.group == "launch_landing"}
    skid = sum(m for _, m, _ in launchlib.skid_items(flying_cfg))
    assert {"skid.plate", "skid.fasteners", "skid.tail_bumper", "bungee_hook", "hook_reinforcement"} <= set(names)
    assert rows["launch_landing"]["recomputed_g"] == pytest.approx(1e3 * sum(names.values()), rel=1e-9)
    assert sum(names.values()) == pytest.approx(skid + names["bungee_hook"] + names["hook_reinforcement"], rel=1e-9)
    assert 20.0 < rows["launch_landing"]["recomputed_g"] < 50.0
    sensors = {i.name: i.mass for i in mm.items(0, 0, 1.0) if i.group == "position_sensors"}
    assert {"roll_position_sensor", "pitch_position_sensor", "position_adc", "position_sensor_wiring"} <= set(sensors)
    assert rows["position_sensors"]["recomputed_g"] == pytest.approx(1e3 * sum(sensors.values()), rel=1e-9)
    assert rows["tip_fins"]["recomputed_g"] > 0.0
    for name in ("line_fill_liquid", "launch_landing", "position_sensors", "tip_fins"):
        assert rows[name]["work_order_g"] == 0.0 and rows[name]["note"] == "not in the work-order budget"


def test_line_fill_does_not_move_with_the_pistons(any_cfg):
    mm = MassModel(any_cfg)
    ref = mm.properties(0, 0, 1.0).group_masses()["line_fill_liquid"]
    for xr, xp in ((1, 1), (-1, 0.3), (0.2, -1)):
        assert mm.properties(xr, xp, 0.3).group_masses()["line_fill_liquid"] == pytest.approx(ref, rel=1e-12)


def test_full_tank_mass_against_the_cap(cfg, cfg_r80):
    """D-02 [FIXED].  R60 keeps the margin of the Gate-2 decision (Phase-2b rule 1: >= 75 g nominal, >= 50 g after the
    identified risks); R80 is inside the cap but without that margin even at the smallest allowed spray tank."""
    cap, margin = cfg["limits"]["mass_cap_kg"], sizing.spray_capacity(cfg)["required_margin_kg"]
    m60, m80 = MassModel(cfg).properties(0, 0, 1.0).mass, MassModel(cfg_r80).properties(0, 0, 1.0).mass
    assert m60 <= cap - margin + 1e-9
    assert cap - margin < m80 <= cap
    assert margin == pytest.approx(max(cfg["limits"]["mass_margin_min_kg"],
                                       cfg["limits"]["mass_margin_after_risk_min_kg"] + MassModel(cfg).risk_total()))
    assert margin >= 0.075 - 1e-12 and cap - m60 - MassModel(cfg).risk_total() >= 0.050 - 1e-9
    for c in (cfg, cfg_r80):
        assert c["spray"]["tank_max_m3"] >= c["spray"]["tank_min_m3"] - 1e-12   # never below 100 mL
    # pre-authorisation of the Gate-2 decision (Phase-2b rule 3): R80 would need rule (1) with >= 120 mL of spray
    cap80 = sizing.spray_capacity(cfg_r80)
    assert not cap80["feasible"] and cfg_r80["spray"]["tank_max_m3"] < 120e-6


# ---------------------------------------------------------------------------
# FastMass (batch model of the 6-DOF simulation) against MassModel
# ---------------------------------------------------------------------------
def _fast_args(mm: MassModel, x_r: float, x_p: float, f_s: float, n: int = 1):
    vr, vp = mm.roll.volumes(x_r), mm.pitch.volumes(x_p)
    one = np.ones(n)
    return (x_r * one, vr["cell_plus"] * one, vr["cell_minus"] * one, x_p * one, vp["cell_plus"] * one, vp["cell_minus"] * one,
            f_s * mm.spray_max * one)


def _about_cg(total, first, j_o):
    """CG and inertia about the CG from (M, S, J_O) of one run."""
    r = first / total
    return r, j_o - total * (np.dot(r, r) * np.eye(3) - np.outer(r, r))


STATES = [(0.0, 0.0, 1.0), (1.0, -1.0, 0.0), (-1.0, 1.0, 0.5), (0.35, -0.6, 0.75), (-0.8, 0.1, 0.02)]


@pytest.mark.parametrize("state", STATES)
def test_fast_mass_equals_mass_model(any_cfg, state):
    mm = MassModel(any_cfg)
    ref = mm.properties(*state)
    total, first, j_o = FastMass(mm, 1).props(*_fast_args(mm, *state))
    cg, j_cg = _about_cg(total[0], first[0], j_o[0])
    assert total[0] == pytest.approx(ref.mass, rel=1e-12)
    assert np.allclose(cg, ref.cg, atol=1e-12)
    assert np.allclose(j_cg, ref.inertia, rtol=1e-10, atol=1e-12)


def test_fast_mass_is_vectorised(mm):
    """One call for N runs gives what N single calls give."""
    args = [np.concatenate(cols) for cols in zip(*(_fast_args(mm, *s) for s in STATES))]
    total, first, j_o = FastMass(mm, len(STATES)).props(*args)
    for i, state in enumerate(STATES):
        t1, s1, j1 = FastMass(mm, 1).props(*_fast_args(mm, *state))
        assert total[i] == pytest.approx(t1[0], rel=1e-13)
        assert np.allclose(first[i], s1[0], atol=1e-14) and np.allclose(j_o[i], j1[0], atol=1e-14)


@pytest.mark.parametrize("error", [(0.010, 0.0, 0.0), (-0.020, 0.0, 0.0), (0.0, 0.010, 0.0), (0.005, -0.003, 0.002)])
def test_fast_mass_bag_error_is_the_spray_position_error(mm, error):
    """Spray bag off its station (Gate-1 decision 7): same result as MassModel with ``spray_pos_error``."""
    state = (0.2, -0.3, 1.0)
    ref = mm.properties(*state, spray_pos_error=error)
    total, first, j_o = FastMass(mm, 1, bag_error=np.array([error])).props(*_fast_args(mm, *state))
    cg, j_cg = _about_cg(total[0], first[0], j_o[0])
    assert total[0] == pytest.approx(ref.mass, rel=1e-12)
    assert np.allclose(cg, ref.cg, atol=1e-12)
    assert np.allclose(j_cg, ref.inertia, rtol=1e-10, atol=1e-12)
    # the CG moves by the water's share of the mass times the error, and not at all once the bag is empty
    nominal = mm.properties(*state)
    share = mm.rho_liquid * mm.spray_max / nominal.mass
    assert np.allclose(ref.cg - nominal.cg, share * np.array(error), atol=1e-12)
    empty = FastMass(mm, 1, bag_error=np.array([error])).props(*_fast_args(mm, 0.2, -0.3, 0.0))
    assert np.allclose(empty[1][0] / empty[0][0], mm.properties(0.2, -0.3, 0.0).cg, atol=1e-12)


def test_fast_mass_cg_shift_displaces_the_whole_distribution(mm):
    """Build error ``cg_shift``: same mass, CG moved by exactly the shift, inertia about the CG unchanged."""
    state = (0.5, 0.25, 0.6)
    d = np.array([[0.004, -0.002, 0.001], [-0.010, 0.0, 0.0], [0.0, 0.0, 0.0]])
    args = [np.repeat(a, 3) for a in _fast_args(mm, *state)]
    t0, s0, j0 = FastMass(mm, 3).props(*args)
    t1, s1, j1 = FastMass(mm, 3, cg_shift=d).props(*args)
    assert np.allclose(t1, t0, rtol=1e-14)
    for i in range(3):
        cg0, jc0 = _about_cg(t0[i], s0[i], j0[i])
        cg1, jc1 = _about_cg(t1[i], s1[i], j1[i])
        assert np.allclose(cg1 - cg0, d[i], atol=1e-13)
        assert np.allclose(jc1, jc0, rtol=1e-10, atol=1e-12)
    assert np.allclose(j1[2], j0[2], atol=0.0) and np.allclose(s1[2], s0[2], atol=0.0)   # zero shift changes nothing


def test_fast_mass_extra_mass_is_a_point_mass(mm):
    state = (0.0, 0.0, 1.0)
    m_e, r_e = 0.030, np.array([0.05, 0.20, -0.01])
    t0, s0, j0 = FastMass(mm, 1).props(*_fast_args(mm, *state))
    t1, s1, j1 = FastMass(mm, 1, extra_mass=np.array([m_e]), extra_pos=r_e[None, :]).props(*_fast_args(mm, *state))
    assert t1[0] - t0[0] == pytest.approx(m_e, rel=1e-12)
    assert np.allclose(s1[0] - s0[0], m_e * r_e, atol=1e-14)
    assert np.allclose(j1[0] - j0[0], m_e * (np.dot(r_e, r_e) * np.eye(3) - np.outer(r_e, r_e)), atol=1e-14)


def test_fast_mass_counts_only_the_liquid_that_is_on_board(mm):
    """A half loop that has lost liquid (leak) is lighter by exactly that liquid; the cell that holds less
    liquid carries less, the syringe side is unchanged."""
    state = (0.0, 0.0, 1.0)
    args = list(_fast_args(mm, *state))
    half = mm.roll.half_volume
    lost = 12e-6
    t0, s0, _ = FastMass(mm, 1).props(*args)
    leaky = list(args)
    leaky[1] = args[1] - lost                               # plus cell of the roll loop holds 12 mL less
    t1, s1, _ = FastMass(mm, 1).props(*leaky, half_r=(np.array([half - lost]), np.array([half])))
    assert t0[0] - t1[0] == pytest.approx(mm.rho_liquid * lost, rel=1e-12)
    assert np.allclose(s0[0] - s1[0], mm.rho_liquid * lost * mm.roll.cell_plus, atol=1e-14)
