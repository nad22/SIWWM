import QtQuick
import Components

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
        { name: "Static Storm", view: "StaticStorm.qml" }
    ]

    focus: true

    Component.onCompleted: gameList.currentIndex = navListState.currentIndex || 0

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
        model: itemsRoot.games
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
        }

        Keys.onUpPressed: currentIndex = currentIndex > 0 ? currentIndex - 1 : count - 1
        Keys.onDownPressed: currentIndex = currentIndex < count - 1 ? currentIndex + 1 : 0
        Keys.onReturnPressed: itemsRoot.navigateTo(itemsRoot.games[currentIndex].view, {},
                                                   { currentIndex: currentIndex })

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace || event.key === Qt.Key_Back) {
                itemsRoot.goBack()
                event.accepted = true
            }
        }
    }

    Text {
        text: root.hints.back + ":BACK " + root.hints.navigate + ":NAVIGATE " + root.hints.select + ":SELECT"
        color: root.tertiaryColor
        font.family: root.globalFont
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.bottomMargin: root.sh * 0.1041667
        anchors.leftMargin: root.sw * 0.125
        font.pixelSize: root.sh * 0.0333333
    }
}
