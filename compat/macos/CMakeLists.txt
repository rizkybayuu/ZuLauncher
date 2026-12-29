cmake_minimum_required(VERSION 3.16)
project(ZuLauncherMacOS LANGUAGES C OBJC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(ZC_MACOS_DEPS_DIR "" CACHE PATH "Optional custom deps prefix (include/ and lib/)")
set(ZC_MACOS_MIN_VER "10.9" CACHE STRING "Minimum macOS deployment target (10.9 for x86_64/Universal, 11.0 for arm64)")

set(ZL_COMPAT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(ZL_REPO_ROOT   "${CMAKE_CURRENT_SOURCE_DIR}/../..")

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

pkg_check_modules(SDL2     REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(WEBP     REQUIRED IMPORTED_TARGET libwebp)
pkg_check_modules(JPEG     REQUIRED IMPORTED_TARGET libjpeg)
pkg_check_modules(PNG      REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(ZLIB     REQUIRED IMPORTED_TARGET zlib)

set(ZL_GIF_HINTS_INC /opt/homebrew/include /usr/local/include /opt/local/include)
set(ZL_GIF_HINTS_LIB /opt/homebrew/lib /usr/local/lib /opt/local/lib)
if(ZC_MACOS_DEPS_DIR)
    list(PREPEND ZL_GIF_HINTS_INC "${ZC_MACOS_DEPS_DIR}/include")
    list(PREPEND ZL_GIF_HINTS_LIB "${ZC_MACOS_DEPS_DIR}/lib")
endif()
find_path(GIF_INCLUDE_DIR gif_lib.h HINTS ${ZL_GIF_HINTS_INC})
find_library(GIF_LIBRARY NAMES gif libgif HINTS ${ZL_GIF_HINTS_LIB})
if(NOT GIF_INCLUDE_DIR OR NOT GIF_LIBRARY)
    message(FATAL_ERROR "giflib not found. Install via: brew install giflib or set ZC_MACOS_DEPS_DIR")
endif()

set(ZL_COMMON_COMPILE_OPTS
    -O2 -fno-strict-aliasing
    -Wall -Wextra
    -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable
    -Wno-sign-compare -Wno-missing-field-initializers
    -Wno-deprecated-declarations
    -mmacosx-version-min=${ZC_MACOS_MIN_VER}
)

set(ZL_COMMON_LINK_OPTS
    -Wl,-dead_strip
    -mmacosx-version-min=${ZC_MACOS_MIN_VER}
)

set(ZL_APPLE_FRAMEWORKS
    "-framework Cocoa"
    "-framework OpenGL"
    "-framework CoreAudio"
    "-framework AudioToolbox"
    "-framework Security"
)

set(ZL_COMMON_INCLUDE_DIRS
    "${ZL_COMPAT_ROOT}/common/win32_pe_compat"
    "${ZL_COMPAT_ROOT}/common"
    "${ZL_COMPAT_ROOT}/native_runtime"
    "${ZL_COMPAT_ROOT}/android/jni"
    "${ZL_COMPAT_ROOT}/linux"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${ZL_REPO_ROOT}/src/core"
    "${ZL_REPO_ROOT}/src/vendored"
    "${ZL_REPO_ROOT}/third_party/clay"
)

# ---------------------------------------------------------------------------
# Target 1: zulauncher-runner (Static .zcaot + Multi-Layer VFS + SDL2)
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
    "${ZL_COMPAT_ROOT}/linux/zc_audio_sdl2.c"
    "${ZL_COMPAT_ROOT}/linux/zc_font_atlas_ft.c"
    "${ZL_COMPAT_ROOT}/linux/zuma_linux_checker_ui.c"
    "${ZL_COMPAT_ROOT}/linux/zuma_linux_error_ui.c"
    "${ZL_COMPAT_ROOT}/common/zc_clay_gles.c"
    "${ZL_COMPAT_ROOT}/linux/zuma_linux_runner.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zl_macos_bridge.m"
)

target_include_directories(zulauncher-runner PRIVATE ${ZL_COMMON_INCLUDE_DIRS})
target_compile_definitions(zulauncher-runner PRIVATE ZUCOMPLELUXE_EDITION_LITE=0)
target_compile_options(zulauncher-runner PRIVATE ${ZL_COMMON_COMPILE_OPTS})
target_link_options(zulauncher-runner PRIVATE ${ZL_COMMON_LINK_OPTS})
target_link_libraries(zulauncher-runner PRIVATE
    PkgConfig::SDL2
    PkgConfig::FREETYPE
    PkgConfig::WEBP
    PkgConfig::JPEG
    PkgConfig::PNG
    PkgConfig::ZLIB
    Threads::Threads
    m
    ${ZL_APPLE_FRAMEWORKS}
)

# ---------------------------------------------------------------------------
# Target 2: zulauncher-gui (Uniform Clay OpenGL 2.1 + Cocoa ModLoader GUI)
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
    "${ZL_COMPAT_ROOT}/linux/zc_font_atlas_ft.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zl_macos_bridge.m"
    "${ZL_COMPAT_ROOT}/linux/zl_linux_gui.c"
)

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/zl_macos_bridge.m" PROPERTIES
    COMPILE_FLAGS "-fobjc-arc"
)

target_include_directories(zulauncher-gui PRIVATE ${ZL_COMMON_INCLUDE_DIRS} "${GIF_INCLUDE_DIR}")
target_compile_definitions(zulauncher-gui PRIVATE ZUCOMPLELUXE_EDITION_LITE=0)
target_compile_options(zulauncher-gui PRIVATE ${ZL_COMMON_COMPILE_OPTS})
target_link_options(zulauncher-gui PRIVATE ${ZL_COMMON_LINK_OPTS})
target_link_libraries(zulauncher-gui PRIVATE
    PkgConfig::SDL2
    PkgConfig::FREETYPE
    PkgConfig::JPEG
    PkgConfig::PNG
    PkgConfig::ZLIB
    "${GIF_LIBRARY}"
    Threads::Threads
    m
    ${ZL_APPLE_FRAMEWORKS}
)
