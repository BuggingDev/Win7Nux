/*
    SPDX-FileCopyrightText: 2014-2015 Harald Sitter <sitter@kde.org>
    SPDX-FileCopyrightText: 2026 BuggingDev (Win7Nux)

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// Win7Nux: one line of the volume flyout. The icon, then the name over the
// slider and the mute button: the pieces of a Windows 7 Volume Mixer column,
// laid out as a line the way Windows 11's flyout lists its sliders.

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.ksvg as KSvg
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.volume

Item {
    id: row

    // A sink, a stream-restore entry, or the flyout's AppVolume (every
    // stream of one application, also while it is silent)
    property QtObject pulseObject: null
    // What the level meter follows (an application's first live stream)
    property QtObject meterObject: pulseObject
    property string label
    // An icon name, or a window's icon
    property var iconName: ""
    property string fallbackIcon: "application-x-executable"
    property int iconSize: 24
    // Stream-restore entries have no level to show
    property bool levelMeter: true
    // The applet's "Raise maximum volume" (devices only)
    property bool raiseMaximum: false
    property real wheelStep: PulseAudio.NormalVolume / 20
    // The name is a button that opens a menu (the output devices)
    property bool menuButton: false

    signal menuRequested(Item anchorItem)
    signal sliderReleased()

    readonly property bool muted: pulseObject ? pulseObject.muted : false

    // Every line keeps its name and slider at the same distance from the
    // left, whatever the size of its icon
    readonly property int iconColumn: 32

    implicitWidth: 260
    implicitHeight: Math.max(iconSize, nameLine.height + controls.implicitHeight)

    function setVolume(v) {
        if (typeof pulseObject.setAppVolume === "function") {
            pulseObject.setAppVolume(v);
        } else {
            pulseObject.volume = v;
        }
    }
    function setMuted(m) {
        if (typeof pulseObject.setAppMuted === "function") {
            pulseObject.setAppMuted(m);
        } else {
            pulseObject.muted = m;
        }
    }

    Kirigami.Icon {
        id: icon

        anchors {
            left: parent.left
            leftMargin: Math.round((row.iconColumn - row.iconSize) / 2)
            verticalCenter: parent.verticalCenter
        }
        width: row.iconSize
        height: row.iconSize

        // An application that names no icon gets Windows 7's generic one
        source: row.iconName !== "" ? row.iconName : row.fallbackIcon
        fallback: row.fallbackIcon
        opacity: row.muted ? 0.5 : 1
    }

    Item {
        id: nameLine

        anchors {
            left: parent.left
            leftMargin: row.iconColumn + 8
            right: parent.right
            top: parent.top
        }
        height: nameText.implicitHeight

        // Windows 7's mixer: a flat button, framed under the pointer
        KSvg.FrameSvgItem {
            anchors.fill: nameButton
            imagePath: "widgets/button"
            prefix: nameButton.containsPress ? "toolbutton-pressed" : "toolbutton-hover"
            visible: nameButton.containsMouse
            z: -1
        }

        Text {
            id: nameText

            anchors {
                left: parent.left
                leftMargin: row.menuButton ? 3 : 0
                verticalCenter: parent.verticalCenter
            }
            // Ends where the slider does, short of the mute button
            width: Math.min(implicitWidth, parent.width - (row.menuButton ? arrow.width + 14 : 0) - 30)

            text: row.label
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: "black"
        }

        KSvg.SvgItem {
            id: arrow

            anchors {
                left: nameText.right
                leftMargin: 5
                verticalCenter: parent.verticalCenter
            }
            width: 6
            height: 4

            imagePath: Qt.resolvedUrl("svgs/control.svg")
            elementId: "dropdown"
            visible: row.menuButton
        }

        MouseArea {
            id: nameButton

            anchors {
                left: parent.left
                top: parent.top
                bottom: parent.bottom
            }
            width: nameText.width + nameText.anchors.leftMargin + (row.menuButton ? arrow.width + 10 : 0)

            visible: row.menuButton
            hoverEnabled: true
            onClicked: row.menuRequested(nameButton)
        }
    }

    RowLayout {
        id: controls

        anchors {
            left: nameLine.left
            right: parent.right
            top: nameLine.bottom
        }
        spacing: 2

        Win7NuxHSlider {
            id: slider

            Layout.fillWidth: true

            from: PulseAudio.MinimalVolume
            to: row.raiseMaximum || (row.pulseObject && row.pulseObject.volume >= PulseAudio.NormalVolume * 1.01)
                ? PulseAudio.MaximalVolume : PulseAudio.NormalVolume
            stepSize: PulseAudio.NormalVolume / 100.0
            wheelStep: row.wheelStep
            // "to" first, so that a new maximum moves the thumb too
            value: to, (row.pulseObject ? row.pulseObject.volume : 0)
            enabled: row.pulseObject ? row.pulseObject.volumeWritable !== false : false
            muted: row.muted
            volumeObject: row.levelMeter ? row.meterObject : null

            onMoved: {
                row.setVolume(value);
                if (row.muted) {
                    row.setMuted(false);
                }
            }
            onPressedChanged: {
                if (!pressed) {
                    // Back to what PulseAudio has, in case it refused the last step
                    value = Qt.binding(() => row.pulseObject ? row.pulseObject.volume : 0);
                    row.sliderReleased();
                }
            }
        }

        MouseArea {
            id: muteButton

            Layout.preferredWidth: 26
            Layout.preferredHeight: 20
            Layout.alignment: Qt.AlignVCenter

            enabled: row.pulseObject !== null
            hoverEnabled: true
            onClicked: row.setMuted(!row.muted)

            KSvg.FrameSvgItem {
                anchors.fill: parent
                imagePath: "widgets/button"
                prefix: muteButton.containsPress ? "toolbutton-pressed" : "toolbutton-hover"
                opacity: muteButton.containsMouse ? 1 : 0
                visible: opacity > 0
                Behavior on opacity {
                    NumberAnimation { duration: 250 }
                }
            }

            KSvg.SvgItem {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: muteButton.containsPress ? 1 : 0
                width: Kirigami.Units.iconSizes.small - (row.muted ? 2 : 0)
                height: Kirigami.Units.iconSizes.small

                imagePath: Qt.resolvedUrl("svgs/control.svg")
                elementId: row.muted ? "unmute" : "mute"
            }

            // Windows 7: "Mute Speakers", "Unmute System Sounds"
            PlasmaCore.ToolTipArea {
                anchors.fill: parent
                mainText: row.muted ? i18n("Unmute %1", row.label) : i18n("Mute %1", row.label)
            }
        }
    }
}
