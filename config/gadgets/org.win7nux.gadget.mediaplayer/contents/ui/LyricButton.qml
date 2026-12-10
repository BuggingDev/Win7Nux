// SPDX-License-Identifier: MIT
import QtQuick

Rectangle {
    id: button
    required property string label
    required property real unit
    property string accessibleLabel: label
    property color ink: "#e4f2ff"
    property real textSize: 10.5
    property bool selected: false
    signal clicked()

    implicitWidth: caption.implicitWidth + 16 * unit
    implicitHeight: 24 * unit
    radius: 6 * unit
    color: selected ? "#b92b5071" : hover.hovered || activeFocus ? "#d02a4965" : "#b315283e"
    border.color: activeFocus ? "#a3ddff" : selected ? "#8cb6d7ee" : "#588db3ce"
    border.width: Math.max(1, unit)
    opacity: enabled ? 1 : 0.42
    activeFocusOnTab: enabled
    Accessible.role: Accessible.Button
    Accessible.name: accessibleLabel
    Accessible.onPressAction: if (enabled) clicked()
    Keys.onSpacePressed: if (enabled) clicked()
    Keys.onReturnPressed: if (enabled) clicked()

    Text {
        id: caption
        anchors.centerIn: parent
        text: button.label
        textFormat: Text.PlainText
        color: button.ink
        font.pixelSize: Math.max(8, button.textSize * button.unit)
        font.weight: Font.DemiBold
    }
    HoverHandler {
        id: hover
        cursorShape: button.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
    TapHandler { onTapped: button.clicked() }
}
