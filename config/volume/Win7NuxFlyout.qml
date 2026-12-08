/*
    SPDX-FileCopyrightText: 2014-2015 Harald Sitter <sitter@kde.org>
    SPDX-FileCopyrightText: 2026 BuggingDev (Win7Nux)

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// Win7Nux: the volume flyout of AeroThemePlasma's Sound Mixer, laid out like
// Windows 11's volume mixer (the output device, then every application with
// its own slider) and drawn like Windows 7: its slider thumb, level meter and
// mute buttons, and the headings and names of Windows 7's Volume Mixer
// ("Device", "Applications", "System Sounds", "Mute Speakers").
//
// No microphone controls: Windows 7 has none in its flyout or its mixer.
//
// It replaces the applet's fullRepresentation (main.qml), and uses only the
// applet's svgs/control.svg, its MixerWindow.qml (the "Mixer" link) and its
// mixerWindow property; everything else comes from plasma-pa.

import QtQuick
import QtQuick.Layouts
import QtQuick.Window

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PC3
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasmoid
import org.kde.plasma.private.volume

Item {
    id: flyout

    // Read by AeroThemePlasma's tray to size its popup
    property int flyoutIntendedWidth: 300
    // About six applications show at once; more scroll
    readonly property int maximumListHeight: 6 * 47

    implicitWidth: flyoutIntendedWidth
    implicitHeight: content.implicitHeight + content.anchors.topMargin + content.anchors.bottomMargin

    // The tray's footer link (the applet's title, "Mixer") calls this: the
    // Windows 7 Volume Mixer window, opened as the applet itself opens it
    function overrideFunction() {
        if (!main.mixerWindow) {
            main.mixerWindow = Qt.createQmlObject("MixerWindow {}", main);
            main.mixerWindow.visible = true;
        } else {
            main.mixerWindow.visibility = Window.AutomaticVisibility;
        }
        main.mixerWindow.raise();
        main.mixerWindow.requestActivate();
    }

    GlobalConfig {
        id: volumeConfig
    }

    VolumeFeedback {
        id: feedback
    }

    // Output devices, as the applet lists them
    SinkModel {
        id: sinkModel
    }
    PulseObjectFilterModel {
        id: outputs
        filterOutInactiveDevices: true
        filterVirtualDevices: !Plasmoid.configuration.showVirtualDevices
        sourceModel: sinkModel
    }

    // Applications playing sound
    SinkInputModel {
        id: streamModel
    }
    PulseObjectFilterModel {
        id: appStreams
        filters: [ { role: "VirtualStream", value: false } ]
        sourceModel: streamModel
    }

    // Event sounds, Windows 7's "System Sounds" (Plasma's "Notification Sounds")
    StreamRestoreModel {
        id: restoreModel
    }
    PulseObjectFilterModel {
        id: systemSounds
        filters: [ { role: "Name", value: "sink-input-by-media-role:event" } ]
        sourceModel: restoreModel
    }

    // The default output, unless it is PulseAudio's placeholder for none
    readonly property QtObject sink: PreferredDevice.sink && PreferredDevice.sink.name !== "auto_null"
        ? PreferredDevice.sink : null
    readonly property int applicationCount: appStreams.count + systemSounds.count
    readonly property real wheelStep: PulseAudio.NormalVolume / 100.0 * volumeConfig.volumeStep

    // With one device, its port ("Speakers", "Headphones"), as Windows 7 names
    // it; with several, names that tell them apart
    function deviceLabel(device) {
        if (!device) {
            return "";
        }
        if (outputs.count <= 1 && device.ports && device.activePortIndex >= 0
            && device.activePortIndex < device.ports.length) {
            const port = device.ports[device.activePortIndex];
            if (port && port.description) {
                return port.description;
            }
        }
        const nick = device.pulseProperties ? device.pulseProperties["node.nick"] : "";
        if (nick) {
            return nick;
        }
        return device.description ? device.description : device.name;
    }

    function deviceIcon(device) {
        if (device && device.ports && device.activePortIndex >= 0
            && device.activePortIndex < device.ports.length) {
            const port = device.ports[device.activePortIndex];
            if (port && /head(phone|set)/i.test(port.name + " " + port.description)) {
                return "audio-headphones";
            }
        }
        return "audio-speakers";
    }

    // The stream's icon, else what its client says about the application
    // (empty: the row shows Windows 7's generic application icon)
    function streamIcon(model) {
        if (model.IconName) {
            return model.IconName;
        }
        const props = model.Client ? model.Client.properties : null;
        if (props) {
            for (const key of ["application.icon_name", "application.id", "application.process.binary"]) {
                if (props[key]) {
                    return String(props[key]).toLowerCase();
                }
            }
        }
        return "";
    }

    function streamLabel(model) {
        if (model.Client && model.Client.name && model.Client.name !== "pipewire-media-session") {
            return model.Client.name;
        }
        return model.Name ? model.Name : i18n("Unknown application");
    }

    // Windows 7's list group heading: blue text, then a rule to the edge
    component Heading: Item {
        property alias text: headingText.text

        implicitHeight: headingText.implicitHeight + 2

        Text {
            id: headingText
            anchors {
                left: parent.left
                verticalCenter: parent.verticalCenter
            }
            color: "#1e3287"
            textFormat: Text.PlainText
        }
        Rectangle {
            anchors {
                left: headingText.right
                leftMargin: 7
                right: parent.right
                verticalCenter: headingText.verticalCenter
                verticalCenterOffset: 1
            }
            height: 1
            color: "#e2e2e2"
        }
    }

    ColumnLayout {
        id: content

        anchors {
            fill: parent
            leftMargin: 10
            rightMargin: 6
            topMargin: 6
            bottomMargin: 4
        }
        spacing: 0

        Heading {
            Layout.fillWidth: true
            text: i18n("Device")
        }

        Win7NuxMixerRow {
            Layout.fillWidth: true
            Layout.topMargin: 4

            visible: flyout.sink !== null
            pulseObject: flyout.sink
            label: flyout.deviceLabel(flyout.sink)
            iconName: flyout.deviceIcon(flyout.sink)
            fallbackIcon: "audio-speakers"
            iconSize: 32
            raiseMaximum: volumeConfig.raiseMaximumVolume
            wheelStep: flyout.wheelStep
            menuButton: outputs.count > 1

            onMenuRequested: anchorItem => {
                deviceMenu.visualParent = anchorItem;
                deviceMenu.openRelative();
            }
            onSliderReleased: {
                if (volumeConfig.audioFeedback && flyout.sink) {
                    feedback.play(flyout.sink.index);
                }
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            visible: flyout.sink === null
            text: i18n("No audio output device")
            color: "#5a6779"
            wrapMode: Text.WordWrap
        }

        Heading {
            Layout.fillWidth: true
            Layout.topMargin: 8
            visible: flyout.applicationCount > 0
            text: i18n("Applications")
        }

        Flickable {
            id: applications

            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.preferredHeight: Math.min(applicationColumn.implicitHeight, flyout.maximumListHeight)

            visible: flyout.applicationCount > 0
            contentHeight: applicationColumn.implicitHeight
            clip: true
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds

            PC3.ScrollBar.vertical: PC3.ScrollBar {
                visible: applications.interactive
            }

            ColumnLayout {
                id: applicationColumn

                width: applications.width - (applications.interactive ? 14 : 0)
                spacing: 2

                // Windows 7's mixer lists System Sounds first
                Repeater {
                    model: systemSounds
                    delegate: Win7NuxMixerRow {
                        required property var model

                        Layout.fillWidth: true
                        pulseObject: model.PulseObject
                        label: i18n("System Sounds")
                        iconName: "preferences-desktop-sound"
                        fallbackIcon: "audio-volume-high"
                        levelMeter: false
                        wheelStep: flyout.wheelStep
                    }
                }

                Repeater {
                    model: appStreams
                    delegate: Win7NuxMixerRow {
                        required property var model

                        Layout.fillWidth: true
                        pulseObject: model.PulseObject
                        label: flyout.streamLabel(model)
                        iconName: flyout.streamIcon(model)
                        wheelStep: flyout.wheelStep
                    }
                }
            }
        }
    }

    // The output devices; the checked one is the default
    PlasmaExtras.Menu {
        id: deviceMenu
        placement: PlasmaExtras.Menu.BottomPosedLeftAlignedPopup
    }

    Instantiator {
        model: outputs
        delegate: PlasmaExtras.MenuItem {
            required property var model

            text: model.Description
            checkable: true
            checked: model.PulseObject.default
            onClicked: model.PulseObject.default = true
        }
        onObjectAdded: (index, object) => deviceMenu.addMenuItem(object)
        onObjectRemoved: (index, object) => deviceMenu.removeMenuItem(object)
    }
}
