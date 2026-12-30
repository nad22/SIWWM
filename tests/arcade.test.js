// Lets bots play Tape Breaker and Static Storm: node tests/arcade.test.js
const assert = require("node:assert/strict");
const { load } = require("./games-loader.js");
const T = load("TapeBreakerEngine.js");
const S = load("StaticStormEngine.js");

function seeded(seed) {
    return () => (seed = (seed * 16807) % 2147483647) / 2147483647;
}
const avg = list => list.reduce((a, b) => a + b, 0) / list.length;

// Turn towards x like a hand on the encoder: at most two turns per second.
function steer(E, s, x, dt) {
    const steps = (x - s.paddle.target) / s.paddle.step;
    E.movePlayer(s, Math.max(-48 * dt, Math.min(48 * dt, steps)), true);
}

// ---- Tape Breaker

T.LEVELS.forEach((map, i) => {
    assert.ok(map.length <= T.ROWS, `level ${i + 1} is too high`);
    map.forEach(row => assert.match(row, /^[.123]{12}$/, `level ${i + 1} row "${row}"`));
});

function breaker(seed, skill, fps, aspect, maxLevel, maxTime) {
    const s = T.create(aspect, 1, seeded(seed)), rnd = seeded(seed + 99);
    const seen = new Set();
    let time = 0, offset = 0, hits = -1, levelStart = 0, longest = 0, level = 1;
    while (s.mode !== "over" && s.level <= maxLevel && time < maxTime) {
        if (s.mode === "ready") T.action(s);
        const ball = s.balls.filter(b => b.dy > 0).sort((a, b) => b.y - a.y)[0];
        if (s.hits !== hits) { hits = s.hits; offset = (rnd() - 0.5) * 1.6 * T.paddleHalf(s); }
        if (skill && ball) steer(T, s, ball.x + offset, 1 / fps);
        T.advance(s, 1 / fps);
        time += 1 / fps;
        if (s.level !== level) { longest = Math.max(longest, time - levelStart); levelStart = time; level = s.level; }
        s.drops.forEach(d => seen.add(d.key));
        const half = T.paddleHalf(s);
        assert.ok(s.paddle.pos >= half - 1e-9 && s.paddle.pos <= aspect - half + 1e-9, "paddle must stay on the field");
        assert.ok(s.balls.length <= T.MAX_BALLS && s.drops.length <= T.MAX_DROPS && s.lives <= T.MAX_LIVES);
        for (const b of s.balls) {
            assert.ok(b.x >= T.BALL / 2 - 1e-9 && b.x <= aspect - T.BALL / 2 + 1e-9 && b.y >= T.BALL / 2 - 1e-9, "ball left the field");
            assert.ok(Math.abs(b.dy) >= 0.49 && Math.abs(Math.hypot(b.dx, b.dy) - 1) < 1e-6, "ball must keep moving vertically");
        }
        assert.equal(s.blocksLeft, s.blocks.filter(b => b > 0).length);
    }
    return { s, time, longest, seen };
}

const seen = new Set();
for (const [fps, aspect] of [[60, 1.365], [20, 1.365], [60, 1.82]]) {
    const good = [], idle = [];
    for (let seed = 1; seed <= 25; seed++) {
        good.push(breaker(seed, true, fps, aspect, 7, 3600));
        idle.push(breaker(seed, false, fps, aspect, 7, 3600));
    }
    good.forEach(g => g.seen.forEach(k => seen.add(k)));
    console.log(`Tape Breaker ${fps} fps, ${aspect}: bot reaches tape ${avg(good.map(g => g.s.level)).toFixed(1)}`
        + ` (slowest tape ${Math.max(...good.map(g => g.longest)).toFixed(0)} s), idle game lasts ${avg(idle.map(g => g.time)).toFixed(0)} s`);
    assert.ok(idle.every(g => g.s.mode === "over"), "doing nothing must lose");
    assert.ok(avg(good.map(g => g.s.level)) > 4, "a player who follows the ball must get through the tapes");
    assert.ok(good.every(g => g.time < 3600), "no tape may become endless");
}
assert.deepEqual([...seen].sort(), Object.keys(T.POWERUPS).sort(), "every power-up must appear");

