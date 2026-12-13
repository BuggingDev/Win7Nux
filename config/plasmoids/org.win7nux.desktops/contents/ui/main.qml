// SPDX-License-Identifier: MIT
// Win7Nux: the virtual desktop you are on, as small dots on the taskbar, one
// per desktop, yours filled. Hidden while there is only one desktop: Windows
// 10 starts with one and Ctrl+Win+D adds more (config/kwin/win7nux-desktops).
// A click on a dot goes to that desktop, the wheel to the next or previous.
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.taskmanager as TaskManager
import org.kde.plasma.plasma5support as Plasma5Support

PlasmoidItem {
    id: root

    TaskManager.VirtualDesktopInfo {
        id: info
    }

    readonly property int count: info.numberOfDesktops
    readonly property int current: Math.max(0, info.desktopIds.indexOf(info.currentDesktop))
    readonly property bool shown: count > 1
    readonly property bool vertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical
    readonly property int dot: 8
    readonly property int cell: 12
    readonly property bool turkish: Qt.locale().name.startsWith("tr")

    function go(index) {
        if (index >= 0 && index < count && index !== current)
            info.requestActivate(info.desktopIds[index]);
    }

    preferredRepresentation: fullRepresentation
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Plasmoid.status: PlasmaCore.Types.ActiveStatus
    Plasma5Support.DataSource {
        id: snap
        engine: "executable"
        onNewData: (source, data) => disconnectSource(source)
    }
    function layouts() {
        snap.connectSource("busctl --user call org.kde.kglobalaccel /component/kwin org.kde.kglobalaccel.Component invokeShortcut s 'Win7Nux Snap Layouts'")
    }
    toolTipMainText: info.desktopNames[current] || ""
    toolTipSubText: turkish
        ? "Masaüstü %1 / %2\nCtrl+Win+Sol/Sağ ile geçiş yap, Ctrl+Win+D ile ekle, Ctrl+Win+F4 ile kapat".arg(current + 1).arg(count)
        : i18n("Desktop %1 of %2\nCtrl+Win+Left/Right switches, Ctrl+Win+D adds one, Ctrl+Win+F4 closes it", current + 1, count)

    fullRepresentation: MouseArea {
        readonly property int length: 26 + (root.shown ? root.count * root.cell + 4 : 0)

        Layout.minimumWidth: root.vertical ? -1 : length
        Layout.preferredWidth: root.vertical ? -1 : length
        Layout.maximumWidth: root.vertical ? -1 : length
        Layout.minimumHeight: root.vertical ? length : -1
        Layout.preferredHeight: root.vertical ? length : -1
        Layout.maximumHeight: root.vertical ? length : -1
        MouseArea {
            width: root.vertical ? parent.width : 26
            height: root.vertical ? 26 : parent.height
            hoverEnabled: true
            Accessible.role: Accessible.Button
            Accessible.name: root.turkish ? "Pencere düzenleri (Win+Z)" : "Snap layouts (Win+Z)"
            Accessible.onPressAction: root.layouts()
            onClicked: root.layouts()
            Rectangle {
                anchors.centerIn: parent
                width: 18; height: 14; radius: 2
                color: parent.containsMouse ? "#409be2" : "#77325a80"
                border.color: "white"
                Rectangle { x: 9; width: 1; height: parent.height; color: "white" }
                Rectangle { x: 9; y: 7; width: 9; height: 1; color: "white" }
            }
        }
        onWheel: wheel => root.go(root.current + (wheel.angleDelta.y < 0 || wheel.angleDelta.x < 0 ? 1 : -1))

        Grid {
            visible: root.shown
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: root.vertical ? 0 : 13
            anchors.verticalCenterOffset: root.vertical ? 13 : 0
            columns: root.vertical ? 1 : root.count
            Repeater {
                model: root.count
                MouseArea {
                    id: desktop
                    required property int index
                    readonly property bool active: index === root.current
                    width: root.vertical ? root.dot + 12 : root.cell
                    height: root.vertical ? root.cell : root.dot + 12
                    hoverEnabled: true
                    onClicked: root.go(index)
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: info.desktopNames[index] || (root.turkish ? "Masaüstü " : "Desktop ") + (index + 1)
                    Accessible.checked: active
                    Accessible.onPressAction: root.go(index)

                    // Dark rim against light wallpaper, glass highlight against dark.
                    Rectangle {
                        anchors.centerIn: parent
                        width: root.dot
                        height: root.dot
                        radius: root.dot / 2
                        border.color: desktop.containsMouse ? "#e4f9ff" : "#bc18314d"
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#ffffff" }
                            GradientStop { position: 0.48; color: desktop.active ? "#9fefff" : "#70ffffff" }
                            GradientStop { position: 0.52; color: desktop.active ? "#047ac3" : "#600e2d4a" }
                            GradientStop { position: 1; color: desktop.active ? "#6eeaff" : "#90ffffff" }
                        }
                    }
                }
            }
        }
    }
}
