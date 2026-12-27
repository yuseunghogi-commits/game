#!/usr/bin/env python3
"""Makes the recorded movements of those who go on two feet (YRMotionData.inl) from the 100STYLE dataset.

  python3 recordings.py <folder with the .bvh files and Frame_Cuts.csv> <YRMotionData.inl>

100STYLE is by Ian Mason, Sebastian Starke and Taku Komura, CC BY 4.0, https://doi.org/10.5281/zenodo.8127870 (CREDITS.md).
Needs numpy. For each recording it works out where somebody goes and which way they face, the turns of 19 bones as seen from
there, how far the hips are off their usual place, and which foot stands. Then it chooses the stretches that show the most
(slow and quick, straight and round corners, starting and stopping) and writes them as text the game can read (YRMotion.cpp).
"""
import csv, os, sys, zlib
from concurrent.futures import ProcessPoolExecutor
import numpy as np

# recording, seconds that are kept, and whether it may be mirrored; ID stands, FW walks, FR runs, TR1 changes from one to the other.
# The order is the order of enum Reel in YRMotionReels.inl.
WISHES = """
Neutral_ID 12 both         Neutral_FW 26 both         HandsInPockets_ID 10 both  HandsInPockets_FW 17 both
OnPhoneRight_ID 10 one     OnPhoneRight_FW 19 one     ArmsFolded_ID 10 both      ArmsFolded_FW 17 both
Depressed_ID 10 both       Depressed_FW 17 both       Old_ID 10 both             Old_FW 17 both
Heavyset_ID 10 both        Heavyset_FW 17 both        Strutting_ID 10 both       Strutting_FW 17 both
Stiff_ID 12 both           Stiff_FW 20 both           Rushed_FW 14 both          Rushed_FR 22 both
Angry_ID 8 both            Angry_FW 16 both           Angry_FR 22 both           Angry_TR1 14 both
BentForward_ID 12 both     BentForward_FW 15 both     BentForward_FR 30 both     InTheDark_ID 12 both
InTheDark_FW 22 both       Elated_ID 12 both          Elated_FW 20 both          Elated_FR 28 both
Elated_TR1 14 both         DragRightLeg_ID 10 one     DragRightLeg_FW 15 one     DragRightLeg_FR 24 one
Drunk_ID 12 both           Drunk_FR 30 both           LimpLeft_FW 20 one         LimpLeft_FR 22 one
"""

# ---------------------------------------------------------------- the recordings' skeleton
NAMES = "Hips Chest Chest2 Chest3 Chest4 Neck Head RCol RSh REl RWr LCol LSh LEl LWr RHip RKn RAn RToe LHip LKn LAn LToe".split()
AT = {name: k for k, name in enumerate(NAMES)}
PARENT = [-1, 0, 1, 2, 3, 4, 5, 4, 7, 8, 9, 4, 11, 12, 13, 0, 15, 16, 17, 0, 19, 20, 21]
LEG = .4374 + .4321  # m, of whoever was recorded
# the bones the game keeps, each with the one it hangs from
KEEP = [("Hips", None), ("Chest2", "Hips"), ("Chest4", "Chest2"), ("Neck", "Chest4"), ("Head", "Neck"),
        ("LCol", "Chest4"), ("LSh", "LCol"), ("LEl", "LSh"), ("LWr", "LEl"), ("RCol", "Chest4"), ("RSh", "RCol"), ("REl", "RSh"), ("RWr", "REl"),
        ("LHip", "Hips"), ("LKn", "LHip"), ("LAn", "LKn"), ("RHip", "Hips"), ("RKn", "RHip"), ("RAn", "RKn")]


def about(axis, a):
    c, s, o, z = np.cos(a), np.sin(a), np.ones_like(a), np.zeros_like(a)
    m = {"x": [o, z, z, z, c, -s, z, s, c], "y": [c, z, s, z, o, z, -s, z, c], "z": [c, -s, z, s, c, z, z, z, o]}[axis]
    return np.stack(m, -1).reshape(a.shape + (3, 3))


