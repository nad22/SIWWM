import QtQuick
import "Sounds.js" as Sounds

// Frame shared by all games: input, screen saver, frame clock, field and message box.
// A game puts its graphics inside, keeps `mode` up to date and reacts to the signals.
FocusScope {
    id: gameRoot

    signal exitToMenu()

    // Movement in encoder steps; fine means small, frequent updates.
    signal steer(real steps, bool fine)
    signal action()
    signal actionReleased()
    signal pauseToggled()
    signal frame(real dt)

    property var navParams: ({})
    property string mode: "ready"        // "ready", "play", "paused", "over"
    property bool horizontal: true       // steer with left/right instead of up/down
    property bool upThrusts: false       // hold up for thrust instead of pausing
    property bool upHeld: false
    property string heading: ""
    property string detail: ""
    property string actionHint: ""
    default property alias graphics: graphicsLayer.data
    property alias field: field

    readonly property real sensitivity: {
        var percent = parseFloat(appCore.get_setting(moduleRoot.moduleId, "paddle_sensitivity"))
        return percent > 0 ? percent / 100 : 1
    }

    readonly property real volume: {
        var value = appCore.get_setting(moduleRoot.moduleId, "sound_volume")
        return value === "OFF" ? 0 : (parseFloat(value) || 70) / 100
    }

    // A held direction button glides across the field in about a second.
    property int heldDirection: 0
    property real heldTime: 0

    focus: true

    function loadBest(name) {
        return Number(appCore.get_setting(moduleRoot.moduleId, "highscores." + name)) || 0
    }
    function saveBest(name, score) {
        appCore.save_setting(moduleRoot.moduleId, "highscores." + name, score)
    }

    // Plays and clears what the engine reported since the last frame, each sound once.
    function playEvents(game) {
        if (game.events.length === 0) return
        var events = game.events
        game.events = []
        for (var i = 0; i < events.length && volume > 0; i++)
            if (events.indexOf(events[i]) === i)
                vcrHardware.playGameSound(Sounds.SOUNDS[events[i]], volume)
    }

    // Captured encoder input is not a key event, so report the activity here.
    function encoderInput(steps, fine) {
        idleTracker.resetActivity()
        if (root.screenSaverActive)
            root.dismissScreenSaver()
        else
            steer(steps, fine)
    }

    // Released automatically when this view is destroyed.
    Component.onCompleted: {
        vcrHardware.captureEncoder(gameRoot)
        if (volume > 0) vcrHardware.openGameSound(gameRoot)
    }

    Connections {
        target: vcrHardware
        function onEncoderMoved(steps) { gameRoot.encoderInput(steps, true) }
        // Remote firmware without fine reports, and the remote's +10/-10 buttons
        function onEncoderTurned(direction, fast, seconds) {
            gameRoot.encoderInput(direction * (fast ? 10 : 1), false)
        }
    }

    Connections {
        target: root
        function onScreenSaverActiveChanged() {
            if (!root.screenSaverActive) return
            gameRoot.heldDirection = 0
            gameRoot.upHeld = false
            gameRoot.actionReleased()
            if (gameRoot.mode === "play") gameRoot.pauseToggled()
        }
    }

    function directionOf(key) {
        if (key === (horizontal ? Qt.Key_Left : Qt.Key_Up)) return -1
        if (key === (horizontal ? Qt.Key_Right : Qt.Key_Down)) return 1
        return 0
    }
    function isAction(key) {
        return key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space
    }

    Keys.onPressed: function(event) {
        var direction = directionOf(event.key)
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace
                || event.key === Qt.Key_Back || event.key === Qt.Key_X) {
            gameRoot.exitToMenu()
        } else if (direction !== 0) {
            if (heldDirection !== direction) {
                heldDirection = direction
                heldTime = 0
                steer(direction, false)
            }
        } else if (isAction(event.key)) {
            if (!event.isAutoRepeat) action()
        } else if (event.key === Qt.Key_Up && upThrusts) {
            upHeld = true
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
            if (!event.isAutoRepeat) pauseToggled()
        } else {
            return
        }
        event.accepted = true
    }
    Keys.onReleased: function(event) {
        if (event.isAutoRepeat) return
        if (directionOf(event.key) !== 0 && directionOf(event.key) === heldDirection)
            heldDirection = 0
        else if (event.key === Qt.Key_Up)
            upHeld = false
        else if (isAction(event.key))
            actionReleased()
    }

    FrameAnimation {
        running: gameRoot.mode !== "paused"
        onTriggered: {
            // Cap long frames so a hiccup slows the game instead of making things jump.
            var dt = Math.min(smoothFrameTime, 0.05)
            if (gameRoot.heldDirection !== 0) {
                gameRoot.heldTime += dt
                if (gameRoot.heldTime > 0.12)
                    gameRoot.steer(gameRoot.heldDirection * 12 * dt, false)
            }
            gameRoot.frame(dt)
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

        Item {
            id: graphicsLayer
            anchors.fill: parent
        }

        Rectangle {
            visible: messages.visible
            anchors.centerIn: messages
            width: messages.width + root.sw * 0.04
            height: messages.height + root.sh * 0.03
            color: root.surfaceColor
        }
        Column {
            id: messages
            visible: gameRoot.mode !== "play"
            anchors.horizontalCenter: parent.horizontalCenter
            y: field.height * 0.55
            spacing: root.sh * 0.02

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: gameRoot.mode === "paused" ? "PAUSED" : gameRoot.heading
                color: root.primaryColor
                font.family: root.globalFont
                font.pixelSize: root.sh * 0.08
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: text !== ""
                text: gameRoot.detail
                color: root.primaryColor
                font.family: root.globalFont
                font.pixelSize: root.sh * 0.0416667
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.hints.select + ":" + (gameRoot.mode === "paused" ? "RESUME" : gameRoot.actionHint)
                    + " " + root.hints.back + ":EXIT"
                color: root.secondaryColor
                font.family: root.globalFont
                font.pixelSize: root.sh * 0.0333333
            }
        }
    }
}
