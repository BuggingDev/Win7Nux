// SPDX-License-Identifier: MIT
// Win7Nux: the virtual desktop you are on, as small dots on the taskbar, one
// per desktop, yours filled. Hidden while there is only one desktop: Windows
// 10 starts with one and Ctrl+Win+D adds more (config/kwin/win7nux-desktops).
// A click on a dot goes to that desktop, the wheel to the next or previous.
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.kirigami as Kirigami
import org.kde.taskmanager as TaskManager

PlasmoidItem {
    id: root

    TaskManager.VirtualDesktopInfo {
        id: info
    }

    readonly property int count: info.numberOfDesktops
    readonly property int current: Math.max(0, info.desktopIds.indexOf(info.currentDesktop))
    readonly property bool shown: count > 1
    readonly property bool vertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical
    readonly property int dot: 6
    readonly property int cell: 10      // a dot and the gap after it

    function go(index) {
        if (index >= 0 && index < count && index !== current)
            info.requestActivate(info.desktopIds[index]);
    }

    preferredRepresentation: fullRepresentation
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Plasmoid.status: shown ? PlasmaCore.Types.ActiveStatus : PlasmaCore.Types.HiddenStatus
    toolTipMainText: info.desktopNames[current] || ""
    toolTipSubText: i18n("Desktop %1 of %2\nCtrl+Win+Left/Right switches, Ctrl+Win+D adds one, Ctrl+Win+F4 closes it", current + 1, count)

    fullRepresentation: MouseArea {
        readonly property int length: root.shown ? root.count * root.cell + 4 : 0

        Layout.minimumWidth: root.vertical ? -1 : length
        Layout.preferredWidth: root.vertical ? -1 : length
        Layout.maximumWidth: root.vertical ? -1 : length
        Layout.minimumHeight: root.vertical ? length : -1
        Layout.preferredHeight: root.vertical ? length : -1
        Layout.maximumHeight: root.vertical ? length : -1
        visible: root.shown
        onWheel: wheel => root.go(root.current + (wheel.angleDelta.y < 0 || wheel.angleDelta.x < 0 ? 1 : -1))

        Grid {
            anchors.centerIn: parent
            columns: root.vertical ? 1 : root.count
            Repeater {
                model: root.count
                Item {
                    width: root.vertical ? root.dot + 8 : root.cell
                    height: root.vertical ? root.cell : root.dot + 8
                    Rectangle {
                        anchors.centerIn: parent
                        width: root.dot
                        height: root.dot
                        radius: root.dot / 2
                        color: Kirigami.Theme.textColor
                        opacity: index === root.current ? 0.95 : 0.35
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.go(index)
                    }
                }
            }
        }
    }
}
