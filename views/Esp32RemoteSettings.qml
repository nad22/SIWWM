import QtQuick
import Components

FocusScope {
    id: remoteSettingsRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property var navListState: ({})
    property var remoteSettings: vcrHardware ? vcrHardware.getRemoteSettings() : ({})
    property var devices: []
    property var rows: []

    readonly property var actionOptions: [
        "NONE", "PLAY_PAUSE", "STOP", "FF", "RW", "NEXT", "PREV", "GO_START",
        "UP", "DOWN", "LEFT", "RIGHT", "SELECT", "BACK", "LOAD", "EJECT", "LOAD_STOP"
    ]

    readonly property var commands: [
        "PLAY", "STOP", "FF", "RW", "UP", "DOWN", "LEFT", "RIGHT", "OK", "BACK",
        "SEEK:+10", "SEEK:-10", "CHAPTER_NEXT", "CHAPTER_PREV"
    ]

    function refresh() {
        remoteSettings = vcrHardware.getRemoteSettings()
        devices = vcrHardware.getRemoteDevices()

        var list = [
            { id: "status", label: "Status", value: remoteSettings.status || "Unavailable", readOnly: true },
            { id: "device", label: "Remote Device", value: remoteSettings.address || "None", readOnly: true },
            { id: "scan", label: "Scan for Remotes", action: "scan" },
            { id: "disconnect", label: "Disconnect Remote", action: "disconnect" },
            { id: "forget", label: "Forget Remote", action: "forget" },
            { id: "channel", label: "RFCOMM Channel", numeric: true, key: "channel", min: 1, max: 30, step: 1, num: Number(remoteSettings.channel || 1), unit: "" },
            { id: "slow", label: "Encoder Slow Seek", numeric: true, key: "slow_seek_seconds", min: 1, max: 300, step: 1, num: Number(remoteSettings.slow_seek_seconds || 1), unit: " s" },
            { id: "fast", label: "Encoder Fast Seek", numeric: true, key: "fast_seek_seconds", min: 1, max: 600, step: 5, num: Number(remoteSettings.fast_seek_seconds || 10), unit: " s" },
            { id: "trigger", label: "Fast Trigger", numeric: true, key: "fast_trigger_steps", min: 1, max: 100, step: 1, num: Number(remoteSettings.fast_trigger_steps || 10), unit: " steps" },
            { id: "sensitivity", label: "Encoder Sensitivity", numeric: true, key: "sensitivity", min: 1, max: 1000, step: 10, num: Number(remoteSettings.sensitivity || 100), unit: " ticks" },
            { id: "direction", label: "Invert Encoder", toggle: true, key: "direction_inverted", num: remoteSettings.direction_inverted ? 1 : 0 }
        ]

        var mappings = remoteSettings.buttons || ({})
        for (var i = 0; i < commands.length; i++) {
            var command = commands[i]
            list.push({
                id: "button_" + i,
                command: command,
                label: "Map " + command,
                mapping: true,
                value: mappings[command] || "NONE"
            })
        }

        for (var d = 0; d < devices.length; d++) {
            list.push({
                id: "device_" + d,
                label: devices[d].paired ? "Pair: " + devices[d].name : "Found: " + devices[d].name,
                address: devices[d].address,
                deviceAction: true,
                value: devices[d].address
            })
        }

        rows = list
        if (remoteList.currentIndex < 0 || remoteList.currentIndex >= rows.length)
            remoteList.currentIndex = 0
        remoteList.positionViewAtIndex(remoteList.currentIndex, ListView.Contain)
    }

    function adjust(direction) {
        var row = rows[remoteList.currentIndex]
        if (!row) return

        if (row.numeric) {
            var next = Math.max(row.min, Math.min(row.max, row.num + direction * row.step))
            vcrHardware.setRemoteNumericSetting(row.key, next)
            refresh()
            return
        }

        if (row.toggle) {
            vcrHardware.setRemoteNumericSetting(row.key, row.num ? 0 : 1)
            refresh()
            return
        }

        if (row.mapping) {
            var index = actionOptions.indexOf(row.value)
            if (index < 0) index = 0
            var nextIndex = (index + direction + actionOptions.length) % actionOptions.length
            var action = actionOptions[nextIndex]
            vcrHardware.setRemoteButtonMapping(row.command, action)
            refresh()
        }
    }

    function runAction(row) {
        if (!row) return
        if (row.action === "scan") {
            if (remoteSettings.status !== "Scanning") {
                vcrHardware.startRemoteDiscovery()
                Qt.callLater(refresh)
            }
        } else if (row.action === "disconnect") {
            vcrHardware.disconnectRemote()
            refresh()
        } else if (row.action === "forget") {
            if (remoteSettings.address)
                vcrHardware.forgetRemoteDevice(remoteSettings.address)
            refresh()
        } else if (row.deviceAction) {
            vcrHardware.pairRemoteDevice(row.address)
            refresh()
        }
    }

    Component.onCompleted: {
        refresh()
        remoteList.forceActiveFocus()
    }

    AppBar {
        iconSource: "../../assets/images/settings.svg"
        title: "ESP32 Remote"
        subtitle: "Pairing, buttons, and encoder"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.125
        anchors.leftMargin: root.sw * 0.125
    }

    Connections {
        target: vcrHardware
        function onRemoteStatusChanged() {
            remoteSettingsRoot.refresh()
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: remoteSettings && remoteSettings.status === "Scanning"
        onTriggered: remoteSettingsRoot.refresh()
    }

    ListView {
        id: remoteList
        model: remoteSettingsRoot.rows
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
        Keys.onLeftPressed: {
            remoteSettingsRoot.adjust(-1)
            event.accepted = true
        }
        Keys.onRightPressed: {
            remoteSettingsRoot.adjust(1)
            event.accepted = true
        }
        Keys.onReturnPressed: {
            remoteSettingsRoot.runAction(remoteSettingsRoot.rows[currentIndex])
            event.accepted = true
        }
        Keys.onEscapePressed: {
            remoteSettingsRoot.goBack()
            event.accepted = true
        }
        Keys.onBackPressed: {
            remoteSettingsRoot.goBack()
            event.accepted = true
        }

        delegate: Rectangle {
            width: remoteList.width
            height: root.sh * 0.0583333
            color: remoteList.currentIndex === index ? root.accentColor : "transparent"

            Text {
                text: modelData.label
                color: remoteList.currentIndex === index ? root.surfaceColor : root.primaryColor
                font.family: root.globalFont
                font.capitalization: Font.AllUppercase
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: root.sw * 0.009375
                font.pixelSize: root.sh * 0.045
            }

            Text {
                text: modelData.readOnly ? (modelData.value || "")
                     : modelData.numeric ? (modelData.num + (modelData.unit || ""))
                     : modelData.toggle ? (modelData.num ? "ON" : "OFF")
                     : (modelData.value || "")
                visible: modelData.id !== "scan" && modelData.id !== "disconnect" && modelData.id !== "forget"
                color: remoteList.currentIndex === index ? root.surfaceColor : root.tertiaryColor
                font.family: root.globalFont
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: root.sw * 0.009375
                font.pixelSize: root.sh * 0.037
            }
        }
    }
}
