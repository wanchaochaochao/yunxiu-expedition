#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
dst="$1/launch"
mkdir -p "$dst"
for sh in "$here"/*.vert "$here"/*.frag; do
  spv="$dst/$(basename "$sh").spv"
  "$2" --target-env=vulkan1.1 -O -I"$here" "$sh" -o "$spv"
  val="$(dirname "$2")/spirv-val"
  if [[ -x "$val" ]]; then "$val" --target-env vulkan1.1 "$spv"; fi
done
python="$here/../../build/env/bin/python3"
if [[ ! -x "$python" ]]; then python=python3; fi
"$python" "$here/pack.py" "$dst/planet.rgba"
"$python" -c 'import sys,zlib,pathlib as p; p.Path(sys.argv[2]).write_bytes(zlib.decompress(p.Path(sys.argv[1]).read_bytes()))' "$here/telemetry.yxz" "$dst/telemetry.r8"
"$python" -c 'import sys,zlib,pathlib as p; p.Path(sys.argv[2]).write_bytes(zlib.decompress(p.Path(sys.argv[1]).read_bytes()))' "$here/banks.yxz" "$dst/banks.rgba"
cp "$here/seat.ao" "$dst/seat.ao"
cp "$here/credits.txt" "$dst/credits.txt"
