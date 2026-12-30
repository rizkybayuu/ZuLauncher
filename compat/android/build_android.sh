#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMPAT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
REPO_ROOT="$(cd "$COMPAT_DIR/.." && pwd)"
VERSION="v0.2.3"

CROSS_ROOT="${ANDROID_CROSS_ROOT:-/run/media/rizkybayuu_/RizkybySSD/.android-cross}"
NDK_DIR="${ANDROID_NDK_ROOT:-$CROSS_ROOT/ndk/android-ndk-r27c}"
LLVM_BIN="$NDK_DIR/toolchains/llvm/prebuilt/linux-x86_64/bin"
BUILD_TOOLS="${ANDROID_BUILD_TOOLS:-$CROSS_ROOT/build-tools/android-15}"
ANDROID_JAR="${ANDROID_JAR:-$CROSS_ROOT/platforms/android-35/android.jar}"
PREBUILT_ROOT="${ANDROID_PREBUILT_ROOT:-$CROSS_ROOT/prebuilt}"
API_LEVEL=26

if [ -z "${ANDROID_JAVA_HOME:-}" ] && [ -d "$CROSS_ROOT/jdk17/bin" ]; then
    export ANDROID_JAVA_HOME="$CROSS_ROOT/jdk17"
fi
if [ -n "${ANDROID_JAVA_HOME:-}" ] && [ -d "$ANDROID_JAVA_HOME/bin" ]; then
    export JAVA_HOME="$ANDROID_JAVA_HOME"
    export PATH="$JAVA_HOME/bin:$PATH"
fi
export PATH="$BUILD_TOOLS:$LLVM_BIN:$PATH"

for req in "$ANDROID_JAR" "$BUILD_TOOLS/aapt2" "$BUILD_TOOLS/d8" "$BUILD_TOOLS/zipalign" "$BUILD_TOOLS/apksigner" "$LLVM_BIN/aarch64-linux-android26-clang" "$LLVM_BIN/x86_64-linux-android26-clang"; do
    if [ ! -e "$req" ]; then
        echo "ERROR: Required Android toolchain item missing: $req" >&2
        exit 1
    fi
done

WORK_ROOT="${ANDROID_WORK_BASE:-/tmp/zl_android_work}"
DIST_DIR="$REPO_ROOT/builds_${VERSION}"
TOOLS_DIR="$WORK_ROOT/tools"
KEYSTORE="${ANDROID_RELEASE_KEYSTORE:-$CROSS_ROOT/zucompleluxe-release.keystore}"
KEY_ALIAS="${ANDROID_KEY_ALIAS:-zucompleluxe}"
KEY_PASS="${ANDROID_KEY_PASS:-zucompleluxe_rel_2026}"

rm -rf "$WORK_ROOT"
mkdir -p "$TOOLS_DIR" "$DIST_DIR" \
         "$WORK_ROOT/res_out" "$WORK_ROOT/res_src/values" \
         "$WORK_ROOT/res_src/drawable" "$WORK_ROOT/res_src/xml" "$WORK_ROOT/res_src/mipmap-anydpi-v26" \
         "$WORK_ROOT/res_src/mipmap-xxxhdpi-v4" "$WORK_ROOT/gen" \
         "$WORK_ROOT/classes" "$WORK_ROOT/dex" \
         "$WORK_ROOT/apk_stage/assets/fonts"

echo "=== [TOOLS] Compiling host zc_ico_tool ==="
HOST_CC="${HOST_CC:-clang}"
command -v "$HOST_CC" >/dev/null 2>&1 || HOST_CC="cc"
"$HOST_CC" -O2 -Wall -Wextra -DZC_HOST_CLI \
    -I"$COMPAT_DIR/common" \
    "$SCRIPT_DIR/tools/zc_ico_tool.c" \
    "$COMPAT_DIR/common/zc_ico_extract.c" \
    -lz -lm \
    -o "$TOOLS_DIR/zc_ico_tool"

