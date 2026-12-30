.pragma library
.import "Glide.js" as Glide

// Tape Drift rules, independent of rendering: a ship in zero gravity breaks drifting
// cassettes into reels and reels into screws, while magnets bend everything towards them.
// Unit: the field is 1 high and `aspect` wide; positions are centres, speeds per second,
// angles in radians clockwise from "up". Everything but magnets wraps around the edges.

var TURN_STEPS = 24          // encoder steps per full turn, like one turn of the encoder
var SHIP = 0.024             // collision radius
var THRUST = 0.75
var DRAG = 0.45              // fraction of the speed lost per second
var MAX_SPEED = 0.75
var SHOT_SPEED = 0.95
var SHOT_TIME = 0.85
var SHOT = 0.006
var MAX_SHOTS = 5
var RELOAD = 0.2             // seconds between shots while the button is held
var STEP_TIME = 1 / 60       // longest time step per collision check

var START_LIVES = 3
var MAX_LIVES = 5
var EXTRA_LIFE = 5000        // points per extra life
var SAFE_TIME = 2.5          // seconds without damage after a new start
var WAVE_BREAK = 1.8
var OVER_GUARD = 1           // ignore the fire button right after the end

var DEBRIS = {
    cassette: { radius: 0.062, score: 20,  speed: 0.09, pieces: "reel",  sound: "boom" },
    reel:     { radius: 0.036, score: 50,  speed: 0.15, pieces: "screw", sound: "burst" },
    screw:    { radius: 0.019, score: 100, speed: 0.22, pieces: "",      sound: "pop" }
}
var MAX_CASSETTES = 7
var MAX_DEBRIS = MAX_CASSETTES * 4

var MAGNET = 0.045
var MAGNET_HEALTH = 3
var MAGNET_SCORE = 250
var MAGNET_SPEED = 0.11
var MAGNET_REACH = 0.55
var MAGNET_PULL = 0.42
var MAGNET_FIRST = 9         // seconds into a wave
var MAGNET_AGAIN = 20

// mode: "ready", "play", "paused", "over"
function create(aspect, sensitivity, random) {
    var turn = Glide.create(0, 1, sensitivity)
    turn.lo = -Infinity
    turn.hi = Infinity
    turn.step = 2 * Math.PI / TURN_STEPS * (sensitivity || 1)
    var s = { aspect: aspect, random: random || Math.random, turn: turn,
              events: [] }           // sounds to play, see Sounds.js
    newGame(s)
    return s
}

function newGame(s) {
    s.mode = "ready"
    s.score = 0
    s.lives = START_LIVES
    s.shots = []
    s.firing = s.trigger = s.thrusting = false
    s.reload = 0
    s.overTime = 0
    placeShip(s)
    startWave(s, 1)
}

function placeShip(s) {
    s.x = s.aspect / 2
    s.y = 0.5
    s.vx = s.vy = 0
    s.turn.pos = s.turn.target = s.turn.speed = 0
    s.safe = SAFE_TIME
}

function startWave(s, wave) {
    s.wave = wave
    s.debris = []
    s.magnet = null
    s.magnetTime = MAGNET_FIRST
    s.breakTime = 0
    var count = Math.min(MAX_CASSETTES, 2 + wave)
    for (var i = 0; i < count; i++) {
        var x, y
        do {
            x = s.random() * s.aspect
            y = s.random()
        } while (distance(s, x, y, s.x, s.y) < 0.34)
        addDebris(s, "cassette", x, y, s.random() * 2 * Math.PI)
    }
}

function addDebris(s, kind, x, y, angle) {
    var speed = DEBRIS[kind].speed * (0.7 + 0.6 * s.random()) * Math.min(1.6, 1 + 0.06 * (s.wave - 1))
    s.debris.push({
        kind: kind, x: x, y: y, vx: Math.sin(angle) * speed, vy: -Math.cos(angle) * speed,
        angle: s.random() * 2 * Math.PI, spin: (s.random() - 0.5) * 2.4
    })
    wrap(s, s.debris[s.debris.length - 1])
}

