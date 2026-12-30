import QtQuick
import "PongEngine.js" as Engine

GameBase {
    id: pongRoot

    property var game: null
    // Mirrors of the engine state, updated once per frame for the bindings below.
    property int playerScore: 0
    property int cpuScore: 0

    horizontal: false
    heading: mode === "over" ? (playerScore > cpuScore ? "YOU WIN" : "GAME OVER") : "PONG"
    actionHint: mode === "over" ? "NEW GAME" : "SERVE"

    function sync() {
        mode = game.mode
        playEvents(game)
        playerScore = game.playerScore
        cpuScore = game.cpuScore
        playerPaddle.y = (game.paddle.pos - Engine.PADDLE_HALF) * field.height
        cpuPaddle.y = (game.cpu - Engine.PADDLE_HALF) * field.height
        ball.x = (game.ballX - Engine.BALL / 2) * field.height
        ball.y = (game.ballY - Engine.BALL / 2) * field.height
    }

    Component.onCompleted: {
        game = Engine.create(field.width / field.height, sensitivity)
        sync()
    }
    onSteer: function(steps, fine) { Engine.movePlayer(game, steps, fine) }
    onAction: { Engine.action(game); sync() }
    onPauseToggled: { Engine.action(game); sync() }
    onFrame: function(dt) { Engine.advance(game, dt); sync() }

    Rectangle {
        width: parent.width; height: field.line
        anchors.bottom: parent.top
        color: root.primaryColor
    }
    Rectangle {
        width: parent.width; height: field.line
        anchors.top: parent.bottom
        color: root.primaryColor
    }

    // Centre net
    Repeater {
        model: 15
        Rectangle {
            width: field.line
            height: field.height / 30
            x: (field.width - width) / 2
            y: (index + 0.25) * field.height / 15
            color: root.tertiaryColor
        }
    }

    Text {
        text: pongRoot.playerScore
        anchors.right: parent.horizontalCenter
        anchors.rightMargin: field.width * 0.1
        y: field.height * 0.04
        color: root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.14
    }
    Text {
        text: pongRoot.cpuScore
        anchors.left: parent.horizontalCenter
        anchors.leftMargin: field.width * 0.1
        y: field.height * 0.04
        color: root.secondaryColor
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.14
    }

    Rectangle {
        id: playerPaddle
        x: Engine.PADDLE_X * field.height
        width: Engine.PADDLE_W * field.height
        height: 2 * Engine.PADDLE_HALF * field.height
        color: root.accentColor
    }
    Rectangle {
        id: cpuPaddle
        x: field.width - width - Engine.PADDLE_X * field.height
        width: Engine.PADDLE_W * field.height
        height: 2 * Engine.PADDLE_HALF * field.height
        color: root.primaryColor
    }
    Rectangle {
        id: ball
        visible: pongRoot.mode === "play" || pongRoot.mode === "paused"
        width: Engine.BALL * field.height
        height: width
        color: root.primaryColor
    }
}
