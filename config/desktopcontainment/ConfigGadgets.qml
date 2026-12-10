/*
    Win7Nux: the "Desktop Gadgets" page of Personalize (the desktop's own
    settings), put into AeroThemePlasma's desktop by lib/build-atp.sh.
    Adds Win7Nux's gadgets to the desktop, as Windows 7's gadget gallery does
    (double-click one, or select it and press Add), and sets those on it:
    size, opacity and each one's own options. Every change is made to the
    gadget at once, as from its own menu, so the page has nothing to apply.
    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid
import org.kde.plasma.workspace.dbus as DBus

Item {
    id: page

    implicitHeight: column.implicitHeight + Kirigami.Units.largeSpacing * 2

    // AeroThemePlasma's group box (as on the Watermark page)
    component CustomGroupBox: GroupBox {
        id: gbox
        label: Label {
            id: lbl
            x: gbox.leftPadding + 2
            y: lbl.implicitHeight / 2 - gbox.bottomPadding - 1
            width: lbl.implicitWidth
            text: gbox.title
            elide: Text.ElideRight
            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: -2
                anchors.rightMargin: -2
                color: "white"
                z: -1
            }
        }
        background: Rectangle {
            y: gbox.topPadding - gbox.bottomPadding * 2
            width: parent.width
            height: parent.height - gbox.topPadding + gbox.bottomPadding * 2
            color: "transparent"
            border.color: "#d5dfe5"
            radius: 3
        }
    }

    // ------------------------------------------------------------ previews
    // Small pictures of the gadgets, as Windows 7's gallery shows them, drawn
    // after their own artwork
    component ClockPreview: Item {
        id: cp
        readonly property real r: Math.min(width, height) / 2
        Rectangle { // shadow
            x: cp.r * 0.06; y: cp.r * 0.1
            width: 2 * cp.r * 0.94; height: width; radius: width / 2
            color: "#38000000"
        }
        Rectangle { // chrome rim
            width: 2 * cp.r * 0.94; height: width; radius: width / 2
            border.color: "#6a6e6e"; border.width: 1
            gradient: Gradient {
                GradientStop { position: 0; color: "#f4f6f6" }
                GradientStop { position: 1; color: "#8a8e8e" }
            }
            Rectangle { // dial
                anchors.fill: parent; anchors.margins: parent.width * 0.08
                radius: width / 2
                gradient: Gradient {
                    GradientStop { position: 0; color: "#e4ecea" }
                    GradientStop { position: 1; color: "#b4bcba" }
                }
            }
            Repeater { // hour bars
                model: 12
                Rectangle {
                    required property int index
                    readonly property real c: cp.r * 0.94
                    x: c - width / 2; y: c * 0.2
                    width: Math.max(1, c * 0.05); height: c * 0.16
                    color: "#262828"
                    transform: Rotation { origin.x: width / 2; origin.y: c - c * 0.2; angle: index * 30 }
                }
            }
            Repeater { // hands at ten past ten
                model: [[300, 0.42, 0.075], [60, 0.62, 0.05]]
                Rectangle {
                    required property var modelData
                    readonly property real c: cp.r * 0.94
                    x: c - width / 2; y: c - height
                    width: Math.max(1, c * modelData[2]); height: c * modelData[1]
                    color: "#181a1a"
                    transform: Rotation { origin.x: width / 2; origin.y: height; angle: modelData[0] }
                }
            }
        }
    }
    component CalendarPreview: Item {
        id: calp
        Rectangle { // shadow
            x: calp.width * 0.14; y: calp.height * 0.13
            width: calp.width * 0.78; height: calp.height * 0.84
            color: "#40000000"
        }
        Rectangle { // the orange day page
            x: calp.width * 0.11; y: calp.height * 0.1
            width: calp.width * 0.78; height: calp.height * 0.84
            border.color: "#b04800"; border.width: 1
            gradient: Gradient {
                GradientStop { position: 0; color: "#fa7a22" }
                GradientStop { position: 1; color: "#d65400" }
            }
            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: parent.height * 0.04
                text: new Date().getDate()
                color: "white"
                font.pixelSize: parent.height * 0.56
                font.weight: Font.Light
            }
        }
        Row { // spiral rings
            x: calp.width * 0.17; y: calp.height * 0.03
            spacing: calp.width * 0.075
            Repeater {
                model: 6
                Rectangle {
                    width: Math.max(2, calp.width * 0.04); height: calp.height * 0.14
                    radius: width / 2
                    border.color: "#404040"; border.width: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#6c6c6c" }
                        GradientStop { position: 0.45; color: "#ffffff" }
                        GradientStop { position: 1; color: "#8a8a8a" }
                    }
                }
            }
        }
    }
    component Dial: Item {
        id: dial
        property real value: 0.4
        readonly property real r: width / 2
        height: width
        Rectangle { // chrome bezel
            anchors.fill: parent; radius: dial.r
            border.color: "#505456"; border.width: 1
            gradient: Gradient {
                GradientStop { position: 0; color: "#fcfcfc" }
                GradientStop { position: 0.35; color: "#c8cacc" }
                GradientStop { position: 0.75; color: "#7c8082" }
                GradientStop { position: 1; color: "#d8dadc" }
            }
        }
        Rectangle { // face
            anchors.fill: parent; anchors.margins: dial.r * 0.17
            radius: width / 2
            color: "white"
        }
        Shape { // the red band, 55 to 100 %
            anchors.fill: parent
            ShapePath {
                fillColor: "transparent"
                strokeColor: "#f06848"
                strokeWidth: dial.r * 0.2
                capStyle: ShapePath.FlatCap
                PathAngleArc {
                    centerX: dial.r; centerY: dial.r
                    radiusX: dial.r * 0.6; radiusY: dial.r * 0.6
                    startAngle: -76.5; sweepAngle: 121.5
                }
            }
        }
        Rectangle { // needle
            x: dial.r - width / 2; y: dial.r * 0.25
            width: Math.max(1, dial.r * 0.09); height: dial.r * 0.75
            color: "#c81010"
            transform: Rotation { origin.x: width / 2; origin.y: dial.r * 0.75; angle: -135 + 270 * dial.value }
        }
        Rectangle { // hub
            x: dial.r * 0.82; y: x
            width: dial.r * 0.36; height: width; radius: width / 2
            color: "#5a5e60"
        }
    }
    component CpuPreview: Item {
        id: cpup
        Rectangle { // chrome bridge
            x: cpup.width * 0.4; y: cpup.height * 0.58
            width: cpup.width * 0.34; height: cpup.height * 0.12
            radius: 2
            gradient: Gradient {
                GradientStop { position: 0; color: "#fcfcfc" }
                GradientStop { position: 1; color: "#7c8082" }
            }
        }
        Dial { x: 0; y: cpup.height * 0.12; width: cpup.width * 0.64; value: 0.3 }
        Dial { x: cpup.width * 0.55; y: cpup.height * 0.34; width: cpup.width * 0.45; value: 0.62 }
    }
    component MediaPreview: Item { // Media Player's Now Playing view in small
        id: mp
        readonly property real pw: Math.min(width, height * 4 / 3)
        readonly property real k: pw / 360        // the gadget's design pixels
        Rectangle {
            id: view
            x: (mp.width - width) / 2; y: (mp.height - height) / 2
            width: mp.pw; height: mp.pw * 0.75
            radius: 6 * mp.k + 1
            border.color: "#000000"; border.width: 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#010204" }
                GradientStop { position: 0.2; color: "#071624" }
                GradientStop { position: 0.42; color: "#143a58" }
                GradientStop { position: 0.62; color: "#0c2440" }
                GradientStop { position: 0.8; color: "#020509" }
                GradientStop { position: 1.0; color: "#010204" }
            }
            Rectangle { // the note's frame
                x: (view.width - width) / 2; y: 30 * mp.k
                width: 130 * mp.k; height: width
                border.color: "#a8bcd0dc"; border.width: 1
                gradient: Gradient {
                    GradientStop { position: 0; color: "#7c5c82a6" }
                    GradientStop { position: 1; color: "#7c24466a" }
                }
                Text {
                    anchors.centerIn: parent
                    text: "♪"
                    color: "#e6eef8"
                    font.pixelSize: parent.height * 0.75
                }
            }
            Rectangle { // seek bar
                x: 8 * mp.k; y: 214 * mp.k
                width: view.width - 16 * mp.k; height: Math.max(1, 5 * mp.k)
                color: "#40464c"
                Rectangle { width: parent.width * 0.35; height: parent.height; color: "#3a7ccc" }
            }
            Rectangle { // capsule
                x: (view.width - width) / 2; y: 233 * mp.k
                width: 280 * mp.k; height: 26 * mp.k; radius: height / 2
                color: "#3c3f43"; border.color: "#61676d"; border.width: 1
            }
            Rectangle { // orb
                x: (view.width - width) / 2; y: 229 * mp.k
                width: 34 * mp.k; height: width; radius: width / 2
                border.color: "#7c838a"; border.width: 1
                gradient: Gradient {
                    GradientStop { position: 0; color: "#b6c9ec" }
                    GradientStop { position: 0.48; color: "#5f8ab8" }
                    GradientStop { position: 0.52; color: "#123a78" }
                    GradientStop { position: 1; color: "#1585cf" }
                }
            }
        }
    }
    Component { id: clockPreview; ClockPreview {} }
    Component { id: calendarPreview; CalendarPreview {} }
    Component { id: cpuPreview; CpuPreview {} }
    Component { id: mediaPreview; MediaPreview {} }
    component GadgetPreview: Loader {
        property string plugin
        sourceComponent: ({
            "org.win7nux.gadget.clock": clockPreview,
            "org.win7nux.gadget.calendar": calendarPreview,
            "org.win7nux.gadget.cpumeter": cpuPreview,
            "org.win7nux.gadget.mediaplayer": mediaPreview
        })[plugin] || null
    }

    // ------------------------------------------------------------ gadgets
    readonly property string prefix: "org.win7nux.gadget."
    readonly property var catalog: [
        { plugin: "org.win7nux.gadget.calendar", name: i18n("Calendar"), sized: true },
        { plugin: "org.win7nux.gadget.clock", name: i18n("Clock"), sized: false },
        { plugin: "org.win7nux.gadget.cpumeter", name: i18n("CPU Meter"), sized: true },
        { plugin: "org.win7nux.gadget.mediaplayer", name: i18n("Media Player"), sized: false, resizable: true }
    ]
    function info(plugin) {
        for (const g of catalog) {
            if (g.plugin === plugin)
                return g;
        }
        return { plugin: plugin, name: plugin.slice(prefix.length), sized: false };
    }

    // The gadgets on this desktop, in the catalogue's order, each with its
    // number among its kind ("Clock 2") where there is more than one
    readonly property var placed: {
        const list = Plasmoid.applets;
        const out = [];
        for (let i = 0; list && i < list.length; ++i) {
            const a = list[i];
            if (a && a.pluginName.startsWith(prefix))
                out.push(a);
        }
        out.sort((x, y) => x.pluginName === y.pluginName ? x.id - y.id : (x.pluginName < y.pluginName ? -1 : 1));
        return out.map((a, i) => {
            const same = out.filter(b => b.pluginName === a.pluginName);
            const n = same.indexOf(a) + 1;
            return { applet: a, info: info(a.pluginName), title: info(a.pluginName).name + (same.length > 1 ? " " + n : "") };
        });
    }

    // A new gadget goes to the top right of the screen, as in Windows 7; the
    // desktop moves it on to free space where that is taken. Plasma's
    // desktop scripting places it (the desktop's own QML is not reachable
    // from here).
    function addGadget(plugin) {
        const r = Plasmoid.availableScreenRect;
        const x = Math.round(Math.max(r.x, r.x + r.width - 240));
        const y = Math.round(r.y + 24);
        const js = "var d = desktopById(" + Plasmoid.id + "); if (d) d.addWidget(" + JSON.stringify(plugin)
                 + ", " + x + ", " + y + ", 200, 220);";
        DBus.SessionBus.asyncCall({
            service: "org.kde.plasmashell", path: "/PlasmaShell", iface: "org.kde.PlasmaShell",
            member: "evaluateScript", arguments: [new DBus.string(js)], signature: "(s)"
        });
    }

    readonly property var opacities: [20, 40, 60, 80, 100]
    // a resizable gadget's sizes, in gadget pixels (panelWidth x panelHeight)
    readonly property var panelSizes: [[i18n("Small"), 280, 210], [i18n("Medium"), 360, 270], [i18n("Large"), 480, 360]]

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: Kirigami.Units.gridUnit * 4
        anchors.rightMargin: Kirigami.Units.gridUnit * 4
        anchors.topMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        // ------------------------------------------------------- gallery
        CustomGroupBox {
            Layout.fillWidth: true
            title: i18n("Add gadgets")

            ColumnLayout {
                anchors.fill: parent

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: i18n("Double-click a gadget to add it to the desktop.")
                }
                Flow {
                    id: gallery
                    property string selected: ""
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    Repeater {
                        model: page.catalog
                        delegate: Item {
                            id: tile
                            required property var modelData
                            readonly property bool selected: gallery.selected === modelData.plugin
                            width: Kirigami.Units.gridUnit * 5.5
                            height: Kirigami.Units.gridUnit * 5

                            // Windows 7's item highlight: pale blue, a darker blue when selected
                            Rectangle {
                                anchors.fill: parent
                                radius: 3
                                visible: tileArea.containsMouse || tile.selected
                                border.color: tile.selected ? "#84acdd" : "#b8d6fb"
                                gradient: Gradient {
                                    GradientStop { position: 0; color: tile.selected ? "#dcebfc" : "#fafbfd" }
                                    GradientStop { position: 1; color: tile.selected ? "#c1dbfc" : "#ebf3fd" }
                                }
                            }
                            GadgetPreview {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: Kirigami.Units.smallSpacing * 2
                                width: Kirigami.Units.iconSizes.large
                                height: width
                                plugin: tile.modelData.plugin
                            }
                            Label {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: Kirigami.Units.smallSpacing
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: tile.modelData.name
                            }
                            MouseArea {
                                id: tileArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: gallery.selected = tile.modelData.plugin
                                onDoubleClicked: page.addGadget(tile.modelData.plugin)
                            }
                        }
                    }
                }
                Button {
                    text: i18n("Add")
                    enabled: gallery.selected !== ""
                    onClicked: page.addGadget(gallery.selected)
                }
            }
        }

        // ---------------------------------------------- on the desktop
        CustomGroupBox {
            Layout.fillWidth: true
            title: i18n("Gadgets on the desktop")

            ColumnLayout {
                anchors.fill: parent
                spacing: Kirigami.Units.largeSpacing

                Label {
                    visible: page.placed.length === 0
                    text: i18n("There are no gadgets on the desktop.")
                }

                Repeater {
                    model: page.placed
                    delegate: ColumnLayout {
                        id: entry
                        required property var modelData
                        required property int index
                        readonly property var applet: modelData.applet
                        readonly property var config: applet.configuration
                        readonly property string kind: applet.pluginName.slice(page.prefix.length)
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Separator {
                            Layout.fillWidth: true
                            visible: entry.index > 0
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            GadgetPreview {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                                plugin: entry.applet.pluginName
                            }
                            Label {
                                Layout.fillWidth: true
                                text: entry.modelData.title
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Button {
                                text: i18n("Close gadget")
                                onClicked: entry.applet.internalAction("remove").trigger()
                            }
                        }
                        GridLayout {
                            Layout.leftMargin: Kirigami.Units.iconSizes.medium + Kirigami.Units.smallSpacing
                            columns: 2
                            columnSpacing: Kirigami.Units.largeSpacing
                            rowSpacing: Kirigami.Units.smallSpacing

                            Label {
                                visible: entry.modelData.info.sized
                                text: i18n("Size:")
                            }
                            ComboBox {
                                visible: entry.modelData.info.sized
                                model: [i18n("Small"), i18n("Large")]
                                currentIndex: entry.config.large ? 1 : 0
                                onActivated: index => entry.config.large = index === 1
                            }
                            // a resizable gadget: three sizes, and the one it was
                            // dragged to
                            Label {
                                visible: !!entry.modelData.info.resizable
                                text: i18n("Size:")
                            }
                            ComboBox {
                                visible: !!entry.modelData.info.resizable
                                readonly property int w: visible ? entry.config.panelWidth || 0 : 0
                                readonly property int h: visible ? entry.config.panelHeight || 0 : 0
                                readonly property int match: page.panelSizes.findIndex(p => p[1] === w && p[2] === h)
                                model: page.panelSizes.map(p => p[0])
                                    .concat(match < 0 ? [i18nc("a gadget's size", "Custom (%1 × %2)", String(w), String(h))] : [])
                                currentIndex: match < 0 ? page.panelSizes.length : match
                                onActivated: index => {
                                    if (index < page.panelSizes.length) {
                                        entry.config.panelWidth = page.panelSizes[index][1];
                                        entry.config.panelHeight = page.panelSizes[index][2];
                                    }
                                }
                            }
                            Item {
                                visible: !!entry.modelData.info.resizable
                                implicitWidth: 1
                            }
                            Label {
                                visible: !!entry.modelData.info.resizable
                                text: i18n("Or drag the gadget's lower right corner.")
                                opacity: 0.7
                            }
                            Label { text: i18n("Opacity:") }
                            ComboBox {
                                model: page.opacities.map(v => v + " %")
                                currentIndex: Math.max(0, page.opacities.indexOf(Math.round(entry.config.opacity / 20) * 20))
                                onActivated: index => entry.config.opacity = page.opacities[index]
                            }

                            // the clock's options
                            Label {
                                visible: entry.kind === "clock"
                                text: i18n("Clock face:")
                            }
                            ComboBox {
                                visible: entry.kind === "clock"
                                model: [i18n("Glass"), i18n("Night"), i18n("Classic")]
                                currentIndex: entry.kind === "clock" ? Math.max(0, Math.min(2, entry.config.face)) : 0
                                onActivated: index => entry.config.face = index
                            }
                            Label {
                                visible: entry.kind === "clock"
                                text: i18n("Clock name:")
                            }
                            TextField {
                                visible: entry.kind === "clock"
                                maximumLength: 16
                                text: entry.kind === "clock" ? entry.config.clockName : ""
                                onEditingFinished: {
                                    if (text !== entry.config.clockName)
                                        entry.config.clockName = text;
                                }
                            }
                            Item {
                                visible: entry.kind === "clock"
                                implicitWidth: 1
                            }
                            CheckBox {
                                visible: entry.kind === "clock"
                                text: i18n("Show the second hand")
                                checked: entry.kind === "clock" && entry.config.showSecondHand
                                onToggled: entry.config.showSecondHand = checked
                            }

                            // the calendar's
                            Item {
                                visible: entry.kind === "calendar"
                                implicitWidth: 1
                            }
                            CheckBox {
                                visible: entry.kind === "calendar"
                                text: i18n("Show the whole month")
                                checked: entry.kind === "calendar" && entry.config.monthView
                                onToggled: entry.config.monthView = checked
                            }

                            // the media player's
                            Item {
                                visible: entry.kind === "mediaplayer"
                                implicitWidth: 1
                            }
                            CheckBox {
                                visible: entry.kind === "mediaplayer"
                                text: i18n("Show the lyrics (looked up on lrclib.net)")
                                checked: entry.kind === "mediaplayer" && entry.config.showLyrics
                                onToggled: entry.config.showLyrics = checked
                            }
                        }
                    }
                }
            }
        }
    }
}
