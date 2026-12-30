.pragma library
.import "Glide.js" as Glide

// Static Storm rules, independent of rendering: interference drifts down the screen and a
// head cleaner shoots it away. There are no lives; the picture signal wears out instead.
// Unit: the field is 1 high and `aspect` wide; positions are centres, speeds per second.

var CART_Y = 0.93
var CART_HALF = 0.055
var CART_H = 0.05
var SHOT_SPEED = 1.3
var SHOT_W = 0.008
var SHOT_H = 0.035
var MAX_SHOTS = 5
var RELOAD = 0.2             // seconds between shots while the button is held
var MAX_SPARKS = 8
var SPARK = 0.018
var MAX_FOES = 24
var STEP_TIME = 1 / 60       // longest time step per collision check

var HIT_COST = 25
var LEAK_COST = 10
var WAVE_BONUS = 15          // signal regained per cleared wave
var SAFE_TIME = 1.5          // seconds without damage after a hit
var WAVE_BREAK = 2
var OVER_GUARD = 1           // ignore the fire button right after the end

// Snow sways down in a chain, ghosts zigzag between the edges, dropouts hover and spark.
var KINDS = {
    snow:    { size: 0.06,  health: 1, score: 10, fall: 0.085 },
    ghost:   { size: 0.055, health: 1, score: 20, fall: 0.1 },
    dropout: { size: 0.08,  health: 3, score: 50, fall: 0.12 }
}
var HOVER_TIME = 9           // a dropout then gives up and falls

// mode: "ready", "play", "paused", "over"
function create(aspect, sensitivity, random) {
    var s = {
        aspect: aspect, random: random || Math.random,
        paddle: Glide.create(CART_HALF, aspect - CART_HALF, sensitivity),
        events: []           // sounds to play, see Sounds.js
    }
    newGame(s)
    return s
}

function newGame(s) {
    s.mode = "ready"
    s.score = 0
    s.signal = 100
    s.shots = []
    s.sparks = []
    s.foes = []
    s.firing = s.trigger = false
    s.reload = 0
    s.safe = 0
    s.overTime = 0
    startWave(s, 1)
}

function pace(s) { return Math.min(1.8, 1 + 0.07 * (s.wave - 1)) }

function startWave(s, wave) {
    s.wave = wave
    s.breakTime = WAVE_BREAK
    s.squads = []
    var count = Math.min(7, 2 + Math.floor(wave / 2))
    for (var i = 0; i < count; i++) {
        var kind = "snow"
        if (wave >= 2 && i % 3 === 1) kind = "ghost"
        if (wave >= 3 && i % 3 === 2) kind = "dropout"
        s.squads.push(kind)
    }
    s.squadTime = 0
}

function spawnSquad(s, kind) {
    var size = kind === "snow" ? 5 : kind === "ghost" ? 3 : Math.min(3, 1 + Math.floor(s.wave / 5))
    var sway = 0.12 + s.random() * 0.12
    var margin = sway + 0.05
    var x = margin + s.random() * (s.aspect - 2 * margin)
    var side = s.random() < 0.5 ? -1 : 1
    for (var i = 0; i < size && s.foes.length < MAX_FOES; i++) {
        var foe = {
            kind: kind, health: KINDS[kind].health, time: 0, flash: 0,
            x: x, y: -0.06 - i * (kind === "snow" ? 0.075 : 0.12), baseX: x, sway: sway, phase: i * 0.55,
            dir: side, hoverY: 0.16 + 0.1 * i, spark: 0.8 + s.random()
        }
        if (kind === "ghost")
            foe.x = side > 0 ? 0.06 : s.aspect - 0.06
        else if (kind === "dropout")
            foe.x = s.aspect * (i + 1) / (size + 1)
        s.foes.push(foe)
    }
}

function movePlayer(s, steps, fine) {
    if (s.mode !== "paused")
        Glide.move(s.paddle, steps, fine)
}

