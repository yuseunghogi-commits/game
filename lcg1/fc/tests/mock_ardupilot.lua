--[[
Mock of the ArduPlane Lua bindings that fc/lcg1.lua uses, for tests on a PC (work order 6.2).

Everything here follows fc/API_NOTES.md (ArduPlane 4.7.3 source reading); nothing was compared with a
real flight controller.  What the mock enforces, because the firmware does:

  * methods must be called with a colon; a binding that does not exist raises an error;
  * integer arguments must have an integer value and be in range (PWM, channel, timeout, severity);
  * millis() / get_time_flying_ms() / gcs:last_seen() return a uint32 object, not a number;
  * script parameters: at most 63 per table, table key 0..200, at most 10 tables, full name at most
    16 characters, values stored as 32-bit floats;
  * logger:write: name at most 4 characters, labels at most 57, at most 15 fields, counts must agree;
  * the script runs in a sandbox without select / rawget / getmetatable / collectgarbage / xpcall / os / _G;
  * servo outputs: a time-limited override wins while it lasts; afterwards an output with a control
    function returns to the firmware's value, an output with a Script function keeps the last PWM,
    an output with function 134 / 135 / 136 returns to MIN / TRIM / MAX at the next 1 Hz tick.

Use from Lua:   local mock = dofile("mock_ardupilot.lua")   (the Python harness does this)
                local run = mock.load_script(source_text, "lcg1.lua")
                mock.step(20)            -- advance the clock by 20 ms and run the script once
The world the script sees is the table mock.W; tests change it directly.
]]

local M = {}

local LOOP_MS = 20                 -- main loop of the firmware (override time limits are counted in loops)
local NUM_SERVO_CHANNELS = 32
local LOCATION_SCALING_FACTOR = 0.011131884502145034     -- metres per 1e-7 degree of latitude

-- ---------------------------------------------------------------------------------------------
-- the world
-- ---------------------------------------------------------------------------------------------
local W = {
    time_ms = 1000,
    -- attitude and air data
    roll = 0.0, pitch = 0.0, yaw = 0.0,
    gyro = { 0.0, 0.0, 0.0 },
    eas = 17.5, eas_valid = true,
    rel_d = 0.0, rel_d_valid = true,           -- down position relative to home [m] (negative = above home)
    vel = { 17.5, 0.0, 0.0 }, vel_valid = true,
    gs = { 17.5, 0.0 },
    wind = { 0.0, 0.0, 0.0 },
    lat = 370000000, lng = 1270000000, loc_valid = true,
    healthy = true,
    -- vehicle state
    armed = false, likely_flying = false, time_flying_ms = 0, mode = 5,
    rc_valid = true, batt_failsafe = false, estop = false, gcs_last_seen_ms = 0,
    rc = {},                                   -- [channel] = { norm = -1..1, pos = 0 | 1 | 2 }
    scaled = {},                               -- [function] = scaled demand of the firmware (4 aileron, 19 elevator, 70 throttle)
    elevon_extra = { 0, 0 },                   -- PWM the firmware adds to (left, right) for a reason the script does not model
    params = {},                               -- firmware and script parameters by name
    -- I2C
    i2c_buses = { [0] = true, [1] = true },
    adc = {},                                  -- [command byte] = raw 12-bit reading; nil = no answer
    adc_address = 72, adc_bus = nil,           -- adc_bus nil = the ADC answers on every bus
    analog_pins = {},                          -- [pin] = volts
    -- records
    messages = {},                             -- { time_ms, severity, text }
    logs = {},                                 -- { time_ms, name, labels, format, values = {...} }
    writes = 0,                                -- number of servo writes by the script
    script_dead = false, script_error = nil,
}
M.W = W

local function f32(v)
    return (string.unpack("f", string.pack("f", v)))
end

local function is_int(v)
    return math.type(v) == "integer" or (math.type(v) == "float" and math.tointeger(v) ~= nil)
end

local function check_int(v, lo, hi, what)
    if not is_int(v) then error(what .. ": number has no integer representation (" .. tostring(v) .. ")", 3) end
    v = math.tointeger(v)
    if v < lo or v > hi then error(what .. ": out of range (" .. tostring(v) .. ")", 3) end
    return v
