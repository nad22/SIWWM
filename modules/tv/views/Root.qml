import QtQuick

// mpv runs idle and the TV simulator (see TvBackend) tells it what to play. The simulator binds
// its keys inside mpv, so this view only passes them on.
FocusScope {
    id: tvRoot

    signal goBack()

    property var navParams: ({})
    property string problem: ""

    focus: true

    readonly property var mpvKeys: ({
        [Qt.Key_Escape]: "ESC", [Qt.Key_Backspace]: "ESC", [Qt.Key_Back]: "ESC",
        [Qt.Key_Up]: "UP", [Qt.Key_Down]: "DOWN", [Qt.Key_Left]: "LEFT", [Qt.Key_Right]: "RIGHT",
        [Qt.Key_Return]: "ENTER", [Qt.Key_Enter]: "ENTER", [Qt.Key_Select]: "ENTER",
        [Qt.Key_Space]: "PLAYPAUSE", [Qt.Key_MediaPlay]: "PLAYPAUSE", [Qt.Key_MediaTogglePlayPause]: "PLAYPAUSE",
        [Qt.Key_G]: "g", [Qt.Key_Tab]: "TAB", [Qt.Key_Guide]: "g", [Qt.Key_M]: "m", [Qt.Key_Menu]: "m", [Qt.Key_I]: "i",
        [Qt.Key_PageUp]: "PGUP", [Qt.Key_PageDown]: "PGDWN",
        [Qt.Key_ChannelUp]: "NEXT", [Qt.Key_ChannelDown]: "PREV"
    })

    Keys.onPressed: function(event) {
        event.accepted = true
        if (problem !== "") {
            tvRoot.goBack()
            return
        }
        var key = event.key >= Qt.Key_0 && event.key <= Qt.Key_9
            ? String(event.key - Qt.Key_0) : mpvKeys[event.key]
        if (key)
            mpvController.sendKey(key)
        else
            event.accepted = false
    }

    Connections {
        target: mpvController
        function onPlaybackEnded(finalPositionMs, finalDurationMs, reason) {
            tvRoot.goBack()
        }
    }

    Connections {
        target: tvBackend
        function onSimulatorFailed() {
            mpvController.stop()
        }
    }

    Component.onCompleted: {
        problem = tvBackend.problem()
        if (problem !== "")
            return
        mpvController.loadAndPlay("", 0.0, 0, -1, [], [], false, -1, 0.0, "", false, "tv")
        tvBackend.startSimulator(mpvController.socketPath())
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    Text {
        anchors.centerIn: parent
        text: tvRoot.problem
        color: "white"
        font.family: root.globalFont
        font.pixelSize: root.sh * 0.05
    }
}
