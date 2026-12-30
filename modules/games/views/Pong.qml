import QtQuick
import "PongEngine.js" as Engine

FocusScope {
    id: pongRoot

    signal exitToMenu()

    property var navParams: ({})

    property var game: null
    // Mirrors of the engine state, updated once per frame for the bindings below.
    property string mode: "ready"
    property int playerScore: 0
    property int cpuScore: 0

    focus: true

    function sync() {
        mode = game.mode
        playerScore = game.playerScore
        cpuScore = game.cpuScore
        playerPaddle.y = (game.player - Engine.PADDLE_HALF) * field.height
        cpuPaddle.y = (game.cpu - Engine.PADDLE_HALF) * field.height
        ball.x = (game.ballX - Engine.BALL / 2) * field.height
        ball.y = (game.ballY - Engine.BALL / 2) * field.height
    }

    function turn(steps, fine) {
        Engine.movePlayer(game, steps, fine)
    }

    // Captured encoder input is not a key event, so report the activity here.
    function encoderInput(steps, fine) {
        idleTracker.resetActivity()
        if (root.screenSaverActive)
            root.dismissScreenSaver()
        else
            turn(steps, fine)
    }

    function pause() {
        if (game && game.mode === "play") {
            Engine.action(game)
            sync()
        }
    }

    Component.onCompleted: {
        var sensitivity = parseFloat(appCore.get_setting(moduleRoot.moduleId, "paddle_sensitivity"))
        game = Engine.create(field.width / field.height, sensitivity > 0 ? sensitivity / 100 : 1)
        sync()
        // Released automatically when this view is destroyed.
        vcrHardware.captureEncoder(pongRoot)
    }

    Connections {
        target: vcrHardware
        function onEncoderMoved(steps) { pongRoot.encoderInput(steps, true) }
        // Remote firmware without fine reports
        function onEncoderTurned(direction, fast, seconds) {
            pongRoot.encoderInput(direction * (fast ? 10 : 1), false)
        }
    }

    Connections {
        target: root
        function onScreenSaverActiveChanged() {
            if (root.screenSaverActive) pongRoot.pause()
        }
    }

    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace
                || event.key === Qt.Key_Back || event.key === Qt.Key_X) {
            pongRoot.exitToMenu()
        } else if (event.key === Qt.Key_Up) {
            pongRoot.turn(-1, false)
        } else if (event.key === Qt.Key_Down) {
            pongRoot.turn(1, false)
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            if (!event.isAutoRepeat) {
                Engine.action(pongRoot.game)
                pongRoot.sync()
            }
        } else {
            return
        }
        event.accepted = true
    }

    FrameAnimation {
        running: pongRoot.game !== null && pongRoot.mode !== "paused"
        onTriggered: {
            // Cap long frames so a hiccup slows the ball instead of making it jump.
            Engine.advance(pongRoot.game, Math.min(smoothFrameTime, 0.05))
            pongRoot.sync()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.surfaceColor
    }

    Item {
        id: field
        // Keep clear of CRT overscan.
        anchors.fill: parent
        anchors.topMargin: root.sh * 0.08
        anchors.bottomMargin: root.sh * 0.08
        anchors.leftMargin: root.sw * 0.07
        anchors.rightMargin: root.sw * 0.07

        readonly property real line: root.sh * 0.008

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

        Rectangle {
            visible: pongRoot.mode !== "play"
            anchors.centerIn: messages
            width: messages.width + root.sw * 0.04
            height: messages.height + root.sh * 0.03
            color: root.surfaceColor
        }
        Column {
            id: messages
            visible: pongRoot.mode !== "play"
            anchors.horizontalCenter: parent.horizontalCenter
            y: field.height * 0.55
            spacing: root.sh * 0.02

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: pongRoot.mode === "paused" ? "PAUSED"
                    : pongRoot.mode === "over" ? (pongRoot.playerScore > pongRoot.cpuScore ? "YOU WIN" : "GAME OVER")
                    : "PONG"
                color: root.primaryColor
                font.family: root.globalFont
                font.pixelSize: root.sh * 0.08
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.hints.select + (pongRoot.mode === "paused" ? ":RESUME "
                    : pongRoot.mode === "over" ? ":NEW GAME " : ":SERVE ") + root.hints.back + ":EXIT"
                color: root.secondaryColor
                font.family: root.globalFont
                font.pixelSize: root.sh * 0.0333333
            }
        }
    }
}
