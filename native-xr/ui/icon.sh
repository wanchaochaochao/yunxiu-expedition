#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
"${1:?path to aapt2}" compile --dir "$root/res" -o "${2:?compiled resource zip}"
