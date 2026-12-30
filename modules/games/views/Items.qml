import QtQuick
import Components
import "Sounds.js" as Sounds

FocusScope {
    id: itemsRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property var navListState: navParams.navListState || ({})

    // Add a game: one row here plus its view in this folder, built on GameBase.qml.
    readonly property var games: [
        { name: "Pong", view: "Pong.qml" },
        { name: "Tape Breaker", view: "TapeBreaker.qml" },
        { name: "Static Storm", view: "StaticStorm.qml" },
        { name: "Tape Drift", view: "TapeDrift.qml" }
    ]

    // Last row of the list; the same setting as in Settings > Games.
    readonly property var volumes: ["OFF", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%"]
    property string volume: "70%"

    function changeVolume(direction) {
        var index = Math.max(0, Math.min(volumes.length - 1, volumes.indexOf(volume) + direction))
        volume = volumes[index]
        appCore.save_setting(moduleRoot.moduleId, "sound_volume", volume)
        vcrHardware.playGameSound(Sounds.SOUNDS.volume, index / 10)
    }

    focus: true

    Component.onCompleted: {
        gameList.currentIndex = navListState.currentIndex || 0
        var saved = appCore.get_setting(moduleRoot.moduleId, "sound_volume")
        if (volumes.indexOf(saved) >= 0) volume = saved
        vcrHardware.openGameSound(itemsRoot)     // for the test tone
    }

    AppBar {
        iconSource: moduleRoot.moduleIcon
        title: moduleRoot.moduleName
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.125
        anchors.leftMargin: root.sw * 0.125
    }

    ListView {
        id: gameList
        model: itemsRoot.games.concat([{ name: "Sound Volume", view: "" }])
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.25
        anchors.leftMargin: root.sw * 0.115625
        width: root.sw * 0.76875
        height: root.sh * 0.525
        clip: true
        focus: true

        delegate: Item {
            width: gameList.width
            height: root.sh * 0.0583333

            Rectangle {
                color: root.accentColor
                anchors.fill: rowText
                visible: gameList.currentIndex === index
            }

            Text {
                id: rowText
                text: modelData.name
                color: gameList.currentIndex === index ? root.surfaceColor : root.primaryColor
                font.family: root.globalFont
                font.capitalization: Font.AllUppercase
                anchors.verticalCenter: parent.verticalCenter
                topPadding: root.sh * 0.0041667
                leftPadding: root.sw * 0.009375
                rightPadding: root.sw * 0.009375
                bottomPadding: root.sh * 0.00625
                font.pixelSize: root.sh * 0.05
            }

            Text {
                visible: modelData.view === ""
                text: "\u25C4 " + itemsRoot.volume + " \u25BA"
                color: root.tertiaryColor
                font.family: root.globalFont
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                font.pixelSize: root.sh * 0.05
            }
        }

        Keys.onUpPressed: currentIndex = currentIndex > 0 ? currentIndex - 1 : count - 1
        Keys.onDownPressed: currentIndex = currentIndex < count - 1 ? currentIndex + 1 : 0
        Keys.onLeftPressed: if (currentIndex === itemsRoot.games.length) itemsRoot.changeVolume(-1)
        Keys.onRightPressed: if (currentIndex === itemsRoot.games.length) itemsRoot.changeVolume(1)
        Keys.onReturnPressed: {
            if (currentIndex < itemsRoot.games.length)
                itemsRoot.navigateTo(itemsRoot.games[currentIndex].view, {}, { currentIndex: currentIndex })
        }

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace || event.key === Qt.Key_Back) {
                itemsRoot.goBack()
                event.accepted = true
            }
        }
    }

    Text {
        text: root.hints.back + ":BACK " + root.hints.navigate + ":NAVIGATE "
            + (gameList.currentIndex === itemsRoot.games.length ? root.hints.change + ":CHANGE" : root.hints.select + ":SELECT")
        color: root.tertiaryColor
        font.family: root.globalFont
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.bottomMargin: root.sh * 0.1041667
        anchors.leftMargin: root.sw * 0.125
        font.pixelSize: root.sh * 0.0333333
    }
}
