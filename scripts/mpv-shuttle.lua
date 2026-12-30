-- Tape spooling (FF / REW) for 240-MP.
--
-- MpvController sends `240mp-shuttle <direction> <speed>`; direction 0 resumes playback.
-- `shuttle-ended` is sent back when the tape reaches its start or end.
--
-- Two ways to spool:
--   play: forward only. mpv plays faster, so every picture is in sequence. Used as long as
--         the device can decode that fast.
--   scan: paused, seeking along a clock that runs at the spool speed. The next seek is only
--         sent once the last one has put its picture on screen: seeks sent on a fixed timer
--         overtake a slow decoder and the picture freezes.

local PLAY_MAX      = 10     -- fastest speed worth trying in play mode
local CHECK_SECONDS = 0.3    -- how often play mode is checked for falling behind
local MIN_PROGRESS  = 0.7    -- share of the requested speed that must be reached
local FRAME_GAP     = 0.04   -- shortest time a scanned picture stays on screen
local SEEK_TIMEOUT  = 3      -- give up waiting for a seek after this long
local EXACT_CHEAP   = 0.25   -- exact seeks this fast are always preferred at low speeds
local EXACT_SPEED   = 12     -- from here on keyframes are close enough together

local dir, speed = 0, 1
local mode = nil             -- "play" or "scan"
local saved = nil            -- properties to restore on resume
local timer = nil            -- play: progress check, scan: clock
local base_pos, base_time    -- the spool clock
local check_pos, check_time
local seek_time, seek_kind   -- the seek in flight
local shown_time = 0
local decoder_time = -1      -- when the hardware decoder was last switched back on
local last_key               -- where the last keyframe seek landed

-- Learned per file
local play_limit = PLAY_MAX
local exact_cost, key_step

local function set(name, value)
    if saved[name] == nil then saved[name] = mp.get_property_native(name) end
    if mp.get_property_native(name) ~= value then mp.set_property_native(name, value) end
end

local function restore(name)
    if saved[name] ~= nil and mp.get_property_native(name) ~= saved[name] then
        if name == "hwdec" then decoder_time = mp.get_time() end
        mp.set_property_native(name, saved[name])
    end
end

-- Switching the decoder makes mpv seek to the current picture by itself, which would undo a
-- seek sent just before; so ours waits until that has happened.
local function seek_later(fn)
    local wait = decoder_time + 0.2 - mp.get_time()
    if wait > 0 then mp.add_timeout(wait, fn) else fn() end
end

local function stop_timer()
    if timer then timer:kill(); timer = nil end
end

local function clock()
    return base_pos + dir * speed * (mp.get_time() - base_time)
end

local function start_clock(pos)
    base_pos, base_time = pos, mp.get_time()
end

local function resume()
    stop_timer()
    dir, mode, seek_time = 0, nil, nil
    if not saved then return end
    for _, name in ipairs({"speed", "deinterlace", "hwdec", "mute"}) do restore(name) end
    saved = nil
    mp.set_property_bool("pause", false)
end

local function finish(target)
    resume()
    if target then
        seek_later(function()
            if dir == 0 then mp.commandv("seek", target, "absolute+exact") end
        end)
    end
    mp.commandv("script-message", "240mp-transport", "PLAY", "0")
    mp.commandv("script-message", "shuttle-ended")
end

local function use_exact()
    if speed >= EXACT_SPEED then return false end
    if not exact_cost or exact_cost < EXACT_CHEAP then return true end
    -- Expensive: only if keyframes would leave the picture standing even longer.
    return key_step ~= nil and exact_cost < key_step / speed
end

