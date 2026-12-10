// SPDX-License-Identifier: MIT
import QtQuick
import "lyrics.js" as Lyrics

Item {
    id: panel
    required property var media
    required property var settings
    required property real unit
    readonly property real u: unit

    Rectangle {
        anchors.fill: parent
        radius: 10 * panel.u
        border.color: "#6588aecb"
        border.width: Math.max(1, panel.u)
        gradient: Gradient {
            GradientStop { position: 0; color: "#e51a3049" }
            GradientStop { position: 1; color: "#fb0b1828" }
        }
    }

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 13 * panel.u
        anchors.verticalCenter: sizing.verticalCenter
        anchors.right: sizing.left
        anchors.rightMargin: 6 * panel.u
        text: panel.media.lyricsPhase === "word" ? i18n("Word sync")
              : panel.media.lyricsPhase === "line" ? i18n("Line sync") : i18n("Lyrics")
        textFormat: Text.PlainText
        color: "#b7cde0"
        font.pixelSize: Math.max(8, 10 * panel.u)
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }
    Row {
        id: sizing
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 8 * panel.u
        spacing: 4 * panel.u
        visible: view.count > 0 && panel.media.cssOn(["mp-zoom"])
        LyricButton {
            unit: panel.u
            label: "A−"
            accessibleLabel: i18n("Smaller lyrics")
            ink: panel.media.cssColour(["mp-zoom"], ["color"], "#e4f2ff")
            textSize: panel.media.cssNumber(["mp-zoom"], "font-size", 10.5)
            enabled: panel.media.lyricZoom > 0.71
            onClicked: panel.media.setLyricScale(panel.media.lyricZoom - 0.1)
        }
        LyricButton {
            unit: panel.u
            label: "A+"
            accessibleLabel: i18n("Larger lyrics")
            ink: panel.media.cssColour(["mp-zoom"], ["color"], "#e4f2ff")
            textSize: panel.media.cssNumber(["mp-zoom"], "font-size", 10.5)
            enabled: panel.media.lyricZoom < 1.59
            onClicked: panel.media.setLyricScale(panel.media.lyricZoom + 0.1)
        }
    }
    Rectangle {
        x: 12 * panel.u
        y: 37 * panel.u
        width: parent.width - 2 * x
        height: Math.max(1, panel.u)
        color: "#366f9fbd"
    }

    ListView {
        id: view
        anchors.fill: parent
        anchors.topMargin: 43 * panel.u
        anchors.bottomMargin: (follow.visible ? 37 : 10) * panel.u
        anchors.leftMargin: 8 * panel.u
        anchors.rightMargin: 8 * panel.u
        model: panel.media.lines
        cacheBuffer: 0
        reuseItems: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: count > 0
        spacing: (3 + panel.settings.lyricSpacing) * panel.u
        readonly property bool tracking: panel.media.syncedLyrics && panel.media.lyricFollowing
        readonly property int sungIndex: count > 0 ? Math.min(count - 1, Math.max(0, panel.media.line)) : -1
        currentIndex: tracking ? sungIndex : -1
        preferredHighlightBegin: height * 0.3
        preferredHighlightEnd: height * 0.7
        highlightRangeMode: tracking ? ListView.ApplyRange : ListView.NoHighlightRange
        highlightFollowsCurrentItem: tracking
        highlight: Item {}
        highlightMoveDuration: 360 * panel.media.animK
        highlightMoveVelocity: -1
        onDragStarted: panel.media.lyricFollowing = false

        WheelHandler {
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            enabled: view.count > 0
            onWheel: event => {
                panel.media.lyricFollowing = false;
                view.cancelFlick();
                const distance = event.pixelDelta.y || event.angleDelta.y / 120 * 36 * panel.u;
                const top = view.originY;
                const bottom = top + Math.max(0, view.contentHeight - view.height);
                view.contentY = Math.max(top, Math.min(bottom, view.contentY - distance));
                event.accepted = true;
            }
        }

        delegate: Item {
            id: row
            required property int index
            required property var modelData
            readonly property bool current: index === panel.media.line && modelData.text !== ""
            readonly property bool seekable: panel.media.canSeek && panel.media.syncedLyrics && modelData.text !== ""
            readonly property bool wordSync: current && panel.media.lyricFollowing && modelData.words.length > 0
            readonly property int distance: Math.abs(index - Math.max(0, panel.media.line))
            readonly property var names: current ? ["mp-lyric-now", "mp-lyric"] : ["mp-lyric"]
            readonly property color ink: panel.media.cssColour(names, ["color"],
                current ? panel.settings.lyricSungColour : panel.settings.lyricColour)
            width: view.width
            height: lineText.implicitHeight + 10 * panel.u
            Accessible.role: seekable ? Accessible.Button : Accessible.StaticText
            Accessible.name: modelData.text
            Accessible.onPressAction: if (seekable) panel.media.seekLyric(index)

            function rgb(value) {
                return "#" + [value.r, value.g, value.b].map(channel => Math.round(channel * 255).toString(16).padStart(2, "0")).join("");
            }

            Rectangle {
                anchors.fill: parent
                radius: 5 * panel.u
                color: row.current ? "#345c8ab3" : rowHover.hovered ? "#294d7599" : "transparent"
            }
            Rectangle {
                visible: row.current
                x: 3 * panel.u
                y: 7 * panel.u
                width: Math.max(1, 2 * panel.u)
                height: Math.max(1, row.height - 14 * panel.u)
                radius: width / 2
                color: panel.media.glowColour
            }
            Text {
                id: lineText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 11 * panel.u
                anchors.rightMargin: 8 * panel.u
                anchors.topMargin: 5 * panel.u
                text: row.wordSync ? Lyrics.litWords(row.modelData.words, panel.media.lyricWord, row.rgb(row.ink), row.rgb(Qt.darker(row.ink, 1.85)))
                                   : row.modelData.text || "···"
                textFormat: row.wordSync ? Text.StyledText : Text.PlainText
                wrapMode: Text.Wrap
                horizontalAlignment: panel.media.alignOf(panel.media.cssAlign(row.names, panel.media.lyricAlignName))
                color: row.ink
                font.family: panel.media.cssFamily(row.names, panel.media.fontName)
                font.pixelSize: Math.max(9, panel.media.cssNumber(row.names, "font-size", 17) * panel.u * panel.media.lyricZoom)
                font.bold: panel.media.cssBold(row.names, row.current)
                font.italic: panel.media.cssItalic(row.names, false)
                opacity: panel.media.cssOpacity(row.names, 1) * (!panel.media.syncedLyrics || row.current ? 1
                    : panel.settings.lyricFarFade && panel.media.lyricFollowing ? Math.max(0.28, 0.82 - row.distance * 0.16) : 0.82)
                Behavior on opacity { NumberAnimation { duration: 150 * panel.media.animK } }
            }
            HoverHandler {
                id: rowHover
                enabled: row.seekable
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                enabled: row.seekable
                onTapped: panel.media.seekLyric(row.index)
            }
        }
    }

    Text {
        anchors.centerIn: parent
        width: parent.width - 30 * panel.u
        visible: view.count === 0
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        text: panel.media.lyricsPhase === "idle" || panel.media.lyricsPhase === "loading" ? i18n("Looking up lyrics…")
              : panel.media.lyricsPhase === "error" ? i18n("Lyrics service unavailable")
              : panel.media.lyricsPhase === "instrumental" ? i18n("Instrumental track") : i18n("Lyrics unavailable for this track")
        textFormat: Text.PlainText
        color: "#c7d8e8"
        font.pixelSize: Math.max(9, 13 * panel.u)
    }
    LyricButton {
        id: follow
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 7 * panel.u
        unit: panel.u
        label: i18n("Follow playback")
        selected: true
        visible: panel.media.syncedLyrics && view.count > 0 && !panel.media.lyricFollowing
        onClicked: {
            view.cancelFlick();
            panel.media.lyricFollowing = true;
            if (view.sungIndex >= 0)
                view.positionViewAtIndex(view.sungIndex, ListView.Center);
        }
    }
    LyricButton {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8 * panel.u
        unit: panel.u
        label: i18n("Try again")
        visible: panel.media.lyricsPhase === "error" || panel.media.lyricsPhase === "missing"
        onClicked: panel.media.retryLyrics()
    }
}
