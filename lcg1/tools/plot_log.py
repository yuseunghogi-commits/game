#!/usr/bin/env python3
"""Overlay a flight log of fc/lcg1.lua on a simulation scenario (work order 6.8).

    python tools/plot_log.py FLIGHT --sim results/s02_bank_step/timeseries_liquid_full_nominal.csv [-o overlay.png]

FLIGHT is one of
  * a DataFlash log (``.bin``): read with pymavlink if it is installed (``pip install pymavlink``).
    TODO-VERIFY: this path has not been run against a real log (docs/open_items.md);
  * a directory or a file prefix with the CSV exports of the two script messages, ``LCG1.csv`` and ``LCG2.csv``
    (for example ``mavlogdump.py --format csv --types LCG1 flight.bin > LCG1.csv``).  The time column may be
    ``timestamp`` [s], ``TimeUS`` [us], ``time_s`` or ``t_s``; the other columns are the field names of the script:
        LCG1: St, Gd, SM, BT, Bk, XR, XRf, XP, XPf, Thr, Fl, Rem
        LCG2: As, H, Hc, TrE, DeC, DaC, SatR, SatP, Mis, Ent, Mix, Drf

The simulation side is a time-series CSV written by a scenario (``sim/scenarios/common.py:save_run_csv``).

The two time axes are lined up on the same event (``--align``):
  bank    first time the bank target passes half of its largest value (default; the manoeuvre of S2 / S3)
  state   first time the state reaches its highest value (entry to LIQUID_ROLL / LIQUID_FULL)
  none    no shift (use ``--offset``)
The tool prints the RMS difference of each overlaid pair over the common time span and writes one figure.
"""
from __future__ import annotations

import argparse
import csv
import pathlib
import sys

import numpy as np

LCG1 = ("St", "Gd", "SM", "BT", "Bk", "XR", "XRf", "XP", "XPf", "Thr", "Fl", "Rem")
LCG2 = ("As", "H", "Hc", "TrE", "DeC", "DaC", "SatR", "SatP", "Mis", "Ent", "Mix", "Drf")
TIME_COLUMNS = (("timestamp", 1.0), ("TimeUS", 1.0e-6), ("time_s", 1.0), ("t_s", 1.0))

# panel: title, [(flight field, simulation column, label)], flight-only fields
PANELS = (
    ("bank [deg]", (("Bk", "phi_deg", "bank"), ("BT", "phi_cmd_deg", "target")), ()),
    ("roll piston", (("XR", "roll_piston_cmd", "command"), ("XRf", "roll_piston", "position")), ()),
    ("pitch piston", (("XP", "pitch_piston_cmd", "command"), ("XPf", "pitch_piston", "position")), ()),
    ("airspeed [m/s]", (("As", "airspeed_filtered_mps", "filtered"),), ()),
    ("height change [m]", (("H", "altitude_m", "height"),), ()),
    ("throttle", (("Thr", "throttle", "throttle"),), ()),
    ("state / guard", (("St", "mode", "state"), ("Gd", "guard_reason", "guard")), ()),
    ("spray left [mL]", (("Rem", "spray_volume_mL", "volume"),), ()),
)
RELATIVE = {"H"}            # compared as change from the value at the alignment event


def read_csv(path: pathlib.Path) -> dict[str, np.ndarray]:
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    head = [h.strip() for h in rows[0]]
    cols = {h: [] for h in head}
    for row in rows[1:]:
        if len(row) != len(head):
            continue
        for h, v in zip(head, row):
            try:
                cols[h].append(float(v))
            except ValueError:
                cols[h].append(float("nan"))
    return {h: np.asarray(v, dtype=float) for h, v in cols.items()}


def with_time(cols: dict[str, np.ndarray], what: str) -> dict[str, np.ndarray]:
    for name, scale in TIME_COLUMNS:
        if name in cols:
            out = dict(cols)
            out["t"] = cols[name] * scale
            return out
    raise SystemExit(f"{what}: no time column (one of {', '.join(n for n, _ in TIME_COLUMNS)})")


def read_flight_csv(prefix: pathlib.Path) -> dict[str, dict[str, np.ndarray]]:
    out = {}
    for name, fields in (("LCG1", LCG1), ("LCG2", LCG2)):
        cands = [prefix / f"{name}.csv"] if prefix.is_dir() else [pathlib.Path(f"{prefix}{name}.csv"), pathlib.Path(f"{prefix}_{name}.csv")]
        path = next((c for c in cands if c.exists()), None)
        if path is None:
            if name == "LCG1":
                raise SystemExit(f"flight log: {cands[0]} not found")
            continue
        cols = with_time(read_csv(path), str(path))
        missing = [f for f in fields if f not in cols]
        if missing:
            raise SystemExit(f"{path}: columns missing: {', '.join(missing)}")
        out[name] = cols
    return out


def read_flight_bin(path: pathlib.Path) -> dict[str, dict[str, np.ndarray]]:
    try:
        from pymavlink import mavutil      # optional dependency
    except ImportError:
        raise SystemExit("reading a .bin log needs pymavlink (pip install pymavlink), or export LCG1 / LCG2 to CSV")
    log = mavutil.mavlink_connection(str(path))
    rows = {"LCG1": [], "LCG2": []}
    while True:
        msg = log.recv_match(type=["LCG1", "LCG2"])
        if msg is None:
            break
        d = msg.to_dict()
        rows[msg.get_type()].append(d)
    out = {}
    for name, fields in (("LCG1", LCG1), ("LCG2", LCG2)):
        if rows[name]:
            cols = {f: np.array([r[f] for r in rows[name]], dtype=float) for f in fields}
            cols["t"] = np.array([r["TimeUS"] for r in rows[name]], dtype=float) * 1.0e-6
            out[name] = cols
    if "LCG1" not in out:
        raise SystemExit(f"{path}: no LCG1 messages (was the script running, LCG_LOG_DIV >= 1?)")
    return out


