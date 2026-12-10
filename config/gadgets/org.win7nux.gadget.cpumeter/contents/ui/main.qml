/*
    Win7Nux CPU Meter gadget: processor and memory use on two chrome dials,
    drawn in QML. Measured against Windows 7's CPU Meter at 100 %: in the
    large size a 104 px CPU dial and a 75 px memory dial joined by a chrome
    bridge (198 px wide), the small size is the same scaled to 130 px. White
    faces, long thin red ticks, a wide soft peach-to-red band from 55 to 100 %,
    a slim red needle, a glass bead, a grey hub with a chip and a small black
    digital readout.
    Values come from ksystemstats. A glance at the gadget switches the CPU
    meter to a faster refresh, and the slower-changing memory dial updates less.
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
    readonly property bool shown: visible && !!Window.window && Window.window.visible
                                  && Window.visibility !== Window.Minimized
    readonly property bool interacting: !!fullRepresentationItem && !!fullRepresentationItem.hovered

    Sensors.Sensor {
        id: cpu
        sensorId: "cpu/all/usage"
        updateRateLimit: root.interacting ? 1000 : 2500
        enabled: root.shown
    }
    Sensors.Sensor {
        id: mem
        sensorId: "memory/physical/usedPercent"
        updateRateLimit: root.interacting ? 2000 : 5000
        enabled: root.shown
    }

    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        zoomable: true
        sizeToggle: true
        readonly property real k: (large ? 1 : 130 / 198) * u   // one pixel of the large size
        bodyWidth: 198 * k
        bodyHeight: 142 * k

        component Dial: Item {
            id: dial
            property int value: -1     // -1 while the sensor has no reading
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
                    GradientStop { position: 0; color: "#f2f2f2" }
                    GradientStop { position: 0.25; color: "#ffffff" }
                    GradientStop { position: 1; color: "#f4f4f4" }
                }

                // grey shading along the inside of the rim
                Shape {
                    anchors.fill: parent
                    ShapePath {
                        strokeColor: "transparent"
                        fillGradient: RadialGradient {
                            centerX: dial.fr; centerY: dial.fr; centerRadius: dial.fr
                            focalX: dial.fr; focalY: dial.fr * 0.8
                            GradientStop { position: 0; color: "#00000000" }
                            GradientStop { position: 0.7; color: "#00000000" }
                            GradientStop { position: 0.92; color: "#1c000000" }
                            GradientStop { position: 1; color: "#40000000" }
                        }
                        PathAngleArc { centerX: dial.fr; centerY: dial.fr; radiusX: dial.fr; radiusY: dial.fr; startAngle: 0; sweepAngle: 360 }
                    }
                }
                // warning band, 55..100 %: one ring sector, a conical gradient
                // from a faint peach to red (Qt's conical angle runs counter-
                // clockwise from 3 o'clock; the band runs from +76.5 to -45)
                Shape {
                    anchors.fill: parent
                    ShapePath {
                        strokeColor: "transparent"
                        fillGradient: ConicalGradient {
                            centerX: dial.fr; centerY: dial.fr
                            angle: -45
                            GradientStop { position: 0; color: "#f2200c" }
                            GradientStop { position: 0.12; color: "#f86a1c" }
                            GradientStop { position: 0.24; color: "#a0ffb050" }
                            GradientStop { position: 0.34; color: "#00ffd8a0" }
                            GradientStop { position: 0.99; color: "#00ffd8a0" }
                            GradientStop { position: 1; color: "#f2200c" }
                        }
                        PathAngleArc {
                            centerX: dial.fr; centerY: dial.fr
                            radiusX: dial.fr * 0.96; radiusY: radiusX
                            startAngle: -76.5; sweepAngle: 121.5
                            moveToStart: true
                        }
                        PathAngleArc {
                            centerX: dial.fr; centerY: dial.fr
                            radiusX: dial.fr * 0.64; radiusY: radiusX
                            startAngle: 45; sweepAngle: -121.5
                            moveToStart: false
                        }
                    }
                }
                // long thin red ticks every 10 %
                Repeater {
                    model: 11
                    Item {
                        required property int index
                        anchors.fill: parent
                        rotation: dial.ang(index * 10)
                        Rectangle {
                            x: (parent.width - width) / 2; y: dial.fr * 0.05
                            width: Math.max(1, dial.fr * 0.022); height: dial.fr * 0.22
                            color: "#c81c1c"
                            antialiasing: true
                        }
                    }
                }
                // the dark red block at zero
                Item {
                    anchors.fill: parent
                    rotation: dial.ang(1)
                    Rectangle {
                        x: (parent.width - width) / 2; y: dial.fr * 0.06
                        width: dial.fr * 0.13; height: dial.fr * 0.17
                        color: "#b02a20"
                        antialiasing: true
                    }
                }
                // small glass bead at the lower left of the hub
                Rectangle {
                    x: dial.fr * 0.45 - width / 2; y: dial.fr * 1.32 - height / 2
                    width: dial.fr * 0.15; height: width; radius: width / 2
                    border.color: "#909090"
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#ffffff" }
                        GradientStop { position: 1; color: "#a8a8a8" }
                    }
                }
                // needle: slim red spike from the hub towards the scale
                Item {
                    anchors.fill: parent
                    // no needle animation: it kept the renderer busy most of every second
                    rotation: dial.ang(Math.max(0, dial.value))
                    Shape {
                        x: dial.fr - width / 2; y: dial.fr * 0.3
                        width: dial.fr * 0.14; height: dial.fr * 0.46
                        ShapePath {
                            strokeColor: "#900000"; strokeWidth: 0.8
                            fillGradient: LinearGradient {
                                x1: 0; y1: 0; x2: dial.fr * 0.14; y2: 0
                                GradientStop { position: 0; color: "#ff4020" }
                                GradientStop { position: 1; color: "#c00800" }
                            }
                            startX: dial.fr * 0.07; startY: 0
                            PathLine { x: dial.fr * 0.14; y: dial.fr * 0.14 }
                            PathLine { x: dial.fr * 0.1; y: dial.fr * 0.46 }
                            PathLine { x: dial.fr * 0.04; y: dial.fr * 0.46 }
                            PathLine { x: 0; y: dial.fr * 0.14 }
                            PathLine { x: dial.fr * 0.07; y: 0 }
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
                // digital readout: about 30 x 13 px on the large CPU dial
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: dial.fr * 1.47
                    width: dial.fr * 0.62; height: dial.fr * 0.28
                    radius: dial.fr * 0.03
                    border.color: "#60808080"
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#404040" }
                        GradientStop { position: 0.5; color: "#101010" }
                        GradientStop { position: 1; color: "#000000" }
                    }
                    Text {
                        anchors.centerIn: parent
                        text: dial.value < 0 ? "—" : dial.value + "%"
                        color: "white"; font.pixelSize: dial.fr * 0.22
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

        function reading(sample) {
            return typeof sample === "number" && isFinite(sample) ? Math.min(100, Math.max(0, Math.round(sample))) : -1;
        }

        // chrome bridge joining the two dials (centres 85 px apart at -26 degrees)
        Rectangle {
            x: (103.5 - 44) * frame.k; y: (65.5 - 34) * frame.k
            width: 88 * frame.k; height: 68 * frame.k
            radius: 30 * frame.k
            rotation: -25.7
            border.color: "#505456"
            gradient: Gradient {
                GradientStop { position: 0; color: "#fafafa" }
                GradientStop { position: 0.45; color: "#c4c8ca" }
                GradientStop { position: 1; color: "#5c6062" }
            }
        }
        Dial {
            x: (142 - 37.5) * frame.k; y: (47 - 37.5) * frame.k
            r: 37.5 * frame.k
            memory: true
            value: frame.reading(mem.value)
        }
        Dial {
            x: (65 - 52) * frame.k; y: (84 - 52) * frame.k
            r: 52 * frame.k
            value: frame.reading(cpu.value)
        }
    }
}
