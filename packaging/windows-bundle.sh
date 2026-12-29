#!/bin/bash
# Gathers everything settee.exe needs into one folder. Run in an MSYS2 UCRT64 shell:
#   packaging/windows-bundle.sh build dist/Settee
set -euo pipefail
build=$1 out=$2
rm -rf "$out" && mkdir -p "$out"
cp "$build/settee.exe" LICENSE "$out/"
windeployqt6 --release --no-translations --no-compiler-runtime --qmldir qml "$out/settee.exe"
# MSYS2's Qt would otherwise look for these under share/qt6.
printf '[Paths]\nPrefix = .\nPlugins = .\nQmlImports = qml\n' > "$out/qt.conf"
# It copies everything below QtQuick, but Settee uses none of the ready-made controls.
find "$out/qml/QtQuick" -mindepth 1 -maxdepth 1 -type d ! -name Window -exec rm -r {} +
rm -rf "$out/qmltooling"
rm -f "$out"/Qt6Quick{Controls2,Templates2,Dialogs2,Layouts,Shapes,Effects,Particles,Timeline}*.dll
# windeployqt only knows about Qt. Follow every other DLL, plugins' included,
# until a pass finds nothing new.
while :; do
  before=$(ls "$out" | wc -l)
  find "$out" \( -name '*.dll' -o -name '*.exe' \) -print0 | xargs -0 -n 20 ldd 2>/dev/null \
    | awk -v p="$MINGW_PREFIX/bin/" 'index($3, p) == 1 { print $3 }' | sort -u | xargs -r cp -n -t "$out" || true
  [ "$(ls "$out" | wc -l)" = "$before" ] && break
done
# The licences of everything that was gathered, and which versions they were.
mkdir "$out/licenses"
cp assets/fonts/*OFL.txt assets/fonts/*LICENSE.txt "$out/licenses/"
find "$out" -name '*.dll' -printf '%f\n' | sort -u | while read -r f; do
  find "$MINGW_PREFIX/bin" "$MINGW_PREFIX/share/qt6" -name "$f" -print -quit
done | xargs pacman -Qqo | sort -u > "$out/licenses/packages"
while read -r p; do
  l=$MINGW_PREFIX/share/licenses/${p#"$MINGW_PACKAGE_PREFIX-"}
  [ ! -d "$l" ] || cp -r "$l" "$out/licenses/" # those under the GPL and the like have none: PACKAGES.txt names them
done < "$out/licenses/packages"
{ echo "Settee includes these MSYS2 packages (source: https://packages.msys2.org)"
  xargs pacman -Qi < "$out/licenses/packages" \
    | awk -F ' *: ' '/^Name/{n=$2} /^Version/{v=$2} /^Licenses/{print n, v " - " $2}'; } > "$out/licenses/PACKAGES.txt"
rm "$out/licenses/packages"
ls "$out" "$out/qml/QtQuick"
du -sh "$out"
