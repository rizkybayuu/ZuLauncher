# Changelog

## [0.1] - 2026-12-12

### Added
- Standalone cross-platform **ZuLauncher** (`ZuLauncher.exe`, `ZuLauncher.AppImage`, `ZuLauncher.apk`) ModLoader & Patch Manager built with a uniform Clay GUI across Windows, Linux, and Android.
- **Multi-Edition Validator**: Validates GameHouse/PopCap Vanilla (`v1.0.0.1`), RealArcade, PopCap Direct (`v1.1.0.0` UPX/VC80), Steam (`AppID 3330`), and `main.pak` builds while reporting missing canonical Vanilla assets and probing 1-level parent/child folders.
- **Clean `./` + `extras/` Overlay Architecture**: Separates `extras/mods/<Mod>`, `extras/patch/<Patch>`, and isolated `extras/userdata/<slot>` save profiles (`Mod -> Patch -> Vanilla ./` fallback, with Patch priority on `modules/*.dll` and `<GameExe>`).
- **Non-Destructive Runtime**: NTFS hardlink ephemeral staging on Windows (`extras/.runtime/`) and Native Multi-Layer VFS + ELF64/ARM64 AOT runtime on Linux and Android.
- **Setup & Separate Wizard**: Restores existing Full-Game or Patch-Only *ZuCompleluxe* directories back to clean Vanilla and migrates patch/mod files (including generated extra ball/powerup assets) into `extras/`.
- **Affiliated ZuCompleluxe Installer & Custom Mod/Patch Importer**: Downloads latest *ZuCompleluxe* Full/Lite releases via GitHub/GitLab APIs or local `.zip`/`.exe`/`.apk` archives into isolated staging, plus `.zip` and folder custom mod installation with 1-level parent/child confirmation.
