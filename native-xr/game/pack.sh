#!/usr/bin/env bash
# Keep the competition APK self contained. Build the separated eave trim in staging only.
set -euo pipefail
base="$1"
assets="$2/map"
mkdir -p "$assets"
: > "$assets/files.txt"
for src in world-mobile.bin clusters.bin visibility/occluders.bin visibility/sky.bin textures.bin tracks.bin alpha.bin materials.bin probe-cube.bin "$base"/*.spv; do
    name=$(basename "$src")
    if [[ "$src" == world-mobile.bin ]]; then name=world.bin; fi
    if [[ "$src" != /* ]]; then src="$base/$src"; fi
    [[ -s "$src" ]] || { echo "Missing map payload $src" >&2; exit 1; }
    if [[ $name == world.bin ]]; then
        python3 "$(dirname "$0")/../pack_eaves.py" "$src" "$assets/$name"
    else
        ln "$src" "$assets/$name" || cp "$src" "$assets/$name"
    fi
    printf '%s %s %s\n' "$name" "$(wc -c < "$assets/$name")" "$(shasum -a 256 "$assets/$name" | awk '{print $1}')" >>"$assets/files.txt"
done