end

local function check_num(v, what)
    if type(v) ~= "number" then error(what .. ": number expected, got " .. type(v), 3) end
    return v
end

-- object whose methods must be called with a colon and whose unknown members raise an error
local function object(name, methods)
    local obj = {}
    local wrapped = {}
    for k, f in pairs(methods) do
        wrapped[k] = function(self, ...)
            if self ~= obj then error(name .. "." .. k .. " called without ':'", 2) end
            return f(...)
        end
    end
    return setmetatable(obj, {
        __index = function(_, k)
            local f = wrapped[k]
            if f == nil then error("no binding " .. name .. ":" .. tostring(k), 2) end
            return f
        end,
        __newindex = function(_, k) error("attempt to write " .. name .. "." .. tostring(k), 2) end,
    })
end

local function nargs(n, want, what)
    if n > want then error(what .. ": too many arguments", 3) end
    if n < want then error(what .. ": too few arguments", 3) end
end

-- ---------------------------------------------------------------------------------------------
-- uint32 object
-- ---------------------------------------------------------------------------------------------
local U32 = {}
U32.__index = U32
local function u32(v)
    return setmetatable({ v = math.floor(v) % 4294967296 }, U32)
end
local function raw(x)
    if type(x) == "table" then return x.v end
    return x
end
U32.__add = function(a, b) return u32(raw(a) + raw(b)) end
U32.__sub = function(a, b) return u32(raw(a) - raw(b)) end
U32.__eq = function(a, b) return raw(a) == raw(b) end
U32.__lt = function(a, b) return raw(a) < raw(b) end
U32.__le = function(a, b) return raw(a) <= raw(b) end
U32.__tostring = function(a) return tostring(a.v) end
function U32:tofloat() return self.v + 0.0 end
function U32:toint() return self.v end
M.u32 = u32

-- ---------------------------------------------------------------------------------------------
-- vectors and locations
-- ---------------------------------------------------------------------------------------------
local function vector3(x, y, z)
    return object("Vector3f", { x = function() return x end, y = function() return y end, z = function() return z end })
end
local function vector2(x, y)
    return object("Vector2f", { x = function() return x end, y = function() return y end })
end

local function location(lat, lng)
    local s = { lat = lat or 0, lng = lng or 0 }
    local obj
    obj = object("Location", {
        lat = function(...)
            if select("#", ...) == 0 then return s.lat end
            s.lat = check_int((...), -900000000, 900000000, "Location:lat")
        end,
        lng = function(...)
            if select("#", ...) == 0 then return s.lng end
            s.lng = check_int((...), -1800000000, 1800000000, "Location:lng")
        end,
        get_distance_NE = function(other)
            -- (north, east) in metres from this location to the other one
            local olat, olng = other:lat(), other:lng()
            local scale = math.cos(math.rad((s.lat + olat) * 0.5e-7))
            return vector2((olat - s.lat) * LOCATION_SCALING_FACTOR, (olng - s.lng) * LOCATION_SCALING_FACTOR * scale)
        end,
    })
    return obj
end
M.LOCATION_SCALING_FACTOR = LOCATION_SCALING_FACTOR

-- ---------------------------------------------------------------------------------------------
-- parameters
-- ---------------------------------------------------------------------------------------------
local tables = {}        -- [key] = { prefix = , n = }
local n_tables = 0

local function param_get(name)
    if type(name) ~= "string" then error("param name: string expected", 3) end
    return W.params[name]
end

local function parameter(name)
    if W.params[name] == nil then error("No parameter: " .. tostring(name), 2) end
    return object("Parameter", {
        get = function() return W.params[name] end,
        set = function(v) W.params[name] = f32(check_num(v, "Parameter:set")); return true end,
        set_and_save = function(v) W.params[name] = f32(check_num(v, "Parameter:set_and_save")); return true end,
    })
end

