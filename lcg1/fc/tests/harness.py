"""PC harness for ``fc/lcg1.lua`` (work order 6.2): runs the real script in Lua 5.3 (lupa) against the mock
bindings of ``mock_ardupilot.lua``.

    fc = FC()                 # firmware parameters from the generated .param file of a board, script loaded
    fc.fly()                  # armed, flying level at the reference speed, FBWA
    fc.switch(2)              # state switch to LIQUID_FULL
    fc.step(100)              # 100 script cycles of 20 ms
    fc.S.mode, fc.messages()

The PC runtime differs from the firmware in number width (64-bit here, 32-bit there, fc/API_NOTES.md section 14);
the mock stores parameters as 32-bit floats, everything else is computed in doubles.
"""
from __future__ import annotations

import math
import pathlib

from lupa import lua53

FC_DIR = pathlib.Path(__file__).resolve().parents[1]
ROOT = FC_DIR.parent
MOCK = pathlib.Path(__file__).with_name("mock_ardupilot.lua")
SCRIPT = FC_DIR / "lcg1.lua"
SCRIPT_PREFIXES = ("LCG_", "LCGR_", "LCGP_", "LCGT_", "SPR_")
ELEVON, LIQUID_ROLL, LIQUID_FULL = 0, 1, 2
FBWA, MANUAL, RTL = 5, 0, 11
FN_AILERON, FN_ELEVATOR, FN_THROTTLE = 4, 19, 70
SCALED_MAX = 4500.0
LuaError = lua53.LuaError


def parse_param_file(path) -> dict[str, float]:
    """``NAME,VALUE`` lines of a generated parameter file (``#`` starts a comment)."""
    out = {}
    for line in pathlib.Path(path).read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        name, value = line.split(",")
        out[name.strip()] = float(value)
    return out


def is_script_param(name: str) -> bool:
    return name.startswith(SCRIPT_PREFIXES)


