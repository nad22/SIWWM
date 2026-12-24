import QtQuick

FocusScope {
    id: tvPlayer

    signal goBack()

    property var playlist: []
    property var randomDeck: []
    property string currentPath: ""
    property bool launchPending: false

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

    function refillDeck() {
        randomDeck = playlist.slice()
        for (var i = randomDeck.length - 1; i > 0; --i) {
            var j = Math.floor(Math.random() * (i + 1))
            var temp = randomDeck[i]
            randomDeck[i] = randomDeck[j]
            randomDeck[j] = temp
        }
    }

    function playNext() {
        if (randomDeck.length === 0)
            refillDeck()
        if (randomDeck.length === 0)
            return

        var item = randomDeck.shift()
        currentPath = item.path
        console.log("TV starting:", currentPath)
        launchPending = true
        mpvController.loadAndPlay(currentPath, 0.0, 0, -1, [], [], false,
                                  -1, 0.0, "", false, "tv", false,
                                  [], 0.0, false, [])
    }

    Connections {
        target: mpvController
        function onPlaybackEnded(finalPositionMs, finalDurationMs, reason) {
            launchPending = false
            tvPlayer.goBack()
        }
    }

    Component.onCompleted: {
        playlist = tvBackend.getVideoFiles()
        if (playlist.length === 0) {
            tvPlayer.goBack()
            return
        }

        refillDeck()
        playNext()
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
}
