// SPDX-License-Identifier: MIT
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import "gadget" as Gadget

PlasmoidItem {
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        hasOptions: true
        resizable: true

        // Replace the card's contents with your widget's UI.
        Rectangle {
            anchors.fill: parent
            radius: 12 * frame.u
            color: "#1c314b"
            border.color: Plasmoid.configuration.accent
            border.width: Math.max(1, frame.u)

            Text {
                anchors.fill: parent
                anchors.margins: 12 * frame.u
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: Plasmoid.configuration.message || Plasmoid.title
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: Math.max(11, 15 * frame.u)
            }
        }
    }
}
