/*
    Win7Nux desktop gadgets: the frame every gadget shares (copied into each
    gadget's contents/ui/gadget/ when it is installed).

    - frameless body with the gadget's own artwork
    - on hover, a small vertical strip at the right edge: close, lock, larger
      or smaller size (where the gadget has one), options (where it has
      some), drag grip
    - drag the body or the grip to move the gadget anywhere on the desktop; a
      press on one of the gadget's own controls goes to that control
    - right click: Add gadgets..., Move, Size, Lock size, Cover
      only, Opacity, Open, Options, Close gadget (Windows 7's order)
    - opacity (20-100 %) applies while the pointer is not over the gadget
    - the desktop's box for the gadget follows its size, smaller as well as
      larger
    - sizes change by dragging any edge or corner, unless the gadget is locked
      (Plasmoid.configuration.locked): then no size changes at all, collapsing
      included; moving stays. Three ways a gadget takes its size:
        zoomable:    its design is zoomed as a whole (zoom, 50-300 %)
        resizable:   it lays itself out at panelWidth x panelHeight, gadget px
        collapsible: when collapsed (collapsed) its body is a square of
                     collapsedSize, gadget px, and the gadget shows only what
                     it draws there (its cover)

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
    readonly property bool large: sizeToggle && !!Plasmoid.configuration.large   // the larger design, with sizeToggle only
    property bool hasOptions: false
    // the three ways a gadget takes its size (see the header)
    property bool zoomable: false
    property bool resizable: false
    property bool collapsible: false
    property size minimumBodySize: Qt.size(100, 84)      // gadget px, resizable
    property size maximumBodySize: Qt.size(4000, 4000)
    property real collapsedMin: 96                       // gadget px
    property real collapsedMax: 1000
    property real collapseSide: 0                        // gadget px: the cover's size, to collapse to
    property bool openable: false                        // an "open" item in the menu
    property bool openEnabled: true
    property string openText: ""
    signal openRequested()
    signal edgeGripClicked(real x, real y)   // an edge grip clicked without dragging (frame coords): a body click the grip covered

    // while an edge or a corner is being dragged
    property bool resizing: false
    property real resizeWidth: 0                         // gadget px
    property real resizeHeight: 0
    property real resizeSide: 0                          // gadget px, collapsed
    property real resizeZoom: 100                        // percent
    property real startW: 0                              // device px, at the press
    property real startH: 0
    property real startX: 0
    property real startY: 0
    property real startZoom: 100
    function clampSize(v, lo, hi) { return Math.max(lo, Math.min(hi, v || 0)); }

    // A gadget drawn at a fixed design (in its own units) keeps the design's shape: the
    // box is the design scaled as a whole, so the drawing fills it and the strip and the
    // edges sit on the drawing. panelHeight is then the scale: the design's full height in
    // gadget px. designHeightNow is the design's height in its present state (a shorter
    // one, say, without lyrics). design 0 x 0: the free box, as before.
    property size design: Qt.size(0, 0)
    property real designHeightNow: design.height
    readonly property bool fixedDesign: resizable && design.width > 0 && design.height > 0
    readonly property real scaleMin: Math.max(minimumBodySize.width / Math.max(1, design.width),
                                              minimumBodySize.height / Math.max(1, design.height))
    readonly property real scaleMax: Math.min(maximumBodySize.width / Math.max(1, design.width),
                                              maximumBodySize.height / Math.max(1, design.height))
    readonly property real fixedScale: fixedDesign
        ? clampSize(Plasmoid.configuration.panelHeight / design.height, scaleMin, scaleMax) : 0
    property real resizeScale: 0
    readonly property real scaleNow: resizing ? resizeScale : fixedScale

    readonly property bool sizeLocked: !!Plasmoid.configuration.locked || Plasmoid.immutable
    readonly property bool lockable: zoomable || resizable || collapsible || sizeToggle
    readonly property bool canResize: (zoomable || resizable || collapsible) && !sizeLocked
    readonly property bool collapsed: collapsible && !!Plasmoid.configuration.collapsed

    // The body's own size, device px: the design of a zoomable gadget, the
    // size a resizable one lays itself out at, or the square of a collapsed one
    function sideNow() {
        return resizing ? resizeSide : clampSize(Plasmoid.configuration.collapsedSize, collapsedMin, collapsedMax);
    }
    property real bodyWidth: collapsed ? sideNow() * u
        : !resizable ? 130 * u
        : fixedDesign ? design.width * scaleNow * u
        : (resizing ? resizeWidth : clampSize(Plasmoid.configuration.panelWidth, minimumBodySize.width, maximumBodySize.width)) * u
    property real bodyHeight: collapsed ? sideNow() * u
        : !resizable ? 130 * u
        : fixedDesign ? designHeightNow * scaleNow * u
        : (resizing ? resizeHeight : clampSize(Plasmoid.configuration.panelHeight, minimumBodySize.height, maximumBodySize.height)) * u
    // a zoomable gadget is drawn at its zoom, percent: 50 to 300
    readonly property real zoomPercent: zoomable ? clampSize(resizing ? resizeZoom : Plasmoid.configuration.zoom, 50, 300) : 100
    readonly property real zoomScale: zoomPercent / 100
    readonly property real dispWidth: bodyWidth * zoomScale
    readonly property real dispHeight: bodyHeight * zoomScale
    // A gadget expanding its content can reserve its final height once.
    property real layoutBodyHeight: bodyHeight
    property int sizeAnimDuration: 180   // ms for a body size change (collapse, expand); 0 turns it off
    Behavior on bodyWidth {
        enabled: !frame.resizing && frame.sizeAnimDuration > 0
        NumberAnimation { duration: frame.sizeAnimDuration; easing.type: Easing.InOutCubic }
    }
    Behavior on bodyHeight {
        enabled: !frame.resizing && frame.sizeAnimDuration > 0
        NumberAnimation { duration: frame.sizeAnimDuration; easing.type: Easing.InOutCubic }
    }
    // the toolbar strip follows the card's scale, clamped so it stays tappable
    readonly property real stripScale: fixedDesign ? Math.max(0.6, Math.min(1, scaleNow))
        : zoomable ? Math.max(0.6, Math.min(1, zoomScale)) : 1
    readonly property real stripWidth: 19 * u * stripScale
    readonly property bool hovered: hover.hovered || moving || dragging || resizing
    readonly property bool dragging: menuArea.moveDrag || gripArea.drag
    property bool moving: false
    default property alias content: body.data

    implicitWidth: dispWidth + stripWidth + 3 * u
    implicitHeight: Math.max(layoutBodyHeight * zoomScale, 84 * u)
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
    function updateContainer() {
        cont = findContainer();
        // no press-and-hold edit handles: gadgets have their own strip
        if (cont)
            cont.editModeCondition = 1; // ItemContainer.Manual
        fitContainer();
    }
    Component.onCompleted: Qt.callLater(updateContainer)
    onParentChanged: Qt.callLater(updateContainer)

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

    function toggleLock() {
        Plasmoid.configuration.locked = !Plasmoid.configuration.locked;
    }
    function setLarge(value) {
        if (sizeToggle && !sizeLocked && value !== Plasmoid.configuration.large)
            Plasmoid.configuration.large = value;
    }
    // Collapsing takes the cover's size, so the cover is what is left
    function setCollapsed(on) {
        if (!collapsible || sizeLocked || on === collapsed)
            return;
        if (on && collapseSide > 0)
            Plasmoid.configuration.collapsedSize = Math.round(collapseSide);
        Plasmoid.configuration.collapsed = on;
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

    // Resizing. The edge or corner pulled moves, the opposite one stays put:
    // the box leaves the grid while it changes, and the size is kept inside
    // the gadget's limits. ex and ey: -1 for the left or top edge, 1 for the
    // right or bottom one, 0 for the sides not pulled; dx and dy are the
    // pointer's move since the press, device px.
    function beginResize() {
        if (!canResize || !cont || resizing)
            return false;
        startW = dispWidth;
        startH = dispHeight;
        startX = cont.x;
        startY = cont.y;
        resizeWidth = bodyWidth / u;
        resizeHeight = bodyHeight / u;
        resizeSide = bodyWidth / u;
        resizeScale = fixedScale;
        if (fixedDesign) {          // the stored height is the design's full one, not the present state's
            resizeWidth = Math.round(design.width * fixedScale);     // whole: the config holds Ints
            resizeHeight = Math.round(design.height * fixedScale);
        }
        startZoom = zoomPercent;
        resizeZoom = zoomPercent;
        resizing = true;
        if (cont.layout && cont.layout.itemIsManaged(cont))
            cont.layout.releaseSpace(cont);
        return true;
    }
    function resizeBy(ex, ey, dx, dy) {
        if (!resizing)
            return;
        const axes = (ex !== 0 ? 1 : 0) + (ey !== 0 ? 1 : 0);
        if (collapsed) {
            // a square: the distance the edge moved, the mean of two for a corner
            const d = (ex * dx + ey * dy) / axes;
            resizeSide = Math.round(clampSize((startW + d) / u, collapsedMin, collapsedMax));
        } else if (fixedDesign) {
            // the scale follows the edges pulled: a side sets the width, a top or bottom
            // edge the height, a corner the mean of both; the drawing keeps its shape
            const sw = (startW + ex * dx) / u / design.width;
            const sh = (startH + ey * dy) / u / designHeightNow;
            const s = ex !== 0 && ey !== 0 ? (sw + sh) / 2 : (ex !== 0 ? sw : sh);
            resizeScale = clampSize(s, scaleMin, scaleMax);
            resizeWidth = Math.round(design.width * resizeScale);
            resizeHeight = Math.round(design.height * resizeScale);
        } else if (resizable) {
            resizeWidth = Math.round(clampSize((startW + ex * dx) / u, minimumBodySize.width, maximumBodySize.width));
            resizeHeight = Math.round(clampSize((startH + ey * dy) / u, minimumBodySize.height, maximumBodySize.height));
        } else if (zoomable) {
            // the design is zoomed by the mean change of the sides pulled
            const fx = ex !== 0 ? ex * dx / Math.max(1, startW) : 0;
            const fy = ey !== 0 ? ey * dy / Math.max(1, startH) : 0;
            resizeZoom = Math.round(clampSize(startZoom * (1 + (fx + fy) / axes), 50, 300));
        }
        // the box now, and the opposite side kept where it was
        const w = collapsed ? resizeSide * u : fixedDesign ? design.width * resizeScale * u : resizable ? resizeWidth * u : bodyWidth * resizeZoom / 100;
        const h = collapsed ? resizeSide * u : fixedDesign ? designHeightNow * resizeScale * u : resizable ? resizeHeight * u : bodyHeight * resizeZoom / 100;
        if (cont) {
            if (ex < 0)
                cont.x = startX + (startW - w);
            if (ey < 0)
                cont.y = startY + (startH - h);
            cont.width = implicitWidth + cont.leftPadding + cont.rightPadding;
            cont.height = implicitHeight + cont.topPadding + cont.bottomPadding;
        }
    }
    function endResize(commit) {
        if (!resizing)
            return;
        if (commit && !sizeLocked) {
            if (collapsed)
                Plasmoid.configuration.collapsedSize = resizeSide;
            else if (resizable) {
                Plasmoid.configuration.panelWidth = resizeWidth;
                Plasmoid.configuration.panelHeight = resizeHeight;
            } else if (zoomable)
                Plasmoid.configuration.zoom = resizeZoom;
        } else if (cont) {
            cont.x = startX;
            cont.y = startY;
        }
        resizing = false;
        endMove();
    }

    // The body's own mouse area. A right click opens the menu; a left drag
    // moves the gadget, from anywhere on the body that none of the gadget's own
    // controls takes (they are stacked above it). The edges and corners below
    // are resize handles, stacked above this area too.
    MouseArea {
        id: menuArea
        x: 0; y: 0
        width: frame.dispWidth; height: frame.dispHeight   // the zoomed body
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: moveDrag ? Qt.SizeAllCursor : Qt.ArrowCursor
        property point start           // scene position at the left press
        property bool leftDown: false
        property bool moveDrag: false  // the gadget is being dragged
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton) {
                menu.visualParent = menuArea;
                menu.open(mouse.x, mouse.y);
                return;
            }
            leftDown = true;
            moveDrag = false;
            start = mapToItem(null, mouse.x, mouse.y);
        }
        onPositionChanged: mouse => {
            if (!leftDown || Plasmoid.immutable)
                return;
            const p = mapToItem(null, mouse.x, mouse.y);
            const dx = p.x - start.x, dy = p.y - start.y;
            if (!moveDrag) {
                if (Math.abs(dx) + Math.abs(dy) < Qt.styleHints.startDragDistance || !frame.beginMove())
                    return;
                moveDrag = true;
            }
            frame.placeAt(frame.moveOrigin.x + dx, frame.moveOrigin.y + dy);
        }
        function finish() {
            leftDown = false;
            if (moveDrag) {
                moveDrag = false;
                frame.endMove();
            }
        }
        onReleased: finish()
        onCanceled: finish()
    }

    Item {
        id: body
        width: frame.bodyWidth
        height: frame.bodyHeight
        scale: frame.zoomScale
        transformOrigin: Item.TopLeft
        opacity: frame.hovered ? 1 : Math.max(0.2, Plasmoid.configuration.opacity / 100)
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.shortDuration } }
    }

    // ------------------------------------------------------- edges, corners
    // Strips along the four edges and the corners that resize the gadget
    // while it is not locked. The lower right corner is the grip: Windows
    // 7's six dots, shown while the pointer is over the gadget.
    component EdgeGrip: MouseArea {
        id: eg
        property int ex: 0       // -1 left, 1 right, 0 not pulled sideways
        property int ey: 0       // -1 top, 1 bottom, 0 not pulled up or down
        property point start
        property bool dragged: false   // the resize actually started (the pointer passed the drag distance)
        visible: frame.canResize
        enabled: frame.canResize
        hoverEnabled: true
        preventStealing: true   // not a move of the gadget
        cursorShape: ex !== 0 && ey !== 0 ? (ex * ey > 0 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor)
                                          : (ex !== 0 ? Qt.SizeHorCursor : Qt.SizeVerCursor)
        onPressed: mouse => {
            start = mapToItem(null, mouse.x, mouse.y);
            dragged = false;
        }
        onPositionChanged: mouse => {
            if (!pressed)
                return;
            const p = mapToItem(null, mouse.x, mouse.y);
            if (!dragged) {
                // a click that never became a drag belongs to the gadget below the grip
                if (Math.abs(p.x - start.x) + Math.abs(p.y - start.y) < Qt.styleHints.startDragDistance)
                    return;
                if (!frame.beginResize())
                    return;
                dragged = true;
            }
            frame.resizeBy(eg.ex, eg.ey, p.x - start.x, p.y - start.y);
        }
        onReleased: mouse => {
            if (dragged) {
                frame.endResize(true);
            } else {
                const f = eg.mapToItem(frame, mouse.x, mouse.y);
                frame.edgeGripClicked(f.x, f.y);
            }
        }
        onCanceled: if (dragged) frame.endResize(false)
    }
    EdgeGrip {
        ex: -1
        x: 0; y: 6 * frame.u
        width: 5 * frame.u; height: Math.max(0, frame.dispHeight - 12 * frame.u)
    }
    EdgeGrip {
        ex: 1
        x: Math.max(0, frame.dispWidth - 5 * frame.u); y: 6 * frame.u
        width: 5 * frame.u; height: Math.max(0, frame.dispHeight - 12 * frame.u)
    }
    EdgeGrip {
        ey: -1
        x: 6 * frame.u; y: 0
        width: Math.max(0, frame.dispWidth - 12 * frame.u); height: 5 * frame.u
    }
    EdgeGrip {
        ey: 1
        x: 6 * frame.u; y: Math.max(0, frame.dispHeight - 5 * frame.u)
        width: Math.max(0, frame.dispWidth - 12 * frame.u); height: 5 * frame.u
    }
    EdgeGrip {
        ex: -1; ey: -1
        x: 0; y: 0; width: 8 * frame.u; height: 8 * frame.u
    }
    EdgeGrip {
        ex: 1; ey: -1
        x: Math.max(0, frame.dispWidth - 8 * frame.u); y: 0
        width: 8 * frame.u; height: 8 * frame.u
    }
    EdgeGrip {
        ex: -1; ey: 1
        x: 0; y: Math.max(0, frame.dispHeight - 8 * frame.u)
        width: 8 * frame.u; height: 8 * frame.u
    }
    EdgeGrip {
        id: sizeGrip
        ex: 1; ey: 1
        x: Math.max(0, frame.dispWidth - 14 * frame.u); y: Math.max(0, frame.dispHeight - 14 * frame.u)
        width: 14 * frame.u; height: 14 * frame.u
        Repeater {
            model: [[8, 0], [4, 4], [8, 4], [0, 8], [4, 8], [8, 8]]
            Item {
                required property var modelData
                // scaled with the strip: at a small card size the dots pull in from the corner
                x: (modelData[0] + 2) * frame.u * frame.stripScale
                y: (modelData[1] + 2) * frame.u * frame.stripScale
                opacity: frame.hovered ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }
                Rectangle { x: frame.u * frame.stripScale; y: frame.u * frame.stripScale; width: 2 * frame.u * frame.stripScale; height: width; color: "#a0000000" }
                Rectangle { width: 2 * frame.u * frame.stripScale; height: width; color: "#e0ffffff" }
            }
        }
    }

    // ---------------------------------------------------------------- strip
    // Windows 7's gadget toolbar: a dark slate column 19 px wide, 3 px to the
    // right of the gadget, top aligned; 20 px cells with hairline separators,
    // white glyphs (close, lock, size, wrench) and a dotted drag grip.
    component StripButton: Item {
        id: sb
        signal clicked()
        property alias tip: tipArea.mainText
        width: frame.stripWidth
        height: 20 * frame.u
        opacity: enabled ? 1 : 0.35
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
        x: frame.dispWidth + 3 * frame.u
        width: 19 * frame.u
        scale: frame.stripScale
        transformOrigin: Item.TopLeft
        height: column.implicitHeight + 2 * frame.u
        radius: 3 * frame.u
        opacity: frame.hovered ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }
        gradient: Gradient {
            GradientStop { position: 0; color: "#b3283442" }
            GradientStop { position: 1; color: "#b31c2632" }
        }
        border.color: "#66485462"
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
            StripButton {
                visible: frame.lockable
                tip: Plasmoid.configuration.locked ? i18n("Unlock size") : i18n("Lock size")
                onClicked: frame.toggleLock()
                Item { // a padlock: shut while the size is locked
                    anchors.centerIn: parent
                    width: 10 * frame.u; height: width
                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: "transparent"; fillColor: "white"
                            startX: 0; startY: 4.6 * frame.u
                            PathLine { x: 10 * frame.u; y: 4.6 * frame.u }
                            PathLine { x: 10 * frame.u; y: 11 * frame.u }
                            PathLine { x: 0; y: 11 * frame.u }
                        }
                        ShapePath {
                            strokeColor: "white"; strokeWidth: 1.6 * frame.u; fillColor: "transparent"
                            capStyle: ShapePath.FlatCap
                            startX: 2.6 * frame.u; startY: 4.6 * frame.u
                            PathLine { x: 2.6 * frame.u; y: 3 * frame.u }
                            PathAngleArc { centerX: 5 * frame.u; centerY: 3 * frame.u; radiusX: 2.4 * frame.u; radiusY: 2.4 * frame.u; startAngle: 180; sweepAngle: 180 }
                        }
                    }
                    Shape { // the right leg, only when shut
                        anchors.fill: parent
                        visible: !!Plasmoid.configuration.locked
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: "white"; strokeWidth: 1.6 * frame.u; fillColor: "transparent"
                            capStyle: ShapePath.FlatCap
                            startX: 7.4 * frame.u; startY: 3 * frame.u
                            PathLine { x: 7.4 * frame.u; y: 4.6 * frame.u }
                        }
                    }
                }
            }
            StripLine { visible: frame.sizeToggle }
            StripButton {
                visible: frame.sizeToggle
                enabled: !frame.sizeLocked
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
    // Gadget menu: Add gadgets... | Move | Size >,
    // Lock size, Cover only, Opacity > | Open, Options, Close gadget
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
            id: sizeItem
            visible: frame.sizeToggle
            enabled: !frame.sizeLocked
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
            visible: frame.lockable
            text: i18n("Lock size")
            checkable: true
            checked: !!Plasmoid.configuration.locked
            onClicked: frame.toggleLock()
        }
        PlasmaExtras.MenuItem {
            visible: frame.collapsible
            enabled: !frame.sizeLocked
            text: i18n("Cover only")
            checkable: true
            checked: frame.collapsed
            onClicked: frame.setCollapsed(!frame.collapsed)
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
            visible: frame.openable
            enabled: frame.openEnabled
            text: frame.openText
            onClicked: frame.openRequested()
        }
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
        onLoaded: Qt.callLater(() => { if (item) item.forceActiveFocus(Qt.OtherFocusReason); })
        sourceComponent: MouseArea {
            parent: frame.Window.contentItem
            anchors.fill: parent
            hoverEnabled: true
            z: 1e6
            cursorShape: Qt.SizeAllCursor
            property bool started: false
            onPositionChanged: mouse => {
                if (!started)
                    started = frame.beginMove();
                if (!started || !frame.cont)
                    return;
                const p = mapToItem(frame.cont.parent, mouse.x, mouse.y);
                frame.placeAt(p.x - frame.bodyWidth / 2, p.y - frame.bodyHeight / 2);
            }
            function finish(cancel) {
                if (started && cancel && frame.cont)
                    frame.placeAt(frame.moveOrigin.x, frame.moveOrigin.y);
                if (started)
                    frame.endMove();
                frame.moving = false;
            }
            onClicked: finish(false)
            Keys.onEscapePressed: finish(true)
        }
    }
}