local param = object("param", {
    add_table = function(...)
        nargs(select("#", ...), 3, "param:add_table")
        local key, prefix, n = ...
        key = check_int(key, 0, 200, "param:add_table key")
        n = check_int(n, 1, 63, "param:add_table num_params")
        if type(prefix) ~= "string" then error("param:add_table prefix: string expected", 2) end
        local t = tables[key]
        if t ~= nil then
            return t.prefix == prefix and n <= t.n        -- same key: prefix fixed, table cannot grow
        end
        for _, other in pairs(tables) do
            if other.prefix == prefix then return false end
        end
        if n_tables >= 10 then return false end
        tables[key] = { prefix = prefix, n = n }
        n_tables = n_tables + 1
        return true
    end,
    add_param = function(...)
        nargs(select("#", ...), 4, "param:add_param")
        local key, idx, name, default = ...
        key = check_int(key, 0, 200, "param:add_param key")
        idx = check_int(idx, 1, 63, "param:add_param param_num")
        check_num(default, "param:add_param default")
        local t = tables[key]
        if t == nil or idx > t.n then return false end
        local full = t.prefix .. name
        if #full > 16 then return false end
        t.names = t.names or {}
        if t.names[idx] ~= nil and t.names[idx] ~= full then return false end
        t.names[idx] = full
        if W.params[full] == nil then W.params[full] = f32(default) end     -- a stored value survives a reboot
        return true
    end,
    get = function(name) return param_get(name) end,
    set = function(name, v)
        if W.params[name] == nil then return false end
        W.params[name] = f32(check_num(v, "param:set"))
        return true
    end,
})
M.param_tables = tables

-- ---------------------------------------------------------------------------------------------
-- servo outputs
-- ---------------------------------------------------------------------------------------------
local chan = {}          -- [0-based channel] = { latched = pwm | nil, ovr_pwm = , ovr_until = }
local function ch_state(c)
    local s = chan[c]
    if s == nil then
        s = { latched = 0 }     -- "start with all pwm at zero": no pulses until something writes the output
        chan[c] = s
    end
    return s
end

local function sp(n, name, default)
    local v = W.params["SERVO" .. n .. "_" .. name]
    if v == nil then return default end
    return v
end

-- SRV_Channel::pwm_from_angle (scaled +-4500) and pwm_from_range (0..high) of the firmware
local function pwm_from_angle(n, scaled)
    local mn, mx, tr = sp(n, "MIN", 1100), sp(n, "MAX", 1900), sp(n, "TRIM", 1500)
    if sp(n, "REVERSED", 0) >= 0.5 then scaled = -scaled end
    scaled = math.max(-4500.0, math.min(4500.0, scaled))
    if scaled > 0 then return math.floor(tr) + math.floor(scaled * (mx - tr) / 4500.0) end
    return math.floor(tr) - math.floor(-scaled * (tr - mn) / 4500.0)
end
local function pwm_from_range(n, value, high)
    local mn, mx = sp(n, "MIN", 1100), sp(n, "MAX", 1900)
    value = math.max(0.0, math.min(high, value))
    if sp(n, "REVERSED", 0) >= 0.5 then value = high - value end
    return math.floor(mn) + math.floor(value * (mx - mn) / high)
end

-- what the firmware puts on an output from its function, or nil when the function gives no value
local function function_pwm(c)
    local n = c + 1
    local fn = math.floor(sp(n, "FUNCTION", 0))
    if fn == 77 or fn == 78 then
        local ail, ele = W.scaled[4] or 0.0, W.scaled[19] or 0.0
        local off = W.params.MIXING_OFFSET or 0.0
        if off < 0 then ele = ele * (100 - off) * 0.01 elseif off > 0 then ail = ail * (100 + off) * 0.01 end
        local g = W.params.MIXING_GAIN or 0.5
        local v = (ele + ail) * g
        if fn == 77 then return pwm_from_angle(n, (ele - ail) * g) + W.elevon_extra[1] end
        return pwm_from_angle(n, v) + W.elevon_extra[2]
    elseif fn == 70 then
        if W.estop or not W.armed then return math.floor(sp(n, "MIN", 1100)) end
        return pwm_from_range(n, W.scaled[70] or 0.0, 100.0)
    end
    return nil
