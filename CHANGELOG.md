# Changelog

## [v0.2.3] - 2026-12-30

### Added
- **Android & iOS Synchronous Native Crash Catcher & Error Report UI (`zuma_runner_jni.c`, `zc_win32_native.{h,c}`, `zl_ios_glview.m`)**:
  - Installed ART `libsigchain`-safe `SIGSEGV`/`SIGBUS`/`SIGFPE`/`SIGILL` handlers (`sigaction` + `sigaltstack` + `sigsetjmp`) on both the Android embedded runner emulator thread and worker pthreads, capturing live ARM64 AOT guest registers (`EAX..EDI`, `EIP`, faulting module + RVA), writing `crash.txt`, and displaying the native `showErrorReportDialog` UI across Vanilla, `ZuCompleluxe`, and `ZuLuxer` sessions.
  - Added pure-POSIX synchronous fault capture (`SIGSEGV`/`SIGBUS`/`SIGFPE`/`SIGILL` + `sigaltstack` + `sigsetjmp`) and native `UIAlertController` crash dialog (with Copy Crash Log) on iOS (`zl_ios_glview.m`).
- **Android ADPF Performance Hinting (`zuma_runner_jni.c`)**:
  - Dynamically attaches `APerformanceHintManager` (`libandroid.so`, API 33+, `16.67 ms` target) to the embedded runner emulator thread for big-core scheduling on Android 13-15 devices.
- **Sidecar #24 (`zumapopup.dll`) & `zumaextraadv.dll` Ecosystem Support**:
  - Updated embedded Module & Dependency Checker tables across Android, iOS, Linux, and Windows to exact parity with PC (`24` ZuCompleluxe Full / `20` ZuCompleluxe Lite / `18` ZuLuxer), adding `zumapopup.dll` and `zumaextraadv.dll` and fixing false missing-DLL reports on `ZuLuxer` Android.

### Changed
- **Embedded Native Runtime & AOT Engine (`ZC_AOT_BUNDLE_VERSION = 7`)**:
  - Synchronized full `compat/native_runtime/` ARM64 & x86_64 performance overhaul: PE `.reloc` AOT auto-seeding, `0x53`/`0x52` & `8B 41` prologues, ARM64 `0xF7 /4,/5,/6,/7` (`MUL`/`IMUL`/`DIV`/`IDIV`) and x86_64 `0xF7 /4,/5` emitters, native ARM64 `hook_BgStars_UpdateLoop` (`0x00412201`), `DDImage` acceleration in `MemoryImage::Blt`/`FillRect`/`StretchBlt`/`BltRotated`, ARM64 NEON `pal8` `NormalBlt`/`StretchBlt`/`axis0` `BltRotated` + shadow darkening, native ARM64 NEON `ZWP_CopyOrFlattenToDst` hook, OpenGL ES `.bgr` fragment-shader swizzle with double-buffered framebuffer swap, and `MSVCRT.DLL!strncat`.

### Fixed
- **In-Process `ZuLuxer` Font Synthesis (`src/vendored/zl_luxor_synth.c`)**:
  - Synced `zl_load_deployed_font_src()` so Android/iOS in-process `ZuLuxer` installation synthesizes clean dialog-box header gradient fonts without glyph corruption.
- **Android & iOS Screen Recording, Discord Streaming & Game Mode**:
  - Removed separate `taskAffinity`/`singleTask` on `ZumaRunnerActivity` (preserving `android:process=":runner"` + `singleTop`), moved emulator sleep to `onStop()`/`onStart()`, removed forced refresh-rate mode switching, added `FLAG_KEEP_SCREEN_ON`, EGL swap recovery, 15 Hz idle keep-alive re-present (keeping Vanilla Zuma Deluxe dirty-rect updates visible during streaming/recording), AAudio `AAUDIO_ALLOW_CAPTURE_BY_ALL` + async reopen, Android `appCategory="game"` / `isGame="true"` / `@xml/game_mode_config`, and iOS `AVAudioSession` (`MixWithOthers`) + `GCSupportsGameMode`/`LSSupportsGameMode`.
- **Vanilla Fullscreen Entry, Unblocked Top-Edge Buttons & Back Key**:
  - Entered sensor-landscape fullscreen cleanly when skipping Module Checker for Vanilla `Zuma.exe`; upgraded Android insets (`WindowInsetsController` + `SHORT_EDGES` + fallback padding) and iOS edge deferral; mapped non-gameplay `KEYCODE_BACK` to `VK_ESCAPE`.
