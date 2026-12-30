#!/usr/bin/env bash
# Builds the native libraries SDR4ATV needs on Android, with the Android NDK:
#   libusb 1.0.27, x264, x265 (optional), FFmpeg 7.1, FFTW 3.3.10 (optional),
#   LimeSuite 23.11 (optional, for the LimeSDR)
# into packaging/android/deps/<abi>/{include,lib} (shared .so files that the
# APK carries). Run on Linux (or WSL); build_android.sh calls it when needed.
#
#   packaging/android/build_deps.sh [--abi arm64-v8a|x86_64] [--api 28] [--no-x265] [--no-fftw] [--no-lime] [--clean]
#
# Environment: ANDROID_NDK_ROOT (or ANDROID_NDK_HOME, or ANDROID_SDK_ROOT with
# an NDK in ndk/<version>; Qt 6.8 uses NDK r26b), API level 28 (Android 9).
# Needs: git, make, cmake, pkg-config, curl, tar.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
ABI=arm64-v8a
API=28
WITH_X265=1
WITH_FFTW=1
WITH_LIME=1
CLEAN=0
JOBS=$(nproc 2>/dev/null || echo 4)

while [ $# -gt 0 ]; do
    case "$1" in
        --abi) ABI=$2; shift ;;
        --api) API=$2; shift ;;
        --no-x265) WITH_X265=0 ;;
        --no-fftw) WITH_FFTW=0 ;;
        --no-lime) WITH_LIME=0 ;;
        --clean) CLEAN=1 ;;
        -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
    shift
done

