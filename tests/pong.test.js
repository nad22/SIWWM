// Plays full Pong matches against the engine: node tests/pong.test.js
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const source = fs.readFileSync(path.join(__dirname, "..", "modules", "games", "views", "PongEngine.js"), "utf8");
const E = vm.createContext({ Math });
vm.runInContext(source.replace(".pragma library", ""), E);

function seeded(seed) {
    return () => (seed = (seed * 16807) % 2147483647) / 2147483647;
}

// Plays one match. `player` returns encoder steps, at most one per 80 ms like the firmware.
function match(seed, player, fps) {
    const s = E.create(1.4, seeded(seed));
    let time = 0, next = 0, longest = 0;
    while (s.mode !== "over") {
        assert.ok(time < 3600, "match must finish");
        if (s.mode === "ready") E.action(s);
        if (time >= next) { E.movePlayer(s, player(s)); next = time + 0.08; }
        E.advance(s, 1 / fps);
        time += 1 / fps;
        longest = Math.max(longest, s.hits);
        for (const y of [s.player, s.target, s.cpu])
            assert.ok(y >= E.MIN_Y - 1e-9 && y <= E.MAX_Y + 1e-9, "paddle must stay on the field");
        assert.ok(s.ballY >= 0 && s.ballY <= 1, "ball must stay between the walls");
        assert.ok(Math.hypot(s.vx, s.vy) <= E.BALL_SPEED_MAX + 1e-9, "ball speed must be capped");
    }
    assert.equal(Math.max(s.playerScore, s.cpuScore), E.WIN_SCORE);
    return { won: s.playerScore > s.cpuScore, time, longest };
}

const idle = () => 0;
const track = s => { const d = s.ballY - s.target; return Math.abs(d) > E.STEP / 2 ? Math.sign(d) : 0; };

for (const fps of [20, 60]) {
    const lost = [], played = [];
    for (let seed = 1; seed <= 100; seed++) {
        lost.push(match(seed, idle, fps));
        played.push(match(seed, track, fps));
    }
    const wins = r => r.filter(m => m.won).length;
    const avg = r => r.reduce((a, m) => a + m.time, 0) / r.length;
    console.log(`${fps} fps: idle wins ${wins(lost)}%, tracking wins ${wins(played)}% (${avg(played).toFixed(0)} s, longest rally ${Math.max(...played.map(m => m.longest))})`);
    assert.ok(wins(lost) < 5, "doing nothing must lose");
    assert.ok(wins(played) > 60, "a player who follows the ball must be able to win");
}

const s = E.create(1.4, seeded(1));
assert.equal(s.mode, "ready");
E.action(s); assert.equal(s.mode, "play");
E.action(s); assert.equal(s.mode, "paused");
const x = s.ballX; E.advance(s, 0.05); E.movePlayer(s, 5);
assert.equal(s.ballX, x, "pause must stop the ball");
assert.equal(s.target, 0.5, "pause must hold the paddle");
E.action(s); assert.equal(s.mode, "play");
s.mode = "over"; s.cpuScore = 11; E.action(s);
assert.equal(s.cpuScore, 0, "a new match must reset the score");
console.log("Pong tests passed");
