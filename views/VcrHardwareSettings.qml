import QtQuick
import Components

FocusScope {
    id: hardwareSettingsRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property var navListState: ({})
    property var servoSettings: vcrHardware ? vcrHardware.getServoSettings() : ({})
    property var displaySettings: vcrHardware ? vcrHardware.getDisplaySettings() : ({})

    property var settingsItems: [
        { key: "stop_pulse_us", label: "Servo 1 Stop", unit: " us", min: 500, max: 2400, step: 10, decimals: 0 },
        { key: "eject_pulse_us", label: "Servo 1 Eject", unit: " us", min: 500, max: 2400, step: 10, decimals: 0 },
        { key: "load_pulse_us", label: "Servo 1 Load", unit: " us", min: 500, max: 2400, step: 10, decimals: 0 },
        { key: "closed_angle", label: "Door Closed", unit: " deg", min: 0, max: 180, step: 5, decimals: 0 },
        { key: "open_angle", label: "Door Open", unit: " deg", min: 0, max: 180, step: 5, decimals: 0 },
        { key: "eject_start_delay_sec", label: "Eject Start Delay", unit: " s", min: 0, max: 5, step: 0.1, decimals: 1 },
        { key: "door_delay_sec", label: "Door to Eject Delay", unit: " s", min: 0, max: 3, step: 0.1, decimals: 1 },
        { key: "door_open_hold_sec", label: "Door Hold Time", unit: " s", min: 0, max: 5, step: 0.1, decimals: 1 },
        { key: "eject_max_run_sec", label: "Eject Motor Limit", unit: " s", min: 0.1, max: 10, step: 0.1, decimals: 1 },
        { key: "load_max_run_sec", label: "Load Motor Limit", unit: " s", min: 0.1, max: 30, step: 0.5, decimals: 1 },
        { key: "clock_mode", label: "Clock Source", unit: "", min: 0, max: 1, step: 1, decimals: 0, group: "display", choice: true },
        { key: "ntp_status", label: "NTP Status", unit: "", min: 0, max: 0, step: 0, decimals: 0, group: "display", readOnly: true },
        { key: "manual_clock_hour", label: "Manual Clock Hour", unit: "", min: 0, max: 23, step: 1, decimals: 0, group: "display", manualClock: true },
        { key: "manual_clock_minute", label: "Manual Clock Minute", unit: "", min: 0, max: 59, step: 1, decimals: 0, group: "display", manualClock: true },
        { key: "clock_show_seconds", label: "Clock Seconds", unit: "", min: 0, max: 1, step: 1, decimals: 0, group: "display" },
        { key: "clock_colon_blink", label: "Clock Colon Blink", unit: "", min: 0, max: 1, step: 1, decimals: 0, group: "display" },
        { key: "sound_enabled", label: "VCR Sounds", unit: "", min: 0, max: 1, step: 1, decimals: 0, group: "display" },
        { key: "sound_volume", label: "VCR Sound Volume", unit: " %", min: 0, max: 100, step: 5, decimals: 0, group: "display" },
        { key: "eject_sound_delay_ms", label: "Eject Sound Delay", unit: " ms", min: 0, max: 5000, step: 100, decimals: 0, group: "display" },
        { key: "pixel_shift_px", label: "Burn in Protection", unit: " px", min: 0, max: 4, step: 1, decimals: 0, group: "display" }
    ]

    function valueFor(row) {
        var source = row.group === "display" ? displaySettings : servoSettings
        var value = source[row.key]
        if (value === undefined) return 0
        if (row.key === "dim_timeout_min" && Number(value) === 0) return "OFF"
        if (row.key === "clock_mode") return String(value || "manual").toUpperCase()
        if (row.key === "ntp_status") return String(value || "UNAVAILABLE")
        if (row.key === "clock_show_seconds" || row.key === "clock_colon_blink" || row.key === "sound_enabled") return Number(value) === 1 ? "ON" : "OFF"
        if (row.decimals === 0) return Math.round(value)
        return Number(value).toFixed(row.decimals)
    }

    function changeValue(direction) {
        var row = settingsItems[hardwareList.currentIndex]
        var source = row.group === "display" ? displaySettings : servoSettings
        if (row.readOnly) return
        if (row.choice && row.key === "clock_mode") {
            var mode = String(source.clock_mode || "manual")
            var nextMode = mode === "manual" ? "ntp" : "manual"
            displaySettings = Object.assign({}, source, { clock_mode: nextMode })
            vcrHardware.setClockMode(nextMode)
            displaySettings = vcrHardware.getDisplaySettings()
            return
        }
        if (row.manualClock) {
            var hour = Number(source.manual_clock_hour || 0)
            var minute = Number(source.manual_clock_minute || 0)
            var second = Number(source.manual_clock_second || 0)
            if (row.key === "manual_clock_hour") hour = Math.max(0, Math.min(23, hour + direction))
            if (row.key === "manual_clock_minute") minute = Math.max(0, Math.min(59, minute + direction))
            displaySettings = Object.assign({}, source, {
                manual_clock_hour: hour,
                manual_clock_minute: minute,
                manual_clock_second: second
            })
            vcrHardware.setManualClock(hour, minute, second)
            displaySettings = vcrHardware.getDisplaySettings()
            return
        }
        var current = Number(source[row.key])
        var next = current + direction * row.step
        next = Math.max(row.min, Math.min(row.max, next))
        next = Number(next.toFixed(row.decimals))

        var updated = Object.assign({}, source)
        updated[row.key] = next
        if (row.group === "display") {
            displaySettings = updated
            vcrHardware.setDisplaySetting(row.key, next)
        } else {
            servoSettings = updated
            vcrHardware.setServoSetting(row.key, next)
        }
    }

    Component.onCompleted: hardwareList.forceActiveFocus()

    AppBar {
        iconSource: "../../assets/images/settings.svg"
        title: "VCR Hardware"
        subtitle: "Servo and OLED Settings"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.125
        anchors.leftMargin: root.sw * 0.125
    }

    ListView {
        id: hardwareList
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.25
        anchors.leftMargin: root.sw * 0.115625
        width: root.sw * 0.76875
        height: root.sh * 0.525
        clip: true
        model: settingsItems
        currentIndex: navListState.currentIndex !== undefined ? navListState.currentIndex : 0

        delegate: Rectangle {
            width: hardwareList.width
            height: root.sh * 0.0583333
            color: hardwareList.currentIndex === index ? root.accentColor : "transparent"

            Text {
                text: modelData.label
                color: hardwareList.currentIndex === index ? root.surfaceColor : root.primaryColor
                font.family: root.globalFont
                font.capitalization: Font.AllUppercase
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: root.sw * 0.009375
                font.pixelSize: root.sh * 0.05
            }

            Text {
                text: valueFor(modelData) + modelData.unit
                color: hardwareList.currentIndex === index ? root.surfaceColor : root.primaryColor
                font.family: root.globalFont
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: root.sw * 0.009375
                font.pixelSize: root.sh * 0.05
            }
        }

        Keys.onLeftPressed: {
            changeValue(-1)
            event.accepted = true
        }
        Keys.onRightPressed: {
            changeValue(1)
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
            hardwareSettingsRoot.goBack()
            event.accepted = true
        }
        Keys.onBackPressed: {
            hardwareSettingsRoot.goBack()
            event.accepted = true
        }
    }
}