verify_android_so_dir() {
    local SO_DIR="$1"
    local ABI="$2"
    local SYS_LIB="$NDK_DIR/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib"
    local SYS_ABI="aarch64-linux-android"
    if [ "$ABI" = "x86_64" ]; then
        SYS_ABI="x86_64-linux-android"
    fi
    python3 - "$SO_DIR" "$SYS_LIB/$SYS_ABI/$API_LEVEL" <<'PYEOF'
import os, re, subprocess, sys

so_dir, sys_api_dir = sys.argv[1], sys.argv[2]
sys_syms = set()
for lib in ("libc.so", "libm.so", "libdl.so", "liblog.so", "libandroid.so", "libEGL.so", "libGLESv2.so", "libaaudio.so", "libz.so"):
    p = os.path.join(sys_api_dir, lib)
    if os.path.exists(p):
        out = subprocess.check_output(["nm", "-D", "--defined-only", p], text=True, stderr=subprocess.STDOUT)
        for line in out.splitlines():
            pts = line.split()
            if pts:
                sys_syms.add(pts[-1].split("@")[0])

bundled_syms = set()
files = sorted(f for f in os.listdir(so_dir) if f.endswith(".so"))
for fn in files:
    out = subprocess.check_output(["nm", "-D", "--defined-only", os.path.join(so_dir, fn)], text=True, stderr=subprocess.STDOUT)
    for line in out.splitlines():
        pts = line.split()
        if pts:
            bundled_syms.add(pts[-1].split("@")[0])

for fn in files:
    full = os.path.join(so_dir, fn)
    d_out = subprocess.check_output(["readelf", "-W", "-d", full], text=True, stderr=subprocess.STDOUT)
    for line in d_out.splitlines():
        if "(NEEDED)" in line or "(SONAME)" in line:
            m = re.search(r"\[([^\]]+)\]", line)
            if m and not re.match(r"^lib[^/]+\.so$", m.group(1)):
                raise RuntimeError(f"Versioned ELF NEEDED/SONAME {m.group(1)} in {full}")
    l_out = subprocess.check_output(["readelf", "-W", "-l", full], text=True, stderr=subprocess.STDOUT)
    for line in l_out.splitlines():
        if line.strip().startswith("LOAD"):
            align = line.split()[-1]
            if int(align, 16) < 0x4000:
                raise RuntimeError(f"ELF LOAD alignment < 0x4000 ({align}) in {full}")
    if fn != "libc++_shared.so":
        u_out = subprocess.check_output(["nm", "-D", "-u", full], text=True, stderr=subprocess.STDOUT)
        missing = []
        for line in u_out.splitlines():
            pts = line.split()
            if len(pts) >= 2 and pts[0] != "w":
                sym = pts[-1].split("@")[0]
                if sym not in sys_syms and sym not in bundled_syms:
                    missing.append(sym)
        if missing:
            raise RuntimeError(f"Unresolved non-weak symbols in {full}: {missing[:15]}")
print(f"Verified 16KB-aligned clean ELF libs in {so_dir} ({len(files)} libs)")
PYEOF
}

abi_cc() {
    if [ "$1" = "arm64-v8a" ]; then
        echo "$LLVM_BIN/aarch64-linux-android${API_LEVEL}-clang"
    else
        echo "$LLVM_BIN/x86_64-linux-android${API_LEVEL}-clang"
    fi
}

