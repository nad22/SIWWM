import QtQuick

FocusScope {
    id: tvRoot

    signal goBack()

    property var navParams: ({})
    property var playlist: []
    property var randomDeck: []
    property string currentPath: ""

    focus: true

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
        if (playlist.length === 0) {
            tvRoot.goBack()
            return
        }
        if (randomDeck.length === 0)
            refillDeck()

        var item = randomDeck.shift()
        currentPath = item.path
        console.log("TV starting:", currentPath)
        var iso = currentPath.toLowerCase().endsWith(".iso")
        mpvController.loadAndPlay(iso ? "dvd://1" : currentPath, 0.0, 0, -1, [], [], false,
                                  -1, 0.0, "", false, "tv", false,
                      [], 0.0, false, iso ? ["--dvd-device=" + currentPath] : [])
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
                transitionTimer.start()
            } else {
                tvRoot.goBack()
            }
        }
    }

    Timer {
        id: transitionTimer
        interval: 100
        repeat: false
        onTriggered: tvRoot.playNext()
    }

    Component.onCompleted: {
        playlist = tvBackend.getVideoFiles()
        console.log("TV files:", playlist.length)
        if (playlist.length === 0) {
            tvRoot.goBack()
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
