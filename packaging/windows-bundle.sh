#!/bin/bash
# Gathers everything settee.exe needs into one folder. Run in an MSYS2 UCRT64 shell:
#   packaging/windows-bundle.sh build dist/Settee
set -euo pipefail
build=$1 out=$2
rm -rf "$out" && mkdir -p "$out"
cp "$build/settee.exe" LICENSE "$out/"
windeployqt6 --release --no-translations --no-compiler-runtime --qmldir qml "$out/settee.exe"
# windeployqt only knows about Qt. Follow every other DLL, plugins' included,
# until a pass finds nothing new.
while :; do
  before=$(ls "$out" | wc -l)
  find "$out" \( -name '*.dll' -o -name '*.exe' \) -print0 | xargs -0 -n 20 ldd 2>/dev/null \
    | awk -v p="$MINGW_PREFIX/bin/" 'index($3, p) == 1 { print $3 }' | sort -u | xargs -r cp -n -t "$out" || true
  [ "$(ls "$out" | wc -l)" = "$before" ] && break
done
du -sh "$out"
