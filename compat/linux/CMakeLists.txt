cmake_minimum_required(VERSION 3.16)
project(ZuLauncherLinux LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(ZL_COMPAT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(ZL_REPO_ROOT   "${CMAKE_CURRENT_SOURCE_DIR}/../..")

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

pkg_check_modules(SDL2     REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(GLES2    REQUIRED IMPORTED_TARGET glesv2)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(WEBP     REQUIRED IMPORTED_TARGET libwebp)
pkg_check_modules(JPEG     REQUIRED IMPORTED_TARGET libjpeg)
pkg_check_modules(PNG      REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(ZLIB     REQUIRED IMPORTED_TARGET zlib)

find_path(GIF_INCLUDE_DIR gif_lib.h)
find_library(GIF_LIBRARY NAMES gif libgif)
if(NOT GIF_INCLUDE_DIR OR NOT GIF_LIBRARY)
    message(FATAL_ERROR "giflib development headers/library not found.")
endif()

set(ZL_COMMON_COMPILE_OPTS
    -O2 -fno-strict-aliasing
    -fstack-protector-strong -ffunction-sections -fdata-sections
    -Wall -Wextra
    -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable
    -Wno-sign-compare -Wno-missing-field-initializers
)

set(ZL_COMMON_LINK_OPTS
    -Wl,-z,relro,-z,now -Wl,--gc-sections
)

set(ZL_COMMON_INCLUDE_DIRS
    "${ZL_COMPAT_ROOT}/common/win32_pe_compat"
    "${ZL_COMPAT_ROOT}/common"
    "${ZL_COMPAT_ROOT}/native_runtime"
    "${ZL_COMPAT_ROOT}/android/jni"
    "${ZL_REPO_ROOT}/src/core"
    "${ZL_REPO_ROOT}/src/vendored"
    "${ZL_REPO_ROOT}/third_party/clay"
)

# ---------------------------------------------------------------------------
# Target 1: zulauncher-runner (Static ELF64 AOT + Multi-Layer VFS + SDL2)
# ---------------------------------------------------------------------------
add_executable(zulauncher-runner
    "${ZL_COMPAT_ROOT}/common/zc_vfs.c"
    "${ZL_COMPAT_ROOT}/common/zc_curv.c"
    "${ZL_COMPAT_ROOT}/common/zc_ico_extract.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_native_cpu.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_elf_emit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_arm64_emit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_x86_64_emit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_aot_compiler.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_aot_loader.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_arm64_jit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_guest_resolver.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_pe_loader_native.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_x86_patch_exec.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_win32_native.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_native_runner.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_native_blitter_inject.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_native_webp_inject.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zc_audio_sdl2.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zc_font_atlas_ft.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zuma_linux_checker_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zuma_linux_error_ui.c"
    "${ZL_COMPAT_ROOT}/common/zc_clay_gles.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zuma_linux_runner.c"
)

target_include_directories(zulauncher-runner PRIVATE ${ZL_COMMON_INCLUDE_DIRS})
target_compile_definitions(zulauncher-runner PRIVATE
    _GNU_SOURCE
    ZUCOMPLELUXE_EDITION_LITE=0
)
target_compile_options(zulauncher-runner PRIVATE ${ZL_COMMON_COMPILE_OPTS})
target_link_options(zulauncher-runner PRIVATE ${ZL_COMMON_LINK_OPTS})
target_link_libraries(zulauncher-runner PRIVATE
    PkgConfig::SDL2
    PkgConfig::GLES2
    PkgConfig::FREETYPE
    PkgConfig::WEBP
    PkgConfig::JPEG
    PkgConfig::PNG
    PkgConfig::ZLIB
    Threads::Threads
    dl
    m
)

# ---------------------------------------------------------------------------
# Target 2: zulauncher-gui (Uniform Clay GLES2 Desktop ModLoader GUI)
# ---------------------------------------------------------------------------
add_executable(zulauncher-gui
    "${ZL_REPO_ROOT}/src/core/zl_fs.c"
    "${ZL_REPO_ROOT}/src/core/zl_zip.c"
    "${ZL_REPO_ROOT}/src/core/zl_archive.c"
    "${ZL_REPO_ROOT}/src/core/zl_validator.c"
    "${ZL_REPO_ROOT}/src/core/zl_extras.c"
    "${ZL_REPO_ROOT}/src/core/zl_migrator.c"
    "${ZL_REPO_ROOT}/src/core/zl_mod_installer.c"
    "${ZL_REPO_ROOT}/src/core/zl_mo3_compress.c"
    "${ZL_REPO_ROOT}/src/core/zl_zc_installer.c"
    "${ZL_REPO_ROOT}/src/core/zl_repo_auth.c"
    "${ZL_REPO_ROOT}/src/core/zl_updater.c"
    "${ZL_REPO_ROOT}/src/core/zl_featured.c"
    "${ZL_REPO_ROOT}/src/core/zl_ui_state.c"
    "${ZL_COMPAT_ROOT}/common/zc_vfs.c"
    "${ZL_COMPAT_ROOT}/common/zc_curv.c"
    "${ZL_COMPAT_ROOT}/common/zc_ico_extract.c"
    "${ZL_COMPAT_ROOT}/common/zc_android_image_scaler.c"
    "${ZL_COMPAT_ROOT}/common/zc_android_pe_patcher.c"
    "${ZL_COMPAT_ROOT}/common/zc_clay_gles.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_proc_assets.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_ach_assets.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_core.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_upx.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_site_resolver.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_stages.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_stages_ext.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_verifier.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_x86.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_elf_emit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_arm64_emit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_x86_64_emit.c"
    "${ZL_COMPAT_ROOT}/native_runtime/zc_aot_compiler.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zc_font_atlas_ft.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zl_linux_gui.c"
)

target_include_directories(zulauncher-gui PRIVATE
    ${ZL_COMMON_INCLUDE_DIRS}
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${GIF_INCLUDE_DIR}"
)
target_compile_definitions(zulauncher-gui PRIVATE
    _GNU_SOURCE
    ZUCOMPLELUXE_EDITION_LITE=0
)
target_compile_options(zulauncher-gui PRIVATE ${ZL_COMMON_COMPILE_OPTS})
target_link_options(zulauncher-gui PRIVATE ${ZL_COMMON_LINK_OPTS})
target_link_libraries(zulauncher-gui PRIVATE
    PkgConfig::SDL2
    PkgConfig::GLES2
    PkgConfig::FREETYPE
    PkgConfig::JPEG
    PkgConfig::PNG
    PkgConfig::ZLIB
    "${GIF_LIBRARY}"
    Threads::Threads
    dl
    m
)
