#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
export ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:?Set ANDROID_HOME to the Android SDK directory}}"
export TITAN_SDK="$base/titan_sdk"
export XR_BUILD_DIR="$base/build/native-xr"
export TITAN_QUALITY=hq YX_BUNDLE_MAP=1 YX_LAZY_DEPTH=0
python3 "$base/restore_assets.py" "${1:?Give the full path of the original v46 APK}"
# Set MATCH_V46_PATHS=1 only to compare the library byte-for-byte with v46.
# The default diagnostics use a relative path for privacy.
export YX_THIRD_PARTY_PATH=titan_sdk/third_party
if [[ "${MATCH_V46_PATHS:-0}" == 1 ]]; then
    YX_THIRD_PARTY_PATH=$(python3 - "$1" <<'PYTHON'
import re
import sys
import zipfile
with zipfile.ZipFile(sys.argv[1]) as apk:
    lib = apk.read("lib/arm64-v8a/libyunxiu_vk.so")
    paths = set(re.findall(rb"(/[^\x00]+?/titan_sdk/third_party)/(?:cgltf|stb_image)\.h\x00", lib))
    if len(paths) != 1:
        raise ValueError("Missing the v46 assertion file prefix")
    print(paths.pop().decode())
PYTHON
    )
fi
exec "$base/native-xr/build.sh"
