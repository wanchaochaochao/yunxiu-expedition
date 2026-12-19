#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
ndk="${ANDROID_NDK_HOME:-$ANDROID_HOME/ndk/29.0.14206865}"
tools=$(echo "$ndk"/shader-tools/*)
out="${XR_BUILD_DIR:-build/native-xr}"
mkdir -p "$out"
for src in native-xr/*.vert native-xr/*.frag native-xr/grove_*.comp; do
  file=$(basename "$src")
  target=vulkan1.1
  if [[ "$file" == grove_* ]]; then target=vulkan1.2; fi
  "$tools/glslc" --target-env="$target" -Inative-xr -O "$src" -o "$out/$file.spv"
  "$tools/spirv-val" --target-env "$target" "$out/$file.spv"
done
