import QtQuick

FocusScope {
    id: tvPlayer

    signal goBack()

    property var playlist: []

    focus: true


    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace || event.key === Qt.Key_Back) {
            mpvController.sendKey("ESC")
            event.accepted = true
        } else if (event.key === Qt.Key_Space) {
            mpvController.sendKey("SPACE")
            event.accepted = true
        } else if (event.key === Qt.Key_Left) {
            mpvController.sendKey("LEFT")
            event.accepted = true
        } else if (event.key === Qt.Key_Right) {
            mpvController.sendKey("RIGHT")
            event.accepted = true
        }
    }

    Connections {
        target: mpvController
        function onPlaybackEnded(finalPositionMs, finalDurationMs, reason) {
            if (reason === "failed")
                tvPlayer.goBack()
        }
    }

    Component.onCompleted: {
        playlist = tvBackend.getVideoFiles()
        if (playlist.length === 0) {
            tvPlayer.goBack()
            return
        }

        var paths = playlist.map(function(item) { return item.path })
        mpvController.loadAndPlay(paths[0], 0.0, 0, -1, [], [], true, 0,
                                  0.0, "", false, "ambient", true, [], 0.0,
                                  false, [], "", paths.slice(1))
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
}
