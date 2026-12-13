// SPDX-License-Identifier: MIT
import QtQuick

Image {
    id: cover
    required property string artwork
    required property bool active
    property string fallback: ""
    property string thumbnail: ""
    property int stage: 0
    property int retries: 0
    readonly property var candidates: sources(artwork)

    cache: artwork.startsWith("https://i.ytimg.com/vi/")
    asynchronous: true
    fillMode: Image.PreserveAspectCrop
    readonly property int pixels: Math.min(768, Math.max(128,
        Math.ceil(Math.max(width, height) * Screen.devicePixelRatio / 128) * 128))
    sourceSize: Qt.size(pixels, pixels)
    retainWhileLoading: true

    function sources(value) {
        let url = value.trim();
        if (!url)
            return [];
        if (url.startsWith("/"))
            url = "file://" + url.split("/").map(encodeURIComponent).join("/");
        if (url.startsWith("file:"))
            url = url.replace(/ /g, "%20");
        const primary = [url];
        if (fallback && fallback !== url)
            primary.push(fallback);
        if (thumbnail && !primary.includes(thumbnail))
            primary.push(thumbnail);
        if (!url.startsWith("file:///") || fallback === url)
            return primary;
        const path = url.split(/[?#]/)[0];
        const dir = path.slice(0, path.lastIndexOf("/") + 1);
        const names = ["cover.jpg", "cover.png", "cover.jpeg", "cover.webp",
                       "folder.jpg", "folder.png", "front.jpg", "album.jpg",
                       "Cover.jpg", "Folder.jpg", "Front.jpg", "Album.jpg"];
        return primary.concat(names.map(name => dir + name).filter(item => item !== path && item !== fallback));
    }

    // Coalesce player, metadata and URL changes. Clear the pixmap even
    // when the player overwrites the same temporary file for a new track.
    function resetCover() {
        retry.stop();
        probe.source = "";
        retries = 0;
        stage = 0;
        source = "";
        Qt.callLater(loadCurrent);
    }
    function loadCurrent() {
        if (active && candidates.length)
            source = candidates[stage];
    }
    Component.onCompleted: resetCover()
    onArtworkChanged: resetCover()
    onFallbackChanged: refreshAlternatives()
    onThumbnailChanged: refreshAlternatives()
    function refreshAlternatives() {
        if (stage > 0 || status === Image.Error)
            resetCover();
    }
    onActiveChanged: resetCover()
    onStatusChanged: {
        if (status === Image.Ready && stage > 0 && retries < 2 && candidates[0]?.startsWith("file:"))
            retry.restart();
        if (status !== Image.Error || !active)
            return;
        // Only the primary temporary file is likely to arrive late.
        if ((retries === 0 || !candidates[0]?.startsWith("file:")) && stage + 1 < candidates.length) {
            ++stage;
            Qt.callLater(loadCurrent);
        } else if (retries < 2 && !artwork.startsWith("data:")) {
            ++retries;
            retry.restart();
        }
    }
    Image {
        id: probe
        visible: false
        asynchronous: true
        cache: false
        sourceSize: Qt.size(32, 32)
        onStatusChanged: {
            if (status === Image.Ready) {
                cover.stage = 0;
                cover.loadCurrent();
            } else if (status === Image.Error && cover.retries < 2) {
                retry.restart();
            }
        }
    }
    Timer {
        id: retry
        interval: 1500
        onTriggered: {
            if (cover.status === Image.Ready && cover.stage > 0) {
                ++cover.retries;
                probe.source = "";
                probe.source = cover.candidates[0];
                return;
            }
            cover.stage = 0;
            cover.source = "";
            Qt.callLater(cover.loadCurrent);
        }
    }
}