build_launcher_so_for_abi() {
    local ABI="$1"
    local CC
    CC="$(abi_cc "$ABI")"
    local PREBUILT="$PREBUILT_ROOT/$ABI"
    local OBJ_DIR="$WORK_ROOT/obj_launcher_$ABI"
    local STAGE_LIB="$WORK_ROOT/apk_stage/lib/$ABI"
    mkdir -p "$OBJ_DIR" "$STAGE_LIB"

    local C_SOURCES=(
        "$REPO_ROOT/src/core/zl_fs.c"
        "$REPO_ROOT/src/core/zl_zip.c"
        "$REPO_ROOT/src/core/zl_archive.c"
        "$REPO_ROOT/src/core/zl_validator.c"
        "$REPO_ROOT/src/core/zl_extras.c"
        "$REPO_ROOT/src/core/zl_migrator.c"
        "$REPO_ROOT/src/core/zl_mod_installer.c"
        "$REPO_ROOT/src/core/zl_mo3_compress.c"
        "$REPO_ROOT/src/core/zl_zc_installer.c"
        "$REPO_ROOT/src/core/zl_repo_auth.c"
        "$REPO_ROOT/src/core/zl_updater.c"
        "$REPO_ROOT/src/core/zl_featured.c"
        "$REPO_ROOT/src/core/zl_ui_state.c"
        "$COMPAT_DIR/common/zc_vfs.c"
        "$COMPAT_DIR/common/zc_curv.c"
        "$COMPAT_DIR/common/zc_ico_extract.c"
        "$COMPAT_DIR/common/zc_android_image_scaler.c"
        "$COMPAT_DIR/common/zc_android_pe_patcher.c"
        "$COMPAT_DIR/common/zc_clay_gles.c"
        "$REPO_ROOT/src/vendored/zc_proc_assets.c"
        "$REPO_ROOT/src/vendored/zc_ach_assets.c"
        "$REPO_ROOT/src/vendored/zc_pe_core.c"
        "$REPO_ROOT/src/vendored/zc_pe_upx.c"
        "$REPO_ROOT/src/vendored/zc_site_resolver.c"
        "$REPO_ROOT/src/vendored/zc_pe_stages.c"
        "$REPO_ROOT/src/vendored/zc_pe_stages_ext.c"
        "$REPO_ROOT/src/vendored/zc_pe_verifier.c"
        "$REPO_ROOT/src/vendored/zc_x86.c"
        "$REPO_ROOT/src/vendored/zl_luxor_synth.c"
        "$COMPAT_DIR/native_runtime/zc_elf_emit.c"
        "$COMPAT_DIR/native_runtime/zc_arm64_emit.c"
        "$COMPAT_DIR/native_runtime/zc_x86_64_emit.c"
        "$COMPAT_DIR/native_runtime/zc_aot_compiler.c"
        "$SCRIPT_DIR/jni/zl_android_jni.c"
    )
    for src_path in "${C_SOURCES[@]}"; do
        local base_name
        base_name="$(basename "${src_path%.c}")"
        "$CC" -std=c11 -O2 -fPIC -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
            -Wno-unused-variable -Wno-sign-compare -Wno-missing-field-initializers \
            -DZUCOMPLELUXE_EDITION_LITE=0 \
            -I"$COMPAT_DIR/common/win32_pe_compat" \
            -I"$COMPAT_DIR/common" \
            -I"$COMPAT_DIR/native_runtime" \
            -I"$REPO_ROOT/src/core" \
            -I"$REPO_ROOT/src/vendored" \
            -I"$REPO_ROOT/third_party/clay" \
            -I"$PREBUILT/include" \
            -c "$src_path" \
            -o "$OBJ_DIR/$base_name.o"
    done

    "$CC" -shared \
        -Wl,-soname,libzulauncher.so \
        -Wl,-z,max-page-size=16384 \
        -Wl,-z,noexecstack \
        -Wl,--hash-style=gnu \
        -Wl,--no-undefined \
        -s \
        -o "$STAGE_LIB/libzulauncher.so" \
        "$OBJ_DIR/"*.o \
        -L"$PREBUILT/lib" \
        -ljpeg -lpng16 -lgif -lz -landroid -llog -lEGL -lGLESv2 -lm -ldl

    for lib in libjpeg.so libpng16.so libgif.so; do
        cp -L "$PREBUILT/lib/$lib" "$STAGE_LIB/$lib"
    done
}

