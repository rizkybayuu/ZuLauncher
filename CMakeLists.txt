cmake_minimum_required(VERSION 3.16)
project(ZuLauncher VERSION 0.2 LANGUAGES C RC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "Root CMakeLists.txt builds ZuLauncher.exe for Win32/MinGW32. Use compat/linux/ for Linux.")
endif()

if(MINGW)
    string(APPEND CMAKE_RC_FLAGS " --include-dir=\"${CMAKE_CURRENT_SOURCE_DIR}\"")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(ZuLauncher WIN32
    src/core/zl_fs.c
    src/core/zl_zip.c
    src/core/zl_archive.c
    src/core/zl_validator.c
    src/core/zl_extras.c
    src/core/zl_migrator.c
    src/core/zl_mod_installer.c
    src/core/zl_stage_win.c
    src/core/zl_zc_installer.c
    src/core/zl_repo_auth.c
    src/core/zl_updater.c
    src/core/zl_featured.c
    src/core/zl_ui_state.c
    src/win32/zl_win_http.c
    src/win32/zl_win_inproc_patch.c
    src/win32/zl_win_main.c
    src/vendored/zc_pe_core.c
    src/vendored/zc_pe_upx.c
    src/vendored/zc_site_resolver.c
    src/vendored/zc_pe_stages.c
    src/vendored/zc_pe_stages_ext.c
    src/vendored/zc_pe_verifier.c
    src/vendored/zc_proc_assets.c
    src/vendored/zc_ach_assets.c
    src/vendored/zc_x86.c
    compat/common/zc_android_image_scaler.c
    compat/common/zc_curv.c
    compat/common/zc_ico_extract.c
    res/zulauncher.rc
)

set_target_properties(ZuLauncher PROPERTIES
    OUTPUT_NAME "ZuLauncher"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/builds_v0.2"
)

target_include_directories(ZuLauncher PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/win32"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/vendored"
    "${CMAKE_CURRENT_SOURCE_DIR}/compat/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/compat/android/jni"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/clay"
)

target_compile_definitions(ZuLauncher PRIVATE
    _WIN32_WINNT=0x0501
    WINVER=0x0501
)

target_compile_options(ZuLauncher PRIVATE
    -m32 -O2 -g0
    -ffunction-sections -fdata-sections
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -march=i686 -mno-sse -mno-sse2 -mstackrealign
    -Wall -Wextra
    -Wno-unused-parameter
    -Wno-sign-compare
)

target_link_options(ZuLauncher PRIVATE
    -m32 -static -static-libgcc -mwindows -s
    -Wl,--major-os-version=5,--minor-os-version=1,--major-subsystem-version=5,--minor-subsystem-version=1
    -Wl,--build-id,--nxcompat,--dynamicbase,--gc-sections,--tsaware
)

target_link_libraries(ZuLauncher PRIVATE
    user32
    gdi32
    advapi32
    comctl32
    comdlg32
    ole32
    oleaut32
    uuid
    shell32
    gif
    jpeg
    png16
    z
)

add_custom_command(TARGET ZuLauncher POST_BUILD
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/stamp_pe_checksum.py" "$<TARGET_FILE:ZuLauncher>"
    COMMENT "Stamping PE timestamp and checksum on $<TARGET_FILE_NAME:ZuLauncher>"
    VERBATIM
)
