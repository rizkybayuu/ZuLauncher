#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
VERSION="v0.2.2"
TARGET_MODE="device"

for arg in "$@"; do
    case "$arg" in
        --device) TARGET_MODE="device" ;;
        --sim) TARGET_MODE="sim" ;;
        *) echo "Unknown arg: $arg" >&2; exit 2 ;;
    esac
done

APP_NAME="ZuLauncher"
if [ "$TARGET_MODE" = "sim" ]; then
    SYSROOT="iphonesimulator"
    IOS_ARCH="$(uname -m)"
else
    SYSROOT="iphoneos"
    IOS_ARCH="arm64"
fi

DEPS_DIR="${ZC_IOS_DEPS_DIR:-$SCRIPT_DIR/deps/$TARGET_MODE}"
BUILD_DIR="$SCRIPT_DIR/build/${TARGET_MODE}"
mkdir -p "$DEPS_DIR/lib" "$DEPS_DIR/include" "$BUILD_DIR"

SDK_PATH="$(xcrun --sdk "$SYSROOT" --show-sdk-path)"
CC_BIN="$(xcrun --sdk "$SYSROOT" -f clang)"
AR_BIN="$(xcrun --sdk "$SYSROOT" -f ar)"
RANLIB_BIN="$(xcrun --sdk "$SYSROOT" -f ranlib)"
MIN_VER_FLAG="-miphoneos-version-min=13.0"
[ "$TARGET_MODE" = "sim" ] && MIN_VER_FLAG="-mios-simulator-version-min=13.0"
COMMON_CFLAGS="-arch $IOS_ARCH -isysroot $SDK_PATH $MIN_VER_FLAG -O2"

build_static_deps() {
    local work="$SCRIPT_DIR/build/deps_src_${TARGET_MODE}"
    mkdir -p "$work"

    if [ ! -f "$DEPS_DIR/lib/libpng.a" ]; then
        echo "[DEPS] Building libpng static ($TARGET_MODE/$IOS_ARCH)..."
        curl -fsSL "https://download.sourceforge.net/libpng/libpng-1.6.43.tar.gz" -o "$work/libpng.tar.gz"
        tar -xzf "$work/libpng.tar.gz" -C "$work"
        cmake -S "$work/libpng-1.6.43" -B "$work/b_png" \
            -DCMAKE_SYSTEM_NAME=iOS \
            -DCMAKE_SYSTEM_PROCESSOR="$IOS_ARCH" \
            -DCMAKE_OSX_SYSROOT="$SYSROOT" \
            -DCMAKE_OSX_ARCHITECTURES="$IOS_ARCH" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
            -DCMAKE_INSTALL_PREFIX="$DEPS_DIR" \
            -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_EXECUTABLES=OFF -DPNG_ARM_NEON=off
        cmake --build "$work/b_png" --parallel
        cmake --install "$work/b_png"
    fi

    if [ ! -f "$DEPS_DIR/lib/libjpeg.a" ]; then
        echo "[DEPS] Building libjpeg-turbo static ($TARGET_MODE/$IOS_ARCH)..."
        curl -fsSL "https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.0.3/libjpeg-turbo-3.0.3.tar.gz" -o "$work/jpeg.tar.gz"
        tar -xzf "$work/jpeg.tar.gz" -C "$work"
        cmake -S "$work/libjpeg-turbo-3.0.3" -B "$work/b_jpeg" \
            -DCMAKE_SYSTEM_NAME=iOS \
            -DCMAKE_SYSTEM_PROCESSOR="$IOS_ARCH" \
            -DCMAKE_OSX_SYSROOT="$SYSROOT" \
            -DCMAKE_OSX_ARCHITECTURES="$IOS_ARCH" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
            -DCMAKE_INSTALL_PREFIX="$DEPS_DIR" \
            -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF -DWITH_TURBOJPEG=OFF
        cmake --build "$work/b_jpeg" --parallel
        cmake --install "$work/b_jpeg"
    fi

    if [ ! -f "$DEPS_DIR/lib/libgif.a" ]; then
        echo "[DEPS] Building giflib static ($TARGET_MODE/$IOS_ARCH)..."
        curl -fsSL "https://sourceforge.net/projects/giflib/files/giflib-5.2.2.tar.gz/download" -o "$work/gif.tar.gz"
        tar -xzf "$work/gif.tar.gz" -C "$work"
        (
            cd "$work/giflib-5.2.2"
            "$CC_BIN" $COMMON_CFLAGS -c dgif_lib.c egif_lib.c gifalloc.c gif_err.c gif_font.c gif_hash.c openbsd-reallocarray.c
            "$AR_BIN" rcs "$DEPS_DIR/lib/libgif.a" dgif_lib.o egif_lib.o gifalloc.o gif_err.o gif_font.o gif_hash.o openbsd-reallocarray.o
            "$RANLIB_BIN" "$DEPS_DIR/lib/libgif.a"
            cp -f gif_lib.h "$DEPS_DIR/include/"
        )
    fi

    if [ ! -f "$DEPS_DIR/lib/libfreetype.a" ]; then
        echo "[DEPS] Building FreeType static ($TARGET_MODE/$IOS_ARCH)..."
        curl -fsSL "https://download.savannah.gnu.org/releases/freetype/freetype-2.13.2.tar.gz" -o "$work/ft.tar.gz"
        tar -xzf "$work/ft.tar.gz" -C "$work"
        cmake -S "$work/freetype-2.13.2" -B "$work/b_ft" \
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
            -DCMAKE_SYSTEM_NAME=iOS \
            -DCMAKE_SYSTEM_PROCESSOR="$IOS_ARCH" \
            -DCMAKE_OSX_SYSROOT="$SYSROOT" \
            -DCMAKE_OSX_ARCHITECTURES="$IOS_ARCH" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
            -DCMAKE_INSTALL_PREFIX="$DEPS_DIR" \
            -DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BZIP2=ON \
            -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_ZLIB=ON
        cmake --build "$work/b_ft" --parallel
        cmake --install "$work/b_ft"
    fi

    if [ ! -f "$DEPS_DIR/lib/libwebp.a" ]; then
        local webp_simd="OFF"
        [ "$IOS_ARCH" = "x86_64" ] && webp_simd="ON"
        echo "[DEPS] Building libwebp static ($TARGET_MODE/$IOS_ARCH, SIMD=$webp_simd)..."
        curl -fsSL "https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.4.0.tar.gz" -o "$work/webp.tar.gz"
        tar -xzf "$work/webp.tar.gz" -C "$work"
        cmake -S "$work/libwebp-1.4.0" -B "$work/b_webp" \
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
            -DCMAKE_SYSTEM_NAME=iOS \
            -DCMAKE_SYSTEM_PROCESSOR="$IOS_ARCH" \
            -DCMAKE_OSX_SYSROOT="$SYSROOT" \
            -DCMAKE_OSX_ARCHITECTURES="$IOS_ARCH" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
            -DCMAKE_INSTALL_PREFIX="$DEPS_DIR" \
            -DBUILD_SHARED_LIBS=OFF -DWEBP_ENABLE_SIMD="$webp_simd" \
            -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF -DWEBP_BUILD_DWEBP=OFF \
            -DWEBP_BUILD_GIF2WEBP=OFF -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF \
            -DWEBP_BUILD_WEBPINFO=OFF -DWEBP_BUILD_EXTRAS=OFF -DWEBP_BUILD_LIBWEBPMUX=OFF
        cmake --build "$work/b_webp" --parallel
        cmake --install "$work/b_webp"
    fi
}

