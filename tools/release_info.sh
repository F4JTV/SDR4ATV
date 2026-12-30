#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks that the version is the same everywhere, and prints what CHANGELOG.md
# says about it (the notes of the release).
#
#   tools/release_info.sh            the version of CMakeLists.txt
#   tools/release_info.sh v1.2.3     also checks this tag (v1.2.3 or v1.2.3-beta1)
#   tools/release_info.sh --version  prints the version only
set -euo pipefail

cd "$(dirname "$0")/.."
VERSION=$(sed -n 's/^project(SDR4ATV VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ "${1:-}" = --version ] && { echo "$VERSION"; exit 0; }

errors=0
wrong() { echo "ERROR: $*" >&2; errors=1; }
same() { # file, version found there
    [ "$2" = "$VERSION" ] || wrong "$1 says \"$2\", CMakeLists.txt \"$VERSION\""
}
same vcpkg.json "$(sed -n 's/^ *"version": "\([^"]*\)".*/\1/p' vcpkg.json)"
same packaging/windows/sdr4atv.iss \
    "$(sed -n 's/^ *#define MyAppVersion "\([^"]*\)".*/\1/p' packaging/windows/sdr4atv.iss)"
same packaging/org.sdr4atv.SDR4ATV.metainfo.xml \
    "$(sed -n 's/.*<release version="\([^"]*\)".*/\1/p' packaging/org.sdr4atv.SDR4ATV.metainfo.xml | head -1)"
IFS=. read -r major minor patch <<< "$VERSION"
code=$((major * 10000 + minor * 100 + patch)) # Android only installs a higher one
grep -q "QT_ANDROID_VERSION_CODE $code)" CMakeLists.txt || wrong "QT_ANDROID_VERSION_CODE should be $code in CMakeLists.txt"

NOTES=$(awk -v v="$VERSION" '
    /^## / { on = index($0, "## " v " ") == 1 || $0 == "## " v; next }
    on { print }' CHANGELOG.md | sed -e '/./,$!d')
[ -n "$NOTES" ] || wrong "CHANGELOG.md has no section \"## $VERSION\""

if [ -n "${1:-}" ]; then
    case "$1" in
        "v$VERSION" | "v$VERSION"-*) ;;
        *) wrong "the tag $1 does not go with version $VERSION: use v$VERSION, or v$VERSION-beta1" ;;
    esac
fi
[ "$errors" = 0 ] || exit 1
echo "$NOTES"
