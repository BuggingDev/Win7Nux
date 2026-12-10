/*
    Win7Nux Media Player gadget: the cover of what is playing at the top,
    Previous, Play/Pause and Next under it and the line of the lyrics being
    sung at the foot, on Windows Media Player 12's Now Playing blue, drawn in
    QML (no Media Player artwork): the cover in a thin light frame, or Media
    Player's glass note where there is none, and Media Player's box for
    Previous and Next with its round glass Play/Pause orb in the middle.
    Clicking the cover brings the player's window up.

    Its size is free: drag its lower right corner (or pick one in
    Personalize). Everything grows and shrinks with it, the cover taking the
    room that is left.

    The player followed is the one Plasma's media controls follow (MPRIS:
    music and video players, browsers): the one playing, else the last used.

    Lyrics: time-synced lyrics from LRCLIB (lrclib.net, free, no account),
    asked for with the track's title, artist, album and length, once per
    track, and remembered while Plasma runs. With "showLyrics" off (Options)
    nothing is asked. Where there are no synced lyrics the title and the
    artist are shown in their place. The line is worked out from the player's
    last reported position every 0.3 s, only while synced lyrics are shown
    and the track plays.
    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Shapes
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.mpris as Mpris
import "gadget" as Gadget

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    Mpris.Mpris2Model { id: mpris }
    readonly property var player: mpris.currentPlayer
    readonly property bool playing: !!player && player.playbackStatus === Mpris.PlaybackStatus.Playing
    readonly property string track: player ? player.track : ""
    readonly property string artist: player ? player.artist : ""
    readonly property string album: player ? player.album : ""
    readonly property real length: player ? player.length : 0      // µs
    readonly property string art: player ? player.artUrl : ""
    readonly property string nowPlaying: track && artist ? track + " – " + artist
                                                         : (track || (player ? player.identity : ""))

    // ------------------------------------------------------------- position
    // The player's last report, carried on by the clock while it plays
    property real basePos: 0            // µs
    property real baseAt: 0             // ms since the epoch
    property bool baseRunning: false
    function positionNow() {
        return baseRunning ? basePos + (Date.now() - baseAt) * 1000 * (player && player.rate > 0 ? player.rate : 1)
                           : basePos;
    }
    function rebase(pos) {
        basePos = pos;
        baseAt = Date.now();
        baseRunning = playing;
        syncLine();
    }
    Connections {
        target: root.player
        ignoreUnknownSignals: true
        function onPositionChanged() { root.rebase(root.player.position); }
    }
    onPlayerChanged: rebase(player ? player.position : 0)
    onPlayingChanged: {
        rebase(positionNow());
        if (player)
            player.updatePosition();
    }

    // --------------------------------------------------------------- lyrics
    readonly property string lrclib: "https://lrclib.net/api/"
    readonly property bool wantLyrics: Plasmoid.configuration.showLyrics
    property var lines: []              // [{t: ms, text}], in time order
    property int line: -1               // the one being sung
    property string lyricsKey: ""
    property var cache: ({})            // lyricsKey -> lines
    readonly property string lyric: line >= 0 && line < lines.length ? (lines[line].text || "♪") : ""

    onTrackChanged: Qt.callLater(lookUpLyrics)
    onArtistChanged: Qt.callLater(lookUpLyrics)
    onAlbumChanged: Qt.callLater(lookUpLyrics)
    onLengthChanged: Qt.callLater(lookUpLyrics)
    onWantLyricsChanged: Qt.callLater(lookUpLyrics)

    function lookUpLyrics() {
        const secs = Math.round(length / 1000000);
        const key = wantLyrics && track ? [artist, track, album, secs].join("\n") : "";
        if (key === lyricsKey)
            return;
        lyricsKey = key;
        lines = [];
        line = -1;
        if (player)
            player.updatePosition();    // another track: most likely back at the start
        if (!key)
            return;
        if (key in cache) {
            lines = cache[key];
            syncLine();
            return;
        }
        const found = synced => {
            if (key !== lyricsKey)
                return;                 // another track by now
            cache[key] = synced ? parseLrc(synced) : [];
            lines = cache[key];
            syncLine();
        };
        // A browser's title is often "Artist - Title (Official Video)", with
        // the channel as the artist
        let t = track, a = artist;
        const dash = t.indexOf(" - ");
        if (dash > 0 && !album) {
            a = t.slice(0, dash);
            t = t.slice(dash + 3);
        }
        t = tidy(t);
        a = tidy(a);
        const search = () => {
            getJson(lrclib + "search?track_name=" + encodeURIComponent(t)
                    + (a ? "&artist_name=" + encodeURIComponent(a) : ""), list => {
                const best = pick(list, secs);
                if (best || !a)
                    found(best);
                else
                    getJson(lrclib + "search?q=" + encodeURIComponent(t + " " + a), list2 => found(pick(list2, secs)));
            });
        };
        // the exact tags first, as music players give them
        if (album && secs > 0 && artist) {
            getJson(lrclib + "get?track_name=" + encodeURIComponent(track) + "&artist_name=" + encodeURIComponent(artist)
                    + "&album_name=" + encodeURIComponent(album) + "&duration=" + secs, hit => {
                if (hit && hit.syncedLyrics)
                    found(hit.syncedLyrics);
                else
                    search();
            });
        } else {
            search();
        }
    }
    // without "(Official Video)", "[Lyrics]", "(feat. ...)" and the like
    function tidy(s) {
        return s.replace(/\s*[\(\[][^\)\]]*[\)\]]/g, "")
                .replace(/\s+(official|lyrics?|audio|video|hd|4k)\b.*$/i, "")
                .trim();
    }
    // of the results with synced lyrics, the closest in length
    function pick(list, secs) {
        if (!Array.isArray(list))
            return "";
        let best = null;
        for (const r of list) {
            if (!r || !r.syncedLyrics)
                continue;
            const off = secs > 0 && r.duration ? Math.abs(r.duration - secs) : 0;
            if (off > 8)
                continue;
            if (!best || off < best.off)
                best = { off: off, lyrics: r.syncedLyrics };
        }
        return best ? best.lyrics : "";
    }
    function getJson(url, done) {
        const xhr = new XMLHttpRequest();
        xhr.onreadystatechange = () => {
            if (xhr.readyState !== XMLHttpRequest.DONE)
                return;
            let json = null;
            if (xhr.status === 200) {
                try { json = JSON.parse(xhr.responseText); } catch (e) { json = null; }
            }
            done(json);
        };
        xhr.open("GET", url);
        // LRCLIB asks its clients to say who they are
        xhr.setRequestHeader("Lrclib-Client", "Win7Nux Media Player gadget 1.0 (https://github.com/BuggingDev/Win7Nux)");
        xhr.send();
    }
    // "[01:02.34][02:10.00] words" lines, in time order
    function parseLrc(text) {
        const out = [];
        const stamp = /\[(\d+):(\d+(?:\.\d+)?)\]/g;
        for (const raw of text.split(/\r?\n/)) {
            const times = [];
            let m, end = 0;
            stamp.lastIndex = 0;
            while ((m = stamp.exec(raw)) !== null && m.index === end) {
                times.push((parseInt(m[1]) * 60 + parseFloat(m[2])) * 1000);
                end = stamp.lastIndex;
            }
            const words = raw.slice(end).trim();
            for (const t of times)
                out.push({ t: t, text: words });
        }
        out.sort((x, y) => x.t - y.t);
        return out;
    }
    function syncLine() {
        if (!player || lines.length === 0) {
            line = -1;
            return;
        }
        const ms = positionNow() / 1000 + 200;     // a line shows a moment before it is sung
        let lo = 0, hi = lines.length - 1, at = -1;
        while (lo <= hi) {
            const mid = (lo + hi) >> 1;
            if (lines[mid].t <= ms) {
                at = mid;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        line = at;
    }
    Timer {
        interval: 300
        repeat: true
        running: root.lines.length > 0 && root.playing && root.visible
        property int ticks: 0
        onRunningChanged: ticks = 0
        onTriggered: {
            if (ticks++ % 15 === 14)    // the player's own position every 4.5 s
                root.player.updatePosition();
            root.syncLine();
        }
    }

    toolTipMainText: player ? (track || player.identity) : i18n("Media Player")
    toolTipSubText: artist

    // ------------------------------------------------------------------ face
    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        hasOptions: true
        resizable: true
        minimumBodySize: Qt.size(150, 190)
        maximumBodySize: Qt.size(1000, 1300)
        // One pixel of the design, which is 210 x 270: it grows and shrinks
        // with the gadget, and the cover takes the room left over
        readonly property real k: Math.max(0.75, Math.min(3, Math.min(bodyWidth / (210 * u), bodyHeight / (270 * u)))) * u

        // ------------------------------------------------------ parts
        // A soft round light: behind Previous or Next under the pointer,
        // and in the orb from below
        component Glow: Shape {
            id: glow
            property color color: "#56c6ff"
            property real strength: 1
            ShapePath {
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: glow.width / 2; centerY: glow.height / 2
                    centerRadius: Math.min(glow.width, glow.height) / 2
                    focalX: centerX; focalY: centerY
                    GradientStop { position: 0; color: Qt.rgba(glow.color.r, glow.color.g, glow.color.b, 0.8 * glow.strength) }
                    GradientStop { position: 0.55; color: Qt.rgba(glow.color.r, glow.color.g, glow.color.b, 0.32 * glow.strength) }
                    GradientStop { position: 1; color: Qt.rgba(glow.color.r, glow.color.g, glow.color.b, 0) }
                }
                PathAngleArc {
                    centerX: glow.width / 2; centerY: glow.height / 2
                    radiusX: glow.width / 2; radiusY: glow.height / 2
                    startAngle: 0; sweepAngle: 360
                }
            }
        }
        // Previous or Next: |◀◀ or ▶▶|, lit under the pointer
        component SkipButton: PlasmaCore.ToolTipArea {
            id: skip
            signal clicked()
            property bool next: false
            readonly property real p: frame.k
            opacity: enabled ? 1 : 0.4
            Glow {
                anchors.centerIn: parent
                width: Math.min(skip.width, skip.height) * 1.5; height: width
                visible: skip.enabled && skipArea.containsMouse
                strength: skipArea.pressed ? 1 : 0.75
            }
            Shape {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: (skip.next ? 2 : -2) * skip.p
                width: 13 * skip.p; height: 9 * skip.p
                transform: Scale { origin.x: 6.5 * skip.p; xScale: skip.next ? -1 : 1 }
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: "transparent"
                    fillColor: skipArea.containsMouse && skip.enabled ? "#ffffff" : "#e8ecf0"
                    startX: 0; startY: 0
                    PathLine { x: 1.8 * skip.p; y: 0 }
                    PathLine { x: 1.8 * skip.p; y: 9 * skip.p }
                    PathLine { x: 0; y: 9 * skip.p }
                    PathLine { x: 0; y: 0 }
                    PathMove { x: 7.3 * skip.p; y: 0 }
                    PathLine { x: 2.2 * skip.p; y: 4.5 * skip.p }
                    PathLine { x: 7.3 * skip.p; y: 9 * skip.p }
                    PathLine { x: 7.3 * skip.p; y: 0 }
                    PathMove { x: 13 * skip.p; y: 0 }
                    PathLine { x: 7.9 * skip.p; y: 4.5 * skip.p }
                    PathLine { x: 13 * skip.p; y: 9 * skip.p }
                    PathLine { x: 13 * skip.p; y: 0 }
                }
            }
            MouseArea {
                id: skipArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: skip.clicked()
            }
        }
        // What Media Player shows without a cover: a glass note in a frame,
        // drawn in a 100 x 100 box and scaled
        component NoteArt: Rectangle {
            id: na
            border.color: "#a8bcd0dc"; border.width: Math.max(1, frame.k)
            gradient: Gradient {
                GradientStop { position: 0; color: "#7c5c82a6" }
                GradientStop { position: 1; color: "#7c24466a" }
            }
            Shape {
                width: 100; height: 100
                transform: Scale { xScale: na.width / 100; yScale: na.height / 100 }
                preferredRendererType: Shape.CurveRenderer
                // the outline: the same note, wider, under the glass
                ShapePath {
                    strokeColor: "#5a7898"; strokeWidth: 2.4; fillColor: "#5a7898"
                    fillRule: ShapePath.WindingFill
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: "M 56.7 65.9 A 15 10.5 -24 1 1 29.3 78.1 A 15 10.5 -24 1 1 56.7 65.9 Z M 52.5 70 L 52.5 18 L 58 18 L 58 66 Z M 58 18 C 60 27 68 31 73 38 C 78 45 78 55 72 63 C 74 54 72 47 66 42 C 62 39 59 38 58 37 Z" }
                }
                ShapePath {
                    strokeColor: "transparent"
                    fillGradient: LinearGradient {
                        x1: 30; y1: 15; x2: 70; y2: 88
                        GradientStop { position: 0; color: "#ffffff" }
                        GradientStop { position: 0.4; color: "#dce7f4" }
                        GradientStop { position: 0.75; color: "#a6bdd8" }
                        GradientStop { position: 1; color: "#8aa5c6" }
                    }
                    PathSvg { path: "M 56.7 65.9 A 15 10.5 -24 1 1 29.3 78.1 A 15 10.5 -24 1 1 56.7 65.9 Z" }
                }
                ShapePath {
                    strokeColor: "transparent"
                    fillRule: ShapePath.WindingFill
                    fillGradient: LinearGradient {
                        x1: 30; y1: 15; x2: 70; y2: 88
                        GradientStop { position: 0; color: "#ffffff" }
                        GradientStop { position: 0.4; color: "#dce7f4" }
                        GradientStop { position: 0.75; color: "#a6bdd8" }
                        GradientStop { position: 1; color: "#8aa5c6" }
                    }
                    PathSvg { path: "M 52.5 70 L 52.5 18 L 58 18 L 58 66 Z M 58 18 C 60 27 68 31 73 38 C 78 45 78 55 72 63 C 74 54 72 47 66 42 C 62 39 59 38 58 37 Z" }
                }
                ShapePath { // shine on the head and down the stem
                    strokeColor: "transparent"
                    fillGradient: LinearGradient {
                        x1: 34; y1: 62; x2: 46; y2: 76
                        GradientStop { position: 0; color: "#d0ffffff" }
                        GradientStop { position: 1; color: "#00ffffff" }
                    }
                    PathSvg { path: "M 33.5 72.5 A 9 5 -24 1 1 50 65.2 A 9 5 -24 1 1 33.5 72.5 Z M 53.6 22 L 55 22 L 55 64 L 53.6 65 Z" }
                }
            }
        }

        // ------------------------------------------------------ the gadget
        Item {
            id: face
            width: frame.bodyWidth
            height: frame.bodyHeight
            readonly property real k: frame.k
            // top to bottom: 12 margin, the cover, 10, the buttons (34),
            // 4, two lines of words (34), 8 margin; centred when the
            // gadget is taller than that
            readonly property real side: Math.max(0, Math.min(width - 28 * k, height - 102 * k))
            readonly property real stackTop: (height - side - 102 * k) / 2
            readonly property real coverY: stackTop + 12 * k
            readonly property real rowC: coverY + side + 27 * k        // the buttons' middle
            readonly property real wordsY: rowC + 21 * k
            readonly property real glowAt: Math.max(0.15, Math.min(0.55, (coverY + side / 2) / Math.max(1, height)))

            // ------------------------------------------------- background
            Repeater { // soft shadow
                model: [[1, 0.22], [2, 0.12], [3, 0.07], [4, 0.04]]
                Rectangle {
                    required property var modelData
                    readonly property real e: modelData[0] * face.k
                    x: -e; y: -e + 2 * face.k
                    width: face.width + 2 * e; height: face.height + 2 * e
                    radius: 7 * face.k + e
                    color: Qt.rgba(0, 0, 0, modelData[1])
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: 7 * face.k
                color: "#020509"
            }
            Item { // Media Player's blue, brightest behind the cover, dark under the words
                anchors.fill: parent
                anchors.margins: Math.max(1, face.k)
                clip: true
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#061626" }
                        GradientStop { position: face.glowAt - 0.14; color: "#123a5e" }
                        GradientStop { position: face.glowAt; color: "#1f5d8e" }
                        GradientStop { position: face.glowAt + 0.22; color: "#144171" }
                        GradientStop { position: Math.min(0.97, face.glowAt + 0.42); color: "#081d33" }
                        GradientStop { position: 1; color: "#040c18" }
                    }
                }
                Repeater { // soft rays of light, as in Media Player's view
                    model: [[0.12, -14, 0.8], [0.36, 8, 0.45], [0.7, -8, 1.0], [0.9, 12, 0.55]]
                    Shape {
                        required property var modelData
                        readonly property real d: face.height * 0.8
                        x: face.width * modelData[0] - d / 2
                        y: face.height * face.glowAt - d / 2
                        width: d; height: d
                        transform: [
                            Scale { origin.x: d / 2; origin.y: d / 2; xScale: 0.2 },
                            Rotation { origin.x: d / 2; origin.y: d / 2; angle: modelData[1] }
                        ]
                        ShapePath {
                            strokeColor: "transparent"
                            fillGradient: RadialGradient {
                                centerX: d / 2; centerY: d / 2; centerRadius: d / 2
                                focalX: centerX; focalY: centerY
                                GradientStop { position: 0; color: Qt.rgba(0.36, 0.64, 0.9, 0.17 * modelData[2]) }
                                GradientStop { position: 1; color: Qt.rgba(0.36, 0.64, 0.9, 0) }
                            }
                            PathAngleArc { centerX: d / 2; centerY: d / 2; radiusX: d / 2; radiusY: d / 2; startAngle: 0; sweepAngle: 360 }
                        }
                    }
                }
                Rectangle { // a little darker at the sides
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#50000000" }
                        GradientStop { position: 0.2; color: "#00000000" }
                        GradientStop { position: 0.8; color: "#00000000" }
                        GradientStop { position: 1; color: "#50000000" }
                    }
                }
            }
            Rectangle { // edge: dark outside, a faint light inside
                anchors.fill: parent
                radius: 7 * face.k
                color: "transparent"
                border.color: "#000000"; border.width: Math.max(1, face.k)
                Rectangle {
                    anchors.fill: parent; anchors.margins: Math.max(1, face.k)
                    radius: 6 * face.k
                    color: "transparent"
                    border.color: "#24ffffff"; border.width: Math.max(1, face.k)
                }
            }

            // ------------------------------------------------- cover
            Item {
                id: artArea
                x: (face.width - face.side) / 2; y: face.coverY
                width: face.side; height: face.side
                visible: face.side > 8
                readonly property bool hasCover: root.art !== "" && cover.status === Image.Ready

                Image {
                    id: cover
                    anchors.fill: parent
                    source: root.art
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    smooth: true
                    mipmap: true
                    sourceSize: Qt.size(640, 640)
                    visible: artArea.hasCover
                }
                PlasmaCore.ToolTipArea {
                    anchors.centerIn: parent
                    width: artArea.hasCover ? cover.paintedWidth : artArea.width
                    height: artArea.hasCover ? cover.paintedHeight : artArea.height
                    active: !!root.player
                    mainText: root.track || (root.player ? root.player.identity : "")
                    subText: [root.artist, root.album].filter(s => s).join(" · ")
                    Rectangle { // the cover's thin frame
                        visible: artArea.hasCover
                        x: -face.k; y: -face.k
                        width: parent.width + 2 * face.k; height: parent.height + 2 * face.k
                        color: "transparent"
                        border.color: "#80c8d8e8"; border.width: Math.max(1, face.k)
                        z: 1
                    }
                    NoteArt {
                        anchors.fill: parent
                        visible: !artArea.hasCover
                        opacity: root.player ? 1 : 0.75
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: !!root.player && root.player.canRaise
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.player.Raise()
                    }
                }
            }

            // ------------------------------------------- Previous, Play/Pause, Next
            Rectangle { // Media Player's box for Previous and Next
                id: pill
                x: face.width / 2 - 49 * face.k
                y: face.rowC - height / 2
                width: 98 * face.k; height: 20 * face.k
                radius: 4 * face.k
                border.color: "#70767c"; border.width: Math.max(1, face.k)
                gradient: Gradient {
                    GradientStop { position: 0; color: "#4a4e53" }
                    GradientStop { position: 0.5; color: "#3a3d41" }
                    GradientStop { position: 1; color: "#2f3235" }
                }
                Rectangle { // a dark line round it
                    anchors.fill: parent; anchors.margins: -Math.max(1, face.k)
                    radius: 5 * face.k
                    color: "transparent"
                    border.color: "#b0000000"; border.width: Math.max(1, face.k)
                }
            }
            SkipButton {
                x: pill.x + face.k; y: pill.y + face.k
                width: 32 * face.k; height: pill.height - 2 * face.k
                enabled: !!root.player && root.player.canGoPrevious
                mainText: i18n("Previous")
                onClicked: root.player.Previous()
            }
            SkipButton {
                x: pill.x + pill.width - width - face.k; y: pill.y + face.k
                width: 32 * face.k; height: pill.height - 2 * face.k
                next: true
                enabled: !!root.player && root.player.canGoNext
                mainText: i18n("Next")
                onClicked: root.player.Next()
            }

            // the orb: Play or Pause
            PlasmaCore.ToolTipArea {
                id: orb
                readonly property real d: 34 * face.k
                readonly property real p: face.k
                x: face.width / 2 - d / 2
                y: face.rowC - d / 2
                width: d; height: d
                enabled: !!root.player && (root.player.canPlay || root.player.canPause)
                mainText: root.playing ? i18n("Pause") : i18n("Play")
                Rectangle { // the dark ring with its light rim
                    anchors.fill: parent
                    radius: width / 2
                    color: "#16191d"
                    border.color: "#7c838a"; border.width: Math.max(1, orb.p)
                }
                Rectangle { // the glass: light above, deep blue below
                    id: glass
                    anchors.fill: parent; anchors.margins: 3 * orb.p
                    radius: width / 2
                    border.color: "#0b2a5e"; border.width: Math.max(1, orb.p)
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: orb.enabled ? "#b6c9ec" : "#9aa4b0" }
                        GradientStop { position: 0.47; color: orb.enabled ? "#5f8ab8" : "#606a76" }
                        GradientStop { position: 0.5; color: orb.enabled ? "#123a78" : "#2a3038" }
                        GradientStop { position: 0.8; color: orb.enabled ? "#0563b8" : "#3a424c" }
                        GradientStop { position: 1.0; color: orb.enabled ? "#1585cf" : "#4a525c" }
                    }
                }
                Glow { // lit from below, brighter under the pointer
                    x: glass.x + glass.width * 0.1; y: glass.y + glass.height * 0.55
                    width: glass.width * 0.8; height: glass.height * 0.5
                    visible: orb.enabled
                    color: "#5fd8ff"
                    strength: playArea.pressed ? 1 : playArea.containsMouse ? 0.85 : 0.45
                }
                Rectangle { // gloss over the top half
                    x: glass.x + glass.width * 0.16; y: glass.y + orb.p
                    width: glass.width * 0.68; height: glass.height * 0.44
                    radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#a8ffffff" }
                        GradientStop { position: 1; color: "#10ffffff" }
                    }
                }
                Shape { // play
                    visible: !root.playing
                    x: 13 * orb.p; y: 10.5 * orb.p
                    width: 10 * orb.p; height: 13 * orb.p
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "#60001838"; strokeWidth: Math.max(1, orb.p)
                        fillColor: "white"
                        joinStyle: ShapePath.RoundJoin
                        startX: 0; startY: 0
                        PathLine { x: 10 * orb.p; y: 6.5 * orb.p }
                        PathLine { x: 0; y: 13 * orb.p }
                        PathLine { x: 0; y: 0 }
                    }
                }
                Repeater { // pause
                    model: root.playing ? [11.5, 18.5] : []
                    Rectangle {
                        required property real modelData
                        x: modelData * orb.p; y: 10.5 * orb.p
                        width: 4 * orb.p; height: 13 * orb.p
                        radius: orb.p
                        border.color: "#60001838"; border.width: Math.max(1, orb.p)
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: "#ffffff" }
                            GradientStop { position: 1; color: "#d6dee8" }
                        }
                    }
                }
                MouseArea {
                    id: playArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.player.PlayPause()
                }
            }

            // ----------------------------- the line being sung, or what is playing
            Text {
                x: 10 * face.k; y: face.wordsY
                width: face.width - 20 * face.k; height: 34 * face.k
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                lineHeight: 0.95
                text: !root.player ? i18n("No media playing") : (root.lyric || root.nowPlaying)
                color: root.lyric || !root.player ? "white" : "#b4c8dc"
                font.pixelSize: (root.lyric ? 12.5 : 11.5) * face.k
                font.weight: root.lyric ? Font.DemiBold : Font.Normal
                style: Text.Outline; styleColor: "#c0000000"
            }
        }
    }
}
