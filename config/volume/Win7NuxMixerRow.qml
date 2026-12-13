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

    // While true the flyout keeps its list of lines as it is
    readonly property bool sliderPressed: slider.pressed

    readonly property bool muted: pulseObject ? pulseObject.muted : false
    readonly property string muteTip: Qt.locale().name.startsWith("tr")
        ? (muted ? "%1 sesini aç" : "%1 sesini kapat").arg(label)
        : (muted ? i18n("Unmute %1", label) : i18n("Mute %1", label))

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

    // The icon mutes too (as in Windows 11's flyout), over the whole height
    // of the line and up to where the slider's area starts
    MouseArea {
        id: iconButton

        x: 0
        y: 0
        width: row.iconColumn + 2
        height: row.height

        enabled: row.pulseObject !== null
        onClicked: row.setMuted(!row.muted)

        PlasmaCore.ToolTipArea {
            anchors.fill: parent
            mainText: row.muteTip
        }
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
        // Over the slider, which takes the whole line: the device name button stays clickable
        z: 2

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

    // The layout of the line under the name: the slider's place, then the
    // mute button's. The controls themselves are larger than what they draw
    // (below), so that they are easy to hit.
    RowLayout {
        id: controls

        anchors {
            left: nameLine.left
            right: parent.right
            top: nameLine.bottom
        }
        spacing: 2

        Item {
            id: sliderSlot
            Layout.fillWidth: true
            implicitHeight: 20
        }
        Item {
            id: muteSlot
            Layout.preferredWidth: 26
            Layout.preferredHeight: 20
            Layout.alignment: Qt.AlignVCenter
        }
    }

    // The mouse wheel anywhere on the line changes its volume
    WheelHandler {
        acceptedButtons: Qt.NoButton
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        enabled: slider.enabled
        onWheel: wheel => slider.wheelStepBy(wheel)
    }

    // Takes the whole height of the line and a few pixels past both ends of
    // the groove; its paddings keep the groove and thumb where the slot is
    Win7NuxHSlider {
        id: slider

        readonly property int grab: 6

        x: controls.x + sliderSlot.x - grab
        y: 0
        width: sliderSlot.width + 2 * grab
        height: row.height
        leftPadding: 1 + grab
        rightPadding: 1 + grab
        topPadding: controls.y + sliderSlot.y
        bottomPadding: Math.max(0, row.height - topPadding - sliderSlot.height)
        ownWheel: false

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

    // The mute button: drawn the size of its slot, clickable over the whole
    // height of the line and 32 px wide, centred on the icon
    MouseArea {
        id: muteButton

        x: controls.x + muteSlot.x + Math.round((muteSlot.width - width) / 2)
        y: 0
        width: 32
        height: row.height

        enabled: row.pulseObject !== null
        hoverEnabled: true
        onClicked: row.setMuted(!row.muted)

        Item {
            id: muteArt
            x: controls.x + muteSlot.x - muteButton.x
            y: controls.y + muteSlot.y
            width: muteSlot.width
            height: muteSlot.height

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
        }

        // Windows 7: "Mute Speakers", "Unmute System Sounds"
        PlasmaCore.ToolTipArea {
            anchors.fill: parent
            mainText: row.muteTip
        }
    }
}
