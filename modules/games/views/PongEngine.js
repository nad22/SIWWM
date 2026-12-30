.pragma library

// Pong rules and physics, independent of rendering. Unit: the field is 1 high and
// `aspect` wide; positions are centres, speeds are units per second.

var PADDLE_HALF = 0.09
var PADDLE_X = 0.03          // gap between field edge and paddle
var PADDLE_W = 0.022
var BALL = 0.028
var WIN_SCORE = 11

var MIN_Y = PADDLE_HALF
var MAX_Y = 1 - PADDLE_HALF
// The remote reports at most about 12 encoder steps per second, so 12 steps cover the
// whole field at normal sensitivity. The paddle follows them as a critically damped spring:
// moving at a fixed speed would stop and start again between two steps.
var STEP = (MAX_Y - MIN_Y) / 12
// Higher stiffness reacts faster but shows the individual updates more.
var STIFFNESS_STEPS = 25     // buttons, keys and whole encoder steps
var STIFFNESS_FINE = 80      // fine encoder reports: only hides radio jitter
var CPU_SPEED = 0.62
var CPU_ERROR = PADDLE_HALF * 1.35
var BALL_SPEED = 0.8
var BALL_SPEED_MAX = 1.7
var BALL_SPEEDUP = 1.05      // per paddle hit
var MAX_ANGLE = Math.PI * 0.28

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }
function approach(v, target, maxDelta) { return v + clamp(target - v, -maxDelta, maxDelta) }

// mode: "ready" (wait for serve), "play", "paused", "over"
function create(aspect, sensitivity, random) {
    return {
        aspect: aspect, random: random || Math.random, mode: "ready",
        sensitivity: sensitivity || 1,
        player: 0.5, playerSpeed: 0, stiffness: STIFFNESS_STEPS, target: 0.5, cpu: 0.5, cpuError: 0,
        ballX: aspect / 2, ballY: 0.5, vx: 0, vy: 0, hits: 0,
        playerScore: 0, cpuScore: 0, serveDir: 1
    }
}

function movePlayer(s, steps, fine) {
    s.stiffness = fine ? STIFFNESS_FINE : STIFFNESS_STEPS
    if (s.mode !== "paused")
        s.target = clamp(s.target + steps * STEP * s.sensitivity, MIN_Y, MAX_Y)
}

// The one action button: serve, pause, resume, or start a new match.
function action(s) {
    if (s.mode === "play") {
        s.mode = "paused"
    } else if (s.mode === "paused") {
        s.mode = "play"
    } else {
        if (s.mode === "over") {
            s.playerScore = s.cpuScore = 0
            s.serveDir = 1
        }
        s.ballX = s.aspect / 2
        s.ballY = 0.5
        s.hits = 0
        s.vx = s.serveDir * BALL_SPEED
        s.vy = (s.random() - 0.5) * 0.7
        s.cpuError = 0       // the computer never misses a serve
        s.mode = "play"
    }
}

function aimCpu(s) { s.cpuError = (s.random() * 2 - 1) * CPU_ERROR }

function point(s, playerWon) {
    if (playerWon) s.playerScore++
    else s.cpuScore++
    s.serveDir = playerWon ? 1 : -1      // serve towards whoever lost the point
    s.ballX = s.aspect / 2
    s.ballY = 0.5
    s.mode = Math.max(s.playerScore, s.cpuScore) >= WIN_SCORE ? "over" : "ready"
}

// Bounce off a paddle whose face is at faceX if the ball crossed it this step.
function hitPaddle(s, oldX, oldY, faceX, paddleY, dir) {
    if ((oldX - faceX) * dir < 0 || (s.ballX - faceX) * dir > 0)
        return false
    var t = oldX === s.ballX ? 0 : (oldX - faceX) / (oldX - s.ballX)
    var y = oldY + (s.ballY - oldY) * t
    var reach = PADDLE_HALF + BALL / 2
    if (Math.abs(y - paddleY) > reach)
        return false
    s.hits++
    var speed = Math.min(BALL_SPEED_MAX, BALL_SPEED * Math.pow(BALL_SPEEDUP, s.hits))
    var angle = (y - paddleY) / reach * MAX_ANGLE
    s.ballX = faceX
    s.ballY = y
    s.vx = dir * speed * Math.cos(angle)
    s.vy = speed * Math.sin(angle)
    return true
}

// Exact solution of the spring for one time step, so it is stable at any frame rate.
function glidePlayer(s, dt) {
    var decay = Math.exp(-s.stiffness * dt)
    var offset = s.player - s.target
    var c = (s.playerSpeed + s.stiffness * offset) * dt
    s.playerSpeed = (s.playerSpeed - s.stiffness * c) * decay
    s.player = s.target + (offset + c) * decay
    if (s.player < MIN_Y || s.player > MAX_Y) {
        s.player = clamp(s.player, MIN_Y, MAX_Y)
        s.playerSpeed = 0
    }
}

function advance(s, dt) {
    if (s.mode === "paused")
        return
    glidePlayer(s, dt)
    if (s.mode !== "play")
        return

    var aim = s.vx > 0 ? clamp(s.ballY + s.cpuError, MIN_Y, MAX_Y) : 0.5
    s.cpu = approach(s.cpu, aim, CPU_SPEED * dt)

    var oldX = s.ballX, oldY = s.ballY
    s.ballX += s.vx * dt
    s.ballY += s.vy * dt

    var top = BALL / 2, bottom = 1 - BALL / 2
    if (s.ballY < top) { s.ballY = 2 * top - s.ballY; s.vy = Math.abs(s.vy) }
    else if (s.ballY > bottom) { s.ballY = 2 * bottom - s.ballY; s.vy = -Math.abs(s.vy) }

    var face = PADDLE_X + PADDLE_W + BALL / 2
    if (s.vx < 0) {
        if (hitPaddle(s, oldX, oldY, face, s.player, 1)) aimCpu(s)
    } else {
        hitPaddle(s, oldX, oldY, s.aspect - face, s.cpu, -1)
    }

    if (s.ballX < -BALL) point(s, false)
    else if (s.ballX > s.aspect + BALL) point(s, true)
}
