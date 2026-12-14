--[[
LCG-1 liquid CG-shift steering -- ArduPlane Lua script (single file, non-blocking)

Firmware: ArduPlane 4.7.x (pinned tag Plane-4.7.3).  Every binding and firmware
parameter used here is listed with its source line in fc/API_NOTES.md.  Items
that could only be read from the source, not run, are marked TODO-VERIFY here
and listed in docs/open_items.md.

What the script does (work order section 6, Gate-1 and Gate-2 decisions):
  * state machine ELEVON -> LIQUID_ROLL -> LIQUID_FULL with entry conditions,
    guards that latch back to ELEVON, and the elevon-trim entry check;
  * roll by pumping liquid between the wing cells, pitch (airspeed) by the
    pitch loop, altitude by throttle; the elevons are held at the captured trim
    by a short-timeout override that is refreshed every cycle (D-08) and
    expires by itself when the script stops refreshing it;
  * while the elevons are overridden, the firmware's roll / pitch integrators
    are held at zero so that the hand-back to ELEVON starts without a step
    (fc/API_NOTES.md section 16);
  * spray logic: SPRAY_LOW (ELEVON state), SPRAY_DEMO (liquid states), dump
    before landing, spray-zone check including the predicted droplet drift;
  * logging (LCG1, LCG2) and GCS messages.

The order of operations in update_body() mirrors sim/control.py:Controller.update
step by step (same step numbers, same variable names) so gains transfer:
    1 filters   2 baseline demand (read from ArduPlane, not computed here)
    3 guards    4 state transitions   5 liquid laws   6 output stage   7 spray

Sign conventions (same as the simulation): angles in radians inside the
script; elevon angle positive trailing edge down; da > 0 rolls right; roll
piston x_r > 0 moves liquid to the right wing (rolls right); pitch piston
x_p > 0 moves liquid to the nose (nose down, faster).  Piston positions are
normalised to -1..+1.

Parameters: five script tables (LCG_, LCGR_, LCGP_, LCGT_, SPR_), described in
fc/lcg1_params.md.  Their default values below are GENERATED from
config/lcg1.yaml by tools/gen_fc_params.py -- do not edit the block by hand.
]]

-- BEGIN GENERATED (tools/gen_fc_params.py from config/lcg1.yaml) -- do not edit by hand
local UPDATE_MS = 20                 -- control.rate_hz
local GRAV = 9.80665
local RHO_AIR = 1.225
local RHO_LIQUID = 1000
local PARAM_TABLES = {
    { key = 80, prefix = "LCG_", params = {
        { "ENABLE", 1 },
        { "RC_STATE", 6 },
        { "MODE1", 5 },
        { "MODE2", -1 },
        { "ALT_MIN", 50 },
        { "FLY_S", 3 },
        { "V_REF", 17.5 },
        { "V_GUARD", 14.4428 },
        { "V_MAX", 26 },
        { "V_TAU", 0.5 },
        { "BANK_LIM", 25 },
        { "G_BANK", 45 },
        { "G_PIT_MIN", -20 },
        { "G_PIT_MAX", 25 },
        { "E_BANK", 15 },
        { "E_VMARG", 1 },
        { "E_PTOL", 0.05 },
        { "OVR_MS", 100 },
        { "ACT_MS", 500 },
        { "CAP_TAU", 1 },
        { "SAS", 0 },
        { "SAS_K", 0.1 },
        { "SAS_LIM", 3 },
        { "ELV_THROW", 25 },
        { "MIX_TOL", 15 },
        { "ELV_REFLEX", -4.12125 },
        { "FW_IHOLD", 1 },
        { "FW_PIMAX", 0.666 },
        { "FW_RIMAX", 0.666 },
        { "FW_ITOL", 1 },
        { "TRIM_EN", 1 },
        { "TRIM_TOL", 0.35 },
        { "TRIM_TAU", 4 },
        { "TRIM_DE0", -4.12125 },
        { "TRIM_KCL", -11.6275 },
        { "CL_REF", 0.387968 },
        { "M_DRY", 1.75507 },
        { "S_REF", 0.252 },
        { "FB_TYPE", 1 },
        { "FB_BUS", 0 },
        { "FB_ADDR", 72 },
        { "FB_R_SEL", 132 },
        { "FB_P_SEL", 196 },
        { "FB_R_LO", 410 },
        { "FB_R_HI", 3686 },
        { "FB_P_LO", 410 },
        { "FB_P_HI", 3686 },
        { "G_PMIS", 0.25 },
        { "G_PMIS_T", 0.3 },
        { "G_PFOL", 0.6 },
        { "G_RSAT_T", 1.5 },
        { "G_RSAT_E", 5 },
        { "G_PSAT_T", 2 },
        { "G_PSAT_E", 1 },
        { "TEST_XR", 0 },
        { "TEST_XP", 0 },
        { "LOG_DIV", 5 },
    } },
    { key = 81, prefix = "LCGR_", params = {
        { "KPHI", 1.9 },
        { "KP", 0.8 },
        { "KI", 0.3 },
        { "PLIM", 0.8 },
        { "XLIM", 1 },
        { "ILIM", 0.5 },
        { "PFULL", 17.2811 },
        { "CHAN", 7 },
        { "TRAVEL", 60 },
        { "SLEW", 0 },
        { "STROKE", 0.8876 },
    } },
    { key = 82, prefix = "LCGP_", params = {
        { "KV", 0.38 },
        { "KI", 0.08 },
        { "KTH", 6.5 },
        { "KQ", 0.4 },
        { "BFF", 1 },
        { "GFF", 1 },
        { "XLIM", 1 },
        { "STOP", 0.35 },
        { "ILIM", 0.6 },
        { "XLOAD", 2.80421 },
        { "XQ", 0.893728 },
        { "XR", 0.609386 },
        { "CHAN", 8 },
        { "TRAVEL", 60 },
        { "SLEW", 0.8 },
        { "STROKE", 0.8014 },
    } },
    { key = 83, prefix = "LCGT_", params = {
        { "KH", 0.013 },
        { "KHD", 0.067 },
        { "KI", 0.002 },
        { "BFF", 1 },
        { "KV", 0.04 },
        { "KSP", 0.13 },
        { "MIN", 0.15 },
        { "MAX", 0.85 },
        { "SLEW", 0.5 },
        { "LOAD", 0.0604726 },
        { "ILIM", 0.4 },
    } },
    { key = 84, prefix = "SPR_", params = {
        { "ALT_MIN", 8 },
        { "ALT_MAX", 75 },
        { "LAT", 0 },
        { "LNG", 0 },
        { "RADIUS", 150 },
        { "SPD_MIN", 8 },
        { "LOW_MAX", 20 },
        { "DEMO_MIN", 50 },
        { "DEMO_WIND", 2 },
        { "VSETTLE", 2.42 },
        { "MARGIN", 10 },
        { "LEAD_S", 1 },
        { "TANK_ML", 115 },
        { "FLOW", 5 },
        { "DUMP_XTRA", 0.15 },
        { "PROP", 0 },
        { "CHAN", 9 },
        { "RC", 7 },
    } },
}
local PUMP_CURVE = { { 0, 0 }, { 0.15, 0 }, { 0.4, 1.8 }, { 0.7, 3.8 }, { 0.9, 5 }, { 1, 5.5 } }   -- { command 0..1, flow [mL/s] }: spray.pump.curve
-- END GENERATED

