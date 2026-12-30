#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
VERSION="v0.2.3"
ARCH_MODE="$(uname -m)"
MAKE_ARCHIVE=1
MACOS_MIN_OVERRIDE=""

while [ $# -gt 0 ]; do
    arg="$1"
    case "$arg" in
        --arm64) ARCH_MODE="arm64" ;;
        --x86_64) ARCH_MODE="x86_64" ;;
        --universal) ARCH_MODE="arm64;x86_64" ;;
        --no-archive) MAKE_ARCHIVE=0 ;;
        --minos) shift; MACOS_MIN_OVERRIDE="${1:-}" ;;
        *) echo "Unknown arg: $arg" >&2; exit 2 ;;
    esac
    shift
done

if [ -n "$MACOS_MIN_OVERRIDE" ]; then
    MACOS_MIN_VER="$MACOS_MIN_OVERRIDE"
elif [ "$ARCH_MODE" = "arm64" ]; then
    MACOS_MIN_VER="11.0"
else
    MACOS_MIN_VER="10.9"
fi

BUILD_DIR="$SCRIPT_DIR/build/cmake"
APP_DIR="$SCRIPT_DIR/build/ZuLauncher.app"
MACOS_DIR="$APP_DIR/Contents/MacOS"
RES_DIR="$APP_DIR/Contents/Resources"
FW_DIR="$APP_DIR/Contents/Frameworks"

rm -rf "$BUILD_DIR" "$APP_DIR"
mkdir -p "$BUILD_DIR" "$MACOS_DIR" "$RES_DIR/fonts" "$RES_DIR/docs" "$FW_DIR"

export PATH="${ZC_MACOS_DEPS_DIR:+$ZC_MACOS_DEPS_DIR/bin:}/opt/homebrew/bin:/usr/local/bin:$PATH"
JPEG_PC_DIR=""
if command -v brew >/dev/null 2>&1; then
    JPEG_PREFIX="$(brew --prefix jpeg-turbo 2>/dev/null || true)"
    [ -n "$JPEG_PREFIX" ] && [ -d "$JPEG_PREFIX/lib/pkgconfig" ] && JPEG_PC_DIR="$JPEG_PREFIX/lib/pkgconfig"
fi
export PKG_CONFIG_PATH="${ZC_MACOS_DEPS_DIR:+$ZC_MACOS_DEPS_DIR/lib/pkgconfig:}${JPEG_PC_DIR:+$JPEG_PC_DIR:}/opt/homebrew/lib/pkgconfig:/usr/local/lib/pkgconfig:/opt/local/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

echo "=== Building ZuLauncher $VERSION for macOS ($ARCH_MODE, minOS=$MACOS_MIN_VER) ==="
cmake -S "$SCRIPT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$ARCH_MODE" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOS_MIN_VER" \
    -DZC_MACOS_MIN_VER="$MACOS_MIN_VER" \
    -DZC_MACOS_DEPS_DIR="${ZC_MACOS_DEPS_DIR:-}"
cmake --build "$BUILD_DIR" --parallel

cp -f "$BUILD_DIR/zulauncher-gui" "$MACOS_DIR/"
cp -f "$BUILD_DIR/zulauncher-runner" "$MACOS_DIR/"
chmod 0755 "$MACOS_DIR/"zulauncher-*

sed -e "s/@ZC_MIN_OS@/$MACOS_MIN_VER/g" "$SCRIPT_DIR/Info.plist.in" > "$APP_DIR/Contents/Info.plist"

cp -f "$REPO_ROOT/res/fonts/"*.ttf "$RES_DIR/fonts/" 2>/dev/null || true
for doc in README.md CHANGELOG.md LICENSE.md; do
    [ -f "$REPO_ROOT/$doc" ] && cp -f "$REPO_ROOT/$doc" "$RES_DIR/docs/$doc"
done

