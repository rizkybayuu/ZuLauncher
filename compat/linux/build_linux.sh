#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
VERSION="v0.2.3"
BUILD_BASE="${ZL_LINUX_WORK_DIR:-/tmp/zl_linux_build}"
DIST_DIR="$REPO_ROOT/builds_${VERSION}"

mkdir -p "$BUILD_BASE" "$DIST_DIR"

CMAKE_EXTRA_ARGS=()
if ! pkg-config --exists sdl2 2>/dev/null || [ ! -f /usr/include/gif_lib.h ]; then
    if [ -f "$SCRIPT_DIR/setup_void_local_deps.sh" ]; then
        bash "$SCRIPT_DIR/setup_void_local_deps.sh" >/dev/null
        DEPS_ROOT="${ZC_VOID_DEPS_DIR:-/tmp/zc_void_deps}"
        export PKG_CONFIG_PATH="$DEPS_ROOT/pkgconfig:$DEPS_ROOT/usr/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
        CMAKE_EXTRA_ARGS+=(
            "-DCMAKE_INCLUDE_PATH=$DEPS_ROOT/usr/include"
            "-DCMAKE_LIBRARY_PATH=$DEPS_ROOT/usr/lib"
        )
    fi
fi

extract_ico_to_png() {
    local ICO_PATH="$1"
    local OUT_PNG="$2"
    python3 - "$ICO_PATH" "$OUT_PNG" <<'PYEOF'
import struct, sys, zlib

ico_path, out_png = sys.argv[1], sys.argv[2]
with open(ico_path, "rb") as f:
    data = f.read()

reserved, typ, count = struct.unpack_from("<HHH", data, 0)
assert typ == 1 and count > 0, "Not a valid ICO"

best = None
best_score = -1
for i in range(count):
    w, h, cols, res, planes, bpp, size, off = struct.unpack_from("<BBBBHHII", data, 6 + i * 16)
    rw = 256 if w == 0 else w
    rh = 256 if h == 0 else h
    score = rw * rh * (bpp if bpp else 32)
    if score > best_score:
        best_score = score
        best = (rw, rh, data[off:off + size])

rw, rh, payload = best
if payload[:8] == b"\x89PNG\r\n\x1a\n":
    with open(out_png, "wb") as f:
        f.write(payload)
    sys.exit(0)

hdr_sz = struct.unpack_from("<I", payload, 0)[0]
bmp_w = struct.unpack_from("<i", payload, 4)[0]
bmp_h = struct.unpack_from("<i", payload, 8)[0] // 2
bpp = struct.unpack_from("<H", payload, 14)[0]
assert hdr_sz >= 40 and bpp == 32, f"Unsupported DIB bpp={bpp}"
px_off = hdr_sz
rows = []
row_bytes = bmp_w * 4
for y in range(bmp_h):
    src_y = bmp_h - 1 - y
    row_bgra = payload[px_off + src_y * row_bytes : px_off + (src_y + 1) * row_bytes]
    out_row = bytearray(1 + bmp_w * 4)
    for x in range(bmp_w):
        b, g, r, a = row_bgra[x*4 : x*4+4]
        out_row[1 + x*4 : 1 + x*4 + 4] = bytes((r, g, b, a))
    rows.append(bytes(out_row))

def chunk(tag, body):
    return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

ihdr = struct.pack(">IIBBBBB", bmp_w, bmp_h, 8, 6, 0, 0, 0)
idat = zlib.compress(b"".join(rows), 9)
with open(out_png, "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n")
    f.write(chunk(b"IHDR", ihdr))
    f.write(chunk(b"IDAT", idat))
    f.write(chunk(b"IEND", b""))
PYEOF
}