- **Touch Controls Parity**:
  - Refined in-game touch input (hover on press, left-click on short release, 420 ms long-press / 2-finger tap right-click without post-long-press double-click spam, full 6-gesture parity on Android & iOS) while keeping ZuLauncher & Checker UIs cleanly on tap + 420 ms long-press right-click.

## [v0.2.2] - 2026-12-29

### Fixed
- Android & cross-platform SAF file/folder pickers and native save export (`ACTION_CREATE_DOCUMENT`, `NSSavePanel`, iOS document export).
- In-process `ZuLuxer` Android/iOS installation support and standalone `ZuLuxer` Luxor folder/`data.mjz` picker.
- Explicit desktop-only notice for `ZuPather` on Android/iOS (requires Windows, Linux, or macOS).
- Lowered Intel `x86_64` macOS minimum deployment target from `10.14` to **`10.9 Mavericks`** (`mach_absolute_time` / `gettimeofday` replacing macOS 10.12 `clock_gettime`; `--minos` flag + `sdl2-compat` classic SDL2 warning).
- Added 2-finger simultaneous tap right-click (`Rename` / `Compress Music (.mo3)` / `Remove`) and uniform soft/physical keyboard input on Android & iOS (`LauncherSurfaceView` + `<UIKeyInput>`).
- Added 2-finger vertical swipe scroll (`WM_MOUSEWHEEL`), hardware `ACTION_SCROLL`, and physical keyboard nav keys across embedded Android/iOS runner; synced `zumaachievement.dll` in Checker.

## [v0.2.1] - 2026-12-29

### Fixed
- **Updater Self-Deletion Fix (`src/core/zl_updater.c`, `src/core/zl_zc_installer.c`)**: Isolated update downloads to `extras/.updater_tmp` so `zl_install_zucompleluxe()` no longer deletes the freshly downloaded archive before installing it.
- **Host-OS Asset Selection (`src/core/zl_updater.c`, `src/core/zl_zc_installer.c`)**: Prioritized the native host OS release archive (`linux*.tar.gz` on Linux, `windows*.zip` on Windows, `macos*.tar.gz` on macOS, `.ipa` on iOS, `android*.zip` on Android) instead of selecting Android ZIPs on desktop.
- **Uniform Software Updates Modal (`src/core/zl_ui_state.c`, `src/core/zl_zc_installer.c`)**: Recorded installed `ZuLuxer` version metadata in `extras/patch/ZuLuxer/.zl_zc_meta.ini`, unified the `ZuLuxer` subtitle format with `ZuCompleluxe` and `ZuPather`, and replaced the mismatched `Releases` button with uniform `Update` / `Install` / `Up to date` buttons.
- **ZuLuxer Branding & `v0.1.1` Fallback Propagation (`compat/linux/`, `compat/android/`, `src/core/zl_zc_installer.c`)**: Propagated `ZL_IS_ZULUXER` detection and `v0.1.1` version fallback across Linux/macOS checker UI, error reporter UI, native runner, Android `ZumaRunnerActivity.java`, and `.zl_zc_meta.ini` (`edition=zuluxer`), plus aligned `docs/mod_and_patch_packaging_guide.md` to the pure-engine `extras/patch/` layout (`imagescustomres/` in Mods).
- **CI/CD Speedup (`.github/workflows/ci.yml`)**: Switched macOS/iOS jobs to `macos-26` (`timeout-minutes: 30`), removed duplicate tag triggers, added `concurrency` cancellation, Homebrew caching, and parallelized Windows/macOS/iOS builds.

## [0.2] - 2026-12-29

### Added
- **Lossless IT215 `.mo3` Music Compressor (`src/core/zl_mo3_compress.{h,c}`, `src/core/zl_mod_installer.c`, `src/core/zl_ui_state.{h,c}`, `compat/linux/zl_linux_gui.c`, `src/win32/zl_win_main.c`)**:
  - Automatically compresses uncompressed Impulse Tracker (`IMPM`) `music/zuma.mo3` files > 2 MB on offline mod installation, and adds a right-click **`Compress Music (.mo3)`** action on installed Mod rows across all 5 platforms. Preserves trailing OpenMPT `STPM`/`XTPM` chunks (including `.APS` pre-amp and `AUTH`) and original `cmwt` for bit-exact PCM parity (`max_diff=0.000000000` verified against `libopenmpt`).
