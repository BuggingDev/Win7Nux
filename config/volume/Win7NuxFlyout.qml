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
// The flyout is the mixer: no "Mixer" link, and the tray draws no footer under
// it (win7nuxNoFooter, read by the tray as patched by lib/build-atp.sh).
//
// Applications are listed as in Windows' mixer: an application that has played
// sound stays listed while it runs, silent or not. PipeWire keeps a stream
// only while it plays, and pipewire-pulse's stream-restore list holds only the
// event sounds (WirePlumber keeps the rest to itself), so the flyout remembers
// every application it has seen play (name, icon, the names it goes by,
// volume, mute) in ~/.config/win7nux-volumerc, and lists a remembered one for
// as long as Plasma's task manager shows a window of it. One row per
// application: its live streams, its remembered entry and its windows are
// joined by any name they share (application name, id, binary, flatpak id,
// desktop id, process id), so Firefox/firefox/org.mozilla.firefox or Steam,
// steamwebhelper and com.valvesoftware.Steam are one row. A volume or mute set
// while an application is silent is kept and given to its next stream.
//
// It replaces the applet's fullRepresentation (main.qml), and uses only the
// applet's svgs/control.svg; everything else comes from plasma-pa and the
// task manager.

import QtCore
import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PC3
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasmoid
import org.kde.plasma.private.volume
import org.kde.taskmanager as TaskManager

