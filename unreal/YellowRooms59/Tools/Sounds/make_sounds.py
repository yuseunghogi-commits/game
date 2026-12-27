#!/usr/bin/env python3
"""Makes the sounds that come from recordings (all CC0, listed in sources.txt) and the buzz of the lamps.

  python3 make_sounds.py <folder with the unpacked recordings> <Content/SourceArt> [name ...]

Needs numpy and ffmpeg. Everything is mono, 24 kHz (12 where nothing is lost by it), 16 bit. Loops are worked out on a ring, so they have no seam.
The one-shots are nearly dry: the game adds the room (YRAcoustics.h). Those that come from far away carry their own.
"""
import glob, os, subprocess, sys, wave, zlib
import numpy as np

R = 24000
SRC, OUT = sys.argv[1], sys.argv[2]
ONLY = set(sys.argv[3:])


# ---------------------------------------------------------------- tools
def rec(path, start=0.0, length=None):
    """A recording, or a stretch of it."""
    found = sorted(glob.glob(os.path.join(SRC, path)))
    if not found: raise SystemExit("missing recording: " + path)
    cut = ["-ss", str(start)] + (["-t", str(length)] if length else [])
    raw = subprocess.run(["ffmpeg", "-v", "error", *cut, "-i", found[0], "-ac", "1", "-ar", str(R), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, "<f4").astype(np.float64)
    return x / (np.abs(x).max() + 1e-9)

def n(s): return int(round(s * R))
def sil(s): return np.zeros(n(s))

def speed(x, k):
    """Played k times as fast: higher and shorter, as a tape would. k may be a curve over the sound."""
    if np.isscalar(k): at = np.arange(0, len(x) - 1, k)
    else:
        k = np.interp(np.linspace(0, 1, 512), np.linspace(0, 1, len(k)), k)
        at, p = [], 0.0
        while p < len(x) - 1: at.append(p); p += k[int(511 * p / len(x))]
        at = np.array(at)
    if np.max(k) > 1: x = ring_or_line(x, lambda f: 1 / (1 + (f / (.45 * R / np.max(k))) ** 12) ** .5)
    return np.interp(at, np.arange(len(x)), x)

def ring_or_line(x, gain, ring=False):
    pad = 0 if ring else 2400
    y = np.concatenate([x, np.zeros(pad)])
    return np.fft.irfft(np.fft.rfft(y) * gain(np.fft.rfftfreq(len(y), 1 / R)), len(y))[:len(x)]

def hp(x, f, o=4, ring=False): return ring_or_line(x, lambda q: (q / f) ** o / (1 + (q / f) ** (2 * o)) ** .5, ring)
def lp(x, f, o=4, ring=False): return ring_or_line(x, lambda q: 1 / (1 + (q / f) ** (2 * o)) ** .5, ring)
def bell(x, f, db, wide=1.0, ring=False):
    return ring_or_line(x, lambda q: 10 ** (db / 20 * np.exp(-(np.log2(np.maximum(q, 1) / f) / wide) ** 2)), ring)

def fade(x, a=.004, b=.05):
    x = x.copy(); i, j = min(len(x), n(a)), min(len(x), n(b))
    x[:i] *= np.sin(np.linspace(0, np.pi / 2, i)) ** 2; x[len(x) - j:] *= np.cos(np.linspace(0, np.pi / 2, j)) ** 2
    return x

def level(x, rms):
    """Set by its loud stretches, not by its highest peak: that is what an ear goes by."""
    h = n(.03); e = np.sqrt(np.convolve(x * x, np.ones(h) / h, "same")); loud = np.sqrt(np.mean(np.sort(e)[-max(1, len(e) // 4):] ** 2))
    return x * rms / (loud + 1e-9)

def press(x, hard=1.0): return np.tanh(x * hard) / np.tanh(hard)

def mix(length, *parts):
    """parts: (at, sound, gain)"""
    v = np.zeros(n(length))
    for at, s, g in parts:
        i = n(at); s = s[:max(0, len(v) - i)]; v[i:i + len(s)] += g * s
    return v

def rng(name): return np.random.default_rng(zlib.crc32(name.encode()))

def quiet(x, under=.03, soft=.02):
    """Shuts a recording's own hiss off between its sounds."""
    h = n(soft); e = np.sqrt(np.convolve(x * x, np.ones(h) / h, "same")); g = np.clip((e - under) / under, 0, 1)
    return x * np.convolve(g, np.ones(h) / h, "same")

def room(seconds, dark, seed, early=.012, gap=.0):
    """How a room answers: separate early walls, then a tail that loses its high notes first."""
    g = np.random.default_rng(seed); m = n(seconds * 1.1); t = np.arange(m) / R; f = np.fft.rfftfreq(m, 1 / R)
    tail = np.zeros(m)
    for lo, hi in ((60, 250), (250, 700), (700, 1800), (1800, 4500), (4500, 11000)):
        band = np.fft.irfft(np.fft.rfft(g.standard_normal(m)) * ((f >= lo) & (f < hi)), m)
        last = seconds / (1 + (np.sqrt(lo * hi) / dark) ** 1.2)
        tail += band * 10 ** (-3 * t / last)
    tail[:n(early * 2)] *= np.linspace(0, 1, n(early * 2)); tail /= np.sqrt(np.sum(tail ** 2))
    for k in range(7):
        at = n(early * (1 + 1.4 * k * g.uniform(.6, 1.2)))
        if at < m: tail[at] += g.choice([-1, 1]) * .32 * .78 ** k
    return np.concatenate([np.zeros(n(gap)), tail])

def within(x, ir, wet, dry=1.0, ring=False, tail=None):
    if ring:
        h = np.zeros(len(x)); 
        for i in range(0, len(ir), len(x)): h[:len(ir[i:i + len(x)])] += ir[i:i + len(x)]
        return dry * x + wet * np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(h), len(x))
    m = len(x) + len(ir); y = np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(ir, m), m) * wet; y[:len(x)] += dry * x
    return y[:n(tail)] if tail else y

def cloth_of(x, seconds, seed, grain=1.6, flat=True):
    """A long even sound without an end, out of a short recording: overlapping pieces from anywhere in it, laid round a ring."""
    g = np.random.default_rng(seed); N = n(seconds); v = np.zeros(N); L = min(n(grain), len(x) - 1); hop = L // 4; w = np.sin(np.linspace(0, np.pi, L)) ** 1
    count = N // hop; at = np.linspace(0, N, count, endpoint=False).astype(int)
    for i in at:
        s = int(g.integers(0, max(1, len(x) - L))); p = x[s:s + L]
        if flat: p = p / (np.sqrt(np.mean(p * p)) + 1e-9)
        v[(i + np.arange(L)) % N] += p * w
    return v / np.sqrt(np.mean(v * v))

def slow(N, seed, most=5):
    """A slow curve round the ring, about -1 to 1."""
    g = np.random.default_rng(seed); t = np.arange(N) / N; v = sum(g.uniform(.4, 1) / k ** .5 * np.sin(2 * np.pi * (k * t + g.random())) for k in range(1, most + 1))
    return v / np.abs(v).max()

def drop_in(v, at, s, g):
    i = n(at); v[(i + np.arange(len(s))) % len(v)] += g * s


MADE = {}
def sound(name, rms, loop=False, end=.06, top=.92, half=False):
    """half: kept at 12 kHz, for what has nothing up there anyway"""
    def keep(fn):
        names = [name] if isinstance(name, str) else list(name)
        if ONLY and not ONLY & set(names): return fn
        got = fn(); got = [got] if isinstance(name, str) else got
        for nm, x in zip(names, got):
            x = hp(x, 28, 3, ring=loop); x = x - x.mean()
            x = x * rms / np.sqrt(np.mean(x * x)) if loop else level(x, rms)
            if half: x = lp(x, 5200, 12, ring=loop)[::2]
            p = np.abs(x).max()
            if p > top: # only the highest peaks are rounded off
                k = .6 * top; a = np.abs(x); x = np.where(a > k, np.sign(x) * (k + (top - k) * np.tanh((a - k) / (top - k))), x)
            if not loop: x = fade(x, .0015 / (1 + half), end / (1 + half)); x[-1] = 0
            q = np.round(x * 32767).astype("<i2")
            with wave.open(os.path.join(OUT, "S_YR" + nm + ".wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R // (1 + half)); w.writeframes(q.tobytes())
            MADE[nm] = len(q)
            print(f"{nm:18s} {len(q) * (1 + half) / R:5.2f} s  peak {np.abs(x).max():.2f}")
        return fn
    return keep


# ---------------------------------------------------------------- the lamps
def ballast(seconds, seed, bright, rattle):
    """An old lamp's choke: its iron is pulled twice in every swing of the 60 Hz mains, and the case it is screwed to rings along.
    What makes it a buzz and not a tone: dozens of overtones up to a few kHz, none of them quite steady, and a rattle that differs from pull to pull."""
    g = np.random.default_rng(seed); N = n(seconds); t = np.arange(N) / R; v = np.zeros(N)
    rings = [(g.uniform(260, 420), 1.6), (g.uniform(700, 1100), 1.3), (g.uniform(1700, 2600), 1.0 * bright), (g.uniform(3300, 4600), .55 * bright)]
    wander = .35 * slow(N, seed + 1, 4) # the mains is never quite 60 Hz
    for k in range(1, 72):
        f = 60 * k
        a = k ** -.55 * (1 if k % 2 == 0 else .10) / (1 + (f / 3800) ** 3) * (.55 + sum(q * np.exp(-(np.log2(f / c) / .28) ** 2) for c, q in rings)) * g.uniform(.45, 1.25)
        v += a * (1 + .30 * slow(N, seed + 10 + k, 6)) * np.sin(2 * np.pi * f * t + wander * k + g.uniform(0, 6.283))
    v /= np.sqrt(np.mean(v * v))
    # loose sheet metal: noise let through for a moment at every pull
    pull = np.maximum(0, np.sin(2 * np.pi * 60 * t + wander)) ** 10 + .8 * np.maximum(0, -np.sin(2 * np.pi * 60 * t + wander)) ** 10
    h = ring_or_line(g.standard_normal(N), lambda q: np.exp(-(np.log2(np.maximum(q, 1) / 2900) / .75) ** 2), True); h /= np.sqrt(np.mean(h * h))
    return v + rattle * h * (pull * (1.0 + .5 * slow(N, seed + 5, 7)) + .10)

@sound("LampLoop", .16, loop=True)
def _(): # one lamp, from right under it
    return ballast(6, 41, 1.0, .55)

@sound("HumLoop", .125, loop=True)
def _(): # all the lamps of a floor at once, from everywhere: no single one stands out, the carpet and the ceiling have eaten the edge
    N = n(12); v = np.zeros(N)
    for k in range(5): v += np.roll(ballast(12, 100 + 31 * k, .55, .45), int(N * .19 * k)) * (1 - .1 * k)
    v = within(v / 2.2, room(.7, 1500, 3), .9, .35, ring=True); v = lp(v, 2600, 1.2, True); v = bell(v, 120, 4, .5, True)
    air = cloth_of(rec("general-household-sound-effects/airconditioner01.wav", 2, 34), 12, 5)
    return v / np.sqrt(np.mean(v * v)) + .30 * hp(lp(air, 900, 1, True), 70, 2, True)

@sound("Flicker", .20, end=.04)
def _(): # the starter's click, the arc that catches and lets go
    z = rec("electric-buzz/buzz_0.ogg"); c = rec("7-mechanical-clicks-and-buzzes/x/mechanical/mechanical_clicks-05.flac"); b = ballast(1, 77, 1.3, 1.4)[:n(.5)]
    gate = np.zeros(n(.5))
    for a, d, k in ((.0, .05, .7), (.085, .03, .5), (.16, .11, 1), (.31, .04, .6), (.39, .09, .4)): gate[n(a):n(a + d)] = k
    gate = np.convolve(gate, np.ones(60) / 60, "same")
    return mix(.5, (0, hp(c[:n(.12)], 500), .9), (.158, hp(c[:n(.1)], 700), .6), (0, b * gate, .22), (0, hp(z[:n(.5)], 900)[:n(.5)] * gate[:len(z[:n(.5)])], .5))


# ---------------------------------------------------------------- the air of the places
def plant(seconds, seed, dark=700): # a building's own machines, behind walls
    a = cloth_of(rec("steam-boiler-sound-loop/generator_loop.wav"), seconds, seed, 2.2); b = cloth_of(rec("general-household-sound-effects/airconditioner01.wav", 2, 34), seconds, seed + 1)
    return lp(a, dark, 1.5, True), b

@sound("RoomLoop", .070, loop=True, half=True)
def _(): # Level 0: dead air over miles of carpet, a fan somewhere that cannot be found
    a, b = plant(16, 11, 220); N = len(a); far = lp(cloth_of(rec("droning-sound-effects/drone54.wav", 1, 24), 16, 12, 4), 260, 2, True)
    v = .7 * lp(b, 420, 1, True) * (1 + .25 * slow(N, 1)) + .5 * a * (1 + .5 * slow(N, 2, 3)) + .45 * far * (1 + .7 * slow(N, 3, 3))
    return within(v, room(1.1, 700, 14), .6, .7, ring=True)

@sound("GarageLoop", .105, loop=True, half=True)
def _():
    a, b = plant(16, 21, 260); N = len(a); fan = cloth_of(rec("airvent-loop/airvent-large-loop.wav"), 16, 22, 2.5)
    v = .8 * a * (1 + .3 * slow(N, 4, 3)) + .5 * lp(b, 500, 1, True) + .4 * lp(fan, 600, 1, True) * (1 + .5 * slow(N, 5, 4))
    return within(v, room(3.6, 900, 23, .03), .9, .5, ring=True)

@sound("PipeLoop", .105, loop=True, half=True)
def _():
    a, b = plant(16, 31, 500); N = len(a); boil = cloth_of(rec("general-household-sound-effects/boilingwater01.wav", 1, 20), 16, 32, 1.2); steam = hp(b, 1400, 2, True)
    v = .9 * a * (1 + .25 * slow(N, 6, 4)) + .35 * lp(b, 700, 1, True) + .06 * steam / np.sqrt(np.mean(steam ** 2)) * (1 + .8 * slow(N, 7, 6)) + .12 * lp(hp(boil, 180, 2, True), 1300, 2, True)
    creak = rec("tree-creaking/tree_creak.flac", 0, 2.4); low = lp(speed(creak, .55), 1500)
    v = within(v, room(1.9, 1200, 33, .009), .8, .6, ring=True) / 1.1
    w = np.zeros(N); drop_in(w, 6.3, fade(low, .05, .4), .8); return v + .25 * within(w, room(2.4, 900, 34), 1.0, .2, ring=True) # pipes that give a little

@sound("InnLoop", .070, loop=True, half=True)
def _(): # a thick carpet, a lift shaft, somebody's ventilation
    a, b = plant(16, 41, 180); N = len(a)
    v = .55 * a + .8 * lp(b, 330, 1, True) * (1 + .2 * slow(N, 8)); v = within(v, room(.6, 900, 43), .5, .8, ring=True)
    w = np.zeros(N); boards = rec("tree-creaking/tree_creak.flac", 2.6, 1.2); drop_in(w, 9.7, fade(lp(boards, 1400), .05, .3), .6)
    return v + .12 * within(w, room(1.2, 700, 44), 1, .2, ring=True)

@sound("SchoolLoop", .070, loop=True, half=True)
def _():
    a, b = plant(16, 51, 260); N = len(a)
    return within(.5 * a + .7 * lp(b, 620, 1, True) * (1 + .25 * slow(N, 9)), room(2.2, 1300, 53, .02), .9, .4, ring=True)

@sound("SchoolChildren", .06, loop=True, half=True)
def _(): # a playground that is always behind one more wall
    c = quiet(hp(rec("children-voices/children.wav"), 220), .02); g = np.random.default_rng(61); N = n(16); v = np.zeros(N); crowd = rec("crowd-shoutingspeaking-ambience/crowd_shouting_0.ogg", 1, 24)
    for k in range(15):
        s = g.uniform(0, 5.5); d = g.uniform(1.3, 2.6); drop_in(v, g.uniform(0, 16), fade(speed(c[n(s):n(s + d)], g.uniform(.80, 1.02)), .25, .5), g.uniform(.4, 1))
    v = v / np.sqrt(np.mean(v * v)) + .22 * lp(hp(cloth_of(crowd, 16, 62, 2.0), 300, 2, True), 1200, 2, True)
    return lp(within(v, room(2.6, 1100, 63, .03, .03), 1.0, .22, ring=True), 1500, 1.5, True)

@sound("MallLoop", .070, loop=True, half=True)
def _():
    a, b = plant(16, 71, 240); N = len(a); fan = cloth_of(rec("airvent-loop/airvent-large-loop.wav"), 16, 72, 2.5)
    return within(.5 * a + .6 * lp(b, 800, 1, True) + .4 * lp(fan, 900, 1, True) * (1 + .2 * slow(N, 10)), room(3.2, 1500, 73, .03), .9, .35, ring=True)

@sound("NightLoop", .070, loop=True)
def _(): # a summer night in which nothing passes on the road
    c = rec("crickets-ambient-noise-loopable/crickets_1.mp3", .2, 11); N = n(16); air = cloth_of(rec("amb-outside-1/amb_outdoor1_loop.wav"), 16, 81, 3)
    ck = np.zeros(N); L = len(c); x = n(1.0)
    m = np.concatenate([c, c[x:]]); m[L - x:L] = c[L - x:] * np.linspace(1, 0, x) + c[:x] * np.linspace(0, 1, x); m = m[:N + x]; ck = m[:N].copy(); ck[:x] = ck[:x] * np.sqrt(np.linspace(0, 1, x)) + m[N:N + x] * np.sqrt(np.linspace(1, 0, x))
    ck = hp(ck, 1500, 3, True); ck /= np.sqrt(np.mean(ck ** 2)); far = within(np.roll(ck, n(5.3)), room(1.6, 2500, 82, .04), 1, 0, ring=True)
    return .30 * lp(ck, 5200, 1, True) * (1 + .35 * slow(N, 11, 4)) + .22 * far + .85 * lp(hp(air, 60, 2, True), 420, 1, True) * (1 + .35 * slow(N, 12, 4))

def water(seconds, seed):
    return cloth_of(hp(rec("40-cc0-water-splash-slime-sfx/x/loop_water_02.ogg"), 200), seconds, seed, 2.0), cloth_of(hp(rec("40-cc0-water-splash-slime-sfx/x/loop_water_03.ogg"), 300), seconds, seed + 1, 1.2)

@sound("PoolLoop", .085, loop=True)
def _():
    a, b = plant(16, 91, 260); N = len(a); w, u = water(16, 92); v = .5 * a + .35 * lp(b, 500, 1, True) + .16 * lp(w, 1800, 1, True) * (1 + .6 * slow(N, 13, 6)) + .06 * u * (1 + .8 * slow(N, 14, 7))
    d = np.zeros(N); drops = quiet(hp(rec("object-dropping-into-water-0/water_drops_1.ogg"), 300), .02)
    for t, s, g, k in ((1.9, .3, .5, 1.1), (6.2, 1.95, .35, .9), (11.8, 3.6, .55, 1.0), (14.1, 5.05, .22, 1.25)): drop_in(d, t, fade(speed(drops[n(s):n(s + 1.0)], k), .01, .3), g)
    return within(v + 1.6 * d, room(4.2, 2200, 94, .035), .85, .35, ring=True)

@sound("LapLoop", .09, loop=True)
def _(): # water against tiles, close by
    w, u = water(8, 95); N = len(w); s = np.zeros(N); g = np.random.default_rng(96)
    waves = [quiet(hp(rec(f"water-waves/wave_0{k}*.flac"), 180), .02) for k in (1, 2, 3, 4)]
    for k in range(9): drop_in(s, k * .89 + g.uniform(-.2, .2), fade(speed(waves[k % 4], g.uniform(.7, .95)), .12, .5), g.uniform(.5, 1))
    return within(s / np.sqrt(np.mean(s ** 2)) + .35 * lp(w, 2600, 1, True) * (1 + .5 * slow(N, 15, 5)), room(3.0, 2400, 97, .03), .45, .7, ring=True)

@sound("WindLoop", .08, loop=True)
def _():
    w = cloth_of(rec("windy-ambient-noise/windy_ambiance_0.ogg", 1, 38), 16, 98, 4, False); a = cloth_of(rec("amb-outside-1/amb_outdoor1_loop.wav"), 16, 99, 3); N = len(w)
    return hp(w, 70, 2, True) * (1 + .4 * slow(N, 16, 4)) + .5 * lp(a, 700, 1, True) * (1 + .6 * slow(N, 17, 5))


# ---------------------------------------------------------------- far away, unexplained
FAR = room(3.4, 420, 7, .05, .02)
def distant(x, cut=520): return lp(within(hp(x, 45), FAR, 1.0, .10), cut, 1.5)

@sound(("Far", "Far2", "Far3", "Far4", "Far5"), .11, end=1.0, half=True)
def _():
    door = rec("door-open-door-close-set/x/*/flac/qubodup-DoorClose04.flac"); thud = rec("metal-impact-sounds/thud2.wav"); drag = rec("stone-door/stone_door.ogg"); creak = rec("creaky-door-hinge-spooky/creaky_door_hinge.wav"); lift = rec("old-elevator-door/old_elevator_door.mp3")
    step = [speed(rec(f"steps-in-wood-floor/steps_in_wood_floor.wav", t, .45), .7) for t in (.02, .52, 1.06, 1.58, 2.08)]
    walk = np.zeros(n(4.2))
    for k, s in enumerate(step): i = n(.1 + .74 * k); walk[i:i + len(s)] += s * (1 - .13 * k)
    return [distant(np.concatenate([speed(door, .62), sil(.5)])), distant(mix(2.2, (0, speed(thud, .55), 1), (1.25, speed(thud, .48), .55)), 380),
            distant(np.concatenate([speed(drag, np.array([.5, .42, .55])), sil(.3)]), 460), distant(walk, 420), distant(np.concatenate([speed(lift, .6), sil(.3)]), 420)]


# ---------------------------------------------------------------- steps
def heel(x, body, seed): # the weight that a small recording lacks
    t = np.arange(n(.12)) / R; b = np.sin(2 * np.pi * (body * t - 120 * t * t)) * np.exp(-t * 48) * np.minimum(1, t * 900)
    return mix(max(len(x) / R, .13), (0, x, 1), (.002, b, .55))

def start(x, under=.10): # from where it is first heard
    i = int(np.argmax(np.abs(x) > under)); return x[max(0, i - n(.004)):]

@sound(("StepCarpet", "StepCarpet2", "StepCarpet3", "StepCarpet4"), .085, end=.08)
def _(): # a sole on tight, slightly damp loops: a dull thump and a brush
    out = []
    for k in range(4):
        c = lp(start(rec(f"footsteps-leather-cloth-armor/x/footsteps/step_cloth{k + 1}.ogg")), 1500, 1); s = lp(hp(start(rec(f"fantozzis-footsteps-grasssand-stone/x/*/flac/Fantozzi-Sand{('L1', 'R1', 'L2', 'R2')[k]}.flac")), 250), 1900, 1)
        out.append(heel(mix(.34, (0, speed(c, .8), .8), (.012, s, .33)), 78 + 5 * k, k))
    return out

STONE = ("L1", "R1", "L2", "R2")
def stone(k): return start(rec(f"fantozzis-footsteps-grasssand-stone/x/*/flac/Fantozzi-Stone{STONE[k]}.flac"))

@sound(("StepConcrete", "StepConcrete2", "StepConcrete3", "StepConcrete4"), .10, end=.1)
def _(): return [heel(lp(hp(speed(stone(k), .86), 130), 4200, 1), 95 + 6 * k, k) for k in range(4)]

@sound(("StepTile", "StepTile2", "StepTile3", "StepTile4"), .10, end=.1)
def _(): # harder: the sole's edge clicks, and it squeaks a little at times
    e = [start(rec(f"metal-footsteps-on-concrete/x/metal_steps_{q}.wav")) for q in ("16", "17", "20", "22")]
    return [heel(mix(.36, (0, bell(speed(stone(k), .97), 1500, 4, 1), .8), (.0, lp(hp(e[k], 500), 5000, 1), .25)), 110 + 6 * k, k) for k in range(4)]

@sound(("TileStep", "TileStep2", "TileStep3", "TileStep4"), .09, end=.15)
def _(): return [within(heel(bell(speed(stone(k), 1.02), 1700, 4, 1), 115, k), room(1.4, 2300, 120, .02), .25, tail=.75) for k in range(4)]

@sound(("CarpetStep", "CarpetStep2", "CarpetStep3"), .07, end=.08)
def _(): return [heel(lp(speed(start(rec(f"footsteps-leather-cloth-armor/x/footsteps/step_cloth{k + 1}.ogg")), .88), 1700, 1), 84, k) for k in range(3)]

@sound(("PlankStep", "PlankStep2", "PlankStep3"), .12, end=.12)
def _(): return [lp(hp(start(rec("steps-in-wood-floor/steps_in_wood_floor.wav", t, .47), .35), 55), 5000, 1) for t in (.50, 1.04, 2.06)]

@sound(("HullStep", "HullStep2", "HullStep3"), .13, end=.4)
def _(): # a hollow plate
    ring = [speed(rec("metal-impact-sounds/bong1.wav"), k) for k in (.62, .55, .68)]
    return [within(mix(1.0, (0, speed(stone(k), .8), .8), (.003, lp(ring[k], 900, 1), .32)), room(1.6, 900, 121, .02), .3, tail=1.3) for k in range(3)]

@sound(("StairStep", "StairStep2", "StairStep3"), .08, end=.5)
def _(): return [within(heel(lp(speed(stone(k), .9), 5000, 1), 100, k), room(2.6, 1600, 122, .02), .42, tail=1.25) for k in range(3)]

@sound(("MudStepA", "MudStepA2", "MudStepB", "MudStepB2"), .12, end=.1)
def _(): return [lp(hp(speed(rec(f"25-cc0-mud-sfx/x/mud_{k}.ogg"), .8), 60), 4500, 1) for k in ("04", "19", "02", "17")]

@sound(("WadeA", "WadeB", "WadeC"), .12, end=.25)
def _():
    def one(a, b, k): return mix(1.25, (0, fade(speed(hp(rec(f"40-cc0-water-splash-slime-sfx/x/splash_{a}.ogg"), 120), k), .06, .3), .8), (.22, fade(speed(hp(rec(f"water-waves/wave_0{b}*.flac", 0, 1.2), 200), k), .1, .4), .45))
    return [lp(one("04", 1, .72), 4200, 1), lp(one("03", 2, .66), 3800, 1), lp(one("11", 3, .78), 4200, 1)]


# ---------------------------------------------------------------- things
@sound(("Drip", "Drip2", "Drip3"), .10, end=.6)
def _():
    d = quiet(hp(rec("object-dropping-into-water-0/water_drops_1.ogg"), 260), .02); cut = [start(d[n(s):n(s + .8)], .05) for s in (.3, 1.95, 5.05)]
    return [within(fade(x, .001, .2), room(3.2, 2000, 130 + k, .03), .42, tail=2.4) for k, x in enumerate(cut)]

@sound(("PoolDrop", "PoolDrop2"), .10, end=.7)
def _():
    d = quiet(hp(rec("object-dropping-into-water-0/water_drops_1.ogg"), 260), .02)
    return [within(fade(speed(start(d[n(s):n(s + .9)], .05), .82), .001, .2), room(4.4, 2400, 135, .04), .5, tail=2.6) for s in (3.6, .3)]

@sound("Splash", .14, end=.2)
def _(): return lp(speed(hp(rec("40-cc0-water-splash-slime-sfx/x/splash_01.ogg"), 90), .85), 6000, 1)

@sound(("PipeKnock", "PipeKnock2"), .12, end=.8)
def _(): # iron that cools
    b = rec("metal-impact-sounds/bong1.wav"); t = rec("metal-impact-sounds/thud3.wav"); far = room(3.0, 1100, 140, .012)
    return [within(mix(1.6, (0, speed(b, .5), .7), (0, speed(t, .7), .5), (.42, speed(b, .5), .35), (.42, speed(t, .7), .3)), far, .35, .8, tail=2.6), within(mix(1.6, (0, speed(b, .66), .7), (.17, speed(b, .66), .5), (.36, speed(b, .66), .3)), far, .35, .8, tail=2.6)]

@sound("IronDoor", .15, end=.8)
def _(): # the bolt, the hinges, then the leaf meets the wall
    bolt = rec("mechanical-sounds/clank1.wav"); hinge = rec("creaky-door-hinge-spooky/creaky_door_hinge.wav", .25, 2.4); slam = rec("iron-door/iron_door_0.ogg"); thud = rec("metal-impact-sounds/thud2.wav")
    v = mix(2.4, (0, start(speed(bolt, .8)), .9), (.45, fade(lp(speed(hinge, .75), 3000), .1, .5)[:n(1.6)], .55), (1.85, speed(slam, .75), .5), (1.88, speed(thud, .6), .8))
    return within(v, room(2.4, 900, 141, .015), .4, .8, tail=3.6)

@sound(("BoardCreak", "BoardCreak2"), .08, end=.15)
def _(): c = rec("tree-creaking/tree_creak.flac"); return [hp(speed(c[n(.6):n(1.5)], .8), 90), hp(speed(c[n(3.0):n(3.8)], .85), 90)]

@sound("HullCreak", .12, end=.7)
def _(): c = rec("tree-creaking/tree_creak.flac"); return within(lp(speed(c[n(.2):n(2.2)], np.array([.5, .38, .46])), 1500), room(2.6, 600, 142, .03), .7, .5, tail=4.4)

@sound("DoorRattle", .13, end=.15)
def _(): return mix(1.1, (0, start(rec("door-lock-sounds/x/DoorLockSounds/LockedDoorHandleJiggle.wav")), 1), (.05, lp(speed(rec("metal-impact-sounds/thud3.wav"), .8), 700), .25))

@sound("DoorKnock", .14, end=.5)
def _(): # on wood, from the other side
    k = start(rec("steps-in-wood-floor/steps_in_wood_floor.wav", 2.06, .3)); t = rec("metal-impact-sounds/thud3.wav"); one = mix(.3, (0, speed(k, 1.35), .8), (0, lp(speed(t, 1.1), 1100), .7))
    return within(mix(1.3, (0, one, 1), (.33, one, .82), (.70, one, .95)), room(.8, 1300, 143), .3, tail=1.7)

@sound("HouseLatch", .11, end=.2)
def _(): return mix(1.0, (0, start(rec("door-lock-sounds/x/DoorLockSounds/UnlockDoor.wav")), .9), (.42, start(rec("door-lock-sounds/x/DoorLockSounds/DoorLock.wav")), .4))

@sound("HouseDoor", .12, end=.5)
def _(): return within(mix(2.4, (0, start(rec("door-lock-sounds/x/DoorLockSounds/DoorOpen.wav")), .8), (.32, fade(lp(rec("creaky-door-hinge-spooky/creaky_door_hinge.wav", .35, 1.8), 3800), .1, .5), .35), (2.0, speed(rec("4-door-closes/x/door.2.ogg"), .8), .35)), room(.9, 1200, 144), .3, tail=2.9)

@sound("LightsOut", .14, end=.7)
def _(): return within(mix(1.6, (0, start(speed(rec("sfx-circuit-breaker/x/switch off.wav"), .7)), 1), (.015, lp(speed(rec("metal-impact-sounds/thud2.wav"), .6), 700), .8)), room(2.6, 900, 145, .02), .5, tail=2.6)

@sound("InnSwitch", .06, end=.1)
def _(): return within(mix(.35, (0, start(rec("sfx-circuit-breaker/x/switch on.wav")), 1)), room(.5, 1500, 146), .2, tail=.6)

@sound("SchoolDoors", .13, end=.7)
def _(): # push bars, both leaves
    o = start(rec("door-open-door-close-set/x/*/flac/qubodup-DoorOpen07.flac")); c = start(rec("door-open-door-close-set/x/*/flac/qubodup-DoorClose01.flac"))
    return within(mix(2.3, (0, speed(o, .8), .9), (.55, fade(lp(speed(rec("creaky-door-hinge-spooky/creaky_door_hinge.wav", .4, 1.4), .7), 2200), .1, .4), .25), (1.55, speed(c, .8), .7)), room(2.2, 1300, 147, .02), .45, tail=3.4)


# ---------------------------------------------------------------- creatures
def throat(x, down, dark=3800, grit=1.6): # a bigger throat than the one that made it
    return press(level(lp(hp(speed(x, down), 45), dark, 1), .3), grit)

SNARL = "monster-snarls/monster-snarls_0.ogg", "monster-snarls/monster-snarls-2_0.ogg", "monster-snarls/monsters-snarls-3_0.ogg", "monster-snarls/monster-snarl-attack.ogg", "monster-snarls/monster-snarl-5.ogg"
DOG = "dog-snarl-grunt-grumble/x/dog/dog-"

@sound(("BeastGrowl", "BeastGrowl2", "BeastGrowl3"), .20, end=.5)
def _(): # a hound's: low, wet, never quite a dog's
    a = rec(SNARL[0], .1, 3.2); b = rec(SNARL[0], 5.0, 3.2); c = rec(SNARL[1], 2.2, 2.4); g = [rec(DOG + k + ".flac") for k in ("growl", "grumble", "snarl")]
    def one(s, d, k): return mix(len(s) / R / k, (0, fade(throat(s, k, 2600), .3, .7), 1), (.15, fade(throat(d, .45, 1800), .1, .5), .55), (1.35, fade(throat(d, .40, 1600), .1, .6), .4))
    return [one(a[:n(2.2)], g[0], .80), one(b[:n(2.2)], g[1], .76), one(c, g[2], .82)]

@sound(("BeastBark", "BeastBark2", "BeastBark3"), .24, end=.2)
def _():
    d = "dog-sounds/x/Dog/Raw/Dog Bark.wav"; out = [] # sharp, from the chest, and the breath after it
    for k, (at, at2) in enumerate(((.30, 8.12), (2.62, .88), (9.40, 2.62))):
        a, b = (start(hp(rec(d, q, .5), 180), .3) for q in (at, at2)); g = start(rec(SNARL[3], (3.15, 6.6, 8.75)[k], .6), .15)
        one = lambda x, q: mix(.5, (0, fade(throat(x, q, 3800, 1.5), .001, .22), 1), (.012, fade(throat(g, .72, 3400, 2), .008, .3), .28))
        out.append(mix(1.05, (0, one(a, .62), 1), (.40, one(b, .66), .8)) if k else mix(.7, (0, one(a, .58), 1)))
    return out

@sound(("BeastPant", "BeastPant2"), .11, end=.2)
def _():
    b = hp(rec("breathing-tired/breathing_tired.wav"), 420); s = rec(SNARL[1], .3, 2.0); one, two = b[n(.08):n(.75)], b[n(1.28):n(1.95)]; low = lp(throat(s, .7, 1600), 1200)
    def go(x, y, k): return mix(1.5, (0, fade(speed(x, k), .08, .2), 1), (.62, fade(speed(y, k * 1.08), .08, .2), .9), (0, fade(low, .1, .4), .13))
    return [go(one, two, 1.15), go(two, one, 1.08)]

@sound(("BeastClaws", "BeastClaws2", "BeastClaws3", "BeastClaws4"), .10, end=.05)
def _(): # hands with nails, on concrete
    e = [rec(f"metal-footsteps-on-concrete/x/metal_steps_{k}.wav") for k in ("03", "09", "13", "24")]; c = [rec(f"footsteps-leather-cloth-armor/x/footsteps/step_lth{k}.ogg") for k in ("1", "2", "4", "33")]
    return [mix(.20, (0, speed(start(c[k]), .9), .9), (.004, hp(speed(e[k], 1.6), 1500), .28), (.022, hp(speed(e[(k + 1) % 4], 1.8), 1800), .18)) for k in range(4)]

@sound(("BeastSteps", "BeastSteps2", "BeastSteps3", "BeastSteps4"), .11, end=.08)
def _(): # soles that drag a little
    out = []
    for k in range(4):
        s = lp(hp(speed(stone(k), .74), 90), 2600, 1); d = lp(hp(start(rec(f"fantozzis-footsteps-grasssand-stone/x/*/flac/Fantozzi-Sand{STONE[k]}.flac")), 300), 2400, 1); out.append(heel(mix(.42, (0, s, .8), (.09, d, .28)), 70 + 4 * k, k))
    return out

@sound(("BeastMumble", "BeastMumble2", "BeastMumble3"), .10, end=.3)
def _(): # it has heard people talk and does it after them: the sounds are right, the words are not
    g = np.random.default_rng(151); out = []; v = [rec(f"dialog-vocal-samples/x/male_{k}_{i}.ogg") for k in ("deep", "standard") for i in (1, 2, 3, 4)]; w = [rec(f"dialog-vocal-samples/x/whisper_{i}.ogg") for i in (1, 2, 3)]
    for q in range(3):
        parts = []; t = 0.0
        for k in range(int(g.integers(6, 9))):
            s = v[int(g.integers(0, 8))]; s = s[::-1] if g.random() < .45 else s; r = g.uniform(.62, .80) * (1 - .015 * k); s = fade(speed(s, np.array([r, r * g.uniform(.9, 1.12)])), .035, .08)
            parts.append((t, level(s, .2), g.uniform(.6, 1))); parts.append((t, level(fade(speed(w[k % 3], .8), .02, .05), .2), .25)); t += len(s) / R * g.uniform(.72, .98) + (.22 if g.random() < .25 else 0)
        out.append(within(lp(mix(t + .5, *parts), 2300, 1), room(.5, 1200, 152), .25, tail=t + .6))
    return out

@sound("BeastRip", .13, end=.4)
def _(): # skin coming off, wet
    s = [rec(f"40-cc0-water-splash-slime-sfx/x/slime_{k}.ogg") for k in ("03", "08", "09", "13", "15", "16")]; m = [rec(f"25-cc0-mud-sfx/x/mud_{k}.ogg") for k in ("17", "19", "04")]; tear = rec("scrapes/x/scrape-1.wav"); crack = rec("tree-creaking/tree_creak.flac", .5, 1.2); g = np.random.default_rng(153)
    p = [(.05, fade(lp(speed(tear, .55), 2600), .1, .6), .7), (1.35, fade(lp(speed(tear, .7), 3000), .05, .5), .6), (.6, hp(speed(crack, .8), 200), .5), (2.0, hp(speed(crack, .95), 200), .5)]
    for k in range(13): p.append((.1 + .215 * k + g.uniform(-.05, .05), lp(speed((s + m)[k % 9], g.uniform(.5, .8)), 3800, 1), g.uniform(.4, .9)))
    return mix(3.4, *p)

@sound(("BeastShriek", "BeastShriek2"), .30, end=.5)
def _(): # a person's scream and a beast's under it
    f = rec("female-scream-1/female_scream_1.ogg", .2, 1.45); a = rec(SNARL[4], 1.55, 1.5); b = rec(SNARL[4], 3.7, 1.6)
    def one(x, y, k): return within(mix(1.95, (0, fade(throat(speed(x, np.array([k, k * 1.06, k * .8])), 1, 5200, 2.6), .03, .4), .75), (0, fade(throat(start(y, .15), .72, 3600, 2.4), .01, .5), 1)), room(1.0, 1600, 154), .2, tail=2.5)
    return [one(f, a, .84), one(f, b, .74)]

@sound(("BeastGrin", "BeastGrin2"), .10, end=.6)
def _(): # breath through shut teeth in the dark, and the teeth
    g = hp(rec("ghost-breath/ghostbreath.flac"), 300); m = [speed(rec("metal-impact-sounds/clink1_0.wav"), k) for k in (2.0, 2.2)]; z = rec("undead-moans/x/undead-4.ogg")
    def one(k, seed):
        q = np.random.default_rng(seed); p = [(0, fade(speed(g, k), .5, .8), 1), (.3, fade(lp(speed(z, .5), 700), .4, .8), .35)]
        t = 1.0
        for i in range(8): p.append((t, hp(m[i % 2][:n(.03)], 1800), .10 * q.uniform(.5, 1))); t += q.uniform(.05, .11)
        return mix(3.2, *p)
    return [one(1.1, 1), one(.95, 2)]

@sound(("BeastThump", "BeastThump2"), .24, end=.2)
def _():
    t = np.arange(n(.35)) / R; low = np.sin(2 * np.pi * (72 * t - 45 * t * t)) * np.exp(-t * 14); a = rec("metal-impact-sounds/thud2.wav"); m = rec("25-cc0-mud-sfx/x/mud_11.ogg")
    return [mix(.55, (0, lp(speed(a, k), 900), .9), (0, low, .8), (.01, lp(speed(m, .8), 1500), .4)) for k in (.72, .62)]

@sound(("BeastMoan", "BeastMoan2", "BeastMoan3"), .13, end=.5)
def _(): # no strength left in it
    u = [hp(rec(f"undead-moans/x/undead-{k}.ogg"), 150) for k in (1, 2, 3)]; h = [rec("hungry-ghoul/hungry-ghoul_0.ogg", t, d) for t, d in ((11.9, 2.2), (15.2, 2.2), (28.4, 2.3))]
    return [mix(2.9, (0, fade(lp(speed(u[k], np.array([.86, .80, .70])), 2400, 1), .3, .7), .8), (.1, fade(throat(h[k], .85, 2200, 1), .3, .8), .55)) for k in range(3)]

@sound(("BeastScratch", "BeastScratch2"), .14, end=.3)
def _(): # nails down the other side of a wall
    a, b = rec("scrapes/x/scrape-5.wav"), rec("scrapes/x/scrape-4.wav"); t = rec("scrapes/x/scrape-1.wav")
    return [mix(2.0, (0, fade(lp(speed(x, .8), 4200, 1), .01, .3), .8), (.05, fade(lp(speed(t, .8), 1200), .05, .3), .6), (.95, fade(lp(speed(y, .72), 3800, 1), .01, .3), .6)) for x, y in ((a, b), (b, a))]

@sound(("BeastHorn", "BeastHorn2"), .14, end=.4)
def _(): # a paper horn that runs out of breath; a laugh that is too low for the child
    h = rec("bicycle-horn/bicycle-horn-1.wav", 0, .34); c = quiet(hp(rec("children-voices/children.wav", 0, 1.9), 260), .03)
    horn = press(level(hp(speed(h, np.array([.50, .62, .60, .40, .26])), 200), .3), 1.8); laugh = lp(speed(c, np.array([.66, .62, .52])), 2600, 1)
    return [within(mix(1.5, (0, fade(horn, .02, .25), 1)), room(1.6, 1500, 155, .02), .35, tail=2.0), within(fade(laugh, .05, .6), room(1.6, 1300, 155, .02), .5, .8, tail=3.4)]

@sound(("BeastSplash", "BeastSplash2"), .16, end=.5)
def _(): # it comes up out of the water
    s = [rec(f"40-cc0-water-splash-slime-sfx/x/splash_{k}.ogg") for k in ("01", "04", "05", "07")]; w = rec("40-cc0-water-splash-slime-sfx/x/loop_water_01.ogg", 0, 2.2)
    return [mix(2.4, (0, speed(hp(s[a], 70), .62), 1), (.28, speed(hp(s[b], 90), .7), .6), (.5, fade(lp(speed(w, .85), 4200, 1), .3, 1.0), .45)) for a, b in ((1, 0), (2, 3))]

@sound(("BeastSkitter", "BeastSkitter2", "BeastSkitter3"), .12, end=.12)
def _(): # many bare hands at once
    g = np.random.default_rng(156); m = [rec(f"25-cc0-mud-sfx/x/mud_{k}.ogg") for k in ("06", "13", "25", "08")]; c = [start(rec(f"footsteps-leather-cloth-armor/x/footsteps/step_lth{k}.ogg")) for k in ("1", "2", "4")]; out = []
    for q in range(3):
        p = []; t = 0.0
        while t < .8: s = (m + c)[int(g.integers(0, 7))]; p.append((t, fade(lp(speed(s, g.uniform(.95, 1.5)), 3600, 1)[:n(.15)], .002, .06), g.uniform(.3, 1))); t += g.uniform(.028, .085)
        out.append(mix(1.0, *p))
    return out

@sound(("BeastFlutter", "BeastFlutter2"), .10, end=.15)
def _(): # wings as broad as a hand's span and more, dry as paper
    w = rec("large-wings-flap/x/wings_flap_large.flac", 0, .42); i = [rec(f"insect-sounds/x/insect{k}.ogg") for k in (0, 5)]; g = np.random.default_rng(157); out = []
    for q in range(2):
        p = [(.0, fade(lp(i[q], 6000), .05, .2), .10)]; t = 0.0
        while t < .75: p.append((t, fade(hp(speed(w, g.uniform(2.6, 3.3)), 110), .01, .05), g.uniform(.6, 1))); t += g.uniform(.052, .072)
        out.append(mix(1.0, *p))
    return out

@sound("Blackout", .22, end=1.5)
def _(): # everything stops; a heart, twice, slower; then the floor hum of somewhere else
    e = rec("muffled-distant-explosion/*.wav"); b = hp(rec("breathing-tired/breathing_tired.wav", .05, .8), 400); t = np.arange(n(.28)) / R; beat = np.sin(2 * np.pi * (58 * t - 30 * t * t)) * np.exp(-t * 16)
    return mix(6.0, (0, fade(speed(e, 1.4), .003, 2.0), .9), (.25, fade(speed(b, .7)[::-1], .3, .1), .10), (1.7, beat, .8), (1.96, beat, .5), (2.95, beat, .55), (3.24, beat, .33), (4.5, beat, .3), (4.84, beat, .18))


if __name__ == "__main__": print(len(MADE), "sounds,", sum(MADE.values()) * 2 / 1e6, "MB")