- **Right-Click Context Menu & Dynamic Launch/Quit Button (`src/core/zl_ui_state.{h,c}`, `src/core/zl_fs.{h,c}`, `src/core/zl_extras.{h,c}`, `compat/linux/zl_linux_gui.c`, `src/win32/zl_win_main.c`)**:
  - Replaced inline `Remove` buttons on Mod/Patch/`ZuPather` rows with a floating right-click context menu (`Rename`, `Compress Music (.mo3)` for Mods, `Remove`), backed by `zl_rename_path` / `zl_extras_rename_item` and a dedicated rename modal.
  - Added consistent Diagnostic Console logging for every mod and patch selection/deselection, changed `ZuPather` row click to no longer auto-launch (button-only `Launch`), added context-sensitive action button labels (`Installing...`, `Downloading...`, `Updating...`, `Separating...`, `Launching...`), and turned `Launch Zuma` into a red **`Quit Zuma`** button while the game is running (`SIGTERM` on Linux, `TerminateProcess` on Windows).
- **ZuLuxer Featured Installer & Direct `data.mjz` Selection (`src/core/zl_featured.c`, `src/core/zl_zc_installer.{h,c}`, `src/core/zl_ui_state.{h,c}`, `compat/linux/zl_linux_gui.c`)**:
  - Unlocked Featured `ZuLuxer` (`coming_soon = false`) with `ZL_MODAL_ZULUXER_INSTALL` offering **Online Latest** (with GitLab fallback and host-OS archive extraction) / **Local File...** and **Luxor Folder...** / **data.mjz File...** pickers, live `MJZ0` header validation (`zl_validate_luxor_source`), and isolated staging CLI execution (`--full-game`).
  - Simplified both `ZuCompleluxe` and `ZuLuxer` install modals to automatic single-mode Full-Game installation by removing redundant `Mode`, `Resolution`, and `Ball Spheres` controls.
- **Per-Mod `cached_images/` VFS Isolation (`compat/common/zc_vfs.c`, `src/core/zl_migrator.c`)**:
  - Isolates synthesized `cached_images/` per active mod in `resolve_multi_layer` / `resolve_write_path` and ignores `cached_images/` during root migration/separation.
- **ZuPather Linked-Folder Sync Environment (`compat/linux/zl_linux_gui.c`, `src/win32/zl_win_main.c`)**:
  - Passes `ZULAUNCHER_ROOT`, `ZULAUNCHER_MOD`, and `ZULAUNCHER_PATCH` (from `cfg.selected_mod` / `cfg.selected_patch`) when launching ZuPather so ZuPather auto-syncs with the active mod and patch stack.
- **Sidecar #23 (`zumaextraadv.dll`) Support in Linux Checker UI (`compat/linux/zuma_linux_checker_ui.c`)**:
  - Updated `ZuCompleluxe` module table to `23` modules (adding `zumaextraadv.dll` right after `zumaachievement.dll`) while keeping `ZuLuxer` at `17` modules.
- **Pure-Engine Patch Contract, Delta `resources_extra.xml` Merging & Sidecar #22 (`zumaachievement.dll`) Integration (`src/core/zl_res_merge.h`, `src/core/zl_migrator.{h,c}`, `src/core/zl_stage_win.c`, `src/core/zl_zc_installer.c`, `compat/common/zc_vfs.c`, `src/vendored/zc_ach_assets.{h,c}`, `src/vendored/zc_ach_recipes.h`, `src/tests/test_zl_core.c`)**:
  - Enforces a pure-engine `extras/patch/<Patch>` boundary (`Zuma.exe`, `modules/*.dll`, delta `properties/resources_extra.xml`, and dynamic `properties/layout.xml`), pruning and migrating non-engine visual assets (`images/`, `imagescustomres/`, `overlay.xml`, `transitions.xml`) into `extras/mods/Zuma Compleluxe/` (`zl_prune_patch_non_engine_files`, `zl_sanitize_patch_resources_extra`) so Patch-Only runs adaptively across Vanilla and third-party mods.
  - Dynamically merges Patch + Mod delta `properties/resources_extra.xml` overlays (including `MM_BUTTON` split handling) across Windows ephemeral staging (`zl_stage_win.c`) and Linux/Android/macOS/iOS Multi-Layer VFS (`zc_vfs.c`), integrates Sidecar #22 (`zumaachievement.dll`) staging/migration and vendored C99 pure-retail synthesis parity, and adds unit test coverage (`test_zl_core.c` tests 12-15).
