// SPDX-License-Identifier: MIT
import QtQuick
import QtTest
import "../config/gadgets/org.win7nux.gadget.mediaplayer/contents/ui/lyrics.js" as Lyrics
import "../config/gadgets/org.win7nux.gadget.mediaplayer/contents/ui"

TestCase {
    name: "CoverImage"
    CoverImage {
        id: cover
        active: true
        artwork: ""
    }
    function cleanup() {
        cover.thumbnail = "";
        cover.fallback = "";
        cover.artwork = "";
        cover.active = true;
    }
    function test_topicLyrics() {
        const artist = "Tyler, The Creator";
        compare(Lyrics.artistName(artist + " - Topic"), artist);
        compare(Lyrics.artistName("Topic"), "Topic");
        const near = { trackName: "LIKE HIM", artistName: artist, duration: 274,
                       syncedLyrics: "[00:01.00]A", hasWordSync: true };
        const exact = { trackName: "Like Him", artistName: artist, duration: 278,
                        syncedLyrics: "[00:02.79]A\n[00:04.30]B" };
        const match = Lyrics.bestMatch([near, exact], "Like Him", artist + " - Topic", "", 278);
        compare(match.duration, 278);
        const lines = Lyrics.decode(match, 278).lines;
        compare(Lyrics.indexAt(lines, 2789), -1);
        compare(Lyrics.indexAt(lines, 2790), 0);
        compare(Lyrics.indexAt(lines, 4300), 1);
        compare(Lyrics.indexAt(lines, 3000), 0);
    }
    function test_nativeTiming() {
        const record = {duration: 200, syncedLyrics: "[00:10.00]First line\n[03:00.00]Final line"};
        compare(Lyrics.decode(record, 207).lines[1].t, 180000);
    }
    function test_videoTiming() {
        const lines = [], marks = {};
        for (let i = 0; i < 20; ++i) {
            const text = "distinctphrase" + i;
            const t = 6000 + i * 5000 + (i >= 4 ? 18000 : 0);
            lines.push({ t, text, words: [{t: t + 100, text}] });
            marks[Qt.md5(text)] = t + (i < 4 ? 3600 : 900);
        }
        marks[Qt.md5(lines[9].text)] += 18000;
        const fit = Lyrics.alignment(lines, marks);
        verify(fit !== null);
        const result = Lyrics.alignedLines(lines, fit);
        compare(result[0].t, 9600);
        compare(result[9].t, lines[9].t + 900);
        compare(result[9].words[0].t, result[9].t + 100);
        compare(lines[0].t, 6000);
        for (let i = 1; i < result.length; ++i)
            verify(result[i].t > result[i - 1].t);
        compare(Lyrics.alignment(lines.slice(0, 7), marks), null);
        compare(Lyrics.alignment(lines.concat(lines), marks), null);
        for (const line of lines)
            marks[Qt.md5(line.text)] = line.t + 60;
        compare(Lyrics.alignment(lines, marks), null);
        for (let i = 0; i < lines.length; ++i)
            marks[Qt.md5(lines[i].text)] = lines[i].t + (i % 2 ? 5000 : -3000);
        compare(Lyrics.alignment(lines, marks), null);
    }
    function test_videoDriftAndIntro() {
        const lines = [], marks = {};
        for (let i = 0; i < 16; ++i) {
            const text = "timedphrase" + i;
            const t = 5000 + i * 6000;
            lines.push({ t, text, words: [{ t: t + 500, text }] });
            marks[Qt.md5(text)] = Math.round(t * 1.025) + 300;
        }
        const corrected = Lyrics.alignedLines(lines, Lyrics.alignment(lines, marks));
        compare(corrected[6].t, 42325);
        compare(corrected[6].words[0].t, 42838);
        for (const line of lines)
            marks[Qt.md5(line.text)] = line.t + 75000;
        compare(Lyrics.alignedLines(lines, Lyrics.alignment(lines, marks))[0].t, 80000);
        const joined = {};
        for (let i = 0; i < lines.length; i += 2) {
            lines[i+1].t = lines[i].t + 2000;
            joined[Qt.md5(lines[i].text + lines[i+1].text)] = lines[i].t + 12000;
        }
        compare(Lyrics.alignedLines(lines, Lyrics.alignment(lines, joined))[0].t, 17000);
    }
    function test_videoCandidate() {
        const rows = [{trackName:"Title", artistName:"Artist", duration:190, syncedLyrics:"[00:01]One"}];
        compare(Lyrics.bestMatch(rows, "Title", "Artist", "", 202), null);
        const record = Lyrics.bestMatch(rows, "Title", "Artist", "", 202, true);
        compare(Lyrics.decode(record, 202).mode, "candidate");
        const rich = Lyrics.litWords([{text:"A "}, {text:"<&"}], 1, "#ffffff", "#cccccc", "#00ffff");
        verify(rich.includes('#00ffff">&lt;&amp;'));
    }
    function test_songMetadata() {
        const artist = "Tyler, The Creator";
        compare(Lyrics.songInfo("SEE YOU AGAIN featuring Kali Uchis", artist, "").title, "SEE YOU AGAIN");
        compare(Lyrics.songInfo("Artist – Song (Official Video)", "Label", "").artist, "Artist");
        compare(Lyrics.songInfo("Song - Live", "Artist", "").title, "Song - Live");
        compare(Lyrics.songInfo("Side A - Intro", "Artist - Topic", "").title, "Side A - Intro");
        const exact = { trackName: "Song", artistName: "Artist", duration: 210, syncedLyrics: "[00:03.00]x" };
        const unknown = Object.assign({}, exact, {duration: 0});
        compare(Lyrics.bestMatch([unknown, exact], "Song", "Artist", "", 210).duration, 210);
        compare(Lyrics.bestMatch([exact], "Song - Live", "Artist", "", 210), null);
        compare(Lyrics.bestMatch([exact], "Song", "Artist", "", 250), null);
    }
    function test_threeSources() {
        cover.fallback = "file:///missing/maxres.jpg";
        cover.thumbnail = "file:///missing/hq.jpg";
        const urls = cover.sources("https://example.org/media.jpg");
        compare(urls.length, 3);
        compare(urls[2], cover.thumbnail);
        compare(cover.sources(cover.fallback).length, 2);
    }
    function test_paths() {
        compare(cover.sources("/A #1/50%?.jpg")[0], "file:///A%20%231/50%25%3F.jpg");
        compare(cover.sources("file:///A%20B/cover.jpg")[1], "file:///A%20B/cover.png");
        compare(cover.sources("https://example.org/x?a=1").length, 1);
        compare(cover.sources("").length, 0);
    }
    function test_retry() {
        cover.artwork = "file:///__win7nux_missing__/track.jpg";
        tryCompare(cover, "retries", 1);
        compare(cover.stage, cover.candidates.length - 1);
        cover.active = false;
        compare(cover.retries, 0);
        compare(cover.source.toString(), "");
        cover.active = true;
        tryCompare(cover, "retries", 1);
        let primary = cover.artwork;
        let seen = [];
        function record() { seen.push(cover.source.toString()); }
        cover.sourceChanged.connect(record);
        tryCompare(cover, "retries", 2);
        cover.sourceChanged.disconnect(record);
        verify(seen.indexOf(primary) >= 0);
    }
    function test_fallback() {
        const art = Qt.resolvedUrl("../screenshots/taskmgr-performance.png").toString();
        cover.fallback = art;
        cover.artwork = "file:///__win7nux_missing__/primary.jpg";
        tryCompare(cover, "status", Image.Ready);
        compare(cover.source.toString(), art);
        tryCompare(cover, "retries", 1);
        compare(cover.status, Image.Ready);
        compare(cover.source.toString(), art);
    }
    function test_trackChange() {
        cover.artwork = "file:///__win7nux_missing__/old.jpg";
        tryCompare(cover, "retries", 1);
        cover.artwork = Qt.resolvedUrl("../screenshots/taskmgr-performance.png").toString();
        tryCompare(cover, "status", Image.Ready);
        compare(cover.retries, 0);
        cover.resetCover();
        compare(cover.status, Image.Null);
        tryCompare(cover, "status", Image.Ready);
        wait(1600);
        compare(cover.status, Image.Ready);
        compare(cover.stage, 0);
    }
}
