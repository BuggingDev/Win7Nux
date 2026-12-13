/*
    Win7Nux Media Player: an Aero card for the current MPRIS player.
    The lyrics pane follows LRCLIB word or line timings and supports
    scrolling and seeking. All sizes scale with the existing gadget presets.
    SPDX-License-Identifier: MIT
*/
import QtQuick
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import QtQuick.LocalStorage
import QtQuick.Controls as Controls
import org.kde.plasma.plasma5support as P5
import QtQuick.Shapes
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.mpris as Mpris
import "gadget" as Gadget
import "mpcss.js" as Css
import "lyrics.js" as Lyrics

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation

    Mpris.Mpris2Model { id: mpris }
    readonly property var player: mpris.currentPlayer
    readonly property bool canSeek: !!player && !!player.canSeek
    readonly property int playbackStatus: player ? player.playbackStatus : Mpris.PlaybackStatus.Stopped
    readonly property bool playing: playbackStatus === Mpris.PlaybackStatus.Playing
    readonly property string track: player ? player.track : ""
    readonly property string artist: player ? player.artist : ""
    readonly property string album: player ? player.album : ""
    readonly property string playbackTrackKey: track ? JSON.stringify([track, artist, album, length, localMedia.id || ""]) : ""
    property var localMedia: ({})
    property int mediaGeneration: 0
    function scheduleMedia() {
        mediaDeadline.stop();
        if (mediaSource.pending)
            mediaSource.disconnectSource(mediaSource.pending);
        mediaSource.pending = "";
        localMedia = {};
        mediaDelay.restart();
    }
    onTrackChanged: scheduleMedia()
    onArtistChanged: scheduleMedia()
    onAlbumChanged: scheduleMedia()
    onFetchLyricsChanged: {
        if (fetchLyrics && !localMedia.lyrics && !String(localMedia.id || "").startsWith("youtube:"))
            mediaDelay.restart();
        if (fetchLyrics)
            lyricDelayTimer.restart();
        else {
            lyricDelayTimer.stop();
            lookUpLyrics();
        }
    }
    P5.DataSource {
        id: mediaSource
        engine: "executable"
        connectedSources: []
        property string pending: ""
        onNewData: (source, data) => {
            disconnectSource(source);
            if (pending !== source)
                return;
            pending = "";
            try {
                const result = JSON.parse(data.stdout);
                if (result.title === root.track && (result.id !== root.localMedia.id || result.release !== root.localMedia.release || result.cover !== root.localMedia.cover || result.lyrics !== root.localMedia.lyrics || result.volumeWritable !== root.localMedia.volumeWritable))
                    root.localMedia = result;
            } catch (error) {}
            mediaDeadline.stop();
            if (root.fetchLyrics)
                root.lookUpLyrics();
        }
    }
    Timer {
        id: mediaDelay
        interval: 300
        onTriggered: {
            const pid = Number(root.player?.instancePid);
            if (!Number.isSafeInteger(pid) || pid <= 0 || !root.track)
                return;
            // Only integer arguments. Metadata never enters the shell.
            if (mediaSource.pending)
                mediaSource.disconnectSource(mediaSource.pending);
            mediaSource.pending = "/usr/bin/timeout 6 /usr/bin/python3 -I /usr/local/share/plasma/plasmoids/org.win7nux.gadget.mediaplayer/contents/ui/local_media.py "
                + pid + " " + (root.fetchLyrics ? 1 : 0) + " " + (++root.mediaGeneration);
            mediaDeadline.restart();
            mediaSource.connectSource(mediaSource.pending);
        }
    }
    Timer {
        id: mediaDeadline
        interval: 1600
        onTriggered: {
            if (root.fetchLyrics && mediaSource.pending)
                root.lookUpLyrics();
        }
    }
    Timer {
        id: lyricDelayTimer
        interval: 550
        onTriggered: root.lookUpLyrics()
    }
    readonly property real length: player ? player.length : 0      // µs
    readonly property real rate: player && player.rate > 0 ? player.rate : 1
    readonly property bool tracking: fullRepresentationItem?.playbackVisible ?? false
    readonly property real volume: player ? player.volume : 0
    readonly property bool canVolume: !!player && player.canControl && localMedia.volumeWritable !== false && Number.isFinite(volume) && volume >= 0
    property real volumeBeforeMute: -1
    function changeVolume(direction) {
        if (canVolume && direction)
            player.volume = Math.max(0, Math.min(1, volume + direction * 0.05));
    }
    function toggleMute() {
        if (!canVolume)
            return;
        if (volume > 0.001) {
            volumeBeforeMute = volume;
            player.volume = 0;
        } else {
            player.volume = volumeBeforeMute > 0 ? Math.min(1, volumeBeforeMute) : 0.25;
        }
    }
    // how many players the model knows (its row count carries one extra row)
    property int playerCount: 0
    readonly property bool multiplePlayers: playerCount > 1
    readonly property string playerIdentity: player ? player.identity : ""
    Connections {
        target: mpris
        function onRowsInserted() { root.playerCount = Math.max(0, mpris.rowCount() - 1) }
        function onRowsRemoved() { root.playerCount = Math.max(0, mpris.rowCount() - 1) }
    }
    // ------------------------------------------------------------ settings
    // The settings page (contents/config) sets these. Each is read live, so a change shows
    // at once; the defaults are the look as drawn (main.xml).
    readonly property bool lightest: Plasmoid.configuration.lightest     // no motion, glows, shine, tooltips
    readonly property real animK: lightest ? 0 : Plasmoid.configuration.animSpeed / 100    // 0: no animation
    readonly property bool tips: Plasmoid.configuration.tooltips && !lightest
    readonly property string fontName: Plasmoid.configuration.fontFamily
    readonly property bool showLyrics: Plasmoid.configuration.showLyrics
    readonly property string timingKey: lyricTrackKey ? Qt.md5(browserTrack ? localMedia.id : lyricTrackKey) : ""
    readonly property var timingOffsets: {
        try {
            const parsed = JSON.parse(Plasmoid.configuration.lyricOffsets);
            if (parsed && typeof parsed === "object" && !Array.isArray(parsed))
                return parsed;
        } catch (e) {}
        return {};
    }
    readonly property int trackDelay: Number(timingOffsets[timingKey]) || 0
    function adjustTiming(delta) {
        if (!timingKey || !syncedLyrics)
            return;
        const offsets = Object.assign({}, timingOffsets);
        const value = Math.max(-10000, Math.min(10000, trackDelay + delta));
        delete offsets[timingKey];
        if (value)
            offsets[timingKey] = value;
        for (const key of Object.keys(offsets).slice(0, -128))
            delete offsets[key];
        Plasmoid.configuration.lyricOffsets = JSON.stringify(offsets);
        lyricFollowing = true;
    }
    readonly property int lyricDelay: Plasmoid.configuration.lyricDelay + trackDelay     // ms: + shows the lines later
    readonly property string metadataAlignName: ["center", "left", "right"][Plasmoid.configuration.metadataAlign] ?? "center"
    // the lines' place: centred, left or right (a rule for .mp-lyric may set its own)
    readonly property string lyricAlignName: Plasmoid.configuration.lyricAlign === 1 ? "left"
                                           : Plasmoid.configuration.lyricAlign === 2 ? "right" : "center"
    // the orb's glow: Windows Media Player's own, or a light of the chosen bar colour
    readonly property color glowColour: Plasmoid.configuration.wmpBar ? "#7fe0ff"
                                      : Qt.lighter(Plasmoid.configuration.barColour, 1.3)
    readonly property var song: Lyrics.songInfo(track, artist, album)
    readonly property bool browserTrack: String(localMedia.id || "").startsWith("youtube:")
    readonly property string displayTitle: browserTrack ? song.title : track
    readonly property string artistAlbum: [browserTrack ? song.artist : artist, album].filter(s => s).join(" — ")
    // the tooltips' subtitle: with several players around, name the one shown
    readonly property string artistAlbumPlayer: multiplePlayers && playerIdentity
        ? (artistAlbum ? artistAlbum + " · " + playerIdentity : playerIdentity) : artistAlbum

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
    function glassTone(colour) {
        const tint = Plasmoid.configuration.glassTintColour;
        return Qt.tint(colour, Qt.rgba(tint.r, tint.g, tint.b, Plasmoid.configuration.glassTint / 100));
    }

    // ------------------------------------------------------------- position
    // The player's last report, carried on by the clock while it plays
    property var basePlayer: null
    property string baseTrackKey: ""
    property real basePos: 0            // µs
    property real baseAt: 0             // ms since the epoch
    property bool baseRunning: false
    property real baseRate: 1
    property real shownPos: 0           // µs: what the labels and the bar show
    readonly property real fraction: length > 0 ? Math.min(1, shownPos / length) : 0
    readonly property bool estimatedPosition: length <= 0 && player?.position === 0
        && String(localMedia.id || "").startsWith("youtube:")
    function positionNow() {
        if (!player || playbackStatus === Mpris.PlaybackStatus.Stopped
            || player !== basePlayer || playbackTrackKey !== baseTrackKey)
            return 0;
        const elapsed = baseRunning ? Math.max(0, Date.now() - baseAt) * 1000 * baseRate : 0;
        const pos = Math.max(0, basePos + elapsed);
        return length > 0 ? Math.min(length, pos) : pos;
    }
    function rebase(pos) {
        basePlayer = player;
        baseTrackKey = playbackTrackKey;
        basePos = playbackStatus !== Mpris.PlaybackStatus.Stopped && Number.isFinite(pos) ? Math.max(0, pos) : 0;
        baseAt = Date.now();
        baseRunning = playing;
        baseRate = rate;
        shownPos = positionNow();
        syncLine();
    }
    function pollPosition() {
        if (tracking && player)
            player.updatePosition();
    }
    // Waterfox reports whole seconds. Find the next second transition once,
    // then keep the interpolated clock between coarse reports.
    readonly property bool coarseClock: !!player && !estimatedPosition && tracking && playing && fetchLyrics
        && syncedLyrics && String(localMedia.id || "").startsWith("youtube:")
    property bool clockAligned: false
    function alignClock() {
        clockAligned = false;
        calibration.stop();
        if (coarseClock && player.position % 1000000 === 0) {
            calibration.first = player.position;
            calibration.remaining = Math.ceil(1250 / (calibration.interval * Math.max(0.25, rate)));
            calibration.restart();
        }
    }
    onCoarseClockChanged: alignClock()
    Timer {
        id: calibration
        interval: 80
        repeat: true
        property real first: 0
        property int remaining: 0
        onTriggered: {
            if (!root.coarseClock || --remaining < 0) {
                stop();
                return;
            }
            root.pollPosition();
        }
    }
    function acceptPosition(pos) {
        // Some browser sessions return zero for every sample and no duration.
        // Preserve elapsed time through pause/resume until a real sample arrives.
        if (estimatedPosition && pos === 0 && player === basePlayer && playbackTrackKey === baseTrackKey)
            return;
        const delta = positionNow() - pos;
        if (coarseClock && pos % 1000000 === 0) {
            if (clockAligned && delta >= -120000 && delta < 1000000)
                return;
            if (calibration.running && pos === calibration.first)
                return;
            if (calibration.running && pos === calibration.first + 1000000 && Math.abs(delta) < 1100000) {
                calibration.stop();
                clockAligned = true;
                rebase(pos + calibration.interval * 500 * rate);
                return;
            }
            alignClock();
        } else {
            calibration.stop();
            clockAligned = false;
        }
        if (Math.abs(delta) > 1100000)
            lyricFollowing = true;
        rebase(pos);
    }
    function refreshPlayback() {
        rebase(player && (player !== basePlayer || playbackTrackKey !== baseTrackKey) ? player.position : positionNow());
        pollPosition();
    }
    function togglePlayback() {
        if (!player)
            return;
        if (playing && player.canPause)
            player.Pause();
        else if (!playing && player.canPlay)
            player.Play();
    }
    function timeText(us) {
        const s = Math.max(0, Math.floor(us / 1000000));
        const minutes = Math.floor(s / 60);
        return (minutes >= 60 ? Math.floor(minutes / 60) + ":" + String(minutes % 60).padStart(2, "0") : minutes)
            + ":" + String(s % 60).padStart(2, "0");
    }
    Connections {
        target: root.player
        function onMetadataChanged() { mediaDelay.restart(); }
        function onPositionChanged() {
            if (root.player)
                root.acceptPosition(root.player.position);
        }
    }
    onPlayerChanged: {
        scheduleMedia();
        volumeBeforeMute = -1;
        Qt.callLater(refreshPlayback);
    }
    onPlaybackTrackKeyChanged: Qt.callLater(refreshPlayback)
    onPlaybackStatusChanged: Qt.callLater(refreshPlayback)
    onRateChanged: { Qt.callLater(refreshPlayback); Qt.callLater(alignClock); }
    onTrackingChanged: {
        if (tracking) {
            lyricFollowing = true;
            shownPos = positionNow();
            pollPosition();
        }
        syncLine();
    }
    Timer {
        id: positionClock
        interval: root.lightest || root.fullRepresentationItem?.collapsed ? 1000 : 250
        repeat: true
        running: root.tracking && root.playing
        property int ticks: 0
        onRunningChanged: ticks = 0
        onTriggered: {
            root.shownPos = root.positionNow();
            if (++ticks * interval >= (root.syncedLyrics && root.fetchLyrics ? 1000 : 6000)) {
                ticks = 0;
                root.pollPosition();
            }
        }
    }

    // --------------------------------------------------------------- lyrics
    readonly property string lrclib: "https://lrclib.net/api/"
    readonly property string lyricTrackKey: track ? JSON.stringify([track, artist, album, Math.round(length / 1000000)]) : ""
    // Isolate timing from both the LRCLIB cache and local LRC data.
    readonly property string videoId: browserTrack ? localMedia.id.slice(8) : ""
    readonly property bool compareOnline: Plasmoid.configuration.compareVideoTiming
    readonly property string timingRequest: fetchLyrics && timedSource && !localMedia.lyrics
        && /^[A-Za-z0-9_-]{11}$/.test(videoId) ? videoId + " " + (compareOnline ? "1" : "0") : ""
    property var timingMarks: null
    readonly property var adjustment: timingMarks && timedSource ? Lyrics.alignment(originalLines, timingMarks) : null
    onTimingRequestChanged: {
        timingWait.stop();
        if (timingSource.pending)
            timingSource.disconnectSource(timingSource.pending);
        timingSource.pending = "";
        timingMarks = null;
        if (timingRequest)
            timingWait.restart();
    }
    Timer {
        id: timingWait
        interval: root.compareOnline ? 800 : 1
        onTriggered: {
            if (!root.timingRequest)
                return;
            timingSource.pending = "/usr/bin/timeout 18 /usr/bin/python3 -I /usr/local/share/plasma/plasmoids/org.win7nux.gadget.mediaplayer/contents/ui/local_media.py --timing "
                + root.timingRequest + " " + (++root.mediaGeneration);
            timingSource.connectSource(timingSource.pending);
        }
    }
    P5.DataSource {
        id: timingSource
        engine: "executable"
        connectedSources: []
        property string pending: ""
        onNewData: (source, data) => {
            disconnectSource(source);
            if (source !== pending || !root.timingRequest)
                return;
            pending = "";
            try {
                root.timingMarks = JSON.parse(data.stdout);
            } catch (e) {
                root.timingMarks = null;
            }
        }
    }
    readonly property bool lyricsPermitted: showLyrics && cssOn(["mp-lyrics"])
    readonly property bool lyricsEnabled: lyricsPermitted && Plasmoid.configuration.lyricsOpen
    readonly property bool lyricsWanted: lyricsEnabled && lyricTrackKey !== ""
    readonly property bool fetchLyrics: tracking && lyricsWanted && !(fullRepresentationItem?.collapsed ?? false)
    readonly property bool timedSource: lyricsPhase === "line" || lyricsPhase === "word" || lyricsPhase === "candidate"
    readonly property bool syncedLyrics: timedSource && (lyricsPhase !== "candidate" || !!adjustment)
    property var originalLines: []
    readonly property var lines: Lyrics.alignedLines(originalLines, adjustment)
    onLinesChanged: syncLine()
    property int line: -1
    property int lyricWord: -1
    property bool lyricFollowing: true
    property string lyricsPhase: "idle"
    property string lyricsKey: ""
    // Optional offline storage. Never persist misses or local sidecar content.
    function diskLyrics(key, value) {
        key = "native-time/" + key;
        if (!Plasmoid.configuration.rememberLyrics)
            return null;
        let hit = null;
        try {
            const db = LocalStorage.openDatabaseSync("Win7NuxLyrics", "1.0", "Lyrics", 8388608);
            db.transaction(tx => {
                tx.executeSql("CREATE TABLE IF NOT EXISTS songs (id TEXT PRIMARY KEY, body TEXT)");
                if (value === undefined) {
                    const rows = tx.executeSql("SELECT body FROM songs WHERE id=?", [key]).rows;
                    if (rows.length)
                        hit = JSON.parse(rows.item(0).body);
                } else if (value === null) {
                    tx.executeSql("DELETE FROM songs WHERE id=?", [key]);
                } else {
                    const body = JSON.stringify(value);
                    if (body.length <= 65536) {
                        tx.executeSql("INSERT OR REPLACE INTO songs VALUES(?, ?)", [key, body]);
                        tx.executeSql("DELETE FROM songs WHERE rowid NOT IN (SELECT rowid FROM songs ORDER BY rowid DESC LIMIT 64)");
                    }
                }
            });
        } catch (error) {
            console.warn("Lyrics cache unavailable", error);
        }
        return hit;
    }
    property var cache: ({})
    property var cachedKeys: []
    property var lyricsRequest: null
    property real lyricT: lyricsWanted ? 1 : 0
    Behavior on lyricT { NumberAnimation { duration: 320 * root.animK; easing.type: Easing.InOutCubic } }
    readonly property real lyricZoom: Plasmoid.configuration.lyricScale

    function setLyricScale(value) {
        Plasmoid.configuration.lyricScale = Math.round(Math.max(0.7, Math.min(1.6, value)) * 10) / 10;
    }

    function toggleLyrics() {
        Plasmoid.configuration.lyricsOpen = !Plasmoid.configuration.lyricsOpen;
    }

    function retryLyrics() {
        if (!fetchLyrics || lyricsPhase === "loading")
            return;
        retryCount = 0;
        diskLyrics(lyricsKey, null);
        delete cache[lyricsKey];
        const index = cachedKeys.indexOf(lyricsKey);
        if (index >= 0)
            cachedKeys.splice(index, 1);
        lyricsKey = "";
        lookUpLyrics();
    }

    property int retryCount: 0
    Timer {
        id: networkRetry
        interval: root.retryCount === 0 ? 3500 : 12000
        onTriggered: {
            if (root.fetchLyrics && root.lyricsPhase === "error") {
                ++root.retryCount;
                root.lookUpLyrics();
            }
        }
    }
    onLyricsPhaseChanged: {
        networkRetry.stop();
        if (lyricsPhase === "error" && fetchLyrics && retryCount < 2)
            networkRetry.start();
    }
    onLyricTrackKeyChanged: {
        retryCount = 0;
        if (lyricsKey !== lyricTrackKey) {
            lyricsDeadline.stop();
            cancelLyricsRequest();
            lyricsKey = "";
            showLyricsResult({ mode: "idle", lines: [] });
        }
        lyricFollowing = true;
        lyricDelayTimer.restart();
    }
    Component.onDestruction: cancelLyricsRequest()

    Timer {
        id: lyricsDeadline
        interval: 8000
        onTriggered: {
            root.cancelLyricsRequest();
            root.lyricsPhase = "error";
        }
    }

    function showLyricsResult(data) {
        lyricsPhase = data.mode;
        originalLines = data.lines;
        syncLine();
    }

    function lookUpLyrics() {
        const key = lyricTrackKey;
        if (!fetchLyrics) {
            lyricsDeadline.stop();
            cancelLyricsRequest();
            if (lyricsPhase === "loading" || key !== lyricsKey) {
                lyricsKey = "";
                showLyricsResult({ mode: "idle", lines: [] });
            }
            return;
        }
        if (mediaSource.pending && !localMedia.lyrics && mediaDeadline.running)
            return;
        if (localMedia.lyrics) {
            const local = Lyrics.decode({ syncedLyrics: localMedia.lyrics }, length / 1000000);
            if (local.mode === "line" || local.mode === "word") {
                lyricsDeadline.stop();
                cancelLyricsRequest();
                lyricsKey = key;
                showLyricsResult(local);
                return;
            }
        }
        if (key === lyricsKey && lyricsPhase !== "error"
            && !(lyricsPhase === "missing" && cache[key]?.expires <= Date.now()))
            return;
        lyricsDeadline.stop();
        cancelLyricsRequest();
        lyricsKey = key;
        if (key in cache && (!cache[key].expires || cache[key].expires > Date.now())) {
            showLyricsResult(cache[key]);
            return;
        }
        const saved = diskLyrics(key);
        if (saved && Array.isArray(saved.lines)) {
            showLyricsResult(saved);
            return;
        }
        showLyricsResult({ mode: "loading", lines: [] });
        lyricsDeadline.restart();
        const seconds = length / 1000000;
        const found = (record, failed) => {
            if (!fetchLyrics || key !== lyricTrackKey || key !== lyricsKey)
                return;
            lyricsDeadline.stop();
            const result = Lyrics.decode(record, seconds);
            if (result.mode === "missing" && failed)
                result.mode = "error";
            else {
                if (result.mode === "missing")
                    result.expires = Date.now() + 300000;
                const previous = cachedKeys.indexOf(key);
                if (previous >= 0)
                    cachedKeys.splice(previous, 1);
                if (cachedKeys.length >= 24)
                    delete cache[cachedKeys.shift()];
                if (result.lines.length)
                    diskLyrics(key, result);
                cache[key] = result;
                cachedKeys.push(key);
            }
            showLyricsResult(result);
        };

        // Browsers often expose "Artist - Track (Official Video)" as the title.
        const title = song.title, performer = song.artist;
        const search = fallback => {
            const encodedTitle = encodeURIComponent(title);
            const encodedArtist = performer ? "&artist_name=" + encodeURIComponent(performer) : "";
            getJson(lrclib + "search?track_name=" + encodedTitle + encodedArtist, (records, status) => {
                const match = Lyrics.bestMatch(records, title, performer, album, seconds);
                const best = Lyrics.quality(match) > Lyrics.quality(fallback) ? match : fallback;
                if (Lyrics.quality(best) >= 2 || !performer) {
                    found(best, status !== 200);
                } else {
                    getJson(lrclib + "search?q=" + encodeURIComponent(title + " " + performer), (more, fallbackStatus) => {
                        const retry = Lyrics.bestMatch(more, title, performer, album, seconds);
                        found(Lyrics.quality(retry) > Lyrics.quality(best) ? retry : best,
                              status !== 200 || fallbackStatus !== 200);
                    });
                }
            });
        };
        if (album && seconds > 0 && artist) {
            getJson(lrclib + "get?track_name=" + encodeURIComponent(track) + "&artist_name=" + encodeURIComponent(artist)
                    + "&album_name=" + encodeURIComponent(album) + "&duration=" + Math.round(seconds), hit => {
                if (hit?.instrumental || Lyrics.quality(hit) >= 2)
                    found(hit, false);
                else
                    search(hit);
            });
        } else {
            search(null);
        }
    }

    function cancelLyricsRequest() {
        const xhr = lyricsRequest;
        lyricsRequest = null;
        if (xhr)
            xhr.abort();
    }

    function getJson(url, done) {
        const xhr = new XMLHttpRequest();
        const key = lyricTrackKey;
        lyricsRequest = xhr;
        xhr.onreadystatechange = () => {
            if (xhr !== lyricsRequest || xhr.readyState !== XMLHttpRequest.DONE)
                return;
            lyricsRequest = null;
            if (!fetchLyrics || key !== lyricTrackKey)
                return;
            let data = null;
            if (xhr.status === 200 && xhr.responseText.length <= 4 * 1024 * 1024) {
                try { data = JSON.parse(xhr.responseText); } catch (e) {}
            }
            done(data, xhr.status === 200 && data === null ? 0 : xhr.status);
        };
        xhr.open("GET", url);
        xhr.setRequestHeader("Lrclib-Client", "Win7Nux Media Player/2.0");
        xhr.send();
    }

    function seekTo(position) {
        if (!canSeek || !isFinite(position))
            return;
        const target = Math.round(Math.max(0, length > 0 ? Math.min(length, position) : position));
        lyricFollowing = true;
        player.position = target;
        rebase(target);
        alignClock();
        pollPosition();
    }

    function seekLyric(index) {
        const lyric = lines[index];
        if ((!canSeek && !estimatedPosition) || !syncedLyrics || !lyric || !lyric.text)
            return;
        lyricFollowing = true;
        const target = Math.max(0, Math.ceil((lyric.t + lyricDelay) * 1000));
        if (estimatedPosition)
            rebase(target);
        else
            seekTo(target);
    }

    function syncLine() {
        if (!lyricsWanted || !player || !syncedLyrics || !lines.length) {
            line = -1;
            lyricWord = -1;
            lineTimer.stop();
            return;
        }
        if (!tracking) {
            lineTimer.stop();
            return;
        }
        const now = positionNow() / 1000 - lyricDelay;
        line = Lyrics.indexAt(lines, now);
        const words = line >= 0 && lyricFollowing ? lines[line].words : [];
        lyricWord = Lyrics.indexAt(words, now);

        const nextLine = lines[line + 1]?.t ?? Infinity;
        const nextWord = words[lyricWord + 1]?.t ?? Infinity;
        const nextCue = Math.min(nextLine, nextWord);
        if (playing && isFinite(nextCue) && (length <= 0 || (nextCue + lyricDelay) * 1000 <= length)) {
            lineTimer.interval = Math.max(16, Math.min(2147483647, Math.ceil((nextCue - now) / rate)));
            lineTimer.restart();
        } else {
            lineTimer.stop();
        }
    }
    onLyricDelayChanged: syncLine()
    onLyricFollowingChanged: syncLine()
    onLyricsWantedChanged: syncLine()
    Timer {
        id: lineTimer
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
        // players already fetched by now may have missed the model's insert signals
        scheduleMedia();
        Qt.callLater(() => playerCount = Math.max(0, mpris.rowCount() - 1));
    }

    toolTipMainText: player ? (track || player.identity) : i18n("Media Player")
    toolTipSubText: artist

    // ------------------------------------------------------------------ face
    fullRepresentation: Gadget.GadgetFrame {
        id: frame
        hasOptions: true
        resizable: true
        collapsible: true
        readonly property bool edgeHidden: edgeDock.tuckedAway
        readonly property bool playbackVisible: frame.visible && (!frame.collapsed || artHover.hovered || Plasmoid.configuration.progressRing) && !frame.edgeHidden
            && frame.Window.visibility !== Window.Hidden && frame.Window.visibility !== Window.Minimized
        enabled: !edgeDock.parked && edgeDock.progress === 0
        transform: Translate { x: edgeDock.offsetX; y: edgeDock.offsetY }

        EdgeAutoHide {
            id: edgeDock
            gadget: frame
            idle: Plasmoid.configuration.autoHideIdle && !root.playing
            interacting: frame.hovered
            unit: frame.u
            duration: Math.round(300 * root.animK)
            tooltips: root.tips
        }
        Timer {
            interval: 30000
            running: Plasmoid.configuration.autoCollapse && !root.playing && !frame.collapsed && !frame.hovered
            onTriggered: frame.setCollapsed(true)
        }
        minimumBodySize: Qt.size(144, 240)
        maximumBodySize: Qt.size(1000, 1300)
        // Keep the saved size and presets on their original scale.
        design: Qt.size(240, 403.33)
        readonly property bool hasLyricsButton: root.lyricsPermitted && root.track !== "" && root.cssOn(["mp-chevron"])
        readonly property real coverSize: root.cssOn(["mp-cover"])
            ? ([160, 96, 0][Plasmoid.configuration.coverLayout] ?? 160) : 0
        readonly property real coverSpaceSaved: coverSize > 0 ? 160 - coverSize : 176
        readonly property real playerHeight: (hasLyricsButton ? 344 : 320) - coverSpaceSaved
        readonly property real lyricsHeight: [144, 184, 268][Plasmoid.configuration.lyricPanelSize] ?? 184
        designHeightNow: playerHeight + lyricsHeight * root.lyricT
        sizeAnimDuration: Math.round(180 * root.animK)   // collapse/expand animates; off in lightest mode
        // follows lyricT, so the reserved box grows/shrinks with the panel animation instead of jumping
        layoutBodyHeight: collapsed ? bodyHeight : designHeightNow * scaleNow * u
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
        // a click on an edge grip that never became a resize: while collapsed the whole
        // square is the cover, so it counts as a cover click (the grips lie over its edges)
        function activateCover() {
            const action = Plasmoid.configuration.coverClick;
            if (action === 1 && root.player?.canRaise)
                root.player.Raise();
            else if (action !== 2)
                setCollapsed(!collapsed);
        }
        onEdgeGripClicked: {
            if (!frame.collapsed)
                return;
            frame.activateCover();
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
            visible: !frame.edgeHidden
            width: frame.bodyWidth
            height: frame.bodyHeight
            readonly property real k: frame.k
            readonly property bool collapsed: frame.collapsed
            readonly property real cardH: frame.designHeightNow * k
            // the layout's box, in the middle of the body
            readonly property real ox: (width - 240 * k) / 2
            readonly property real oy: (height - (frame.collapsed ? 403.33 : frame.designHeightNow) * k) / 2
            function px(d) { return ox + d * k; }
            function controlY(d) { return oy + (d - frame.coverSpaceSaved) * k; }
            readonly property real coverSideFull: (frame.coverSize || 160) * k

            Rectangle {
                visible: !face.collapsed && root.cssOn(["mp-glass"])
                opacity: Plasmoid.configuration.glassOpacity / 100 * root.cssOpacity(["mp-glass"], 1)
                x: face.ox; y: face.oy
                width: 240 * face.k; height: face.cardH
                radius: 19 * face.k
                border.color: "#b8acd3ec"
                border.width: Math.max(1, face.k)
                gradient: Gradient {
                    GradientStop { position: 0; color: root.glassTone("#9cd7f0") }
                    GradientStop { position: 0.26; color: root.glassTone("#36618b") }
                    GradientStop { position: 0.58; color: root.glassTone("#244464") }
                    GradientStop { position: 1; color: root.glassTone("#0f1d2e") }
                }
            }

            // ------------------------------------------------ the cover
            // The cover uses a single mask when its corners are rounded.
            Item {
                id: artArea
                HoverHandler { id: artHover; enabled: face.collapsed }
                visible: root.cssOn(["mp-cover"]) && (face.collapsed || frame.coverSize > 0)
                opacity: root.cssOpacity(["mp-cover"], 1)
                readonly property real artScale: frame.coverSize / 160 * face.k
                readonly property real w: face.collapsed ? Math.min(face.width, face.height) : 158.15 * artScale
                readonly property real h: face.collapsed ? w : 160.74 * artScale
                x: face.px(120) - w / 2
                y: face.collapsed ? (face.height - h) / 2 : face.oy + 31.48 * face.k
                width: w; height: h
                readonly property bool hasCover: cover.status === Image.Ready
                Connections {
                    target: root
                    function onTrackChanged() {
                        if (cover.artwork.startsWith("file:") || cover.artwork.startsWith("/"))
                            cover.resetCover();
                    }
                    function onPlayerChanged() { cover.resetCover(); }
                }

                readonly property real coverRadius: root.cssNumber(["mp-cover"], "border-radius", 6.67) * face.k
                readonly property bool maskCover: GraphicsInfo.api !== GraphicsInfo.Software
                    && visible && !face.collapsed && hasCover && coverRadius > 0

                Rectangle {
                    visible: !face.collapsed
                    anchors.fill: parent
                    anchors.margins: -2 * face.k
                    radius: artArea.hasCover && !artArea.maskCover ? 2 * face.k : artArea.coverRadius + 2 * face.k
                    color: "transparent"
                    border.color: "#9bc4e2f4"
                    border.width: Math.max(1, face.k)
                }
                Item { // the photo and the note, cut to the card's round corners (not when collapsed)
                    id: artPic
                    clip: true
                    anchors.fill: parent
                    layer.enabled: artArea.maskCover
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: artMask
                    }
                    CoverImage {
                        id: cover
                        anchors.fill: parent
                        readonly property string archiveUrl: Plasmoid.configuration.onlineCovers && root.localMedia.release
                            ? "https://coverartarchive.org/release/" + root.localMedia.release + "/front" : ""
                        artwork: String(root.player?.artUrl || root.localMedia.cover || archiveUrl)
                        fallback: root.localMedia.cover && root.localMedia.cover !== artwork
                            ? root.localMedia.cover : archiveUrl
                        thumbnail: root.localMedia.thumbnail || ""
                        // The standard 4:3 YouTube thumbnail encloses a 16:9 frame.
                        scale: thumbnail && source.toString() === thumbnail ? 4 / 3 : 1
                        active: artArea.visible
                        mipmap: !root.lightest
                        visible: artArea.hasCover
                    }
                    NoteArt {
                        anchors.fill: parent
                        visible: !artArea.hasCover
                        radius: face.collapsed ? 0 : artArea.coverRadius
                        opacity: 1
                    }
                }
                Rectangle { // the photo's round corners: the mask of artPic (never drawn itself)
                    id: artMask
                    anchors.fill: parent
                    visible: false
                    layer.enabled: artArea.maskCover
                    radius: artArea.coverRadius
                }
                PlasmaCore.ToolTipArea {
                    anchors.fill: parent
                    // collapsed uses the clamped tooltip below: the native one can spill off-screen
                    active: !!root.player && root.tips && !face.collapsed
                    mainText: root.track || (root.player ? root.player.identity : "")
                    subText: root.artistAlbumPlayer
                    MouseArea { // a click: the cover alone, the player opened, or nothing (coverClick)
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Plasmoid.configuration.coverClick === 2 ? Qt.ArrowCursor : Qt.PointingHandCursor
                        onClicked: {
                            frame.activateCover();
                        }
                    }
                }
                Rectangle { // which player is shown, when several are around (collapsed only)
                    visible: face.collapsed && root.multiplePlayers && root.playerIdentity !== ""
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Math.max(2, 4 * face.k)
                    width: Math.min(idText.implicitWidth + 12, artArea.width - 4)
                    height: idText.implicitHeight + 5
                    radius: Math.max(2, 4 * face.k)
                    color: "#800d1d30"
                    border.color: "#5594c3de"
                    border.width: Math.max(1, face.k)
                    Text {
                        id: idText
                        anchors.centerIn: parent
                        width: parent.width - 12
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: root.playerIdentity
                        textFormat: Text.PlainText
                        color: "#eaf4ff"
                        font.pixelSize: Math.max(8, 10 * face.k)
                    }
                }
                MouseArea { // collapsed: the cover click, plus a tooltip clamped inside the square
                    id: coverHover
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | (root.multiplePlayers ? Qt.RightButton : 0)
                    Controls.Menu {
                        id: playerMenu
                        Controls.MenuItem {
                            text: i18n("Automatic player selection")
                            onTriggered: mpris.currentIndex = 0
                        }
                        Controls.MenuItem {
                            text: i18n("Next player")
                            onTriggered: mpris.currentIndex = mpris.currentIndex % Math.max(1, root.playerCount) + 1
                        }
                    }
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: root.track || i18n("Media Player")
                    Accessible.onPressAction: frame.activateCover()
                    Keys.onSpacePressed: root.togglePlayback()
                    Keys.onReturnPressed: frame.setCollapsed(false)
                    onWheel: wheel => {
                        if (root.canVolume && wheel.angleDelta.y)
                            root.changeVolume(Math.sign(wheel.angleDelta.y));
                        else
                            wheel.accepted = false;
                    }
                    visible: face.collapsed
                    enabled: visible
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Plasmoid.configuration.coverClick === 2 ? Qt.ArrowCursor : Qt.PointingHandCursor
                    property bool tipShown: false
                    onContainsMouseChanged: {
                        if (containsMouse && root.tips)
                            tipDelay.restart();
                        else {
                            tipShown = false;
                            tipDelay.stop();
                        }
                    }
                    Timer {
                        id: tipDelay
                        interval: 500
                        onTriggered: coverHover.tipShown = true
                    }
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton)
                            playerMenu.popup();
                        else if (mouse.button === Qt.MiddleButton)
                            root.togglePlayback();
                        else
                            frame.activateCover();
                    }
                    onDoubleClicked: mouse => {
                        if (mouse.button === Qt.LeftButton)
                            frame.setCollapsed(false);
                    }
                }
                Rectangle {
                    visible: face.collapsed && !Plasmoid.configuration.progressRing && artHover.hovered && root.length > 0
                    anchors.bottom: parent.bottom
                    height: Math.max(2, 3 * face.k)
                    width: parent.width * root.fraction
                    color: artArea.progressColor
                }
                Kirigami.ImageColors {
                    id: palette
                    source: Plasmoid.configuration.coverAccent && artArea.hasCover && !root.lightest ? cover : null
                }
                readonly property color progressColor: palette.source ? palette.highlight : "#75ccff"
                Shape {
                    anchors.fill: parent
                    visible: face.collapsed && Plasmoid.configuration.progressRing && root.length > 0
                    ShapePath {
                        strokeColor: artArea.progressColor
                        strokeWidth: Math.max(2, 3 * face.k)
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        PathAngleArc {
                            centerX: artArea.width / 2
                            centerY: artArea.height / 2
                            radiusX: Math.max(0, centerX - 4 * face.k)
                            radiusY: radiusX
                            startAngle: -90
                            sweepAngle: face.collapsed && Plasmoid.configuration.progressRing ? root.fraction * 360 : 0
                        }
                    }
                }
                Timer {
                    id: banner
                    interval: 2800
                }
                Connections {
                    target: root
                    function onTrackChanged() {
                        if (face.collapsed && root.track && !root.lightest && Plasmoid.configuration.trackBanner)
                            banner.restart();
                    }
                }
                Row {
                    id: smallButtons
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 5
                    visible: face.collapsed && Plasmoid.configuration.compactControls
                             && artHover.hovered && !!root.player
                    HoverHandler { id: buttonHover }
                    Repeater {
                        model: 3
                        delegate: Controls.ToolButton {
                            required property int index
                            width: Math.min(32, artArea.width / 3)
                            height: width
                            enabled: !!root.player && (index === 0 ? root.player.canGoPrevious
                                : index === 2 ? root.player.canGoNext : root.playing ? root.player.canPause : root.player.canPlay)
                            icon.name: index === 0 ? "media-skip-backward" : index === 2 ? "media-skip-forward"
                                : root.playing ? "media-playback-pause" : "media-playback-start"
                            Accessible.name: index === 0 ? i18n("Previous") : index === 2 ? i18n("Next")
                                : root.playing ? i18n("Pause") : i18n("Play")
                            background: Rectangle { color: parent.hovered ? "#ce428ec2" : "#bb142c42"; radius: 4 }
                            icon.color: "white"
                            onClicked: {
                                if (index === 0)
                                    root.player.Previous();
                                else if (index === 2)
                                    root.player.Next();
                                else
                                    root.togglePlayback();
                            }
                        }
                    }
                }
                Rectangle { // the collapsed cover's tooltip, kept inside the square
                    visible: root.tips && face.collapsed && (coverHover.tipShown || banner.running) && !!root.player
                             && !buttonHover.hovered
                    z: 10
                    x: banner.running ? (artArea.width - width) / 2 : Math.max(0, Math.min(artArea.width - width, coverHover.mouseX + 12))
                    y: smallButtons.visible || banner.running ? 1 : coverHover.mouseY + 16 + height <= artArea.height
                        ? coverHover.mouseY + 16 : Math.max(0, coverHover.mouseY - height - 10)
                    width: Math.min(Math.max(tipMain.implicitWidth, tipSub.implicitWidth) + 16, artArea.width - 2)
                    height: Math.min(artArea.height, tipCol.implicitHeight + 12)
                    clip: true
                    radius: Math.max(3, 6 * face.k)
                    color: "#e8253547"
                    border.color: "#94c3def2"
                    border.width: Math.max(1, face.k)
                    Column {
                        id: tipCol
                        anchors.fill: parent
                        anchors.margins: 6
                        Text {
                            id: tipMain
                            width: parent.width
                            elide: Text.ElideRight
                            text: root.displayTitle || root.playerIdentity
                            textFormat: Text.PlainText
                            color: "#f2f8ff"
                            font.pixelSize: Math.max(9, 11 * face.k)
                            font.bold: true
                        }
                        Text {
                            id: tipSub
                            visible: text !== ""
                            width: parent.width
                            elide: Text.ElideRight
                            text: root.artistAlbumPlayer
                            textFormat: Text.PlainText
                            color: "#b7cde0"
                            font.pixelSize: Math.max(8, 9.5 * face.k)
                        }
                    }
                }
            }

            // ------------------------------------- the title, the artist
            Text {
                id: titleLabel
                readonly property var names: ["mp-title", "mp-text"]
                HoverHandler { id: titleHover }
                readonly property bool scrolling: Plasmoid.configuration.scrollTitles && titleHover.hovered
                    && !root.lightest && root.animK > 0 && titleMetrics.advanceWidth > width
                TextMetrics { id: titleMetrics; text: titleLabel.text; font: titleLabel.font }
                clip: scrolling
                property real offset: 0
                leftPadding: -offset
                SequentialAnimation on offset {
                    running: titleLabel.scrolling
                    loops: Animation.Infinite
                    PauseAnimation { duration: 500 }
                    NumberAnimation {
                        from: 0
                        to: Math.max(0, titleMetrics.advanceWidth - titleLabel.width)
                        duration: Math.max(1000, to * 30)
                    }
                    PauseAnimation { duration: 900 }
                    NumberAnimation { to: 0; duration: 240 }
                    onStopped: titleLabel.offset = 0
                }
                readonly property real fs: root.cssNumber(names, "font-size", Plasmoid.configuration.titleSize)
                visible: !face.collapsed && Plasmoid.configuration.showTitle && root.cssOn(names)
                x: face.px(18); y: face.controlY(198.9)
                width: 204 * face.k
                // two lines fit even at the smallest scale, without reaching the artist line below
                height: Math.min(Math.max(31 * face.k, 2 * lineHeight), 34.4 * face.k)
                textFormat: Text.PlainText
                horizontalAlignment: scrolling ? Text.AlignLeft : root.alignOf(root.cssAlign(names, root.metadataAlignName))
                verticalAlignment: Text.AlignVCenter
                wrapMode: scrolling ? Text.NoWrap : Text.WordWrap
                maximumLineCount: 2
                elide: scrolling ? Text.ElideNone : Text.ElideRight
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.max(11, 14.8 * face.k * fs / 13)
                text: root.player ? (root.displayTitle || root.player.identity) : i18n("No media playing")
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
                x: face.px(16.3); y: face.controlY(233.3)
                width: 212 * face.k; height: 12 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, root.metadataAlignName))
                verticalAlignment: Text.AlignTop
                elide: Text.ElideRight
                text: root.artistAlbum
                textFormat: Text.PlainText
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
                x: face.px(13.5); y: face.controlY(252.4)
                width: 30 * face.k; height: 10 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, "left"))
                verticalAlignment: Text.AlignTop
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 6
                text: root.player ? root.timeText(seekBar.scrubbing ? seekBar.ratio * root.length : root.shownPos) : ""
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
                x: face.px(204.1); y: face.controlY(252.4)   // ends at 234.1: padding inside the card's right edge
                width: 30 * face.k; height: 10 * face.k
                horizontalAlignment: root.alignOf(root.cssAlign(names, "right"))
                verticalAlignment: Text.AlignTop
                id: endTime
                property bool remaining: false
                readonly property real preview: seekBar.scrubbing ? seekBar.ratio * root.length : root.shownPos
                text: !root.player || root.length <= 0 ? "" : remaining
                    ? "−" + root.timeText(root.length - preview) : root.timeText(root.length)
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 6
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -2 * face.k
                    enabled: root.length > 0
                    cursorShape: Qt.PointingHandCursor
                    onClicked: endTime.remaining = !endTime.remaining
                }
                color: root.cssColour(names, ["color"], Plasmoid.configuration.textColour)
                font.family: root.cssFamily(names, root.fontName)
                font.pixelSize: Math.max(8, root.cssNumber(names, "font-size", Plasmoid.configuration.timeSize) * face.k)
                font.bold: root.cssBold(names, false)
                font.italic: root.cssItalic(names, false)
                opacity: root.cssOpacity(names, 1)
            }
            Rectangle {
                visible: !face.collapsed && root.cssOn(["mp-track"])
                readonly property real h: root.cssNumber(["mp-track"], "height", 9) * face.k
                x: face.px(40.0); y: face.controlY(259.5) - h / 2
                width: 160.4 * face.k
                height: h
                radius: height / 2
                color: root.cssColour(["mp-track"], ["background-color", "background"],
                    Plasmoid.configuration.barGroove ? Plasmoid.configuration.barGrooveColour : "#95203144")
                opacity: root.cssOpacity(["mp-track"], 1)
            }
            Rectangle { // the played part, over the groove
                id: playedPart
                readonly property real progress: seekBar.scrubbing ? seekBar.ratio : root.fraction
                visible: !face.collapsed && progress > 0 && root.cssOn(["mp-bar"])
                readonly property real h: root.cssNumber(["mp-bar"], "height", Plasmoid.configuration.barHeight) * face.k
                x: face.px(40.0); y: face.controlY(259.235) - h / 2
                width: seekBar.width * progress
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

            MouseArea {
                id: seekBar
                activeFocusOnTab: true
                Accessible.role: Accessible.Slider
                Accessible.name: i18n("Playback position")
                Accessible.description: root.timeText(root.shownPos) + " / " + root.timeText(root.length)
                function step(seconds) { root.seekTo(root.positionNow() + seconds * 1000000); }
                Accessible.onIncreaseAction: step(5)
                Accessible.onDecreaseAction: step(-5)
                Keys.onLeftPressed: step(-5)
                Keys.onRightPressed: step(5)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Home) {
                        root.seekTo(0);
                        event.accepted = true;
                    }
                }
                Keys.onSpacePressed: root.togglePlayback()
                visible: !face.collapsed && root.canSeek && root.length > 0
                         && (root.cssOn(["mp-track"]) || root.cssOn(["mp-bar"]))
                x: face.px(40); y: face.controlY(259.5) - height / 2
                width: 160.4 * face.k
                height: Math.max(16, 22 * face.k)
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                property var playerAtPress: null
                property string trackAtPress: ""
                readonly property bool sameTrack: playerAtPress === root.player && trackAtPress === root.playbackTrackKey
                readonly property bool scrubbing: pressed && sameTrack
                readonly property real ratio: Math.max(0, Math.min(1, mouseX / Math.max(1, width)))
                onPressed: {
                    playerAtPress = root.player;
                    trackAtPress = root.playbackTrackKey;
                }
                onReleased: {
                    if (sameTrack)
                        root.seekTo(root.length * ratio);
                    playerAtPress = null;
                }
                onCanceled: playerAtPress = null
                Rectangle {
                    visible: root.tips && (seekBar.scrubbing || seekBar.containsMouse)
                    x: Math.max(0, Math.min(parent.width - width, parent.width * seekBar.ratio - width / 2))
                    anchors.bottom: parent.top
                    radius: 4 * face.k
                    width: previewTime.implicitWidth + 12 * face.k
                    height: previewTime.implicitHeight + 6 * face.k
                    color: "#f01a3249"
                    border.color: "#88add7ef"
                    Text {
                        id: previewTime
                        anchors.centerIn: parent
                        text: root.timeText(seekBar.ratio * root.length)
                        font.pixelSize: Math.max(10, 11 * face.k)
                        color: "white"
                    }
                }
                Rectangle {
                    visible: seekBar.containsMouse || seekBar.pressed || seekBar.activeFocus
                    // previews the pointer while hovering; follows the played position otherwise
                    x: Math.max(0, Math.min(parent.width - width,
                        (seekBar.containsMouse ? seekBar.ratio : playedPart.progress) * parent.width - width / 2))
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(4, 8 * face.k)
                    height: width
                    radius: width / 2
                    color: "#d5f3ff"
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
                    x: face.px(modelData ? 149.07 : 54.44); y: face.controlY(280.9)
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
                        visible: (hit.containsMouse || hit.activeFocus) && skip.go && !root.lightest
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
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData ? i18n("Next") : i18n("Previous")
                        Accessible.onPressAction: activate()
                        Keys.onReturnPressed: activate()
                        Keys.onSpacePressed: activate()
                        function activate() {
                            if (skip.go && root.player)
                                modelData ? root.player.Next() : root.player.Previous();
                        }
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: skip.go
                        cursorShape: Qt.PointingHandCursor
                        onClicked: activate()
                    }
                }
            }

            // Play or Pause, drawn with the same glass as the rest of the card.
            PlasmaCore.ToolTipArea {
                id: orb
                visible: !face.collapsed
                readonly property real d: 37.9 * face.k
                x: face.px(119.44) - d / 2
                y: face.controlY(290.0) - d / 2
                width: d; height: d
                enabled: !!root.player && (root.playing ? root.player.canPause : root.player.canPlay)
                active: root.tips
                mainText: root.playing ? i18n("Pause") : i18n("Play")
                function lx(u) { return face.px(u) - orb.x; }
                function ly(u) { return face.controlY(u) - orb.y; }
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    border.color: playArea.containsMouse || playArea.activeFocus ? "#d5f7ff" : "#a1bddd"
                    border.width: Math.max(1, face.k)
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#91c5e6" }
                        GradientStop { position: 0.42; color: playArea.pressed ? "#365470" : "#407ba4" }
                        GradientStop { position: 0.46; color: "#243d5b" }
                        GradientStop { position: 1; color: "#172b43" }
                    }
                }
                Glow { // lit from below, under the pointer only
                    x: orb.width * 0.1; y: orb.height * 0.55
                    width: orb.width * 0.8; height: orb.height * 0.5
                    visible: (playArea.containsMouse || playArea.activeFocus) && orb.enabled && !root.lightest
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
                    visible: !orb.enabled
                }
                MouseArea {
                    id: playArea
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: root.playing ? i18n("Pause") : i18n("Play")
                    Accessible.onPressAction: root.togglePlayback()
                    Keys.onSpacePressed: root.togglePlayback()
                    Keys.onReturnPressed: root.togglePlayback()
                    // a slightly generous square around the round orb: no dead corners
                    anchors.centerIn: parent
                    width: parent.width + 4 * face.k; height: parent.height + 4 * face.k
                    hoverEnabled: true
                    onClicked: root.togglePlayback()
                }
            }

            // Volume: a speaker button (a click mutes) with a slider flyout on hover.
            Item {
                id: volCluster
                visible: !face.collapsed && root.canVolume && root.cssOn(["mp-volume"])
                x: face.px(191); y: face.controlY(280.9)
                width: 31 * face.k; height: 19.26 * face.k
                readonly property bool muted: root.volume <= 0.001
                Rectangle { // the button's glass, like the skip boxes
                    anchors.fill: parent
                    radius: 4 * face.k
                    border.color: volBtn.containsMouse || volBtn.activeFocus ? "#d5f7ff" : "#a6c2e2"
                    border.width: Math.max(1, 0.4 * face.k)
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#52779a" }
                        GradientStop { position: 0.5; color: "#284c70" }
                        GradientStop { position: 1; color: "#153659" }
                    }
                }
                Shape { // the speaker: waves, or a cross when muted
                    width: parent.width; height: parent.height
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "transparent"; fillColor: "#dfeaf5"
                        startX: 5 * face.k; startY: 6.5 * face.k
                        PathLine { x: 10 * face.k; y: 6.5 * face.k }
                        PathLine { x: 15.5 * face.k; y: 2.5 * face.k }
                        PathLine { x: 15.5 * face.k; y: 16.76 * face.k }
                        PathLine { x: 10 * face.k; y: 12.76 * face.k }
                        PathLine { x: 5 * face.k; y: 12.76 * face.k }
                        PathLine { x: 5 * face.k; y: 6.5 * face.k }
                    }
                }
                Shape { // the waves (a ShapePath has no visible of its own)
                    visible: !volCluster.muted
                    width: parent.width; height: parent.height
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "#dfeaf5"; strokeWidth: Math.max(1, 1.3 * face.k); fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        startX: 18.5 * face.k; startY: 5.5 * face.k
                        PathAngleArc { centerX: 16.5 * face.k; centerY: 9.63 * face.k; radiusX: 3.5 * face.k; radiusY: 5 * face.k; startAngle: -55; sweepAngle: 110 }
                        PathMove { x: 20.2 * face.k; y: 2.7 * face.k }
                        PathAngleArc { centerX: 16.5 * face.k; centerY: 9.63 * face.k; radiusX: 6.5 * face.k; radiusY: 8.5 * face.k; startAngle: -55; sweepAngle: 110 }
                    }
                }
                Shape { // the cross, when muted
                    visible: volCluster.muted
                    width: parent.width; height: parent.height
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "#dfeaf5"; strokeWidth: Math.max(1, 1.3 * face.k); fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        startX: 19 * face.k; startY: 5.5 * face.k
                        PathLine { x: 25 * face.k; y: 13.76 * face.k }
                        PathMove { x: 19 * face.k; y: 13.76 * face.k }
                        PathLine { x: 25 * face.k; y: 5.5 * face.k }
                    }
                }
                MouseArea {
                    id: volBtn
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: volCluster.muted ? i18n("Unmute") : i18n("Mute")
                    Accessible.description: i18n("Volume: %1%", Math.round(root.volume * 100))
                    Accessible.onPressAction: root.toggleMute()
                    Keys.onSpacePressed: root.toggleMute()
                    Keys.onReturnPressed: root.toggleMute()
                    Keys.onUpPressed: root.changeVolume(1)
                    Keys.onDownPressed: root.changeVolume(-1)
                    onWheel: wheel => root.changeVolume(Math.sign(wheel.angleDelta.y))
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleMute()
                }
                Item { // the slider flyout, above the button (its area bridges down to the button)
                    id: volPop
                    Controls.Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.top
                        text: Math.round(root.volume * 100) + "%"
                        color: "white"
                        padding: 3
                        background: Rectangle { color: "#ee193047"; radius: 4 }
                    }
                    visible: volBtn.containsMouse || volArea.containsMouse || volArea.pressed || volBtn.activeFocus
                    x: -84 * face.k; y: -40 * face.k
                    width: 115 * face.k; height: 44 * face.k
                    z: 20
                    Rectangle {
                        width: parent.width; height: 32 * face.k
                        radius: 6 * face.k
                        color: "#e8253547"
                        border.color: "#94c3def2"
                        border.width: Math.max(1, face.k)
                    }
                    Rectangle { // the groove
                        x: 12 * face.k; y: 16 * face.k - height / 2
                        width: 91 * face.k; height: Math.max(2, 4 * face.k)
                        radius: height / 2
                        color: "#95203144"
                        Rectangle { // the level
                            width: parent.width * Math.min(1, Math.max(0, root.volume))
                            height: parent.height; radius: height / 2
                            color: "#51c1f9"
                        }
                    }
                    Rectangle { // the thumb
                        y: 16 * face.k - height / 2
                        x: Math.max(12 * face.k, Math.min(12 * face.k + 91 * face.k - width,
                            12 * face.k + 91 * face.k * Math.min(1, Math.max(0, root.volume)) - width / 2))
                        width: Math.max(4, 8 * face.k); height: width
                        radius: width / 2
                        color: "#d5f3ff"
                    }
                    MouseArea {
                        id: volArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        property var targetPlayer: null
                        onReleased: targetPlayer = null
                        onCanceled: targetPlayer = null
                        function setFromX(mx) {
                            if (root.canVolume && root.player === targetPlayer)
                                root.player.volume = Math.max(0, Math.min(1, (mx - 12 * face.k) / (91 * face.k)));
                        }
                        onPressed: mouse => { targetPlayer = root.player; if (mouse.y < 32 * face.k) setFromX(mouse.x) }
                        onPositionChanged: mouse => { if (pressed && mouse.y < 32 * face.k) setFromX(mouse.x) }
                    }
                }
            }

            LyricButton {
                visible: !face.collapsed && frame.hasLyricsButton
                unit: face.k
                label: i18n("Lyrics")
                accessibleLabel: root.lyricsWanted ? i18n("Hide lyrics") : i18n("Show lyrics")
                selected: root.lyricsWanted
                ink: root.cssColour(["mp-chevron"], ["color"], "#e4f2ff")
                width: Math.max(76 * face.k, implicitWidth)
                height: implicitHeight
                x: face.px(120) - width / 2
                y: face.controlY(314)
                onClicked: root.toggleLyrics()
            }

            Loader {
                active: !face.collapsed && root.lyricT > 0
                visible: active
                opacity: root.lyricT
                x: face.px(10)
                y: face.oy + frame.playerHeight * face.k
                width: 220 * face.k
                height: Math.max(0, face.cardH - frame.playerHeight * face.k)
                sourceComponent: Item {
                    clip: true
                    LyricsPanel {
                        width: parent.width
                        height: (frame.lyricsHeight - 10) * face.k
                        media: root
                        settings: Plasmoid.configuration
                        unit: face.k
                    }
                }
            }

            // collapsed with the cover hidden by CSS: the square would be blank and dead,
            // so a click on it counts as a cover click
            MouseArea {
                visible: face.collapsed && !root.cssOn(["mp-cover"])
                enabled: visible
                anchors.fill: parent
                cursorShape: Plasmoid.configuration.coverClick === 2 ? Qt.ArrowCursor : Qt.PointingHandCursor
                onClicked: {
                    frame.activateCover();
                }
            }
        }
    }
}
