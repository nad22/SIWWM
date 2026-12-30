local messages = {}
local events = {}
local overlays = {}
local timers = {}
local bindings = {}
local commands = {}
local width, height = 1280, 720
local tvMode = false
local observers = {}
local paused = false

package.preload["mp.assdraw"] = function() return {} end

mp = {
    create_osd_overlay = function()
        local overlay = { updates = 0, removed = 0 }
        function overlay:update() self.updates = self.updates + 1 end
        function overlay:remove() self.removed = self.removed + 1 end
        overlays[#overlays + 1] = overlay
        return overlay
    end,
    register_script_message = function(name, callback) messages[name] = callback end,
    register_event = function(name, callback) events[name] = callback end,
    add_forced_key_binding = function(key, name, callback) bindings[key] = callback end,
    command = function(command) commands[#commands + 1] = command end,
    commandv = function(...) commands[#commands + 1] = table.concat({...}, " ") end,
    observe_property = function(name, _, callback) observers[name] = callback end,
    get_property_bool = function(name) return name == "pause" and paused end,
    get_osd_size = function() return width, height end,
    get_opt = function(name)
        if name == "vcr-tv-mode" and tvMode then return "1" end
        return nil
    end,
    add_timeout = function(seconds, callback)
        local timer = { seconds = seconds, callback = callback, killed = false }
        function timer:kill() self.killed = true end
        timers[#timers + 1] = timer
        return timer
    end,
}

dofile("scripts/mpv-media-keys.lua")

bindings.NEXT()
assert(commands[1] == "no-osd add chapter 1")
bindings.PREV()
assert(commands[3] == "no-osd add chapter -1")

local status = overlays[3]
local show = messages["240mp-vcr-status"]
assert(status and show and events["file-loaded"])

events["file-loaded"]()
assert(status.data:find("TRACKING", 1, true) and status.updates == 1)
assert(timers[#timers].seconds == 2)
timers[#timers].callback()
assert(status.removed == 1)

local transport = overlays[2]
events["file-loaded"]()
local trackingTimer = timers[#timers]
show("LOAD")
assert(trackingTimer.killed and transport.data:find("LOAD", 1, true))
assert(transport.data:find("\\an9", 1, true), "LOAD belongs in the top right corner")
assert(timers[#timers].seconds == 3)

local loadTimer = timers[#timers]
show("EJECT")
assert(loadTimer.killed and transport.data:find("EJECT", 1, true))
local ejectTimer = timers[#timers]
show("INVALID")
assert(not ejectTimer.killed and transport.data:find("EJECT", 1, true))
ejectTimer.callback()
assert(transport.removed == 1)

width, height = 0, 0
show("LOAD")
local retry = timers[#timers]
assert(retry.seconds == 0.1)
width, height = 640, 480
retry.callback()
assert(transport.data:find("LOAD", 1, true) and transport.res_x == 640 and transport.res_y == 480)
assert(timers[#timers].seconds == 3)

tvMode = true
local previousUpdates = status.updates
events["file-loaded"]()
assert(status.updates == previousUpdates)
show("EJECT")
assert(transport.data:find("EJECT", 1, true))

-- PLAY label
local restart = events["playback-restart"]
local shown = transport.updates
observers.pause("pause", false)
assert(transport.updates == shown, "the initial state must not be labelled")
restart()
assert(transport.updates == shown, "TV mode must not show PLAY")
observers.pause("pause", true)
assert(transport.data:find("PAUSE", 1, true), "pausing is labelled in TV mode too")

tvMode = false
width, height = 0, 0
events["file-loaded"]()
shown = transport.updates
restart()
assert(transport.updates == shown)
width, height = 640, 480
timers[#timers].callback()
assert(transport.updates == shown + 1 and transport.data:find("PLAY", 1, true))
assert(transport.data:find("\\an9", 1, true), "PLAY belongs in the top right corner")
restart()
assert(transport.updates == shown + 1, "seeking must not show PLAY again")

events["file-loaded"]()
messages["240mp-transport"]("FF 30X", "1")
restart()
assert(transport.data:find("FF 30X", 1, true), "PLAY must not replace a newer label")

print("mpv VCR OSD tests passed")