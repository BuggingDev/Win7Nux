"""Read classic WMP image resources as data. No Windows binaries are loaded."""
import argparse
import io
import json
import os
from pathlib import Path
import struct
import tempfile

from PIL import Image


def images(file, kind=257):
    if file.stat().st_size > 64 << 20:
        raise ValueError("Unexpected resource file size")
    data = file.read_bytes()

    def read(fmt, offset):
        return struct.unpack_from("<" + fmt, data, offset)

    pe = read("I", 60)[0]
    if data[pe:pe+4] != b"PE\0\0":
        raise ValueError("Expected Windows PE resources")
    table = pe + 24 + read("H", pe+20)[0]
    for index in range(read("H", pe+6)[0]):
        name, _, va, size, base = read("8sIIII", table + 40*index)
        if name.rstrip(b"\0") == b".rsrc":
            break
    else:
        raise ValueError("Missing .rsrc section")

    def entries(offset):
        count = sum(read("HH", base+offset+12))
        if count > 8192 or offset+16+8*count > size:
            raise ValueError("Invalid resource directory")
        for i in range(count):
            yield read("II", base+offset+16+8*i)

    def directory(pointer):
        if not pointer & 0x80000000:
            raise ValueError("Missing subdirectory")
        return entries(pointer & 0x7fffffff)

    root = dict(entries(0))
    for key, pointer in directory(root[kind]):
        if key >= 65536:
            continue
        _, leaf = next(directory(pointer))
        address, length = read("II", base+leaf)
        if address < va or address+length > va+size:
            raise ValueError("Image outside resource section")
        start = base + address - va
        yield key, data[start:start+length]


def export(file, dest):
    resources = dict(images(file))
    if not resources[5321].startswith(b"\xff\xd8"):
        raise ValueError("Unexpected WMP background")
    dest.mkdir(parents=True, exist_ok=True)
    # WMP uses a color map to separate the four buttons on one bitmap.
    mask = Image.open(io.BytesIO(dict(images(file, 2))[4204])).convert("RGB")
    if mask.size != (338, 102):
        raise ValueError("Unexpected transport map")
    colors = {(255, 0, 0): "s", (0, 255, 255): "b", (0, 255, 0): "p", (0, 0, 255): "f"}
    regions = "".join(colors.get(mask.getpixel((x, y)), ".") for y in range(102) for x in range(338))
    manifest = {"regions": regions, "steps": 36}
    with tempfile.TemporaryDirectory(dir=dest) as tmp:
        tmp = Path(tmp)
        (tmp/"background.jpg").write_bytes(resources[5321])
        with (tmp/"controls.bgra").open("wb") as output:
            def store(name, img):
                manifest[name] = [output.tell(), *img.size]
                output.write(img.convert("RGBa").tobytes("raw", "BGRa"))

            def sprite(name, key, size=None):
                with Image.open(io.BytesIO(resources[key])) as img:
                    if max(img.size) > 2048:
                        raise ValueError("Unexpected sprite dimensions")
                    img = img.convert("RGBA")
                    if size:
                        img = img.resize(size, Image.Resampling.BOX)
                    store(name, img)

            sprite("art", 544)
            sprite("bar", 2200, (558, 69))
            # The Player Mode smoke is constant across each scanline.
            with Image.open(io.BytesIO(resources[5338])) as smoke:
                if smoke.size != (305, 305):
                    raise ValueError("Unexpected player vignette dimensions")
                manifest["smoke"] = list(smoke.convert("RGBA").getchannel("A").crop((0, 0, 1, 305)).tobytes())
            sprite("compact", 2201, (274, 68))
            sprite("go", 5333)
            sprite("transport", 4200, (169, 51))
            normal = Image.open(io.BytesIO(resources[4200])).convert("RGBA")
            for state, key in [("down", 4201), ("over", 4202)]:
                active = Image.open(io.BytesIO(resources[key])).convert("RGBA")
                for button in colors.values():
                    area = Image.frombytes("L", mask.size, bytes(255 if x == button else 0 for x in regions))
                    composite = Image.composite(active, normal, area)
                    store(state + button, composite.resize((169, 51), Image.Resampling.BOX))
            for name, key in [("glow", 7805), ("hot", 7802), ("pressed", 7801),
                              ("seekOver", 4058), ("seekDown", 3883), ("seek", 3882),
                              ("volOver", 3887), ("volDown", 3886)]:
                sprite(name, key)
            sprite("play", 34162, (42, 43))
            sprite("pause", 34164, (42, 43))
            sprite("next", 34205, (47, 25))
            sprite("prev", 34207, (47, 25))
            for key in [34174, 34175, 34176, 34177, 34179, 35244, 35245, 35246, 35247, 35248, 4601, 4603]:
                sprite(str(key), key, (25, 25))
            sprite("volume", 5240)
            sprite("thumb", 2102)
            sprite("track", 4159)
        # overlay-add accepts premultiplied BGRA without an opacity option.
        # Prepare the fade frames once. The cover stays visible throughout.
        atlas = tmp/"controls.bgra"
        pixels = atlas.read_bytes()[manifest["bar"][0]:]
        manifest["stride"] = len(pixels)
        with atlas.open("ab") as output:
            for frame in range(1, manifest["steps"]):
                alpha = 1 - frame / manifest["steps"]
                output.write(pixels.translate(bytes(round(n * alpha) for n in range(256))))
        (tmp/"controls.json").write_text(json.dumps(manifest))
        for name in ["controls.bgra", "background.jpg", "controls.json"]:
            (tmp/name).replace(dest/name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path, nargs="?")
    args = parser.parse_args()
    windows = Path("/mnt/c/Windows")
    sources = [args.source] if args.source else [
        windows/"SystemResources/wmploc.DLL.mun",
        *sorted((windows/"WinSxS").glob("amd64_microsoft-windows-mediaplayer-core_*/wmploc.DLL.mun"),
                key=lambda p: p.stat().st_mtime, reverse=True),
        windows/"System32/wmploc.dll",
    ]
    dest = Path(os.getenv("XDG_CONFIG_HOME") or Path.home()/".config")/"mpv"/"win7nux"
    for source in sources:
        if source.is_file():
            try:
                export(source, dest)
                print(source, "->", dest)
                break
            except (OSError, ValueError, KeyError, StopIteration, struct.error) as error:
                print(source, error)
    else:
        parser.error("No compatible wmploc.DLL.mun or wmploc.dll found")