# Generate AppIcon.icns and zulauncher.png from res/app.ico
ICO_SRC="$REPO_ROOT/res/app.ico"
if [ -f "$ICO_SRC" ] && command -v sips >/dev/null 2>&1 && command -v iconutil >/dev/null 2>&1; then
    ICONSET="$BUILD_DIR/AppIcon.iconset"
    rm -rf "$ICONSET" && mkdir -p "$ICONSET"
    PNG_TMP="$BUILD_DIR/zulauncher.png"
    sips -s format png "$ICO_SRC" --out "$PNG_TMP" >/dev/null 2>&1 || true
    if [ -f "$PNG_TMP" ]; then
        cp -f "$PNG_TMP" "$RES_DIR/zulauncher.png"
        for sz in 16 32 128 256 512; do
            sips -z "$sz" "$sz" "$PNG_TMP" --out "$ICONSET/icon_${sz}x${sz}.png" >/dev/null 2>&1 || true
            sz2=$((sz * 2))
            sips -z "$sz2" "$sz2" "$PNG_TMP" --out "$ICONSET/icon_${sz}x${sz}@2x.png" >/dev/null 2>&1 || true
        done
        iconutil -c icns "$ICONSET" -o "$RES_DIR/AppIcon.icns" >/dev/null 2>&1 || true
    fi
fi

resolve_rpath_dep() {
    local dep="$1"
    local leaf="${dep#@rpath/}"
    local cand
    for cand in \
        "${ZC_MACOS_DEPS_DIR:+$ZC_MACOS_DEPS_DIR/lib/$leaf}" \
        "/opt/homebrew/lib/$leaf" \
        "/usr/local/lib/$leaf" \
        "/opt/local/lib/$leaf" \
        "/opt/homebrew/opt/jpeg-turbo/lib/$leaf" \
        "/usr/local/opt/jpeg-turbo/lib/$leaf"; do
        [ -n "$cand" ] || continue
        if [ -f "$cand" ]; then
            echo "$cand"
            return 0
        fi
    done
    return 1
}