function togglePause(s) {
    if (s.mode !== "play" && s.mode !== "paused") return
    s.mode = s.mode === "play" ? "paused" : "play"
    s.events.push(s.mode === "play" ? "resume" : "pause")
    s.firing = s.trigger = false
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

function damage(s, amount) {
    s.signal = Math.max(0, s.signal - amount)
    if (s.signal === 0) {
        s.mode = "over"
        s.events.push("over")
        s.overTime = 0
        s.firing = s.trigger = false
    }
}

function hitCart(s) {
    if (s.safe > 0) return
    s.safe = SAFE_TIME
    s.events.push("crash")
    damage(s, HIT_COST)
}

function moveFoe(s, foe, dt) {
    var half = KINDS[foe.kind].size / 2
    var fall = KINDS[foe.kind].fall * pace(s)
    foe.time += dt
    foe.flash = Math.max(0, foe.flash - dt)
    if (foe.kind === "snow") {
        foe.y += fall * dt
        foe.x = foe.baseX + foe.sway * Math.sin(foe.time * 1.7 * pace(s) + foe.phase)
    } else if (foe.kind === "ghost") {
        foe.y += fall * dt
        foe.x += foe.dir * 0.5 * pace(s) * dt
        if (foe.x < half) foe.dir = 1
        else if (foe.x > s.aspect - half) foe.dir = -1
    } else {
        if (foe.y < foe.hoverY || foe.time > HOVER_TIME)
            foe.y += fall * dt
        foe.x += foe.dir * 0.14 * dt
        if (foe.x < half) foe.dir = 1
        else if (foe.x > s.aspect - half) foe.dir = -1
        foe.spark -= dt * pace(s)
        if (foe.spark <= 0 && foe.y > 0.05 && foe.y < 0.6) {
            foe.spark = 1.7
            if (s.sparks.length < MAX_SPARKS) {
                s.sparks.push({ x: foe.x, y: foe.y + half })
                s.events.push("spark")
            }
        }
    }
}

function step(s, dt) {
    var i, j
    s.safe = Math.max(0, s.safe - dt)
    s.reload = Math.max(0, s.reload - dt)
    if ((s.firing || s.trigger) && s.reload === 0 && s.shots.length < MAX_SHOTS) {
        s.shots.push({ x: s.paddle.pos, y: CART_Y - CART_H / 2 - SHOT_H / 2 })
        s.reload = RELOAD
        s.events.push("shot")
        s.trigger = false
    }

    if (s.breakTime > 0) {
        s.breakTime = Math.max(0, s.breakTime - dt)
    } else if (s.squads.length > 0) {
        s.squadTime -= dt
        if (s.squadTime <= 0) {
            spawnSquad(s, s.squads.shift())
            s.squadTime = 3.6 / pace(s)
        }
    } else if (s.foes.length === 0) {
        s.score += 100
        s.events.push("cleared")
        s.signal = Math.min(100, s.signal + WAVE_BONUS)
        startWave(s, s.wave + 1)
    }

    for (i = s.shots.length - 1; i >= 0; i--) {
        s.shots[i].y -= SHOT_SPEED * dt
        if (s.shots[i].y < -SHOT_H) s.shots.splice(i, 1)
    }

    var sparkSpeed = 0.42 * pace(s)
    for (i = s.sparks.length - 1; i >= 0; i--) {
        var spark = s.sparks[i]
        spark.y += sparkSpeed * dt
        if (Math.abs(spark.y - CART_Y) < (CART_H + SPARK) / 2
                && Math.abs(spark.x - s.paddle.pos) < CART_HALF + SPARK / 2) {
            s.sparks.splice(i, 1)
            hitCart(s)
        } else if (spark.y > 1 + SPARK) {
            s.sparks.splice(i, 1)
        }
    }

    for (i = s.foes.length - 1; i >= 0; i--) {
        var foe = s.foes[i], kind = KINDS[foe.kind], half = kind.size / 2
        moveFoe(s, foe, dt)
        for (j = s.shots.length - 1; j >= 0 && foe.health > 0; j--) {
            if (Math.abs(s.shots[j].x - foe.x) < half + SHOT_W / 2
                    && Math.abs(s.shots[j].y - foe.y) < half + SHOT_H / 2) {
                s.shots.splice(j, 1)
                foe.health--
                foe.flash = 0.08
                if (foe.health > 0) s.events.push("dent")
            }
        }
        if (foe.health <= 0) {
            s.score += kind.score
            s.events.push(foe.kind === "dropout" ? "burst" : "pop")
            s.foes.splice(i, 1)
        } else if (Math.abs(foe.y - CART_Y) < half + CART_H / 2
                && Math.abs(foe.x - s.paddle.pos) < half + CART_HALF) {
            s.foes.splice(i, 1)
            hitCart(s)
        } else if (foe.y > 1 + half) {
            s.foes.splice(i, 1)
            s.events.push("leak")
            damage(s, LEAK_COST)
        }
        if (s.mode !== "play") return
    }
}

function advance(s, dt) {
    if (s.mode === "paused")
        return
    if (s.mode === "over") s.overTime += dt
    var count = Math.max(1, Math.ceil(dt / STEP_TIME - 1e-6))
    for (var n = 0; n < count; n++) {
        Glide.advance(s.paddle, dt / count)
        if (s.mode === "play") step(s, dt / count)
    }
}