end

local CONSTANT = { [134] = "MIN", [135] = "TRIM", [136] = "MAX" }

function M.output_pwm(c)
    local s = ch_state(c)
    if s.ovr_until ~= nil and W.time_ms < s.ovr_until then return s.ovr_pwm end
    local f = function_pwm(c)
    if f ~= nil then
        s.latched = nil                       -- a control function writes its output every loop
        return f
    end
    local n = c + 1
    local const = CONSTANT[math.floor(sp(n, "FUNCTION", 0))]
    if const ~= nil then
        -- rewritten by the firmware at 1 Hz: the override value stays until the next whole second
        if s.ovr_until == nil or W.time_ms >= math.ceil(s.ovr_until / 1000) * 1000 then
            return math.floor(sp(n, const, 1500))
        end
        return s.ovr_pwm
    end
    return s.latched or 0
end

local function find_channel(fn)
    for c = 0, NUM_SERVO_CHANNELS - 1 do
        if math.floor(sp(c + 1, "FUNCTION", 0)) == fn then return c end
    end
    return nil
end

local SRV_Channels = object("SRV_Channels", {
    find_channel = function(...)
        nargs(select("#", ...), 1, "SRV_Channels:find_channel")
        return find_channel(check_int((...), -1, 255, "SRV_Channels:find_channel function"))
    end,
    get_output_scaled = function(...)
        nargs(select("#", ...), 1, "SRV_Channels:get_output_scaled")
        local fn = check_int((...), -1, 255, "SRV_Channels:get_output_scaled function")
        return (W.scaled[fn] or 0.0) + 0.0
    end,
    get_output_pwm_chan = function(...)
        nargs(select("#", ...), 1, "SRV_Channels:get_output_pwm_chan")
        local c = check_int((...), 0, NUM_SERVO_CHANNELS - 1, "SRV_Channels:get_output_pwm_chan chan")
        return M.output_pwm(c)
    end,
    set_output_pwm_chan_timeout = function(...)
        nargs(select("#", ...), 3, "SRV_Channels:set_output_pwm_chan_timeout")
        local c, pwm, timeout = ...
        c = check_int(c, 0, NUM_SERVO_CHANNELS - 1, "SRV_Channels:set_output_pwm_chan_timeout chan")
        pwm = check_int(pwm, 0, 65535, "SRV_Channels:set_output_pwm_chan_timeout pwm")
        timeout = check_int(timeout, 0, 65535, "SRV_Channels:set_output_pwm_chan_timeout timeout_ms")
        local s = ch_state(c)
        local loops = math.max(1, math.ceil(timeout / LOOP_MS))
        s.ovr_pwm, s.ovr_until = pwm, W.time_ms + loops * LOOP_MS
        if function_pwm(c) == nil then s.latched = pwm end      -- a Script output keeps the value after the time limit
        W.writes = W.writes + 1
    end,
    get_emergency_stop = function() return W.estop end,
})

-- ---------------------------------------------------------------------------------------------
-- the other singletons
-- ---------------------------------------------------------------------------------------------
local function deprecated(name)
    return function() error("deprecated binding " .. name .. " (pre-arm failure on the firmware)", 3) end
end

local ahrs = object("ahrs", {
    get_roll_rad = function() return W.roll end,
    get_pitch_rad = function() return W.pitch end,
    get_yaw_rad = function() return W.yaw end,
    get_roll = deprecated("ahrs:get_roll"), get_pitch = deprecated("ahrs:get_pitch"), get_yaw = deprecated("ahrs:get_yaw"),
    get_gyro = function() return vector3(W.gyro[1], W.gyro[2], W.gyro[3]) end,
    airspeed_EAS = function() if W.eas_valid then return W.eas end return nil end,
    get_relative_position_D_home = function() if W.rel_d_valid then return W.rel_d end return nil end,
    get_velocity_NED = function() if W.vel_valid then return vector3(W.vel[1], W.vel[2], W.vel[3]) end return nil end,
    groundspeed_vector = function() return vector2(W.gs[1], W.gs[2]) end,
    wind_estimate = function() return vector3(W.wind[1], W.wind[2], W.wind[3]) end,
    get_location = function() if W.loc_valid then return location(W.lat, W.lng) end return nil end,
    healthy = function() return W.healthy end,
})

