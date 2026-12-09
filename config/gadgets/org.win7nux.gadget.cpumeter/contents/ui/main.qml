/*
    Win7Nux CPU Meter gadget: processor and memory use on two dials, drawn in
    QML. Values come from ksystemstats (org.kde.ksysguard.sensors), once a
    second and only while the gadget can be seen.
    SPDX-License-Identifier: MIT
*/
import QtQuick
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
        readonly property real k: large ? 1.55 : 1
        bodyWidth: 130 * u * k
        bodyHeight: 98 * u * k

        component Dial: Item {
            id: dial
            property real value: 0      // 0..100
            property real size
            property string label
            width: size; height: size
            Rectangle { // metal ring
                anchors.fill: parent; radius: width / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: "#e8eef4" }
                    GradientStop { position: 0.5; color: "#8a96a2" }
                    GradientStop { position: 1; color: "#3a444e" }
                }
            }
            Rectangle { // face
                anchors.fill: parent; anchors.margins: dial.size * 0.07
                radius: width / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: "#20262c" }
                    GradientStop { position: 1; color: "#040608" }
                }
                Repeater { // scale: 0..100 over 240 degrees
                    model: 11
                    Item {
                        required property int index
                        anchors.fill: parent
                        rotation: -120 + index * 24
                        Rectangle {
                            x: (parent.width - width) / 2; y: parent.height * 0.06
                            width: Math.max(1, dial.size * 0.025); height: dial.size * (index % 5 === 0 ? 0.11 : 0.07)
                            color: index >= 8 ? "#ff6040" : "#c8f0ff"
                            antialiasing: true
                        }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height * 0.62
                    text: Math.round(dial.value) + "%"
                    color: "#a8f080"; font.pixelSize: dial.size * 0.14; font.bold: true
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height * 0.24
                    text: dial.label
                    color: "#8aa0b4"; font.pixelSize: dial.size * 0.1
                }
                Item { // needle
                    anchors.fill: parent
                    // no needle animation: it kept the renderer busy most of every second
                    rotation: -120 + 240 * Math.max(0, Math.min(100, dial.value)) / 100
                    Rectangle {
                        x: (parent.width - width) / 2; y: parent.height * 0.1
                        width: Math.max(2, dial.size * 0.035); height: parent.height * 0.42
                        radius: width / 2
                        color: "#ff3020"; antialiasing: true
                    }
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: dial.size * 0.12; height: width; radius: width / 2
                    color: "#606a74"; border.color: "#20262c"
                }
                Rectangle { // glass
                    x: parent.width * 0.15; y: parent.height * 0.04
                    width: parent.width * 0.7; height: parent.height * 0.42; radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#50ffffff" }
                        GradientStop { position: 1; color: "#00ffffff" }
                    }
                }
            }
        }

        Rectangle { // gadget body
            anchors.fill: parent
            radius: 10 * frame.u * frame.k
            border.color: "#a0c0d0e0"
            gradient: Gradient {
                GradientStop { position: 0; color: "#e0505a64" }
                GradientStop { position: 1; color: "#e0181c20" }
            }
        }
        Dial {
            x: 6 * frame.u * frame.k; y: 12 * frame.u * frame.k
            size: 76 * frame.u * frame.k
            value: cpu.value || 0
            label: i18nc("CPU dial label", "CPU")
        }
        Dial {
            x: 78 * frame.u * frame.k; y: 6 * frame.u * frame.k
            size: 48 * frame.u * frame.k
            value: mem.value || 0
            label: i18nc("memory dial label", "RAM")
        }
    }
}