build_static_deps

echo "=== Building $APP_NAME $VERSION for iOS ($TARGET_MODE/$IOS_ARCH) ==="
cmake -S "$SCRIPT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_SYSTEM_PROCESSOR="$IOS_ARCH" \
    -DCMAKE_OSX_SYSROOT="$SYSROOT" \
    -DCMAKE_OSX_ARCHITECTURES="$IOS_ARCH" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
    -DCMAKE_BUILD_TYPE=Release \
    -DZC_IOS_DEPS_DIR="$DEPS_DIR"
cmake --build "$BUILD_DIR" --parallel

APP_BUNDLE="$BUILD_DIR/${APP_NAME}.app"
test -f "$APP_BUNDLE/$APP_NAME" || { echo "[ERROR] Missing built executable: $APP_BUNDLE/$APP_NAME" >&2; exit 1; }
mkdir -p "$APP_BUNDLE/assets/fonts"
cp -f "$REPO_ROOT/res/fonts/"*.ttf "$APP_BUNDLE/assets/fonts/" 2>/dev/null || true

ICO_SRC="$REPO_ROOT/res/app.ico"
if [ -f "$ICO_SRC" ]; then
    if command -v sips >/dev/null 2>&1; then
        sips -s format png "$ICO_SRC" --out "$APP_BUNDLE/assets/zulauncher.png" >/dev/null 2>&1 || true
    fi
    if [ ! -f "$APP_BUNDLE/assets/zulauncher.png" ] && command -v python3 >/dev/null 2>&1; then
        python3 - "$ICO_SRC" "$APP_BUNDLE/assets/zulauncher.png" <<'PYEOF' || true
import struct, sys
ico_path, out_png = sys.argv[1], sys.argv[2]
data = open(ico_path, "rb").read()
_, typ, count = struct.unpack_from("<HHH", data, 0)
if typ == 1 and count > 0:
    best = None
    best_score = -1
    for i in range(count):
        w, h, _, _, _, bpp, sz, off = struct.unpack_from("<BBBBHHII", data, 6 + i * 16)
        payload = data[off:off+sz]
        if payload[:8] == b"\x89PNG\r\n\x1a\n":
            sc = (w or 256) * (h or 256) * (bpp or 32)
            if sc > best_score:
                best_score = sc
                best = payload
    if best:
        open(out_png, "wb").write(best)
PYEOF
    fi
fi

if [ "$TARGET_MODE" = "device" ]; then
    IPA_STAGE="$SCRIPT_DIR/build/ipa"
    OUT_IPA="$SCRIPT_DIR/build/${APP_NAME}-${VERSION}-ios-arm64-64bit.ipa"
    rm -rf "$IPA_STAGE" "$OUT_IPA"
    mkdir -p "$IPA_STAGE/Payload"
    cp -Rf "$APP_BUNDLE" "$IPA_STAGE/Payload/${APP_NAME}.app"
    (cd "$IPA_STAGE" && zip -r -9 "$OUT_IPA" Payload >/dev/null)
    echo "=== Packaged unsigned/sideloadable IPA: $OUT_IPA ==="
else
    if command -v codesign >/dev/null 2>&1; then
        codesign --force --sign - "$APP_BUNDLE"
    fi
    echo "=== Built Simulator app: $APP_BUNDLE ==="
    echo "Install/launch via: xcrun simctl install booted '$APP_BUNDLE'"
fi