class FC:
    """One simulated flight controller running the script."""

    def __init__(self, board: str = "h743wing", script: str | None = None, load: bool = True, stored: dict | None = None,
                 firmware: dict | None = None, auto_feedback: bool = True, zone: bool = True):
        self.lua = lua53.LuaRuntime(unpack_returned_tuples=True)
        self.mock = self.lua.execute(MOCK.read_text(encoding="utf-8"))
        self.W = self.mock.W
        self.board = board
        self.file_params = parse_param_file(FC_DIR / f"lcg1_{board}.param")
        for name, value in self.file_params.items():           # first load: the script parameters do not exist yet
            if not is_script_param(name):
                self.W.params[name] = value
        # what the generated file leaves to the bench: throttle output range (ESC calibration)
        thr = self.output_number("throttle")
        self.W.params[f"SERVO{thr}_MIN"], self.W.params[f"SERVO{thr}_MAX"], self.W.params[f"SERVO{thr}_TRIM"] = 1000.0, 2000.0, 1000.0
        # firmware defaults of parameters the script changes while it runs (AP_RollController.cpp / AP_PitchController.cpp)
        self.W.params["RLL_RATE_IMAX"], self.W.params["PTCH_RATE_IMAX"] = 0.666, 0.666
        for n in range(1, 17):                                  # firmware default of every output: not reversed
            if self.W.params[f"SERVO{n}_FUNCTION"] is not None and self.W.params[f"SERVO{n}_REVERSED"] is None:
                self.W.params[f"SERVO{n}_REVERSED"] = 0.0
        for name, value in (firmware or {}).items():
            self.W.params[name] = float(value)
        self.stored = dict(stored or {})                        # script parameters changed by the user after the file was loaded
        for name, value in self.stored.items():
            self.W.params[name] = float(value)
        self.auto_feedback = auto_feedback
        self.source = SCRIPT.read_text(encoding="utf-8") if script is None else script
        self.T = None
        if load:
            self.load()
            if zone:                                             # spray zone centred on the start position
                self.set(SPR_LAT=self.W.lat * 1e-7, SPR_LNG=self.W.lng * 1e-7)

    # ---- script ---------------------------------------------------------------------------------
    def load(self):
        self.T = self.mock.load_script(self.source, "lcg1.lua")
        for name, value in self.file_params.items():           # second load of the file: board-specific script parameters
            if is_script_param(name) and self.W.params[name] is not None and name not in self.stored:
                self.W.params[name] = value
        return self.T

    @property
    def S(self):
        """State table of the script (test hook)."""
        return self.T.S

    @property
    def P(self):
        """Parameter values as the script holds them (refreshed round-robin from the parameter store)."""
        return self.T.P

    def step(self, n: int = 1, dt_ms: int = 20) -> bool:
        ok = True
        for _ in range(n):
            if self.auto_feedback:
                self.feedback(*self.pistons())
            ok = bool(self.mock.step(dt_ms))
        return ok

    def run(self, seconds: float, dt_ms: int = 20) -> bool:
        return self.step(int(round(1000.0 * seconds / dt_ms)), dt_ms)

    def set(self, **params) -> None:
        """Change parameters in the store and let the script pick them up (round-robin refresh)."""
        for name, value in params.items():
            assert self.W.params[name] is not None, f"unknown parameter {name}"
            self.W.params[name] = float(value)
        if self.T is not None:
            self.step(40)

    def param(self, name: str) -> float:
        return float(self.W.params[name])

    # ---- world ----------------------------------------------------------------------------------
    def output_number(self, key: str) -> int:
        fn = {"elevon_left": 77, "elevon_right": 78, "throttle": 70}.get(key)
        if fn is not None:
            for n in range(1, 17):
                if self.W.params[f"SERVO{n}_FUNCTION"] == fn:
                    return n
            raise KeyError(key)
        return int(self.W.params[{"roll_piston": "LCGR_CHAN", "pitch_piston": "LCGP_CHAN", "spray_pump": "SPR_CHAN"}[key]])

    def switch(self, pos: int) -> None:
        self.rc(int(self.param("LCG_RC_STATE")), pos=pos)

    def spray_switch(self, pos: int) -> None:
        self.rc(int(self.param("SPR_RC")), pos=pos)

    def rc(self, channel: int, norm: float | None = None, pos: int | None = None) -> None:
        cur = self.W.rc[channel]
        if cur is None:
            cur = self.lua.table(norm=0.0, pos=0)
            self.W.rc[channel] = cur
        if norm is not None:
            cur.norm = float(norm)
        if pos is not None:
            cur.pos = int(pos)

    def roll_stick(self, bank_deg: float) -> None:
        """Roll stick position that asks for this bank angle (FBWA mapping: stick x ROLL_LIMIT_DEG)."""
        self.rc(int(self.param("RCMAP_ROLL")), norm=bank_deg / self.param("ROLL_LIMIT_DEG"))

    def throw(self) -> float:
        return math.radians(self.param("LCG_ELV_THROW"))

    def mixer(self) -> tuple[float, float]:
        """Surface angle [rad] per unit of scaled (aileron, elevator) demand."""
        g, off = self.param("MIXING_GAIN"), self.param("MIXING_OFFSET")
        k = g * self.throw() / SCALED_MAX
        return k * (1.0 + max(off, 0.0) / 100.0), k * (1.0 + max(-off, 0.0) / 100.0)

    def reflex(self) -> float:
        """Surface angle [rad] at SERVOn_TRIM (the reflex built into the linkage)."""
        v = self.W.params["LCG_ELV_REFLEX"]
        return 0.0 if v is None else math.radians(v)

    def demand(self, de: float | None = None, da: float | None = None, throttle: float | None = None) -> None:
        """What the firmware (FBWA) asks for: elevator / aileron as surface angles [rad], throttle 0..1.
        The firmware's own demand is the angle about SERVOn_TRIM: surface angle minus the reflex."""
        ka, ke = self.mixer()
        if da is not None:
            self.W.scaled[FN_AILERON] = da / ka
        if de is not None:
            self.W.scaled[FN_ELEVATOR] = -(de - self.reflex()) / ke
        if throttle is not None:
            self.W.scaled[FN_THROTTLE] = 100.0 * throttle

    def predicted_trim(self, v: float, spray_ml: float | None = None) -> float:
        """Elevon trim [rad] the script's entry check expects at airspeed v."""
        p = self.W.params
        ml = p["SPR_TANK_ML"] if spray_ml is None else spray_ml
        mass = p["LCG_M_DRY"] + 1.0e-3 * ml
        cl = 2.0 * mass * 9.80665 / (1.225 * v * v * p["LCG_S_REF"])
        return math.radians(p["LCG_TRIM_DE0"] + p["LCG_TRIM_KCL"] * (cl - p["LCG_CL_REF"]))

    def fly(self, v: float | None = None, h: float = 80.0, bank_deg: float = 0.0, pitch_deg: float = 3.0, throttle: float = 0.45,
            heading_deg: float = 0.0) -> None:
        """Armed and flying level in FBWA with the elevons at the trim the entry check expects."""
        w = self.W
        v = self.param("LCG_V_REF") if v is None else v
        w.armed, w.likely_flying, w.time_flying_ms, w.mode = True, True, 30000, FBWA
        w.rc_valid, w.batt_failsafe, w.estop, w.healthy = True, False, False, True
        w.roll, w.pitch, w.yaw = math.radians(bank_deg), math.radians(pitch_deg), math.radians(heading_deg)
        self.airspeed(v, heading_deg)
        self.height(h)
        self.demand(de=self.predicted_trim(v), da=0.0, throttle=throttle)

    def airspeed(self, v: float, heading_deg: float | None = None) -> None:
        w = self.W
        psi = w.yaw if heading_deg is None else math.radians(heading_deg)
        w.eas = float(v)
        w.gs[1], w.gs[2] = v * math.cos(psi) + w.wind[1], v * math.sin(psi) + w.wind[2]
        w.vel[1], w.vel[2] = w.gs[1], w.gs[2]

    def height(self, h: float, climb: float = 0.0) -> None:
        self.W.rel_d = -float(h)
        self.W.vel[3] = -float(climb)

    def position(self, north: float, east: float) -> None:
        """Move the aircraft to (north, east) metres from where the harness started (= default spray-zone centre)."""
        w = self.W
        lat0, lng0 = 370000000, 1270000000
        scale = self.mock.LOCATION_SCALING_FACTOR
        w.lat = int(round(lat0 + north / scale))
        w.lng = int(round(lng0 + east / (scale * math.cos(math.radians(lat0 * 1e-7)))))

    def feedback(self, xr: float | None, xp: float | None) -> None:
        """Carriage position sensors: raw ADC readings for the normalised positions (None = no answer)."""
        p = self.W.params
        for x, sel, lo, hi in ((xr, "LCG_FB_R_SEL", "LCG_FB_R_LO", "LCG_FB_R_HI"), (xp, "LCG_FB_P_SEL", "LCG_FB_P_LO", "LCG_FB_P_HI")):
            if p[sel] is None:
                return
            self.W.adc[int(p[sel])] = None if x is None else p[lo] + 0.5 * (x + 1.0) * (p[hi] - p[lo])

    # ---- outputs --------------------------------------------------------------------------------
    def pwm(self, key: str) -> int:
        return int(self.mock.output_pwm(self.output_number(key) - 1))

    def _servo(self, key: str) -> tuple[float, float, float]:
        n = self.output_number(key)
        p = self.W.params
        return p[f"SERVO{n}_MIN"], p[f"SERVO{n}_MAX"], p[f"SERVO{n}_TRIM"]

    def _norm(self, key: str) -> float:
        """Output as -1..+1 of the travel about SERVOn_TRIM."""
        mn, mx, tr = self._servo(key)
        pwm = self.pwm(key)
        return (pwm - tr) / (mx - tr) if pwm >= tr else (pwm - tr) / (tr - mn)

    def elevons(self) -> tuple[float, float]:
        """(left, right) surface angles [rad], trailing edge down positive."""
        t, r = self.throw(), self.reflex()
        return r - self._norm("elevon_left") * t, r - self._norm("elevon_right") * t

    def pistons(self) -> tuple[float, float]:
        """(roll, pitch) carriage positions -1..+1 that the servo PWM asks for (crank geometry)."""
        out = []
        for key, travel in (("roll_piston", "LCGR_TRAVEL"), ("pitch_piston", "LCGP_TRAVEL")):
            if self.pwm(key) == 0:                 # no pulses yet: the servo has not moved
                out.append(0.0)
                continue
            t = math.radians(self.param(travel))
            out.append(math.sin(self._norm(key) * t) / math.sin(t))
        return out[0], out[1]

    def fraction(self, key: str) -> float:
        mn, mx, _ = self._servo(key)
        pwm = self.pwm(key)
        return 0.0 if pwm == 0 else (pwm - mn) / (mx - mn)

    def throttle(self) -> float:
        return self.fraction("throttle")

    def pump(self) -> float:
        return self.fraction("spray_pump")

    def messages(self, clear: bool = False) -> list[str]:
        out = [m.text for m in self.W.messages.values()]
        if clear:
            self.clear_messages()
        return out

    def clear_messages(self) -> None:
        self.W.messages = self.lua.table()

    def logs(self, name: str, with_time: bool = False) -> list[dict]:
        """Log records of one message name; with_time adds the TimeUS field every DataFlash message starts with."""
        out = []
        for entry in self.W.logs.values():
            if entry.name == name:
                row = {"TimeUS": int(entry.time_ms) * 1000} if with_time else {}
                row.update(zip(entry.labels.split(","), list(entry["values"].values())))
                out.append(row)
        return out

    def write_log_csv(self, folder) -> None:
        """LCG1.csv and LCG2.csv in the layout tools/plot_log.py reads (CSV export of a flight log)."""
        import csv
        import pathlib as _p
        for name in ("LCG1", "LCG2"):
            rows = self.logs(name, with_time=True)
            with open(_p.Path(folder) / f"{name}.csv", "w", newline="", encoding="utf-8") as f:
                w = csv.DictWriter(f, fieldnames=list(rows[0]))
                w.writeheader()
                w.writerows(rows)
