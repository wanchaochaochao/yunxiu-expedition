#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out="${1:?assets directory}/ui"
compiler="${2:?path to glslc}"
mkdir -p "$out"
for source in panel.vert panel.frag; do
    "$compiler" --target-env=vulkan1.1 -O "$here/$source" -o "$out/$source.spv"
    validator="$(dirname "$compiler")/spirv-val"
    if [[ -x "$validator" ]]; then
        "$validator" --target-env vulkan1.1 "$out/$source.spv"
    fi
done
# Phrase masks are baked once by bake.py. No host fonts, Python, or network
# needed for a release build, and no font files shipped with the game.
cp "$here/panel.yxa" "$out/"
