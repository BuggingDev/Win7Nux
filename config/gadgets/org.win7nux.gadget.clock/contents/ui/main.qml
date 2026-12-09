/*
    Win7Nux Clock gadget: an analog clock drawn in QML (no images).
    SPDX-License-Identifier: MIT
*/
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.clock
import "gadget" as Gadget

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    Clock {
        id: clock
        // the clock only ticks while it can be seen
        trackSeconds: Plasmoid.configuration.showSecondHand && root.visible
    }
    toolTipMainText: Qt.locale().toString(clock.dateTime, Qt.locale().timeFormat(Locale.LongFormat))

    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        bodyWidth: 130 * u
        bodyHeight: 130 * u
        hasOptions: true

        readonly property var faces: [
            // rim, dial top, dial bottom, ticks, hands, second hand
            ["#e8f4ff", "#ffffff", "#d6e4f0", "#2a3440", "#1c2228", "#c8102e"],
            ["#5a6470", "#2c3440", "#0e1218", "#e8eef4", "#f4f8fc", "#ff5040"],
            ["#c8a060", "#fffaf0", "#efe2c8", "#3c2810", "#2a1a08", "#a01010"]
        ]
        readonly property var f: faces[Math.max(0, Math.min(2, Plasmoid.configuration.face))]
        readonly property real d: 118 * u
        readonly property int h: clock.dateTime.getHours()
        readonly property int m: clock.dateTime.getMinutes()
        readonly property int s: clock.dateTime.getSeconds()

        Item {
            anchors.fill: parent

            // drop shadow and rim
            Rectangle {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: 2 * frame.u
                width: frame.d + 6 * frame.u; height: width; radius: width / 2
                color: "#50000000"
            }
            Rectangle {
                id: rim
                anchors.centerIn: parent
                width: frame.d + 4 * frame.u; height: width; radius: width / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.lighter(frame.f[0], 1.15) }
                    GradientStop { position: 1; color: Qt.darker(frame.f[0], 1.6) }
                }
            }
            Rectangle {
                id: dial
                anchors.centerIn: parent
                width: frame.d - 4 * frame.u; height: width; radius: width / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: frame.f[1] }
                    GradientStop { position: 1; color: frame.f[2] }
                }
                border.color: Qt.darker(frame.f[0], 1.3)
                border.width: frame.u

                // hour and minute marks
                Repeater {
                    model: 60
                    Item {
                        required property int index
                        anchors.fill: parent
                        rotation: index * 6
                        Rectangle {
                            x: (parent.width - width) / 2
                            y: 4 * frame.u
                            width: (index % 5 === 0 ? 3 : 1) * frame.u
                            height: (index % 5 === 0 ? 9 : 4) * frame.u
                            color: frame.f[3]
                            antialiasing: true
                        }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height * 0.62
                    text: Plasmoid.configuration.clockName
                    color: frame.f[3]
                    font.pixelSize: 9 * frame.u
                }
            }

            component Hand: Item {
                property real angle
                property real length
                property real thickness
                property color color
                anchors.fill: dial
                rotation: angle
                antialiasing: true
                Rectangle {
                    x: (parent.width - width) / 2
                    y: parent.height / 2 - parent.length
                    width: parent.thickness
                    height: parent.length + 8 * frame.u
                    radius: width / 2
                    color: parent.color
                    antialiasing: true
                }
            }
            Hand { angle: (frame.h % 12) * 30 + frame.m / 2; length: 30 * frame.u; thickness: 5 * frame.u; color: frame.f[4] }
            Hand { angle: frame.m * 6; length: 44 * frame.u; thickness: 3.5 * frame.u; color: frame.f[4] }
            Hand {
                visible: Plasmoid.configuration.showSecondHand
                angle: frame.s * 6; length: 48 * frame.u; thickness: 1.5 * frame.u; color: frame.f[5]
            }
            Rectangle {
                anchors.centerIn: dial
                width: 8 * frame.u; height: width; radius: width / 2
                color: frame.f[5]
                border.color: Qt.darker(frame.f[5], 1.5)
            }
            // glass shine
            Rectangle {
                x: dial.x + dial.width * 0.12
                y: dial.y + dial.height * 0.04
                width: dial.width * 0.76
                height: dial.height * 0.46
                radius: height / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: "#90ffffff" }
                    GradientStop { position: 1; color: "#00ffffff" }
                }
            }
        }
    }
}