// Shortest way from b to a on the wrapped field
function wrapped(d, size) { return d - size * Math.round(d / size) }
function distance(s, ax, ay, bx, by) {
    return Math.hypot(wrapped(ax - bx, s.aspect), wrapped(ay - by, 1))
}
function wrap(s, thing) {
    thing.x -= s.aspect * Math.floor(thing.x / s.aspect)
    thing.y -= Math.floor(thing.y)
}

function movePlayer(s, steps, fine) {
    if (s.mode !== "paused")
        Glide.move(s.turn, steps, fine)
}

function setThrust(s, on) { s.thrusting = on && s.mode === "play" }

function togglePause(s) {
    if (s.mode === "play") {
        s.mode = "paused"
        s.events.push("pause")
    } else if (s.mode === "paused") {
        s.mode = "play"
        s.events.push("resume")
    }
    s.firing = s.trigger = s.thrusting = false
}

// Start, fire, resume, or start a new game. Keeps firing until release().
function action(s) {
    if (s.mode === "play") {
        s.firing = s.trigger = true
    } else if (s.mode === "paused") {
        togglePause(s)
    } else if (s.mode === "ready") {
        s.mode = "play"
        s.events.push("start")
    } else if (s.overTime >= OVER_GUARD) {
        newGame(s)
    }
}

function release(s) { s.firing = false }

function addScore(s, points) {
    var before = Math.floor(s.score / EXTRA_LIFE)
    s.score += points
    if (Math.floor(s.score / EXTRA_LIFE) > before && s.lives < MAX_LIVES) {
        s.lives++
        s.events.push("power")
    }
}

function breakDebris(s, i) {
    var item = s.debris[i], kind = DEBRIS[item.kind]
    s.debris.splice(i, 1)
    s.events.push(kind.sound)
    addScore(s, kind.score)
    if (kind.pieces === "") return
    var angle = s.random() * 2 * Math.PI
    for (var n = 0; n < 2; n++) {
        var a = angle + n * Math.PI + (s.random() - 0.5)
        addDebris(s, kind.pieces, item.x + Math.sin(a) * 0.02, item.y - Math.cos(a) * 0.02, a)
    }
}

function crash(s) {
    s.lives--
    s.events.push("crash")
    s.shots = []
    s.firing = s.trigger = s.thrusting = false
    if (s.lives <= 0) {
        s.mode = "over"
        s.overTime = 0
        s.events.push("over")
    } else {
        placeShip(s)
    }
}

function moveMagnet(s, dt) {
    if (!s.magnet) {
        s.magnetTime -= dt
        if (s.wave >= 2 && s.magnetTime <= 0 && s.debris.length > 0) {
            var fromLeft = s.random() < 0.5
            s.magnet = {
                x: fromLeft ? -MAGNET : s.aspect + MAGNET, y: 0.2 + 0.6 * s.random(),
                dir: fromLeft ? 1 : -1, health: MAGNET_HEALTH, hum: 0, flash: 0
            }
        }
        return
    }
    var m = s.magnet
    m.x += m.dir * MAGNET_SPEED * dt
    m.flash = Math.max(0, m.flash - dt)
    m.hum -= dt
    if (m.hum <= 0) {
        m.hum = 0.6
        s.events.push("magnet")
    }
    if (m.x < -MAGNET * 1.5 || m.x > s.aspect + MAGNET * 1.5) {
        s.magnet = null
        s.magnetTime = MAGNET_AGAIN
        return
    }
    attract(m, s, dt, 1)
    for (var i = 0; i < s.shots.length; i++) attract(m, s.shots[i], dt, 3)
}

// The pull grows towards the magnet. It does not reach around the edges.
function attract(m, thing, dt, factor) {
    var dx = m.x - thing.x, dy = m.y - thing.y, d = Math.hypot(dx, dy)
    if (d > MAGNET_REACH || d < 0.001) return
    var pull = MAGNET_PULL * factor * (1 - d / MAGNET_REACH) * dt / d
    thing.vx += dx * pull
    thing.vy += dy * pull
}