bundle_safe_libs() {
    local LIB_DIR="$1"
    shift
    mkdir -p "$LIB_DIR"

    local -a QUEUE=("$@")
    local OPENMPT_PATH=""
    if command -v ldconfig >/dev/null 2>&1; then
        OPENMPT_PATH="$(ldconfig -p 2>/dev/null | grep -m1 'libopenmpt\.so\.0[[:space:]].*x86-64' | awk '{print $NF}' || true)"
    fi
    if [ -n "$OPENMPT_PATH" ] && [ -f "$OPENMPT_PATH" ]; then
        cp -L "$OPENMPT_PATH" "$LIB_DIR/libopenmpt.so.0"
        chmod 0755 "$LIB_DIR/libopenmpt.so.0"
        QUEUE+=("$OPENMPT_PATH")
    fi

    local -A SEEN=()
    local idx=0
    while [ "$idx" -lt "${#QUEUE[@]}" ]; do
        local target="${QUEUE[$idx]}"
        idx=$((idx + 1))
        [ -f "$target" ] || continue
        while IFS= read -r libpath; do
            [ -f "$libpath" ] || continue
            local bname
            bname="$(basename "$libpath")"
            if [ -n "${SEEN[$bname]:-}" ]; then
                continue
            fi
            SEEN["$bname"]=1
            case "$bname" in
                libwebp*.so*|libsharpyuv*.so*|libgif*.so*|libopenmpt*.so*|libmpg123*.so*|libogg*.so*|libvorbis*.so*|libSDL2*.so*|libfreetype*.so*|libpng16*.so*|libjpeg*.so*|libturbojpeg*.so*|libbz2*.so*|libbrotli*.so*|liblz4*.so*|libzstd*.so*|liblzo2*.so*|liblzma*.so*)
                    cp -L "$libpath" "$LIB_DIR/$bname"
                    chmod 0755 "$LIB_DIR/$bname"
                    QUEUE+=("$libpath")
                    ;;
                *)
                    ;;
            esac
        done < <(ldd "$target" 2>/dev/null | awk '/=> \// {print $3}')
    done
}

ensure_appimage_runtime() {
    local CACHE_DIR="$BUILD_BASE/cache"
    local RUNTIME="$CACHE_DIR/runtime-x86_64"
    mkdir -p "$CACHE_DIR"
    if [ -f "$RUNTIME" ] && [ "$(stat -c %s "$RUNTIME")" -gt 65536 ]; then
        chmod 0755 "$RUNTIME" || true
        echo "$RUNTIME"
        return 0
    fi
    local ZC_CACHE="$REPO_ROOT/../ZuCompleluxe/compat/linux/build/cache/runtime-x86_64"
    if [ -f "$ZC_CACHE" ] && [ "$(stat -c %s "$ZC_CACHE")" -gt 65536 ]; then
        cp "$ZC_CACHE" "$RUNTIME"
        chmod 0755 "$RUNTIME"
        echo "$RUNTIME"
        return 0
    fi
    local URL="https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64"
    echo "[APPIMAGE] Downloading official type2 runtime-x86_64..." >&2
    curl -fL --retry 3 --connect-timeout 20 -o "$RUNTIME.tmp" "$URL"
    mv "$RUNTIME.tmp" "$RUNTIME"
    chmod 0755 "$RUNTIME"
    echo "$RUNTIME"
}

echo "=== [ZuLauncher Linux] Configuring & Building x86_64 binaries ==="
BDIR="$BUILD_BASE/cmake"
mkdir -p "$BDIR"
cmake -S "$SCRIPT_DIR" -B "$BDIR" \
    -DCMAKE_BUILD_TYPE=Release \
    "${CMAKE_EXTRA_ARGS[@]}"
cmake --build "$BDIR" -j"$(nproc)"

APPDIR="$BUILD_BASE/ZuLauncher.AppDir"
SQUASH="$BUILD_BASE/ZuLauncher.squashfs"
TMP_APPIMAGE="$BUILD_BASE/ZuLauncher.AppImage"
OUT_APPIMAGE="$DIST_DIR/ZuLauncher.AppImage"
rm -rf "$APPDIR" "$SQUASH" "$TMP_APPIMAGE"

mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/share/zulauncher/fonts" "$APPDIR/usr/share/zulauncher/docs"
cp "$BDIR/zulauncher-gui"    "$APPDIR/usr/bin/zulauncher-gui"
cp "$BDIR/zulauncher-runner" "$APPDIR/usr/bin/zulauncher-runner"
chmod 0755 "$APPDIR/usr/bin/"*

for f in AtkinsonHyperlegible-Regular.ttf AtkinsonHyperlegible-Bold.ttf JetBrainsMono-Regular.ttf JetBrainsMono-Bold.ttf; do
    if [ -f "$REPO_ROOT/res/fonts/$f" ]; then
        cp "$REPO_ROOT/res/fonts/$f" "$APPDIR/usr/share/zulauncher/fonts/$f"
    fi
done
for doc in README.md CHANGELOG.md LICENSE.md; do
    if [ -f "$REPO_ROOT/$doc" ]; then
        cp "$REPO_ROOT/$doc" "$APPDIR/usr/share/zulauncher/docs/$doc"
    fi
done

bundle_safe_libs "$APPDIR/usr/lib" \
    "$APPDIR/usr/bin/zulauncher-gui" \
    "$APPDIR/usr/bin/zulauncher-runner"

extract_ico_to_png "$REPO_ROOT/res/app.ico" "$APPDIR/zulauncher.png"
cp "$APPDIR/zulauncher.png" "$APPDIR/.DirIcon"
cp "$APPDIR/zulauncher.png" "$APPDIR/usr/share/zulauncher/zulauncher.png"

cat > "$APPDIR/zulauncher.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=ZuLauncher
Comment=Multi-Edition Zuma Deluxe ModLoader & Patch Manager
Exec=AppRun
Icon=zulauncher
Terminal=false
Categories=Game;Utility;
StartupNotify=true
EOF

cat > "$BUILD_BASE/AppRun.c" <<'EOF'
#define _GNU_SOURCE
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    char self[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (n <= 0) return 127;
    self[n] = '\0';
    char *slash = strrchr(self, '/');
    if (!slash) return 127;
    *slash = '\0';

    setenv("ZC_APPDIR", self, 1);

    const char *old_ld = getenv("LD_LIBRARY_PATH");
    char ld_buf[PATH_MAX * 2];
    if (old_ld && old_ld[0]) {
        snprintf(ld_buf, sizeof(ld_buf), "%s/usr/lib:%s", self, old_ld);
    } else {
        snprintf(ld_buf, sizeof(ld_buf), "%s/usr/lib", self);
    }
    setenv("LD_LIBRARY_PATH", ld_buf, 1);

    char target[PATH_MAX + 64];
    char **exec_argv = argv;
    if (argc > 1 && strcmp(argv[1], "run") == 0) {
        snprintf(target, sizeof(target), "%s/usr/bin/zulauncher-runner", self);
        exec_argv = argv + 1;
    } else {
        snprintf(target, sizeof(target), "%s/usr/bin/zulauncher-gui", self);
    }
    exec_argv[0] = target;
    execv(target, exec_argv);
    perror("AppRun: execv failed");
    return 127;
}
EOF
gcc -O2 -s -Wl,-z,relro,-z,now "$BUILD_BASE/AppRun.c" -o "$APPDIR/AppRun"
rm -f "$BUILD_BASE/AppRun.c"
chmod 0755 "$APPDIR/AppRun"

RUNTIME_BIN="$(ensure_appimage_runtime)"
mksquashfs "$APPDIR" "$SQUASH" -root-owned -noappend -comp zstd -Xcompression-level 3 -b 256K >/dev/null
cat "$RUNTIME_BIN" "$SQUASH" > "$TMP_APPIMAGE"
chmod 0755 "$TMP_APPIMAGE"
cp "$TMP_APPIMAGE" "$OUT_APPIMAGE"
chmod 0755 "$OUT_APPIMAGE" 2>/dev/null || true
rm -f "$SQUASH"

echo "=== [ZuLauncher Linux] Built AppImage -> $OUT_APPIMAGE ($(du -h "$OUT_APPIMAGE" | awk '{print $1}')) ==="
