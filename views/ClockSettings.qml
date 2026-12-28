import QtQuick
import Components

FocusScope {
    id: clockSettingsRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property var navListState: ({})
    property var displaySettings: vcrHardware ? vcrHardware.getDisplaySettings() : ({})

    property var settingsItems: [
        { key: "clock_mode", label: "Clock Source", type: "mode" },
        { key: "manual_clock_hour", label: "Manual Hour", type: "number", min: 0, max: 23, step: 1 },
        { key: "manual_clock_minute", label: "Manual Minute", type: "number", min: 0, max: 59, step: 1 },
        { key: "ntp_status", label: "NTP Status", type: "status" },
        { key: "clock_show_seconds", label: "Show Seconds", type: "toggle" },
        { key: "clock_colon_blink", label: "Colon Blink", type: "toggle" }
    ]

    function refresh() {
        displaySettings = vcrHardware.getDisplaySettings()
    }

    function valueFor(row) {
        if (row.type === "mode")
            return String(displaySettings.clock_mode || "manual").toUpperCase()
        if (row.type === "status")
            return String(displaySettings.ntp_status || "UNAVAILABLE")
        if (row.type === "toggle")
            return Number(displaySettings[row.key]) === 1 ? "ON" : "OFF"
        if (row.key === "manual_clock_hour")
            return String(Number(displaySettings.manual_clock_hour || 0)).padStart(2, "0")
        return String(Number(displaySettings.manual_clock_minute || 0)).padStart(2, "0")
    }

    function adjust(direction) {
        var row = settingsItems[clockList.currentIndex]
        if (!row) return

        if (row.type === "mode") {
            var nextMode = String(displaySettings.clock_mode || "manual") === "manual" ? "ntp" : "manual"
            vcrHardware.setClockMode(nextMode)
            refresh()
        } else if (row.type === "toggle") {
            var current = Number(displaySettings[row.key]) === 1 ? 1 : 0
            vcrHardware.setDisplaySetting(row.key, current === 1 ? 0 : 1)
            refresh()
        } else if (row.type === "number") {
            var hour = Number(displaySettings.manual_clock_hour || 0)
            var minute = Number(displaySettings.manual_clock_minute || 0)
            if (row.key === "manual_clock_hour")
                hour = Math.max(row.min, Math.min(row.max, hour + direction * row.step))
            else
                minute = Math.max(row.min, Math.min(row.max, minute + direction * row.step))
            vcrHardware.setManualClock(hour, minute, Number(displaySettings.manual_clock_second || 0))
            refresh()
        }
    }

    Component.onCompleted: {
        refresh()
        clockList.forceActiveFocus()
    }

    AppBar {
        iconSource: "../../assets/images/settings.svg"
        title: "Clock"
        subtitle: "Manual Time and NTP"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.125
        anchors.leftMargin: root.sw * 0.125
    }

    ListView {
        id: clockList
        model: clockSettingsRoot.settingsItems
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.25
        anchors.leftMargin: root.sw * 0.115625
        width: root.sw * 0.76875
        height: root.sh * 0.525
        clip: true
        currentIndex: navListState.currentIndex !== undefined ? navListState.currentIndex : 0

        Keys.onLeftPressed: {
            clockSettingsRoot.adjust(-1)
            event.accepted = true
        }
        Keys.onRightPressed: {
            clockSettingsRoot.adjust(1)
            event.accepted = true
        }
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
        Keys.onEscapePressed: {
            clockSettingsRoot.goBack()
            event.accepted = true
        }
        Keys.onBackPressed: {
            clockSettingsRoot.goBack()
            event.accepted = true
        }

        delegate: Rectangle {
            width: clockList.width
            height: root.sh * 0.0583333
            color: clockList.currentIndex === index ? root.accentColor : "transparent"

            Text {
                text: modelData.label
                color: clockList.currentIndex === index ? root.surfaceColor : root.primaryColor
                font.family: root.globalFont
                font.capitalization: Font.AllUppercase
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: root.sw * 0.009375
                font.pixelSize: root.sh * 0.045
            }

            Text {
                text: clockSettingsRoot.valueFor(modelData)
                color: clockList.currentIndex === index ? root.surfaceColor : root.tertiaryColor
                font.family: root.globalFont
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: root.sw * 0.009375
                font.pixelSize: root.sh * 0.038
            }
        }
    }
}
