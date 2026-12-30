.pragma library
.import "Glide.js" as Glide

// Tape Breaker rules and physics, independent of rendering. Unit: the field is 1 high and
// `aspect` wide; positions are centres, speeds are units per second.

var COLS = 12
var ROWS = 8
var BLOCKS_Y = 0.1           // top edge of the first row
var BLOCK_H = 0.045
var BALL = 0.024
var PADDLE_Y = 0.94
var PADDLE_H = 0.022
var PADDLE_HALF = 0.11
var PADDLE_HALF_WIDE = 0.17
var FLOOR_Y = 0.985          // the TAB safety floor

var BALL_SPEED = 0.72
var BALL_SPEED_LEVEL = 0.05  // added per level
var BALL_SPEED_MAX = 1.4
var BALL_SPEEDUP = 1.015     // per paddle hit
var SLOW_FACTOR = 0.65
var MAX_ANGLE = Math.PI / 3  // from vertical, so a ball never gets stuck flying sideways
var MAX_BALLS = 6
var MAX_LIVES = 5
var STEP_LENGTH = 0.008      // longest ball move per collision check

var DROP_CHANCE = 0.2
var DROP_SPEED = 0.26
var DROP_W = 0.1
var DROP_H = 0.045
var MAX_DROPS = 3

// weight: relative frequency; seconds: how long the effect lasts
var POWERUPS = {
    LP:   { weight: 5, seconds: 18, name: "LONG PLAY" },      // wide paddle
    SLO:  { weight: 4, seconds: 12, name: "SLOW MOTION" },    // slow ball
    DUB:  { weight: 4, seconds: 0,  name: "DUBBING" },        // two more balls
    HEAD: { weight: 2, seconds: 7,  name: "CLEAN HEAD" },     // ball cuts through blocks
    TAB:  { weight: 3, seconds: 0,  name: "WRITE PROTECT" },  // floor that saves one ball
    EXT:  { weight: 1, seconds: 0,  name: "EXTRA TAPE" }
}

// Digits are the hits a block takes.
var LEVELS = [
    // Tracking lines
    ["............",
     "111111111111",
     "............",
     "11.11..11.11",
     "............",
     "222222222222",
     "111111111111"],
    // Play
    ["...22.......",
     "...2112.....",
     "...211112...",
     "...21111112.",
     "...211112...",
     "...2112.....",
     "...22......."],
    // Cassette
    ["222222222222",
     "2..........2",
     "2.333..333.2",
     "2.3.3113.3.2",
     "2.333..333.2",
     "2..........2",
     "222.1111.222"],
    // Rewind
    [".....2.....2",
     "...112...112",
     ".11112.11112",
     "311112311112",
     ".11112.11112",
     "...112...112",
     ".....2.....2"],
    // Static
    ["1.2.1.3.1.2.",
     ".1.2.1.3.1.2",
     "2.1.2.1.3.1.",
     ".2.1.2.1.3.1",
     "1.2.1.2.1.3.",
     ".1.2.1.2.1.3"],
    // Television
    ["..3......3..",
     "...3....3...",
     "333333333333",
     "3.1111112..3",
     "3.1111112.23",
     "3.1111112..3",
     "333333333333",
     ".33......33."]
]

// mode: "ready" (ball sits on the paddle), "play", "paused", "over"
function create(aspect, sensitivity, random) {
    var s = {
        aspect: aspect, random: random || Math.random, mode: "ready",
        paddle: Glide.create(PADDLE_HALF, aspect - PADDLE_HALF, sensitivity),
        events: []           // sounds to play, see Sounds.js
    }
    newGame(s)
    return s
}

function newGame(s) {
    s.score = 0
    s.lives = 3
    s.level = 1
    loadLevel(s)
}

function loadLevel(s) {
    // After the last level they repeat, faster and with tougher blocks.
    var round = Math.floor((s.level - 1) / LEVELS.length)
    var map = LEVELS[(s.level - 1) % LEVELS.length]
    s.blocks = []
    s.blocksLeft = 0
    for (var r = 0; r < ROWS; r++) {
        for (var c = 0; c < COLS; c++) {
            var hits = map[r] ? parseInt(map[r][c]) || 0 : 0
            if (hits > 0) {
                hits = Math.min(3, hits + round)
                s.blocksLeft++
            }
            s.blocks.push(hits)
        }
    }
    s.blocksChanged = true       // cleared by the view
    prepareServe(s)
}

