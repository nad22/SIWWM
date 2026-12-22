import QtQuick

FocusScope {
    id: tvRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property string moduleId: "com.240mp.tv"

    Loader {
        id: tvLoader
        anchors.fill: parent
        focus: true
        source: "Player.qml"

        onLoaded: if (item) item.forceActiveFocus()

        Connections {
            target: tvLoader.item
            ignoreUnknownSignals: true
            function onGoBack() { tvRoot.goBack() }
        }
    }
}