local SCRIPT_NAME = "LCG-1"

-- states (work order section 6.3) and guard reasons (same numbers as sim/control.py)
local ELEVON, LIQUID_ROLL, LIQUID_FULL = 0, 1, 2
local STATE_NAMES = { [0] = "ELEVON", [1] = "LIQUID_ROLL", [2] = "LIQUID_FULL" }
local GUARD_NAMES = {
    [0] = "none", [1] = "bank", [2] = "pitch", [3] = "airspeed low", [4] = "airspeed high",
    [5] = "height", [6] = "failsafe", [7] = "piston mismatch", [8] = "flight mode",
    [9] = "script error", [10] = "roll saturation", [11] = "pitch saturation", [12] = "sensor data",
}
-- why a liquid state is not entered (LCG2.Ent, GCS text)
local BLOCK_NAMES = {
    [0] = "", [1] = "disabled (LCG_ENABLE)", [2] = "setup: outputs not found", [3] = "setup: no airspeed sensor",
    [4] = "setup: SERVO_AUTO_TRIM on", [5] = "elevon mixer check", [6] = "guard latched: cycle switch",
    [7] = "failsafe", [8] = "flight mode", [9] = "not flying", [10] = "height", [11] = "bank",
    [12] = "airspeed", [13] = "pistons not centred", [14] = "piston sensor", [15] = "trim check",
    [16] = "sensor data", [17] = "setup: RLL/PTCH_RATE_IMAX not found", [18] = "FBWA trim not in servo trims",
}
-- spray modes (LCG1.SM)
local SPRAY_OFF, SPRAY_LOW, SPRAY_DEMO, SPRAY_DUMP = 0, 1, 2, 3

-- ArduPlane numbers (fc/API_NOTES.md sections 8 and 9)
local FN_AILERON, FN_ELEVATOR, FN_THROTTLE = 4, 19, 70
local FN_ELEVON_LEFT, FN_ELEVON_RIGHT = 77, 78
local FN_SCRIPT1, FN_SCRIPT2, FN_SCRIPT3 = 94, 95, 96
local SCALED_MAX = 4500.0        -- angle-type outputs: scaled range of the elevon mixer

-- ---------------------------------------------------------------------------
-- small helpers
-- ---------------------------------------------------------------------------
local function clip(x, lo, hi)
    if x < lo then return lo end
    if x > hi then return hi end
    return x
end

local function rad(deg) return deg * 0.017453292519943295 end
local function deg(r) return r * 57.29577951308232 end

local function lp_gain(dt, tau)
    if tau <= 0.0 then return 1.0 end
    return 1.0 - math.exp(-dt / tau)
end

local function round(x) return math.floor(x + 0.5) end

-- piecewise-linear interpolation through pts[i][ix] -> pts[i][iy], clamped at the ends
local function interp(x, pts, ix, iy)
    local n = #pts
    if x <= pts[1][ix] then return pts[1][iy] end
    if x >= pts[n][ix] then return pts[n][iy] end
    for i = 2, n do
        local a, b = pts[i - 1], pts[i]
        if x <= b[ix] then
            if b[ix] == a[ix] then return b[iy] end
            return a[iy] + (b[iy] - a[iy]) * (x - a[ix]) / (b[ix] - a[ix])
        end
    end
    return pts[n][iy]
end

-- pump command (0..1) for a flow [mL/s]: inverse of the rising part of the calibration curve
local function pump_cmd_for_flow(flow)
    local n = #PUMP_CURVE
    if flow <= 0.0 then return 0.0 end
    if flow >= PUMP_CURVE[n][2] then return PUMP_CURVE[n][1] end
    for i = 2, n do
        local a, b = PUMP_CURVE[i - 1], PUMP_CURVE[i]
        if b[2] > a[2] and flow <= b[2] then
            return a[1] + (b[1] - a[1]) * (flow - a[2]) / (b[2] - a[2])
        end
    end
    return PUMP_CURVE[n][1]
end

-- ---------------------------------------------------------------------------
-- parameters
-- ---------------------------------------------------------------------------
local P = {}            -- current values of the script parameters, by full name (P.LCG_V_REF ...)
local PO = {}           -- Parameter objects of the script parameters
local PLIST = {}        -- full names in table order (round-robin refresh)
local SYS = {           -- firmware parameters the script reads (refreshed slowly)
    MIXING_GAIN = 0.5, MIXING_OFFSET = 0.0, ROLL_LIMIT_DEG = 45.0, SERVO_AUTO_TRIM = 0.0,
    ARSPD_TYPE = 0.0, ARSPD_USE = 0.0, FS_GCS_ENABL = 0.0, FS_LONG_TIMEOUT = 5.0, RCMAP_ROLL = 1.0,
}
local SYSLIST = { "MIXING_GAIN", "MIXING_OFFSET", "ROLL_LIMIT_DEG", "SERVO_AUTO_TRIM", "ARSPD_TYPE", "ARSPD_USE",
                  "FS_GCS_ENABL", "FS_LONG_TIMEOUT", "RCMAP_ROLL" }

