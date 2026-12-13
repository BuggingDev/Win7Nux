# SPDX-License-Identifier: MIT
"""Resolve the selected MPRIS player's local artwork and sidecar lyrics."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import uuid
import re
from urllib.parse import parse_qs, urlsplit

from gi.repository import Gio, GLib


def metadata(pid):
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    dbus = "org.freedesktop.DBus"

    def call(name, path, interface, method, args=None):
        return bus.call_sync(name, path, interface, method, args, None,
                             Gio.DBusCallFlags.NONE, 750, None).unpack()[0]

    for name in call(dbus, "/org/freedesktop/DBus", dbus, "ListNames"):
        if not name.startswith("org.mpris.MediaPlayer2."):
            continue
        try:
            owner = call(dbus, "/org/freedesktop/DBus", dbus, "GetNameOwner",
                         GLib.Variant("(s)", (name,)))
            if call(dbus, "/org/freedesktop/DBus", dbus, "GetConnectionUnixProcessID",
                    GLib.Variant("(s)", (owner,))) != pid:
                continue
            data = call(owner, "/org/mpris/MediaPlayer2", dbus + ".Properties", "Get",
                        GLib.Variant("(ss)", ("org.mpris.MediaPlayer2.Player", "Metadata")))
            try:
                xml = call(owner, "/org/mpris/MediaPlayer2", dbus + ".Introspectable", "Introspect")
            except GLib.Error:
                return data
            interface = Gio.DBusNodeInfo.new_for_xml(xml).lookup_interface("org.mpris.MediaPlayer2.Player")
            if interface:
                volume = interface.lookup_property("Volume")
                data["volumeWritable"] = bool(volume and volume.flags & Gio.DBusPropertyInfoFlags.WRITABLE)
            return data
        except GLib.Error:
            continue
    return {}


def embedded(path):
    formats = {".mp3": "mp3", ".flac": "flac", ".m4a": "mov", ".mp4": "mov",
               ".ogg": "ogg", ".opus": "ogg"}
    fmt = formats.get(path.suffix.lower())
    if not fmt:
        return ""
    cache = Path(GLib.get_user_cache_dir()) / "win7nux" / "covers"
    cache.mkdir(mode=0o700, parents=True, exist_ok=True)
    key = hashlib.sha256(f"{path}:{path.stat().st_mtime_ns}".encode()).hexdigest()
    dest = cache / (key + ".jpg")
    if dest.is_file():
        return dest.as_uri()
    with tempfile.NamedTemporaryFile(dir=cache, suffix=".jpg", delete=False) as tmp:
        temp = Path(tmp.name)
    try:
        result = subprocess.run([
            "ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-protocol_whitelist", "file",
            "-f", fmt, "-i", str(path), "-map", "0:v:disp:attached_pic", "-frames:v", "1",
            "-vf", "scale=512:512:force_original_aspect_ratio=decrease", str(temp)],
            timeout=4, stderr=subprocess.DEVNULL)
        if result.returncode or not temp.stat().st_size:
            return ""
        temp.replace(dest)
        for old in sorted(cache.glob("*.jpg"), key=lambda f: f.stat().st_mtime, reverse=True)[64:]:
            if len(old.stem) == 64:
                old.unlink(missing_ok=True)
        return dest.as_uri()
    finally:
        temp.unlink(missing_ok=True)


def youtube_video(url):
    try:
        parsed = urlsplit(url)
        if parsed.scheme not in ("https", "http"):
            return ""
        parts = parsed.path.strip("/").split("/")
        if parsed.hostname == "youtu.be":
            video = parts[0]
        elif parsed.hostname in ("www.youtube.com", "youtube.com", "music.youtube.com", "m.youtube.com"):
            if parts == ["watch"]:
                video = parse_qs(parsed.query).get("v", [""])[0]
            elif len(parts) == 2 and parts[0] in ("shorts", "embed", "live"):
                video = parts[1]
            else:
                return ""
        else:
            return ""
    except ValueError:
        return ""
    return video if re.fullmatch(r"[A-Za-z0-9_-]{11}", video) else ""


def timing_marks(events):
    """Keep only unique phrase fingerprints and timestamps."""
    marks = {}
    previous = ""
    previous_stamp = 0
    for event in events[:2500]:
        stamp = event.get("tStartMs")
        if not isinstance(stamp, int) or not 0 <= stamp <= 86400000:
            continue
        text = "".join(seg.get("utf8", "") for seg in event.get("segs", []))
        key = re.sub("[^a-z0-9]", "", text.lower())
        # Some subtitle editors split a lyric across two consecutive cues.
        phrases = [(key, stamp)]
        if previous and key and 0 < stamp - previous_stamp <= 5000:
            phrases.append((previous + key, previous_stamp))
        for phrase, start in phrases:
            if len(phrase) >= 9:
                code = hashlib.md5(phrase.encode(), usedforsecurity=False).hexdigest()
                marks[code] = start if code not in marks else None
        previous, previous_stamp = key, stamp
    return {k: v for k, v in marks.items() if v is not None}


def timing_reference(video, online):
    if not re.fullmatch(r"[A-Za-z0-9_-]{11}", video):
        return {}
    cache = Path(GLib.get_user_cache_dir()) / "win7nux" / "timing"
    # Bounded cache with a video identity check on every read.
    slot = int(hashlib.sha256(video.encode()).hexdigest()[:2], 16)
    path = cache / f"{slot}.json"
    if path.is_file() and path.stat().st_size <= 300000:
        try:
            entry = json.loads(path.read_text())
            marks = entry["marks"]
            if ((not online or entry.get("version") == 2) and entry["id"] == video
                    and time.time() - path.stat().st_mtime < (2592000 if marks else 86400)):
                return marks
        except (OSError, ValueError, KeyError, TypeError):
            pass
    if not online:
        return {}
    with tempfile.TemporaryDirectory() as tmp:
        proc = subprocess.run([
            "yt-dlp", "--ignore-config", "--no-playlist", "--skip-download",
            "--write-subs", "--sub-langs", "en.*", "--sub-format", "json3",
            "--socket-timeout", "4", "--retries", "0", "--no-cache-dir",
            "-o", "track.%(ext)s", "https://www.youtube.com/watch?v=" + video
        ], cwd=tmp, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15)
        if proc.returncode:
            return {}
        marks = {}
        for file in sorted(Path(tmp).glob("track.en*.json3")):
            if file.stat().st_size <= 2000000:
                marks = timing_marks(json.loads(file.read_text())["events"])
                if len(marks) >= 8:
                    break
    cache.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=cache, mode="w", delete=False) as out:
        json.dump({"version": 2, "id": video, "marks": marks}, out)
    Path(out.name).replace(path)
    return marks


def resolve(data, lyrics):
    result = {"title": data.get("xesam:title", ""), "id": data.get("mpris:trackid", "")}
    result["volumeWritable"] = data.get("volumeWritable", True)
    album_id = data.get("xesam:musicBrainzAlbumID") or data.get("musicbrainz:albumid")
    if isinstance(album_id, list) and album_id:
        album_id = album_id[0]
    if isinstance(album_id, str):
        try:
            result["release"] = str(uuid.UUID(album_id))
        except ValueError:
            pass
    url = data.get("xesam:url", "")
    video = youtube_video(url)
    if video:
        result["id"] = "youtube:" + video
        result["cover"] = f"https://i.ytimg.com/vi/{video}/maxresdefault.jpg"
        result["thumbnail"] = f"https://i.ytimg.com/vi/{video}/hqdefault.jpg"
    if not url.startswith("file:///"):
        return result
    path = Path(Gio.File.new_for_uri(url).get_path())
    if not path.is_file():
        return result
    result["id"] = url
    sidecar = path.with_suffix(".lrc")
    if lyrics and sidecar.is_file() and sidecar.stat().st_size <= 262144:
        result["lyrics"] = sidecar.read_text(encoding="utf-8-sig", errors="replace")
    if not data.get("mpris:artUrl"):
        try:
            result["cover"] = embedded(path)
        except (OSError, subprocess.TimeoutExpired):
            pass
    if not result.get("cover"):
        for stem in ("cover", "Cover", "folder", "Folder", "front", "Front", "album", "Album"):
            for ext in ("jpg", "png", "webp", "jpeg", "JPG"):
                candidate = path.with_name(stem + "." + ext)
                if candidate.is_file():
                    result["cover"] = candidate.as_uri()
                    return result
    return result


if __name__ == "__main__":
    if sys.argv[1] == "--timing":
        try:
            print(json.dumps(timing_reference(sys.argv[2], sys.argv[3] == "1")))
        except (OSError, subprocess.TimeoutExpired, ValueError, KeyError, TypeError):
            print("{}")
    else:
        print(json.dumps(resolve(metadata(int(sys.argv[1])), sys.argv[2] == "1")))
