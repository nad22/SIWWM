import QtQuick

FocusScope {
    id: tvPlayer

    signal goBack()

    property var playlist: []
    property var randomDeck: []
    property string currentPath: ""
    property string previousPath: ""

    focus: true

    function shuffled(list) {
        var result = list.slice()
        for (var i = result.length - 1; i > 0; --i) {
            var j = Math.floor(Math.random() * (i + 1))
            var temp = result[i]
            result[i] = result[j]
            result[j] = temp
        }
        if (result.length > 1 && result[0].path === previousPath)
            result[0] = result[result.length - 1]
        return result
    }

    function refillDeck() {
        randomDeck = shuffled(playlist)
    }

    function playNext() {
        if (playlist.length === 0) {
            tvPlayer.goBack()
            return
        }
        if (randomDeck.length === 0)
            refillDeck()

        var next = randomDeck.shift()
        if (!next)
            return

        previousPath = currentPath
        currentPath = next.path
        mpvController.loadAndPlay(currentPath, 0.0, 0, -1, [], [], false, -1,
                                  0.0, "", false, "", false, [], 0.0,
                                  false, [], "", [])
    }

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
            if (reason === "eof") {
                playNext()
            } else {
                tvPlayer.goBack()
            }
        }
    }

    Component.onCompleted: {
        playlist = tvBackend.getVideoFiles()
        if (playlist.length === 0)
            return
        refillDeck()
        playNext()
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
}
