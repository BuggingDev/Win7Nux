#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Create, preview or install a Win7Nux desktop gadget."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from uuid import uuid4


TOOLS = Path(__file__).resolve().parent
GADGETS = TOOLS.parent / "config" / "gadgets"
PREFIX = "org.win7nux.gadget."


def widget_slug(value):
    if not re.fullmatch(r"[a-z][a-z0-9]*(?:-[a-z0-9]+)*", value):
        raise argparse.ArgumentTypeError("use lowercase letters, digits and hyphens (for example focus-timer)")
    return value


def create_widget(destination, name):
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f"Widget already exists: {destination}")

    metadata = {
        "KPackageStructure": "Plasma/Applet",
        "KPlugin": {
            "Id": destination.name,
            "Name": name,
            "Description": name,
            "Icon": "preferences-desktop-widgets",
            "Category": "Utilities",
            "License": "MIT",
            "Version": "1.0.0",
        },
        "X-Plasma-API-Minimum-Version": "6.0",
    }
    staged = destination.parent / f".widget-{uuid4().hex}"
    try:
        shutil.copytree(TOOLS / "widget-template", staged)
        (staged / "metadata.json").write_text(
            json.dumps(metadata, ensure_ascii=False, indent=4) + "\n", encoding="utf-8"
        )
        staged.rename(destination)
    finally:
        if staged.is_dir() and staged.resolve().parent == destination.parent.resolve():
            shutil.rmtree(staged)

    print(destination / "contents" / "ui" / "main.qml")


def stage_package(source, destination):
    if not (source / "contents" / "ui" / "main.qml").is_file():
        raise FileNotFoundError(f"No widget found at {source}")
    metadata = json.loads((source / "metadata.json").read_text(encoding="utf-8"))
    plugin = metadata.get("KPlugin") if isinstance(metadata, dict) else None
    if not isinstance(plugin, dict) or plugin.get("Id") != source.name:
        raise ValueError(f"KPlugin.Id in {source / 'metadata.json'} must be {source.name}")

    shutil.copytree(source, destination)
    shared = destination / "contents" / "ui" / "gadget"
    shared.mkdir(exist_ok=True)
    for component in (GADGETS / "shared").glob("*.qml"):
        shutil.copy2(component, shared)


def preview_widget(source):
    executable = shutil.which("plasmoidviewer")
    if executable is None:
        raise FileNotFoundError("Install plasma-sdk to preview widgets with plasmoidviewer.")

    with tempfile.TemporaryDirectory(prefix="win7nux-widget-") as temporary:
        package = Path(temporary) / source.name
        stage_package(source, package)
        subprocess.run([executable, "--applet", str(package)], check=True)


def install_widget(source):
    data_home = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share")
    packages = (data_home / "plasma" / "plasmoids").resolve()
    packages.mkdir(parents=True, exist_ok=True)
    destination = packages / source.name
    if destination.is_symlink() or (destination.exists() and not destination.is_dir()):
        raise FileExistsError(f"Expected a widget directory at {destination}")

    with tempfile.TemporaryDirectory(prefix=".win7nux-", dir=packages) as temporary:
        prepared = Path(temporary) / source.name
        previous = Path(temporary) / "previous"
        stage_package(source, prepared)
        if destination.is_dir():
            destination.rename(previous)
        try:
            prepared.rename(destination)
        except BaseException:
            if previous.is_dir() and not destination.exists():
                previous.rename(destination)
            raise

    print(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    new = actions.add_parser("new", help="create a widget in this checkout")
    new.add_argument("slug", type=widget_slug)
    new.add_argument("name", nargs="?", help="display name in Plasma")
    actions.add_parser("preview", help="open a widget in plasmoidviewer").add_argument("slug", type=widget_slug)
    actions.add_parser("install", help="install or update a widget for this desktop user").add_argument("slug", type=widget_slug)
    args = parser.parse_args()
    package = GADGETS / (PREFIX + args.slug)

    try:
        if args.action == "new":
            name = args.name.strip() if args.name is not None else args.slug.replace("-", " ").title()
            if not name:
                parser.error("the widget's display name cannot be blank")
            create_widget(package, name)
        elif args.action == "preview":
            preview_widget(package)
        else:
            install_widget(package)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
