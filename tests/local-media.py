# SPDX-License-Identifier: MIT
"""Run under dbus-run-session with python3 -B."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

from gi.repository import Gio, GLib

ui = Path(__file__).resolve().parents[1] / "config/gadgets/org.win7nux.gadget.mediaplayer/contents/ui"
sys.path.insert(0, str(ui))
import local_media

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    os.environ["XDG_CACHE_HOME"] = str(root / "cache")
    song = root / "Bir #şarkı.mp3"
    song.with_suffix(".lrc").write_text("[00:01.00]Merhaba", encoding="utf8")
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-f", "lavfi",
                    "-i", "sine=duration=1", "-f", "lavfi", "-i", "color=red:s=64x64",
                    "-map", "0:a", "-map", "1:v", "-frames:v", "1", "-disposition:v",
                    "attached_pic", "-c:v", "mjpeg", str(song)], check=True)
    data = {"xesam:title": "Bir şarkı", "xesam:url": song.as_uri()}
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    xml = """<node><interface name="org.mpris.MediaPlayer2.Player">
        <property name="Metadata" type="a{sv}" access="read"/>
    </interface></node>"""
    info = Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0]
    bus.register_object("/org/mpris/MediaPlayer2", info, None,
                        lambda *_: GLib.Variant("a{sv}", {k: GLib.Variant("s", v) for k, v in data.items()}),
                        None)
    bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                  "RequestName", GLib.Variant("(su)", ("org.mpris.MediaPlayer2.Test", 0)),
                  None, Gio.DBusCallFlags.NONE, 1000, None)
    loop = GLib.MainLoop()
    threading.Thread(target=loop.run, daemon=True).start()
    assert local_media.metadata(os.getpid()) == dict(data, volumeWritable=False)
    assert local_media.metadata(0) == {}
    loop.quit()
    result = local_media.resolve(data, True)
    assert result["lyrics"] == "[00:01.00]Merhaba"
    assert result["cover"].endswith(".jpg")
    assert local_media.resolve(data, False)["cover"] == result["cover"]
    assert "lyrics" not in local_media.resolve(data, False)
    side = root / "Folder.JPG"
    side.write_bytes(b"fixture")
    data["mpris:artUrl"] = "file:///missing"
    assert local_media.resolve(data, False)["cover"] == side.as_uri()
    assert local_media.timing_reference("../bad", True) == {}
    assert local_media.timing_reference("dgUHE8wWhiE", False) == {}
    events = [{"tStartMs": 1000, "segs": [{"utf8": "A unique phrase!"}]}]
    assert list(local_media.timing_marks(events).values()) == [1000]
    assert local_media.timing_marks(events + events) == {}
    video = "dgUHE8wWhiE"
    for prefix in ("https://www.youtube.com/watch?v=", "https://youtu.be/",
                   "https://music.youtube.com/watch?v=", "https://youtube.com/shorts/"):
        item = local_media.resolve({"xesam:url": prefix + video + "&list=xyz" if "?" in prefix else prefix + video}, False)
        assert item["cover"] == f"https://i.ytimg.com/vi/{video}/maxresdefault.jpg"
        assert item["thumbnail"].endswith("/hqdefault.jpg")
    assert not local_media.youtube_video("https://notyoutube.com/watch?v=" + video)
    assert not local_media.youtube_video("https://youtu.be/invalid")
    album = "76df3287-6cda-33eb-8e9a-044b5e15ffdd"
    assert local_media.resolve({"xesam:musicBrainzAlbumID": [album]}, False)["release"] == album
    assert "release" not in local_media.resolve({"musicbrainz:albumid": "../bad"}, False)
    assert not local_media.resolve({"xesam:url": "https://example.org/test"}, True).get("cover")
print("MPRIS, embedded cover, cache, folder and lyrics passed.")