bundle_deps() {
    local bin="$1"
    local dep src_dep base deps
    deps="$(otool -L "$bin" | awk 'NR>1 {print $1}' | grep -vE '^(/System/|/usr/lib/|@executable_path|@loader_path)' || true)"
    for dep in $deps; do
        src_dep="$dep"
        if [[ "$dep" == @rpath/* ]]; then
            src_dep="$(resolve_rpath_dep "$dep" || true)"
            [ -n "$src_dep" ] || continue
        fi
        base="$(basename "$src_dep")"
        if [ -f "$src_dep" ] && [ ! -f "$FW_DIR/$base" ]; then
            cp -f "$src_dep" "$FW_DIR/$base"
            chmod 0755 "$FW_DIR/$base"
            install_name_tool -id "@executable_path/../Frameworks/$base" "$FW_DIR/$base" || true
            bundle_deps "$FW_DIR/$base"
        fi
        if [ -f "$FW_DIR/$base" ]; then
            install_name_tool -change "$dep" "@executable_path/../Frameworks/$base" "$bin" || true
        fi
    done
}

for ompt in \
    "${ZC_MACOS_DEPS_DIR:+$ZC_MACOS_DEPS_DIR/lib/libopenmpt.0.dylib}" \
    /opt/homebrew/lib/libopenmpt.0.dylib \
    /usr/local/lib/libopenmpt.0.dylib \
    /opt/local/lib/libopenmpt.0.dylib; do
    [ -n "$ompt" ] || continue
    if [ -f "$ompt" ] && [ ! -f "$FW_DIR/libopenmpt.0.dylib" ]; then
        cp -f "$ompt" "$FW_DIR/libopenmpt.0.dylib"
        chmod 0755 "$FW_DIR/libopenmpt.0.dylib"
        install_name_tool -id "@executable_path/../Frameworks/libopenmpt.0.dylib" "$FW_DIR/libopenmpt.0.dylib" || true
        bundle_deps "$FW_DIR/libopenmpt.0.dylib"
        break
    fi
done

for b in "$MACOS_DIR"/zulauncher-*; do
    bundle_deps "$b"
done

# Homebrew's sdl2 package is now sdl2-compat, which dlopen()s libSDL3.0.dylib inside dllinit().
# otool -L does not list dlopen() targets, so bundle libSDL3.0.dylib explicitly next to libSDL2.
if [ -f "$FW_DIR/libSDL2-2.0.0.dylib" ] && strings "$FW_DIR/libSDL2-2.0.0.dylib" 2>/dev/null | grep -q "libSDL3"; then
    case "$MACOS_MIN_VER" in
        10.9*|10.10*|10.11*|10.12*)
            echo "[WARN] sdl2-compat/SDL3 requires macOS 10.13+/11.0; for true macOS $MACOS_MIN_VER Intel bundles, supply classic SDL2 (2.30.x) via ZC_MACOS_DEPS_DIR." >&2
            ;;
    esac
    SDL3_PREFIX=""
    if command -v brew >/dev/null 2>&1; then
        SDL3_PREFIX="$(brew --prefix sdl3 2>/dev/null || true)"
    fi
    for sdl3 in \
        "${ZC_MACOS_DEPS_DIR:+$ZC_MACOS_DEPS_DIR/lib/libSDL3.0.dylib}" \
        "${SDL3_PREFIX:+$SDL3_PREFIX/lib/libSDL3.0.dylib}" \
        /opt/homebrew/opt/sdl3/lib/libSDL3.0.dylib \
        /usr/local/opt/sdl3/lib/libSDL3.0.dylib \
        /opt/homebrew/lib/libSDL3.0.dylib \
        /usr/local/lib/libSDL3.0.dylib \
        /opt/local/lib/libSDL3.0.dylib; do
        [ -n "$sdl3" ] || continue
        if [ -f "$sdl3" ] && [ ! -f "$FW_DIR/libSDL3.0.dylib" ]; then
            echo "[BUNDLE] Detected sdl2-compat; bundling $sdl3 (plus libSDL3.dylib symlink)"
            cp -f "$sdl3" "$FW_DIR/libSDL3.0.dylib"
            chmod 0755 "$FW_DIR/libSDL3.0.dylib"
            install_name_tool -id "@executable_path/../Frameworks/libSDL3.0.dylib" "$FW_DIR/libSDL3.0.dylib" || true
            bundle_deps "$FW_DIR/libSDL3.0.dylib"
            ln -sf "libSDL3.0.dylib" "$FW_DIR/libSDL3.dylib"
            break
        fi
    done
    if [ ! -f "$FW_DIR/libSDL3.0.dylib" ]; then
        echo "[WARN] sdl2-compat detected in libSDL2-2.0.0.dylib, but libSDL3.0.dylib was not found!" >&2
    else
        for b in "$MACOS_DIR"/zulauncher-*; do
            [ -f "$b" ] || continue
            install_name_tool -add_rpath "@executable_path/../Frameworks" "$b" 2>/dev/null || true
        done
        install_name_tool -add_rpath "@loader_path" "$FW_DIR/libSDL2-2.0.0.dylib" 2>/dev/null || true
        install_name_tool -add_rpath "@executable_path/../Frameworks" "$FW_DIR/libSDL2-2.0.0.dylib" 2>/dev/null || true
    fi
fi

if command -v codesign >/dev/null 2>&1; then
    for dylib in "$FW_DIR"/*.dylib; do
        [ -f "$dylib" ] || continue
        codesign --force -s - "$dylib" || true
    done
    for b in "$MACOS_DIR"/zulauncher-*; do
        [ -f "$b" ] || continue
        codesign --force -s - --entitlements "$SCRIPT_DIR/Entitlements.plist" "$b" || true
    done
    codesign --force -s - --entitlements "$SCRIPT_DIR/Entitlements.plist" "$APP_DIR" || true
fi

if [ "$MAKE_ARCHIVE" -eq 1 ]; then
    ARCH_TAG="${ARCH_MODE//;/_}"
    [ "$ARCH_MODE" = "arm64;x86_64" ] && ARCH_TAG="universal"
    OUT_TAR="$SCRIPT_DIR/build/ZuLauncher-${VERSION}-macos-${ARCH_TAG}-64bit.tar.gz"
    tar -czf "$OUT_TAR" -C "$SCRIPT_DIR/build" "ZuLauncher.app"
    echo "=== Packaged $OUT_TAR ==="
fi
echo "=== Done: $APP_DIR ==="
