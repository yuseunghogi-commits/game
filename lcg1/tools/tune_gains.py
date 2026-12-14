#!/usr/bin/env python
"""Gain search for the liquid control laws (control.roll / pitch / throttle).

    python tools/tune_gains.py [--candidates 48] [--gusts 4] [--rounds 2] [--variant NAME] [--seed 3]

Every candidate gain set flies the same test set in one batch simulation:
  * a +-25 deg bank step in still air at the reference speed (R-01), and
  * 360 deg turns in both directions through the same Dryden gust series at
    1.2 x the R-02 intensity (R-02 / R-03).
The cost is the mean of the normalised requirement metrics, with large
penalties for guard trips and unfinished turns.  The search is a random search
around the current YAML values, refined round by round around the best set.
Nothing is written: the tool prints the YAML values to copy (they are tagged
CALC in config/lcg1.yaml with this tool as the source).
"""
from __future__ import annotations

import argparse
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

from sim import metrics  # noqa: E402
from sim.config import load_config  # noqa: E402
from sim.flight import FlightSim  # noqa: E402

SEARCH = {  # gain: (relative spread per round, absolute floor used when the YAML value is 0)
    "roll.k_phi": (0.35, 0.0), "roll.k_p": (0.35, 0.0), "roll.k_i": (0.5, 0.0),
    "pitch.k_v": (0.5, 0.0), "pitch.k_i": (0.6, 0.0), "pitch.k_theta": (0.5, 0.0), "pitch.k_q": (0.6, 0.5),
    "throttle.k_h": (0.5, 0.0), "throttle.k_hdot": (0.5, 0.0), "throttle.k_i": (0.6, 0.0),
    "throttle.k_v": (0.6, 0.03), "throttle.k_spill": (0.6, 0.1),
}
T_SWITCH = (1.0, 3.5, 8.0)


def evaluate(cfg: dict, candidates: list[dict], n_gust: int = 4, seed: int = 3, duration: float = 40.0) -> np.ndarray:
    """Cost of every candidate (lower is better) and the metric table."""
    k = len(candidates)
    cases = [(+1, -1), (-1, -1)] + [(sgn, g) for g in range(n_gust) for sgn in (+1, -1)]   # (direction, gust index)
    n_case = len(cases)
    n = k * n_case
    gains = {name: np.repeat([c[name] for c in candidates], n_case) for name in SEARCH}
    direction = np.tile([c[0] for c in cases], k).astype(float)
    gust_idx = np.tile([max(c[1], 0) for c in cases], k)
    sigma = np.tile([0.0 if c[1] < 0 else 1.2 for c in cases], k)
    req = cfg["requirements"]
    v_ref = float(cfg["flight"]["v_ref"])
    target = direction * np.radians(float(req["R-02"]["bank_deg"]))
    sim = FlightSim(cfg, n=n, turbulence_on=True, seed=seed, gains=gains, gust_index=gust_idx, sigma_scale=sigma)
    sim.trim(v_ref, 80.0)
    ev = [(T_SWITCH[0], lambda s: s.set_cmd(sw=1)), (T_SWITCH[1], lambda s: s.set_cmd(sw=2)),
          (T_SWITCH[2], lambda s: s.set_cmd(phi=target))]
    log = sim.run(duration, ev)
    t = log["t"]
    st = metrics.bank_step(t, log["phi"], T_SWITCH[2], target, float(req["R-01"]["settle_band_deg"]))
    tm = metrics.turn_metrics(log, T_SWITCH[2], target, v_ref, 80.0)
    still = sigma == 0.0
    r1, r3 = req["R-01"], req["R-03"]
    c_step = (st["overshoot"] / r1["overshoot_max"]) ** 2 + (np.minimum(st["settle_s"], 20.0) / r1["settle_time_s"]) ** 2
    c_turn = ((tm["v_err_max"] / r3["airspeed_tol"]) ** 2 + (tm["bank_err_settled"] / req["R-02"]["tolerance_deg"]) ** 2
              + (tm["h_err_max"] / r3["altitude_tol_m"]) ** 2)
    bad = tm["tripped"] | ~tm["completed"] | (log["mode"][:, -1] != 2)
    # actuator activity: mean absolute piston speed (normalised travel per second)
    act = np.abs(np.diff(log["xr_cmd"], axis=1)).mean(axis=1) / (t[1] - t[0]) + np.abs(np.diff(log["xp_cmd"], axis=1)).mean(axis=1) / (t[1] - t[0])
    cost = np.where(still, c_step, c_turn) + 0.05 * act + 50.0 * bad
    table = {"cost": cost.reshape(k, n_case).mean(axis=1),
             "overshoot": st["overshoot"].reshape(k, n_case)[:, :2].max(axis=1),
             "settle_s": st["settle_s"].reshape(k, n_case)[:, :2].max(axis=1),
             "v_err_max": tm["v_err_max"].reshape(k, n_case)[:, 2:].max(axis=1),
             "v_err_mean": tm["v_err_max"].reshape(k, n_case)[:, 2:].mean(axis=1),
             "bank_err": tm["bank_err_settled"].reshape(k, n_case)[:, 2:].max(axis=1),
             "h_err_max": tm["h_err_max"].reshape(k, n_case)[:, 2:].max(axis=1),
             "activity": act.reshape(k, n_case)[:, 2:].mean(axis=1), "bad": bad.reshape(k, n_case).sum(axis=1)}
    return table


def current(cfg: dict) -> dict:
    return {name: float(cfg["control"][name.split(".")[0]][name.split(".")[1]]) for name in SEARCH}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--candidates", type=int, default=48)
    ap.add_argument("--gusts", type=int, default=4)
    ap.add_argument("--rounds", type=int, default=2)
    ap.add_argument("--variant", default=None)
    ap.add_argument("--seed", type=int, default=3)
    args = ap.parse_args(argv)
    cfg = load_config(variant=args.variant)
    rng = np.random.default_rng(args.seed)
    best = current(cfg)
    shrink = 1.0
    for rnd in range(args.rounds):
        cands = [dict(best)]
        for _ in range(args.candidates - 1):
            c = {}
            for name, (spread, floor) in SEARCH.items():
                base = best[name] if best[name] > 0 else floor
                c[name] = float(base * np.exp(rng.uniform(-spread, spread) * shrink)) if (best[name] > 0 or rng.random() < 0.5) else 0.0
            cands.append(c)
        tab = evaluate(cfg, cands, args.gusts, seed=args.seed + 17 * rnd)
        order = np.argsort(tab["cost"])
        print(f"round {rnd + 1}: current cost {tab['cost'][0]:.3f}  best {tab['cost'][order[0]]:.3f}")
        for i in list(order[:4]) + [0]:
            print("  " + " ".join(f"{k}={tab[k][i]:.3g}" for k in tab) + ("   <- start" if i == 0 else ""))
        best = cands[int(order[0])]
        shrink *= 0.6
    print("\nbest gains (copy into config/lcg1.yaml):")
    for name, val in best.items():
        print(f"  control.{name}: {val:.4g}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