local vehicle = object("vehicle", {
    get_mode = function() return W.mode end,
    get_likely_flying = function() return W.likely_flying end,
    get_time_flying_ms = function() return u32(W.time_flying_ms) end,
})

local arming = object("arming", { is_armed = function() return W.armed end })
local battery = object("battery", { has_failsafed = function() return W.batt_failsafe end })

local function rc_channel(n)
    return object("RC_Channel", {
        norm_input = function() local c = W.rc[n]; return (c and c.norm or 0.0) + 0.0 end,
        get_aux_switch_pos = function() local c = W.rc[n]; return c and c.pos or 0 end,
    })
end
local rc = object("rc", {
    has_valid_input = function() return W.rc_valid end,
    get_channel = function(...)
        nargs(select("#", ...), 1, "rc:get_channel")
        local n = check_int((...), 0, 255, "rc:get_channel")
        if n < 1 or n > 16 then return nil end
        return rc_channel(n)
    end,
})

local gcs = object("gcs", {
    send_text = function(...)
        nargs(select("#", ...), 2, "gcs:send_text")
        local sev, text = ...
        sev = check_int(sev, 0, 7, "gcs:send_text severity")
        if type(text) ~= "string" then error("gcs:send_text: string expected", 2) end
        W.messages[#W.messages + 1] = { time_ms = W.time_ms, severity = sev, text = text }
    end,
    last_seen = function() return u32(W.gcs_last_seen_ms) end,
})

local FORMAT_CHARS = "bhcHCiLefnMBIEQNZ"
local logger = object("logger", {
    write = function(...)
        local n = select("#", ...)
        if n < 4 then error("logger:write: too few arguments", 2) end
        local name, labels, format = ...
        if type(name) ~= "string" or #name > 4 then error("logger:write: name must be 4 characters or less", 2) end
        if type(labels) ~= "string" or #labels > 57 then error("logger:write: labels must be 57 characters or less", 2) end
        if type(format) ~= "string" or #format > 15 then error("logger:write: format must be 15 characters or less", 2) end
        local n_labels = 1
        for _ in labels:gmatch(",") do n_labels = n_labels + 1 end
        if n_labels ~= #format then error("logger:write: label count does not match the format", 2) end
        if n - 3 ~= #format then error("logger:write: value count does not match the format", 2) end
        local values = { select(4, ...) }
        for i = 1, #format do
            local c = format:sub(i, i)
            if not FORMAT_CHARS:find(c, 1, true) then error("logger:write: format character " .. c, 2) end
            local v = values[i]
            if c == "B" or c == "b" or c == "h" or c == "H" or c == "i" or c == "I" then
                if not is_int(v) then error("logger:write: field " .. i .. " needs an integer, got " .. tostring(v), 2) end
            elseif c == "f" then
                if type(v) ~= "number" then error("logger:write: field " .. i .. " needs a number, got " .. type(v), 2) end
            end
        end
        W.logs[#W.logs + 1] = { time_ms = W.time_ms, name = name, labels = labels, format = format, values = values }
    end,
})

local n_i2c = 0
local i2c = object("i2c", {
    get_device = function(...)
        local n = select("#", ...)
        if n < 2 then error("i2c:get_device: too few arguments", 2) end
        local bus, addr = ...
        bus = check_int(bus, 0, 3, "i2c:get_device bus")
        addr = check_int(addr, 0, 127, "i2c:get_device address")
        if not W.i2c_buses[bus] then error("i2c:get_device: bus " .. bus .. " does not exist", 2) end
        if n_i2c >= 4 then error("i2c:get_device: no device slot free", 2) end
        n_i2c = n_i2c + 1
        return object("AP_HAL::I2CDevice", {
            set_retries = function(r) check_int(r, 0, 20, "I2CDevice:set_retries") end,
            read_registers = function(reg, len)
                reg = check_int(reg, 0, 255, "I2CDevice:read_registers register")
                len = check_int(len or 1, 1, 255, "I2CDevice:read_registers length")
                if addr ~= W.adc_address or (W.adc_bus ~= nil and W.adc_bus ~= bus) then return nil end
                local v = W.adc[reg]
                if v == nil then return nil end
                v = math.max(0, math.min(4095, math.floor(v + 0.5)))
                return { v >> 8, v & 0xFF }
            end,
        })
    end,
})

local analog = object("analog", {
    channel = function()
        local pin
        return object("AP_HAL::AnalogSource", {
            set_pin = function(p)
                p = check_int(p, 0, 255, "AnalogSource:set_pin")
                if W.analog_pins[p] == nil then return false end
                pin = p
                return true
            end,
            voltage_average = function() return (pin and W.analog_pins[pin] or 0.0) + 0.0 end,
        })
    end,
})

-- ---------------------------------------------------------------------------------------------
-- sandbox and scheduler
-- ---------------------------------------------------------------------------------------------
function M.environment()
    local env = {
        -- base functions the firmware sandbox offers (fc/API_NOTES.md section 5)
        assert = assert, error = error, ipairs = ipairs, load = load, next = next, pairs = pairs, pcall = pcall,
        setmetatable = setmetatable, tonumber = tonumber, tostring = tostring, type = type,
        math = math, table = table, string = string,
        print = function(text) W.messages[#W.messages + 1] = { time_ms = W.time_ms, severity = 7, text = tostring(text) } end,
        millis = function() return u32(W.time_ms) end,
        micros = function() return u32(W.time_ms * 1000) end,
        ahrs = ahrs, vehicle = vehicle, arming = arming, battery = battery, rc = rc, gcs = gcs, logger = logger,
        param = param, SRV_Channels = SRV_Channels, i2c = i2c, analog = analog,
        Parameter = parameter, Location = function() return location(0, 0) end,
        Vector3f = function() return vector3(0.0, 0.0, 0.0) end, Vector2f = function() return vector2(0.0, 0.0) end,
        LCG1_TEST = {},
    }
    return env
end

local update, interval, env

-- load and run the chunk of a script the way the firmware does; returns the test hook table
function M.load_script(source, name)
    env = M.environment()
    local chunk, err = load(source, "@" .. (name or "script.lua"), "t", env)
    if chunk == nil then error(err, 0) end
    local ok, a, b = pcall(chunk)
    if not ok then
        W.script_dead, W.script_error = true, tostring(a)
        error(a, 0)
    end
    if type(a) ~= "function" or type(b) ~= "number" then error("the script must return (function, interval_ms)", 0) end
    update, interval = a, b
    M.interval = b
    return env.LCG1_TEST
end

-- one scheduler run of the script (no clock change).  An error removes the script, as on the firmware.
function M.run_once()
    if W.script_dead or update == nil then return false end
    local ok, a, b = pcall(update)
    if not ok then
        W.script_dead, W.script_error = true, tostring(a)
        W.messages[#W.messages + 1] = { time_ms = W.time_ms, severity = 2, text = "Lua: " .. tostring(a) }
        update = nil
        return false
    end
    if type(a) ~= "function" or type(b) ~= "number" then
        W.script_dead, W.script_error = true, "callback returned nothing"
        update = nil
        return false
    end
    update, interval = a, b
    return true
end

function M.step(dt_ms)
    W.time_ms = W.time_ms + (dt_ms or interval or LOOP_MS)
    if W.likely_flying then W.time_flying_ms = W.time_flying_ms + (dt_ms or interval or LOOP_MS) else W.time_flying_ms = 0 end
    return M.run_once()
end

-- VM instructions of one script run (PC Lua 5.3; the firmware counts the same way for SCR_VM_I_COUNT)
function M.count_instructions()
    local n = 0
    debug.sethook(function() n = n + 1 end, "", 1)
    local ok = M.run_once()
    debug.sethook()
    return n, ok
end

function M.memory_kb()
    collectgarbage("collect")
    return collectgarbage("count")
end

return M
