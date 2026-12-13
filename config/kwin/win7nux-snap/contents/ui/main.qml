// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kwin as WM
import "layouts.js" as Snap

Window {
    id: picker
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "#eff6fc"
    width: 530
    height: body.implicitHeight + 28
    readonly property bool turkish: Qt.locale().name.startsWith("tr")
    property var candidates: []
    property var groups: []
    property var available: []
    property var area
    property var output
    property var pending: []
    property var selected: []
    readonly property bool assisting: pending.length > 0
    readonly property var remaining: candidates.filter(w => !selected.includes(w))

    function begin(layout) {
        const zones = chosen(layout)
        if (!zones.length || !candidates.length || !Snap.fits(candidates, [zones[0]], area)) return
        if (zones.length === 1) { arrange(candidates, zones); return }
        if (candidates.length < zones.length) return
        // Stage the first placement. Escape leaves all original geometries intact.
        selected = [candidates[0]]
        pending = zones
        divider.value = zones[0][2]
        body.forceActiveFocus()
    }

    function choose(w) {
        if (!pending.length || !remaining.includes(w)) return
        const next = selected.concat([w])
        if (!Snap.fits(next, pending.slice(0, next.length), area)) return
        if (next.length === pending.length) {
            arrange(next, pending)
            selected = []
            pending = []
        } else selected = next
    }

    function restoreActive() {
        const active = WM.Workspace.activeWindow
        const group = groups.find(g => g.members.includes(active) &&
            g.members.every(w => eligible(w) && w.output === active.output))
        if (!group) { toggle(); return }
        output = active.output
        area = WM.Workspace.clientArea(WM.Workspace.PlacementArea, output, WM.Workspace.currentDesktop)
        if (!Snap.fits(group.members, group.layout, area)) { toggle(); return }
        arrange(group.members, group.layout)
        WM.Workspace.activeWindow = active
    }

    function resizeGroup(w, before) {
        const group = groups.find(g => g.members.includes(w))
        if (!group || !group.members.every(m => m && m.output === w.output && eligible(m))) return
        const bounds = WM.Workspace.clientArea(WM.Workspace.PlacementArea, w.output, WM.Workspace.currentDesktop)
        const zone = group.layout[group.members.indexOf(w)]
        const after = w.frameGeometry
        const edges = r => [r.x, r.y, r.x + r.width, r.y + r.height]
        const old = edges(before), now = edges(after)
        let next = group.layout
        for (let i = 0; i < 4; ++i) {
            if (Math.abs(old[i] - now[i]) < 1) continue
            const edge = i % 2 ? (now[i] - bounds.y) / bounds.height : (now[i] - bounds.x) / bounds.width
            next = Snap.divided(next, i % 2, zone[i], edge)
        }
        if (next === group.layout) return
        if (!Snap.fits(group.members, next, bounds)) next = group.layout
        group.members.forEach((member, i) => {
            const r = Snap.rect(bounds, next[i])
            member.frameGeometry = Qt.rect(r.x, r.y, r.width, r.height)
        })
        groups = Snap.remember(groups, group.members, next)
    }

    Instantiator {
        model: picker.groups.reduce((list, g) => list.concat(g.members), [])
        delegate: Connections {
            required property var modelData
            property var before
            target: modelData
            function onInteractiveMoveResizeStarted() {
                before = target.resize ? target.frameGeometry : undefined
            }
            function onInteractiveMoveResizeFinished() {
                if (before) picker.resizeGroup(target, before)
                before = undefined
            }
        }
    }

    function eligible(w) {
        return Snap.eligible(w, WM.Workspace.currentDesktop, WM.Workspace.currentActivity)
    }

    function chosen(layout) {
        if (!mode.currentIndex) return layout
        const zone = layout[mode.currentIndex - 1]
        return zone ? [zone] : []
    }

    function toggle() {
        if (visible) { hide(); return }
        pending = []
        selected = []
        output = WM.Workspace.activeScreen
        area = WM.Workspace.clientArea(WM.Workspace.PlacementArea, output, WM.Workspace.currentDesktop)
        candidates = Array.from(WM.Workspace.stackingOrder).filter(w =>
            eligible(w) && !w.minimized && w.output === output).reverse()
        mode.currentIndex = candidates.length === 1 ? 1 : 0
        available = groups.filter(g => g.members.every(w => eligible(w) && w.output === output))
        x = Math.round(area.x + (area.width - width) / 2)
        y = Math.round(area.y + (area.height - height) / 2)
        show()
        requestActivate()
        body.forceActiveFocus()
    }

    function arrange(windows, layout) {
        if (!layout.length) return
        const members = windows.slice(0, layout.length)
        if (!members.every(w => eligible(w) && w.output === output)) { hide(); return }
        const bounds = WM.Workspace.clientArea(WM.Workspace.PlacementArea, output, WM.Workspace.currentDesktop)
        if (!Snap.fits(members, layout, bounds)) return
        hide()
        for (let i = members.length - 1; i >= 0; i--) {
            const w = members[i]
            const r = Snap.rect(bounds, layout[i])
            w.minimized = false
            if (w.tile && typeof w.tile.unmanage === "function") w.tile.unmanage(w)
            if (w.maximizeMode !== 0) w.setMaximize(false, false)
            w.frameGeometry = Qt.rect(r.x, r.y, r.width, r.height)
            WM.Workspace.activeWindow = w
        }
        if (members.length > 1) groups = Snap.remember(groups, members, layout)
    }

    WM.ShortcutHandler {
        name: "Win7Nux Snap Layouts"
        text: "Snap layouts and groups"
        sequence: "Meta+Z"
        onActivated: picker.toggle()
    }
    WM.ShortcutHandler {
        name: "Win7Nux Restore Group"
        text: "Restore window group"
        sequence: ""
        onActivated: picker.restoreActive()
    }
    Connections {
        target: WM.Workspace
        function onWindowRemoved(w) {
            if (picker.assisting && picker.candidates.includes(w)) picker.hide()
            picker.groups = picker.groups.filter(g => !g.members.includes(w))
            picker.available = picker.available.filter(g => !g.members.includes(w))
            picker.candidates = picker.candidates.filter(item => item !== w)
        }
        function onCurrentDesktopChanged() { picker.hide() }
    }
    onActiveChanged: if (!active) hide()
    onVisibleChanged: if (!visible) { pending = []; selected = []; candidates = []; available = [] }
    Shortcut { sequence: "Escape"; onActivated: picker.hide() }

    ColumnLayout {
        id: body
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
        spacing: 8
        Keys.onEscapePressed: picker.hide()
        Keys.onPressed: event => {
            const i = event.key - Qt.Key_1
            if (i >= 0 && i < Snap.layouts.length) {
                if (picker.assisting) picker.choose(picker.remaining[i])
                else picker.begin(Snap.layouts[i])
                event.accepted = true
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: picker.turkish ? "Pencere düzenleri" : "Snap layouts"
                font.bold: true
                color: "#163d64"
                Layout.fillWidth: true
            }
            ComboBox {
                id: mode
                visible: !picker.assisting
                Layout.preferredWidth: 246
                Accessible.name: picker.turkish ? "Yerleşim hedefi" : "Placement target"
                model: picker.turkish
                    ? ["Pencereleri grupla", "Etkin pencere · 1", "Etkin pencere · 2", "Etkin pencere · 3", "Etkin pencere · 4"]
                    : ["Group windows", "Active window · 1", "Active window · 2", "Active window · 3", "Active window · 4"]
            }
            ToolButton {
                text: "×"
                palette.buttonText: "#163d64"
                Accessible.name: picker.turkish ? "Kapat" : "Close"
                onClicked: picker.hide()
            }
        }
        Label {
            Layout.fillWidth: true
            color: "#244a68"
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: picker.assisting
                ? (picker.turkish ? "Bölge %1 için pencere seçin · Esc iptal" : "Choose a window for zone %1 · Esc cancels").arg(picker.selected.length + 1)
                : picker.candidates.length === 0
                ? (picker.turkish ? "Bu ekranda uygun pencere yok." : "No eligible windows on this screen.")
                : picker.candidates.slice(0, mode.currentIndex ? 1 : 4).map((w,i) => (i+1) + ". " + w.caption).join("   ")
        }
        RowLayout {
            visible: !picker.assisting
            Repeater {
                model: Snap.layouts
                Button {
                    id: choice
                    required property int index
                    required property var modelData
                    Layout.preferredWidth: 95
                    Layout.preferredHeight: 80
                    readonly property var zones: picker.chosen(modelData)
                    enabled: picker.area !== undefined && zones.length > 0 && picker.candidates.length >= zones.length && Snap.fits(picker.candidates, [zones[0]], picker.area)
                    Accessible.name: (picker.turkish ? "Düzen " : "Layout ") + (index+1) +
                        " · " + modelData.length + (picker.turkish ? " pencere" : " windows")
                    onClicked: picker.begin(choice.modelData)
                    contentItem: Item {
                        opacity: choice.enabled ? 1 : 0.4
                        Repeater {
                            model: choice.modelData
                            Rectangle {
                                required property var modelData
                                required property int index
                                x: parent.width * modelData[0] + 1
                                y: 44 * modelData[1] + 1
                                width: parent.width * (modelData[2] - modelData[0]) - 2
                                height: 44 * (modelData[3] - modelData[1]) - 2
                                color: choice.hovered || choice.activeFocus ? "#1582c3" : "#659bc4"
                                radius: 2
                                opacity: mode.currentIndex && mode.currentIndex !== index + 1 ? 0.35 : 1
                                Label { anchors.centerIn: parent; color: "white"; text: parent.index + 1 }
                            }
                        }
                        Label { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; text: choice.index + 1 }
                    }
                }
            }
        }
        RowLayout {
            visible: picker.assisting
            Label { text: picker.turkish ? "Ortak ayırıcı" : "Shared divider"; color: "#163d64" }
            Slider {
                id: divider
                Layout.fillWidth: true
                from: 0.2
                to: picker.pending.length === 3 && picker.pending[1][2] < 1 ? 0.58 : 0.8
                stepSize: 0.01
                Accessible.name: picker.turkish ? "Ortak ayırıcı" : "Shared divider"
                onMoved: {
                    const old = picker.pending[0][2]
                    const next = Snap.divided(picker.pending, 0, old, value)
                    if (Snap.fits(picker.selected, next.slice(0, picker.selected.length), picker.area))
                        picker.pending = next
                    else value = old
                }
            }
            Label { text: Math.round(divider.value * 100) + "%"; color: "#163d64" }
        }
        GridView {
            id: choices
            visible: picker.assisting
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(256, Math.ceil(count / 3) * 128)
            clip: true
            cellWidth: width / 3
            cellHeight: 128
            model: picker.assisting ? picker.remaining : []
            ScrollBar.vertical: ScrollBar {}
            delegate: Button {
                id: tile
                required property var modelData
                required property int index
                width: choices.cellWidth - 4
                height: 124
                enabled: picker.assisting && picker.selected.length < picker.pending.length &&
                    Snap.fits([modelData], [picker.pending[picker.selected.length]], picker.area)
                Accessible.name: modelData ? modelData.caption : ""
                onClicked: picker.choose(modelData)
                contentItem: ColumnLayout {
                    WM.WindowThumbnail {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        wId: tile.modelData.internalId
                    }
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        text: (tile.index + 1) + ". " + tile.modelData.caption
                    }
                }
            }
        }
        Label {
            visible: !picker.assisting && picker.available.length > 0
            text: picker.turkish ? "Pencere grupları" : "Snap groups"
            font.bold: true
            color: "#163d64"
        }
        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(156, count * 39)
            model: picker.assisting ? [] : picker.available
            clip: true
            ScrollBar.vertical: ScrollBar {}
            delegate: Button {
                required property var modelData
                width: ListView.view.width
                height: 39
                text: modelData.members.map(w => w.caption).join("   +   ")
                contentItem: Label { text: parent.text; textFormat: Text.PlainText; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter }
                onClicked: picker.arrange(modelData.members, modelData.layout)
            }
        }
    }
}
