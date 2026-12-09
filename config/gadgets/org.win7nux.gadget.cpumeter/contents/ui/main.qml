/*
    Win7Nux CPU Meter gadget: processor and memory use on two chrome dials,
    drawn in QML. Measured against Windows 7's CPU Meter at 100 %: in the
    large size a 104 px CPU dial and a 75 px memory dial joined by a chrome
    bridge (198 px wide), the small size is the same scaled to 130 px. White
    faces, red tick marks, an orange-to-red band from 70 to 100 %, a short red
    needle, a grey hub with a chip and a black digital readout.
    Values come from ksystemstats (org.kde.ksysguard.sensors), once a second
    and only while the gadget can be seen.
    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Shapes
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.ksysguard.sensors as Sensors
import "gadget" as Gadget

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    Sensors.Sensor {
        id: cpu
        sensorId: "cpu/all/usage"
        updateRateLimit: 1000
        enabled: root.visible
    }
    Sensors.Sensor {
        id: mem
        sensorId: "memory/physical/usedPercent"
        updateRateLimit: 1000
        enabled: root.visible
    }

    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        sizeToggle: true
        readonly property real k: (large ? 1 : 130 / 198) * u   // one pixel of the large size
        bodyWidth: 198 * k
        bodyHeight: 142 * k

        component Dial: Item {
            id: dial
            property real value: 0      // 0..100
            property real r             // outer radius
            property bool memory: false
            width: 2 * r; height: 2 * r
            readonly property real fr: r * 0.86     // face radius
            function ang(v) { return -135 + 270 * Math.max(0, Math.min(100, v)) / 100; }

            Rectangle { // shadow
                x: 0.04 * dial.r; y: 0.08 * dial.r
                width: parent.width; height: width; radius: width / 2
                color: "#40000000"
            }
            Rectangle { // chrome bezel
                anchors.fill: parent; radius: width / 2
                color: "#505456"
                Rectangle {
                    anchors.fill: parent; anchors.margins: Math.max(1, dial.r * 0.02)
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#fcfcfc" }
                        GradientStop { position: 0.35; color: "#c8cacc" }
                        GradientStop { position: 0.75; color: "#7c8082" }
                        GradientStop { position: 1; color: "#d8dadc" }
                    }
                }
            }
            Rectangle { // face
                id: face
                anchors.centerIn: parent
                width: 2 * dial.fr; height: width; radius: width / 2
                border.color: "#80808080"
                border.width: Math.max(1, dial.r * 0.015)
                gradient: Gradient {
                    GradientStop { position: 0; color: "#e6e6e6" }
                    GradientStop { position: 0.2; color: "#ffffff" }
                    GradientStop { position: 1; color: "#ececec" }
                }

                // orange-to-red band, 70..100 %
                Repeater {
                    model: 28
                    Item {
                        required property int index
                        anchors.fill: parent
                        rotation: dial.ang(70 + index * 30 / 27)
                        Rectangle {
                            x: (parent.width - width) / 2; y: dial.fr * 0.04
                            width: dial.fr * 0.12; height: dial.fr * 0.3
                            color: Qt.rgba(1, 0.78 - 0.56 * index / 27, 0.45 - 0.3 * index / 27, 0.55 + 0.45 * index / 27)
                            antialiasing: true
                        }
                    }
                }
                // red ticks every 10 %
                Repeater {
                    model: 11
                    Item {
                        required property int index
                        anchors.fill: parent
                        rotation: dial.ang(index * 10)
                        Rectangle {
                            x: (parent.width - width) / 2; y: dial.fr * 0.06
                            width: Math.max(1, dial.fr * 0.035); height: dial.fr * 0.15
                            color: "#c41a1a"
                            antialiasing: true
                        }
                    }
                }
                // the dark red block at zero
                Item {
                    anchors.fill: parent
                    rotation: dial.ang(1.5)
                    Rectangle {
                        x: (parent.width - width) / 2; y: dial.fr * 0.05
                        width: dial.fr * 0.16; height: dial.fr * 0.13
                        color: "#a8241c"
                        antialiasing: true
                    }
                }
                // needle: a short red arrow between hub and scale
                Item {
                    anchors.fill: parent
                    // no needle animation: it kept the renderer busy most of every second
                    rotation: dial.ang(dial.value)
                    Shape {
                        x: dial.fr - dial.fr * 0.11; y: dial.fr * 0.3
                        width: dial.fr * 0.22; height: dial.fr * 0.36
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: "#7a0000"; strokeWidth: 1
                            fillGradient: LinearGradient {
                                x1: 0; y1: 0; x2: dial.fr * 0.22; y2: 0
                                GradientStop { position: 0; color: "#ff3a1a" }
                                GradientStop { position: 1; color: "#b80800" }
                            }
                            startX: dial.fr * 0.11; startY: 0
                            PathLine { x: dial.fr * 0.22; y: dial.fr * 0.14 }
                            PathLine { x: dial.fr * 0.18; y: dial.fr * 0.36 }
                            PathLine { x: dial.fr * 0.04; y: dial.fr * 0.36 }
                            PathLine { x: 0; y: dial.fr * 0.14 }
                            PathLine { x: dial.fr * 0.11; y: 0 }
                        }
                    }
                }
                // hub with a chip
                Rectangle {
                    anchors.centerIn: parent
                    width: dial.fr * 0.5; height: width; radius: width / 2
                    border.color: "#a0a0a0"
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#fafafa" }
                        GradientStop { position: 1; color: "#b4b4b4" }
                    }
                    Rectangle { // chip pins
                        anchors.centerIn: parent
                        width: dial.fr * (dial.memory ? 0.2 : 0.28); height: dial.fr * (dial.memory ? 0.3 : 0.28)
                        color: "#7a7a7a"
                        Rectangle {
                            anchors.fill: parent; anchors.margins: dial.fr * 0.03
                            color: "#2a2a2a"
                            border.color: "#606060"
                            Rectangle {
                                visible: !dial.memory
                                anchors.fill: parent; anchors.margins: dial.fr * 0.035
                                color: "#bcbcbc"
                            }
                        }
                    }
                }
                // digital readout
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: dial.fr * 1.45
                    width: dial.fr * 0.68; height: dial.fr * 0.33
                    radius: dial.fr * 0.03
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#3a3a3a" }
                        GradientStop { position: 0.5; color: "#0c0c0c" }
                        GradientStop { position: 1; color: "#000000" }
                    }
                    Text {
                        anchors.centerIn: parent
                        text: (Math.round(dial.value) < 10 ? "0" : "") + Math.min(100, Math.round(dial.value)) + "%"
                        color: "white"; font.pixelSize: dial.fr * 0.27
                    }
                }
                // glass reflection
                Rectangle {
                    x: parent.width * 0.16; y: parent.height * 0.03
                    width: parent.width * 0.68; height: parent.height * 0.36; radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#50ffffff" }
                        GradientStop { position: 1; color: "#00ffffff" }
                    }
                }
            }
        }

        // chrome bridge between the two dials
        Rectangle {
            x: 70 * frame.k; y: 34 * frame.k
            width: 78 * frame.k; height: 58 * frame.k
            radius: 26 * frame.k
            rotation: -24
            border.color: "#505456"
            gradient: Gradient {
                GradientStop { position: 0; color: "#f4f4f4" }
                GradientStop { position: 0.6; color: "#a4a8aa" }
                GradientStop { position: 1; color: "#6c7072" }
            }
        }
        Dial {
            x: (142 - 37.5) * frame.k; y: (47 - 37.5) * frame.k
            r: 37.5 * frame.k
            memory: true
            value: mem.value || 0
        }
        Dial {
            x: (65 - 52) * frame.k; y: (84 - 52) * frame.k
            r: 52 * frame.k
            value: cpu.value || 0
        }
    }
}
