# Changelog

## [0.2] - 2026-12-25

### Added
- **macOS Native App (`ZuLauncher.app`)**: Full `x86_64` (Intel, `macOS 10.14 Mojave`+) and `arm64` (Apple Silicon, `macOS 11.0 Big Sur`+) / Universal bundle support with Cocoa `NSOpenPanel` pickers, `NSWorkspace` URL opener, dark mode appearance sync, OpenGL 2.1 Compatibility rendering, self-contained `Contents/Frameworks/`, SDL2 + dynamic `libopenmpt` audio, and W^X `.zcaot` runtime (`MAP_JIT` on `arm64`).
- **iOS & iPadOS Native App (`ZuLauncher.ipa` & Simulator)**: Unified single-app UIKit (`safeAreaLayoutGuide`) + OpenGL ES 2.0 (`CAEAGLLayer`) + CoreAudio `AudioQueue` shell for **iOS / iPadOS 13.0–26** (`arm64`) with native `NSURLSession` HTTP transport (cross-host auth header stripping), `UIDocumentPickerViewController` security-scoped bookmarks, in-process patcher, and integrated `ZcNativeRunner` Multi-Layer VFS execution.
- **Cross-Platform Updater & Featured Catalog Support**: Added `ZL_TARGET_OS_MACOS` / `ZL_TARGET_OS_IOS` asset scoring, architecture-aware macOS release matching, macOS `ZuPather.app` detection/validation, and macOS `.app` atomic self-update support.
- **5-Platform Min/Max OS Specification Matrix**: Documented exact minimum/maximum supported OS versions, ABI packaging, and hardware requirements across Windows, Linux, Android, macOS, and iOS/iPadOS.
- **CI/CD Apple Build & Verification**: Added `macos-26` GitHub Actions jobs for `arm64` `ZuLauncher.app` (`otool -L` + `codesign` + CLI smoke checks) and `arm64` `ZuLauncher.ipa` + live iOS Simulator screenshot/crash verification.

## [0.1] - 2026-12-12

### Added
- Standalone cross-platform **ZuLauncher** (`ZuLauncher.exe`, `ZuLauncher.AppImage`, `ZuLauncher.apk`) ModLoader & Patch Manager built with a uniform Clay GUI across Windows, Linux, and Android.
- **Multi-Edition Validator**: Validates GameHouse/PopCap Vanilla (`v1.0.0.1`), RealArcade, PopCap Direct (`v1.1.0.0` UPX/VC80), Steam (`AppID 3330`), and `main.pak` builds while reporting missing canonical Vanilla assets and probing 1-level parent/child folders.
- **Clean `./` + `extras/` Overlay Architecture**: Separates `extras/mods/<Mod>`, `extras/patch/<Patch>`, and isolated `extras/userdata/<slot>` save profiles (`Mod -> Patch -> Vanilla ./` fallback, with Patch priority on `modules/*.dll` and `<GameExe>`).
- **Non-Destructive Runtime**: NTFS hardlink ephemeral staging on Windows (`extras/.runtime/`) and Native Multi-Layer VFS + ELF64/ARM64 AOT runtime on Linux and Android.
- **Setup & Separate Wizard**: Restores existing Full-Game or Patch-Only *ZuCompleluxe* directories back to clean Vanilla and migrates patch/mod files (including generated extra ball/powerup assets) into `extras/`.
- **Affiliated ZuCompleluxe Installer & Custom Mod/Patch Importer**: Downloads latest *ZuCompleluxe* Full/Lite releases via GitHub/GitLab APIs or local `.zip`/`.exe`/`.apk` archives into isolated staging, plus `.zip` and folder custom mod installation with 1-level parent/child confirmation.
