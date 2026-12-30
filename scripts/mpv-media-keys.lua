-- HID media-key handling for 240-MP.
--
-- Loaded for every mpv launch (all modules) so keyboard media keys work anytime
-- mpv is playing. Binds the canonical mpv key names — which both real HID media
-- keys (macOS, where mpv holds the keyboard) and synthetic `keypress` events
-- forwarded from InputManager over IPC (RPi/EGLFS) resolve to.
--
-- Volume keys also draw a retro "VOLUME" bar. The bar uses its own
-- create_osd_overlay surface so it never clobbers the navigation menu in
-- mpv-osc.lua, which owns the legacy set_osd_ass surface.

local assdraw = require 'mp.assdraw'

local VOLUME_STEP    = 5     -- percentage points per Volume +/- press
local SEEK_FORWARD   = 30    -- Fast Forward jump, seconds
local SEEK_BACK      = 10    -- Rewind jump, seconds
local BAR_TIMEOUT    = 1.5   -- seconds the volume bar stays on screen

local C_WHITE   = "&HFFFFFF&"
local A_OPAQUE  = "&H00&"
local A_DIM     = "&HB0&"   -- ~30% opacity for the unfilled "dash" ticks

local bar_overlay = mp.create_osd_overlay("ass-events")
local bar_timer   = nil

local function hide_bar()
    if bar_timer then bar_timer:kill(); bar_timer = nil end
    bar_overlay:remove()
end

-- The navigation menu (mpv-osc.lua) broadcasts this when it opens; the volume
-- bar and the menu share the same spot, so we stand down.
mp.register_script_message("240mp-osd-volume-hide", hide_bar)

-- Draw a filled rectangle (no border) at an absolute position.
local function draw_rect(ass, x, y, w, h, colour, alpha)
    ass:new_event()
    ass:pos(x, y)
    ass:append(string.format("{\\bord0\\shad0\\1c%s\\1a%s}", colour, alpha))
    ass:draw_start()
    ass:rect_cw(0, 0, w, h)
    ass:draw_stop()
end

-- Draw a text label in VCR OSD Mono.
local function draw_text(ass, x, y, anchor, text, fs, colour)
    ass:new_event()
    ass:append(string.format(
        "{\\an%d\\pos(%d,%d)\\fnVCR OSD Mono\\fs%d\\1c%s\\1a%s\\shad0\\bord0}%s",
        anchor, x, y, fs, colour, A_OPAQUE, text))
end

