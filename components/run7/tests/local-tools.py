#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

import json
from datetime import datetime, timezone
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import uuid
import wave
import zipfile


def verify(root):
    executable = Path(__file__).resolve().parents[1] / "data" / "run7-actions"
    data = root / "data"
    data.mkdir()
    env = dict(os.environ, XDG_CONFIG_HOME=str(root / "config"), XDG_DATA_HOME=str(data), TMP=str(root), TEMP=str(root))

    def action(command, approval=None, succeeds=True):
        argv = [sys.executable, str(executable), "--json"]
        if approval:
            argv.extend(["--approve", approval])
        result = subprocess.run([*argv, "--", command], cwd=root, env=env, timeout=120,
                                capture_output=True, text=True, encoding="utf-8")
        assert (result.returncode == 0) == succeeds, (command, result.stdout, result.stderr)
        return json.loads(result.stdout)

    source, target = root / "Source", root / "Backup"
    source.mkdir()
    target.mkdir()
    original = source / "Özet.txt"
    original.write_text("first\n", encoding="utf-8")
    (source / "copy.TXT").write_text("first\n", encoding="utf-8")
    (source / "example.py").write_text("def worker_function():\n    pass\n", encoding="utf-8")
    (target / "Özet.txt").write_text("second\n", encoding="utf-8")
    stamp = datetime.now(timezone.utc).isoformat()
    (data / "recently-used.xbel").write_text(f'<xbel><bookmark href="{original.as_uri()}" visited="{stamp}"/></xbel>', encoding="utf-8")
    assert action("recent 7 | *.txt")["paths"] == [str(original)]
    assert len(action("find Source | *.txt | 30 | 0")["paths"]) == 2
    assert action("find Source | *.txt | 0 | 1")["paths"] == []
    assert action("find Source | *.txt | -30 | 0")["paths"] == []
    action("save-search Özetler | Source | *.txt")
    assert "Özetler" in action("searches")["summary"]
    assert len(action("run-search özetler")["paths"]) == 2
    assert "Özet.txt" in action("duplicates Source")["summary"]
    assert "Different · Özet.txt" in action("folders Source | Backup")["summary"]
    assert "Özet.txt" in action("disk Source")["summary"]
    assert "+second" in action("diff Source/Özet.txt | Backup/Özet.txt")["summary"]
    assert action("symbols worker | Source")["documents"][0]["position"] == 1

    command = "copy-file Source/Özet.txt | Backup/new.txt"
    preview = action(command)["review"]
    assert not (target / "new.txt").exists()
    original.write_text("edited\n", encoding="utf-8")
    assert "changed" in action(command, preview, False)["error"]
    preview = action(command)["review"]
    action(command, preview)
    assert (target / "new.txt").read_text(encoding="utf-8") == "edited\n"
    assert "exists" in action(command, preview, False)["error"]

    with zipfile.ZipFile(root / "archive.zip", "w") as archive:
        archive.writestr("../outside.txt", "explicitly selected entry")
    assert "../outside.txt" in action("archive archive.zip")["summary"]
    command = "extract-file archive.zip | ../outside.txt | Backup/explicit.txt"
    action(command, action(command)["review"])
    assert (target / "explicit.txt").read_text(encoding="utf-8") == "explicitly selected entry"
    assert not (root / "outside.txt").exists()
    command = "template Generated | Notes/ | src/main.txt"
    assert not (root / "Generated").exists()
    action(command, action(command)["review"])
    assert (root / "Generated" / "Notes").is_dir()
    assert (root / "Generated" / "src" / "main.txt").is_file()
    command = "sort-files Source | Sorted"
    action(command, action(command)["review"])
    assert (root / "Sorted" / "Documents" / "Özet.txt").read_text(encoding="utf-8") == "edited\n"
    assert original.exists()
    action("tag reports | Source/Özet.txt")
    assert action("tagged reports")["paths"] == [str(original)]

    (source / "package.json").write_text('{"scripts":{"test":"node test.js"}}', encoding="utf-8")
    assert "npm:test" in action("tasks Source")["summary"]
    assert "npm run test" in action("run-task Source | npm:test")["summary"]
    assert action("status")["summary"]
    assert "loopback" in action("local-api GET | https://example.org", succeeds=False)["error"]
    assert action('local-api POST | http://127.0.0.1:8042/echo | {"a":1}')["review"]
    assert action("user-service restart | sample.service")["review"]
    assert "ffmpeg:" in action("diagnostics")["summary"]
    api = runpy.run_path(str(executable))
    dispatch = api["dispatch"]

    def fake_ollama(endpoint, payload=None, **_):
        if endpoint == "tags":
            return {"models": [{"name": "local:latest", "size": 20, "details": {"format": "gguf"}}]}
        if endpoint == "generate":
            if payload.get("format") == "json":
                return {"response": '{"definition":"Deneme | selection | ~ | copy"}'}
            return {"response": "The document says edited [1, l. 1]."}
        assert endpoint == "embed"
        return {"embeddings": [[1, 0]] * len(payload["input"])}

    dispatch.__globals__["ollama"] = fake_ollama
    question = f"local-ask local | What does the file say? | {original}"
    assert "edited" in dispatch(question, dispatch(question)["review"])["summary"]
    semantic = f"semantic-find local | My notes | {source}"
    assert str(original) in dispatch(semantic, dispatch(semantic)["review"])["paths"]
    assert dispatch("draft-workflow local | Copy my selection")["input"].startswith("save workflow Deneme")

    if shutil.which("ffmpeg"):
        with wave.open(str(root / "input.wav"), "wb") as tone:
            tone.setparams((1, 2, 8000, 8000, "NONE", "not compressed"))
            tone.writeframes(bytes(16000))
        command = "media-clip input.wav | 0.25 | 0.5 | output.wav"
        action(command, action(command)["review"])
        with wave.open(str(root / "output.wav"), "rb") as clip:
            assert clip.getnframes() == 4000


if __name__ == "__main__":
    base = Path(tempfile.gettempdir()).resolve()
    root = base / f"run7-tools-{uuid.uuid4().hex}"
    root.mkdir()
    try:
        verify(root)
        print("Run7 local action checks passed.")
    finally:
        assert root.resolve().parent == base
        shutil.rmtree(root)