Item {
    id: flyout
    readonly property bool turkish: Qt.locale().name.startsWith("tr")

    // Read by AeroThemePlasma's tray to size its popup
    property int flyoutIntendedWidth: 290
    // The tray (as Win7Nux patches it) draws neither its footer link nor its
    // pin under this flyout
    readonly property bool win7nuxNoFooter: true
    // About six applications show at once; more scroll
    readonly property int maximumListHeight: 6 * 38

    implicitWidth: flyoutIntendedWidth
    implicitHeight: content.implicitHeight + content.anchors.topMargin + content.anchors.bottomMargin

    // ---- Applications: live streams, remembered applications, windows ----

    // Rows of the Applications list: { key, label, icon, streams }
    property var rows: []
    // What the flyout remembers: key -> { aliases, name, icon, volume, muted,
    // pending (set while silent, for the next stream), seen }
    property var memory: ({})
    property int memoryRevision: 0

    Settings {
        id: store
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/win7nux-volumerc"
        category: "Applications"
        property string remembered: "{}"
    }

    Component.onCompleted: {
        try {
            memory = JSON.parse(store.remembered) || {};
        } catch (e) {
            memory = {};
        }
        scheduleRebuild();
    }

    // Apply changes to PulseAudio and the visible controls immediately. Only
    // serialize the settings once the drag or burst of wheel events ends.
    property bool memoryDirty: false
    Timer {
        id: saveTimer
        interval: 250
        onTriggered: flyout.flushMemory()
    }
    function queueSave() {
        memoryDirty = true;
        if (!pressedSliders) {
            saveTimer.restart();
        }
    }
    onVisibleChanged: if (!visible) flushMemory()
    Component.onDestruction: flushMemory()

    function flushMemory() {
        if (!memoryDirty) {
            return;
        }
        memoryDirty = false;
        const keys = Object.keys(memory);
        if (keys.length > 64) {
            keys.sort((a, b) => (memory[b].seen || 0) - (memory[a].seen || 0));
            for (const k of keys.slice(64)) {
                delete memory[k];
            }
        }
        store.remembered = JSON.stringify(memory);
        store.sync();
    }

    // Names that say nothing about which application it is
    readonly property var genericNames: ["", "python", "python3", "sh", "bash", "java", "node", "electron",
        "wine", "wine64", "wine-preloader", "wine64-preloader", "wineserver", "qml", "qml6", "bwrap",
        "pipewire", "pw-play", "pw-cat", "paplay", "pacat", "aplay", "gst-launch-1.0", "mono", "plasmashell", "unknown"]
    // Helpers that play for an application of another name
    readonly property var helperNames: ({
        "steamwebhelper": "steam", "steam-runtime": "steam", "chrome": "google-chrome",
        "chromium-browser": "chromium", "code-oss": "code", "spotify-launcher": "spotify"
    })

    function normName(value) {
        let s = String(value || "").trim().toLowerCase();
        s = s.replace(/^.*[\/:]/, "").replace(/\.desktop$/, "");
        const parts = s.split(".");
        if (parts.length >= 3) {   // org.mozilla.firefox, com.valvesoftware.Steam
            s = parts[parts.length - 1];
        }
        s = s.replace(/^\./, "").replace(/(-wrapped|-bin|-esr|-nightly|-beta)$/, "");
        if (helperNames[s]) {
            s = helperNames[s];
        }
        return genericNames.indexOf(s) >= 0 ? "" : s;
    }
    function addName(list, value) {
        const n = normName(value);
        if (n && list.indexOf(n) < 0) {
            list.push(n);
        }
    }

    function streamProps(s) {
        return s.client && s.client.properties ? s.client.properties : {};
    }
    function streamNames(s) {
        const p = streamProps(s), names = [];
        for (const key of ["application.name", "application.id", "application.process.binary",
                           "pipewire.access.portal.app_id", "application.icon_name"]) {
            addName(names, p[key]);
        }
        if (s.client) {
            addName(names, s.client.name);
        }
        return names;
    }
    function windowNames(w) {
        const names = [];
        addName(names, w.appId);
        addName(names, w.appName);
        addName(names, w.launcherUrl ? w.launcherUrl.toString() : "");
        return names;
    }

    // The stream's icon, else what its client says about the application
    function streamIcon(s) {
        if (s.iconName) {
            return s.iconName;
        }
        const p = streamProps(s);
        for (const key of ["application.icon_name", "application.id", "application.process.binary"]) {
            if (p[key] && normName(p[key])) {
                return String(p[key]).toLowerCase();
            }
        }
        return "";
    }
    function streamLabel(s) {
        if (s.client && s.client.name && s.client.name !== "pipewire-media-session") {
            return s.client.name;
        }
        return s.name || (turkish ? "Bilinmeyen uygulama" : i18n("Unknown application"));
    }

    function scheduleRebuild() {
        pendingRebuild = true;
        if (!pressedSliders) {
            Qt.callLater(flyout.rebuild);
        }
    }

    // Sliders held down. The list is not rebuilt meanwhile: a row added or
    // removed under the pointer would move the lines, so that the drag or the
    // next click would land on another line (another stream).
    property int pressedSliders: 0
    onPressedSlidersChanged: {
        if (pressedSliders > 0) {
            saveTimer.stop();
        } else {
            if (pendingRebuild) scheduleRebuild();
            if (memoryDirty) saveTimer.restart();
        }
    }
    property bool pendingRebuild: false
    function notePress(pressed) {
        pressedSliders = Math.max(0, pressedSliders + (pressed ? 1 : -1));
    }

    // Event sounds (media.role "event", "alert", "notification": notification
    // sounds, and libcanberra's click
    // sound the flyout itself plays when a slider is let go) are Windows 7's
    // System Sounds, which has its own line; as lines of their own they came
    // and went within a second and moved every line under the pointer
    function isEventSound(s) {
        const p = s.stream && s.stream.properties ? s.stream.properties : {};
        const c = streamProps(s);
        const role = String(p["media.role"] || c["media.role"] || "").toLowerCase();
        return ["event", "alert", "notification"].indexOf(role) >= 0;
    }

    function rebuild() {
        if (pressedSliders > 0) {
            pendingRebuild = true;
            return;
        }
        pendingRebuild = false;
        const items = [];
        for (let i = 0; i < windowItems.count; i++) {
            const w = windowItems.objectAt(i);
            if (w && w.isWindow) {
                const aliases = windowNames(w);
                const names = aliases.slice();
                if (w.pid > 0) {
                    names.push("pid:" + w.pid);
                }
                items.push({ kind: "w", w, names, aliases });
            }
        }
        for (let i = 0; i < streamItems.count; i++) {
            const s = streamItems.objectAt(i);
            if (s) s.primaryKey = "";
            if (s && s.stream && !isEventSound(s)) {
                const aliases = streamNames(s);
                const names = aliases.slice();
                const pid = streamProps(s)["application.process.id"];
                if (pid) {
                    names.push("pid:" + pid);
                }
                if (names.length === 0) {
                    names.push("stream:" + s.stream.index);
                }
                items.push({ kind: "s", s, names, aliases });
            }
        }
        for (const key in memory) {
            items.push({ kind: "m", key: key, names: (memory[key].aliases || []).slice() });
        }

        // Join everything that shares a name
        const parent = items.map((_, i) => i);
        const find = i => parent[i] === i ? i : (parent[i] = find(parent[i]));
        const owner = {};
        items.forEach((it, i) => it.names.forEach(n => {
            if (n in owner) {
                parent[find(i)] = find(owner[n]);
            } else {
                owner[n] = i;
            }
        }));
        const groups = {};
        items.forEach((it, i) => {
            const g = find(i);
            (groups[g] = groups[g] || { w: [], s: [], m: [] })[it.kind].push(it);
        });

        let changed = false;
        const now = Date.now();
        const result = [];
        for (const g in groups) {
            const grp = groups[g];
            if (grp.s.length === 0 && !(grp.m.length > 0 && grp.w.length > 0)) {
                continue;   // never played, or remembered but not running
            }
            // One remembered entry per application
            let key = grp.m.length ? grp.m[0].key : "";
            for (const extra of grp.m.slice(1)) {
                const e = memory[extra.key];
                memory[key].aliases = (memory[key].aliases || []).concat(e.aliases || []);
                delete memory[extra.key];
                changed = true;
            }
            const live = grp.s.map(it => it.s);
            if (!key) {
                key = grp.s.find(it => it.aliases.length)?.aliases[0] || "";
            }
            if (key && live.length) {
                const e = memory[key] = memory[key] || { aliases: [] };
                const aliases = e.aliases.slice();
                // PIDs and stream indices are temporary, never save them.
                for (const it of grp.s.concat(grp.w)) {
                    for (const n of it.aliases) {
                        if (!aliases.includes(n)) aliases.push(n);
                    }
                }
                const name = grp.w.length && grp.w[0].w.appName ? grp.w[0].w.appName : streamLabel(live[0]);
                const icon = streamIcon(live[0]) || e.icon || "";
                if (e.pending) {
                    // Set while silent: the new stream gets it
                    for (const s of live) {
                        s.stream.volume = e.volume;
                        s.stream.muted = e.muted;
                    }
                    delete e.pending;
                    changed = true;
                } else if (e.volume !== live[0].stream.volume || e.muted !== live[0].stream.muted) {
                    e.volume = live[0].stream.volume;
                    e.muted = live[0].stream.muted;
                    changed = true;
                }
                if (aliases.length !== e.aliases.length || e.name !== name || e.icon !== icon
                    || now - (e.seen || 0) > 60000) {
                    e.aliases = aliases;
                    e.name = name;
                    e.icon = icon;
                    e.seen = now;
                    changed = true;
                }
                live[0].primaryKey = key;
            }
            const e = key ? memory[key] : null;
            result.push({
                key: key || ("stream:" + live[0].stream.index),
                label: grp.w.length && grp.w[0].w.appName ? grp.w[0].w.appName
                     : e && e.name ? e.name : streamLabel(live[0]),
                icon: grp.w.length && grp.w[0].w.icon ? grp.w[0].w.icon
                    : live.length && streamIcon(live[0]) ? streamIcon(live[0]) : e && e.icon ? e.icon : "",
                streams: live.map(s => s.stream)
            });
        }
        if (changed) {
            memoryRevision++;
            queueSave();
        }
        result.sort((a, b) => a.label.localeCompare(b.label));
        // Keep delegates alive for unchanged rows, but replace a disconnected
        // stream even if the audio server reused its numeric index.
        if (result.length !== rows.length || result.some((r, i) => {
            const old = rows[i];
            return old.key !== r.key || old.label !== r.label || old.streams.length !== r.streams.length
                || r.streams.some((stream, j) => stream !== old.streams[j]);
        })) {
            rows = result;
        }
    }

    function rememberedVolume(key, revision) {
        return memory[key] && memory[key].volume !== undefined ? memory[key].volume : PulseAudio.NormalVolume;
    }
    function rememberedMuted(key, revision) {
        return memory[key] ? memory[key].muted === true : false;
    }
    function remember(key, change, silent) {
        if (!key || key.startsWith("stream:")) {
            return;
        }
        const e = memory[key] = memory[key] || { aliases: [] };
        if (!silent && Object.keys(change).every(k => e[k] === change[k])) {
            return;
        }
        Object.assign(e, change);
        if (silent) {
            e.pending = true;
            memoryRevision++;
        }
        queueSave();
    }

    // One application: all its live streams, or its remembered volume while silent
    component AppVolume: QtObject {
        property var streams: []
        property string key
        readonly property real volume: streams.length > 0 ? streams[0].volume
            : flyout.rememberedVolume(key, flyout.memoryRevision)
        readonly property bool muted: streams.length > 0 ? streams[0].muted
            : flyout.rememberedMuted(key, flyout.memoryRevision)

        function setAppVolume(v) {
            for (const s of streams) {
                s.volume = v;
            }
            flyout.remember(key, { volume: v }, streams.length === 0);
        }
        function setAppMuted(m) {
            for (const s of streams) {
                s.muted = m;
            }
            flyout.remember(key, { muted: m }, streams.length === 0);
        }
    }

    // Windows, as the taskbar knows them (events only, no polling)
    TaskManager.TasksModel {
        id: tasksModel
        groupMode: TaskManager.TasksModel.GroupDisabled
        filterByVirtualDesktop: false
        filterByScreen: false
        filterByActivity: false
        filterMinimized: false
        filterHidden: false
    }
    Instantiator {
        id: windowItems
        model: tasksModel
        delegate: QtObject {
            required property var model
            readonly property bool isWindow: model.IsWindow === true
            readonly property string appId: model.AppId || ""
            readonly property string appName: model.AppName || ""
            readonly property int pid: model.AppPid || 0
            readonly property var icon: model.decoration
            readonly property var launcherUrl: model.LauncherUrlWithoutIcon
            onAppIdChanged: flyout.scheduleRebuild()
            onAppNameChanged: flyout.scheduleRebuild()
            onPidChanged: flyout.scheduleRebuild()
            onLauncherUrlChanged: flyout.scheduleRebuild()
            onIsWindowChanged: flyout.scheduleRebuild()
        }
        onObjectAdded: flyout.scheduleRebuild()
        onObjectRemoved: flyout.scheduleRebuild()
    }

    // Streams playing now
    SinkInputModel {
        id: streamModel
    }
    PulseObjectFilterModel {
        id: appStreams
        filters: [ { role: "VirtualStream", value: false } ]
        sourceModel: streamModel
    }
    Instantiator {
        id: streamItems
        model: appStreams
        delegate: QtObject {
            required property var model
            readonly property QtObject stream: model.PulseObject
            readonly property QtObject client: model.Client
            readonly property string name: model.Name || ""
            readonly property string iconName: model.IconName || ""
            readonly property real volume: stream ? stream.volume : 0
            readonly property bool muted: stream ? stream.muted : false
            // Only the first live stream sets the remembered level. A level
            // change doesn't alter the grouping or order of the rows.
            property string primaryKey: ""
            onStreamChanged: {
                primaryKey = "";
                flyout.scheduleRebuild();
            }
            onClientChanged: flyout.scheduleRebuild()
            onNameChanged: flyout.scheduleRebuild()
            onIconNameChanged: flyout.scheduleRebuild()
            onVolumeChanged: if (stream && primaryKey) flyout.remember(primaryKey, { volume }, false)
            onMutedChanged: if (stream && primaryKey) flyout.remember(primaryKey, { muted }, false)
        }
        onObjectAdded: flyout.scheduleRebuild()
        onObjectRemoved: flyout.scheduleRebuild()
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
    readonly property int applicationCount: rows.length + systemSounds.count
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
            topMargin: 4
            bottomMargin: 4
        }
        spacing: 0

        Heading {
            Layout.fillWidth: true
            text: flyout.turkish ? "Aygıt" : i18n("Device")
        }

        Win7NuxMixerRow {
            Layout.fillWidth: true
            Layout.topMargin: 2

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
            onSliderPressedChanged: flyout.notePress(sliderPressed)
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
            text: flyout.turkish ? "Ses çıkış aygıtı yok" : i18n("No audio output device")
            color: "#5a6779"
            wrapMode: Text.WordWrap
        }

        Heading {
            Layout.fillWidth: true
            Layout.topMargin: 5
            visible: flyout.applicationCount > 0
            text: flyout.turkish ? "Uygulamalar" : i18n("Applications")
        }

        Flickable {
            id: applications

            Layout.fillWidth: true
            Layout.topMargin: 2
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
                spacing: 1

                // Room for the level bubble over the first line's thumb
                // (see Win7NuxHSlider): the Flickable clips its content, so
                // without this the bubble over the first line is cut at the
                // heading
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 14
                }

                // Windows 7's mixer lists System Sounds first
                Repeater {
                    model: systemSounds
                    delegate: Win7NuxMixerRow {
                        required property var model

                        Layout.fillWidth: true
                        pulseObject: model.PulseObject
                        label: flyout.turkish ? "Sistem Sesleri" : i18n("System Sounds")
                        iconName: "preferences-desktop-sound"
                        fallbackIcon: "audio-volume-high"
                        levelMeter: false
                        wheelStep: flyout.wheelStep
                        onSliderPressedChanged: flyout.notePress(sliderPressed)
                        Component.onDestruction: if (sliderPressed) flyout.notePress(false)
                    }
                }

                Repeater {
                    model: flyout.rows
                    delegate: Win7NuxMixerRow {
                        id: appRow
                        required property var modelData

                        Layout.fillWidth: true
                        pulseObject: AppVolume {
                            streams: appRow.modelData.streams
                            key: appRow.modelData.key
                        }
                        meterObject: modelData.streams.length > 0 ? modelData.streams[0] : null
                        label: modelData.label
                        iconName: modelData.icon
                        wheelStep: flyout.wheelStep
                        onSliderPressedChanged: flyout.notePress(sliderPressed)
                        Component.onDestruction: if (sliderPressed) flyout.notePress(false)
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
