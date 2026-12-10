/*
    Win7Nux Media Player gadget: Windows Media Player 12's Now Playing view
    as a desktop gadget, drawn in QML (no Media Player artwork): the dark view
    with its blue glow, the title at the top left and, at the top right, the
    button that brings the player's window up (Media Player's "Switch to
    Library"); the cover in the middle, or Media Player's glass note where
    there is none; the line of the lyrics being sung under it; the seek bar;
    and the transport: the time, Shuffle, Repeat, Stop, Previous, the
    Play/Pause orb, Next, Mute and the volume, and Full screen where the
    player can go full screen.

    Its size is free: drag its lower right corner (or pick one in
    Personalize). As in Media Player, the transport keeps its size and the
    cover grows; when narrow, the transport leaves out the time, the volume,
    Shuffle and Repeat, then Stop and Mute.

    The player followed is the one Plasma's media controls follow (MPRIS:
    music and video players, browsers): the one playing, else the last used.

    Lyrics: time-synced lyrics from LRCLIB (lrclib.net, free, no account),
    asked for with the track's title, artist, album and length, once per
    track, and remembered while Plasma runs. With "showLyrics" off (Options)
    nothing is asked. Where there are no synced lyrics the artist and the
    album are shown in their place. The time, the seek bar and the line are
    worked out from the player's last reported position while the track
    plays: every second, or every 0.3 s while synced lyrics are shown.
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
    readonly property bool canControl: !!player && player.canControl
    readonly property string track: player ? player.track : ""
    readonly property string artist: player ? player.artist : ""
    readonly property string album: player ? player.album : ""
    readonly property real length: player ? player.length : 0      // µs
    readonly property string art: player ? player.artUrl : ""
    readonly property string byline: [artist, album].filter(s => s).join(" — ")
    readonly property int shuffle: player ? player.shuffle : Mpris.ShuffleStatus.Unknown
    readonly property int loop: player ? player.loopStatus : Mpris.LoopStatus.Unknown
    readonly property real volume: player && player.volume > 0 ? Math.min(1, player.volume) : 0

    // ------------------------------------------------------------- position
    // The player's last report, carried on by the clock while it plays
    property real basePos: 0            // µs
    property real baseAt: 0             // ms since the epoch
    property bool baseRunning: false
    property real pos: 0                // µs: what the time and the seek bar show
    function positionNow() {
        return baseRunning ? basePos + (Date.now() - baseAt) * 1000 * (player && player.rate > 0 ? player.rate : 1)
                           : basePos;
    }
    function rebase(p) {
        basePos = p;
        baseAt = Date.now();
        baseRunning = playing;
        tick();
    }
    function tick() {
        const p = Math.max(0, positionNow());
        pos = length > 0 ? Math.min(length, p) : p;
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
    onLengthChanged: {
        tick();
        Qt.callLater(lookUpLyrics);
    }
    Timer {
        interval: root.lines.length > 0 ? 300 : 1000
        repeat: true
        running: root.playing && root.visible
        property int ticks: 0
        onRunningChanged: ticks = 0
        onTriggered: {
            // the player's own position every 4.5 or 5 s
            if (++ticks % (root.lines.length > 0 ? 15 : 5) === 0)
                root.player.updatePosition();
            root.tick();
        }
    }

    // ------------------------------------------------------------- controls
    function fmt(us) { // 03:38, 1:02:03
        const t = Math.max(0, Math.floor(us / 1000000));
        const h = Math.floor(t / 3600), m = Math.floor(t / 60) % 60, sec = t % 60;
        const two = n => (n < 10 ? "0" : "") + n;
        return (h > 0 ? h + ":" : "") + two(m) + ":" + two(sec);
    }
    function seekTo(f) {
        if (!player || !player.canSeek || length <= 0)
            return;
        const p = Math.round(Math.max(0, Math.min(1, f)) * length);
        player.position = p;
        rebase(p);
    }
    function setVolume(v) {
        if (canControl)
            player.volume = Math.max(0, Math.min(1, v));
    }
    property real lastVolume: 0.5
    function toggleMute() {
        if (!canControl)
            return;
        if (volume > 0.001) {
            lastVolume = volume;
            player.volume = 0;
        } else {
            player.volume = lastVolume > 0.001 ? lastVolume : 0.5;
        }
    }
    function toggleShuffle() {
        if (canControl)
            player.shuffle = shuffle === Mpris.ShuffleStatus.On ? Mpris.ShuffleStatus.Off : Mpris.ShuffleStatus.On;
    }
    function toggleRepeat() { // on and off, as Media Player's: on repeats the list
        if (canControl)
            player.loopStatus = loop === Mpris.LoopStatus.None ? Mpris.LoopStatus.Playlist : Mpris.LoopStatus.None;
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

    toolTipMainText: player ? (track || player.identity) : i18n("Media Player")
    toolTipSubText: artist

    // ------------------------------------------------------------------ face
    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        hasOptions: true
        resizable: true
        minimumBodySize: Qt.size(200, 170)
        maximumBodySize: Qt.size(1600, 1200)
        readonly property real s: u        // one pixel of the design

        // ------------------------------------------------------ parts
        // A soft round light: behind a button under the pointer, or one
        // that is on (Shuffle, Repeat)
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
        // The round glass knob of the volume and of the seek bar
        component GlassKnob: Rectangle {
            radius: width / 2
            border.color: "#1c2c44"; border.width: Math.max(1, frame.s)
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#eef4ff" }
                GradientStop { position: 0.42; color: "#6f9dd4" }
                GradientStop { position: 0.5; color: "#063a82" }
                GradientStop { position: 0.78; color: "#0c6cc6" }
                GradientStop { position: 1.0; color: "#86e6ff" }
            }
        }
        // A transport button: its glyph, lit under the pointer
        component TButton: PlasmaCore.ToolTipArea {
            id: tb
            signal clicked()
            property bool lit: false
            readonly property bool hot: tbArea.containsMouse
            readonly property bool down: tbArea.pressed
            readonly property color glyph: !enabled ? "#c8ccd0" : lit ? "#e4f8ff" : hot ? "#ffffff" : "#e8ecf0"
            opacity: enabled ? 1 : 0.35
            Glow {
                anchors.centerIn: parent
                width: Math.min(tb.width, tb.height) * 1.2; height: width
                visible: tb.enabled && (tb.lit || tb.hot)
                strength: tb.down ? 1 : tb.hot ? 0.8 : 0.6
            }
            MouseArea {
                id: tbArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: tb.clicked()
            }
        }

        // glyphs, white, in design pixels
        component ShuffleGlyph: Shape { // two crossing lanes
            id: sg
            property color color: "white"
            readonly property real p: frame.s
            width: 14 * p; height: 12 * p
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: sg.color; strokeWidth: 1.6 * sg.p; fillColor: "transparent"
                capStyle: ShapePath.FlatCap
                startX: 0; startY: 9 * sg.p
                PathLine { x: 2.5 * sg.p; y: 9 * sg.p }
                PathCubic { x: 10 * sg.p; y: 3 * sg.p; control1X: 6.5 * sg.p; control1Y: 9 * sg.p; control2X: 6.5 * sg.p; control2Y: 3 * sg.p }
                PathMove { x: 0; y: 3 * sg.p }
                PathLine { x: 2.5 * sg.p; y: 3 * sg.p }
                PathCubic { x: 10 * sg.p; y: 9 * sg.p; control1X: 6.5 * sg.p; control1Y: 3 * sg.p; control2X: 6.5 * sg.p; control2Y: 9 * sg.p }
            }
            ShapePath {
                strokeColor: "transparent"; fillColor: sg.color
                startX: 9.5 * sg.p; startY: 0.3 * sg.p
                PathLine { x: 14 * sg.p; y: 3 * sg.p }
                PathLine { x: 9.5 * sg.p; y: 5.7 * sg.p }
                PathLine { x: 9.5 * sg.p; y: 0.3 * sg.p }
                PathMove { x: 9.5 * sg.p; y: 6.3 * sg.p }
                PathLine { x: 14 * sg.p; y: 9 * sg.p }
                PathLine { x: 9.5 * sg.p; y: 11.7 * sg.p }
                PathLine { x: 9.5 * sg.p; y: 6.3 * sg.p }
            }
        }
        component RepeatGlyph: Shape { // a ring with an arrow head, 1 inside for one track
            id: rg
            property color color: "white"
            property bool one: false
            readonly property real p: frame.s
            width: 13 * p; height: 13 * p
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: rg.color; strokeWidth: 1.7 * rg.p; fillColor: "transparent"
                capStyle: ShapePath.FlatCap
                PathAngleArc {
                    centerX: 6.5 * rg.p; centerY: 7 * rg.p; radiusX: 4.6 * rg.p; radiusY: 4.6 * rg.p
                    startAngle: -20; sweepAngle: 290
                }
            }
            ShapePath {
                strokeColor: "transparent"; fillColor: rg.color
                startX: 9.6 * rg.p; startY: 2.4 * rg.p
                PathLine { x: 5.6 * rg.p; y: 5.1 * rg.p }
                PathLine { x: 5.6 * rg.p; y: -0.3 * rg.p }
                PathLine { x: 9.6 * rg.p; y: 2.4 * rg.p }
            }
            Text {
                visible: rg.one
                x: 4.4 * rg.p; y: 3.2 * rg.p
                width: 4.2 * rg.p; height: 7.6 * rg.p
                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                text: "1"; color: rg.color
                font.pixelSize: 6.5 * rg.p; font.bold: true
            }
        }
        component SkipGlyph: Shape { // |◀◀, or ▶▶| for next
            id: kg
            property color color: "white"
            property bool next: false
            readonly property real p: frame.s
            width: 13 * p; height: 9 * p
            transform: Scale { origin.x: 6.5 * kg.p; xScale: kg.next ? -1 : 1 }
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"; fillColor: kg.color
                startX: 0; startY: 0
                PathLine { x: 1.8 * kg.p; y: 0 }
                PathLine { x: 1.8 * kg.p; y: 9 * kg.p }
                PathLine { x: 0; y: 9 * kg.p }
                PathLine { x: 0; y: 0 }
                PathMove { x: 7.3 * kg.p; y: 0 }
                PathLine { x: 2.2 * kg.p; y: 4.5 * kg.p }
                PathLine { x: 7.3 * kg.p; y: 9 * kg.p }
                PathLine { x: 7.3 * kg.p; y: 0 }
                PathMove { x: 13 * kg.p; y: 0 }
                PathLine { x: 7.9 * kg.p; y: 4.5 * kg.p }
                PathLine { x: 13 * kg.p; y: 9 * kg.p }
                PathLine { x: 13 * kg.p; y: 0 }
            }
        }
        component SpeakerGlyph: Shape { // waves by the volume, a red sign when silent
            id: spk
            property color color: "white"
            property real level: 1
            readonly property real p: frame.s
            width: 17 * p; height: 12 * p
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"; fillColor: spk.color
                startX: 0; startY: 4 * spk.p
                PathLine { x: 3 * spk.p; y: 4 * spk.p }
                PathLine { x: 7 * spk.p; y: 0.5 * spk.p }
                PathLine { x: 7 * spk.p; y: 11.5 * spk.p }
                PathLine { x: 3 * spk.p; y: 8 * spk.p }
                PathLine { x: 0; y: 8 * spk.p }
                PathLine { x: 0; y: 4 * spk.p }
            }
            ShapePath {
                strokeColor: spk.level > 0 ? spk.color : "transparent"
                strokeWidth: 1.3 * spk.p; fillColor: "transparent"; capStyle: ShapePath.FlatCap
                PathAngleArc { centerX: 7.4 * spk.p; centerY: 6 * spk.p; radiusX: 3.4 * spk.p; radiusY: 3.4 * spk.p; startAngle: -45; sweepAngle: 90 }
            }
            ShapePath {
                strokeColor: spk.level > 0.5 ? spk.color : "transparent"
                strokeWidth: 1.3 * spk.p; fillColor: "transparent"; capStyle: ShapePath.FlatCap
                PathAngleArc { centerX: 7.4 * spk.p; centerY: 6 * spk.p; radiusX: 6.4 * spk.p; radiusY: 6.4 * spk.p; startAngle: -48; sweepAngle: 96 }
            }
            ShapePath { // silent: a red circle with a bar
                strokeColor: spk.level > 0 ? "transparent" : "#ff3c32"
                strokeWidth: 1.4 * spk.p; fillColor: "transparent"
                PathAngleArc { centerX: 12.8 * spk.p; centerY: 7.6 * spk.p; radiusX: 3.3 * spk.p; radiusY: 3.3 * spk.p; startAngle: 0; sweepAngle: 360 }
                PathMove { x: 10.5 * spk.p; y: 5.3 * spk.p }
                PathLine { x: 15.1 * spk.p; y: 9.9 * spk.p }
            }
        }
        component FullScreenGlyph: Shape { // a screen with an arrow out of its corner
            id: fs
            property color color: "white"
            readonly property real p: frame.s
            width: 13 * p; height: 12 * p
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: fs.color; strokeWidth: 1.4 * fs.p; fillColor: "transparent"
                startX: 0.7 * fs.p; startY: 1.7 * fs.p
                PathLine { x: 11.3 * fs.p; y: 1.7 * fs.p }
                PathLine { x: 11.3 * fs.p; y: 11.3 * fs.p }
                PathLine { x: 0.7 * fs.p; y: 11.3 * fs.p }
                PathLine { x: 0.7 * fs.p; y: 1.7 * fs.p }
                PathMove { x: 3.5 * fs.p; y: 8.5 * fs.p }
                PathLine { x: 8.5 * fs.p; y: 3.8 * fs.p }
            }
            ShapePath {
                strokeColor: "transparent"; fillColor: fs.color
                startX: 5 * fs.p; startY: 3.2 * fs.p
                PathLine { x: 9.4 * fs.p; y: 3.2 * fs.p }
                PathLine { x: 9.4 * fs.p; y: 7.6 * fs.p }
                PathLine { x: 5 * fs.p; y: 3.2 * fs.p }
            }
        }
        component LibraryGlyph: Item { // three squares and an arrow back to them
            id: lg
            property color color: "white"
            readonly property real p: frame.s
            width: 14 * p; height: 11 * p
            Rectangle { x: 0; y: 0; width: 4 * lg.p; height: width; color: lg.color }
            Rectangle { x: 5 * lg.p; y: 0; width: 4 * lg.p; height: width; color: lg.color }
            Rectangle { x: 0; y: 5 * lg.p; width: 4 * lg.p; height: width; color: lg.color }
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: lg.color; strokeWidth: 1.5 * lg.p; fillColor: "transparent"
                    startX: 14 * lg.p; startY: 8.5 * lg.p
                    PathLine { x: 8 * lg.p; y: 8.5 * lg.p }
                }
                ShapePath {
                    strokeColor: "transparent"; fillColor: lg.color
                    startX: 5.4 * lg.p; startY: 8.5 * lg.p
                    PathLine { x: 8.8 * lg.p; y: 5.6 * lg.p }
                    PathLine { x: 8.8 * lg.p; y: 11.4 * lg.p }
                    PathLine { x: 5.4 * lg.p; y: 8.5 * lg.p }
                }
            }
        }
        // What Media Player shows without a cover: a glass note in a frame,
        // drawn in a 100 x 100 box and scaled
        component NoteArt: Rectangle {
            id: na
            border.color: "#a8bcd0dc"; border.width: Math.max(1, frame.s)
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
                    fillGradient: LinearGradient {
                        x1: 30; y1: 15; x2: 70; y2: 88
                        GradientStop { position: 0; color: "#ffffff" }
                        GradientStop { position: 0.4; color: "#dce7f4" }
                        GradientStop { position: 0.75; color: "#a6bdd8" }
                        GradientStop { position: 1; color: "#8aa5c6" }
                    }
                    PathSvg { path: "M 52.5 70 L 52.5 18 L 58 18 L 58 66 Z M 58 18 C 60 27 68 31 73 38 C 78 45 78 55 72 63 C 74 54 72 47 66 42 C 62 39 59 38 58 37 Z" }
                    fillRule: ShapePath.WindingFill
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

        // ------------------------------------------------------ the view
        Item {
            id: face
            width: frame.bodyWidth
            height: frame.bodyHeight
            readonly property real s: frame.s
            readonly property real pad: 8 * s
            readonly property real titleH: 22 * s
            readonly property real rowY: height - 42 * s     // the transport, 36 high
            readonly property real rowC: rowY + 18 * s
            readonly property real seekY: rowY - 12 * s      // the seek bar's 10 high band
            readonly property real captionH: 30 * s
            readonly property real captionY: seekY - captionH - s

            // The transport's parts, widths from the orb's middle outwards;
            // its level is the most of it that fits: 0 all and the whole
            // time, 1 the time played, 2 no time, 3 no volume, 4 no Shuffle
            // or Repeat, 5 no Stop or Mute
            readonly property real pillHalf: 49 * s
            readonly property real gStop: 24 * s
            readonly property real gGroup: 55 * s
            readonly property real gMute: 25 * s
            readonly property real gSlider: 56 * s
            readonly property real endPad: 10 * s
            readonly property bool fullScreenButton: !!root.player && root.player.canSetFullscreen
            readonly property real sideW: fullScreenButton ? 26 * s : 0
            function halfWidth(l) {
                const lft = endPad + (l <= 3 ? gGroup : 0) + (l <= 4 ? gStop : 0) + pillHalf;
                const rgt = pillHalf + (l <= 4 ? gMute : 0) + (l <= 2 ? gSlider : 0) + endPad;
                return Math.max(lft, rgt);
            }
            function timeWidth(l) {
                if (!root.player)
                    return 0;
                return l === 0 ? timeLong.width + 8 * s : l === 1 ? timeShort.width + 8 * s : 0;
            }
            readonly property int level: {
                for (let l = 0; l < 5; ++l) {
                    if (2 * pad + timeWidth(l) + 2 * halfWidth(l) + sideW <= width)
                        return l;
                }
                return 5;
            }
            readonly property real half: halfWidth(level)
            // the capsule in the middle, moved over where the time needs it
            readonly property real cx: Math.min(Math.max(width / 2, pad + timeWidth(level) + half),
                                                width - pad - sideW - half)

            TextMetrics { // the time's widths, digits as zeros so that they hold still
                id: timeLong
                font: time.font
                text: (root.fmt(root.pos) + (root.length > 0 ? " / " + root.fmt(root.length) : "")).replace(/\d/g, "0")
            }
            TextMetrics {
                id: timeShort
                font: time.font
                text: root.fmt(root.pos).replace(/\d/g, "0")
            }

            // ------------------------------------------------- background
            Repeater { // soft shadow
                model: [[1, 0.22], [2, 0.12], [3, 0.07], [4, 0.04]]
                Rectangle {
                    required property var modelData
                    readonly property real e: modelData[0] * face.s
                    x: -e; y: -e + 2 * face.s
                    width: face.width + 2 * e; height: face.height + 2 * e
                    radius: 6 * face.s + e
                    color: Qt.rgba(0, 0, 0, modelData[1])
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: 6 * face.s
                color: "#010204"
            }
            Item { // Media Player's blue glow across the middle, black above and below
                anchors.fill: parent
                anchors.margins: Math.max(1, face.s)
                clip: true
                Rectangle {
                    id: glowBand
                    width: parent.width
                    y: face.titleH * 0.3
                    height: face.seekY - y
                    gradient: Gradient {
                        GradientStop { position: 0.00; color: "#010204" }
                        GradientStop { position: 0.14; color: "#040b12" }
                        GradientStop { position: 0.30; color: "#0b2236" }
                        GradientStop { position: 0.46; color: "#12354f" }
                        GradientStop { position: 0.56; color: "#163e5e" }
                        GradientStop { position: 0.68; color: "#0f2d48" }
                        GradientStop { position: 0.84; color: "#06111e" }
                        GradientStop { position: 1.00; color: "#010204" }
                    }
                }
                Repeater { // soft rays of light, as in Media Player's view
                    model: [[0.24, -16, 0.8], [0.43, 6, 0.45], [0.68, -8, 1.0], [0.86, 12, 0.5]]
                    Shape {
                        required property var modelData
                        readonly property real d: glowBand.height * 0.92
                        x: face.width * modelData[0] - d / 2
                        y: glowBand.y + (glowBand.height - d) / 2
                        width: d; height: d
                        transform: [
                            Scale { origin.x: d / 2; origin.y: d / 2; xScale: 0.18 },
                            Rotation { origin.x: d / 2; origin.y: d / 2; angle: modelData[1] }
                        ]
                        ShapePath {
                            strokeColor: "transparent"
                            fillGradient: RadialGradient {
                                centerX: d / 2; centerY: d / 2; centerRadius: d / 2
                                focalX: centerX; focalY: centerY
                                GradientStop { position: 0; color: Qt.rgba(0.30, 0.56, 0.80, 0.16 * modelData[2]) }
                                GradientStop { position: 1; color: Qt.rgba(0.30, 0.56, 0.80, 0) }
                            }
                            PathAngleArc { centerX: d / 2; centerY: d / 2; radiusX: d / 2; radiusY: d / 2; startAngle: 0; sweepAngle: 360 }
                        }
                    }
                }
                Rectangle { // darker at the sides
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#70000000" }
                        GradientStop { position: 0.22; color: "#00000000" }
                        GradientStop { position: 0.78; color: "#00000000" }
                        GradientStop { position: 1; color: "#70000000" }
                    }
                }
            }
            Rectangle { // edge: dark outside, a faint light inside
                anchors.fill: parent
                radius: 6 * face.s
                color: "transparent"
                border.color: "#000000"; border.width: Math.max(1, face.s)
                Rectangle {
                    anchors.fill: parent; anchors.margins: Math.max(1, face.s)
                    radius: 5 * face.s
                    color: "transparent"
                    border.color: "#1effffff"; border.width: Math.max(1, face.s)
                }
            }

            // ------------------------------------------------- title, Switch to the player
            Text {
                x: face.pad; y: 0
                width: (library.visible ? library.x - 6 * face.s : face.width - face.pad) - x
                height: face.titleH
                verticalAlignment: Text.AlignVCenter
                text: root.player ? (root.track || root.player.identity) : ""
                color: "white"
                font.pixelSize: 12 * face.s
                elide: Text.ElideRight
            }
            TButton {
                id: library
                x: face.width - face.pad - width + 3 * face.s; y: (face.titleH - height) / 2 + face.s
                width: 20 * face.s; height: 17 * face.s
                visible: !!root.player && root.player.canRaise
                mainText: i18n("Switch to %1", root.player ? root.player.identity : "")
                onClicked: root.player.Raise()
                LibraryGlyph { anchors.centerIn: parent; color: library.glyph }
            }

            // ------------------------------------------------- cover
            Item {
                id: artArea
                x: face.pad; y: face.titleH + 2 * face.s
                width: face.width - 2 * face.pad
                height: Math.max(0, face.captionY - 3 * face.s - y)
                readonly property real side: Math.min(width, height) * 0.94
                readonly property bool hasCover: root.art !== "" && cover.status === Image.Ready

                Image {
                    id: cover
                    anchors.centerIn: parent
                    width: artArea.width * 0.94; height: artArea.height * 0.94
                    source: root.art
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    smooth: true
                    mipmap: true
                    sourceSize: Qt.size(640, 640)
                    visible: artArea.hasCover
                }
                PlasmaCore.ToolTipArea {
                    id: artBox
                    anchors.centerIn: parent
                    width: artArea.hasCover ? cover.paintedWidth : artArea.side
                    height: artArea.hasCover ? cover.paintedHeight : artArea.side
                    active: !!root.player
                    mainText: root.track || (root.player ? root.player.identity : "")
                    subText: [root.artist, root.album].filter(s => s).join(" · ")
                    Rectangle { // the cover's frame, a shadow under it
                        visible: artArea.hasCover
                        x: -face.s; y: -face.s
                        width: parent.width + 2 * face.s; height: parent.height + 2 * face.s
                        color: "transparent"
                        border.color: "#78c8d8e8"; border.width: Math.max(1, face.s)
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

            // ----------------------------- the line being sung, or who and from what
            Text {
                x: face.pad; y: face.captionY
                width: face.width - 2 * face.pad; height: face.captionH
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                lineHeight: 0.95
                text: !root.player ? i18n("No media playing") : (root.lyric || root.byline)
                color: root.lyric || !root.player ? "white" : "#a6bacd"
                font.pixelSize: (root.lyric ? 12.5 : 11.5) * face.s
                font.weight: root.lyric ? Font.DemiBold : Font.Normal
                style: Text.Outline; styleColor: "#c0000000"
            }

            // ------------------------------------------------- seek bar
            Item {
                id: seek
                x: face.pad; y: face.seekY
                width: face.width - 2 * face.pad; height: 10 * face.s
                enabled: !!root.player && root.player.canSeek && root.length > 0
                property real dragTo: -1     // where it is being dragged to, 0..1
                readonly property real frac: dragTo >= 0 ? dragTo
                    : root.length > 0 ? Math.max(0, Math.min(1, root.pos / root.length)) : 0
                Rectangle { // the tube
                    id: tube
                    y: (parent.height - height) / 2
                    width: parent.width; height: 5 * face.s
                    radius: height / 2
                    color: "#040506"
                    border.color: "#4a4d51"; border.width: Math.max(1, face.s)
                }
                Rectangle { // played
                    y: tube.y
                    width: Math.max(height, tube.width * seek.frac); height: tube.height
                    radius: height / 2
                    visible: seek.frac > 0
                    border.color: "#0a3466"; border.width: Math.max(1, face.s)
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#a2c8ee" }
                        GradientStop { position: 0.35; color: "#2c6fc2" }
                        GradientStop { position: 1; color: "#0d4a98" }
                    }
                }
                GlassKnob {
                    visible: seek.enabled && (seekArea.containsMouse || seekArea.pressed)
                    width: 11 * face.s; height: width
                    x: tube.width * seek.frac - width / 2
                    y: (seek.height - height) / 2
                }
                MouseArea {
                    id: seekArea
                    anchors.fill: parent
                    anchors.topMargin: -2 * face.s
                    anchors.bottomMargin: -2 * face.s
                    hoverEnabled: true
                    preventStealing: true // a seek, not a move of the gadget
                    cursorShape: seek.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onPressed: mouse => seek.dragTo = Math.max(0, Math.min(1, mouse.x / width))
                    onPositionChanged: mouse => {
                        if (pressed)
                            seek.dragTo = Math.max(0, Math.min(1, mouse.x / width));
                    }
                    onReleased: {
                        if (seek.dragTo >= 0)
                            root.seekTo(seek.dragTo);
                        seek.dragTo = -1;
                    }
                    onCanceled: seek.dragTo = -1
                }
            }

            // ------------------------------------------------- transport
            Text {
                id: time
                visible: face.level <= 1 && !!root.player
                anchors.right: capsule.left
                anchors.rightMargin: 8 * face.s
                anchors.verticalCenter: capsule.verticalCenter
                readonly property real shown: seek.dragTo >= 0 ? seek.dragTo * root.length : root.pos
                text: root.fmt(shown) + (face.level === 0 && root.length > 0 ? " / " + root.fmt(root.length) : "")
                color: "white"
                font.pixelSize: 11.5 * face.s
            }
            Rectangle { // the capsule
                id: capsule
                x: face.cx - face.half
                y: face.rowC - height / 2
                width: 2 * face.half; height: 26 * face.s
                radius: height / 2
                border.color: "#61676d"; border.width: Math.max(1, face.s)
                gradient: Gradient {
                    GradientStop { position: 0; color: "#f0474b50" }
                    GradientStop { position: 0.5; color: "#f03b3e42" }
                    GradientStop { position: 1; color: "#f02e3134" }
                }
                Rectangle { // a dark line round it
                    anchors.fill: parent; anchors.margins: -Math.max(1, face.s)
                    radius: height / 2
                    color: "transparent"
                    border.color: "#c0000000"; border.width: Math.max(1, face.s)
                }
            }

            // Shuffle, Repeat and the line after them
            TButton {
                id: shuffleButton
                visible: face.level <= 3
                x: face.cx - face.pillHalf - (face.level <= 4 ? face.gStop : 0) - face.gGroup
                y: face.rowC - height / 2
                width: 22 * face.s; height: 22 * face.s
                enabled: root.canControl && root.shuffle !== Mpris.ShuffleStatus.Unknown
                lit: root.shuffle === Mpris.ShuffleStatus.On
                mainText: lit ? i18n("Turn shuffle off") : i18n("Turn shuffle on")
                onClicked: root.toggleShuffle()
                ShuffleGlyph { anchors.centerIn: parent; color: shuffleButton.glyph }
            }
            TButton {
                id: repeatButton
                visible: face.level <= 3
                x: shuffleButton.x + 24 * face.s
                y: face.rowC - height / 2
                width: 22 * face.s; height: 22 * face.s
                enabled: root.canControl && root.loop !== Mpris.LoopStatus.Unknown
                lit: root.loop === Mpris.LoopStatus.Playlist || root.loop === Mpris.LoopStatus.Track
                mainText: lit ? i18n("Turn repeat off") : i18n("Turn repeat on")
                onClicked: root.toggleRepeat()
                RepeatGlyph {
                    anchors.centerIn: parent
                    color: repeatButton.glyph
                    one: root.loop === Mpris.LoopStatus.Track
                }
            }
            Row {
                visible: face.level <= 3
                x: shuffleButton.x + 50 * face.s
                y: face.rowC - height / 2
                Rectangle { width: Math.max(1, face.s); height: 16 * face.s; color: "#1a1c1f" }
                Rectangle { width: Math.max(1, face.s); height: 16 * face.s; color: "#62686e" }
            }

            TButton {
                id: stopButton
                visible: face.level <= 4
                x: face.cx - face.pillHalf - face.gStop + face.s
                y: face.rowC - height / 2
                width: 20 * face.s; height: 20 * face.s
                enabled: !!root.player && root.player.canStop && root.player.playbackStatus !== Mpris.PlaybackStatus.Stopped
                mainText: i18n("Stop")
                onClicked: root.player.Stop()
                Rectangle {
                    anchors.centerIn: parent
                    width: 9 * face.s; height: width
                    border.color: "#50000000"; border.width: Math.max(1, face.s)
                    gradient: Gradient {
                        GradientStop { position: 0; color: stopButton.hot ? "#ffffff" : "#f4f6f8" }
                        GradientStop { position: 1; color: stopButton.hot ? "#e8f4ff" : "#c8d0d8" }
                    }
                }
            }

            // Previous and Next: the two ends of a box behind the orb
            Rectangle {
                id: pill
                x: face.cx - face.pillHalf
                y: face.rowC - height / 2
                width: 2 * face.pillHalf; height: 20 * face.s
                radius: 4 * face.s
                border.color: "#70767c"; border.width: Math.max(1, face.s)
                gradient: Gradient {
                    GradientStop { position: 0; color: "#4a4e53" }
                    GradientStop { position: 0.5; color: "#3a3d41" }
                    GradientStop { position: 1; color: "#2f3235" }
                }
            }
            TButton {
                id: prevButton
                x: pill.x + face.s; y: pill.y + face.s
                width: face.pillHalf - 17 * face.s; height: pill.height - 2 * face.s
                enabled: !!root.player && root.player.canGoPrevious
                mainText: i18n("Previous")
                onClicked: root.player.Previous()
                SkipGlyph {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: -2 * face.s
                    color: prevButton.glyph
                }
            }
            TButton {
                id: nextButton
                x: face.cx + 16 * face.s; y: pill.y + face.s
                width: face.pillHalf - 17 * face.s; height: pill.height - 2 * face.s
                enabled: !!root.player && root.player.canGoNext
                mainText: i18n("Next")
                onClicked: root.player.Next()
                SkipGlyph {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 2 * face.s
                    next: true
                    color: nextButton.glyph
                }
            }

            // the orb: Play or Pause
            PlasmaCore.ToolTipArea {
                id: orb
                readonly property real d: 34 * face.s
                x: face.cx - d / 2
                y: face.rowC - d / 2
                width: d; height: d
                enabled: !!root.player && (root.player.canPlay || root.player.canPause)
                mainText: root.playing ? i18n("Pause") : i18n("Play")
                Rectangle { // the dark ring with its light rim
                    anchors.fill: parent
                    radius: width / 2
                    color: "#16191d"
                    border.color: "#7c838a"; border.width: Math.max(1, face.s)
                }
                Rectangle { // the glass: light above, deep blue below
                    id: glass
                    anchors.fill: parent; anchors.margins: 3 * face.s
                    radius: width / 2
                    border.color: "#0b2a5e"; border.width: Math.max(1, face.s)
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
                    x: glass.x + glass.width * 0.16; y: glass.y + face.s
                    width: glass.width * 0.68; height: glass.height * 0.44
                    radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#a8ffffff" }
                        GradientStop { position: 1; color: "#10ffffff" }
                    }
                }
                Shape { // play
                    visible: !root.playing
                    x: 13 * face.s; y: 10.5 * face.s
                    width: 10 * face.s; height: 13 * face.s
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "#60001838"; strokeWidth: Math.max(1, face.s)
                        fillColor: "white"
                        joinStyle: ShapePath.RoundJoin
                        startX: 0; startY: 0
                        PathLine { x: 10 * face.s; y: 6.5 * face.s }
                        PathLine { x: 0; y: 13 * face.s }
                        PathLine { x: 0; y: 0 }
                    }
                }
                Repeater { // pause
                    model: root.playing ? [11.5, 18.5] : []
                    Rectangle {
                        required property real modelData
                        x: modelData * face.s; y: 10.5 * face.s
                        width: 4 * face.s; height: 13 * face.s
                        radius: face.s
                        border.color: "#60001838"; border.width: Math.max(1, face.s)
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

            // Mute and the volume
            TButton {
                id: muteButton
                visible: face.level <= 4
                x: face.cx + face.pillHalf + 3 * face.s
                y: face.rowC - height / 2
                width: 22 * face.s; height: 20 * face.s
                enabled: root.canControl
                mainText: root.volume > 0 ? i18n("Mute") : i18n("Sound")
                onClicked: root.toggleMute()
                SpeakerGlyph {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: face.s
                    color: muteButton.glyph
                    level: root.player ? root.volume : 1
                }
            }
            Item {
                id: volumeSlider
                visible: face.level <= 2
                x: muteButton.x + face.gMute
                y: face.rowC - height / 2
                width: 50 * face.s; height: 14 * face.s
                enabled: root.canControl
                opacity: enabled ? 1 : 0.35
                property real dragTo: -1
                readonly property real value: dragTo >= 0 ? dragTo : root.volume
                Rectangle { // the track
                    id: volTrack
                    y: (parent.height - height) / 2
                    width: parent.width; height: 4 * face.s
                    radius: height / 2
                    color: "#16181a"
                    border.color: "#5e646a"; border.width: Math.max(1, face.s)
                }
                Rectangle { // up to the knob
                    y: volTrack.y
                    width: Math.max(height, volTrack.width * volumeSlider.value); height: volTrack.height
                    radius: height / 2
                    visible: volumeSlider.value > 0
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#8ab8e6" }
                        GradientStop { position: 0.5; color: "#2a66b8" }
                        GradientStop { position: 1; color: "#10468e" }
                    }
                }
                GlassKnob {
                    width: 11 * face.s; height: width
                    x: (volumeSlider.width - width) * volumeSlider.value
                    y: (volumeSlider.height - height) / 2
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -2 * face.s
                    preventStealing: true // a change of volume, not a move of the gadget
                    function valueAt(mx) { return Math.max(0, Math.min(1, (mx - 2 * face.s) / volumeSlider.width)); }
                    onPressed: mouse => {
                        volumeSlider.dragTo = valueAt(mouse.x);
                        root.setVolume(volumeSlider.dragTo);
                    }
                    onPositionChanged: mouse => {
                        if (!pressed)
                            return;
                        volumeSlider.dragTo = valueAt(mouse.x);
                        root.setVolume(volumeSlider.dragTo);
                    }
                    onReleased: volumeSlider.dragTo = -1
                    onCanceled: volumeSlider.dragTo = -1
                    onWheel: wheel => root.setVolume(root.volume + (wheel.angleDelta.y > 0 ? 0.05 : -0.05))
                }
            }

            // Full screen, where the player can
            TButton {
                id: fullScreen
                visible: face.fullScreenButton
                x: face.width - face.pad - width + 2 * face.s
                y: face.rowC - height / 2
                width: 20 * face.s; height: 20 * face.s
                enabled: root.canControl || !!root.player
                mainText: root.player && root.player.fullscreen ? i18n("Exit full screen") : i18n("View full screen")
                onClicked: root.player.fullscreen = !root.player.fullscreen
                FullScreenGlyph { anchors.centerIn: parent; color: fullScreen.glyph }
            }
        }
    }
}
