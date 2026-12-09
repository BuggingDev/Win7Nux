/*
    Win7Nux desktop gadgets: the frame every gadget shares (copied into each
    gadget's contents/ui/gadget/ when it is installed).

    - frameless body with the gadget's own artwork
    - on hover, a small vertical strip at the right edge: close, larger/smaller
      size (where the gadget has one), options (where it has some), drag grip
    - drag the body or the grip to move the gadget anywhere on the desktop
    - right click: Add gadgets..., Move, Size, Opacity, Options, Close gadget
    - opacity (20-100 %) applies while the pointer is not over the gadget

    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.extras as PlasmaExtras
import org.kde.kirigami as Kirigami

Item {
    id: frame

    // One gadget pixel: 1 at the usual 96 dpi font size, grows with the font
    readonly property real u: Kirigami.Units.gridUnit / 16
    property real bodyWidth: 130 * u
    property real bodyHeight: 130 * u
    property bool sizeToggle: false
    property bool hasOptions: false
    readonly property bool large: sizeToggle && Plasmoid.configuration.large
    readonly property bool hovered: hover.hovered || moving || dragArea.drag
    readonly property real stripWidth: 15 * u
    property bool moving: false
    default property alias content: body.data

    implicitWidth: bodyWidth + stripWidth + 3 * u
    implicitHeight: Math.max(bodyHeight, 66 * u)
    Layout.minimumWidth: implicitWidth
    Layout.maximumWidth: implicitWidth
    Layout.preferredWidth: implicitWidth
    Layout.minimumHeight: implicitHeight
    Layout.maximumHeight: implicitHeight
    Layout.preferredHeight: implicitHeight

    // The desktop's applet container (Plasma's ContainmentLayoutManager)
    property Item cont: null
    function findContainer() {
        for (let p = frame.parent; p; p = p.parent) {
            if (p.editModeCondition !== undefined && p.layout !== undefined)
                return p;
        }
        return null;
    }
    Component.onCompleted: Qt.callLater(() => {
        cont = findContainer();
        // no press-and-hold edit handles: gadgets have their own strip
        if (cont)
            cont.editModeCondition = 1; // ItemContainer.Manual
    })

    function setLarge(value) {
        if (!sizeToggle || value === Plasmoid.configuration.large)
            return;
        if (cont && cont.layout && cont.layout.itemIsManaged(cont))
            cont.layout.releaseSpace(cont);
        Plasmoid.configuration.large = value;
        Qt.callLater(() => { if (cont && cont.layout) cont.layout.positionItem(cont); });
    }
    function showOptions() { Plasmoid.internalAction("configure").trigger(); }
    function closeGadget() { Plasmoid.internalAction("remove").trigger(); }
    function addGadgets() {
        const a = Plasmoid.containment ? Plasmoid.containment.internalAction("add widgets") : null;
        if (a)
            a.trigger();
    }

    HoverHandler { id: hover }

    // Drag to move, right click for the menu (under the gadget's own controls)
    MouseArea {
        id: dragArea
        property bool drag: false
        property point start
        property point origin
        anchors.fill: body
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        cursorShape: drag ? Qt.SizeAllCursor : Qt.ArrowCursor
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton) {
                menu.visualParent = dragArea;
                menu.open(mouse.x, mouse.y);
                return;
            }
            start = mapToItem(null, mouse.x, mouse.y);
            origin = cont ? Qt.point(cont.x, cont.y) : Qt.point(0, 0);
        }
        onPositionChanged: mouse => frame.dragTo(mapToItem(null, mouse.x, mouse.y), this)
        onReleased: frame.dragEnd(this)
    }
    function dragTo(p, area) {
        if (!cont || Plasmoid.immutable || !(area.pressedButtons & Qt.LeftButton))
            return;
        const dx = p.x - area.start.x, dy = p.y - area.start.y;
        if (!area.drag && Math.abs(dx) + Math.abs(dy) < Qt.styleHints.startDragDistance)
            return;
        if (!area.drag) {
            area.drag = true;
            if (cont.layout && cont.layout.itemIsManaged(cont))
                cont.layout.releaseSpace(cont);
        }
        const lay = cont.parent;
        cont.x = Math.max(0, Math.min(area.origin.x + dx, (lay ? lay.width : 1e6) - cont.width));
        cont.y = Math.max(0, Math.min(area.origin.y + dy, (lay ? lay.height : 1e6) - cont.height));
    }
    function dragEnd(area) {
        if (area.drag && cont && cont.layout)
            cont.layout.positionItem(cont);
        area.drag = false;
    }

    Item {
        id: body
        width: frame.bodyWidth
        height: frame.bodyHeight
        opacity: frame.hovered ? 1 : Math.max(0.2, Plasmoid.configuration.opacity / 100)
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.shortDuration } }
    }

    // ---------------------------------------------------------------- strip
    component StripButton: Item {
        id: sb
        signal clicked()
        property alias tip: tipArea.mainText
        width: frame.stripWidth
        height: frame.stripWidth
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1 * frame.u
            radius: 2 * frame.u
            color: sbArea.pressed ? "#40ffffff" : sbArea.containsMouse ? "#30ffffff" : "transparent"
            border.color: sbArea.containsMouse ? "#60ffffff" : "transparent"
        }
        MouseArea {
            id: sbArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: sb.clicked()
        }
        PlasmaCore.ToolTipArea { id: tipArea; anchors.fill: parent }
    }

    Rectangle {
        id: strip
        x: frame.bodyWidth + 3 * frame.u
        width: frame.stripWidth
        height: column.implicitHeight + 4 * frame.u
        radius: 3 * frame.u
        opacity: frame.hovered ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }
        gradient: Gradient {
            GradientStop { position: 0; color: "#c0505860" }
            GradientStop { position: 1; color: "#c0282c30" }
        }
        border.color: "#80ffffff"

        Column {
            id: column
            y: 2 * frame.u
            StripButton {
                tip: i18n("Close")
                onClicked: frame.closeGadget()
                Text {
                    anchors.centerIn: parent
                    text: "×"
                    color: "white"
                    font.pixelSize: 13 * frame.u
                    font.bold: true
                }
            }
            StripButton {
                visible: frame.sizeToggle
                tip: frame.large ? i18n("Smaller size") : i18n("Larger size")
                onClicked: frame.setLarge(!frame.large)
                Rectangle { // two nested squares: the size glyph
                    anchors.centerIn: parent
                    width: (frame.large ? 6 : 9) * frame.u
                    height: width
                    color: "transparent"
                    border.color: "white"
                    border.width: Math.max(1, frame.u)
                    Rectangle {
                        anchors.right: parent.right; anchors.top: parent.top
                        width: (frame.large ? 9 : 4) * frame.u; height: width
                        anchors.rightMargin: frame.large ? -3 * frame.u : 0
                        anchors.topMargin: frame.large ? -3 * frame.u : 0
                        color: "transparent"; border.color: "white"; border.width: Math.max(1, frame.u)
                    }
                }
            }
            StripButton {
                visible: frame.hasOptions
                tip: i18n("Options")
                onClicked: frame.showOptions()
                Text {
                    anchors.centerIn: parent
                    text: "⚙"
                    color: "white"
                    font.pixelSize: 11 * frame.u
                }
            }
            Item { // drag grip
                width: frame.stripWidth
                height: 18 * frame.u
                Grid {
                    anchors.centerIn: parent
                    columns: 2
                    spacing: 2 * frame.u
                    Repeater {
                        model: 8
                        Rectangle { width: 2 * frame.u; height: width; color: "#d0ffffff" }
                    }
                }
                MouseArea {
                    id: gripArea
                    property bool drag: false
                    property point start
                    property point origin
                    anchors.fill: parent
                    preventStealing: true
                    cursorShape: Qt.SizeAllCursor
                    onPressed: mouse => {
                        start = mapToItem(null, mouse.x, mouse.y);
                        origin = cont ? Qt.point(cont.x, cont.y) : Qt.point(0, 0);
                    }
                    onPositionChanged: mouse => frame.dragTo(mapToItem(null, mouse.x, mouse.y), this)
                    onReleased: frame.dragEnd(this)
                }
            }
        }
    }

    // ----------------------------------------------------------------- menu
    component OpacityItem: PlasmaExtras.MenuItem {
        property int value
        text: i18nc("opacity percentage", "%1%", value)
        checkable: true
        checked: Plasmoid.configuration.opacity === value
        onClicked: Plasmoid.configuration.opacity = value
    }
    PlasmaExtras.Menu {
        id: menu
        PlasmaExtras.MenuItem {
            text: i18n("Add gadgets…")
            onClicked: frame.addGadgets()
        }
        PlasmaExtras.MenuItem {
            text: i18n("Move")
            enabled: !Plasmoid.immutable
            onClicked: frame.moving = true
        }
        PlasmaExtras.MenuItem {
            id: sizeItem
            visible: frame.sizeToggle
            text: i18n("Size")
            property PlasmaExtras.Menu submenu: PlasmaExtras.Menu {
                visualParent: sizeItem.action
                PlasmaExtras.MenuItem {
                    text: i18n("Large size"); checkable: true; checked: frame.large
                    onClicked: frame.setLarge(true)
                }
                PlasmaExtras.MenuItem {
                    text: i18n("Small size"); checkable: true; checked: !frame.large
                    onClicked: frame.setLarge(false)
                }
            }
        }
        PlasmaExtras.MenuItem {
            id: opacityItem
            text: i18n("Opacity")
            property PlasmaExtras.Menu submenu: PlasmaExtras.Menu {
                visualParent: opacityItem.action
                OpacityItem { value: 20 }
                OpacityItem { value: 40 }
                OpacityItem { value: 60 }
                OpacityItem { value: 80 }
                OpacityItem { value: 100 }
            }
        }
        PlasmaExtras.MenuItem { separator: true; visible: frame.hasOptions }
        PlasmaExtras.MenuItem {
            text: i18n("Options")
            visible: frame.hasOptions
            onClicked: frame.showOptions()
        }
        PlasmaExtras.MenuItem { separator: true }
        PlasmaExtras.MenuItem {
            text: i18n("Close gadget")
            onClicked: frame.closeGadget()
        }
    }

    // "Move" from the menu: the gadget follows the pointer until a click
    Loader {
        active: frame.moving
        sourceComponent: MouseArea {
            parent: frame.Window.contentItem
            anchors.fill: parent
            hoverEnabled: true
            z: 1e6
            cursorShape: Qt.SizeAllCursor
            onPositionChanged: mouse => {
                if (!cont)
                    return;
                if (cont.layout && cont.layout.itemIsManaged(cont))
                    cont.layout.releaseSpace(cont);
                const p = mapToItem(cont.parent, mouse.x, mouse.y);
                cont.x = Math.max(0, p.x - frame.bodyWidth / 2);
                cont.y = Math.max(0, p.y - frame.bodyHeight / 2);
            }
            onClicked: {
                if (cont && cont.layout)
                    cont.layout.positionItem(cont);
                frame.moving = false;
            }
            Keys.onEscapePressed: frame.moving = false
        }
    }
}