local function scan_tick()
    local now = mp.get_time()
    local target = clock()
    local duration = mp.get_property_number("duration")
    -- Checked even during a seek: past the last keyframe a seek may never complete.
    if dir < 0 and target <= 0.2 then return finish(0) end
    if dir > 0 and duration and target >= duration - 0.2 then return finish(duration) end
    if seek_time then
        if now - seek_time < SEEK_TIMEOUT then return end
        seek_time = nil
    end
    if now - shown_time < FRAME_GAP then return end
    local pos = mp.get_property_number("time-pos")
    if not pos then return end
    -- A keyframe seek may have landed ahead of the clock: let the clock catch up.
    if (target - pos) * dir <= 0.02 then return end

    seek_time = now
    if use_exact() then
        seek_kind, last_key = "exact", nil
        mp.commandv("seek", target, "absolute+exact")
    else
        -- A relative seek picks the next keyframe in its own direction, so it never turns back.
        seek_kind = "key"
        mp.commandv("seek", target - pos, "relative+keyframes")
    end
end

local function start_scan(pos)
    stop_timer()
    if not mp.get_property_bool("seekable", false) then return finish() end
    mode, seek_time, last_key = "scan", nil, nil
    mp.set_property_bool("pause", true)
    set("mute", true)
    restore("speed")
    set("deinterlace", false)
    -- Hardware decoders restart slowly after a seek; software shows single pictures sooner.
    set("hwdec", "no")
    start_clock(pos)
    timer = mp.add_periodic_timer(0.01, scan_tick)
end

local function start_play(pos)
    stop_timer()
    mode = "play"
    set("mute", true)
    set("deinterlace", false)
    restore("hwdec")
    set("speed", speed)
    mp.set_property_bool("pause", false)
    check_pos, check_time = pos, mp.get_time()
    local grace = true   -- the first interval contains the change of speed
    timer = mp.add_periodic_timer(CHECK_SECONDS, function()
        local now, at = mp.get_time(), mp.get_property_number("time-pos")
        if not at or mp.get_property_bool("seeking", false) then grace = true; return end
        local reached = (at - check_pos) / (now - check_time)
        if reached < 0 or reached > speed * 2 then grace = true end   -- skipped meanwhile
        check_pos, check_time = at, now
        if grace then grace = false; return end
        if reached < speed * MIN_PROGRESS then
            local duration = mp.get_property_number("duration")
            if duration and at > duration - 1 then return end
            play_limit = math.min(play_limit, speed - 0.5)
            start_scan(at)
        end
    end)
end

mp.register_event("playback-restart", function()
    if mode ~= "scan" or not seek_time then return end
    local now = mp.get_time()
    local cost = now - seek_time
    seek_time, shown_time = nil, now
    if seek_kind == "exact" then
        exact_cost = exact_cost and (exact_cost + cost) / 2 or cost
    else
        local pos = mp.get_property_number("time-pos")
        if pos and last_key and pos ~= last_key then key_step = math.abs(pos - last_key) end
        last_key = pos
    end
end)

mp.register_script_message("240mp-shuttle", function(direction, new_speed)
    direction, new_speed = tonumber(direction) or 0, tonumber(new_speed) or 1
    if direction == 0 then return resume() end
    local pos = mp.get_property_number("time-pos")
    if not pos then return finish() end
    saved = saved or {}
    dir, speed = direction, new_speed
    if dir > 0 and speed <= play_limit then start_play(pos) else start_scan(pos) end
end)

-- Skipping while the tape spools moves the clock along.
mp.register_script_message("240mp-shuttle-jump", function(seconds)
    seconds = tonumber(seconds) or 0
    if mode == "scan" then
        start_clock(math.max(0, clock() + seconds))
        if seconds * dir < 0 then  -- against the spool direction the clock would have to catch up
            seek_time, seek_kind, last_key = mp.get_time(), "exact", nil
            mp.commandv("seek", base_pos, "absolute+exact")
        end
    elseif mode == "play" then
        seek_later(function() mp.commandv("seek", seconds, "relative+exact") end)
    end
end)

mp.register_event("end-file", function()
    if dir ~= 0 then finish() end
    play_limit, exact_cost, key_step = PLAY_MAX, nil, nil
end)

-- De-interlacing, from the app's setting. Set here because mpv versions without "auto"
-- would refuse to start with it on the command line.
local deinterlace = mp.get_opt("vcr-deinterlace")
if deinterlace == "auto" or deinterlace == "yes" then
    if not mp.set_property("deinterlace", deinterlace) then mp.set_property("deinterlace", "yes") end
end