def read_flight(path: pathlib.Path) -> dict[str, np.ndarray]:
    """One table on the LCG1 time base (LCG2 fields interpolated onto it)."""
    msgs = read_flight_bin(path) if path.suffix.lower() == ".bin" else read_flight_csv(path)
    out = dict(msgs["LCG1"])
    if "LCG2" in msgs:
        for f in LCG2:
            out[f] = np.interp(out["t"], msgs["LCG2"]["t"], msgs["LCG2"][f])
    return out


def event_time(t: np.ndarray, target: np.ndarray, state: np.ndarray, how: str) -> float:
    if how == "none":
        return 0.0
    if how == "state":
        top = np.nanmax(state)
        idx = np.argmax(state >= top) if top > 0 else 0
        return float(t[idx])
    big = np.nanmax(np.abs(target))
    if not big > 0:
        raise SystemExit("--align bank: the bank target never leaves zero; use --align state or none")
    return float(t[np.argmax(np.abs(target) >= 0.5 * big)])


def compare(flight: dict, sim: dict, align: str = "bank", offset: float = 0.0, span: tuple[float, float] = (-10.0, 60.0)) -> dict:
    """Shift both to the alignment event and return the overlaid series and their RMS differences."""
    tf = flight["t"] - event_time(flight["t"], flight["BT"], flight["St"], align) - offset
    ts = sim["t"] - event_time(sim["t"], sim["phi_cmd_deg"], sim["mode"], align)
    lo, hi = max(tf.min(), ts.min(), span[0]), min(tf.max(), ts.max(), span[1])
    if hi <= lo:
        raise SystemExit("flight log and simulation do not overlap in time after the alignment")
    grid = np.arange(lo, hi, 0.1)
    pairs, rms = {}, {}
    for _, items, _ in PANELS:
        for field, column, _ in items:
            if field not in flight or column not in sim:
                continue
            a, b = np.interp(grid, tf, flight[field]), np.interp(grid, ts, sim[column])
            if field in RELATIVE:
                a, b = a - np.interp(0.0, tf, flight[field]), b - np.interp(0.0, ts, sim[column])
            pairs[field] = (a, b)
            rms[field] = float(np.sqrt(np.nanmean((a - b) ** 2)))
    return {"t": grid, "pairs": pairs, "rms": rms}


def plot(result: dict, path: pathlib.Path, title: str) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    shown = [(name, [(f, lab) for f, _, lab in items if f in result["pairs"]]) for name, items, _ in PANELS]
    shown = [(name, items) for name, items in shown if items]
    fig, axes = plt.subplots(len(shown), 1, figsize=(9.0, 1.7 * len(shown) + 0.8), sharex=True)
    styles = ("-", "--")
    for ax, (name, items) in zip(np.atleast_1d(axes), shown):
        for (field, lab), ls in zip(items, styles):
            a, b = result["pairs"][field]
            ax.plot(result["t"], a, color="#d1242f", ls=ls, lw=1.2, label=f"flight: {lab}")
            ax.plot(result["t"], b, color="#1f6feb", ls=ls, lw=1.2, label=f"simulation: {lab}")
        ax.set_ylabel(name, fontsize=8)
        ax.grid(alpha=0.3)
        ax.tick_params(labelsize=8)
        ax.legend(fontsize=6, ncol=4, loc="upper right", frameon=False)
    np.atleast_1d(axes)[-1].set_xlabel("time from the alignment event [s]", fontsize=8)
    fig.suptitle(title, fontsize=9)
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Overlay a flight log of fc/lcg1.lua on a simulation scenario")
    ap.add_argument("flight", help=".bin log, or directory / file prefix of LCG1.csv and LCG2.csv")
    ap.add_argument("--sim", required=True, help="time-series CSV of a simulation scenario")
    ap.add_argument("-o", "--out", default=None, help="figure to write (default: <flight>_vs_sim.png next to the flight log)")
    ap.add_argument("--align", choices=("bank", "state", "none"), default="bank")
    ap.add_argument("--offset", type=float, default=0.0, help="extra shift of the flight log [s]")
    ap.add_argument("--span", type=float, nargs=2, default=(-10.0, 60.0), metavar=("FROM", "TO"), help="time span about the event [s]")
    args = ap.parse_args(argv)
    fpath, spath = pathlib.Path(args.flight), pathlib.Path(args.sim)
    flight = read_flight(fpath)
    sim = with_time(read_csv(spath), str(spath))
    res = compare(flight, sim, args.align, args.offset, tuple(args.span))
    out = pathlib.Path(args.out) if args.out else (fpath if fpath.is_dir() else fpath.parent) / f"{fpath.stem}_vs_sim.png"
    plot(res, out, f"flight {fpath.name} (red) on simulation {spath.parent.name}/{spath.name} (blue)")
    print(f"common span {res['t'][0]:.1f} .. {res['t'][-1]:.1f} s about the event; RMS difference flight - simulation:")
    for field, value in res["rms"].items():
        print(f"  {field:4s} {value:8.3f}")
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