def load(folder, style, kind):
    """Which way every joint is turned, and where it is, in metres, sixty times a second."""
    lines = open(os.path.join(folder, f"{style}_{kind}.bvh")).read().split("\n")
    off, end, first = [], False, 0
    for first, line in enumerate(lines):
        w = line.split()
        if not w: continue
        if w[0] == "End": end = True
        if w[0] == "OFFSET":
            if not end: off.append([float(x) for x in w[1:]])
            end = False
        if w[0] == "MOTION": break
    with open(os.path.join(folder, "Frame_Cuts.csv")) as f: cut = {r["STYLE_NAME"]: r for r in csv.DictReader(f)}[style]
    a, b = int(cut[kind + "_START"]), int(cut[kind + "_STOP"])
    rows = np.array([np.array(line.split(), float) for line in lines[first + 3 + a:first + 3 + b] if line.strip()])
    off = np.array(off) / 100
    assert len(off) == len(NAMES)
    e = np.radians(rows[:, 3:]).reshape(len(rows), len(NAMES), 3)
    own = about("y", e[..., 0]) @ about("x", e[..., 1]) @ about("z", e[..., 2])
    turn, at = np.empty_like(own), np.empty((len(rows), len(NAMES), 3))
    for j, p in enumerate(PARENT):
        if p < 0: turn[:, j], at[:, j] = own[:, j], rows[:, :3] / 100
        else: turn[:, j], at[:, j] = turn[:, p] @ own[:, j], at[:, p] + np.einsum("nab,b->na", turn[:, p], off[j])
    return turn, at


def quaternion(m):
    t = np.trace(m, axis1=-2, axis2=-1)
    q = np.empty(m.shape[:-2] + (4,))
    largest = np.stack([t, m[..., 0, 0], m[..., 1, 1], m[..., 2, 2]], -1).argmax(-1)
    for k in range(4):
        s = largest == k
        if not s.any(): continue
        n = m[s]
        if k == 0:
            r = np.sqrt(1 + t[s])
            q[s] = np.stack([r / 2, (n[:, 2, 1] - n[:, 1, 2]) / (2 * r), (n[:, 0, 2] - n[:, 2, 0]) / (2 * r), (n[:, 1, 0] - n[:, 0, 1]) / (2 * r)], -1)
            continue
        i, j, l = k - 1, k % 3, (k + 1) % 3
        r = np.sqrt(1 + n[:, i, i] - n[:, j, j] - n[:, l, l])
        o = np.empty((len(n), 4))
        o[:, 0] = (n[:, l, j] - n[:, j, l]) / (2 * r)
        o[:, 1 + i], o[:, 1 + j], o[:, 1 + l] = r / 2, (n[:, j, i] + n[:, i, j]) / (2 * r), (n[:, l, i] + n[:, i, l]) / (2 * r)
        q[s] = o
    return q