build_runner_so_for_abi() {
    local ABI="$1"
    local CC
    CC="$(abi_cc "$ABI")"
    local PREBUILT="$PREBUILT_ROOT/$ABI"
    local OBJ_DIR="$WORK_ROOT/obj_runner_$ABI"
    local STAGE_LIB="$WORK_ROOT/apk_stage/lib/$ABI"
    mkdir -p "$OBJ_DIR" "$STAGE_LIB"

    local C_SOURCES=(
        "$COMPAT_DIR/common/zc_vfs.c"
        "$COMPAT_DIR/common/zc_curv.c"
        "$COMPAT_DIR/native_runtime/zc_native_cpu.c"
        "$COMPAT_DIR/native_runtime/zc_elf_emit.c"
        "$COMPAT_DIR/native_runtime/zc_arm64_emit.c"
        "$COMPAT_DIR/native_runtime/zc_x86_64_emit.c"
        "$COMPAT_DIR/native_runtime/zc_aot_compiler.c"
        "$COMPAT_DIR/native_runtime/zc_aot_loader.c"
        "$COMPAT_DIR/native_runtime/zc_arm64_jit.c"
        "$COMPAT_DIR/native_runtime/zc_guest_resolver.c"
        "$COMPAT_DIR/native_runtime/zc_pe_loader_native.c"
        "$COMPAT_DIR/native_runtime/zc_x86_patch_exec.c"
        "$COMPAT_DIR/native_runtime/zc_win32_native.c"
        "$COMPAT_DIR/native_runtime/zc_native_runner.c"
        "$COMPAT_DIR/native_runtime/zc_native_blitter_inject.c"
        "$COMPAT_DIR/native_runtime/zc_native_webp_inject.c"
        "$SCRIPT_DIR/runner/jni/zuma_runner_jni.c"
        "$SCRIPT_DIR/jni/zc_audio_openmpt.c"
    )
    for src_path in "${C_SOURCES[@]}"; do
        local base_name
        base_name="$(basename "${src_path%.c}")"
        "$CC" -std=c11 -O2 -fPIC -fno-strict-aliasing -Wall -Wextra \
            -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable \
            -DZUCOMPLELUXE_EDITION_LITE=0 \
            -I"$COMPAT_DIR/common" \
            -I"$COMPAT_DIR/native_runtime" \
            -I"$REPO_ROOT/src/core" \
            -I"$REPO_ROOT/src/vendored" \
            -I"$SCRIPT_DIR/jni" \
            -I"$PREBUILT/include" \
            -c "$src_path" \
            -o "$OBJ_DIR/$base_name.o"
    done

    "$CC" -shared \
        -Wl,-soname,libzumarunner.so \
        -Wl,-z,max-page-size=16384 \
        -Wl,-z,noexecstack \
        -Wl,--export-dynamic \
        -Wl,--hash-style=gnu \
        -Wl,--no-undefined \
        -s \
        -o "$STAGE_LIB/libzumarunner.so" \
        "$OBJ_DIR/"*.o \
        -L"$PREBUILT/lib" \
        -lwebpdecoder -landroid -llog -lEGL -lGLESv2 -laaudio -lz -lm -ldl -pthread

    for lib in libwebpdecoder.so libjpeg.so libpng16.so libmpg123.so libogg.so libvorbis.so libvorbisfile.so libc++_shared.so libopenmpt.so; do
        cp -L "$PREBUILT/lib/$lib" "$STAGE_LIB/$lib"
    done
}

echo "=== [ZuLauncher Android] Preparing resources & DEX ==="
ICON_PNG="$WORK_ROOT/res_src/mipmap-xxxhdpi-v4/ic_launcher.png"
FG_PNG="$WORK_ROOT/res_src/mipmap-xxxhdpi-v4/ic_launcher_foreground.png"
"$TOOLS_DIR/zc_ico_tool" --ico "$REPO_ROOT/res/app.ico" "$ICON_PNG" 0
"$TOOLS_DIR/zc_ico_tool" --pad-adaptive "$ICON_PNG" "$FG_PNG"
cp "$SCRIPT_DIR/res/drawable/ic_launcher_background.xml" "$WORK_ROOT/res_src/drawable/ic_launcher_background.xml"
cp "$SCRIPT_DIR/res/mipmap-anydpi-v26/ic_launcher.xml" "$WORK_ROOT/res_src/mipmap-anydpi-v26/ic_launcher.xml"
cp "$SCRIPT_DIR/res/xml/game_mode_config.xml" "$WORK_ROOT/res_src/xml/game_mode_config.xml"

cat > "$WORK_ROOT/res_src/values/strings.xml" <<'EOF'
<?xml version="1.0" encoding="utf-8"?>
<resources>
    <string name="app_name">ZuLauncher</string>
</resources>
EOF

aapt2 compile --no-crunch --dir "$WORK_ROOT/res_src" -o "$WORK_ROOT/res_out/res.zip"
aapt2 link \
    -o "$WORK_ROOT/base.apk_" \
    --manifest "$SCRIPT_DIR/AndroidManifest.xml" \
    -I "$ANDROID_JAR" \
    --java "$WORK_ROOT/gen" \
    "$WORK_ROOT/res_out/res.zip"

