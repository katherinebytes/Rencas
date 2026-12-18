"""Make the three data files on the player's own computer."""
import argparse
import io
import pickle
import shutil
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path, PurePosixPath

from interface import append_interface

TOOLS = Path(__file__).resolve().parent


class IndexReader(pickle.Unpickler):
    def find_class(self, module, name):
        raise pickle.UnpicklingError("Unexpected code in the archive index")


def unpack(path, dest):
    with path.open("rb") as f:
        version, offset, key = f.readline().split()
        if version != b"RPA-3.0":
            raise ValueError(f"Unsupported archive {path.name}")
        f.seek(int(offset, 16))
        index = IndexReader(io.BytesIO(zlib.decompress(f.read()))).load()
        key = int(key, 16)
        for name, chunks in index.items():
            rel = PurePosixPath(name)
            if rel.is_absolute() or ".." in rel.parts or "\\" in name or ":" in name:
                raise ValueError("Unexpected file path")
            if dest.name == "ZATO_arch":
                if name != "cour.ttf":
                    continue
            elif rel.suffix.lower() not in (".rpyc", ".png", ".jpg", ".jpeg"):
                continue
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as out:
                for chunk in chunks:
                    f.seek(chunk[0] ^ key)
                    size = chunk[1] ^ key
                    data = f.read(size)
                    if len(data) != size:
                        raise EOFError(name)
                    if len(chunk) > 2:
                        out.write(chunk[2])
                    out.write(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Z.A.T.O. install directory or its game folder")
    parser.add_argument("--out", type=Path, default=Path("calculator"))
    args = parser.parse_args()
    game = args.game.resolve()
    if (game / "game").is_dir():
        game /= "game"
    files = ["RNCFRM.DAT", "RNCIMG.DAT", "RNCTIM.DAT"]
    if any((args.out / name).exists() for name in files):
        parser.error("Use --out with an empty folder to keep existing data.")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        data = work / "data/files"
        for name in ("ZATO_arch", "scripts", "images"):
            path = game / (name + ".rpa")
            if not path.is_file():
                parser.error(f"Missing {path}. Select the folder containing the .rpa files.")
            unpack(path, data / name)

        if not (data / "ZATO_arch/cour.ttf").is_file():
            parser.error("Missing cour.ttf in ZATO_arch.rpa. Check your Z.A.T.O. installation.")

        def run(tool, *options):
            subprocess.run([sys.executable, "-B", TOOLS / (tool + ".py"), *options],
                           cwd=work, check=True)

        run("inspect_story", "--archive", work)
        run("compile_frames", "--root", data / "images/images")
        run("pack_frames")
        run("pack_timeline")
        run("pack_images", "--root", data / "images")
        run("pack_hq_images", "--root", data / "images", "--output", "generated/RNCIMG.DAT")
        append_interface(work / "generated/RNCIMG.DAT", data)
        args.out.mkdir(exist_ok=True, parents=True)
        for name in files:
            shutil.copyfile(work / "generated" / name, args.out / name)
    print(f"Copy the three .DAT files in {args.out} and Rencas.g3a to the calculator.")


if __name__ == "__main__":
    main()