{
    const s = T.create(1.4, 1, seeded(1));
    T.movePlayer(s, 3, true); T.advance(s, 0.05); T.advance(s, 0.05);
    assert.equal(s.balls[0].x, s.paddle.pos, "the waiting ball must follow the paddle");
    T.action(s); assert.equal(s.mode, "play");
    T.applyPowerup(s, "LP"); assert.equal(T.paddleHalf(s), T.PADDLE_HALF_WIDE);
    const fast = T.ballSpeed(s); T.applyPowerup(s, "SLO"); assert.ok(T.ballSpeed(s) < fast);
    T.applyPowerup(s, "DUB"); assert.equal(s.balls.length, 3);
    for (let i = 0; i < 4; i++) T.applyPowerup(s, "DUB");
    assert.equal(s.balls.length, T.MAX_BALLS);
    for (let i = 0; i < 4; i++) T.applyPowerup(s, "EXT");
    assert.equal(s.lives, T.MAX_LIVES);
    // Two balls miss the paddle: the floor saves the first one only.
    s.drops = []; s.random = () => 0.99;
    s.paddle.pos = s.paddle.target = s.paddle.lo;
    s.balls = [{ x: 1.2, y: 0.95, dx: 0, dy: 1 }];
    T.applyPowerup(s, "TAB");
    for (let i = 0; i < 8; i++) T.advance(s, 1 / 60);
    assert.ok(!s.floor && s.balls.length === 1 && s.balls[0].dy < 0, "TAB must save one ball");
    // HEAD cuts through a whole column.
    T.applyPowerup(s, "HEAD");
    const before = s.blocksLeft;
    s.balls = [{ x: 0.06, y: 0.6, dx: 0, dy: -1 }];
    for (let i = 0; i < 60; i++) T.advance(s, 1 / 60);
    assert.equal(before - s.blocksLeft, 4, "HEAD must cut through all blocks in its way");
    const lives = s.lives;
    s.balls = [{ x: 1.2, y: 0.99, dx: 0, dy: 1 }];
    for (let i = 0; i < 6; i++) T.advance(s, 1 / 60);
    assert.equal(s.lives, lives - 1); assert.equal(s.mode, "ready");
    assert.equal(T.paddleHalf(s), T.PADDLE_HALF, "effects must end with the ball");
    T.action(s); T.togglePause(s); assert.equal(s.mode, "paused");
    const y = s.balls[0].y; T.advance(s, 0.05); assert.equal(s.balls[0].y, y);
}

// ---- Static Storm

function storm(seed, skill, fps, aspect, maxTime) {
    const s = S.create(aspect, 1, seeded(seed)), kinds = new Set();
    let time = 0;
    S.action(s);
    while (s.mode !== "over" && time < maxTime) {
        if (skill) {
            // Aim at the lowest target, lead it a little, and step aside for sparks.
            const foe = s.foes.filter(f => f.y > 0).sort((a, b) => b.y - a.y)[0];
            let x = s.paddle.target;
            if (foe) {
                const t = (S.CART_Y - foe.y) / S.SHOT_SPEED;
                x = foe.x + (foe.px === undefined ? 0 : (foe.x - foe.px) * fps * t);
            }
            const danger = s.sparks.find(p => p.y > 0.7 && Math.abs(p.x - s.paddle.pos) < 0.1);
            if (danger) x = danger.x + (danger.x > aspect / 2 ? -0.16 : 0.16);
            steer(S, s, x, 1 / fps);
            if (!s.firing) S.action(s);
        }
        s.foes.forEach(f => { f.px = f.x; kinds.add(f.kind); });
        S.advance(s, 1 / fps);
        time += 1 / fps;
        assert.ok(s.foes.length <= S.MAX_FOES && s.shots.length <= S.MAX_SHOTS && s.sparks.length <= S.MAX_SPARKS);
        assert.ok(s.signal >= 0 && s.signal <= 100);
        for (const f of s.foes)
            assert.ok(f.x > -0.02 && f.x < aspect + 0.02 && f.y < 1.1, `${f.kind} left the field`);
    }
    return { s, time, kinds };
}

for (const [fps, aspect] of [[60, 1.365], [20, 1.365], [60, 1.82]]) {
    const good = [], idle = [];
    for (let seed = 1; seed <= 25; seed++) {
        good.push(storm(seed, true, fps, aspect, 1800));
        idle.push(storm(seed, false, fps, aspect, 1800));
    }
    console.log(`Static Storm ${fps} fps, ${aspect}: bot reaches wave ${avg(good.map(g => g.s.wave)).toFixed(1)}`
        + ` after ${avg(good.map(g => g.time)).toFixed(0)} s, idle game lasts ${avg(idle.map(g => g.time)).toFixed(0)} s`);
    assert.ok(idle.every(g => g.s.mode === "over" && g.time < 120), "doing nothing must lose");
    assert.ok(avg(good.map(g => g.s.wave)) > 4, "a player who aims must get further");
    assert.ok(good.some(g => g.kinds.size === 3), "all kinds must appear");
    assert.ok(good.every(g => g.s.mode === "over"), "the storm must win in the end");
}

{
    const s = S.create(1.4, 1, seeded(1));
    S.action(s); assert.equal(s.mode, "play"); assert.equal(s.shots.length, 0, "starting must not fire");
    S.action(s); S.release(s); S.advance(s, 1 / 60); assert.equal(s.shots.length, 1, "a tap must fire once");
    for (let i = 0; i < 30; i++) S.advance(s, 1 / 60);
    assert.equal(s.shots.length, 1);
    S.action(s); for (let i = 0; i < 30; i++) S.advance(s, 1 / 60);
    assert.ok(s.shots.length >= 3, "holding must keep firing");
    S.togglePause(s); assert.equal(s.mode, "paused"); S.action(s);
    assert.ok(s.mode === "play" && !s.firing, "resuming must not fire");
    S.damage(s, 100); assert.equal(s.mode, "over");
    S.action(s); assert.equal(s.mode, "over", "mashing fire must not skip the result");
    for (let i = 0; i < 61; i++) S.advance(s, 1 / 60);
    S.action(s); assert.ok(s.mode === "ready" && s.signal === 100 && s.score === 0);
}
console.log("Arcade tests passed");
