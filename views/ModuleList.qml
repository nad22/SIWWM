import QtQuick
import Components

FocusScope { 
    id: appRoot

    signal navigateTo(string path, var params, var listState)
    signal goBack()

    property var navParams: ({})
    property var navListState: ({})

    Component.onCompleted: {
        appCore.scan_for_modules()
    }

    Connections {
        target: appCore;
        function onModulesLoaded(moduleData) {
            menuList.model = moduleData
            if (moduleData.length > 0) {
                var restore = (navListState.currentIndex !== undefined) ? navListState.currentIndex : 0
                menuList.currentIndex = Math.min(restore, moduleData.length - 1)
                menuList.positionViewAtIndex(menuList.currentIndex, ListView.Contain)
            }
        }
    }

    // Header
    AppBar {
        title: "Sinnlos im Weltall Watching Machine"
        titleCapitalization: Font.MixedCase
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.125 //60
        anchors.leftMargin: root.sw * 0.125 //80
    }
    Item {
        id: tapeNameField
        visible: vcrHardware ? vcrHardware.tapeLoaded : false
        anchors.left: parent.left
        anchors.leftMargin: root.sw * 0.125
        // Two empty rows below the last entry; a long menu scrolls above it.
        y: Math.min(menuList.y + (menuList.count + 2) * root.sh * 0.0583333, root.sh * 0.73)
        width: root.sw * 0.75
        height: root.sh * 0.1166666
        clip: true

        Text {
            text: "Tape Loaded:"
            color: root.primaryColor
            font.family: root.globalFont
            height: root.sh * 0.0583333
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: root.sh * 0.05
        }

        Text {
            id: tapeNameText
            text: vcrHardware && vcrHardware.tapeLoaded ? vcrHardware.tapeLoadedName : ""
            color: root.primaryColor
            font.family: root.globalFont
            anchors.bottom: parent.bottom
            height: root.sh * 0.0583333
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: root.sh * 0.05
            onTextChanged: {
                x = 0
                if (tapeMarquee.running) tapeMarquee.restart()
            }
        }

        SequentialAnimation {
            id: tapeMarquee
            running: tapeNameText.implicitWidth > tapeNameField.width
            loops: Animation.Infinite
            onRunningChanged: if (!running) tapeNameText.x = 0
            PauseAnimation { duration: 1500 }
            NumberAnimation {
                target: tapeNameText
                property: "x"
                to: tapeNameField.width - tapeNameText.implicitWidth
                duration: Math.max(300, (tapeNameText.implicitWidth - tapeNameField.width) * 20)
            }
            PauseAnimation { duration: 2000 }
            PropertyAction { target: tapeNameText; property: "x"; value: 0 }
        }
    }

    // Empty state
    Column {
        anchors.centerIn: parent
        spacing: root.sh * 0.0333333 //16
        visible: menuList.count === 0
        Text {
            text: "No modules enabled"
            color: root.secondaryColor
            font.family: root.globalFont
            font.capitalization: Font.AllUppercase
            horizontalAlignment: Text.AlignHCenter
            anchors.horizontalCenter: parent.horizontalCenter
            font.pixelSize: root.sh * 0.05 //24
        }
        Text {
            text: "Please enable one in settings"
            color: root.tertiaryColor
            font.family: root.globalFont
            font.capitalization: Font.AllUppercase
            horizontalAlignment: Text.AlignHCenter
            anchors.horizontalCenter: parent.horizontalCenter
            font.pixelSize: root.sh * 0.0333333 //16
        }
    }

    ListView {
        id: menuList;
        model: [];
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.sh * 0.25 //120
        anchors.leftMargin: root.sw * 0.115625 //74
        width: root.sw * 0.76875 //492
        height: tapeNameField.visible
                ? Math.min(root.sh * 0.525, tapeNameField.y - y - root.sh * 0.0133333)
                : root.sh * 0.525 //252
        clip: true;
        focus: true;

        delegate: Item {
            width: menuList.width;
            height: root.sh * 0.0583333

            Item {
                id: textClipContainer;
                width: Math.min(rowText.implicitWidth, menuList.width);
                height: parent.height;
                clip: true;

                Rectangle {
                    color: root.accentColor;
                    anchors.fill: rowText;
                    visible: menuList.currentIndex === index;
                }

                Text {
                    id: rowText;
                    text: modelData.name;
                    color: menuList.currentIndex === index ? root.surfaceColor : root.primaryColor;
                    font.family: root.globalFont;
                    font.capitalization: Font.AllUppercase;
                    anchors.top: parent.top
                    anchors.topMargin: root.sh * 0.0041667
                    height: root.sh * 0.0583333
                    verticalAlignment: Text.AlignVCenter
                    x: 0
                    topPadding: root.sh * 0.0041667 //2
                    leftPadding: root.sw * 0.009375 //6
                    rightPadding: root.sw * 0.009375 //6
                    bottomPadding: root.sh * 0.00625 //3
                    font.pixelSize: root.sh * 0.05 //24
                }

                SequentialAnimation {
                    id: marqueeAnim;
                    running: (menuList.currentIndex === index) && (rowText.implicitWidth > textClipContainer.width);
                    loops: Animation.Infinite;

                    onRunningChanged: {
                        if (!running) rowText.x = 0;
                    }

                    PauseAnimation { 
                        duration: 1500;
                    }
                    
                    NumberAnimation {
                        target: rowText;
                        property: "x";
                        to: textClipContainer.width - rowText.implicitWidth;
                        duration: Math.abs(to) * 20;
                    }

                    PauseAnimation { 
                        duration: 2000;
                    }

                    PropertyAction { 
                        target: rowText; 
                        property: "x"; 
                        value: 0;
                    }
                }
            }
        }

        Keys.onUpPressed: {
            if (count === 0) return
            if (currentIndex > 0) currentIndex--
            else                  currentIndex = count - 1
            menuList.positionViewAtIndex(menuList.currentIndex, ListView.Contain)
        }
        Keys.onDownPressed: {
            if (count === 0) return
            if (currentIndex < count - 1) currentIndex++
            else                          currentIndex = 0
            menuList.positionViewAtIndex(menuList.currentIndex, ListView.Contain)
        }


        Keys.onReturnPressed: {
            // A row is {name, entry_point, params}. Module rows carry no params;
            // rows contributed by a backend (see AppCore::menuEntriesForModule) use
            // them to tell the module's router what was picked. This view stays
            // ignorant of what any of them mean.
            var row = menuList.model[menuList.currentIndex]
            if (!row) return
            console.log("Routing to: " + row.entry_point)
            appRoot.navigateTo(row.entry_point, row.params || {},
                               { currentIndex: menuList.currentIndex })
        }

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace || event.key === Qt.Key_Back) {
                appRoot.navigateTo("views/Settings.qml", {}, { currentIndex: menuList.currentIndex })
                event.accepted = true
            }
        }
    }

    // --- FOOTER ---
    Text {
        id: footer
        text: root.hints.back + ":SETTINGS " + root.hints.navigate + ":NAVIGATE " + root.hints.select + ":SELECT"
        color: root.tertiaryColor;
        font.family: root.globalFont;
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.bottomMargin: root.sh * 0.1041667 //50
        anchors.leftMargin: root.sw * 0.125 //80
        font.pixelSize: root.sh * 0.0333333 //16
    }
}