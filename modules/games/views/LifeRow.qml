import QtQuick

// Remaining lives in the top right corner of the field, one small cassette each.
Row {
    id: lifeRow
    property int count: 0

    anchors.right: parent.right
    anchors.rightMargin: parent.width * 0.02
    y: parent.height * 0.03
    spacing: parent.height * 0.015

    Repeater {
        model: lifeRow.count
        Rectangle {
            width: lifeRow.parent.height * 0.05
            height: lifeRow.parent.height * 0.032
            color: root.secondaryColor
            Rectangle { x: parent.width * 0.2; y: parent.height * 0.35; width: parent.width * 0.2; height: width; color: root.surfaceColor }
            Rectangle { x: parent.width * 0.6; y: parent.height * 0.35; width: parent.width * 0.2; height: width; color: root.surfaceColor }
        }
    }
}