function prepareServe(s) {
    s.mode = "ready"
    s.hits = 0
    s.drops = []
    s.effects = { LP: 0, SLO: 0, HEAD: 0 }
    s.floor = false
    s.message = ""
    s.messageTime = 0
    resizePaddle(s)
    s.balls = [{ x: s.paddle.pos, y: PADDLE_Y - (PADDLE_H + BALL) / 2, dx: 0, dy: -1 }]
}

function paddleHalf(s) { return s.effects.LP > 0 ? PADDLE_HALF_WIDE : PADDLE_HALF }

function resizePaddle(s) {
    var half = paddleHalf(s)
    Glide.setRange(s.paddle, half, s.aspect - half)
}

function ballSpeed(s) {
    var speed = (BALL_SPEED + BALL_SPEED_LEVEL * (s.level - 1)) * Math.pow(BALL_SPEEDUP, s.hits)
    return Math.min(BALL_SPEED_MAX, speed) * (s.effects.SLO > 0 ? SLOW_FACTOR : 1)
}

function movePlayer(s, steps, fine) {
    if (s.mode !== "paused")
        Glide.move(s.paddle, steps, fine)
}

function togglePause(s) {
    if (s.mode !== "play" && s.mode !== "paused") return
    s.mode = s.mode === "play" ? "paused" : "play"
    s.events.push(s.mode === "play" ? "resume" : "pause")
}

// Launch, pause, resume, or start a new game.
function action(s) {
    if (s.mode === "over") {
        newGame(s)
    } else if (s.mode === "ready") {
        aim(s.balls[0], (s.random() - 0.5) * 0.8)
        s.mode = "play"
        s.events.push("start")
    } else {
        togglePause(s)
    }
}

function aim(ball, angle) {
    angle = Glide.clamp(angle, -MAX_ANGLE, MAX_ANGLE)
    ball.dx = Math.sin(angle)
    ball.dy = -Math.cos(angle)
}

function pickPowerup(s) {
    var total = 0, key
    for (key in POWERUPS) total += POWERUPS[key].weight
    var roll = s.random() * total
    for (key in POWERUPS) {
        roll -= POWERUPS[key].weight
        if (roll < 0) return key
    }
    return "LP"
}

function applyPowerup(s, key) {
    s.score += 50
    s.events.push("power")
    s.message = POWERUPS[key].name
    s.messageTime = 1.5
    if (key in s.effects) {
        s.effects[key] = POWERUPS[key].seconds
        resizePaddle(s)
    } else if (key === "TAB") {
        s.floor = true
    } else if (key === "EXT") {
        s.lives = Math.min(MAX_LIVES, s.lives + 1)
    } else if (key === "DUB") {
        var source = s.balls[0]
        for (var i = -1; i <= 1; i += 2) {
            if (s.balls.length >= MAX_BALLS) break
            var ball = { x: source.x, y: source.y, dx: 0, dy: 0 }
            aim(ball, Math.atan2(source.dx, Math.abs(source.dy)) + i * 0.4)
            if (source.dy > 0) ball.dy = -ball.dy
            s.balls.push(ball)
        }
    }
}

// Index of a block the ball overlaps, or -1.
function blockAt(s, x, y) {
    var w = s.aspect / COLS, half = BALL / 2
    var c0 = Math.max(0, Math.floor((x - half) / w)), c1 = Math.min(COLS - 1, Math.floor((x + half) / w))
    var r0 = Math.max(0, Math.floor((y - half - BLOCKS_Y) / BLOCK_H))
    var r1 = Math.min(ROWS - 1, Math.floor((y + half - BLOCKS_Y) / BLOCK_H))
    var best = -1, bestDistance = 1e9
    for (var r = r0; r <= r1; r++) {
        for (var c = c0; c <= c1; c++) {
            if (s.blocks[r * COLS + c] <= 0) continue
            var distance = Math.abs((c + 0.5) * w - x) + Math.abs(BLOCKS_Y + (r + 0.5) * BLOCK_H - y)
            if (distance < bestDistance) { bestDistance = distance; best = r * COLS + c }
        }
    }
    return best
}

