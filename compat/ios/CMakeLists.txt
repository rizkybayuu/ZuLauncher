cmake_minimum_required(VERSION 3.20)
project(ZuLauncherIOS LANGUAGES C OBJC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(ZC_IOS_DEPS_DIR "" CACHE PATH "Prefix containing static iOS libs (include/ and lib/)")

set(ZL_COMPAT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(ZL_REPO_ROOT   "${CMAKE_CURRENT_SOURCE_DIR}/../..")

set(ZL_IOS_SOURCES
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
    "${ZL_REPO_ROOT}/src/vendored/zc_proc_assets.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_ach_assets.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_core.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_upx.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_site_resolver.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_stages.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_stages_ext.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_pe_verifier.c"
    "${ZL_REPO_ROOT}/src/vendored/zc_x86.c"
    "${ZL_REPO_ROOT}/src/vendored/zl_luxor_synth.c"
    "${ZL_COMPAT_ROOT}/common/zc_vfs.c"
    "${ZL_COMPAT_ROOT}/common/zc_curv.c"
    "${ZL_COMPAT_ROOT}/common/zc_ico_extract.c"
    "${ZL_COMPAT_ROOT}/common/zc_android_image_scaler.c"
    "${ZL_COMPAT_ROOT}/common/zc_android_pe_patcher.c"
    "${ZL_COMPAT_ROOT}/common/zc_clay_gles.c"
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
    "${ZL_COMPAT_ROOT}/linux/zc_font_atlas_ft.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zc_ios_audio.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zl_ios_glview.m"
    "${CMAKE_CURRENT_SOURCE_DIR}/zl_ios_appdelegate.m"
    "${CMAKE_CURRENT_SOURCE_DIR}/main.m"
)

add_executable(ZuLauncher MACOSX_BUNDLE ${ZL_IOS_SOURCES})

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in" "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" @ONLY)

set_target_properties(ZuLauncher PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.rizkybayuu.zulauncher"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    XCODE_ATTRIBUTE_ENABLE_BITCODE "NO"
)

target_include_directories(ZuLauncher PRIVATE
    "${ZL_COMPAT_ROOT}/common/win32_pe_compat"
    "${ZL_COMPAT_ROOT}/common"
    "${ZL_COMPAT_ROOT}/native_runtime"
    "${ZL_COMPAT_ROOT}/android/jni"
    "${ZL_COMPAT_ROOT}/linux"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${ZL_REPO_ROOT}/src/core"
    "${ZL_REPO_ROOT}/src/vendored"
    "${ZL_REPO_ROOT}/third_party/clay"
    "${ZC_IOS_DEPS_DIR}/include"
    "${ZC_IOS_DEPS_DIR}/include/freetype2"
)

target_compile_definitions(ZuLauncher PRIVATE
    ZUCOMPLELUXE_EDITION_LITE=0
    GLES_SILENCE_DEPRECATION=1
)

target_compile_options(ZuLauncher PRIVATE
    -O2 -fno-strict-aliasing
    -Wall -Wextra
    -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable
    -Wno-sign-compare -Wno-missing-field-initializers
    -Wno-deprecated-declarations
    $<$<COMPILE_LANGUAGE:OBJC>:-fobjc-arc>
)

set(ZL_IOS_STATIC_LIBS
    "${ZC_IOS_DEPS_DIR}/lib/libfreetype.a"
    "${ZC_IOS_DEPS_DIR}/lib/libpng.a"
    "${ZC_IOS_DEPS_DIR}/lib/libjpeg.a"
    "${ZC_IOS_DEPS_DIR}/lib/libgif.a"
    z
    m
)
if(EXISTS "${ZC_IOS_DEPS_DIR}/lib/libwebp.a")
    list(APPEND ZL_IOS_STATIC_LIBS "${ZC_IOS_DEPS_DIR}/lib/libwebp.a")
    if(EXISTS "${ZC_IOS_DEPS_DIR}/lib/libwebpdemux.a")
        list(APPEND ZL_IOS_STATIC_LIBS "${ZC_IOS_DEPS_DIR}/lib/libwebpdemux.a")
    endif()
    if(EXISTS "${ZC_IOS_DEPS_DIR}/lib/libsharpyuv.a")
        list(APPEND ZL_IOS_STATIC_LIBS "${ZC_IOS_DEPS_DIR}/lib/libsharpyuv.a")
    endif()
endif()

target_link_libraries(ZuLauncher PRIVATE
    ${ZL_IOS_STATIC_LIBS}
    "-framework UIKit"
    "-framework Foundation"
    "-framework QuartzCore"
    "-framework OpenGLES"
    "-framework AudioToolbox"
    "-framework AVFoundation"
    "-framework CoreGraphics"
    "-weak_framework UniformTypeIdentifiers"
)
