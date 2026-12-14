#!/usr/bin/env bash
# A release must carry the Windows installer, not only the PS4 package.
#
# 2.0.0 to 2.0.8 went out with the package and the screenshots, and no Windows
# download, because the Setup.exe was made by hand on the owner's PC and the
# pipeline never looked for it. This script is the check that stops that: the
# release job runs it after it collects the artifacts and before it publishes.
#
#   tools/require_windows_installer.sh [VERSION] [DIST]
#
# VERSION defaults to the contents of VERSION and DIST to ./dist. The file must
# be named exactly Prism-Setup-<VERSION>.exe: a rename or a stale installer from
# another version is refused too.
#
# Exit 0 when the installer is there and looks whole; 1, with the reason, when
# it is not.
set -euo pipefail

version="${1:-$(cat VERSION)}"
dist="${2:-dist}"
expected="$dist/Prism-Setup-$version.exe"

if [ ! -d "$dist" ]; then
  echo "::error::there is no $dist folder, so there is no Windows installer to publish" >&2
  echo "The windows job uploads it as the artifact prism-windows-<version>." >&2
  exit 1
fi

shopt -s nullglob
found=("$dist"/Prism-Setup-*.exe)

if [ ${#found[@]} -eq 0 ]; then
  echo "::error::no Prism-Setup-*.exe in $dist. Refusing to publish a release that has the PS4 package and no Windows installer." >&2
  echo "Either the windows job did not run, or its artifact was not downloaded into $dist." >&2
  exit 1
fi

if [ ! -f "$expected" ]; then
  echo "::error::$expected is missing; $dist holds: $(printf '%s ' "${found[@]##*/}")" >&2
  exit 1
fi

size=$(wc -c < "$expected")
# The installer is about 75 MB. Anything near a megabyte is a broken file, not
# a small release.
if [ "$size" -lt 10000000 ]; then
  echo "::error::$expected is only $size bytes; the Windows build did not finish" >&2
  exit 1
fi

echo "Windows installer present: $expected ($size bytes)"
sha256sum "$expected"
