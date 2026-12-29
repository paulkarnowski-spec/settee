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
MSYS2_ARG_CONV_EXCL='*' makensis -V2 -NOCD -DVERSION="$version" -DDIST="$dist" -DFILES="$list" \
  -DOUT="$out/Settee-$version-setup.exe" packaging/settee.nsi
rm "$list"
ls -l "$out"
