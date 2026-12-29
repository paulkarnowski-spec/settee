#!/bin/bash
# Makes the installer from the folder windows-bundle.sh made. Needs NSIS:
#   packaging/windows-installer.sh dist/Settee release
set -euo pipefail
dist=$1 out=$2
version=$(sed -n 's/^project(Settee VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
mkdir -p "$out"
list=$out/uninstall-files.nsh
(cd "$dist"
 find . -type f -printf '%P\n' | sort | sed 's|/|\\|g; s|.*|Delete "$INSTDIR\\&"|'
 find . -mindepth 1 -type d -printf '%P\n' | sort -r | sed 's|/|\\|g; s|.*|RMDir "$INSTDIR\\&"|') > "$list"
w() { tr / '\\' <<< "$1"; } # on Windows, NSIS only finds files by backslashed paths
MSYS2_ARG_CONV_EXCL='*' makensis -V2 -NOCD -DVERSION="$version" -DDIST="$(w "$dist")" -DFILES="$(w "$list")" \
  -DOUT="$(w "$out/Settee-$version-setup.exe")" "$(w packaging/settee.nsi)"
rm "$list"
ls -l "$out"
