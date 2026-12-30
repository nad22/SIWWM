.pragma library

// Sound per game event. A sound is a sequence of notes:
// [wave, start frequency, end frequency, milliseconds, volume 0-1]
var SOUNDS = {
    // All games
    start:   [["square", 392, 392, 70, 0.6], ["square", 523, 523, 70, 0.6], ["square", 784, 784, 130, 0.6]],
    pause:   [["square", 440, 440, 60, 0.4], ["square", 330, 330, 90, 0.4]],
    resume:  [["square", 330, 330, 60, 0.4], ["square", 440, 440, 90, 0.4]],
    over:    [["square", 392, 380, 170, 0.6], ["square", 311, 300, 170, 0.6], ["square", 233, 110, 520, 0.6]],
    lost:    [["pulse", 440, 70, 480, 0.7]],
    cleared: [["square", 523, 523, 80, 0.6], ["square", 659, 659, 80, 0.6], ["square", 784, 784, 80, 0.6],
              ["square", 1047, 1047, 220, 0.6]],
    volume:  [["square", 660, 660, 90, 0.6]],

    // Pong
    paddle:  [["square", 480, 480, 55, 0.6]],
    wall:    [["square", 240, 240, 35, 0.5]],
    scored:  [["square", 523, 523, 90, 0.6], ["square", 698, 698, 180, 0.6]],
    missed:  [["square", 220, 150, 330, 0.6]],
    won:     [["square", 523, 523, 110, 0.6], ["square", 659, 659, 110, 0.6], ["square", 784, 784, 110, 0.6],
              ["square", 659, 659, 110, 0.6], ["square", 1047, 1047, 380, 0.6]],

    // Tape Breaker
    crack:   [["pulse", 330, 300, 45, 0.5]],
    block1:  [["square", 700, 760, 50, 0.5]],
    block2:  [["square", 830, 900, 50, 0.5]],
    block3:  [["square", 990, 1070, 50, 0.5]],
    power:   [["pulse", 440, 440, 45, 0.6], ["pulse", 554, 554, 45, 0.6], ["pulse", 659, 659, 45, 0.6],
              ["pulse", 880, 880, 120, 0.6]],
    saved:   [["triangle", 200, 700, 160, 0.9]],

    // Static Storm and Tape Drift
    shot:    [["pulse", 1250, 320, 90, 0.35]],
    dent:    [["noise", 9000, 5000, 45, 0.5]],
    pop:     [["noise", 7000, 1200, 130, 0.6]],
    burst:   [["noise", 5000, 500, 260, 0.75]],
    boom:    [["noise", 2600, 180, 480, 0.9]],
    crash:   [["noise", 6000, 150, 750, 1.0]],
    spark:   [["pulse", 1900, 900, 60, 0.25]],
    leak:    [["square", 160, 110, 200, 0.6]],
    thrust:  [["noise", 900, 700, 130, 0.45]],
    magnet:  [["triangle", 95, 130, 190, 0.8], ["triangle", 130, 95, 190, 0.8]]
}
