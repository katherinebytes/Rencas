"""Compare two local calculator installs without reading or changing any saves."""
import argparse
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops


def capture(emulator, player, packs, directory):
    storage = directory / "storage/fls0"
    storage.mkdir(parents=True)
    for name in ("RNCIMG.DAT", "RNCFRM.DAT", "RNCTIM.DAT"):
        shutil.copyfile(packs / name, storage / name)

    def run(keys):
        subprocess.run([emulator, "--headless", "--keys", "scale 1,wait 2s," + keys, player],
                       cwd=directory, check=True, timeout=60, stdout=subprocess.DEVNULL)

    # Disable moving snow and reveal text instantly for reproducible comparisons.
    for flags, indices in [(0, [20, 30, 84, 571, 2381, 2602, 4377, 7634, 8236, 10324, 11967]),
                           (16, [84, 2381, 8236])]:
        pref = 0x524e5031
        (storage / "RNPREFS.SAV").write_bytes(
            struct.pack(">5I", pref, 0, 0, flags, pref ^ flags ^ 0x7219ac))
        if not flags:
            run("shot title.png,DOWN,EXE,shot empty.png,EXIT,DOWN,EXE,shot scenes.png,"
                "EXIT,DOWN,EXE,shot gallery.png,EXIT,DOWN,EXE,shot settings.png,EXIT,"
                "F3,shot debug.png,UP,EXE,shot browser.png,F2,wait 3s,shot grid.png")
        for index in indices:
            magic = 0x524e4632
            (storage / "RNFULL1.SAV").write_bytes(
                struct.pack(">4I", magic, index, 0, magic ^ index ^ 0x592ac))
            name = f"{index}-{flags}.png"
            keys = f"DOWN,EXE,shot load-{name},EXE,wait 2s,shot story-{name}"
            if index == 571:
                keys += ",F4,shot history.png,EXIT,EXIT,shot pause.png"
            run(keys)
    result = {p.name: Image.open(p).convert("RGB") for p in directory.glob("*.png")}
    if len(result) != 38 or len({img.tobytes() for img in result.values()}) < 25:
        raise RuntimeError("Missing screenshots or navigation failed")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("emulator", type=Path)
    parser.add_argument("reference", type=Path, help="Reference .g3a beside its three data files")
    parser.add_argument("--player", type=Path, default=Path("DistHW/Rencas.g3a"))
    parser.add_argument("--packs", type=Path, default=Path("calculator"))
    args = parser.parse_args()
    for name in ("RNCFRM.DAT", "RNCTIM.DAT"):
        if (args.reference.parent / name).read_bytes() != (args.packs / name).read_bytes():
            raise RuntimeError(f"Story data changed in {name}")
    with tempfile.TemporaryDirectory() as temp:
        before = capture(args.emulator.resolve(), args.reference.resolve(),
                         args.reference.parent, Path(temp) / "before")
        after = capture(args.emulator.resolve(), args.player.resolve(),
                        args.packs, Path(temp) / "after")
        for name, image in before.items():
            bounds = ImageChops.difference(image, after[name]).getbbox()
            if bounds:
                raise RuntimeError(f"Pixel mismatch in {name} at {bounds}")
        print(f"{len(before)} identical screenshots")


if __name__ == "__main__":
    main()
