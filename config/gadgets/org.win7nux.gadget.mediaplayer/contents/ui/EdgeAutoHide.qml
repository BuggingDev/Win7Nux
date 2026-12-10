// SPDX-License-Identifier: MIT
import QtQuick
import org.kde.plasma.core as PlasmaCore
import "gadget" as Gadget

Item {
    id: dock
    required property Gadget.GadgetFrame gadget
    required property bool idle
    required property bool interacting
    required property real unit
    required property int duration
    property bool tooltips: true

    readonly property Item viewport: gadget.Window.contentItem
    readonly property Item desktop: gadget.cont ? gadget.cont.parent : null
    readonly property bool editing: !!gadget.cont?.layout?.editMode
    readonly property bool canHide: idle && !editing && !!plan
    property var plan: null
    property bool parked: false
    property real progress: parked ? 1 : 0
    readonly property bool tuckedAway: parked && progress === 1
    readonly property real offsetX: plan ? progress * plan.dx : 0
    readonly property real offsetY: plan ? progress * plan.dy : 0

    Behavior on progress {
        NumberAnimation { duration: dock.duration; easing.type: Easing.InOutCubic }
    }

    function edgePlan(card, bounds, viewportWidth, viewportHeight, u) {
        const right = bounds.x + bounds.width;
        const bottom = bounds.y + bounds.height;
        const distances = [
            Math.max(0, card.x - bounds.x),
            Math.max(0, right - card.x - card.width),
            Math.max(0, card.y - bounds.y),
            Math.max(0, bottom - card.y - card.height)
        ];
        const edge = distances.indexOf(Math.min(...distances));
        const horizontal = edge >= 2;
        const tabWidth = Math.min(bounds.width, (horizontal ? 42 : 12) * u);
        const tabHeight = Math.min(bounds.height, (horizontal ? 12 : 42) * u);
        const centeredX = card.x + (card.width - tabWidth) / 2;
        const centeredY = card.y + (card.height - tabHeight) / 2;
        return {
            dx: edge === 0 ? -card.x - card.width - u : edge === 1 ? viewportWidth - card.x + u : 0,
            dy: edge === 2 ? -card.y - card.height - u : edge === 3 ? viewportHeight - card.y + u : 0,
            x: horizontal ? Math.max(bounds.x, Math.min(centeredX, right - tabWidth))
                          : edge === 0 ? bounds.x : right - tabWidth,
            y: horizontal ? edge === 2 ? bounds.y : bottom - tabHeight
                          : Math.max(bounds.y, Math.min(centeredY, bottom - tabHeight)),
            width: tabWidth, height: tabHeight, horizontal: horizontal
        };
    }

    function updatePlan() {
        if (!viewport || !desktop || !gadget.parent || viewport.width <= 0 || viewport.height <= 0) {
            plan = null;
            return;
        }
        // Read the layout position from the parent so the translation never feeds
        // back into geometry or changes the location saved by Plasma.
        const original = gadget.parent.mapToItem(viewport, Qt.rect(gadget.x, gadget.y,
            Math.max(gadget.width, gadget.implicitWidth), Math.max(gadget.height, gadget.implicitHeight, gadget.dispHeight)));
        const work = desktop.mapToItem(viewport, Qt.rect(0, 0, desktop.width, desktop.height));
        const left = Math.max(0, work.x), top = Math.max(0, work.y);
        const width = Math.min(viewport.width, work.x + work.width) - left;
        const height = Math.min(viewport.height, work.y + work.height) - top;
        if (width <= 0 || height <= 0) {
            plan = null;
            return;
        }
        const next = edgePlan(original, Qt.rect(left, top, width, height), viewport.width, viewport.height, unit);
        const origin = viewport.mapToItem(gadget.parent, 0, 0);
        const offset = viewport.mapToItem(gadget.parent, next.dx, next.dy);
        next.dx = offset.x - origin.x;
        next.dy = offset.y - origin.y;
        plan = next;
    }

    function scheduleHide() {
        hideDelay.stop();
        if (!canHide)
            parked = false;
        else if (!parked && !interacting) {
            hideDelay.interval = 1200;
            hideDelay.start();
        }
    }

    function reveal() {
        parked = false;
        if (canHide) {
            hideDelay.interval = 3800;
            hideDelay.restart();
        }
    }

    onCanHideChanged: scheduleHide()
    onInteractingChanged: scheduleHide()
    onViewportChanged: Qt.callLater(updatePlan)
    onDesktopChanged: Qt.callLater(updatePlan)
    onUnitChanged: Qt.callLater(updatePlan)
    Component.onCompleted: Qt.callLater(updatePlan)

    Connections {
        target: dock.gadget
        function onXChanged() { Qt.callLater(dock.updatePlan); }
        function onYChanged() { Qt.callLater(dock.updatePlan); }
        function onWidthChanged() { Qt.callLater(dock.updatePlan); }
        function onHeightChanged() { Qt.callLater(dock.updatePlan); }
        function onImplicitWidthChanged() { Qt.callLater(dock.updatePlan); }
        function onImplicitHeightChanged() { Qt.callLater(dock.updatePlan); }
        function onParentChanged() { Qt.callLater(dock.updatePlan); }
    }
    Connections {
        target: dock.gadget.cont
        function onXChanged() { Qt.callLater(dock.updatePlan); }
        function onYChanged() { Qt.callLater(dock.updatePlan); }
    }
    Connections {
        target: dock.desktop
        function onXChanged() { Qt.callLater(dock.updatePlan); }
        function onYChanged() { Qt.callLater(dock.updatePlan); }
        function onWidthChanged() { Qt.callLater(dock.updatePlan); }
        function onHeightChanged() { Qt.callLater(dock.updatePlan); }
    }
    Connections {
        target: dock.viewport
        function onWidthChanged() { Qt.callLater(dock.updatePlan); }
        function onHeightChanged() { Qt.callLater(dock.updatePlan); }
    }

    Timer {
        id: hideDelay
        onTriggered: if (dock.canHide && !dock.interacting) dock.parked = true
    }

    // Put the handle on the desktop itself, outside the moving card's input bounds.
    Loader {
        parent: dock.viewport
        active: !!dock.viewport && !!dock.plan && (dock.parked || dock.progress > 0)
        visible: active && dock.progress > 0.7
        enabled: dock.parked && visible
        opacity: Math.max(0, Math.min(1, (dock.progress - 0.7) / 0.3))
        x: dock.plan ? dock.plan.x : 0
        y: dock.plan ? dock.plan.y : 0
        width: dock.plan ? dock.plan.width : 0
        height: dock.plan ? dock.plan.height : 0
        z: 100

        sourceComponent: Rectangle {
            id: handle
            radius: 4 * dock.unit
            color: pointer.hovered || activeFocus ? "#e8417299" : "#d7243c54"
            border.color: activeFocus ? "#dbf4ff" : "#94c3def2"
            border.width: Math.max(1, dock.unit)
            activeFocusOnTab: enabled
            Accessible.role: Accessible.Button
            Accessible.name: i18n("Show Media Player")
            Accessible.onPressAction: dock.reveal()
            Keys.onReturnPressed: dock.reveal()
            Keys.onSpacePressed: dock.reveal()

            Rectangle {
                anchors.centerIn: parent
                width: dock.plan?.horizontal ? 16 * dock.unit : 2 * dock.unit
                height: dock.plan?.horizontal ? 2 * dock.unit : 16 * dock.unit
                radius: dock.unit
                color: "#c9e7f8"
            }
            PlasmaCore.ToolTipArea {
                anchors.fill: parent
                active: dock.tooltips
                mainText: i18n("Show Media Player")
                HoverHandler { id: pointer; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: dock.reveal() }
            }
        }
    }
}