local function show_volume_bar()
    -- Tell the navigation menu (mpv-osc.lua) to stand down — the two OSDs share
    -- the same spot and are mutually exclusive.
    mp.commandv("script-message", "240mp-osd-menu-hide")

    local ww, wh = mp.get_osd_size()
    if ww == 0 or wh == 0 then return end

    -- One tick per VOLUME_STEP across the full 0..volume-max range, so a config
    -- that raises volume-max above 100 yields more (and thus thinner) ticks.
    local volume   = mp.get_property_number("volume", 0) or 0
    local vol_max  = mp.get_property_number("volume-max", 100) or 100
    local ticks    = math.max(1, math.floor(vol_max / VOLUME_STEP + 0.5))
    local filled   = math.max(0, math.min(math.floor(volume / VOLUME_STEP + 0.5), ticks))

    local fs       = math.floor(wh * 0.0333333)
    local lm       = math.floor(ww * 0.12)
    local bar_w    = math.floor(ww * 0.88) - lm
    local bar_h    = math.floor(fs * 2)
    local row1_y   = math.floor(wh * 0.7979166)   -- label row
    local bar_y    = math.floor(wh * 0.8333333)   -- bar row (nav menu's button row)
    local label_fs = fs * 3                        -- "VOLUME" reads large per the design

    -- A filled tick is a full-height vertical bar; an empty tick is a short dash.
    -- Both occupy the same slot so the row width stays constant as volume changes.
    local slot_w = bar_w / ticks
    local gap    = math.max(1, math.floor(slot_w * 0.35))
    local tick_w = math.max(1, math.floor(slot_w - gap))
    local dash_h = math.max(2, math.floor(bar_h * 0.15))

    local ass = assdraw.ass_new()
    -- Bottom-left anchor (\an1) so the 3x label grows upward off the bar row and
    -- never overlaps the ticks below it. Label reflects mute state so a mute
    -- toggle (which leaves the volume ticks unchanged) is still legible.
    local label = mp.get_property_bool("mute", false) and "MUTE" or "VOLUME"
    draw_text(ass, lm, row1_y, 1, label, label_fs, C_WHITE)

    local x = lm
    for i = 1, ticks do
        if i <= filled then
            draw_rect(ass, math.floor(x), bar_y, tick_w, bar_h, C_WHITE, A_OPAQUE)
        else
            -- Dash centred vertically within the tick's slot.
            draw_rect(ass, math.floor(x), bar_y + math.floor((bar_h - dash_h) / 2),
                      tick_w, dash_h, C_WHITE, A_DIM)
        end
        x = x + slot_w
    end

    bar_overlay.res_x = ww
    bar_overlay.res_y = wh
    bar_overlay.data  = ass.text
    bar_overlay:update()

    if bar_timer then bar_timer:kill() end
    bar_timer = mp.add_timeout(BAR_TIMEOUT, hide_bar)
end

local function change_volume(delta)
    mp.command("no-osd add volume " .. delta)
    show_volume_bar()
end

-- Run a seek/chapter command, then open the nav menu (mpv-osc.lua) so the new
-- position is shown.
local function seek_with_menu(command)
    mp.command(command)
    mp.commandv("script-message", "240mp-osd-menu-show")
end

mp.add_forced_key_binding("VOLUME_UP",   "mk-vol-up",   function() change_volume(VOLUME_STEP)  end, {repeatable = true})
mp.add_forced_key_binding("VOLUME_DOWN", "mk-vol-down", function() change_volume(-VOLUME_STEP) end, {repeatable = true})
mp.add_forced_key_binding("MUTE",        "mk-mute",     function() mp.command("no-osd cycle mute"); show_volume_bar() end)

mp.add_forced_key_binding("PLAYPAUSE", "mk-playpause", function() mp.command("cycle pause") end)
mp.add_forced_key_binding("STOP",      "mk-stop",      function() mp.command("quit") end)

mp.add_forced_key_binding("FORWARD", "mk-forward", function() seek_with_menu("no-osd seek " .. SEEK_FORWARD) end)
mp.add_forced_key_binding("REWIND",  "mk-rewind",  function() seek_with_menu("no-osd seek -" .. SEEK_BACK) end)
mp.add_forced_key_binding("RIGHT", "mk-seek-right-10", function() seek_with_menu("no-osd seek 10") end)
mp.add_forced_key_binding("LEFT", "mk-seek-left-10", function() seek_with_menu("no-osd seek -10") end)

mp.add_forced_key_binding("NEXT", "mk-next", function() seek_with_menu("no-osd add chapter 1") end)
mp.add_forced_key_binding("PREV", "mk-prev", function() seek_with_menu("no-osd add chapter -1") end)

-- Top-right transport label (FF/REW/PLAY/PAUSE/STOP/LOAD/EJECT); sticky labels stay until the next message.
local transport_overlay = mp.create_osd_overlay("ass-events")
local transport_timer = nil
local shuttle_active = false
local play_pending = false   -- a new video has not been labelled PLAY yet

local function show_transport(text, sticky, seconds)
    shuttle_active = sticky
    play_pending = false
    local ww, wh = mp.get_osd_size()
    if ww == 0 or wh == 0 then return end
    if transport_timer then transport_timer:kill(); transport_timer = nil end
    transport_overlay.res_x = ww
    transport_overlay.res_y = wh
    transport_overlay.data = string.format(
        "{\\an9\\pos(%d,%d)\\fnVCR OSD Mono\\fs%d\\1c&HFFFFFF&\\3c&H000000&\\bord2\\shad0}%s",
        math.floor(ww * 0.96), math.floor(wh * 0.05), math.floor(wh * 0.06), text)
    transport_overlay:update()
    if not sticky then
        transport_timer = mp.add_timeout(seconds or 2, function() transport_overlay:remove() end)
    end
end

mp.register_script_message("240mp-transport", function(text, sticky)
    show_transport(text, sticky == "1")
end)

local vcr_status_overlay = mp.create_osd_overlay("ass-events")
local vcr_status_timer = nil
local vcr_status_retry = nil

local function show_vcr_status(text, attempts)
    local ww, wh = mp.get_osd_size()
    if ww == 0 or wh == 0 then
        if attempts > 0 then
            vcr_status_retry = mp.add_timeout(0.1, function()
                vcr_status_retry = nil
                show_vcr_status(text, attempts - 1)
            end)
        end
        return
    end
    if text ~= "TRACKING" then
        show_transport(text, false, 3)
        return
    end
    vcr_status_overlay.res_x = ww
    vcr_status_overlay.res_y = wh
    vcr_status_overlay.data = string.format(
        "{\\an7\\pos(%d,%d)\\fnVCR OSD Mono\\fs%d\\1c&HFFFFFF&\\3c&H000000&\\bord2\\shad0}%s",
        math.floor(ww * 0.04), math.floor(wh * 0.05), math.floor(wh * 0.06), text)
    vcr_status_overlay:update()
    vcr_status_timer = mp.add_timeout(2, function()
        vcr_status_overlay:remove()
        vcr_status_timer = nil
    end)
end

local function request_vcr_status(text)
    if text ~= "LOAD" and text ~= "EJECT" and text ~= "TRACKING" then return end
    if vcr_status_timer then vcr_status_timer:kill(); vcr_status_timer = nil end
    if vcr_status_retry then vcr_status_retry:kill(); vcr_status_retry = nil end
    show_vcr_status(text, 20)
end

mp.register_script_message("240mp-vcr-status", request_vcr_status)
mp.register_event("file-loaded", function()
    local tv_mode = mp.get_opt("vcr-tv-mode") == "1"
    play_pending = not tv_mode and not shuttle_active
    if not tv_mode then request_vcr_status("TRACKING") end
end)

-- Label a new video PLAY once its first frame is up; the screen size is unknown before.
local function show_play(attempts)
    if not play_pending or mp.get_property_bool("pause", false) then return end
    local ww, wh = mp.get_osd_size()
    if ww > 0 and wh > 0 then
        show_transport("PLAY", false)
    elseif attempts > 0 then
        mp.add_timeout(0.1, function() show_play(attempts - 1) end)
    end
end
mp.register_event("playback-restart", function() show_play(20) end)

-- Pause is reported by mpv itself, so every pause source is labelled the same way.
-- The first report is only the initial state.
local pause_known = false
mp.observe_property("pause", "bool", function(_, paused)
    if shuttle_active or paused == nil then return end
    if not pause_known then
        pause_known = true
        if not paused then return end
    end
    show_transport(paused and "PAUSE" or "PLAY", false)
end)
