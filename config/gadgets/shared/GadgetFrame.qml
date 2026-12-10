/*
    Win7Nux desktop gadgets: the frame every gadget shares (copied into each
    gadget's contents/ui/gadget/ when it is installed).

    - frameless body with the gadget's own artwork
    - on hover, a small vertical strip at the right edge: close, larger/smaller
      size (where the gadget has one), options (where it has some), drag grip
    - drag the body or the grip to move the gadget anywhere on the desktop; a
      drag that starts on one of the gadget's own buttons moves it too, and a
      click there still reaches the button
    - right click: Add gadgets..., Move, Always on top, Size, Opacity, Options,
      Close gadget (Windows 7's order)
    - opacity (20-100 %) applies while the pointer is not over the gadget
    - the desktop's box for the gadget follows its size, smaller as well as
      larger
    - a resizable gadget (resizable: true) is resized from its lower right
      corner and keeps its size in its panelWidth and panelHeight settings, in
      gadget pixels

    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.extras as PlasmaExtras
import org.kde.kirigami as Kirigami

Item {
    id: frame

    // One gadget pixel: 1 at the usual 96 dpi font size, grows with the font
    readonly property real u: Kirigami.Units.gridUnit / 16
    property bool sizeToggle: false
    property bool hasOptions: false
    property bool resizable: false
    property size minimumBodySize: Qt.size(100, 84)      // gadget pixels
    property size maximumBodySize: Qt.size(4000, 4000)
    property bool resizing: false
    property real resizeWidth: 0                          // while resizing
    property real resizeHeight: 0
    function clampSize(v, lo, hi) { return Math.max(lo, Math.min(hi, v || 0)); }
    property real bodyWidth: !resizable ? 130 * u
        : (resizing ? resizeWidth : clampSize(Plasmoid.configuration.panelWidth, minimumBodySize.width, maximumBodySize.width)) * u
    property real bodyHeight: !resizable ? 130 * u
        : (resizing ? resizeHeight : clampSize(Plasmoid.configuration.panelHeight, minimumBodySize.height, maximumBodySize.height)) * u
    readonly property bool large: sizeToggle && Plasmoid.configuration.large
    readonly property bool dragging: bodyDrag.active || gripArea.drag
    readonly property bool hovered: hover.hovered || moving || dragging || resizing
    readonly property real stripWidth: 19 * u
    property bool moving: false
    default property alias content: body.data

    implicitWidth: bodyWidth + stripWidth + 3 * u
    implicitHeight: Math.max(bodyHeight, 84 * u)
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
        fitContainer();
    })

    // The desktop's layout only ever grows a box to its item's minimum size,
    // so a gadget made smaller kept its larger box: an empty part that held
    // it back from the right and bottom edges of the screen and took the space
    // beside it. The box is set to the gadget's size, rounded up to the
    // layout's cells, whenever that changes.
    function fitContainer() {
        if (!cont || !cont.layout || dragging || moving || resizing)
            return;
        const cw = cont.layout.cellWidth > 0 ? cont.layout.cellWidth : 1;
        const ch = cont.layout.cellHeight > 0 ? cont.layout.cellHeight : 1;
        const w = Math.ceil((implicitWidth + cont.leftPadding + cont.rightPadding) / cw) * cw;
        const h = Math.ceil((implicitHeight + cont.topPadding + cont.bottomPadding) / ch) * ch;
        if (cont.width === w && cont.height === h)
            return;
        if (cont.layout.itemIsManaged(cont))
            cont.layout.releaseSpace(cont);
        cont.width = w;
        cont.height = h;
        // back inside the screen and clear of other gadgets, then saved
        cont.layout.positionItem(cont);
    }
    onImplicitWidthChanged: Qt.callLater(fitContainer)
    onImplicitHeightChanged: Qt.callLater(fitContainer)
    // The layout also sets the box itself, to the size it saved, a moment
    // after Plasma starts: stale when the gadget's size changed meanwhile
    // (a new default), so the box is fitted again once the layout is done
    Connections {
        target: frame.cont
        function onWidthChanged() { refit.restart(); }
        function onHeightChanged() { refit.restart(); }
    }
    Timer {
        id: refit
        interval: 300
        onTriggered: frame.fitContainer()
    }

    function setLarge(value) {
        if (sizeToggle && value !== Plasmoid.configuration.large)
            Plasmoid.configuration.large = value;
    }
    function showOptions() { Plasmoid.internalAction("configure").trigger(); }
    function closeGadget() { Plasmoid.internalAction("remove").trigger(); }
    function addGadgets() {
        const a = Plasmoid.containment ? Plasmoid.containment.internalAction("add widgets") : null;
        if (a)
            a.trigger();
    }

    HoverHandler { id: hover }

    // Moving, from the body, the grip or the menu's Move: the box leaves the
    // layout's grid while it moves and goes back where it was let go
    property point moveOrigin
    function beginMove() {
        if (!cont || Plasmoid.immutable)
            return false;
        if (cont.layout && cont.layout.itemIsManaged(cont))
            cont.layout.releaseSpace(cont);
        moveOrigin = Qt.point(cont.x, cont.y);
        return true;
    }
    function placeAt(x, y) { // kept inside the desktop
        const lay = cont.parent;
        cont.x = Math.max(0, Math.min(x, (lay ? lay.width : 1e6) - cont.width));
        cont.y = Math.max(0, Math.min(y, (lay ? lay.height : 1e6) - cont.height));
    }
    function endMove() {
        if (cont && cont.layout)
            cont.layout.positionItem(cont);
        Qt.callLater(fitContainer);
    }

    // Resizing from the lower right corner: the top left corner stays, the
    // box leaves the grid while it changes and the size is kept inside the
    // gadget's limits and the desktop
    function beginResize() {
        resizeWidth = bodyWidth / u;
        resizeHeight = bodyHeight / u;
        resizing = true;
        if (cont && cont.layout && cont.layout.itemIsManaged(cont))
            cont.layout.releaseSpace(cont);
    }
    function resizeTo(w, h) {
        let maxW = maximumBodySize.width, maxH = maximumBodySize.height;
        if (cont && cont.parent) {
            maxW = Math.min(maxW, (cont.parent.width - cont.x - cont.leftPadding - cont.rightPadding - stripWidth - 3 * u) / u);
            maxH = Math.min(maxH, (cont.parent.height - cont.y - cont.topPadding - cont.bottomPadding) / u);
        }
        resizeWidth = Math.round(clampSize(w, minimumBodySize.width, Math.max(minimumBodySize.width, maxW)));
        resizeHeight = Math.round(clampSize(h, minimumBodySize.height, Math.max(minimumBodySize.height, maxH)));
        if (cont) {
            cont.width = implicitWidth + cont.leftPadding + cont.rightPadding;
            cont.height = implicitHeight + cont.topPadding + cont.bottomPadding;
        }
    }
    function endResize() {
        if (!resizing)
            return;
        Plasmoid.configuration.panelWidth = resizeWidth;
        Plasmoid.configuration.panelHeight = resizeHeight;
        resizing = false;
        endMove();
    }

    // Right click for the menu. A left press is taken here as well, or it
    // would fall through to the desktop and start a selection there; the
    // drag below takes it over once the pointer moves.
    MouseArea {
        id: menuArea
        anchors.fill: body
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton) {
                menu.visualParent = menuArea;
                menu.open(mouse.x, mouse.y);
            }
        }
    }

    Item {
        id: body
        width: frame.bodyWidth
        height: frame.bodyHeight
        opacity: frame.hovered ? 1 : Math.max(0.2, Plasmoid.configuration.opacity / 100)
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.shortDuration } }

        // A handler rather than a mouse area: it also sees presses that the
        // gadget's own controls take (the calendar's pages, the media
        // buttons) and takes them over only once the pointer has moved past
        // the drag distance, so a click still reaches the control
        DragHandler {
            id: bodyDrag
            target: null
            acceptedButtons: Qt.LeftButton
            enabled: !Plasmoid.immutable && !frame.moving
            cursorShape: Qt.SizeAllCursor
            onActiveChanged: active ? frame.beginMove() : frame.endMove()
            onActiveTranslationChanged: {
                if (active && frame.cont)
                    frame.placeAt(frame.moveOrigin.x + activeTranslation.x,
                                  frame.moveOrigin.y + activeTranslation.y);
            }
        }

        // The size grip of a resizable gadget, in its lower right corner:
        // Windows 7's six dots, shown while the pointer is over the gadget
        MouseArea {
            id: sizeGrip
            z: 1000
            visible: frame.resizable && !Plasmoid.immutable
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 14 * frame.u
            height: 14 * frame.u
            hoverEnabled: true
            preventStealing: true // not a move of the gadget
            cursorShape: Qt.SizeFDiagCursor
            property point start
            property size startSize
            onPressed: mouse => {
                start = mapToItem(null, mouse.x, mouse.y);
                frame.beginResize();
                startSize = Qt.size(frame.resizeWidth, frame.resizeHeight);
            }
            onPositionChanged: mouse => {
                if (!pressed)
                    return;
                const p = mapToItem(null, mouse.x, mouse.y);
                frame.resizeTo(startSize.width + (p.x - start.x) / frame.u,
                               startSize.height + (p.y - start.y) / frame.u);
            }
            onReleased: frame.endResize()
            onCanceled: frame.endResize()

            Repeater {
                model: [[8, 0], [4, 4], [8, 4], [0, 8], [4, 8], [8, 8]]
                Item {
                    required property var modelData
                    x: (modelData[0] + 2) * frame.u
                    y: (modelData[1] + 2) * frame.u
                    opacity: frame.hovered ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }
                    Rectangle { x: frame.u; y: frame.u; width: 2 * frame.u; height: width; color: "#a0000000" }
                    Rectangle { width: 2 * frame.u; height: width; color: "#e0ffffff" }
                }
            }
        }
    }

    // ---------------------------------------------------------------- strip
    // Windows 7's gadget toolbar: a dark slate column 19 px wide, 3 px to the
    // right of the gadget, top aligned; 20 px cells with hairline separators,
    // white glyphs (close, size, wrench) and a dotted drag grip.
    component StripButton: Item {
        id: sb
        signal clicked()
        property alias tip: tipArea.mainText
        width: frame.stripWidth
        height: 20 * frame.u
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2 * frame.u
            radius: 2 * frame.u
            color: sbArea.pressed ? "#30ffffff" : sbArea.containsMouse ? "#22ffffff" : "transparent"
        }
        MouseArea {
            id: sbArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: sb.clicked()
        }
        PlasmaCore.ToolTipArea { id: tipArea; anchors.fill: parent }
    }
    component StripLine: Rectangle {
        x: 3 * frame.u
        width: frame.stripWidth - 6 * frame.u
        height: Math.max(1, frame.u)
        color: "#4a5868"
    }

    Rectangle {
        id: strip
        x: frame.bodyWidth + 3 * frame.u
        width: frame.stripWidth
        height: column.implicitHeight + 2 * frame.u
        radius: 3 * frame.u
        opacity: frame.hovered ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }
        gradient: Gradient {
            GradientStop { position: 0; color: "#e6283442" }
            GradientStop { position: 1; color: "#e61c2632" }
        }
        border.color: "#a0485462"
        border.width: Math.max(1, frame.u)

        Column {
            id: column
            y: frame.u
            StripButton {
                tip: i18n("Close")
                onClicked: frame.closeGadget()
                Shape { // bold white X
                    anchors.centerIn: parent
                    width: 9 * frame.u; height: width
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "white"; strokeWidth: 2.6 * frame.u; fillColor: "transparent"
                        capStyle: ShapePath.FlatCap
                        startX: 0; startY: 0
                        PathLine { x: 9 * frame.u; y: 9 * frame.u }
                        PathMove { x: 9 * frame.u; y: 0 }
                        PathLine { x: 0; y: 9 * frame.u }
                    }
                }
            }
            StripLine { visible: frame.sizeToggle }
            StripButton {
                visible: frame.sizeToggle
                tip: frame.large ? i18n("Smaller size") : i18n("Larger size")
                onClicked: frame.setLarge(!frame.large)
                Item { // a box with a diagonal arrow, pointing out (larger) or in (smaller)
                    anchors.centerIn: parent
                    width: 10 * frame.u; height: width
                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"; border.color: "white"; border.width: 1.5 * frame.u
                    }
                    Shape {
                        anchors.fill: parent
                        rotation: frame.large ? 180 : 0
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: "white"; strokeWidth: 1.6 * frame.u; fillColor: "transparent"
                            startX: 2.5 * frame.u; startY: 7.5 * frame.u
                            PathLine { x: 7.5 * frame.u; y: 2.5 * frame.u }
                        }
                        ShapePath {
                            strokeColor: "transparent"; fillColor: "white"
                            startX: 8.5 * frame.u; startY: 1.5 * frame.u
                            PathLine { x: 8.5 * frame.u; y: 6 * frame.u }
                            PathLine { x: 4 * frame.u; y: 1.5 * frame.u }
                        }
                    }
                }
            }
            StripLine { visible: frame.hasOptions }
            StripButton {
                visible: frame.hasOptions
                tip: i18n("Options")
                onClicked: frame.showOptions()
                Shape { // wrench: open jaw at the top right, handle to the bottom left
                    anchors.centerIn: parent
                    width: 12 * frame.u; height: width
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "white"; strokeWidth: 3 * frame.u; fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        startX: 1.8 * frame.u; startY: 10.2 * frame.u
                        PathLine { x: 6.4 * frame.u; y: 5.6 * frame.u }
                    }
                    ShapePath {
                        strokeColor: "transparent"; fillColor: "white"
                        fillRule: ShapePath.OddEvenFill
                        PathAngleArc { centerX: 8 * frame.u; centerY: 4 * frame.u; radiusX: 3.8 * frame.u; radiusY: 3.8 * frame.u; startAngle: 0; sweepAngle: 360 }
                    }
                    ShapePath { // the jaw's notch
                        strokeColor: "transparent"; fillColor: "#232e3b"
                        startX: 8.2 * frame.u; startY: 3.8 * frame.u
                        PathLine { x: 10.6 * frame.u; y: -0.6 * frame.u }
                        PathLine { x: 12.6 * frame.u; y: 1.4 * frame.u }
                        PathLine { x: 8.2 * frame.u; y: 3.8 * frame.u }
                    }
                }
            }
            StripLine {}
            Item { // drag grip: 3 x 4 dots
                width: frame.stripWidth
                height: 18 * frame.u
                Grid {
                    anchors.centerIn: parent
                    columns: 3
                    spacing: 1.5 * frame.u
                    Repeater {
                        model: 12
                        Rectangle { width: 2 * frame.u; height: width; color: "#9aa6b4" }
                    }
                }
                MouseArea {
                    id: gripArea
                    property bool drag: false
                    property point start
                    anchors.fill: parent
                    preventStealing: true
                    cursorShape: Qt.SizeAllCursor
                    onPressed: mouse => {
                        start = mapToItem(null, mouse.x, mouse.y);
                        drag = false;
                    }
                    onPositionChanged: mouse => {
                        const p = mapToItem(null, mouse.x, mouse.y);
                        const dx = p.x - start.x, dy = p.y - start.y;
                        if (!drag) {
                            if (Math.abs(dx) + Math.abs(dy) < Qt.styleHints.startDragDistance
                                || !frame.beginMove())
                                return;
                            drag = true;
                        }
                        frame.placeAt(frame.moveOrigin.x + dx, frame.moveOrigin.y + dy);
                    }
                    function finish() {
                        if (drag) {
                            drag = false;
                            frame.endMove();
                        }
                    }
                    onReleased: finish()
                    onCanceled: finish()
                }
            }
        }
    }

    // ----------------------------------------------------------------- menu
    // Windows 7's gadget menu: Add gadgets... | Move | Always on top, Size >,
    // Opacity > | Options, Close gadget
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
        PlasmaExtras.MenuItem { separator: true }
        PlasmaExtras.MenuItem {
            text: i18n("Move")
            enabled: !Plasmoid.immutable
            onClicked: frame.moving = true
        }
        PlasmaExtras.MenuItem { separator: true }
        PlasmaExtras.MenuItem {
            // Plasma keeps desktop widgets under windows; there is no per-widget
            // "on top" layer, so this stays as in Windows 7 but cannot be ticked
            text: i18n("Always on top")
            checkable: true
            enabled: false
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
        PlasmaExtras.MenuItem { separator: true }
        PlasmaExtras.MenuItem {
            text: i18n("Options")
            visible: frame.hasOptions
            onClicked: frame.showOptions()
        }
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
            property bool started: false
            focus: true // for Escape
            onPositionChanged: mouse => {
                if (!started)
                    started = frame.beginMove();
                if (!started)
                    return;
                const p = mapToItem(cont.parent, mouse.x, mouse.y);
                frame.placeAt(p.x - frame.bodyWidth / 2, p.y - frame.bodyHeight / 2);
            }
            function finish() {
                frame.moving = false;
                if (started)
                    frame.endMove();
            }
            onClicked: finish()
            Keys.onEscapePressed: finish()
        }
    }
}
