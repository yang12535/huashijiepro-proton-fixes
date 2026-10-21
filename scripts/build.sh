#!/usr/bin/env bash
set -euo pipefail
repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$repo_dir/build"
compiler="${MINGW_CC:-x86_64-w64-mingw32-gcc}"
"$compiler" -shared -nostdlib -Wl,--entry,0 -Wl,--no-insert-timestamp \
  "$repo_dir/src/icuuc-forwarder.def" -o "$repo_dir/build/icuuc.dll"
for probe in wintab_info wintab_compare; do
  "$compiler" -O2 -Wall -Wextra -Wl,--no-insert-timestamp \
    -I "$repo_dir/vendor/wine-headers" \
    "$repo_dir/probes/$probe.c" -o "$repo_dir/build/$probe.exe" -lgdi32 -luser32
done
printf 'Built ICU forwarder and diagnostic probes in %s/build\n' "$repo_dir"
