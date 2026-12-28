import QtQuick
import Components

FocusScope {
    id: remoteScanRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property var navListState: ({})
    property var remoteSettings: vcrHardware ? vcrHardware.getRemoteSettings() : ({})
    property var devices: []
    property var rows: []

    function refresh() {
        remoteSettings = vcrHardware.getRemoteSettings()
        var found = vcrHardware.getRemoteDevices()
        devices = []
        var list = [
            { id: "status", label: "Status", value: remoteSettings.status || "Scanning", statusOnly: true }
        ]

        for (var i = 0; i < found.length; i++) {
            var device = found[i]
            if (!device.address)
                continue
            if (!/^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$/.test(device.address))
                continue
            devices.push(device)
            list.push({
                id: "device_" + i,
                label: device.paired ? "Pair " + (device.name || "Unknown Device") : "Found " + (device.name || "Unknown Device"),
                address: device.address,
                deviceAction: true,
                value: device.address
            })
        }

        list.push({ id: "back", label: "Back", backAction: true })
        rows = list
        if (scanList.currentIndex < 0 || scanList.currentIndex >= rows.length)
            scanList.currentIndex = 0
        scanList.positionViewAtIndex(scanList.currentIndex, ListView.Contain)
    }

    function runAction(row) {
        if (!row) return
        if (row.backAction) {
            remoteScanRoot.goBack()
        } else if (row.deviceAction) {
            vcrHardware.pairRemoteDevice(row.address)
            refresh()
        }
    }

    Component.onCompleted: {
        vcrHardware.startRemoteDiscovery()
        refresh()
        scanList.forceActiveFocus()
    }

    Timer {
        interval: 1000
        repeat: true
        running: true
        onTriggered: remoteScanRoot.refresh()
    }

    Connections {
        target: vcrHardware
        function onRemoteStatusChanged() {
            remoteScanRoot.refresh()
        }
    }

    AppBar {
        iconSource: "../../assets/images/settings.svg"
        title: "Bluetooth Devices"
        subtitle: "Scan and Pair"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.125
        anchors.leftMargin: root.sw * 0.125
    }

    ListView {
        id: scanList
        model: remoteScanRoot.rows
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.25
        anchors.leftMargin: root.sw * 0.115625
        width: root.sw * 0.76875
        height: root.sh * 0.525
        clip: true

        Keys.onUpPressed: {
            currentIndex = currentIndex > 0 ? currentIndex - 1 : count - 1
            positionViewAtIndex(currentIndex, ListView.Contain)
            event.accepted = true
        }
        Keys.onDownPressed: {
            currentIndex = currentIndex < count - 1 ? currentIndex + 1 : 0
            positionViewAtIndex(currentIndex, ListView.Contain)
            event.accepted = true
        }
        Keys.onReturnPressed: {
            remoteScanRoot.runAction(remoteScanRoot.rows[currentIndex])
            event.accepted = true
        }
        Keys.onEscapePressed: {
            remoteScanRoot.goBack()
            event.accepted = true
        }
        Keys.onBackPressed: {
            remoteScanRoot.goBack()
            event.accepted = true
        }

        delegate: Rectangle {
            width: scanList.width
            height: root.sh * 0.0583333
            color: scanList.currentIndex === index ? root.accentColor : "transparent"

            Text {
                text: modelData.label
                color: scanList.currentIndex === index ? root.surfaceColor : root.primaryColor
                font.family: root.globalFont
                font.capitalization: Font.AllUppercase
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: root.sw * 0.009375
                font.pixelSize: root.sh * 0.045
            }

            Text {
                text: modelData.statusOnly ? (modelData.value || "") : (modelData.address || "")
                visible: modelData.statusOnly || modelData.deviceAction
                color: scanList.currentIndex === index ? root.surfaceColor : root.tertiaryColor
                font.family: root.globalFont
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: root.sw * 0.009375
                font.pixelSize: root.sh * 0.037
            }
        }
    }
}