- **ZuLuxer / *Zuma Luxor Enhanced* Root Separation, Required-Patch Locking & Native-Alpha Asset Precedence (`src/core/zl_migrator.c`, `src/core/zl_validator.c`, `src/core/zl_stage_win.c`, `compat/common/zc_vfs.c`, `src/tests/test_zl_core.c`)**:
  - Detects *ZuLuxer* roots via `modules/zumaluxorport.dll`, `images/zumaluxorlogo.png`, and `bak/.zl_deployed_manifest.txt`, separating them cleanly into pure-engine `extras/patch/ZuLuxer` and `extras/mods/Zuma Luxor Enhanced` while preserving Vanilla `properties/resources.xml`.
  - Filters and prunes non-vanilla shadow backups (`is_never_vanilla_bak_rel`, `prune_nonvanilla_bak_files`) before restoring `bak/` so deployed patch fonts/images never leak back into Vanilla root, locks required *ZuLuxer* patches (`zl_mod_requires_zuluxer`), suppresses legacy `.gif`/`.jpg` siblings when active mods supply native-alpha `.png`/`.webp` assets (`purge_legacy_siblings_for_native_alpha` on Windows, `mod_suppresses_legacy_sibling` in POSIX VFS), and adds regression coverage (`test_zl_core.c` test 16).
- **Standard Mod & Patch Packaging Guide (`docs/mod_and_patch_packaging_guide.md`)**:
  - Documented standard `extras/mods/` and `extras/patch/` directory schemas and distribution guidelines.
- **macOS Native App (`ZuLauncher.app`)**: Full `x86_64` (Intel, `macOS 10.14 Mojave`+) and `arm64` (Apple Silicon, `macOS 11.0 Big Sur`+) / Universal bundle support with Cocoa `NSOpenPanel` pickers, `NSWorkspace` URL opener, dark mode appearance sync, OpenGL 2.1 Compatibility rendering, self-contained `Contents/Frameworks/`, SDL2 + dynamic `libopenmpt` audio, and W^X `.zcaot` runtime (`MAP_JIT` on `arm64`).
- **iOS & iPadOS Native App (`ZuLauncher.ipa` & Simulator)**: Unified single-app UIKit (`safeAreaLayoutGuide`) + OpenGL ES 2.0 (`CAEAGLLayer`) + CoreAudio `AudioQueue` shell for **iOS / iPadOS 13.0-26** (`arm64`) with native `NSURLSession` HTTP transport (cross-host auth header stripping), `UIDocumentPickerViewController` security-scoped bookmarks, in-process patcher, and integrated `ZcNativeRunner` Multi-Layer VFS execution.
- **Cross-Platform Updater & Featured Catalog Support**: Added `ZL_TARGET_OS_MACOS` / `ZL_TARGET_OS_IOS` asset scoring, architecture-aware macOS release matching, macOS `ZuPather.app` detection/validation, and macOS `.app` atomic self-update support.
- **5-Platform Min/Max OS Specification Matrix**: Documented exact minimum/maximum supported OS versions, ABI packaging, and hardware requirements across Windows, Linux, Android, macOS, and iOS/iPadOS.
- **CI/CD Apple Build & Verification**: Added `macos-26` GitHub Actions jobs for `arm64` `ZuLauncher.app` (`otool -L` + `codesign` + CLI smoke checks) and `arm64` `ZuLauncher.ipa` + live iOS Simulator screenshot/crash verification.