# --- NDK ---------------------------------------------------------------------------
NDK=${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-}}
if [ -z "$NDK" ] && [ -n "${ANDROID_SDK_ROOT:-}" ] && [ -d "$ANDROID_SDK_ROOT/ndk" ]; then
    NDK=$(ls -d "$ANDROID_SDK_ROOT"/ndk/*/ | sort -V | tail -1)
fi
NDK=${NDK%/}
if [ ! -f "$NDK/build/cmake/android.toolchain.cmake" ]; then
    echo "Android NDK not found: set ANDROID_NDK_ROOT" >&2
    exit 1
fi
TOOLCHAIN=$NDK/toolchains/llvm/prebuilt/linux-x86_64
SYSROOT=$TOOLCHAIN/sysroot

case "$ABI" in
    arm64-v8a)
        TRIPLE=aarch64-linux-android; FF_ARCH=aarch64; FF_CPU=armv8-a
        FF_EXTRA=(--enable-neon); X264_EXTRA=() ;;
    x86_64)
        # emulator; the x86 assembly needs nasm and is left out
        TRIPLE=x86_64-linux-android; FF_ARCH=x86_64; FF_CPU=x86-64
        FF_EXTRA=(--disable-x86asm); X264_EXTRA=(--disable-asm) ;;
    *) echo "Unsupported ABI: $ABI (arm64-v8a or x86_64)" >&2; exit 1 ;;
esac

export CC=$TOOLCHAIN/bin/${TRIPLE}${API}-clang
export CXX=$TOOLCHAIN/bin/${TRIPLE}${API}-clang++
export AR=$TOOLCHAIN/bin/llvm-ar
export RANLIB=$TOOLCHAIN/bin/llvm-ranlib
export STRIP=$TOOLCHAIN/bin/llvm-strip
export NM=$TOOLCHAIN/bin/llvm-nm

# The libraries go to packaging/android/deps, but are built through a path of
# plain ASCII characters: pkg-config escapes other characters (é...) in its
# output, which FFmpeg's configure then cannot use (x264 and x265 are "not
# found"). When needed, a link to deps/ is made in ~/.cache (or /tmp).
plain_path() { [ -z "$(printf '%s' "$1" | LC_ALL=C tr -d 'A-Za-z0-9/._+-')" ]; }
DEPS=$HERE/deps
mkdir -p "$DEPS"
if ! plain_path "$DEPS"; then
    for alias in "${XDG_CACHE_HOME:-$HOME/.cache}/sdr4atv-android-deps" "/tmp/sdr4atv-android-deps-$(id -u)"; do
        if plain_path "$alias"; then
            mkdir -p "$(dirname "$alias")"
            ln -sfn "$DEPS" "$alias"
            DEPS=$alias
            break
        fi
    done
    if ! plain_path "$DEPS"; then
        echo "Cannot make an ASCII-only path for $HERE/deps" >&2
        exit 1
    fi
    echo "Building through $DEPS -> $HERE/deps (pkg-config needs a plain ASCII path)"
fi

PREFIX=$DEPS/$ABI
SRCDIR=$DEPS/src
[ "$CLEAN" = 1 ] && rm -rf "$PREFIX" "$DEPS/build-$ABI"
mkdir -p "$PREFIX/include" "$PREFIX/lib/pkgconfig" "$SRCDIR"
BUILDDIR=$DEPS/build-$ABI
mkdir -p "$BUILDDIR"
export PKG_CONFIG_LIBDIR=$PREFIX/lib/pkgconfig
unset PKG_CONFIG_PATH

fetch() { # url dir [branch]
    if [ ! -d "$SRCDIR/$2" ]; then
        if [ -n "${3:-}" ]; then
            git clone --depth 1 --branch "$3" "$1" "$SRCDIR/$2"
        else
            git clone --depth 1 "$1" "$SRCDIR/$2"
        fi
    fi
}

CMAKE_ANDROID=(-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake"
               -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-$API -DCMAKE_BUILD_TYPE=Release
               -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_POLICY_VERSION_MINIMUM=3.5)

# --- libusb (LGPL-2.1, shared library) --------------------------------------------------
if [ ! -f "$PREFIX/lib/libusb-1.0.so" ]; then
    fetch https://github.com/libusb/libusb.git libusb v1.0.27
    L=$SRCDIR/libusb
    "$CC" -shared -fPIC -O2 -fvisibility=hidden -pthread \
        -I"$L/android" -I"$L/libusb" -I"$L/libusb/os" \
        "$L/libusb/core.c" "$L/libusb/descriptor.c" "$L/libusb/hotplug.c" "$L/libusb/io.c" \
        "$L/libusb/sync.c" "$L/libusb/strerror.c" "$L/libusb/os/linux_usbfs.c" \
        "$L/libusb/os/events_posix.c" "$L/libusb/os/threads_posix.c" "$L/libusb/os/linux_netlink.c" \
        -llog -Wl,-soname,libusb-1.0.so -o "$PREFIX/lib/libusb-1.0.so"
    mkdir -p "$PREFIX/include/libusb-1.0"
    cp "$L/libusb/libusb.h" "$PREFIX/include/libusb-1.0/"
fi

# --- x264 (GPL, static, linked into libavcodec.so) --------------------------------------
if [ ! -f "$PREFIX/lib/libx264.a" ]; then
    fetch https://code.videolan.org/videolan/x264.git x264 stable ||
        fetch https://github.com/mirror/x264.git x264 stable
    rm -rf "$BUILDDIR/x264" && cp -r "$SRCDIR/x264" "$BUILDDIR/x264"
    (
        cd "$BUILDDIR/x264"
        AS=$CC ./configure --prefix="$PREFIX" --host=$TRIPLE --enable-static --enable-pic \
            --disable-cli --disable-opencl --extra-cflags="-O3" "${X264_EXTRA[@]}"
        make -j"$JOBS"
        make install
    )
fi

# x264.pc must give the ASCII path (also when x264 was built before this fix)
sed -i "s|^prefix=.*|prefix=$PREFIX|" "$PREFIX/lib/pkgconfig/x264.pc"

# --- x265 (GPL, static, HEVC encoder for the low symbol rates) ---------------------------
X265_FLAGS=()
if [ "$WITH_X265" = 1 ]; then
    if [ ! -f "$PREFIX/lib/libx265.a" ]; then
        fetch https://bitbucket.org/multicoreware/x265_git.git x265 Release_4.1 ||
            fetch https://github.com/videolan/x265.git x265 4.1
        cmake -S "$SRCDIR/x265/source" -B "$BUILDDIR/x265" "${CMAKE_ANDROID[@]}" \
            -DENABLE_SHARED=OFF -DENABLE_CLI=OFF -DENABLE_ASSEMBLY=OFF -DENABLE_PIC=ON \
            -DENABLE_LIBNUMA=OFF
        cmake --build "$BUILDDIR/x265" --parallel "$JOBS"
        cmake --install "$BUILDDIR/x265"
    fi
    # x265 only writes x265.pc when it can read its version from a git tag,
    # which a shallow clone does not have: FFmpeg's configure needs it, so it
    # is written here. x265 is C++: libavcodec.so then needs the shared C++
    # runtime, which the Qt app already carries.
    cat > "$PREFIX/lib/pkgconfig/x265.pc" <<PC
prefix=$PREFIX
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: x265
Description: H.265/HEVC video encoder
Version: 4.1
Libs: -L\${libdir} -lx265
Libs.private: -lc++_shared -lm -ldl
Cflags: -I\${includedir}
PC
    X265_FLAGS=(--enable-libx265)
fi

# --- FFmpeg (shared libraries) ------------------------------------------------------------
# Named libavcodec_tvf.so...: Qt Multimedia brings its own libavcodec.so etc.
# (without x264 and x265), and an APK can only hold one file of each name.
if [ ! -f "$PREFIX/lib/libavcodec_tvf.so" ]; then
    fetch https://github.com/FFmpeg/FFmpeg.git ffmpeg n7.1.1
    rm -rf "$BUILDDIR/ffmpeg" && mkdir -p "$BUILDDIR/ffmpeg"
    (
        cd "$BUILDDIR/ffmpeg"
        "$SRCDIR/ffmpeg/configure" --prefix="$PREFIX" --target-os=android \
            --arch=$FF_ARCH --cpu=$FF_CPU --enable-cross-compile --sysroot="$SYSROOT" \
            --cc="$CC" --cxx="$CXX" --ar="$AR" --ranlib="$RANLIB" --nm="$NM" --strip="$STRIP" \
            --pkg-config=pkg-config --pkg-config-flags=--static \
            --build-suffix=_tvf --enable-shared --disable-static --enable-pic --enable-gpl \
            --enable-libx264 "${X265_FLAGS[@]}" "${FF_EXTRA[@]}" \
            --disable-programs --disable-doc --disable-debug --disable-avfilter --disable-postproc \
            --disable-indevs --disable-outdevs \
            --extra-cflags="-O3 -I$PREFIX/include" --extra-ldflags="-L$PREFIX/lib"
        make -j"$JOBS"
        make install
    )
fi
# builds of SDR4ATV before the "_tvf" names
for l in avcodec avformat avutil avdevice swscale swresample; do
    rm -f "$PREFIX/lib/lib$l.so"
done

# --- FFTW (single precision, faster OFDM; static, linked into the app) ---------------------
if [ "$WITH_FFTW" = 1 ] && [ ! -f "$PREFIX/lib/libfftw3f.a" ]; then
    if [ ! -d "$SRCDIR/fftw-3.3.10" ]; then
        curl -fL -o "$SRCDIR/fftw-3.3.10.tar.gz" https://www.fftw.org/fftw-3.3.10.tar.gz
        tar -xzf "$SRCDIR/fftw-3.3.10.tar.gz" -C "$SRCDIR"
    fi
    cmake -S "$SRCDIR/fftw-3.3.10" -B "$BUILDDIR/fftw" "${CMAKE_ANDROID[@]}" \
        -DENABLE_FLOAT=ON -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DBUILD_TESTS=OFF -DENABLE_THREADS=OFF
    cmake --build "$BUILDDIR/fftw" --parallel "$JOBS"
    cmake --install "$BUILDDIR/fftw"
fi

# --- LimeSuite (Apache-2.0, shared library, looked up when a LimeSDR is used) --------------
# With limesuite_usb.{h,c}, which hand it the USB device that Android gives.
# SDR4ATV works without it: a failure here only leaves the LimeSDR out.
build_lime() {
    fetch https://github.com/myriadrf/LimeSuite.git limesuite v23.11.0 || return 1
    rm -rf "$BUILDDIR/limesuite" && mkdir -p "$BUILDDIR/limesuite" || return 1
    cp "$HERE/limesuite_usb.h" "$HERE/limesuite_usb.c" "$BUILDDIR/limesuite/" || return 1
    local usb=$PREFIX/include/libusb-1.0 shim=$BUILDDIR/limesuite/limesuite_usb
    "$CC" -c -fPIC -O2 -I"$usb" "$shim.c" -o "$shim.o" || return 1
    cmake -S "$SRCDIR/limesuite" -B "$BUILDDIR/limesuite/build" "${CMAKE_ANDROID[@]}" \
        -DANDROID_STL=c++_shared -DBUILD_SHARED_LIBS=ON -DLIME_SUITE_EXTVER=sdr4atv \
        -DENABLE_GUI=OFF -DENABLE_DESKTOP=OFF -DENABLE_LIME_UTIL=OFF -DENABLE_QUICKTEST=OFF \
        -DENABLE_EXAMPLES=OFF -DENABLE_SOAPY_LMS7=OFF -DENABLE_OCTAVE=OFF -DENABLE_LIMERFE=OFF \
        -DENABLE_HEADERS=OFF -DENABLE_PCIE_XILLYBUS=OFF -DENABLE_SPI=OFF \
        -DLIBUSB_1_FOUND=TRUE -DLIBUSB_1_INCLUDE_DIRS="$usb" -DLIBUSB_1_LIBRARIES="$PREFIX/lib/libusb-1.0.so" \
        -DCMAKE_C_FLAGS="-w" -DCMAKE_CXX_FLAGS="-w -I$usb -include $shim.h" \
        -DCMAKE_SHARED_LINKER_FLAGS="$shim.o" || return 1
    cmake --build "$BUILDDIR/limesuite/build" --target LimeSuite --parallel "$JOBS" || return 1
    "$STRIP" -o "$PREFIX/lib/libLimeSuite.so" "$BUILDDIR/limesuite/build/src/libLimeSuite.so"
}
if [ "$WITH_LIME" = 1 ] && [ ! -f "$PREFIX/lib/libLimeSuite.so" ]; then
    if build_lime; then
        rm -f "$PREFIX/no-limesuite.txt"
    else
        rm -f "$PREFIX/lib/libLimeSuite.so"
        echo "LimeSuite could not be built: SDR4ATV will have everything but the LimeSDR." |
            tee "$PREFIX/no-limesuite.txt" >&2
        echo "Remove this file to try again with the next build." >> "$PREFIX/no-limesuite.txt"
    fi
elif [ "$WITH_LIME" = 0 ]; then
    echo "Built with --no-lime. Remove this file to add the LimeSDR with the next build." > "$PREFIX/no-limesuite.txt"
fi

# the APK only takes unversioned lib*.so files
rm -f "$PREFIX"/lib/*.so.*
# build_android.sh rebuilds everything when the NDK changes
sed -n 's/^Pkg.Revision *= *//p' "$NDK/source.properties" > "$PREFIX/ndk-version.txt"
echo
echo "Android libraries ($ABI) in $HERE/deps/$ABI/lib:"
ls "$PREFIX/lib"/*.so
