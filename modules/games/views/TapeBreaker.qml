import QtQuick
import "TapeBreakerEngine.js" as Engine

GameBase {
    id: breakerRoot

    property var game: null
    // Mirrors of the engine state, updated once per frame for the bindings below.
    property int score: 0
    property int lives: 0
    property int level: 1
    property int best: 0
    property string message: ""
    property bool cutting: false
    property var blocks: []

    readonly property real unit: field.height

    heading: mode === "over" ? "GAME OVER" : score === 0 && level === 1 ? "TAPE BREAKER" : "TAPE " + level
    detail: mode === "over" ? "SCORE " + score + (score > 0 && score >= best ? " - NEW BEST" : " - BEST " + best) : ""
    actionHint: mode === "over" ? "NEW GAME" : "START"

    function place(item, thing, width, height) {
        item.visible = !!thing
        if (!thing) return
        item.x = (thing.x - width / 2) * unit
        item.y = (thing.y - height / 2) * unit
    }

    function sync() {
        if (game.mode === "over" && mode !== "over" && game.score > best) {
            best = game.score
            saveBest("tape_breaker", best)
        }
        mode = game.mode
        score = game.score
        lives = game.lives
        level = game.level
        message = game.messageTime > 0 ? game.message : ""
        cutting = game.effects.HEAD > 0
        if (game.blocksChanged) {
            game.blocksChanged = false
            blocks = game.blocks.slice()
        }
        var half = Engine.paddleHalf(game)
        paddle.width = 2 * half * unit
        paddle.x = (game.paddle.pos - half) * unit
        safetyFloor.visible = game.floor
        for (var i = 0; i < ballItems.count; i++)
            place(ballItems.itemAt(i), mode === "over" ? null : game.balls[i], Engine.BALL, Engine.BALL)
        for (i = 0; i < dropItems.count; i++) {
            var item = dropItems.itemAt(i), drop = game.drops[i]
            if (drop) item.label = drop.key
            place(item, drop, Engine.DROP_W, Engine.DROP_H)
        }
    }

    Component.onCompleted: {
        best = loadBest("tape_breaker")
        game = Engine.create(field.width / field.height, sensitivity)
        sync()
    }
    onSteer: function(steps, fine) { Engine.movePlayer(game, steps, fine) }
    onAction: { Engine.action(game); sync() }
    onPauseToggled: { Engine.togglePause(game); sync() }
    onFrame: function(dt) { Engine.advance(game, dt); sync() }

    // Walls; the bottom is open.
    Rectangle {
        width: parent.width + 2 * field.line; height: field.line
        x: -field.line
        anchors.bottom: parent.top
        color: root.primaryColor
    }
    Rectangle {
        width: field.line; height: parent.height
        anchors.right: parent.left
        color: root.primaryColor
    }
    Rectangle {
        width: field.line; height: parent.height
        anchors.left: parent.right
        color: root.primaryColor
    }

    Text {
        x: field.width * 0.02
        y: field.height * 0.02
        text: "SCORE " + breakerRoot.score
        color: root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.0416667
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: field.height * 0.02
        text: breakerRoot.message !== "" ? breakerRoot.message : "TAPE " + breakerRoot.level
        color: breakerRoot.message !== "" ? root.accentColor : root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.0416667
    }
    // One small cassette per life
    Row {
        anchors.right: parent.right
        anchors.rightMargin: field.width * 0.02
        y: field.height * 0.03
        spacing: field.height * 0.015
        Repeater {
            model: breakerRoot.lives
            Rectangle {
                width: field.height * 0.05
                height: field.height * 0.032
                color: root.secondaryColor
                Rectangle { x: parent.width * 0.2; y: parent.height * 0.35; width: parent.width * 0.2; height: width; color: root.surfaceColor }
                Rectangle { x: parent.width * 0.6; y: parent.height * 0.35; width: parent.width * 0.2; height: width; color: root.surfaceColor }
            }
        }
    }

    Repeater {
        model: Engine.COLS * Engine.ROWS
        Rectangle {
            readonly property int hits: breakerRoot.blocks[index] || 0
            readonly property real gap: field.height * 0.004
            visible: hits > 0
            x: (index % Engine.COLS) * field.width / Engine.COLS + gap
            y: (Engine.BLOCKS_Y + Math.floor(index / Engine.COLS) * Engine.BLOCK_H) * field.height + gap
            width: field.width / Engine.COLS - 2 * gap
            height: Engine.BLOCK_H * field.height - 2 * gap
            color: hits === 1 ? root.tertiaryColor : hits === 2 ? root.primaryColor : root.accentColor
        }
    }

    Rectangle {
        id: safetyFloor
        y: Engine.FLOOR_Y * field.height
        width: parent.width
        height: field.line
        color: root.accentColor
    }
    Rectangle {
        id: paddle
        y: (Engine.PADDLE_Y - Engine.PADDLE_H / 2) * field.height
        height: Engine.PADDLE_H * field.height
        color: root.accentColor
    }
    Repeater {
        id: ballItems
        model: Engine.MAX_BALLS
        Rectangle {
            width: Engine.BALL * field.height
            height: width
            color: breakerRoot.cutting ? root.accentColor : root.primaryColor
        }
    }
    Repeater {
        id: dropItems
        model: Engine.MAX_DROPS
        Rectangle {
            property string label: ""
            width: Engine.DROP_W * field.height
            height: Engine.DROP_H * field.height
            color: root.primaryColor
            Text {
                anchors.centerIn: parent
                text: parent.label
                color: root.surfaceColor
                font.family: root.globalFont
                font.pixelSize: root.sh * 0.0333333
            }
        }
    }
}
