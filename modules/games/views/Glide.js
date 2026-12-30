.pragma library

// Paddle movement shared by the games: turns encoder steps into smooth motion.

// Whole steps arrive at most about 12 times per second, so 12 steps cover the whole range at
// normal sensitivity. The paddle follows them as a critically damped spring: moving at a
// fixed speed would stop and start again between two steps.
var STEPS = 12
// Higher stiffness reacts faster but shows the individual updates more.
var STIFFNESS_STEPS = 25     // buttons, keys and whole encoder steps
var STIFFNESS_FINE = 80      // fine encoder reports: only hides radio jitter

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }

function create(lo, hi, sensitivity) {
    var middle = (lo + hi) / 2
    return {
        lo: lo, hi: hi, step: (hi - lo) / STEPS * (sensitivity || 1),
        pos: middle, target: middle, speed: 0, stiffness: STIFFNESS_STEPS
    }
}

function move(p, steps, fine) {
    p.stiffness = fine ? STIFFNESS_FINE : STIFFNESS_STEPS
    p.target = clamp(p.target + steps * p.step, p.lo, p.hi)
}

// For a paddle that changes its size.
function setRange(p, lo, hi) {
    p.lo = lo
    p.hi = hi
    p.target = clamp(p.target, lo, hi)
    p.pos = clamp(p.pos, lo, hi)
}

// Exact solution of the spring for one time step, so it is stable at any frame rate.
function advance(p, dt) {
    var decay = Math.exp(-p.stiffness * dt)
    var offset = p.pos - p.target
    var c = (p.speed + p.stiffness * offset) * dt
    p.speed = (p.speed - p.stiffness * c) * decay
    p.pos = p.target + (offset + c) * decay
    if (p.pos < p.lo || p.pos > p.hi) {
        p.pos = clamp(p.pos, p.lo, p.hi)
        p.speed = 0
    }
}
