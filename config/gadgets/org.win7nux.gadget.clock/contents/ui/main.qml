/*
    Win7Nux Clock gadget: an analog clock drawn in QML (no images), measured
    against Windows 7's default clock at 100 %: 130 px gadget, a 125 px chrome
    rim, a pale grey-green dial, 12 short black hour bars, grey minute dots,
    thin black hands with tails past the centre, optional red second hand.
    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Shapes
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
        trackSeconds: Plasmoid.configuration.showSecondHand && root.visible
                      && !!root.Window.window && root.Window.window.visible
                      && root.Window.visibility !== Window.Minimized
    }
    toolTipMainText: Qt.locale().toString(clock.dateTime, Qt.locale().timeFormat(Locale.LongFormat))

    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        zoomable: true
        bodyWidth: 130 * u
        bodyHeight: 130 * u
        hasOptions: true

        readonly property var faces: [
            // rim light, rim dark, dial top, dial bottom, marks, dots, hands, second hand
            ["#f4f6f6", "#6a6e6e", "#e4ecea", "#b4bcba", "#262828", "#8c9494", "#181a1a", "#d01818"],
            ["#9aa4ae", "#20262c", "#3a4450", "#10161c", "#e8eef4", "#7a8a9a", "#f4f8fc", "#ff5040"],
            ["#f0d8a0", "#7a5420", "#fffaf0", "#e8d8b8", "#3c2810", "#a08860", "#2a1a08", "#a01010"]
        ]
        readonly property var f: faces[Math.max(0, Math.min(2, Plasmoid.configuration.face))]
        readonly property real c: 65 * u      // centre
        readonly property int h: clock.dateTime.getHours()
        readonly property int m: clock.dateTime.getMinutes()
        readonly property int s: clock.dateTime.getSeconds()

        function ticks(hours) {
            const path = [];
            for (let i = 0; i < 60; ++i) {
                if ((i % 5 === 0) !== hours)
                    continue;
                const angle = i * Math.PI / 30;
                const dx = Math.sin(angle), dy = -Math.cos(angle);
                const outer = hours ? 50 : 50.7;
                const inner = hours ? 42.5 : 50.69;
                path.push(`M ${55.5 + outer * dx} ${55.5 + outer * dy} L ${55.5 + inner * dx} ${55.5 + inner * dy}`);
            }
            return path.join(" ");
        }

        Item {
            anchors.fill: parent

            // soft shadow under the bezel
            Rectangle {
                x: frame.c - width / 2; y: frame.c - width / 2 + 2 * frame.u
                width: 127 * frame.u; height: width; radius: width / 2
                color: "#38000000"
            }
            // chrome bezel: dark outline, bright top-left, dark lower-right
            Rectangle {
                x: frame.c - width / 2; y: frame.c - width / 2
                width: 125 * frame.u; height: width; radius: width / 2
                color: frame.f[1]
                Rectangle {
                    anchors.fill: parent; anchors.margins: frame.u
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: frame.f[0] }
                        GradientStop { position: 0.5; color: Qt.darker(frame.f[0], 1.18) }
                        GradientStop { position: 0.85; color: Qt.darker(frame.f[0], 1.55) }
                        GradientStop { position: 1; color: Qt.darker(frame.f[0], 1.3) }
                    }
                }
                // inner bright lip
                Rectangle {
                    anchors.fill: parent; anchors.margins: 5 * frame.u
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.darker(frame.f[0], 1.45) }
                        GradientStop { position: 1; color: frame.f[0] }
                    }
                }
            }
            Rectangle {
                id: dial
                x: frame.c - width / 2; y: frame.c - width / 2
                width: 111 * frame.u; height: width; radius: width / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: frame.f[2] }
                    GradientStop { position: 1; color: frame.f[3] }
                }

                // Two static paths for the entire dial, independent of the hands.
                Shape {
                    anchors.centerIn: parent
                    width: 111; height: 111
                    scale: frame.u
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: frame.f[4]
                        strokeWidth: 2.6
                        capStyle: ShapePath.FlatCap
                        PathSvg { path: frame.ticks(true) }
                    }
                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: frame.f[5]
                        strokeWidth: 1.6
                        capStyle: ShapePath.RoundCap
                        PathSvg { path: frame.ticks(false) }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height * 0.64
                    text: Plasmoid.configuration.clockName
                    color: frame.f[4]
                    font.pixelSize: 9 * frame.u
                }
            }

            component Hand: Item {
                property real angle
                property real length
                property real tail
                property real thickness
                property color color
                anchors.fill: dial
                rotation: angle
                antialiasing: true
                Rectangle { // faint shadow, offset down-right
                    x: (parent.width - width) / 2 + frame.u
                    y: parent.height / 2 - parent.length + 1.5 * frame.u
                    width: parent.thickness
                    height: parent.length + parent.tail
                    color: "#30000000"
                    antialiasing: true
                }
                Rectangle {
                    x: (parent.width - width) / 2
                    y: parent.height / 2 - parent.length
                    width: parent.thickness
                    height: parent.length + parent.tail
                    color: parent.color
                    antialiasing: true
                }
            }
            Hand { angle: (frame.h % 12) * 30 + frame.m / 2; length: 37 * frame.u; tail: 12 * frame.u; thickness: 1.6 * frame.u; color: frame.f[6] }
            Hand { angle: frame.m * 6; length: 55 * frame.u; tail: 15 * frame.u; thickness: 1.2 * frame.u; color: frame.f[6] }
            Hand {
                visible: Plasmoid.configuration.showSecondHand
                angle: frame.s * 6; length: 52 * frame.u; tail: 14 * frame.u; thickness: 1.2 * frame.u; color: frame.f[7]
            }
            Rectangle {
                x: frame.c - width / 2; y: frame.c - width / 2
                width: 4 * frame.u; height: width; radius: width / 2
                color: frame.f[6]
            }
            // glass: a faint sheen over the top half of the dial
            Rectangle {
                x: dial.x + dial.width * 0.1
                y: dial.y + dial.height * 0.02
                width: dial.width * 0.8
                height: dial.height * 0.5
                radius: height / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: "#60ffffff" }
                    GradientStop { position: 1; color: "#00ffffff" }
                }
            }
        }
    }
}