local function setup_parameters()
    for _, tbl in ipairs(PARAM_TABLES) do
        assert(param:add_table(tbl.key, tbl.prefix, #tbl.params), SCRIPT_NAME .. ": could not add table " .. tbl.prefix)
        for idx, def in ipairs(tbl.params) do
            local full = tbl.prefix .. def[1]
            assert(param:add_param(tbl.key, idx, def[1], def[2]), SCRIPT_NAME .. ": could not add " .. full)
            PO[full] = Parameter(full)
            local v = PO[full]:get()
            if v == nil then v = def[2] end
            P[full] = v
            PLIST[#PLIST + 1] = full
        end
    end
    for _, name in ipairs(SYSLIST) do
        local v = param:get(name)
        if v ~= nil then SYS[name] = v end
    end
end

-- one output channel: number (0-based, as the SRV_Channels bindings want it) and its SERVOn_* values
local function new_channel() return { chan = nil, min = 1100, max = 1900, trim = 1500, rev = false } end
local CH = { left = new_channel(), right = new_channel(), thr = new_channel(),
             roll = new_channel(), pitch = new_channel(), pump = new_channel() }
local CHLIST = { "left", "right", "thr", "roll", "pitch", "pump" }

local function refresh_channel(c)
    if c.chan == nil then return end
    local n = c.chan + 1
    local v = param:get(string.format("SERVO%d_MIN", n))
    if v ~= nil then c.min = v end
    v = param:get(string.format("SERVO%d_MAX", n))
    if v ~= nil then c.max = v end
    v = param:get(string.format("SERVO%d_TRIM", n))
    if v ~= nil then c.trim = v end
    v = param:get(string.format("SERVO%d_REVERSED", n))
    if v ~= nil then c.rev = (v >= 0.5) end
end

-- output channel of an actuator: SERVO number from the parameter (1-based), or the first output with the
-- scripting function when the parameter is 0
local function actuator_channel(servo_number, fallback_function)
    local n = round(servo_number)
    if n >= 1 then return n - 1 end
    return SRV_Channels:find_channel(fallback_function)
end

local function find_channels()
    CH.left.chan = SRV_Channels:find_channel(FN_ELEVON_LEFT)
    CH.right.chan = SRV_Channels:find_channel(FN_ELEVON_RIGHT)
    CH.thr.chan = SRV_Channels:find_channel(FN_THROTTLE)
    CH.roll.chan = actuator_channel(P.LCGR_CHAN, FN_SCRIPT1)
    CH.pitch.chan = actuator_channel(P.LCGP_CHAN, FN_SCRIPT2)
    CH.pump.chan = actuator_channel(P.SPR_CHAN, FN_SCRIPT3)
    for _, name in ipairs(CHLIST) do refresh_channel(CH[name]) end
end

-- round-robin refresh: a few parameters per cycle, so a change made from the ground station is picked up
-- within about a second without a burst of parameter reads in one cycle
local refresh_i = 0
local REFRESH_PER_CYCLE = 6
local function refresh_parameters()
    local n_script, n_sys, n_ch = #PLIST, #SYSLIST, #CHLIST
    local total = n_script + n_sys + n_ch + 1
    for _ = 1, REFRESH_PER_CYCLE do
        refresh_i = refresh_i % total + 1
        local i = refresh_i
        if i <= n_script then
            local v = PO[PLIST[i]]:get()
            if v ~= nil then P[PLIST[i]] = v end
        elseif i <= n_script + n_sys then
            local name = SYSLIST[i - n_script]
            local v = param:get(name)
            if v ~= nil then SYS[name] = v end
        elseif i <= n_script + n_sys + n_ch then
            refresh_channel(CH[CHLIST[i - n_script - n_sys]])
        else
            find_channels()
        end
    end
end

-- ---------------------------------------------------------------------------
-- PWM conversion (mirrors SRV_Channel::pwm_from_angle / pwm_from_range of the firmware)
-- ---------------------------------------------------------------------------
local function pwm_from_angle(c, scaled)
    if c.rev then scaled = -scaled end
    scaled = clip(scaled, -SCALED_MAX, SCALED_MAX)
    if scaled > 0 then
        return round(c.trim) + math.floor(scaled * (c.max - c.trim) / SCALED_MAX)
    end
    return round(c.trim) - math.floor(-scaled * (c.trim - c.min) / SCALED_MAX)
end

local function pwm_from_fraction(c, frac)        -- 0..1 -> SERVOn_MIN..SERVOn_MAX (throttle, pump)
    frac = clip(frac, 0.0, 1.0)
    if c.rev then frac = 1.0 - frac end
    return round(c.min) + math.floor(frac * (c.max - c.min))
end

-- piston position -1..+1 -> servo PWM.  The carriage is driven by a crank: position = sin(arm angle) /
-- sin(travel), so the arm angle for a position is asin(x sin(travel)); the PWM is linear in the arm angle
-- and SERVOn_MIN / SERVOn_MAX are the PWM at -travel / +travel.
local function pwm_from_piston(c, x, travel_deg)
    local t = rad(travel_deg)
    local a = math.asin(clip(x, -1.0, 1.0) * math.sin(t)) / t
    if c.rev then a = -a end
    if a > 0 then return round(c.trim + a * (c.max - c.trim)) end
    return round(c.trim + a * (c.trim - c.min))
end

-- ---------------------------------------------------------------------------
-- carriage position sensors (Gate-2 decision D, item 12)
--   LCG_FB_TYPE 0: none fitted   1: I2C ADC, one 2-byte read per channel   2: analog pins of the board
-- ---------------------------------------------------------------------------
local FB = { type = -1, dev = nil, src_r = nil, src_p = nil, ok = false, fail = 0 }

local function setup_feedback()
    FB.type = round(P.LCG_FB_TYPE)
    FB.dev, FB.src_r, FB.src_p, FB.ok = nil, nil, nil, false
    if FB.type == 1 then
        -- i2c:get_device raises an error when the bus does not exist or no device slot is free
        local ok, dev = pcall(function() return i2c:get_device(round(P.LCG_FB_BUS), round(P.LCG_FB_ADDR)) end)
        if ok and dev ~= nil then
            dev:set_retries(2)
            FB.dev = dev
            FB.ok = true
        end
    elseif FB.type == 2 then
        FB.src_r, FB.src_p = analog:channel(), analog:channel()
        if FB.src_r ~= nil and FB.src_p ~= nil then
            FB.ok = FB.src_r:set_pin(round(P.LCG_FB_R_SEL)) and FB.src_p:set_pin(round(P.LCG_FB_P_SEL))
        end
    end
end

-- raw reading of one channel, or nil.  I2C: the command byte selects the channel, two data bytes follow,
-- 12 bit result (TODO-VERIFY command bytes against the data sheet of the fitted ADC, fc/API_NOTES.md A8).
local function read_raw(sel, src)
    if FB.type == 1 then
        local b = FB.dev:read_registers(round(sel), 2)
        if b == nil then return nil end
        return ((b[1] & 0x0F) << 8) | b[2]
    elseif FB.type == 2 then
        return src:voltage_average()
    end
    return nil
end

local function scale_fb(raw, lo, hi)
    if raw == nil or hi == lo then return nil end
    return 2.0 * (raw - lo) / (hi - lo) - 1.0
end

-- returns xr_fb, xp_fb (normalised) or nil, nil when a reading is missing
local function read_feedback()
    if FB.type ~= round(P.LCG_FB_TYPE) then setup_feedback() end
    if FB.type == 0 or not FB.ok then return nil, nil end
    local xr = scale_fb(read_raw(P.LCG_FB_R_SEL, FB.src_r), P.LCG_FB_R_LO, P.LCG_FB_R_HI)
    local xp = scale_fb(read_raw(P.LCG_FB_P_SEL, FB.src_p), P.LCG_FB_P_LO, P.LCG_FB_P_HI)
    return xr, xp
end

-- ---------------------------------------------------------------------------
-- firmware attitude-controller integrators (fc/API_NOTES.md section 16)
-- ---------------------------------------------------------------------------
-- ArduPlane's roll and pitch controllers keep running while this script overrides the elevons, and their
-- integrators keep integrating an error the surfaces no longer answer; the hand-back to ELEVON would start
-- with a surface step.  The firmware clamps each integrator to +-IMAX on every update, so the script sets
-- RLL_RATE_IMAX / PTCH_RATE_IMAX to 0 for as long as it holds the axis and puts the previous value back
-- when it lets go.  The trim those integrators carried must therefore be in the servo trims (flight with
-- SERVO_AUTO_TRIM, then switched off): checked on entry to LIQUID_FULL.
local FW = { roll = { name = "RLL_RATE_IMAX", po = nil, saved = nil, held = false },
             pitch = { name = "PTCH_RATE_IMAX", po = nil, saved = nil, held = false } }
local FWLIST = { "roll", "pitch" }

local function fw_fallback(key)
    if key == "roll" then return P.LCG_FW_RIMAX end
    return P.LCG_FW_PIMAX
end

local function fw_hold(key, hold)
    local a = FW[key]
    if a.po == nil then return end
    if hold and not a.held then
        local v = a.po:get()
        if v ~= nil and v > 0 then a.saved = v end
        a.held = a.po:set(0.0)
    elseif (not hold) and a.held then
        a.po:set(a.saved or fw_fallback(key))
        a.held = false
    end
end

local function fw_release()
    fw_hold("roll", false)
    fw_hold("pitch", false)
end

local function setup_fw_hold()
    for _, key in ipairs(FWLIST) do
        local a = FW[key]
        local ok, po = pcall(Parameter, a.name)
        if ok and po ~= nil then
            a.po = po
            local v = po:get()
            -- found at 0: an earlier run of the script stopped while it held the integrator
            if P.LCG_FW_IHOLD >= 0.5 and v ~= nil and v <= 0 then
                po:set(fw_fallback(key))
                gcs:send_text(4, string.format("LCG-1: %s was 0, set to %.3f", a.name, fw_fallback(key)))
            end
        end
    end
end

-- ---------------------------------------------------------------------------
-- state
-- ---------------------------------------------------------------------------
local S = {
    mode = ELEVON, latch = false, reason = 0, refused = false, block = 0,
    init = false, t = 0.0, last_ms = nil,
    v_f = 0.0,
    lp_de = 0.0, lp_da = 0.0, lp_thr = 0.0, lp_theta = 0.0, lp_de_slow = 0.0, lp_cl_slow = nil,
    de_cap = 0.0, da_cap = 0.0, thr_cap = 0.0, theta_cap = 0.0, h_cap = 0.0,
    xr_i = 0.0, xp_i = 0.0, thr_i = 0.0,
    xr_cmd = 0.0, xp_cmd = 0.0, thr_out = 0.0,
    dwell = 0.0, mismatch_t = 0.0, sat_t = 0.0, sat_tp = 0.0,
    xr_slow = 0.0, xp_slow = 0.0, xr_fb = nil, xp_fb = nil,
    trim_error = 0.0,
    spray_remaining = 0.0, spray_stop = false, pump = 0.0, spray_mode = SPRAY_OFF, dump_extra = 0.0,
    armed_prev = false, zone = nil, zone_lat = nil, zone_lng = nil, drift = 0.0, in_zone = false,
    mix_err = 0.0, since_override = 1.0e9, override = false,
    phi_cmd = 0.0, script_error = false, error_text = nil,
    log_n = 0, msg_block_t = -1.0e9, msg_block = 0, msg_spray = SPRAY_OFF, msg_empty = false,
}

if LCG1_TEST ~= nil then      -- PC tests only (fc/tests): gives the test access to the state; nil on the aircraft
    LCG1_TEST.S, LCG1_TEST.P, LCG1_TEST.SYS, LCG1_TEST.CH, LCG1_TEST.FW = S, P, SYS, CH, FW
end

local function say(severity, text)
    gcs:send_text(severity, SCRIPT_NAME .. ": " .. text)
end

-- ---------------------------------------------------------------------------
-- actuator outputs (work order section 6.4)
-- ---------------------------------------------------------------------------
-- Pistons and pump are written with a time-limited override every cycle.  On an output with a Script
-- function the last value stays when the script stops; on an output with function 135 (Trim) / 134 (Min)
-- the firmware returns it to SERVOn_TRIM / SERVOn_MIN about a second after the last write (TODO-VERIFY on
-- the bench, fc/API_NOTES.md A5): the pistons re-centre and the pump stops without the script.
local function write_actuators()
    local t_ms = round(P.LCG_ACT_MS)
    if CH.roll.chan ~= nil then
        SRV_Channels:set_output_pwm_chan_timeout(CH.roll.chan, pwm_from_piston(CH.roll, S.xr_cmd, P.LCGR_TRAVEL), t_ms)
    end
    if CH.pitch.chan ~= nil then
        SRV_Channels:set_output_pwm_chan_timeout(CH.pitch.chan, pwm_from_piston(CH.pitch, S.xp_cmd, P.LCGP_TRAVEL), t_ms)
    end
    if CH.pump.chan ~= nil then
        SRV_Channels:set_output_pwm_chan_timeout(CH.pump.chan, pwm_from_fraction(CH.pump, S.pump), t_ms)
    end
end

-- ---------------------------------------------------------------------------
-- one control cycle
-- ---------------------------------------------------------------------------
local function update_body()
    local now = millis()
    local dt = UPDATE_MS * 0.001
    if S.last_ms ~= nil then
        dt = clip((now - S.last_ms):tofloat() * 0.001, 0.5 * UPDATE_MS * 0.001, 5.0 * UPDATE_MS * 0.001)
    end
    S.last_ms = now
    S.t = S.t + dt
    refresh_parameters()

    -- ---- sensors -----------------------------------------------------------------------------
    local phi, theta = ahrs:get_roll_rad(), ahrs:get_pitch_rad()
    local gyro = ahrs:get_gyro()
    local p_rate, q_rate, r_rate = gyro:x(), gyro:y(), gyro:z()
    local eas = ahrs:airspeed_EAS()
    local h = -ahrs:get_relative_position_D_home()          -- height above home [m]; flat field: used as AGL
    local vel = ahrs:get_velocity_NED()
    local gsv = ahrs:groundspeed_vector()
    local vn, ve = gsv:x(), gsv:y()
    local gs = math.sqrt(vn * vn + ve * ve)
    local data_ok = (eas ~= nil) and (vel ~= nil) and ahrs:healthy()
    local h_dot = 0.0
    if vel ~= nil then h_dot = -vel:z() end
    local armed = arming:is_armed()
    local flying = armed and vehicle:get_likely_flying() and
        (vehicle:get_time_flying_ms():tofloat() * 0.001 >= P.LCG_FLY_S)
    local fmode = vehicle:get_mode()
    local mode_ok = (fmode == round(P.LCG_MODE1)) or (fmode == round(P.LCG_MODE2))
    -- failsafe state (no binding gives Plane's failsafe state directly, fc/API_NOTES.md A3)
    local failsafe = (not rc:has_valid_input()) or battery:has_failsafed() or SRV_Channels:get_emergency_stop()
    if SYS.FS_GCS_ENABL >= 0.5 then
        local seen = gcs:last_seen()
        if seen:tofloat() > 0.0 and (now - seen):tofloat() * 0.001 > SYS.FS_LONG_TIMEOUT then failsafe = true end
    end
    -- pilot: state switch, bank target from the roll stick (same mapping as FBWA: stick x ROLL_LIMIT_DEG)
    local sw_raw = ELEVON
    local ch_state = rc:get_channel(round(P.LCG_RC_STATE))
    if ch_state ~= nil then sw_raw = ch_state:get_aux_switch_pos() end
    local sw = sw_raw
    if P.LCG_ENABLE < 0.5 then sw = ELEVON end
    local stick = 0.0
    local ch_roll = rc:get_channel(round(SYS.RCMAP_ROLL))
    if ch_roll ~= nil then stick = ch_roll:norm_input() end
    local bank_lim = rad(P.LCG_BANK_LIM)
    local phi_cmd = clip(stick * rad(SYS.ROLL_LIMIT_DEG), -bank_lim, bank_lim)
    S.phi_cmd = phi_cmd
    local v_cmd = P.LCG_V_REF
    -- carriage position sensors
    local xr_fb, xp_fb = read_feedback()
    local fb_fitted = round(P.LCG_FB_TYPE) ~= 0
    local fb_valid = (xr_fb ~= nil) and (xp_fb ~= nil)
    S.xr_fb, S.xp_fb = xr_fb, xp_fb

    -- ---- 1. filters ----------------------------------------------------------------------------
    if not S.init then
        S.v_f = eas or P.LCG_V_REF
    end
    if eas ~= nil then S.v_f = S.v_f + lp_gain(dt, P.LCG_V_TAU) * (eas - S.v_f) end
    local v = math.max(S.v_f, 5.0)

    -- ---- 2. baseline demand: what ArduPlane (FBWA) asks of the elevons and the throttle ------------
    -- The firmware mixes  left = (elevator - aileron) x MIXING_GAIN,  right = (elevator + aileron) x MIXING_GAIN
    -- (scaled +-4500, positive = trailing edge up).  In surface angles, positive trailing edge down:
    --   de = -elevator x k,  da = aileron x k,  k = MIXING_GAIN x throw / 4500;  left = de + da, right = de - da
    local ail, ele = SRV_Channels:get_output_scaled(FN_AILERON), SRV_Channels:get_output_scaled(FN_ELEVATOR)
    if SYS.MIXING_OFFSET < 0 then
        ele = ele * (100.0 - SYS.MIXING_OFFSET) * 0.01
    elseif SYS.MIXING_OFFSET > 0 then
        ail = ail * (100.0 + SYS.MIXING_OFFSET) * 0.01
    end
    local throw = rad(P.LCG_ELV_THROW)
    local k_s = SYS.MIXING_GAIN * throw / SCALED_MAX
    local da_base, de_base = ail * k_s, -ele * k_s
    local thr_base = clip(SRV_Channels:get_output_scaled(FN_THROTTLE) * 0.01, 0.0, 1.0)
    local phi_dot = p_rate + math.tan(theta) * (q_rate * math.sin(phi) + r_rate * math.cos(phi))
    local q_turn = GRAV / v * math.tan(clip(phi, -1.0, 1.0)) * math.sin(phi)

    -- mixer check: while nothing is overridden, the PWM this script would write for the present demand must
    -- be the PWM the firmware puts out; otherwise the script's picture of the elevon mixing is wrong
    if S.since_override > 0.5 and CH.left.chan ~= nil and CH.right.chan ~= nil then
        local pl, pr = SRV_Channels:get_output_pwm_chan(CH.left.chan), SRV_Channels:get_output_pwm_chan(CH.right.chan)
        if pl ~= nil and pr ~= nil then
            local el = pwm_from_angle(CH.left, clip((ele - ail) * SYS.MIXING_GAIN, -SCALED_MAX, SCALED_MAX))
            local er = pwm_from_angle(CH.right, clip((ele + ail) * SYS.MIXING_GAIN, -SCALED_MAX, SCALED_MAX))
            local err = math.max(math.abs(pl - el), math.abs(pr - er))
            S.mix_err = S.mix_err + lp_gain(dt, 1.0) * (err - S.mix_err)
        end
    end

    -- ---- 1b. trim capture filters (run while the elevons do the job) ---------------------------------
    if not S.init then
        S.lp_da, S.lp_de, S.lp_de_slow, S.lp_thr, S.lp_theta = da_base, de_base, de_base, thr_base, theta
        S.thr_out = thr_base
        S.init = true
    end
    local a_c = lp_gain(dt, P.LCG_CAP_TAU)
    local a_s = lp_gain(dt, P.LCG_TRIM_TAU)
    local upd = S.mode <= LIQUID_ROLL
    if S.mode == ELEVON then S.lp_da = S.lp_da + a_c * (da_base - S.lp_da) end
    if upd then
        S.lp_de = S.lp_de + a_c * (de_base - S.lp_de)
        S.lp_de_slow = S.lp_de_slow + a_s * (de_base - S.lp_de_slow)
        S.lp_thr = S.lp_thr + a_c * (thr_base - S.lp_thr)
        S.lp_theta = S.lp_theta + a_c * (theta - S.lp_theta)
    end

    -- ---- 3. guards (work order section 6.3, Gate-2 decision E) -> latch to ELEVON ----------------------
    local active = S.mode > ELEVON
    local why = 0
    local function cond(code, c)
        if c and why == 0 then why = code end
    end
    cond(1, math.abs(phi) > rad(P.LCG_G_BANK))
    cond(2, theta < rad(P.LCG_G_PIT_MIN) or theta > rad(P.LCG_G_PIT_MAX))
    cond(3, S.v_f < P.LCG_V_GUARD)
    cond(4, S.v_f > P.LCG_V_MAX)
    cond(5, h < P.LCG_ALT_MIN)
    cond(6, failsafe or not armed)
    cond(8, not mode_ok)
    cond(9, S.script_error)
    if fb_fitted then
        -- piston-follow check: the measured position must lie between the command and a model that moves at
        -- the slowest credible servo speed (+- tolerance)
        local mis = not fb_valid
        if fb_valid then
            local step_r = 2.0 * P.LCG_G_PFOL / P.LCGR_STROKE * dt
            local step_p = 2.0 * P.LCG_G_PFOL / P.LCGP_STROKE * dt
            if active then
                S.xr_slow = S.xr_slow + clip(S.xr_cmd - S.xr_slow, -step_r, step_r)
                S.xp_slow = S.xp_slow + clip(S.xp_cmd - S.xp_slow, -step_p, step_p)
            else
                S.xr_slow, S.xp_slow = xr_fb, xp_fb
            end
            local tol = P.LCG_G_PMIS
            mis = (xr_fb < math.min(S.xr_slow, S.xr_cmd) - tol) or (xr_fb > math.max(S.xr_slow, S.xr_cmd) + tol) or
                  (xp_fb < math.min(S.xp_slow, S.xp_cmd) - tol) or (xp_fb > math.max(S.xp_slow, S.xp_cmd) + tol)
        end
        if mis and active then S.mismatch_t = S.mismatch_t + dt else S.mismatch_t = 0.0 end
        cond(7, S.mismatch_t > P.LCG_G_PMIS_T)
    end
    -- saturation guards: a piston is commanded to its end stop while the error it is working on stays large.
    -- Dwell: the condition must hold without interruption for the dwell time; dwell 0 switches the guard off.
    local sat = (math.abs(S.xr_cmd) >= P.LCGR_XLIM - 1e-6) and (math.abs(phi_cmd - phi) > rad(P.LCG_G_RSAT_E))
    if sat and active then S.sat_t = S.sat_t + dt else S.sat_t = 0.0 end
    cond(10, P.LCG_G_RSAT_T > 0 and S.sat_t > P.LCG_G_RSAT_T)
    local xp_stop = math.min(P.LCGP_XLIM, P.LCGP_STOP)      -- software end stop = mechanical end-stop setting (D-04)
    local sat_p = (math.abs(S.xp_cmd) >= xp_stop - 1e-6) and (math.abs(v_cmd - S.v_f) > P.LCG_G_PSAT_E)
    if sat_p and active and S.mode == LIQUID_FULL then S.sat_tp = S.sat_tp + dt else S.sat_tp = 0.0 end
    cond(11, P.LCG_G_PSAT_T > 0 and S.sat_tp > P.LCG_G_PSAT_T)
    cond(12, not data_ok)
    local trip = active and why ~= 0
    if trip then
        S.reason = why
        S.latch = true
        S.spray_stop = true
        say(2, string.format("GUARD %s -> ELEVON (was %s)", GUARD_NAMES[why], STATE_NAMES[S.mode]))
    end
    if sw == ELEVON and not trip then S.latch = false end    -- re-arm only by cycling the switch
    local prev_mode = S.mode
    if trip then S.mode = ELEVON end

    -- ---- 4. state transitions ------------------------------------------------------------------------
    local xr_meas, xp_meas = S.xr_cmd, S.xp_cmd
    if fb_fitted then xr_meas, xp_meas = xr_fb, xp_fb end
    local tol_c = P.LCG_E_PTOL
    local hold_on = P.LCG_FW_IHOLD >= 0.5
    local setup_block = 0
    if P.LCG_ENABLE < 0.5 then setup_block = 1
    elseif CH.left.chan == nil or CH.right.chan == nil or CH.thr.chan == nil or CH.roll.chan == nil or CH.pitch.chan == nil then
        setup_block = 2
    elseif SYS.ARSPD_TYPE < 0.5 or SYS.ARSPD_USE < 0.5 then setup_block = 3
    elseif SYS.SERVO_AUTO_TRIM >= 0.5 then setup_block = 4
    elseif S.mix_err > P.LCG_MIX_TOL then setup_block = 5
    elseif hold_on and (FW.roll.po == nil or FW.pitch.po == nil) then setup_block = 17
    end
    local block = setup_block
    local function blk(code, c)
        if c and block == 0 then block = code end
    end
    blk(6, S.latch)
    blk(7, failsafe)
    blk(8, not mode_ok)
    blk(9, not flying)
    blk(10, h < P.LCG_ALT_MIN)
    blk(11, math.abs(phi) >= rad(P.LCG_E_BANK))
    blk(12, S.v_f < P.LCG_V_GUARD + P.LCG_E_VMARG or S.v_f > P.LCG_V_MAX - P.LCG_E_VMARG)
    blk(16, not data_ok)
    blk(14, fb_fitted and not fb_valid)
    local common = block == 0
    local xr_c = xr_meas ~= nil and math.abs(xr_meas) < tol_c
    local xp_c = xp_meas ~= nil and math.abs(xp_meas) < tol_c
    local to_roll = (S.mode == ELEVON) and (sw >= LIQUID_ROLL) and common and xr_c and xp_c
    if S.mode == ELEVON and sw >= LIQUID_ROLL and common and not (xr_c and xp_c) then block = 13 end
    if S.mode == LIQUID_ROLL and sw == LIQUID_FULL and common and not xp_c then block = 13 end
    -- trim check (Gate-1 decision 6): long averages of the elevon trim and of the lift coefficient it is
    -- compared at; a gust must not open the gate for a moment
    local m_est = P.LCG_M_DRY + RHO_LIQUID * S.spray_remaining * 1.0e-6
    local cl_est = 2.0 * m_est * GRAV / (RHO_AIR * v * v * P.LCG_S_REF)
    if S.lp_cl_slow == nil then
        S.lp_cl_slow = cl_est
    elseif upd then
        S.lp_cl_slow = S.lp_cl_slow + a_s * (cl_est - S.lp_cl_slow)
    end
    local de_pred = rad(P.LCG_TRIM_DE0) + rad(P.LCG_TRIM_KCL) * (S.lp_cl_slow - P.LCG_CL_REF)
    -- the firmware's demand is an angle about SERVOn_TRIM; the surface angle adds the reflex built into the trim
    S.trim_error = (S.lp_de_slow + rad(P.LCG_ELV_REFLEX)) - de_pred
    local trim_ok = (math.abs(S.trim_error) <= rad(P.LCG_TRIM_TOL)) or (P.LCG_TRIM_EN < 0.5)
    -- integrator hold: what the firmware's pitch integrator carries is lost at the hand-back, so it must be small
    local fw_trim_ok = (not hold_on) or (math.abs(S.lp_de_slow) <= rad(P.LCG_FW_ITOL))
    local want_full = (S.mode == LIQUID_ROLL) and (sw == LIQUID_FULL) and common and xp_c and (S.dwell >= P.LCG_CAP_TAU)
    if want_full and not fw_trim_ok then
        if not S.refused then
            say(4, string.format("LIQUID_FULL refused: FBWA elevator trim %.2f deg not in servo trims (limit %.2f)",
                                 deg(S.lp_de_slow), P.LCG_FW_ITOL))
        end
        S.refused = true
        block = 18
    elseif want_full and not trim_ok then
        if not S.refused then
            say(4, string.format("LIQUID_FULL refused: elevon trim %.2f deg from prediction (limit %.2f)",
                                 deg(S.trim_error), P.LCG_TRIM_TOL))
        end
        S.refused = true
        block = 15
    end
    if sw < LIQUID_FULL then S.refused = false end
    local to_full = want_full and trim_ok and fw_trim_ok
    local down = (not trip) and (sw < S.mode)
    if to_roll then
        S.da_cap = S.lp_da
        S.xr_i = 0.0
    end
    if to_full then
        S.de_cap, S.thr_cap, S.theta_cap = S.lp_de, S.lp_thr, S.lp_theta
        S.h_cap = h                           -- LIQUID_FULL holds the height it was entered at
        S.xp_i, S.thr_i = 0.0, 0.0
    end
    if to_roll then S.mode = LIQUID_ROLL end
    if to_full then S.mode = LIQUID_FULL end
    if down then S.mode = sw end
    if S.mode == prev_mode then S.dwell = S.dwell + dt else S.dwell = 0.0 end
    if S.mode ~= prev_mode and not trip then
        say(6, string.format("%s -> %s", STATE_NAMES[prev_mode], STATE_NAMES[S.mode]))
    end
    fw_hold("roll", hold_on and S.mode >= LIQUID_ROLL)
    fw_hold("pitch", hold_on and S.mode == LIQUID_FULL)
    if sw_raw <= S.mode then block = 0 end       -- the switch asks for nothing more than the present state
    S.block = block
    -- tell the pilot why the switch is not followed (not more often than every 5 s)
    if block ~= 0 and sw_raw > S.mode and (block ~= S.msg_block or S.t - S.msg_block_t > 5.0) then
        say(5, "not entering " .. STATE_NAMES[sw_raw] .. ": " .. BLOCK_NAMES[block])
        S.msg_block, S.msg_block_t = block, S.t
    end
    if block == 0 then S.msg_block = 0 end

    -- ---- 5. liquid laws ----------------------------------------------------------------------------------
    local p_full = rad(P.LCGR_PFULL)
    local p_lim = P.LCGR_PLIM * p_full
    local p_des = clip(P.LCGR_KPHI * (phi_cmd - phi), -p_lim, p_lim)
    local e_r = p_des - phi_dot
    local x_lim = P.LCGR_XLIM
    local xr_raw = (p_des + P.LCGR_KP * e_r) / p_full + S.xr_i
    local liquid_roll = S.mode >= LIQUID_ROLL
    local windup = (xr_raw >= x_lim and e_r > 0) or (xr_raw <= -x_lim and e_r < 0)
    if liquid_roll and not windup then
        S.xr_i = clip(S.xr_i + P.LCGR_KI * e_r / p_full * dt, -P.LCGR_ILIM, P.LCGR_ILIM)
    end
    local xr_tgt = 0.0
    if liquid_roll then xr_tgt = clip(xr_raw, -x_lim, x_lim) end

    local e_v = v_cmd - S.v_f
    local xp_lim = xp_stop
    -- turn feed-forward: a level turn at bank phi needs 1/cos(phi) times the lift (CG further aft), the pitch
    -- rate of the turn meets pitch damping, and the yaw rate of the turn tilts the propeller's angular momentum
    local phi_l = clip(phi, -1.2, 1.2)
    local n_turn = 1.0 / math.cos(phi_l) - 1.0
    local r_turn = GRAV / v * math.sin(phi_l)
    local xp_ff = -(P.LCGP_BFF * (P.LCGP_XLOAD * n_turn + P.LCGP_XQ * q_turn) + P.LCGP_GFF * P.LCGP_XR * r_turn)
    local xp_raw = P.LCGP_KV * e_v + S.xp_i + P.LCGP_KTH * (theta - S.theta_cap) + P.LCGP_KQ * (q_rate - q_turn) + xp_ff
    local liquid_full = S.mode == LIQUID_FULL
    windup = (xp_raw >= xp_lim and e_v > 0) or (xp_raw <= -xp_lim and e_v < 0)
    if liquid_full and not windup then
        S.xp_i = clip(S.xp_i + P.LCGP_KI * e_v * dt, -P.LCGP_ILIM, P.LCGP_ILIM)
    end
    local xp_tgt = 0.0
    if liquid_full then xp_tgt = clip(xp_raw, -xp_lim, xp_lim) end

    local e_h = S.h_cap - h
    -- spill-over: the part of the pitch-piston command that the end stop cannot deliver goes to the throttle
    local spill = xp_raw - clip(xp_raw, -xp_lim, xp_lim)
    local thr_raw = S.thr_cap + P.LCGT_KH * e_h - P.LCGT_KHD * h_dot + S.thr_i + P.LCGT_BFF * P.LCGT_LOAD * n_turn +
        P.LCGT_KV * e_v + P.LCGT_KSP * spill
    windup = (thr_raw >= P.LCGT_MAX and e_h > 0) or (thr_raw <= P.LCGT_MIN and e_h < 0)
    if liquid_full and not windup then
        S.thr_i = clip(S.thr_i + P.LCGT_KI * e_h * dt, -P.LCGT_ILIM, P.LCGT_ILIM)
    end
    if liquid_full then
        local thr_tgt = clip(thr_raw, P.LCGT_MIN, P.LCGT_MAX)
        local step = P.LCGT_SLEW * dt
        S.thr_out = S.thr_out + clip(thr_tgt - S.thr_out, -step, step)
    else
        S.thr_out = thr_base
    end

    -- ---- 6. output stage: slew limits, software end stops, elevon override (D-08) ---------------------------
    -- ELEVON state: pistons centred, except for the ground / calibration test positions (LCG_TEST_XR, LCG_TEST_XP;
    -- the pitch test position is what the neutral-point measurement uses, docs)
    if S.mode == ELEVON and not S.latch then
        xr_tgt = clip(P.LCG_TEST_XR, -x_lim, x_lim)
        xp_tgt = clip(P.LCG_TEST_XP, -xp_lim, xp_lim)
    end
    local fast = S.latch or trip                 -- guard: re-centre at the maximum rate (R-07)
    if P.LCGR_SLEW > 0 and not fast then
        local step = 2.0 / P.LCGR_SLEW * dt
        S.xr_cmd = S.xr_cmd + clip(xr_tgt - S.xr_cmd, -step, step)
    else
        S.xr_cmd = xr_tgt
    end
    if P.LCGP_SLEW > 0 and not fast then
        local step = 2.0 / P.LCGP_SLEW * dt
        S.xp_cmd = S.xp_cmd + clip(xp_tgt - S.xp_cmd, -step, step)
    else
        S.xp_cmd = xp_tgt
    end
    -- D-08: the override is written with a short timeout every cycle while a liquid state is active.  Nothing
    -- cancels it: after a guard, a switch back or a dead script it simply is not refreshed and expires.
    local refresh = S.mode > ELEVON
    S.override = refresh
    if refresh then
        S.since_override = 0.0
        local da_out = S.da_cap
        if P.LCG_SAS >= 0.5 then
            local lim = rad(P.LCG_SAS_LIM)
            da_out = da_out + clip(-P.LCG_SAS_K * p_rate, -lim, lim)
        end
        local de_out = de_base                       -- LIQUID_ROLL: pitch stays with ArduPlane
        if S.mode == LIQUID_FULL then de_out = S.de_cap end
        local t_ms = round(P.LCG_OVR_MS)
        local left = pwm_from_angle(CH.left, -(de_out + da_out) / throw * SCALED_MAX)
        local right = pwm_from_angle(CH.right, -(de_out - da_out) / throw * SCALED_MAX)
        SRV_Channels:set_output_pwm_chan_timeout(CH.left.chan, left, t_ms)
        SRV_Channels:set_output_pwm_chan_timeout(CH.right.chan, right, t_ms)
        if S.mode == LIQUID_FULL then
            SRV_Channels:set_output_pwm_chan_timeout(CH.thr.chan, pwm_from_fraction(CH.thr, S.thr_out), t_ms)
        end
    else
        S.since_override = S.since_override + dt
    end

    -- ---- 7. spray logic (work order section 6.5, Gate-2 decision B, items 7 and 8) --------------------------
    -- switch: low OFF, middle SPRAY, high DUMP
    local spray_sw, dump_sw = false, false
    local ch_spray = rc:get_channel(round(P.SPR_RC))
    if ch_spray ~= nil then
        local pos = ch_spray:get_aux_switch_pos()
        spray_sw, dump_sw = (pos == 1), (pos == 2)
    end
    if armed and not S.armed_prev then           -- a new flight starts with the volume that was filled in
        S.spray_remaining = P.SPR_TANK_ML
        S.dump_extra = P.SPR_DUMP_XTRA * P.SPR_TANK_ML
        S.msg_empty = false
    end
    S.armed_prev = armed
    -- spray zone: the aircraft, the point it reaches before the flow has stopped, and the point where the
    -- design droplet is predicted to land must all be inside the circle (radius less the position margin)
    local in_zone = false
    S.drift = 0.0
    if P.SPR_LAT ~= S.zone_lat or P.SPR_LNG ~= S.zone_lng then
        S.zone_lat, S.zone_lng, S.zone = P.SPR_LAT, P.SPR_LNG, nil
        if P.SPR_LAT ~= 0 or P.SPR_LNG ~= 0 then
            local z = Location()
            z:lat(round(P.SPR_LAT * 1.0e7))
            z:lng(round(P.SPR_LNG * 1.0e7))
            S.zone = z
        end
    end
    local loc = ahrs:get_location()
    if S.zone ~= nil and loc ~= nil then
        local ne = S.zone:get_distance_NE(loc)
        local pn, pe = ne:x(), ne:y()
        local wind = ahrs:wind_estimate()
        local wn, we = wind:x(), wind:y()
        local radius = P.SPR_RADIUS - P.SPR_MARGIN
        local t_fall = math.max(h, 0.0) / P.SPR_VSETTLE
        local dn, de_ = wn * t_fall, we * t_fall
        S.drift = math.sqrt(dn * dn + de_ * de_)
        local an, ae = pn + vn * P.SPR_LEAD_S, pe + ve * P.SPR_LEAD_S
        in_zone = (math.sqrt(pn * pn + pe * pe) <= radius) and (math.sqrt(an * an + ae * ae) <= radius) and
            (math.sqrt((pn + dn) ^ 2 + (pe + de_) ^ 2) <= radius)
        local wind_speed = math.sqrt(wn * wn + we * we)
        local common_s = flying and (not S.spray_stop) and (not failsafe) and in_zone and (gs >= P.SPR_SPD_MIN)
        local low = spray_sw and (S.mode == ELEVON) and (h >= P.SPR_ALT_MIN) and (h <= P.SPR_LOW_MAX)
        local demo = spray_sw and (S.mode > ELEVON) and (h >= P.SPR_DEMO_MIN) and (h <= P.SPR_ALT_MAX) and
            (wind_speed <= P.SPR_DEMO_WIND)
        -- dump before landing: ELEVON only, full rate, runs past the estimated empty point by the extra allowance
        local dump = dump_sw and (S.mode == ELEVON) and (h >= P.SPR_ALT_MIN) and (h <= P.SPR_ALT_MAX) and common_s and
            (S.spray_remaining > 0.0 or S.dump_extra > 0.0)
        local allow = common_s and (low or demo) and (S.spray_remaining > 0.0)
        local cmd_nom = pump_cmd_for_flow(P.SPR_FLOW)
        if P.SPR_PROP >= 0.5 then                    -- optional: flow proportional to ground speed
            cmd_nom = pump_cmd_for_flow(P.SPR_FLOW * gs / P.LCG_V_REF)
        end
        if dump then
            S.pump, S.spray_mode = 1.0, SPRAY_DUMP
        elseif allow then
            S.pump = cmd_nom
            if demo then S.spray_mode = SPRAY_DEMO else S.spray_mode = SPRAY_LOW end
        else
            S.pump, S.spray_mode = 0.0, SPRAY_OFF
        end
    else
        S.pump, S.spray_mode = 0.0, SPRAY_OFF        -- no zone set or no position: the pump never runs
    end
    S.in_zone = in_zone
    if (not spray_sw) and (not dump_sw) and sw == ELEVON then S.spray_stop = false end   -- re-arm with the switches safe
    -- remaining volume: integral of the commanded flow (dry-run protection: stop at empty)
    local flow = interp(S.pump, PUMP_CURVE, 1, 2)
    local used = flow * dt
    if S.spray_mode == SPRAY_DUMP and S.spray_remaining <= 0.0 then S.dump_extra = math.max(S.dump_extra - used, 0.0) end
    S.spray_remaining = math.max(S.spray_remaining - used, 0.0)
    if S.spray_mode ~= S.msg_spray then
        if S.spray_mode == SPRAY_LOW then say(6, "spray on (SPRAY_LOW)")
        elseif S.spray_mode == SPRAY_DEMO then say(6, "spray on (SPRAY_DEMO)")
        elseif S.spray_mode == SPRAY_DUMP then say(6, "dump on")
        else say(6, string.format("spray off, about %.0f mL left", S.spray_remaining)) end
        S.msg_spray = S.spray_mode
    end
    if S.spray_remaining <= 0.0 and not S.msg_empty and armed then
        say(5, "spray tank empty (estimate)")
        S.msg_empty = true
    end

    write_actuators()

    -- ---- logging (work order section 6.8) -------------------------------------------------------------
    S.log_n = S.log_n + 1
    if P.LCG_LOG_DIV >= 1 and S.log_n >= round(P.LCG_LOG_DIV) then
        S.log_n = 0
        logger:write("LCG1", "St,Gd,SM,BT,Bk,XR,XRf,XP,XPf,Thr,Fl,Rem", "BBBfffffffff",
                     S.mode, S.reason, S.spray_mode, deg(phi_cmd), deg(phi), S.xr_cmd, xr_fb or -9.0, S.xp_cmd,
                     xp_fb or -9.0, S.thr_out, flow, S.spray_remaining)
        logger:write("LCG2", "As,H,Hc,TrE,DeC,DaC,SatR,SatP,Mis,Ent,Mix,Drf", "fffffffffBff",
                     S.v_f, h, S.h_cap, deg(S.trim_error), deg(S.de_cap), deg(S.da_cap), S.sat_t, S.sat_tp,
                     S.mismatch_t, S.block, S.mix_err, S.drift)
    end
end

-- ---------------------------------------------------------------------------
-- protected wrapper: an error inside update_body() must not remove the script (the firmware does not
-- restart a script that raised an error, fc/API_NOTES.md section 5).  On an error the script goes to ELEVON
-- and latches like any other guard, centres the pistons and stops the pump; the elevon override is not
-- refreshed and expires by itself.
-- ---------------------------------------------------------------------------
local function safe_outputs()
    S.xr_cmd, S.xp_cmd, S.pump, S.spray_mode = 0.0, 0.0, 0.0, SPRAY_OFF
    write_actuators()
end

local function update()
    local ok, err = pcall(update_body)
    if not ok then
        local first = not S.script_error
        S.script_error = true
        if S.mode ~= ELEVON then S.reason = 9 end
        S.mode, S.latch = ELEVON, true           -- latched like any guard: re-arm by cycling the switch
        S.spray_stop, S.override = true, false
        pcall(safe_outputs)
        pcall(fw_release)
        if first or err ~= S.error_text then
            S.error_text = err
            pcall(say, 2, "script error -> ELEVON: " .. tostring(err))
        end
    elseif S.script_error then
        -- a clean cycle after an error: clear the flag once the state switch is back in ELEVON
        local ch_state = rc:get_channel(round(P.LCG_RC_STATE))
        if ch_state == nil or ch_state:get_aux_switch_pos() == ELEVON then S.script_error = false end
    end
    return update, UPDATE_MS
end

setup_parameters()
find_channels()
setup_feedback()
setup_fw_hold()
S.spray_remaining = P.SPR_TANK_ML
S.dump_extra = P.SPR_DUMP_XTRA * P.SPR_TANK_ML
say(6, string.format("script loaded, %d parameters, %d ms cycle", #PLIST, UPDATE_MS))

return update, UPDATE_MS