function hitBlock(s, i) {
    var hits = s.effects.HEAD > 0 ? s.blocks[i] : 1
    s.blocks[i] -= hits
    s.score += 10 * hits
    s.blocksChanged = true
    if (s.blocks[i] > 0) {
        s.events.push("crack")
        return
    }
    // Higher rows sound higher.
    var row = Math.floor(i / COLS)
    s.events.push(row < 3 ? "block3" : row < 5 ? "block2" : "block1")
    s.blocksLeft--
    if (s.drops.length < MAX_DROPS && s.random() < DROP_CHANCE) {
        s.drops.push({
            key: pickPowerup(s), x: (i % COLS + 0.5) * s.aspect / COLS,
            y: BLOCKS_Y + (row + 0.5) * BLOCK_H
        })
    }
}

// Moves one ball along one axis; returns false if a block stopped it.
function moveAxis(s, ball, dx, dy) {
    var i = blockAt(s, ball.x + dx, ball.y + dy)
    if (i >= 0) {
        hitBlock(s, i)
        if (!(s.effects.HEAD > 0)) return false
    }
    ball.x += dx
    ball.y += dy
    return true
}

// Returns false when the ball is lost.
function moveBall(s, ball, length) {
    if (!moveAxis(s, ball, ball.dx * length, 0)) ball.dx = -ball.dx
    if (!moveAxis(s, ball, 0, ball.dy * length)) ball.dy = -ball.dy

    var half = BALL / 2
    if (ball.x < half || ball.x > s.aspect - half || ball.y < half) s.events.push("wall")
    if (ball.x < half) { ball.x = half; ball.dx = Math.abs(ball.dx) }
    else if (ball.x > s.aspect - half) { ball.x = s.aspect - half; ball.dx = -Math.abs(ball.dx) }
    if (ball.y < half) { ball.y = half; ball.dy = Math.abs(ball.dy) }

    if (ball.dy > 0) {
        var reach = paddleHalf(s) + half
        if (Math.abs(ball.y - PADDLE_Y) <= (PADDLE_H + BALL) / 2 && Math.abs(ball.x - s.paddle.pos) <= reach) {
            ball.y = PADDLE_Y - (PADDLE_H + BALL) / 2
            aim(ball, (ball.x - s.paddle.pos) / reach * MAX_ANGLE)
            s.hits++
            s.events.push("paddle")
        } else if (s.floor && ball.y + half >= FLOOR_Y) {
            ball.y = FLOOR_Y - half
            ball.dy = -Math.abs(ball.dy)
            s.floor = false
            s.events.push("saved")
        }
    }
    return ball.y < 1 + half
}

function advance(s, dt) {
    if (s.mode === "paused")
        return
    Glide.advance(s.paddle, dt)
    if (s.mode === "ready")
        s.balls[0].x = s.paddle.pos
    if (s.mode !== "play")
        return

    s.messageTime = Math.max(0, s.messageTime - dt)
    for (var key in s.effects)
        s.effects[key] = Math.max(0, s.effects[key] - dt)
    resizePaddle(s)

    for (var d = s.drops.length - 1; d >= 0; d--) {
        var drop = s.drops[d]
        drop.y += DROP_SPEED * dt
        if (Math.abs(drop.y - PADDLE_Y) <= (DROP_H + PADDLE_H) / 2
                && Math.abs(drop.x - s.paddle.pos) <= paddleHalf(s) + DROP_W / 2) {
            s.drops.splice(d, 1)
            applyPowerup(s, drop.key)
        } else if (drop.y > 1 + DROP_H) {
            s.drops.splice(d, 1)
        }
    }

    var distance = ballSpeed(s) * dt
    var count = Math.max(1, Math.ceil(distance / STEP_LENGTH))
    for (var n = 0; n < count; n++) {
        for (var b = s.balls.length - 1; b >= 0; b--) {
            if (!moveBall(s, s.balls[b], distance / count))
                s.balls.splice(b, 1)
            if (s.blocksLeft === 0) {
                s.score += 100
                s.level++
                s.events.push("cleared")
                loadLevel(s)
                return
            }
        }
    }
    if (s.balls.length === 0) {
        s.lives--
        prepareServe(s)
        if (s.lives <= 0)
            s.mode = "over"
        s.events.push(s.mode === "over" ? "over" : "lost")
    }
}