function step(s, dt) {
    var i, j
    s.safe = Math.max(0, s.safe - dt)
    s.reload = Math.max(0, s.reload - dt)
    var noseX = Math.sin(s.turn.pos), noseY = -Math.cos(s.turn.pos)

    if ((s.firing || s.trigger) && s.reload === 0 && s.shots.length < MAX_SHOTS) {
        s.shots.push({
            x: s.x + noseX * SHIP, y: s.y + noseY * SHIP, time: SHOT_TIME,
            vx: noseX * SHOT_SPEED + s.vx, vy: noseY * SHOT_SPEED + s.vy
        })
        wrap(s, s.shots[s.shots.length - 1])
        s.reload = RELOAD
        s.trigger = false
        s.events.push("shot")
    }

    if (s.thrusting) {
        s.vx += noseX * THRUST * dt
        s.vy += noseY * THRUST * dt
        s.thrustTime = (s.thrustTime || 0) - dt
        if (s.thrustTime <= 0) {
            s.thrustTime = 0.1
            s.events.push("thrust")
        }
    }
    moveMagnet(s, dt)
    var keep = Math.exp(-DRAG * dt), speed = Math.hypot(s.vx, s.vy)
    if (speed > MAX_SPEED) keep *= MAX_SPEED / speed
    s.vx *= keep
    s.vy *= keep
    s.x += s.vx * dt
    s.y += s.vy * dt
    wrap(s, s)

    for (i = s.shots.length - 1; i >= 0; i--) {
        var shot = s.shots[i]
        shot.x += shot.vx * dt
        shot.y += shot.vy * dt
        shot.time -= dt
        wrap(s, shot)
        var m = s.magnet
        if (m && Math.hypot(shot.x - m.x, shot.y - m.y) < MAGNET + SHOT) {
            s.shots.splice(i, 1)
            m.flash = 0.08
            s.events.push(--m.health > 0 ? "dent" : "boom")
            if (m.health <= 0) {
                addScore(s, MAGNET_SCORE)
                s.magnet = null
                s.magnetTime = MAGNET_AGAIN
            }
        } else if (shot.time <= 0) {
            s.shots.splice(i, 1)
        }
    }

    for (i = s.debris.length - 1; i >= 0; i--) {
        var item = s.debris[i], radius = DEBRIS[item.kind].radius
        item.x += item.vx * dt
        item.y += item.vy * dt
        item.angle += item.spin * dt
        wrap(s, item)
        for (j = s.shots.length - 1; j >= 0; j--) {
            if (distance(s, s.shots[j].x, s.shots[j].y, item.x, item.y) < radius + SHOT) {
                s.shots.splice(j, 1)
                breakDebris(s, i)
                item = null
                break
            }
        }
        if (item && s.safe <= 0 && distance(s, s.x, s.y, item.x, item.y) < radius * 0.9 + SHIP * 0.8) {
            breakDebris(s, i)
            crash(s)
            return
        }
    }
    if (s.magnet && s.safe <= 0 && Math.hypot(s.x - s.magnet.x, s.y - s.magnet.y) < MAGNET * 0.9 + SHIP * 0.8) {
        s.magnet = null
        s.magnetTime = MAGNET_AGAIN
        crash(s)
        return
    }

    if (s.debris.length === 0) {
        if (s.breakTime === 0) {
            s.breakTime = WAVE_BREAK
            s.magnet = null
            s.events.push("cleared")
        } else {
            s.breakTime = Math.max(0, s.breakTime - dt)
            if (s.breakTime === 0) startWave(s, s.wave + 1)
        }
    }
}

function advance(s, dt) {
    if (s.mode === "paused")
        return
    if (s.mode === "over") s.overTime += dt
    var count = Math.max(1, Math.ceil(dt / STEP_TIME - 1e-6))
    for (var n = 0; n < count; n++) {
        Glide.advance(s.turn, dt / count)
        if (s.mode === "play") step(s, dt / count)
    }
}
