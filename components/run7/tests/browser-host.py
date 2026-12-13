#!/usr/bin/env python3
import json
import os
from pathlib import Path
import select
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import zipfile


def encode(message):
    body = json.dumps(message, ensure_ascii=False).encode()
    return struct.pack("=I", len(body)) + body


def send(binary, env, message):
    response = subprocess.run(
        [binary, "--browser-host"], input=encode(message),
        capture_output=True, env=env, check=True, timeout=10,
    ).stdout
    length, = struct.unpack("=I", response[:4])
    assert length == len(response[4:])
    return json.loads(response[4:])["ok"]


def receive(process):
    assert select.select([process.stdout], [], [], 5)[0]
    length, = struct.unpack("=I", process.stdout.read(4))
    return json.loads(process.stdout.read(length))


def activation(binary, env, folder, page):
    with subprocess.Popen([binary, "--browser-host"], env=env,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        try:
            tabs = [dict(page, id=12), {"id": 18, "url": "about:config"}]
            process.stdin.write(encode({"kind": "tabs", "live": True, "tabs": tabs}))
            process.stdin.flush()
            assert receive(process) == {"ok": True}
            shared = json.loads((folder / "tabs").read_text())
            assert [tab["id"] for tab in shared["tabs"]] == [12]
            address = str(folder / (shared["channel"] + ".sock"))
            with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as client:
                client.sendto(struct.pack("=i", 18), address)
                assert not select.select([process.stdout], [], [], 0.15)[0]
                client.sendto(struct.pack("=i", 12), address)
                assert receive(process) == {"kind": "activate", "id": 12}
            process.stdin.close()
            assert process.wait(timeout=5) == 0
            assert not Path(address).exists()
        finally:
            if process.poll() is None:
                process.kill()


def reader(binary, env, folder, page):
    with subprocess.Popen([binary, "--browser-host"], env=env,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as host:
        try:
            host.stdin.write(encode({"kind": "reader"}))
            host.stdin.flush()
            assert receive(host) == {"ok": True}
            assert not send(binary, env, {"kind": "reader-result",
                                          "request": "f41e5fa8-6c63-4e3b-a138-8a53f8f40b7b",
                                          "page": page})

            for reply in ({"page": page}, {"status": "permission"}):
                with subprocess.Popen([binary, "--read-browser-page"], env=env,
                                      stdout=subprocess.PIPE) as client:
                    request = receive(host)
                    assert request["kind"] == "read-active"
                    assert send(binary, env, dict(reply, kind="reader-result",
                                                   request=request["request"]))
                    stdout, _ = client.communicate(timeout=5)
                    result = json.loads(stdout)
                    if "page" in reply:
                        assert client.returncode == 0
                        assert result["page"]["text"] == page["text"]
                        assert result["page"]["url"] == page["url"]
                    else:
                        assert client.returncode == 1
                        assert "Allow Run7" in result["error"]
            assert not list(folder.glob("read-*"))
            host.stdin.close()
            assert host.wait(timeout=5) == 0
        finally:
            if host.poll() is None:
                host.kill()


def main():
    binary, package = sys.argv[1:3]
    with zipfile.ZipFile(package) as extension:
        manifest = json.loads(extension.read("manifest.json"))
        assert manifest["incognito"] == "not_allowed"
        assert set(manifest["optional_permissions"]) == {"tabs", "bookmarks", "history", "downloads", "contextualIdentities", "cookies"}
        assert "host_permissions" not in manifest
        assert {"popup.html", "popup.js", "background.js", "page-content.js"} <= set(extension.namelist())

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
        for kind in ("bookmarks", "history", "downloads", "pages"):
            assert send(binary, env, {"kind": kind, "items": [page, {"url": "file:///etc/hosts"}]})
            catalog = json.loads((shared / kind).read_text())
            assert [item["url"] for item in catalog["items"]] == [page["url"]]
        activation(binary, env, shared, page)
        reader(binary, env, shared, page)
    print("Run7 browser sharing checks passed.")


if __name__ == "__main__":
    main()
