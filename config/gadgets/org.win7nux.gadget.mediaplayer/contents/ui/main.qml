/*
    Win7Nux Media Player gadget: a glass card in Windows Media Player's blue,
    with the cover of what is playing at the top, its title and its artist
    under it, the position and the length with a bar, Previous, Play/Pause and
    Next, and four lines of the lyrics at the foot, the line being sung
    highlighted. Drawn in QML, with no Media Player artwork.

    Its size is free: drag any edge or corner (unless the gadget is locked).
    The layout keeps its proportions and sits in the middle of the room it is
    given. Click the cover to shrink the gadget to the cover alone; click it
    again to bring the layout back (the settings say what a click does).

    The player followed is the one Plasma's media controls follow (MPRIS):
    the one playing, else the last used. Its window opens from the menu.

    Lyrics: time-synced lyrics from LRCLIB (lrclib.net, free, no account), asked
    for with the track's title, artist, album and length, once per track, and
    remembered while Plasma runs. Their timings are stretched to the length of
    the version playing, so another source of the same song stays in step. Where
    there are no synced lyrics the panel folds away. The chevron opens and folds
    the panel (lyricsOpen); A- and A+ size its lines (lyricScale). The card's
    height, the panel and the scroll of the lines animate.

    Settings: the wrench on the strip, or Options in the menu: the look, the bar, the
    lyrics, the behaviour, and the custom CSS (mpcss.js), whose rules for the parts win
    over the settings. Each one is read live. The buttons and the frame are drawn in the
    art, so they keep their look unless a rule or a setting says otherwise.

    Cost, kept light: the only thing polled is the player's position, read once
    a second while a track plays (one D-Bus call). The next lyric line is waited
    for with one single-shot timer, and only while the lyrics are open. Only the
    lines near the one sung move; the rest are out of sight and are set at once.
    Lightest (Behaviour) also turns off the motion, glows, shine and tooltips.

    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.mpris as Mpris
import "gadget" as Gadget
import "mpcss.js" as Css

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
    // ------------------------------------------------------------ settings
    // The settings page (contents/config) sets these. Each is read live, so a change shows
    // at once; the defaults are the look as drawn (main.xml).
    readonly property bool lightest: Plasmoid.configuration.lightest     // no motion, glows, shine, tooltips
    readonly property real animK: lightest ? 0 : Plasmoid.configuration.animSpeed / 100    // 0: no animation
    readonly property bool tips: Plasmoid.configuration.tooltips && !lightest
    readonly property string fontName: Plasmoid.configuration.fontFamily
    readonly property bool showLyrics: Plasmoid.configuration.showLyrics
    readonly property int lyricDelay: Plasmoid.configuration.lyricDelay     // ms: + shows the lines later
    // the lines' place: centred, left or right (a rule for .mp-lyric may set its own)
    readonly property string lyricAlignName: Plasmoid.configuration.lyricAlign === 1 ? "left"
                                           : Plasmoid.configuration.lyricAlign === 2 ? "right" : "center"
    readonly property int lyricOrigin: Plasmoid.configuration.lyricAlign === 1 ? Item.Left
                                     : Plasmoid.configuration.lyricAlign === 2 ? Item.Right
                                     : Item.Center
    // the orb's glow: Windows Media Player's own, or a light of the chosen bar colour
    readonly property color glowColour: Plasmoid.configuration.wmpBar ? "#7fe0ff"
                                      : Qt.lighter(Plasmoid.configuration.barColour, 1.3)
    readonly property string artistAlbum: [artist, album].filter(s => s).join(" — ")

    // ------------------------------------------------------------ custom CSS
    // The custom CSS (mpcss.js), parsed when its text changes. A part asks for a property with
    // the classes it belongs to (its own first, then its group); a rule that sets it wins over
    // the setting given as the fallback. Sizes are design units.
    readonly property var sheet: Css.parse(Plasmoid.configuration.customCss)
    function cssColour(names, props, fb) { return Css.colour(sheet, names, props, fb); }
    function cssNumber(names, prop, fb) { return Css.number(sheet, names, prop, fb); }
    function cssFamily(names, fb) { return Css.family(sheet, names, fb); }
    function cssHas(names, prop) { return Css.has(sheet, names, prop); }
    function cssOn(names) { return Css.shown(sheet, names); }
    function cssOpacity(names, fb) { return Css.opacity(sheet, names, fb); }
    function cssBold(names, fb) { return Css.bold(sheet, names, fb); }
    function cssItalic(names, fb) { return Css.italic(sheet, names, fb); }
    function cssAlign(names, fb) { return Css.align(sheet, names, fb); }
    function alignOf(a) { return a === "left" ? Text.AlignLeft : a === "right" ? Text.AlignRight : Text.AlignHCenter; }
    // the played part's colours from the bar settings, unless .mp-bar sets a background
    function barStyleStops() {
        const c = Plasmoid.configuration.barColour;
        const style = Plasmoid.configuration.barStyle;
        if (style === 1)
            return [{ c: c, p: 0 }];
        if (style === 2)
            return [{ c: c, p: 0 }, { c: Plasmoid.configuration.barColour2, p: 1 }];
        return [{ c: Qt.lighter(c, 1.4), p: 0 }, { c: c, p: 0.5 }, { c: Qt.darker(c, 1.25), p: 1 }];
    }
    readonly property var barSpec: Css.fill(sheet, ["mp-bar"],
                                           { stops: barStyleStops(), vertical: Plasmoid.configuration.barStyle !== 2 })
    // a live groove: the setting, or a rule that gives .mp-track a background
    readonly property bool grooveOn: Plasmoid.configuration.barGroove
                                     || cssHas(["mp-track"], "background-color") || cssHas(["mp-track"], "background")

    // ------------------------------------------------------------- position
    // The player's last report, carried on by the clock while it plays
    property real basePos: 0            // µs
    property real baseAt: 0             // ms since the epoch
    property bool baseRunning: false
    property real shownPos: 0           // µs: what the labels and the bar show
    readonly property real fraction: length > 0 ? Math.min(1, shownPos / length) : 0
    function positionNow() {
        return baseRunning ? basePos + (Date.now() - baseAt) * 1000 * (player && player.rate > 0 ? player.rate : 1)
                           : basePos;
    }
    function rebase(pos) {
        basePos = pos;
        baseAt = Date.now();
        baseRunning = playing;
        shownPos = pos;
        syncLine();
    }
    function timeText(us) {
        const s = Math.max(0, Math.floor(us / 1000000));
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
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
    // The player's position is read once a second while a track plays. A seek
    // or a stall made in the player is caught within a second, so the lyric
    // line is set from where the audio really is. That one D-Bus read is all
    // that ticks here; the labels follow it (rebase), and the next lyric line
    // is waited for with lineTimer
    Timer {
        id: positionClock
        interval: 1000
        repeat: true
        running: root.playing
        onTriggered: if (root.player) root.player.updatePosition()
    }

    // --------------------------------------------------------------- lyrics
    readonly property string lrclib: "https://lrclib.net/api/"
    property var lines: []              // [{t: ms, text}], in time order
    property int line: -1               // the one being sung
    property bool lyricsPending: false  // asked of LRCLIB, not answered yet
    property string lyricsKey: ""
    property var cache: ({})            // lyricsKey -> lines
    property var lyricsRequest: null
    Timer {
        id: lyricsDeadline
        interval: 8000
        onTriggered: {
            root.cancelLyricsRequest();
            root.lyricsPending = false;
        }
    }
    // The panel under the layout: open while there are lyrics (or while they are asked
    // for), folded away otherwise or by the chevron. lyricT goes 0 -> 1 with the card's
    // height; lyricZoom is the lines' size. Both animate.
    readonly property bool lyricsAvailable: showLyrics && cssOn(["mp-lyrics"]) && (lines.length > 0 || lyricsPending)
    readonly property bool lyricsWanted: Plasmoid.configuration.lyricsOpen && lyricsAvailable
    property real lyricT: lyricsWanted ? 1 : 0
    Behavior on lyricT { NumberAnimation { duration: 340 * root.animK; easing.type: Easing.InOutCubic } }
    property real lyricZoom: Plasmoid.configuration.lyricScale
    Behavior on lyricZoom { NumberAnimation { duration: 240 * root.animK; easing.type: Easing.OutCubic } }
    function setLyricScale(v) {
        Plasmoid.configuration.lyricScale = Math.round(Math.max(0.7, Math.min(1.6, v)) * 10) / 10;
    }

    onTrackChanged: Qt.callLater(lookUpLyrics)
    onArtistChanged: Qt.callLater(lookUpLyrics)
    onAlbumChanged: Qt.callLater(lookUpLyrics)
    onLengthChanged: Qt.callLater(lookUpLyrics)
    onShowLyricsChanged: Qt.callLater(lookUpLyrics)

    function lookUpLyrics() {
        const exact = length / 1000000;   // seconds, as the player has them
        const secs = Math.round(exact);
        const key = track ? [artist, track, album, secs].join("\n") : "";
        if (!showLyrics) {              // off: nothing asked, nothing shown; a later look-up starts afresh
            lyricsDeadline.stop();
            cancelLyricsRequest();
            lyricsKey = "";
            lines = [];
            line = -1;
            lyricsPending = false;
            return;
        }
        if (key === lyricsKey)
            return;
        lyricsDeadline.stop();
        cancelLyricsRequest();
        lyricsKey = key;
        lines = [];
        line = -1;
        lyricsPending = false;
        if (player)
            player.updatePosition();    // another track: most likely back at the start
        if (!key)
            return;
        if (key in cache) {
            lines = cache[key];
            syncLine();
            return;
        }
        lyricsPending = true;           // the panel stays open while LRCLIB is asked
        lyricsDeadline.restart();
        const found = (synced, duration) => {
            if (key !== lyricsKey)
                return;                 // another track by now
            lyricsDeadline.stop();
            cache[key] = synced ? parseLrc(synced, timeScale(exact, duration)) : [];
            lines = cache[key];
            lyricsPending = false;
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
        const done = best => found(best ? best.lyrics : "", best ? best.duration : 0);
        const search = () => {
            getJson(lrclib + "search?track_name=" + encodeURIComponent(t)
                    + (a ? "&artist_name=" + encodeURIComponent(a) : ""), list => {
                const best = pick(list, secs);
                if (best || !a)
                    done(best);
                else
                    getJson(lrclib + "search?q=" + encodeURIComponent(t + " " + a), list2 => done(pick(list2, secs)));
            });
        };
        // the exact tags first, as music players give them
        if (album && secs > 0 && artist) {
            getJson(lrclib + "get?track_name=" + encodeURIComponent(track) + "&artist_name=" + encodeURIComponent(artist)
                    + "&album_name=" + encodeURIComponent(album) + "&duration=" + secs, hit => {
                if (hit && hit.syncedLyrics)
                    found(hit.syncedLyrics, hit.duration || 0);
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
                .replace(/\s*[-|]\s*$/, "")       // a separator left at the end
                .trim();
    }
    // of the results with synced lyrics, the closest in length
    function pick(list, secs) {
        if (!Array.isArray(list))
            return null;
        let best = null;
        for (const r of list) {
            if (!r || !r.syncedLyrics)
                continue;
            const off = secs > 0 && r.duration ? Math.abs(r.duration - secs) : 0;
            if (off > 8)
                continue;
            if (!best || off < best.off)
                best = { off: off, lyrics: r.syncedLyrics, duration: r.duration || 0 };
        }
        return best;
    }
    function cancelLyricsRequest() {
        const xhr = lyricsRequest;
        lyricsRequest = null;
        if (xhr)
            xhr.abort();
    }
    function getJson(url, done) {
        const xhr = new XMLHttpRequest();
        lyricsRequest = xhr;
        xhr.onreadystatechange = () => {
            if (xhr !== lyricsRequest || xhr.readyState !== XMLHttpRequest.DONE)
                return;
            lyricsRequest = null;
            let json = null;
            if (xhr.status === 200) {
                try { json = JSON.parse(xhr.responseText); } catch (e) { json = null; }
            }
            done(json);
        };
        xhr.open("GET", url);
        // LRCLIB asks its clients to say who they are
        xhr.setRequestHeader("Lrclib-Client", "MediaPlayerGadget/1.0");
        xhr.send();
    }
    // LRCLIB's timings follow the version they were written for. A track that
    // runs a little longer or shorter (another master, another source) has its
    // timings stretched to its own length, so the lines stay with the singing
    // instead of sliding a second or two. Only small differences are stretched;
    // a fixed lead-in difference cannot be known from here.
    function timeScale(exact, duration) {
        if (!(exact > 0) || !(duration > 0))
            return 1;
        const k = exact / duration;
        return Math.abs(k - 1) <= 0.1 ? k : 1;
    }
    // "[01:02.34][02:10.00] words" lines, in time order, stretched by scale
    function parseLrc(text, scale) {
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
                out.push({ t: t * scale, text: words });
        }
        out.sort((x, y) => x.t - y.t);
        return out;
    }
    function syncLine() {
        if (!player || lines.length === 0) {
            line = -1;
            lineTimer.stop();
            return;
        }
        // the timing offset: lyricDelay ms moves the lines later
        const now = positionNow() / 1000 + 200 - lyricDelay;     // a line shows a moment before it is sung
        let lo = 0, hi = lines.length - 1, at = -1;
        while (lo <= hi) {
            const mid = (lo + hi) >> 1;
            if (lines[mid].t <= now) {
                at = mid;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        line = at;
        // the next line falls due at its time: it is waited for, not polled for
        if (playing && lyricsWanted && at + 1 < lines.length) {
            lineTimer.interval = Math.max(20, Math.ceil(lines[at + 1].t - now) + 10);
            lineTimer.restart();
        } else {
            lineTimer.stop();
        }
    }
    onLyricDelayChanged: syncLine()
    onLyricsWantedChanged: syncLine()
    Timer {
        id: lineTimer
        repeat: false
        onTriggered: root.syncLine()
    }

    // A gadget placed before the 240 x 404 layout kept its old box: once, it
    // takes the layout's size
    Component.onCompleted: {
        if (Plasmoid.configuration.layoutVersion < 3) {
            Plasmoid.configuration.panelWidth = 240;
            Plasmoid.configuration.panelHeight = 404;
            Plasmoid.configuration.layoutVersion = 3;
        }
    }

    toolTipMainText: player ? (track || player.identity) : i18n("Media Player")
    toolTipSubText: artist

    // ------------------------------------------------------------------ face
    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        hasOptions: true
        resizable: true
        collapsible: true
        minimumBodySize: Qt.size(144, 240)
        maximumBodySize: Qt.size(1000, 1300)
        // the box is the drawing, scaled as a whole: 240 wide, and 403.33 tall with the
        // lyrics open or 312.2 folded away (see GadgetFrame: panelHeight is the scale);
        // in between, the card grows and shrinks with lyricT
        design: Qt.size(240, 403.33)
        designHeightNow: 312.2 + 91.13 * root.lyricT
        collapsedMin: 96
        collapsedMax: 1000
        collapseSide: face.coverSideFull / frame.u     // the cover's size in the layout
        openable: true
        openEnabled: !!root.player && root.player.canRaise
        openText: i18n("Open the player")
        onOpenRequested: {
            if (root.player)
                root.player.Raise();
        }
        // The design is 240 units wide (the reference's proportions) and the box is the
        // drawing (GadgetFrame design), so one scale fits it exactly. Collapsed, the box
        // is a square: its scale stays the one the cover always had (over the taller design)
        readonly property real k: collapsed ? bodyHeight / 403.33 : bodyWidth / 240

        // ------------------------------------------------------ parts
        // A soft round light: behind Previous or Next under the pointer,
        // and in the orb from below
        component Glow: Shape {
            id: glow
            property color color: root.cssColour(["mp-glow"], ["color"], "#56c6ff")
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
        // What Media Player shows without a cover: a glass note in a frame,
        // drawn in a 100 x 100 box and scaled
        component NoteArt: Rectangle {
            id: na
            border.color: "#a8bcd0dc"; border.width: Math.max(1, frame.k)
            gradient: Gradient {
                GradientStop { position: 0; color: "#e0b9d1e8" }
                GradientStop { position: 1; color: "#e02f5c8c" }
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
            readonly property bool collapsed: frame.collapsed
            // the card's height now: 312.2 folded, 403.33 open, between them as the panel moves
            readonly property real cardH: frame.designHeightNow * k
            // the layout's box, in the middle of the body
            readonly property real ox: (width - 240 * k) / 2
            readonly property real oy: (height - (frame.collapsed ? 403.33 : frame.designHeightNow) * k) / 2
            function px(d) { return ox + d * k; }
            function py(d) { return oy + d * k; }
            readonly property real coverSideFull: 160 * k      // the cover in the layout, device px

            // ----------------------------------------------- the glass card
            // One texture carries the glass, the rim, the cover's light frame and
            // shadow, the bar groove, the Previous and Next boxes with their icons,
            // the orb's glass and the divider. What changes is drawn live over it.
            // Until the texture is there, the card is a plain glass gradient.
            Rectangle { // the fallback glass
                visible: !face.collapsed && glassShort.status !== Image.Ready && glassLong.status !== Image.Ready && root.cssOn(["mp-glass"])
                opacity: Plasmoid.configuration.glassOpacity / 100 * root.cssOpacity(["mp-glass"], 1)
                x: face.ox; y: face.oy
                width: 240 * face.k; height: face.cardH
                radius: 22.2 * face.k
                border.color: "#a0e8f4ff"; border.width: Math.max(1, 1.4 * face.k)
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#c85ba6e6" }
                    GradientStop { position: 0.2; color: "#be3d86d4" }
                    GradientStop { position: 0.55; color: "#c81f5fae" }
                    GradientStop { position: 0.88; color: "#d20c376f" }
                    GradientStop { position: 1.0; color: "#d8082a5e" }
                }
            }
            Image { // the card folded away: the short glass, as it always was
                id: glassShort
                visible: !face.collapsed && root.lyricT <= 0 && root.cssOn(["mp-glass"])
                x: face.ox; y: face.oy
                width: 240 * face.k; height: 312.2 * face.k
                source: "glass-card-short.png"
                smooth: true
                mipmap: true
                opacity: Plasmoid.configuration.glassOpacity / 100 * root.cssOpacity(["mp-glass"], 1)
                layer.enabled: Plasmoid.configuration.glassTint > 0
                layer.effect: MultiEffect {
                    colorization: Plasmoid.configuration.glassTint / 100
                    colorizationColor: Plasmoid.configuration.glassTintColour
                }
            }
            Item { // open, or moving between the two: the long glass, cut at the card's height
                id: glassWrap
                visible: !face.collapsed && root.lyricT > 0 && root.cssOn(["mp-glass"])
                x: face.ox; y: face.oy
                width: 240 * face.k; height: face.cardH
                opacity: Plasmoid.configuration.glassOpacity / 100 * root.cssOpacity(["mp-glass"], 1)
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: cardMask
                    colorization: Plasmoid.configuration.glassTint / 100
                    colorizationColor: Plasmoid.configuration.glassTintColour
                }
                Image {
                    id: glassLong
                    width: 240 * face.k; height: 403.33 * face.k
                    source: "glass-card.png"
                    smooth: true
                    mipmap: true
                }
            }
            Rectangle { // the card's shape at its present height: the corners stay round as it moves
                id: cardMask
                visible: false
                layer.enabled: true
                width: 240 * face.k; height: face.cardH
                radius: 22.2 * face.k
            }

            // ------------------------------------------------ the cover
            // The photo box is at (44.44, 31.48), 158.15 x 160.74 units. The light
            // frame round it is in the texture; the corner overlay hides the photo's
            // square corners outside the rounded frame.
            Item {
                id: artArea
                visible: root.cssOn(["mp-cover"])
                opacity: root.cssOpacity(["mp-cover"], 1)
                readonly property real w: face.collapsed ? Math.min(face.width, face.height) : 158.15 * face.k
                readonly property real h: face.collapsed ? w : 160.74 * face.k
                x: face.collapsed ? (face.width - w) / 2 : face.px(44.44)
                y: face.collapsed ? (face.height - h) / 2 : face.py(31.48)
                width: w; height: h
                readonly property bool hasCover: root.art !== "" && cover.status === Image.Ready
                readonly property real corner: face.collapsed ? 14 * face.k : 0

                Item { // the photo and the note, cut to the card's round corners (not when collapsed)
                    id: artPic
                    anchors.fill: parent
                    layer.enabled: !face.collapsed
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: artMask
                    }
                    Image {
                        id: cover
                        anchors.fill: parent
                        source: root.art
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        smooth: true
                        mipmap: true
                        sourceSize: Qt.size(427, 434)
                        visible: artArea.hasCover
                    }
                    NoteArt {
                        anchors.fill: parent
                        visible: !artArea.hasCover
                        radius: artArea.corner
                        opacity: 1
                    }
                }
                Rectangle { // the photo's round corners: the mask of artPic (never drawn itself)
                    id: artMask
                    anchors.fill: parent
                    visible: false
                    layer.enabled: true
                    radius: root.cssNumber(["mp-cover"], "border-radius", 6.67) * face.k
                }
                PlasmaCore.ToolTipArea {
                    anchors.fill: parent
                    active: !!root.player && root.tips
                    mainText: root.track || (root.player ? root.player.identity : "")
                    subText: [root.artist, root.album].filter(s => s).join(" · ")
                    MouseArea { // a click: the cover alone, the player opened, or nothing (coverClick)
                        anchors.fill: parent
                        cursorShape: Plasmoid.configuration.coverClick === 2 ? Qt.ArrowCursor : Qt.PointingHandCursor
                        onClicked: {
                            if (Plasmoid.configuration.coverClick === 0)
                                frame.setCollapsed(!frame.collapsed);
                            else if (Plasmoid.configuration.coverClick === 1 && root.player && root.player.canRaise)
                                root.player.Raise();
                        }
                    }
                }
            }

            // ------------------------------------- the title, the artist
            Text {
                readonly property var names: ["mp-title", "mp-text"]
                readonly property real fs: root.cssNumber(names, "font-size", Plasmoid.configuration.titleSize)
                visible: !face.collapsed && Plasmoid.configuration.showTitle && root.cssOn(names)
                x: face.px(41.0); y: face.py(198.9)
                width: 164 * face.k; height: 30 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, "center"))
                verticalAlignment: Text.AlignTop
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.max(12.5, 14.8 * face.k * fs / 13)
                text: root.player ? (root.track || root.player.identity) : i18n("No media playing")
                color: root.cssColour(names, ["color"], Plasmoid.configuration.textColour)
                font.family: root.cssFamily(names, root.fontName)
                font.pixelSize: Math.max(10, fs * face.k)
                font.bold: root.cssBold(names, Plasmoid.configuration.titleBold)
                font.italic: root.cssItalic(names, false)
                opacity: root.cssOpacity(names, 1)
            }
            Text {
                readonly property var names: ["mp-artist", "mp-text"]
                visible: !face.collapsed && !!root.player && Plasmoid.configuration.showArtist && root.cssOn(names)
                x: face.px(16.3); y: face.py(233.3)
                width: 212 * face.k; height: 12 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, "center"))
                verticalAlignment: Text.AlignTop
                elide: Text.ElideRight
                text: root.artistAlbum
                color: root.cssColour(names, ["color"], Plasmoid.configuration.subTextColour)
                font.family: root.cssFamily(names, root.fontName)
                font.pixelSize: Math.max(9, root.cssNumber(names, "font-size", Plasmoid.configuration.artistSize) * face.k)
                font.bold: root.cssBold(names, false)
                font.italic: root.cssItalic(names, false)
                opacity: root.cssOpacity(names, 1)
            }

            // ------------------------------------- the position and the bar
            Text {
                readonly property var names: ["mp-time", "mp-text"]
                visible: !face.collapsed && Plasmoid.configuration.showTimes && root.cssOn(names)
                x: face.px(13.5); y: face.py(252.4)
                width: 30 * face.k; height: 10 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, "left"))
                verticalAlignment: Text.AlignTop
                text: root.player ? root.timeText(root.shownPos) : ""
                color: root.cssColour(names, ["color"], Plasmoid.configuration.textColour)
                font.family: root.cssFamily(names, root.fontName)
                font.pixelSize: Math.max(8, root.cssNumber(names, "font-size", Plasmoid.configuration.timeSize) * face.k)
                font.bold: root.cssBold(names, false)
                font.italic: root.cssItalic(names, false)
                opacity: root.cssOpacity(names, 1)
            }
            Text {
                readonly property var names: ["mp-time", "mp-text"]
                visible: !face.collapsed && Plasmoid.configuration.showTimes && root.cssOn(names)
                x: face.px(209.1); y: face.py(252.4)
                width: 30 * face.k; height: 10 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, "left"))
                verticalAlignment: Text.AlignTop
                text: root.player && root.length > 0 ? root.timeText(root.length) : ""
                color: root.cssColour(names, ["color"], Plasmoid.configuration.textColour)
                font.family: root.cssFamily(names, root.fontName)
                font.pixelSize: Math.max(8, root.cssNumber(names, "font-size", Plasmoid.configuration.timeSize) * face.k)
                font.bold: root.cssBold(names, false)
                font.italic: root.cssItalic(names, false)
                opacity: root.cssOpacity(names, 1)
            }
            Rectangle { // the groove: the one drawn in the art, or a live one in its own colour
                visible: !face.collapsed && root.grooveOn && root.cssOn(["mp-track"])
                readonly property real h: root.cssNumber(["mp-track"], "height", 9) * face.k
                x: face.px(40.0); y: face.py(259.5) - h / 2
                width: 160.4 * face.k
                height: h
                radius: height / 2
                color: root.cssColour(["mp-track"], ["background-color", "background"], Plasmoid.configuration.barGrooveColour)
                opacity: root.cssOpacity(["mp-track"], 1)
            }
            Rectangle { // the played part, over the groove
                id: playedPart
                visible: !face.collapsed && root.fraction > 0 && root.cssOn(["mp-bar"])
                readonly property real h: root.cssNumber(["mp-bar"], "height", Plasmoid.configuration.barHeight) * face.k
                x: face.px(40.0); y: face.py(259.235) - h / 2
                width: Math.max(height, 160.4 * face.k * root.fraction)
                height: h
                radius: root.cssHas(["mp-bar"], "border-radius")
                        ? Math.min(height / 2, root.cssNumber(["mp-bar"], "border-radius", 0) * face.k)
                        : Plasmoid.configuration.barRound / 100 * height / 2
                opacity: root.cssOpacity(["mp-bar"], 1)
                gradient: Plasmoid.configuration.wmpBar && !root.barSpec.css ? barWmp : barGrad
                Gradient { // Windows Media Player's blue
                    id: barWmp
                    GradientStop { position: 0.0; color: "#0f81e8" }
                    GradientStop { position: 0.083; color: "#51c1f9" }
                    GradientStop { position: 0.139; color: "#adfaff" }
                    GradientStop { position: 0.25; color: "#70e5fd" }
                    GradientStop { position: 0.417; color: "#46d8fd" }
                    GradientStop { position: 0.583; color: "#09b0fc" }
                    GradientStop { position: 0.75; color: "#0198fa" }
                    GradientStop { position: 0.917; color: "#1aaefb" }
                    GradientStop { position: 1.0; color: "#49caff" }
                }
                Gradient { // the bar's own: .mp-bar's CSS, else the bar settings
                    id: barGrad
                    orientation: root.barSpec.vertical ? Gradient.Vertical : Gradient.Horizontal
                    GradientStop { position: root.barSpec.stops[0].p; color: root.barSpec.stops[0].c }
                    GradientStop { position: root.barSpec.stops[1].p; color: root.barSpec.stops[1].c }
                    GradientStop { position: root.barSpec.stops[2].p; color: root.barSpec.stops[2].c }
                    GradientStop { position: root.barSpec.stops[3].p; color: root.barSpec.stops[3].c }
                }
                Rectangle { // the shine at the played part's end, moving with it
                    visible: Plasmoid.configuration.barShine && !root.lightest && root.cssOn(["mp-shine"])
                    anchors.right: parent.right
                    anchors.top: parent.top; anchors.bottom: parent.bottom
                    width: Math.min(parent.width, 22 * face.k)
                    radius: height / 2
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#00ffffff" }
                        GradientStop { position: 0.9; color: "#a6ffffff" }
                        GradientStop { position: 1; color: "#a6ffffff" }
                    }
                }
            }

            // ------------------------------------------- Previous and Next
            // The boxes and their glyphs are drawn live, so they stay crisp at any
            // size; the glass round them is in the texture. Next is Previous mirrored.
            Repeater {
                model: [false, true]
                Item {
                    id: skip
                    required property var modelData
                    readonly property bool go: !!root.player
                        && (modelData ? root.player.canGoNext : root.player.canGoPrevious)
                    visible: !face.collapsed
                    x: face.px(modelData ? 149.07 : 54.44); y: face.py(280.9)
                    width: 36.1 * face.k; height: 19.26 * face.k
                    Gradient { // box fill, sampled from the reference
                        id: fillPrev
                        GradientStop { position: 0.021; color: "#d8e7f2" }
                        GradientStop { position: 0.040; color: "#92afca" }
                        GradientStop { position: 0.059; color: "#567da4" }
                        GradientStop { position: 0.078; color: "#5e84a9" }
                        GradientStop { position: 0.098; color: "#5d82a6" }
                        GradientStop { position: 0.117; color: "#597fa2" }
                        GradientStop { position: 0.136; color: "#567b9e" }
                        GradientStop { position: 0.155; color: "#53789b" }
                        GradientStop { position: 0.174; color: "#507598" }
                        GradientStop { position: 0.251; color: "#466b8f" }
                        GradientStop { position: 0.328; color: "#3c6185" }
                        GradientStop { position: 0.405; color: "#33587b" }
                        GradientStop { position: 0.482; color: "#284c70" }
                        GradientStop { position: 0.559; color: "#1e4367" }
                        GradientStop { position: 0.636; color: "#1d3f62" }
                        GradientStop { position: 0.713; color: "#193b5d" }
                        GradientStop { position: 0.790; color: "#193a5b" }
                        GradientStop { position: 0.867; color: "#193a5b" }
                        GradientStop { position: 0.944; color: "#153659" }
                        GradientStop { position: 0.982; color: "#52779a" }
                    }
                    Gradient { // box fill, sampled from the reference
                        id: fillNext
                        GradientStop { position: 0.021; color: "#c1d6e8" }
                        GradientStop { position: 0.040; color: "#7c9ebd" }
                        GradientStop { position: 0.059; color: "#49749e" }
                        GradientStop { position: 0.078; color: "#5079a2" }
                        GradientStop { position: 0.098; color: "#5078a0" }
                        GradientStop { position: 0.117; color: "#4d749c" }
                        GradientStop { position: 0.136; color: "#4a7199" }
                        GradientStop { position: 0.155; color: "#476f97" }
                        GradientStop { position: 0.174; color: "#446c95" }
                        GradientStop { position: 0.251; color: "#3c648c" }
                        GradientStop { position: 0.328; color: "#355d85" }
                        GradientStop { position: 0.405; color: "#2f5880" }
                        GradientStop { position: 0.482; color: "#28517a" }
                        GradientStop { position: 0.559; color: "#1c456e" }
                        GradientStop { position: 0.636; color: "#1a416a" }
                        GradientStop { position: 0.713; color: "#183e67" }
                        GradientStop { position: 0.790; color: "#163d64" }
                        GradientStop { position: 0.867; color: "#173e66" }
                        GradientStop { position: 0.944; color: "#153d67" }
                        GradientStop { position: 0.982; color: "#4c78a2" }
                    }
                    Rectangle { // the dark edge just outside the box
                        anchors.fill: parent
                        anchors.margins: -Math.max(1, 0.5 * face.k)
                        radius: 4 * face.k + Math.max(1, 0.5 * face.k)
                        color: "transparent"
                        border.color: "#001a3a"; border.width: Math.max(1, 0.5 * face.k)
                    }
                    Rectangle { // the box
                        anchors.fill: parent
                        radius: 4 * face.k
                        border.color: "#a6c2e2"; border.width: Math.max(1, 0.4 * face.k)
                        gradient: modelData ? fillNext : fillPrev
                    }
                    Rectangle { // the light along the top edge
                        x: skip.height * 0.2; y: 0.6 * face.k
                        width: parent.width - skip.height * 0.4; height: Math.max(1, 0.5 * face.k)
                        color: "#f4f9ff"
                    }
                    Shape { // |<< Previous, in the reference's own place
                        visible: !skip.modelData
                        width: skip.width; height: skip.height
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: "transparent"
                            fillGradient: LinearGradient {
                                x1: 0; y1: 4.78 * face.k
                                x2: 0; y2: 14.2 * face.k
                                GradientStop { position: 0; color: "#f3f5f8" }
                                GradientStop { position: 0.28; color: "#edf0f5" }
                                GradientStop { position: 0.52; color: "#d6deee" }
                                GradientStop { position: 0.76; color: "#c3cee2" }
                                GradientStop { position: 0.88; color: "#bfc7d8" }
                                GradientStop { position: 1; color: "#b9c3d4" }
                            }
                            PathMove { x: 10.75 * face.k; y: 4.78 * face.k }      // the bar
                            PathLine { x: 12.8 * face.k; y: 4.78 * face.k }
                            PathLine { x: 12.8 * face.k; y: 14.2 * face.k }
                            PathLine { x: 10.75 * face.k; y: 14.2 * face.k }
                            PathMove { x: 13.4 * face.k; y: 9.44 * face.k }       // first triangle, left
                            PathLine { x: 18.8 * face.k; y: 4.62 * face.k }
                            PathLine { x: 18.8 * face.k; y: 14.26 * face.k }
                            PathMove { x: 19.5 * face.k; y: 9.44 * face.k }       // second triangle, left
                            PathLine { x: 25.1 * face.k; y: 4.62 * face.k }
                            PathLine { x: 25.1 * face.k; y: 14.26 * face.k }
                        }
                    }
                    Shape { // >>| Next: its own coordinates, the reference is not a mirror of Previous
                        visible: skip.modelData
                        width: skip.width; height: skip.height
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: "transparent"
                            fillGradient: LinearGradient {
                                x1: 0; y1: 4.78 * face.k
                                x2: 0; y2: 14.2 * face.k
                                GradientStop { position: 0; color: "#f3f5f8" }
                                GradientStop { position: 0.28; color: "#edf0f5" }
                                GradientStop { position: 0.52; color: "#d6deee" }
                                GradientStop { position: 0.76; color: "#c3cee2" }
                                GradientStop { position: 0.88; color: "#bfc7d8" }
                                GradientStop { position: 1; color: "#b9c3d4" }
                            }
                            PathMove { x: 11.3 * face.k; y: 4.62 * face.k }       // first triangle, right
                            PathLine { x: 17.0 * face.k; y: 9.44 * face.k }
                            PathLine { x: 11.3 * face.k; y: 14.26 * face.k }
                            PathMove { x: 17.6 * face.k; y: 4.62 * face.k }       // second triangle, right
                            PathLine { x: 23.0 * face.k; y: 9.44 * face.k }
                            PathLine { x: 17.6 * face.k; y: 14.26 * face.k }
                            PathMove { x: 23.5 * face.k; y: 4.78 * face.k }       // the bar
                            PathLine { x: 25.6 * face.k; y: 4.78 * face.k }
                            PathLine { x: 25.6 * face.k; y: 14.2 * face.k }
                            PathLine { x: 23.5 * face.k; y: 14.2 * face.k }
                        }
                    }
                    Glow {
                        anchors.centerIn: parent
                        width: skip.width * 1.5; height: skip.height * 2.4
                        visible: hit.containsMouse && skip.go && !root.lightest
                        strength: hit.pressed ? 1 : 0.6
                    }
                    Rectangle { // dimmed, not hidden, when there is nothing to press
                        anchors.fill: parent
                        radius: 4 * face.k
                        color: "#40000000"
                        visible: !skip.go
                    }
                    MouseArea {
                        id: hit
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: skip.go
                        cursorShape: Qt.PointingHandCursor
                        onClicked: modelData ? root.player.Next() : root.player.Previous()
                    }
                }
            }

            // the orb: Play or Pause; its glass is in the texture
            PlasmaCore.ToolTipArea {
                id: orb
                visible: !face.collapsed
                readonly property real d: 37.9 * face.k
                x: face.px(119.44) - d / 2
                y: face.py(290.0) - d / 2
                width: d; height: d
                enabled: !!root.player && (root.player.canPlay || root.player.canPause)
                active: root.tips
                mainText: root.playing ? i18n("Pause") : i18n("Play")
                function lx(u) { return face.px(u) - orb.x; }
                function ly(u) { return face.py(u) - orb.y; }
                Glow { // lit from below, under the pointer only
                    x: orb.width * 0.1; y: orb.height * 0.55
                    width: orb.width * 0.8; height: orb.height * 0.5
                    visible: playArea.containsMouse && orb.enabled && !root.lightest
                    color: root.cssColour(["mp-glow"], ["color"], root.glowColour)
                    strength: playArea.pressed ? 1 : 0.6
                }
                Shape { // play, when paused
                    visible: !root.playing
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "transparent"
                        fillColor: root.cssColour(["mp-glyph"], ["color"], "#f4f8fc")
                        startX: orb.lx(114.0); startY: orb.ly(283.3)
                        PathLine { x: orb.lx(126.2); y: orb.ly(290.6) }
                        PathLine { x: orb.lx(114.0); y: orb.ly(297.9) }
                        PathLine { x: orb.lx(114.0); y: orb.ly(283.3) }
                    }
                }
                Rectangle { // the pause bars, when playing
                    visible: root.playing
                    x: orb.lx(114.07); y: orb.ly(283.3)
                    width: 3.7 * face.k; height: 14.6 * face.k
                    color: root.cssColour(["mp-glyph"], ["color"], "#f4f8fc")
                }
                Rectangle {
                    visible: root.playing
                    x: orb.lx(122.2); y: orb.ly(283.3)
                    width: 3.7 * face.k; height: 14.6 * face.k
                    color: root.cssColour(["mp-glyph"], ["color"], "#f4f8fc")
                }
                Rectangle { // dimmed when there is no player
                    anchors.fill: parent
                    radius: width / 2
                    color: "#40000000"
                    visible: !root.player
                }
                MouseArea {
                    id: playArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.player.PlayPause()
                }
            }

            // ---------------------------------------- the lyrics at the foot
            // The lines are one column, centred on the line sung: the scroll, the size and the
            // fading of the lines animate. The window fades out at its top and bottom edges,
            // where the lines go out of view.
            Item {
                id: lyricFade
                visible: false
                layer.enabled: true
                width: 200 * face.k; height: 68 * face.k
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#00ffffff" }
                        GradientStop { position: 0.2; color: "#ffffffff" }
                        GradientStop { position: 0.8; color: "#ffffffff" }
                        GradientStop { position: 1; color: "#00ffffff" }
                    }
                }
            }
            Item {
                id: lyricWin
                visible: !face.collapsed && root.lyricT > 0
                opacity: root.lyricT
                x: face.px(20); y: face.py(323.5)
                width: 200 * face.k; height: 68 * face.k
                clip: true
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: lyricFade
                }
                Column {
                    id: lyricCol
                    readonly property var singing: root.line >= 0 && root.line < lyricRep.count
                                                   ? lyricRep.itemAt(root.line) : null
                    width: lyricWin.width
                    spacing: Plasmoid.configuration.lyricSpacing * face.k
                    // the line sung sits in the middle of the window
                    y: singing ? lyricWin.height / 2 - (singing.y + singing.height / 2) : 0
                    Behavior on y { NumberAnimation { duration: 420 * root.animK; easing.type: Easing.OutCubic } }
                    Repeater {
                        id: lyricRep
                        model: root.lines
                        Text {
                            required property var modelData
                            required property int index
                            readonly property bool current: index === root.line
                            readonly property int away: Math.abs(index - root.line)
                            // a line four or more away lies beyond the window (about two lines each side):
                            // it is set at once and does not move, so only the lines near the one sung animate
                            readonly property bool near: root.lyricT > 0 && away <= 4
                            readonly property var names: current ? ["mp-lyric-now", "mp-lyric"] : ["mp-lyric"]
                            width: lyricCol.width
                            wrapMode: Text.WordWrap
                            horizontalAlignment: root.alignOf(root.cssAlign(["mp-lyric"], root.lyricAlignName))
                            text: modelData.text || "♪"
                            color: root.cssColour(names, ["color"], current ? Plasmoid.configuration.lyricSungColour : Plasmoid.configuration.lyricColour)
                            font.family: root.cssFamily(names, root.fontName)
                            font.pixelSize: Math.max(9, root.cssNumber(names, "font-size", 10.2) * face.k * root.lyricZoom)
                            font.bold: root.cssBold(names, false)
                            font.italic: root.cssItalic(names, false)
                            opacity: near ? root.cssOpacity(names, 1) * (current ? 1 : (Plasmoid.configuration.lyricFarFade ? Math.max(0.4, 0.85 - 0.12 * away) : 0.85)) : 0
                            scale: current ? 1 : 0.94
                            transformOrigin: root.lyricOrigin
                            Behavior on opacity { enabled: near; NumberAnimation { duration: 320 * root.animK; easing.type: Easing.OutCubic } }
                            Behavior on scale { enabled: near; NumberAnimation { duration: 320 * root.animK; easing.type: Easing.OutCubic } }
                            Behavior on color { enabled: near; ColorAnimation { duration: 320 * root.animK } }
                        }
                    }
                }
            }

            // The lyrics' keys, under Next: A- and A+ size the lines, and the chevron folds
            // the panel away and opens it again. Each MouseArea is under its tooltip, as in
            // the strip's buttons.
            Item {
                id: sizeDown
                visible: !face.collapsed && root.lyricT > 0 && root.cssOn(["mp-zoom"])
                opacity: root.lyricT * (Plasmoid.configuration.lyricScale > 0.71 ? 1 : 0.35)
                x: face.px(144); y: face.py(301.2)
                width: 16 * face.k; height: 9.6 * face.k
                Rectangle {
                    anchors.fill: parent
                    radius: 2.5 * face.k
                    color: sizeDownArea.containsMouse ? "#33ffffff" : "transparent"
                }
                Text {
                    anchors.centerIn: parent
                    text: "A−"
                    color: root.cssColour(["mp-zoom", "mp-text"], ["color"], "#e6f1ff")
                    font.family: root.cssFamily(["mp-zoom", "mp-text"], root.fontName)
                    font.bold: root.cssBold(["mp-zoom", "mp-text"], true)
                    font.pixelSize: Math.max(7, root.cssNumber(["mp-zoom"], "font-size", 8.6) * face.k)
                }
                MouseArea {
                    id: sizeDownArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.setLyricScale(Plasmoid.configuration.lyricScale - 0.1)
                }
                PlasmaCore.ToolTipArea { anchors.fill: parent; active: root.tips; mainText: i18n("Smaller lyrics") }
            }
            Item {
                id: sizeUp
                visible: !face.collapsed && root.lyricT > 0 && root.cssOn(["mp-zoom"])
                opacity: root.lyricT * (Plasmoid.configuration.lyricScale < 1.59 ? 1 : 0.35)
                x: face.px(162); y: face.py(301.2)
                width: 16 * face.k; height: 9.6 * face.k
                Rectangle {
                    anchors.fill: parent
                    radius: 2.5 * face.k
                    color: sizeUpArea.containsMouse ? "#33ffffff" : "transparent"
                }
                Text {
                    anchors.centerIn: parent
                    text: "A+"
                    color: root.cssColour(["mp-zoom", "mp-text"], ["color"], "#e6f1ff")
                    font.family: root.cssFamily(["mp-zoom", "mp-text"], root.fontName)
                    font.bold: root.cssBold(["mp-zoom", "mp-text"], true)
                    font.pixelSize: Math.max(7, root.cssNumber(["mp-zoom"], "font-size", 8.6) * face.k)
                }
                MouseArea {
                    id: sizeUpArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.setLyricScale(Plasmoid.configuration.lyricScale + 0.1)
                }
                PlasmaCore.ToolTipArea { anchors.fill: parent; active: root.tips; mainText: i18n("Larger lyrics") }
            }
            Item {
                id: foldKey
                visible: !face.collapsed && root.lyricsAvailable && root.cssOn(["mp-chevron"])
                x: face.px(196); y: face.py(301.2)
                width: 26 * face.k; height: 9.6 * face.k
                Rectangle {
                    anchors.fill: parent
                    radius: 2.5 * face.k
                    color: foldArea.containsMouse ? "#33ffffff" : "transparent"
                }
                Shape { // a chevron: down while the panel is open, up while it is folded away
                    anchors.centerIn: parent
                    width: 9 * face.k; height: 4.6 * face.k
                    rotation: Plasmoid.configuration.lyricsOpen ? 0 : 180
                    Behavior on rotation { NumberAnimation { duration: 340 * root.animK; easing.type: Easing.InOutCubic } }
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: root.cssColour(["mp-chevron"], ["color"], "#e6f1ff"); strokeWidth: Math.max(1.2, 1.6 * face.k); fillColor: "transparent"
                        capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                        startX: 0; startY: 0
                        PathLine { x: 4.5 * face.k; y: 4.6 * face.k }
                        PathLine { x: 9 * face.k; y: 0 }
                    }
                }
                MouseArea {
                    id: foldArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Plasmoid.configuration.lyricsOpen = !Plasmoid.configuration.lyricsOpen
                }
                PlasmaCore.ToolTipArea {
                    anchors.fill: parent
                    active: root.tips
                    mainText: Plasmoid.configuration.lyricsOpen ? i18n("Hide the lyrics") : i18n("Show the lyrics")
                }
            }
        }
    }
}
