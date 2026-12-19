"""Check unsigned contents and report any changes, irrespective of signing key."""
from pathlib import Path
import hashlib
import sys
import zipfile

from restore_assets import APK_SHA


def fingerprints(path):
    result = {}
    with zipfile.ZipFile(path) as apk:
        for info in apk.infolist():
            if info.is_dir() or info.filename.startswith("META-INF/"):
                continue
            if info.filename in result:
                raise ValueError("Duplicate APK member")
            with apk.open(info) as f:
                result[info.filename] = hashlib.file_digest(f, "sha256").hexdigest()
    return result


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: python3 check_build.py original.apk rebuilt.apk")
    original, rebuilt = map(Path, sys.argv[1:])
    with original.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != APK_SHA:
            raise SystemExit("Use the original v46 APK as the first argument")
    a, b = fingerprints(original), fingerprints(rebuilt)
    diff = [k for k in sorted(a.keys() | b.keys()) if a.get(k) != b.get(k)]
    print(f"Compared {len(a)} original entries with {len(b)} built entries.")
    for key in diff:
        print(key, a.get(key), b.get(key))
    if diff:
        raise SystemExit(f"Different entries: {len(diff)}")
    print("All entry hashes match.")
