/*
    Win7Nux Media Player gadget: the cover of what is playing, Previous,
    Play/Pause and Next under it and the line of the lyrics being sung at the
    foot, drawn in QML in the manner of Windows 7's gadgets and Windows Media
    Player 12 (see the face below). The larger size is the same, 1.5 times as
    big. Clicking the cover brings the player's window up.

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
    // Windows 7's gadget look: a glossy blue glass panel with a soft shadow
    // (as the Weather gadget's), the cover with a reflection under it and
    // Windows Media Player 12's transport: a dark glass capsule with Previous
    // and Next at its ends and a round glass Play/Pause orb, lit blue from
    // below, in its middle.
    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        sizeToggle: true
        hasOptions: true
        readonly property real k: (large ? 1.5 : 1) * u     // one unit of the design, 130 x 176
        bodyWidth: 130 * k
        bodyHeight: 176 * k

        // the panel's blue, top, middle and foot
        readonly property color blueTop: "#5cb0f2"
        readonly property color blueMid: "#2a7bd2"
        readonly property color blueFoot: "#114c9c"
        function mix(a, b, t) {
            return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1);
        }
        function panelAt(y) { // the panel's colour y units down
            const t = Math.max(0, Math.min(1, y / 176));
            return t < 0.5 ? mix(blueTop, blueMid, t / 0.5) : mix(blueMid, blueFoot, (t - 0.5) / 0.5);
        }

        // ---------------------------------------------------------- parts
        // What a player shows without a cover: Media Player's grey-blue
        // square with a note
        component DefaultArt: Rectangle {
            gradient: Gradient {
                GradientStop { position: 0; color: "#f4f7fb" }
                GradientStop { position: 1; color: "#bccbdc" }
            }
            Item {
                anchors.centerIn: parent
                width: 40 * frame.k; height: width
                readonly property real p: frame.k
                readonly property color c: "#8299b4"
                Rectangle { x: 9 * parent.p; y: 2 * parent.p; width: 27 * parent.p; height: 5 * parent.p; rotation: -12; color: parent.c }
                Rectangle { x: 9 * parent.p; y: 4 * parent.p; width: 3 * parent.p; height: 27 * parent.p; color: parent.c }
                Rectangle { x: 33 * parent.p; y: -1 * parent.p; width: 3 * parent.p; height: 27 * parent.p; color: parent.c }
                Rectangle { x: 0; y: 27 * parent.p; width: 12 * parent.p; height: 9 * parent.p; radius: 4.5 * parent.p; rotation: -22; color: parent.c }
                Rectangle { x: 24 * parent.p; y: 22 * parent.p; width: 12 * parent.p; height: 9 * parent.p; radius: 4.5 * parent.p; rotation: -22; color: parent.c }
            }
        }
        component Art: Image {
            source: root.art
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize: Qt.size(256, 256)
            visible: status === Image.Ready
        }

        // Previous or Next: one end of the capsule, glowing under the pointer
        component SkipButton: PlasmaCore.ToolTipArea {
            id: skip
            signal clicked()
            property bool next: false
            opacity: enabled ? 1 : 0.4
            Shape { // the glow
                anchors.fill: parent
                visible: skipArea.containsMouse
                ShapePath {
                    strokeColor: "transparent"
                    fillGradient: RadialGradient {
                        centerX: skip.width / 2; centerY: skip.height / 2; centerRadius: skip.width / 2
                        focalX: centerX; focalY: centerY
                        GradientStop { position: 0; color: skipArea.pressed ? "#c070c8ff" : "#9050b0ff" }
                        GradientStop { position: 1; color: "#0050b0ff" }
                    }
                    startX: 0; startY: 0
                    PathLine { x: skip.width; y: 0 }
                    PathLine { x: skip.width; y: skip.height }
                    PathLine { x: 0; y: skip.height }
                    PathLine { x: 0; y: 0 }
                }
            }
            Shape { // |◀◀ or ▶▶|
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: (skip.next ? 3 : -3) * frame.k
                width: 12 * frame.k; height: 9 * frame.k
                transform: Scale { origin.x: 6 * frame.k; xScale: skip.next ? -1 : 1 }
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: "transparent"
                    fillColor: skipArea.containsMouse ? "#ffffff" : "#e8f0f8"
                    startX: 0; startY: 0
                    PathLine { x: 1.8 * frame.k; y: 0 }
                    PathLine { x: 1.8 * frame.k; y: 9 * frame.k }
                    PathLine { x: 0; y: 9 * frame.k }
                    PathLine { x: 0; y: 0 }
                    PathMove { x: 7 * frame.k; y: 0 }
                    PathLine { x: 1.8 * frame.k; y: 4.5 * frame.k }
                    PathLine { x: 7 * frame.k; y: 9 * frame.k }
                    PathMove { x: 12 * frame.k; y: 0 }
                    PathLine { x: 6.8 * frame.k; y: 4.5 * frame.k }
                    PathLine { x: 12 * frame.k; y: 9 * frame.k }
                }
            }
            MouseArea {
                id: skipArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: skip.clicked()
            }
        }

        // ---------------------------------------------------------- panel
        Repeater { // soft shadow
            model: [[1, 0.17], [2, 0.10], [3, 0.06], [4, 0.035]]
            Rectangle {
                required property var modelData
                readonly property real e: modelData[0] * frame.k
                x: -e; y: -e + 2 * frame.k
                width: frame.bodyWidth + 2 * e; height: frame.bodyHeight + 2 * e
                radius: 9 * frame.k + e
                color: Qt.rgba(0, 0, 0, modelData[1])
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: 9 * frame.k
            border.color: "#0b3768"; border.width: Math.max(1, frame.k)
            gradient: Gradient {
                GradientStop { position: 0; color: frame.blueTop }
                GradientStop { position: 0.5; color: frame.blueMid }
                GradientStop { position: 1; color: frame.blueFoot }
            }
        }
        Rectangle { // the glass's bright inner edge
            anchors.fill: parent; anchors.margins: Math.max(1, frame.k)
            radius: 8 * frame.k
            color: "transparent"
            border.color: "#50ffffff"; border.width: Math.max(1, frame.k)
        }
        Shape { // gloss over the top, its lower edge a shallow curve
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                fillGradient: LinearGradient {
                    x1: 0; y1: 0; x2: 0; y2: 72 * frame.k
                    GradientStop { position: 0; color: "#70ffffff" }
                    GradientStop { position: 1; color: "#0cffffff" }
                }
                startX: 2 * frame.k; startY: 10 * frame.k
                PathArc { x: 10 * frame.k; y: 2 * frame.k; radiusX: 8 * frame.k; radiusY: 8 * frame.k }
                PathLine { x: 120 * frame.k; y: 2 * frame.k }
                PathArc { x: 128 * frame.k; y: 10 * frame.k; radiusX: 8 * frame.k; radiusY: 8 * frame.k }
                PathLine { x: 128 * frame.k; y: 54 * frame.k }
                PathQuad { x: 2 * frame.k; y: 72 * frame.k; controlX: 62 * frame.k; controlY: 70 * frame.k }
                PathLine { x: 2 * frame.k; y: 10 * frame.k }
            }
        }

        // ---------------------------------------------------------- cover
        PlasmaCore.ToolTipArea {
            id: cover
            x: 23 * frame.k; y: 10 * frame.k
            width: 84 * frame.k; height: width
            active: !!root.player
            mainText: root.track || (root.player ? root.player.identity : "")
            subText: [root.artist, root.album].filter(s => s).join(" · ")
            Rectangle { // shadow
                x: -frame.k; y: frame.k
                width: parent.width + 2 * frame.k; height: parent.height + 2 * frame.k
                color: "#38000000"
            }
            DefaultArt { anchors.fill: parent; visible: !art.visible }
            Art { id: art; anchors.fill: parent }
            Rectangle { // dark outline, light edge
                anchors.fill: parent
                color: "transparent"
                border.color: "#70082850"; border.width: Math.max(1, frame.k)
                Rectangle {
                    anchors.fill: parent; anchors.margins: Math.max(1, frame.k)
                    color: "transparent"
                    border.color: "#70ffffff"; border.width: Math.max(1, frame.k)
                }
            }
            Rectangle { // gloss
                x: 2 * frame.k; y: 2 * frame.k
                width: parent.width - 4 * frame.k; height: parent.height * 0.42
                gradient: Gradient {
                    GradientStop { position: 0; color: "#30ffffff" }
                    GradientStop { position: 1; color: "#00ffffff" }
                }
            }
            MouseArea {
                anchors.fill: parent
                enabled: !!root.player && root.player.canRaise
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.player.Raise()
            }
        }
        // its reflection, fading into the panel
        Item {
            x: cover.x; y: cover.y + cover.height + frame.k
            width: cover.width; height: 14 * frame.k
            clip: true
            Item {
                width: cover.width; height: cover.height
                opacity: 0.5
                transform: Scale { origin.y: cover.height / 2; yScale: -1 }
                DefaultArt { anchors.fill: parent; visible: !art.visible }
                Art { anchors.fill: parent }
            }
            Rectangle {
                id: fade
                anchors.fill: parent
                readonly property color from: frame.panelAt(95)
                readonly property color to: frame.panelAt(109)
                gradient: Gradient {
                    GradientStop { position: 0; color: Qt.rgba(fade.from.r, fade.from.g, fade.from.b, 0.45) }
                    GradientStop { position: 1; color: fade.to }
                }
            }
        }

        // ------------------------------------------------------ transport
        Item {
            x: 15 * frame.k; y: 100 * frame.k
            width: 100 * frame.k; height: 32 * frame.k

            Rectangle { // the capsule
                id: capsule
                y: 6 * frame.k
                width: parent.width; height: 20 * frame.k
                radius: height / 2
                border.color: "#061020"; border.width: Math.max(1, frame.k)
                gradient: Gradient {
                    GradientStop { position: 0; color: "#e85a6e86" }
                    GradientStop { position: 0.5; color: "#e81c2b3e" }
                    GradientStop { position: 1; color: "#e80b1422" }
                }
                Rectangle { // gloss
                    x: 4 * frame.k; y: Math.max(1, frame.k)
                    width: parent.width - 8 * frame.k; height: parent.height * 0.46
                    radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#58ffffff" }
                        GradientStop { position: 1; color: "#08ffffff" }
                    }
                }
            }
            SkipButton {
                x: frame.k; y: capsule.y + frame.k
                width: 33 * frame.k; height: capsule.height - 2 * frame.k
                mainText: i18n("Previous")
                enabled: !!root.player && root.player.canGoPrevious
                onClicked: root.player.Previous()
            }
            SkipButton {
                x: parent.width - width - frame.k; y: capsule.y + frame.k
                width: 33 * frame.k; height: capsule.height - 2 * frame.k
                next: true
                mainText: i18n("Next")
                enabled: !!root.player && root.player.canGoNext
                onClicked: root.player.Next()
            }

            // the orb
            PlasmaCore.ToolTipArea {
                id: orb
                x: (parent.width - width) / 2
                width: 32 * frame.k; height: width
                enabled: !!root.player && (root.player.canPlay || root.player.canPause)
                mainText: root.playing ? i18n("Pause") : i18n("Play")
                readonly property real d: width
                Rectangle { // dark ring
                    anchors.fill: parent
                    radius: width / 2
                    color: "#040c18"
                }
                Rectangle { // glass, the light half over the dark half
                    anchors.fill: parent; anchors.margins: 1.3 * frame.k
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#7092b8" }
                        GradientStop { position: 0.48; color: "#2a4b72" }
                        GradientStop { position: 0.52; color: "#112c4c" }
                        GradientStop { position: 1; color: "#0b1d36" }
                    }
                }
                Shape { // lit blue from below, more so under the pointer
                    anchors.fill: parent
                    ShapePath {
                        strokeColor: "transparent"
                        fillGradient: RadialGradient {
                            centerX: orb.d / 2; centerY: orb.d * 0.92; centerRadius: orb.d * 0.55
                            focalX: centerX; focalY: centerY
                            GradientStop {
                                position: 0
                                color: !orb.enabled ? "#00000000" : playArea.pressed ? "#f070d0ff" : playArea.containsMouse ? "#e048b8ff" : "#9038a0ff"
                            }
                            GradientStop { position: 1; color: "#0038a0ff" }
                        }
                        PathAngleArc {
                            centerX: orb.d / 2; centerY: orb.d / 2
                            radiusX: orb.d / 2 - 1.3 * frame.k; radiusY: radiusX
                            startAngle: 0; sweepAngle: 360
                        }
                    }
                }
                Rectangle { // gloss
                    x: orb.d * 0.17; y: 2 * frame.k
                    width: orb.d * 0.66; height: orb.d * 0.42
                    radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#b8ffffff" }
                        GradientStop { position: 1; color: "#14ffffff" }
                    }
                }
                Shape { // play
                    visible: !root.playing
                    x: 12.5 * frame.k; y: 9.5 * frame.k
                    width: 10 * frame.k; height: 13 * frame.k
                    opacity: orb.enabled ? 1 : 0.5
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "#80001830"; strokeWidth: Math.max(1, frame.k)
                        fillColor: "white"
                        joinStyle: ShapePath.RoundJoin
                        startX: 0; startY: 0
                        PathLine { x: 10 * frame.k; y: 6.5 * frame.k }
                        PathLine { x: 0; y: 13 * frame.k }
                        PathLine { x: 0; y: 0 }
                    }
                }
                Repeater { // pause
                    model: root.playing ? [10.5, 17.5] : []
                    Rectangle {
                        required property real modelData
                        x: modelData * frame.k; y: 9.5 * frame.k
                        width: 4 * frame.k; height: 13 * frame.k
                        color: "white"
                        border.color: "#80001830"; border.width: Math.max(1, frame.k)
                    }
                }
                MouseArea {
                    id: playArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.player.PlayPause()
                }
            }
        }

        // ----------------------------------------- the line being sung, or what is playing
        Text {
            x: 6 * frame.k; y: 135 * frame.k
            width: 118 * frame.k; height: 36 * frame.k
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            lineHeight: 0.92
            text: !root.player ? i18n("No media playing") : (root.lyric || root.nowPlaying)
            color: root.lyric ? "white" : "#e2f0ff"
            font.pixelSize: 10.5 * frame.k
            font.weight: root.lyric ? Font.DemiBold : Font.Normal
            style: Text.Raised; styleColor: "#90002050"
        }
    }
}
