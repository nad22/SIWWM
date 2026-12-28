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

    function playPlaylist() {
        if (playlist.length === 0) {
            tvRoot.goBack()
            return
        }

        var urls = []
        var extraArgs = []
        var dvdPaths = []
        for (var i = 0; i < playlist.length; i++) {
            var path = playlist[i].path
            var iso = path.toLowerCase().endsWith(".iso")
            urls.push(iso ? "dvd://1" : path)
            if (iso)
                dvdPaths.push("--dvd-device=" + path)
        }

        currentPath = urls[0]
        console.log("TV playlist starting:", urls.length, "entries")
        var extraUrls = urls.slice(1)
        mpvController.loadAndPlay(urls[0], 0.0, 0, -1, [], [], true,
                                  -1, 0.0, "", false, "tv", true,
                                  [], 0.0, false,
                                  dvdPaths.length > 0 ? dvdPaths : [],
                                  "", extraUrls)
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
            if (reason !== "eof")
                tvRoot.goBack()
        }
    }

    Component.onCompleted: {
        playlist = tvBackend.getVideoFiles()
        console.log("TV files:", playlist.length)
        if (playlist.length === 0) {
            tvRoot.goBack()
            return
        }
        refillDeck()
        playPlaylist()
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }
}
