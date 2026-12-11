#!/usr/bin/env python3
import json
import os
from pathlib import Path
import stat
import struct
import subprocess
import sys
import tempfile
import zipfile


def send(binary, env, message):
    body = json.dumps(message, ensure_ascii=False).encode()
    response = subprocess.run(
        [binary, "--browser-host"], input=struct.pack("=I", len(body)) + body,
        capture_output=True, env=env, check=True, timeout=10,
    ).stdout
    length, = struct.unpack("=I", response[:4])
    assert length == len(response[4:])
    return json.loads(response[4:])["ok"]


def main():
    binary, package = sys.argv[1:3]
    with zipfile.ZipFile(package) as extension:
        manifest = json.loads(extension.read("manifest.json"))
        assert manifest["incognito"] == "not_allowed"
        assert manifest["optional_permissions"] == ["tabs"]
        assert "host_permissions" not in manifest
        assert {"popup.html", "popup.js"} <= set(extension.namelist())

    with tempfile.TemporaryDirectory(prefix="run7-browser-") as runtime:
        env = dict(os.environ, HOME=runtime, XDG_RUNTIME_DIR=runtime)
        page = {
            "kind": "page", "title": "Şarkı", "url": "https://example.org/one",
            "text": "The content explicitly shared with Run7.",
        }
        assert send(binary, env, page)
        shared = Path(runtime, "run7-browser")
        saved = json.loads((shared / "page").read_text())
        assert saved["page"]["text"] == page["text"]
        assert stat.S_IMODE((shared / "page").stat().st_mode) == 0o600
        assert not send(binary, env, dict(page, url="file:///etc/hosts"))
        assert not send(binary, env, {"kind": "command", "text": "echo ignored"})
        assert json.loads((shared / "page").read_text()) == saved
        assert send(binary, env, {"kind": "tabs", "tabs": [page, {"url": "about:config"}]})
        assert len(json.loads((shared / "tabs").read_text())["tabs"]) == 1
    print("Run7 browser sharing checks passed.")


if __name__ == "__main__":
    main()
