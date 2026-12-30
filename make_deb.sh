#!/usr/bin/env bash
# Build a .deb package of SDR4ATV for the distribution this script runs on.
# The distribution is part of the package version and of the file name:
#     sdr4atv_0.9.0~ubuntu24.04_amd64.deb
#     sdr4atv_0.9.0~debian12_arm64.deb
# so that packages made on several distributions can be kept side by side
# (each one depends on the Qt and FFmpeg libraries of its own distribution).
#
# Usage: ./make_deb.sh [--install-deps] [--clean]
#   --install-deps  install the build dependencies with apt first
#   --clean         rebuild from scratch
# Supported: Ubuntu 22.04 and later, Debian 12 and later (and derivatives).
set -euo pipefail

cd "$(dirname "$0")"

BUILD_ARGS=()
for arg in "$@"; do
    case "$arg" in
        --install-deps|--clean) BUILD_ARGS+=("$arg") ;;
        -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

# --- distribution tag: <id><version>, e.g. ubuntu24.04, debian12, linuxmint22.1
# shellcheck disable=SC1091
. /etc/os-release
DIST_ID=${ID:-linux}
DIST_VER=${VERSION_ID:-${VERSION_CODENAME:-rolling}}
DIST_TAG=$(printf '%s%s' "$DIST_ID" "$DIST_VER" | tr 'A-Z' 'a-z' | tr -c 'a-z0-9.+\n' '.')

NAME=sdr4atv
UPSTREAM=$(sed -n 's/^project(SDR4ATV VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
VERSION="${UPSTREAM}~${DIST_TAG}"
ARCH=$(dpkg --print-architecture)
OUT="${NAME}_${VERSION}_${ARCH}.deb"
echo "Building $OUT for ${PRETTY_NAME:-$DIST_TAG}"

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

./build.sh "${BUILD_ARGS[@]}"

DESTDIR="$STAGE/root" cmake --install build --prefix /usr
strip --strip-unneeded "$STAGE/root/usr/bin/sdr4atv" "$STAGE/root/usr/bin/sdr4atv-tsmod" || true
install -Dm644 LICENSE "$STAGE/root/usr/share/doc/$NAME/copyright"
install -Dm644 README.md "$STAGE/root/usr/share/doc/$NAME/README.md"

# --- dependencies: shared libraries of this distribution (dpkg-shlibdeps) plus
# the QML modules loaded at run time
if ! command -v dpkg-shlibdeps >/dev/null; then
    echo "dpkg-shlibdeps not found: sudo apt install dpkg-dev" >&2
    exit 1
fi
mkdir -p "$STAGE/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "$NAME" "$NAME" > "$STAGE/debian/control"
SHLIBS=$(cd "$STAGE" && dpkg-shlibdeps -O root/usr/bin/sdr4atv root/usr/bin/sdr4atv-tsmod 2>/dev/null \
         | sed -n 's/^shlibs:Depends=//p')
if [ -z "$SHLIBS" ]; then
    echo "dpkg-shlibdeps found no dependencies" >&2
    exit 1
fi
QML_DEPS="qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-layouts, \
qml6-module-qtquick-window, qml6-module-qtquick-templates, qml6-module-qtquick-dialogs, \
qml6-module-qtqml-workerscript, qml6-module-qt-labs-folderlistmodel, qt6-qpa-plugins"

INSTALLED_SIZE=$(du -sk "$STAGE/root" | cut -f1)
mkdir -p "$STAGE/root/DEBIAN"
cat > "$STAGE/root/DEBIAN/control" <<CTRL
Package: $NAME
Version: $VERSION
Section: hamradio
Priority: optional
Architecture: $ARCH
Installed-Size: $INSTALLED_SIZE
Depends: $SHLIBS, $QML_DEPS
Recommends: xdg-desktop-portal, liblimesuite23.11-1 | liblimesuite22.09-1 | liblimesuite
Suggests: libbladerf2, hackrf, vlc
Maintainer: SDR4ATV Contributors <sdr4atv@localhost>
Description: amateur television (DATV and ATV) receiver and transmitter
 SDR4ATV receives and transmits amateur television with one or two SDRs: HackRF,
 ADALM-Pluto, Pluto+, LimeSDR, bladeRF, and RTL-SDR, Airspy, HydraSDR, SDRplay or
 Fobos SDR for reception.
 .
 Reception: DVB-S and DVB-S2 from 66 kS/s, with spectrum, waterfall, MER,
 margin, constellation, recording and UDP output.
 Transmission: DVB-S2, DVB-S, DVB-T (down to 125 kHz), DVB-T2 and analogue
 ATV (FM and AM) from a camera, a file, a test pattern or a network stream,
 with teletext. Presets for QO-100 and the 70, 23 and 13 cm bands.
 .
 Built for ${PRETTY_NAME:-$DIST_TAG}.
CTRL

cat > "$STAGE/root/DEBIAN/postinst" <<'POST'
#!/bin/sh
set -e
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
POST
chmod 755 "$STAGE/root/DEBIAN/postinst"

dpkg-deb --root-owner-group --build "$STAGE/root" "$OUT"
echo
echo "Package: $OUT"
echo "Install: sudo apt install ./$OUT"