### Changed
- **Native Runtime Resilience, `COMDLG32.DLL` Save Dialogs & Stack-Safe Vendored Assets (`compat/native_runtime/zc_win32_native.{h,c}`, `compat/linux/zuma_linux_runner.c`, `src/vendored/zc_proc_assets.c`, `src/vendored/zc_ach_assets.c`)**:
  - Added worker-thread `sigaltstack`/`sigsetjmp` fault capture (`zc_win32_native_try_worker_fault`), extended `msvcrt` math shims plus `MSVCRT.DLL!strncat`, implemented native Linux `COMDLG32.DLL!GetSaveFileNameA` (`kdialog`/`zenity`) for Trophy Card JPEG export, heap-allocated procedural synthesis buffers, updated vendored `zc_ach_assets.c` with bit-exact Hover alpha and anchored grass on Click, and clarified SignPath Foundation status as planned / pending re-application.

### Fixed
- **Separate `ZuLuxer` (17 Modules) vs `ZuCompleluxe` (22 Modules) Linux Checker UI (`compat/linux/zuma_linux_checker_ui.c`)**:
  - Added `zumaluxorport.dll` detection inside `check_and_load_modules()` so `ZuLuxer` displays its exact 17-module table (`zumaluxorport.dll`, `zumaextraadv.dll`, `"7-Color Luxor Ball Pipeline Engine"`) and `ZuLuxer` title/banner instead of `ZuCompleluxe`'s 22-module table.
- **`Separate` Root Cleanup of Standalone Port `.AppImage` Wrappers (`src/core/zl_migrator.c`)**:
  - Added `Zuma Luxor Enhanced.AppImage`, `Zuma Compleluxe.AppImage`, `Zuma Compleluxe Lite.AppImage`, and `Zuma Deluxe.AppImage` to `to_delete_from_root` during root separation (uniformly matching `extras/patch/` + `extras/.aot_cache/` without touching `ZuLauncher.AppImage` or installer AppImages).
- **Pure-Delta `baDotz_extra.gif`, `save_png` Guard & Dual `imagescustomres/` Ach UI Scaling (`compat/common/zc_android_image_scaler.c`)**:
  - Emits pure-delta 6-dot `baDotz_extra.gif` (`90x15`) without duplicating vanilla `baDotz.gif`, guards procedural `.png` writes from overwriting handcrafted `.jpg`/`.webp` trophy sheets, and scales Achievement UI assets into `imagescustomres/`.
- **Patch-Only vs Full-Game Root Separation & Vanilla `levels/levels.xml` Preservation (`src/core/zl_migrator.c`, `src/core/zl_validator.c`)**:
  - Fixed **Separate into `extras/`** removing vanilla `levels/levels.xml` on Patch-Only installations by verifying *ZuCompleluxe* markers (`levels_xml_has_zc_markers`) before migrating `levels.xml` to a Full-Game mod, generating dynamic patch `layout.xml`, and invalidating stale AOT caches.

## [0.1] - 2026-12-12

### Added
- Standalone cross-platform **ZuLauncher** (`ZuLauncher.exe`, `ZuLauncher.AppImage`, `ZuLauncher.apk`) ModLoader & Patch Manager built with a uniform Clay GUI across Windows, Linux, and Android.
- **Multi-Edition Validator**: Validates GameHouse/PopCap Vanilla (`v1.0.0.1`), RealArcade, PopCap Direct (`v1.1.0.0` UPX/VC80), Steam (`AppID 3330`), and `main.pak` builds while reporting missing canonical Vanilla assets and probing 1-level parent/child folders.
- **Clean `./` + `extras/` Overlay Architecture**: Separates `extras/mods/<Mod>`, `extras/patch/<Patch>`, and isolated `extras/userdata/<slot>` save profiles (`Mod -> Patch -> Vanilla ./` fallback, with Patch priority on `modules/*.dll` and `<GameExe>`).
- **Non-Destructive Runtime**: NTFS hardlink ephemeral staging on Windows (`extras/.runtime/`) and Native Multi-Layer VFS + ELF64/ARM64 AOT runtime on Linux and Android.
- **Setup & Separate Wizard**: Restores existing Full-Game or Patch-Only *ZuCompleluxe* directories back to clean Vanilla and migrates patch/mod files (including generated extra ball/powerup assets) into `extras/`.
- **Affiliated ZuCompleluxe Installer & Custom Mod/Patch Importer**: Downloads latest *ZuCompleluxe* Full/Lite releases via GitHub/GitLab APIs or local `.zip`/`.exe`/`.apk` archives into isolated staging, plus `.zip` and folder custom mod installation with 1-level parent/child confirmation.