# ---------------------------------------------------------------- one recording, as it is seen by whoever moves like that
def smooth(x, n):
    n |= 1
    k = np.hanning(n + 2)[1:-1]
    k /= k.sum()
    y = x.reshape(len(x), -1)
    p = np.concatenate([2 * y[:1] - y[n // 2:0:-1], y, 2 * y[-1:] - y[-2:-n // 2 - 1:-1]])
    return np.stack([np.convolve(p[:, c], k, "valid") for c in range(y.shape[1])], 1).reshape(x.shape)


def unit(v): return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def clean(c, least, gap):
    """Without gaps shorter than `gap` and without stretches shorter than `least`."""
    c = c.copy()
    for value, n in ((False, gap), (True, least)):
        for a, b in stretches(c == value, 1):
            if b - a < n and a > 0 and b < len(c): c[a:b] = not value
    return c


def stretches(good, least):
    i, out = 0, []
    while i < len(good):
        j = i
        while j < len(good) and good[j] == good[i]: j += 1
        if good[i] and j - i >= least: out.append((i, j))
        i = j
    return out


def seen(folder, name):
    style, kind = name.split("_")
    stands, wide = kind == "ID", 39 if kind == "FR" else 49
    turn, at = load(folder, style, kind)
    n = len(at)
    floor = 20 if stands else 2
    low_ankle = np.percentile(at[:, [AT["LAn"], AT["RAn"]], 1], floor)
    low_toe = np.percentile(at[:, [AT["LToe"], AT["RToe"]], 1], floor)
    # it faces where its hips and shoulders do
    s = unit((at[:, AT["LSh"]] - at[:, AT["RSh"]])[:, [0, 2]])
    h = unit((at[:, AT["LHip"]] - at[:, AT["RHip"]])[:, [0, 2]])
    f = unit(smooth(unit(np.stack([-s[:, 1], s[:, 0]], 1) * .5 + np.stack([-h[:, 1], h[:, 0]], 1) * .5), 35))
    faces = np.unwrap(np.arctan2(f[:, 0], f[:, 1]))
    hip = at[:, 0][:, [0, 2]]
    way = np.gradient(smooth(hip, wide), axis=0) * 60
    speed = np.linalg.norm(way, axis=1)
    # one who runs a bend looks into it: the root looks where it goes, the body turns before it
    off = (np.arctan2(way[:, 0], way[:, 1]) - faces + np.pi) % (2 * np.pi) - np.pi
    goes = np.clip((speed - .35) / .6, 0, 1)
    goes = goes * goes * (3 - 2 * goes)
    fit = (np.abs(off) < 1.15) | (speed < .30)
    if not stands: faces = faces + smooth(np.where(fit, off, 0) * goes, 21)
    feet = (at[:, AT["LAn"]] + at[:, AT["RAn"]])[:, [0, 2]] / 2
    ahead = np.stack([np.sin(faces), np.cos(faces)], 1)
    right = np.stack([-ahead[:, 1], ahead[:, 0]], 1)
    middle = [((feet - hip) * right).sum(1).mean(), ((feet - hip) * ahead).sum(1).mean()]
    root = smooth(hip + right * middle[0] + ahead * middle[1], wide)
    v = np.gradient(root, axis=0) * 60
    gains = np.gradient(smooth(v, 25), axis=0) * 60
    turns = np.gradient(smooth(faces, 15)) * 60
    # whoever was recorded ran in circles: that lean is taken out, the game leans into bends itself
    lean = np.zeros(n) if stands else np.arctan2((gains * right).sum(1), 9.81)
    z, o = np.zeros(n), np.ones(n)
    c, s = np.cos(faces), np.sin(faces)
    ours = np.diag([-1., 1, -1])  # it looks along -z, with x to its right
    here = np.einsum("ab,nbc->nac", ours, np.stack([c, z, -s, z, o, z, s, z, c], -1).reshape(-1, 3, 3))
    c, s = np.cos(lean), np.sin(lean)
    here = np.einsum("nab,nbc->nac", np.stack([c, -s, z, s, c, z, z, z, o], -1).reshape(-1, 3, 3), here)
    from_ = np.stack([root[:, 0], z, root[:, 1]], 1)
    turn = np.einsum("nab,njbc,cd->njad", here, turn, ours)
    hips = np.einsum("nab,nb->na", here, at[:, 0] - from_)
    q = np.stack([quaternion(turn[:, AT[j]] if p is None else np.einsum("nba,nbc->nac", turn[:, AT[p]], turn[:, AT[j]])) for j, p in KEEP], 1)
    q[q[..., 0] < 0] *= -1
    shift = (hips - [0, low_ankle + LEG, 0]) / LEG
    # a foot stands while its heel or its ball is low and slow
    down = []
    for side in "LR":
        heel, ball = at[:, AT[side + "An"]], at[:, AT[side + "Toe"]]
        slow = .28 + .16 * np.linalg.norm(v, axis=1)
        a, b = (np.linalg.norm(smooth(np.gradient(p, axis=0) * 60, 5), axis=1) for p in (heel, ball))
        down.append(clean(((b < slow) & (ball[:, 1] < low_toe + .035)) | ((a < slow) & (heel[:, 1] < low_ankle + .035)), 5, 4))
    goes = np.stack([(v * right).sum(1), -(v * ahead).sum(1)], 1) / LEG
    good = np.ones(n, bool) if stands else (np.abs(goes[:, 0]) < .25 + .30 * np.maximum(-goes[:, 1], 0)) & (goes[:, 1] < .10) & fit
    # thirty a second are enough
    for i in range(1, n): q[i][(q[i] * q[i - 1]).sum(1) < 0] *= -1
    q, shift, k = unit(smooth(q, 3)), smooth(shift, 3), np.arange(0, n, 2)
    q = q[k]
    q[q[..., 0] < 0] *= -1
    return dict(q=q.astype(np.float32), shift=shift[k].astype(np.float32), v=goes[k].astype(np.float32), w=turns[k].astype(np.float32),
                down=np.stack(down, 1)[k], good=clean(good, 20, 6)[k])


# ---------------------------------------------------------------- the stretches that show the most
def choose(z, stands, seconds, both):
    n, want = len(z["w"]), int(seconds * 30)
    if stands:  # the quiet middle of it
        m = min(want, n - 10)
        moves = np.abs(np.diff(z["q"].reshape(n, -1), axis=0)).sum(1)
        a = int(np.argmin(np.convolve(moves, np.ones(m - 1), "valid"))) if n > m else 0
        return [(a, a + m)]
    good, speed, turns = stretches(z["good"], 36), -z["v"][:, 1], z["w"]
    usual = np.median(speed[z["good"]])
    gains = np.gradient(np.convolve(np.pad(speed, 7, "edge"), np.ones(15) / 15, "valid")) * 30 / usual
    by_speed = np.digitize(speed / usual, [.15, .45, .75, .95, 1.12, 1.3])
    by_turn = np.digitize(np.abs(turns), [.25, .7, 1.3, 2.2]) if both else np.digitize(turns, [-1.3, -.5, -.2, .2, .5, 1.3])
    cell = by_speed * 21 + by_turn * 3 + np.digitize(gains, [-.8, .8])
    have, taken = np.zeros(cell.max() + 1), np.zeros(n, bool)
    windows = [(a + k, min(a + k + 75, b)) for a, b in good for k in range(0, max(1, b - a - 37), 8)]
    while taken.sum() < want:
        best = None
        for a, b in windows:
            new = ~taken[a:b]
            m = new.sum()
            if m < 15: continue
            then = have + np.bincount(cell[a:b][new], minlength=len(have))
            touches = (a > 0 and taken[a - 1]) or (b < n and taken[b]) or not new.all()
            gain = (np.sqrt(then).sum() - np.sqrt(have).sum()) / (m + (0 if touches else 22))
            if best is None or gain > best[0]: best = (gain, a, b, then)
        if best is None: break
        _, a, b, have = best
        taken[a:b] = True
    joined = []
    for a, b in stretches(taken, 1):
        if joined and a - joined[-1][1] < 20 and z["good"][joined[-1][1]:a].all(): joined[-1] = (joined[-1][0], b)
        else: joined.append((a, b))
    return joined


# ---------------------------------------------------------------- as text
DIGITS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+,-./:;<=>@[]^_`{|}"
SMALL = 80  # from here on: three digits of 64 behind a '~'


def text(rows, order):
    """Column by column, as the differences of the differences."""
    d = np.diff(rows, order, axis=0, prepend=np.zeros((order, rows.shape[1]), int)) if order else rows
    out = []
    for r in d.T.ravel():
        m = 2 * r if r >= 0 else -2 * r - 1
        out.append(DIGITS[m] if m < SMALL else "~" + DIGITS[(m >> 12) & 63] + DIGITS[(m >> 6) & 63] + DIGITS[m & 63])
    return "".join(out)


def packed(z, a, b):
    q = z["q"][a:b].astype(float)
    for i in range(1, len(q)): q[i][(q[i] * q[i - 1]).sum(1) < 0] *= -1
    q[:, q[0, :, 0] < 0] *= -1
    assert q[..., 0].min() > .02
    rows = np.concatenate([q[:, :, 1:].reshape(len(q), -1) * 300, z["shift"][a:b] * 600, z["v"][a:b] * 60, z["w"][a:b, None] * 30], 1)
    feet = z["down"][a:b, 0].astype(int) + 2 * z["down"][a:b, 1].astype(int)
    return text(np.rint(rows).astype(int), 2) + text(feet[:, None], 0)


def one(job):
    folder, name, seconds, both = job
    z = seen(folder, name)
    kept = choose(z, name.endswith("_ID"), seconds, both)
    return name, both, [(b - a, packed(z, a, b)) for a, b in kept]


def main():
    if len(sys.argv) != 3: raise SystemExit(__doc__)
    w = WISHES.split()
    jobs = [(sys.argv[1], w[k], float(w[k + 1]), w[k + 2] == "both") for k in range(0, len(w), 3)]
    body, takes = "", []
    with ProcessPoolExecutor() as pool:
        for name, both, kept in pool.map(one, jobs):
            reel = "k" + name.replace("_ID", "Stand").replace("_FW", "Walk").replace("_FR", "Run").replace("_TR1", "Change")
            for frames, t in kept:
                takes.append(f'{{Reel::{reel}, {frames}, {"true" if both else "false"}}}')
                body += t
            print(f"{reel:24s} {len(kept):2d} stretches, {sum(f for f, _ in kept) / 30:5.1f} s", flush=True)
    with open(sys.argv[2], "w") as f:
        f.write("// Made by Tools/Recordings/recordings.py from the 100STYLE dataset (CC BY 4.0, CREDITS.md): do not edit. For each stretch\n"
                "// of a recording the turns of 19 bones, the shift of the hips, the way of the body and which feet stand, as text.\n")
        f.write("const Stretch0 kStretches[] = {" + ", ".join(takes) + "};\n")
        f.write("const char* const kText[] = {\n" + ",\n".join('"' + body[k:k + 15000] + '"' for k in range(0, len(body), 15000)) + "};\n")
    print(f"{len(takes)} stretches, {len(body)} characters, {len(zlib.compress(body.encode(), 9))} bytes packed")


if __name__ == "__main__": main()
