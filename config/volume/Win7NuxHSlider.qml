/*
    SPDX-FileCopyrightText: 2014-2015 Harald Sitter <sitter@kde.org>
    SPDX-FileCopyrightText: 2019 Sefa Eyeoglu <contact@scrumplex.net>
    SPDX-FileCopyrightText: 2022 ivan (@ratijas) tkachenko <me@ratijas.tk>
    SPDX-FileCopyrightText: 2026 BuggingDev (Win7Nux)

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// Win7Nux: a horizontal version of the applet's VolumeSlider.qml
// (AeroThemePlasma's Windows 7 volume slider). The theme's slider groove
// doubles as the level meter while sound plays, as in Windows 7's volume
// flyout. The thumb is the same Windows 7 thumb from control.svg, turned
// to point down at the three marks under the groove.

import QtQuick

import org.kde.kirigami as Kirigami
import org.kde.ksvg as KSvg
import org.kde.plasma.components as PC3
import org.kde.plasma.private.volume

PC3.Slider {
    id: control

    // The device or stream whose level the groove shows, or null for none
    // (stream-restore entries, such as System Sounds, have no level)
    property QtObject volumeObject: null
    // Faded but still usable while muted, as the applet's own sliders are
    property bool muted: false
    // One wheel step (the applet's volume step setting)
    property real wheelStep: PulseAudio.NormalVolume / 20

    readonly property real level: meter.volume

    VolumeMonitor {
        id: meter
        target: control.visible ? control.volumeObject : null
    }

    orientation: Qt.Horizontal
    padding: 0
    leftPadding: 1
    rightPadding: 1
    implicitWidth: 160
    implicitHeight: 20
    opacity: muted ? 0.5 : 1

    // The wheel moves by the volume step, not by stepSize (QTBUG-93081)
    wheelEnabled: false
    // False when a larger area around the slider takes the wheel and calls
    // wheelStepBy (the flyout's lines)
    property bool ownWheel: true
    property int wheelDelta: 0
    function wheelStepBy(wheel) {
        const lastValue = control.value;
        const delta = (wheel.angleDelta.y || -wheel.angleDelta.x) * (wheel.inverted ? -1 : 1);
        wheelDelta += delta;
        // 120 is one notch of a common mouse wheel
        while (wheelDelta >= 120) {
            wheelDelta -= 120;
            control.value = Math.min(control.to, control.value + control.wheelStep);
        }
        while (wheelDelta <= -120) {
            wheelDelta += 120;
            control.value = Math.max(control.from, control.value - control.wheelStep);
        }
        if (lastValue !== control.value) {
            control.moved();
        }
    }
    WheelHandler {
        orientation: Qt.Vertical | Qt.Horizontal
        acceptedButtons: Qt.NoButton
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        enabled: control.ownWheel
        onWheel: wheel => control.wheelStepBy(wheel)
    }

    // The percentage while dragging, as on the applet's vertical sliders
    PC3.ToolTip {
        parent: control.handle
        x: Math.round((parent.width - implicitWidth) / 2)
        y: -implicitHeight - 2
        visible: control.pressed
        delay: 0
        text: Math.round(control.value / PulseAudio.NormalVolume * 100.0)
    }

    handle: Item {
        implicitWidth: 10
        implicitHeight: 18
        x: Math.round(control.leftPadding + control.visualPosition * (control.availableWidth - width))
        y: control.topPadding

        // control.svg draws the thumb of a vertical slider, pointing right
        KSvg.SvgItem {
            anchors.centerIn: parent
            width: 18
            height: 10
            rotation: 90
            imagePath: Qt.resolvedUrl("svgs/control.svg")
            elementId: {
                if (control.pressed) return "scursor-pressed";
                if (control.hovered) return "scursor-focused";
                return "scursor-normal";
            }
        }
    }

    background: Item {
        x: control.leftPadding
        y: control.topPadding
        width: control.availableWidth
        height: control.availableHeight

        KSvg.FrameSvgItem {
            id: groove

            // Through the body of the thumb, above its point
            x: 3
            y: 4
            width: parent.width - 6
            height: 6

            imagePath: "widgets/slider"
            prefix: "groove"

            // Past 100% (with "Raise maximum volume")
            Rectangle {
                anchors {
                    top: parent.top
                    bottom: parent.bottom
                    right: parent.right
                }
                width: control.to > PulseAudio.NormalVolume
                    ? Math.round(parent.width * (control.to - PulseAudio.NormalVolume) / (control.to - control.from))
                    : 0
                color: "orange"
                opacity: 0.5
                visible: width > 0
            }

            // The level a moment ago, falling behind the green bar
            Rectangle {
                id: grayBar

                anchors {
                    left: parent.left
                    leftMargin: 1
                    top: parent.top
                    topMargin: 1
                    bottom: parent.bottom
                    bottomMargin: 1
                }
                implicitWidth: greenBar.width
                Behavior on implicitWidth {
                    NumberAnimation { duration: grayBar.width > greenBar.width ? (Kirigami.Units.shortDuration / 2) : 1 }
                }
                color: "gray"
                radius: 1
                opacity: 0.5
                visible: greenBar.visible
            }

            Rectangle {
                id: greenBar

                anchors {
                    left: parent.left
                    leftMargin: 1
                    top: parent.top
                    topMargin: 1
                    bottom: parent.bottom
                    bottomMargin: 1
                }
                width: Math.max(0, Math.round(control.level * control.position * (parent.width - 2)))
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#33ca33" }
                    GradientStop { position: 1.0; color: "#339a33" }
                }
                radius: 1
                visible: meter.available && width > 0
            }
        }

        // The marks at the two ends and the middle, under the thumb's point
        // (the thumb's centre runs from 5 px to the width less 5 px)
        Repeater {
            model: 3
            Rectangle {
                required property int index
                x: Math.round(5 + index * (parent.width - 10) / 2)
                y: groove.y + groove.height + 5
                width: 1
                height: 3
                color: "#cfcfcf"
            }
        }
    }
}