mapfile -d '' JAVA_FILES < <(find "$SCRIPT_DIR/java" "$WORK_ROOT/gen" -name "*.java" -print0)
javac --release 8 -Xlint:-options -cp "$ANDROID_JAR" -d "$WORK_ROOT/classes" "${JAVA_FILES[@]}"
mapfile -d '' CLASS_FILES < <(find "$WORK_ROOT/classes" -name "*.class" -print0)
d8 --min-api 26 --lib "$ANDROID_JAR" --output "$WORK_ROOT/dex" "${CLASS_FILES[@]}"

echo "=== [ZuLauncher Android] Compiling native SOs (arm64-v8a + x86_64, 16KB aligned) ==="
build_launcher_so_for_abi "arm64-v8a"
build_runner_so_for_abi "arm64-v8a"
verify_android_so_dir "$WORK_ROOT/apk_stage/lib/arm64-v8a" "arm64-v8a"

build_launcher_so_for_abi "x86_64"
build_runner_so_for_abi "x86_64"
verify_android_so_dir "$WORK_ROOT/apk_stage/lib/x86_64" "x86_64"

cp "$REPO_ROOT/res/fonts/"*.ttf "$WORK_ROOT/apk_stage/assets/fonts/"

python3 - "$WORK_ROOT/base.apk_" "$WORK_ROOT/dex/classes.dex" \
          "$WORK_ROOT/apk_stage" "$WORK_ROOT/unaligned.apk" <<'PYEOF'
import os, sys, zipfile
base_apk, dex_path, stage_dir, out_apk = sys.argv[1:5]
with zipfile.ZipFile(base_apk, "r") as zin, zipfile.ZipFile(out_apk, "w", compression=zipfile.ZIP_DEFLATED) as zout:
    for item in zin.infolist():
        if item.filename.startswith("META-INF/"):
            continue
        if item.filename == "resources.arsc" or item.filename.endswith(".png"):
            zi = zipfile.ZipInfo(item.filename)
            zi.compress_type = zipfile.ZIP_STORED
            zout.writestr(zi, zin.read(item.filename))
        else:
            zout.writestr(item, zin.read(item.filename))
    zout.write(dex_path, "classes.dex")
    for dp, _, fns in os.walk(stage_dir):
        for fn in sorted(fns):
            full = os.path.join(dp, fn)
            arc = os.path.relpath(full, stage_dir).replace("\\", "/")
            zout.write(full, arc)
PYEOF

OUT_APK="$DIST_DIR/ZuLauncher.apk"
zipalign -f -p 4 "$WORK_ROOT/unaligned.apk" "$WORK_ROOT/aligned.apk"
apksigner sign \
    --v1-signing-enabled false \
    --v2-signing-enabled true \
    --v3-signing-enabled true \
    --ks "$KEYSTORE" \
    --ks-pass "pass:$KEY_PASS" \
    --ks-key-alias "$KEY_ALIAS" \
    --key-pass "pass:$KEY_PASS" \
    --out "$OUT_APK" \
    "$WORK_ROOT/aligned.apk"

python3 - "$OUT_APK" "$BUILD_TOOLS/aapt2" "$BUILD_TOOLS/apksigner" <<'PYEOF'
import subprocess, sys, zipfile
apk, aapt2, apksigner = sys.argv[1:4]
perms = subprocess.check_output([aapt2, "dump", "permissions", apk], text=True)
assert "android.permission.REQUEST_INSTALL_PACKAGES" not in perms, perms
assert "android.permission.UPDATE_PACKAGES_WITHOUT_USER_ACTION" not in perms, perms
assert "android.permission.INTERNET" in perms
assert "android.permission.MANAGE_EXTERNAL_STORAGE" in perms
sig = subprocess.check_output([apksigner, "verify", "--print-certs", "--verbose", apk], text=True)
assert "Verified using v2 scheme (APK Signature Scheme v2): true" in sig
assert "Verified using v3 scheme (APK Signature Scheme v3): true" in sig
with zipfile.ZipFile(apk, "r") as z:
    names = set(z.namelist())
    for abi in ("arm64-v8a", "x86_64"):
        assert f"lib/{abi}/libzulauncher.so" in names
        assert f"lib/{abi}/libzumarunner.so" in names
print("PASS Unified 1-APK ZuLauncher.apk audit (arm64-v8a + x86_64, 16KB aligned, v2+v3, 0 REQUEST_INSTALL_PACKAGES)")
PYEOF
ls -lh "$OUT_APK"
