"""Restore v46 asset inputs from the signed game distributed with this repository."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import zipfile
import zlib

ROOT = Path(__file__).resolve().parent
APK_SHA = "20c333733a7c48d9d8f7d5929b4cdb5a3417f8a3408d91f6fd0879e990c8d240"
WORLD_SHA = "af6f14d8f0e743b023985f0ff507e9b91392b2f97da9f4d689b3d89b3d75e797"
MAP = ROOT / "build/native-xr"
XR = ROOT / "native-xr"
MODELS = ROOT / "titan_sdk/assets"
INPUTS = {
    "map/world.bin": MAP / "world-mobile.bin",
    "map/sky.bin": MAP / "visibility/sky.bin",
    "map/occluders.bin": MAP / "visibility/occluders.bin",
    "titans/r19.glb": MODELS / "XY07-R19-HQ.glb",
    "titans/jinque.glb": MODELS / "Jinque.glb",
    "titans/rift.glb": MODELS / "XY07-R19-RIFT.glb",
    "game/duel.pcm": XR / "game/duel.pcm",
    "game/guidance.pcm": XR / "game/guidance.pcm",
    "launch/seat.ao": XR / "launch/seat.ao",
    "ui/panel.yxa": XR / "ui/panel.yxa",
}
for name in ("clusters", "alpha", "textures", "tracks", "materials", "probe-cube"):
    INPUTS[f"map/{name}.bin"] = MAP / f"{name}.bin"


def restore_world(file):
    # pack_eaves.py separates the fascia during packaging. Undo just those
    # positions so rebuilding applies the operation exactly once.
    patch = zlib.decompress((XR / "game/fascia-v46.z").read_bytes())
    if len(patch) != 5568 * 16:
        raise ValueError("Unexpected v46 fascia patch")
    file.seek(0)
    magic, vertices = struct.unpack("<4sI", file.read(8))
    for index, xyz in struct.iter_unpack("<I12s", patch):
        if magic != b"YVR1" or index >= vertices:
            raise ValueError("Unexpected map layout")
        file.seek(24 + 24 * index)
        file.write(xyz)
    file.seek(0)
    if hashlib.file_digest(file, "sha256").hexdigest() != WORLD_SHA:
        raise ValueError("Restored world hash mismatch")


def main(path):
    with path.open("rb") as data:
        if hashlib.file_digest(data, "sha256").hexdigest() != APK_SHA:
            raise SystemExit("Expected the original v46 yunxiu-expedition.apk from Releases")
        with zipfile.ZipFile(data) as apk:
            for key, output in INPUTS.items():
                output.parent.mkdir(parents=True, exist_ok=True)
                if output.exists():
                    with output.open("rb") as old:
                        expected = WORLD_SHA if key == "map/world.bin" else None
                        if not expected:
                            with apk.open("assets/" + key) as src:
                                expected = hashlib.file_digest(src, "sha256").hexdigest()
                        if hashlib.file_digest(old, "sha256").hexdigest() != expected:
                            raise SystemExit(f"Refusing to overwrite a modified input: {output}")
                    continue
                with tempfile.TemporaryDirectory(dir=output.parent) as stage:
                    tmp = Path(stage) / output.name
                    with apk.open("assets/" + key) as src, tmp.open("w+b") as dst:
                        shutil.copyfileobj(src, dst, 1024 * 1024)
                        if key == "map/world.bin":
                            restore_world(dst)
                    os.replace(tmp, output)
    print(f"Ready: {len(INPUTS)} v46 inputs")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python3 restore_assets.py /path/to/yunxiu-expedition.apk")
    main(Path(sys.argv[1]))
