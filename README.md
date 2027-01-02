# ZuLauncher (v0.2.3)

> **Version:** 0.2.3  
> **Target Game:** *Zuma Deluxe* v1.0.0.1 (GameHouse / PopCap / RealArcade / Steam / UPX PE Builds)  
> **Architecture:** Pure C11 Multi-Platform ModLoader, Overlay Manager & Embedded Native AOT Runner (`ZC_AOT_BUNDLE_VERSION = 7`)  
> **Developer:** [Rizky Bayuu](https://github.com/rizkybayuu)  
> **Repositories:** [GitHub](https://github.com/rizkybayuu/ZuLauncher) | [GitLab](https://gitlab.com/rizkybayuu/ZuLauncher)  
> **Community Discord:** [discord.gg/8cgTdExQUJ](https://discord.gg/8cgTdExQUJ)  
> **Changelog:** [CHANGELOG.md](CHANGELOG.md)  
> **Security & Signing Policy:** [SECURITY.md](SECURITY.md)  
> **License:** [LICENSE.md](LICENSE.md) (GNU GPLv3)

**ZuLauncher** is a cross-platform *Zuma Deluxe* modloader, patch manager, and native runtime launcher for **Windows (XP SP3+, x86/x64)**, **Linux (`x86_64` AppImage)**, **Android (`8.0+`, Unified `arm64-v8a` + `x86_64` APK)**, **macOS (`10.9+` Intel / `11.0+` Apple Silicon, `.app`)**, and **iOS / iPadOS (`13.0+`, `arm64` `.ipa`)**.

ZuLauncher keeps your root *Zuma Deluxe* installation (`./`) 100% clean Vanilla while isolating all mods, engine patches (`ZuCompleluxe`, `ZuLuxer`, custom patches), desktop tooling (`ZuPather`), and per-profile save data inside `extras/`.

> **No Proprietary Assets Distributed:** Neither this repository nor its release artifacts contain PopCap or MumboJumbo executables, `.pak` archives, `data.mjz` files, or commercial audio assets. Supply your own legally owned copy of *Zuma Deluxe* (and *Luxor* `data.mjz` if installing `ZuLuxer`).

---

## Supported Operating Systems & Minimum / Maximum Specifications

| Platform | Minimum Supported OS | Maximum / Latest Tested OS | CPU / ABI & Binary Packaging | Runtime Engine & Key Requirements |
| :--- | :--- | :--- | :--- | :--- |
| **Windows** | **Windows XP SP3** (`NT 5.1`, 32-bit & 64-bit) | **Windows 11 (`24H2`/`25H2` -- no hard upper cap)**; `x64` via WoW64 & `ARM64` via Prism | **32-bit `x86` (`i686`)** (`ZuLauncher.exe`; `PE Subsystem 5.1`, `-mno-sse -mno-sse2 -mstackrealign`, `-static`) | Ephemeral NTFS hardlink staging (`extras/.runtime/`), copy fallback on FAT32/exFAT, on-demand `asInvoker` manifest, zero Registry writes. |
| **Linux** | **`x86_64` glibc `>= 2.31` / CI Ubuntu 24.04 (`glibc 2.39`), Kernel `>= 4.15`**, OpenGL 2.1 / GLES 2.0 | **Latest rolling & LTS `x86_64` distros** (Void `glibc 2.41`, Arch, Fedora 41+, Ubuntu 24.04/25.04+, Debian 12/13, SteamOS -- no hard upper cap) | **`x86_64`** (`ZuLauncher.AppImage` Type-2 / `ZuLauncher-v0.2.3-linux-x86_64-64bit.tar.gz`) | In-process Multi-Layer VFS (`zc_vfs`) + Native ELF64 AOT runner (`zulauncher-runner`), SDL2 + OpenMPT audio, Clay UI (`Atkinson Hyperlegible` + `JetBrains Mono`). |
| **Android** | **Android 8.0 Oreo (`API 26`, `minSdkVersion 26`)** *(32-bit & Android `<= 7.1` unsupported)* | **Android 16 (`API 36` & newer -- no hard upper cap)**; `targetSdkVersion 34`, `compileSdk 35`, `16 KB` ELF page-aligned | Unified Single-APK Multi-ABI **`arm64-v8a` + `x86_64`** (`ZuLauncher.apk`) | In-process Multi-Layer VFS + Native ARM64/x86_64 AOT runner + OpenGL ES 2.0 + OpenMPT/AAudio (`0 REQUEST_INSTALL_PACKAGES`), ADPF `APerformanceHintManager` (API 33+), Game Mode (`@xml/game_mode_config`), `MANAGE_EXTERNAL_STORAGE`. |
| **macOS** | **Intel `x86_64`:** **OS X 10.9 Mavericks** (`10.14.6` live-verified)<br>**Apple Silicon `arm64`:** **macOS 11.0 Big Sur** | **macOS 15 Sequoia / macOS 26 Tahoe (latest -- no hard upper cap while OpenGL 2.1 is present)**; `14.8.9 Sonoma` Intel & `26` Apple Silicon verified | **`x86_64`**, **`arm64`**, or **Universal (`arm64;x86_64`)** `.app` / `ZuLauncher-v0.2.3-macos-<arch>-64bit.tar.gz` | Native Cocoa bridge (`NSOpenPanel`, `NSWorkspace`, dark mode) + SDL2 / OpenGL 2.1 + `.zcaot` (`MAP_JIT` on `arm64`) + SDL2/OpenMPT audio; self-contained `Contents/Frameworks/`. |
| **iOS & iPadOS** | **iOS / iPadOS 13.0** (`MinimumOSVersion 13.0`) | **iOS / iPadOS 18 / 26 (latest -- no hard upper cap)**; verified on `arm64` Xcode/iOS Simulator | **`arm64`** unsigned/sideloadable `.ipa` (`ZuLauncher-v0.2.3-ios-arm64-64bit.ipa`; AltStore / SideStore / Sideloadly / TrollStore / Xcode) | Unified UIKit (`safeAreaLayoutGuide`) / OpenGL ES 2.0 (`CAEAGLLayer`) / CoreAudio `AudioQueue` (`MixWithOthers`) / Game Mode (`GCSupportsGameMode`/`LSSupportsGameMode`) / `UIDocumentPickerViewController` bookmarks. |

> **Hardware Guidance:** Minimum ~512 MB RAM (desktop) / 2 GB RAM (Android/iOS). Recommended 2+ CPU cores and hardware OpenGL 2.1 / GLES 2.0 GPU for smooth `1200x675` animated WebP & 33 Affinity blend modes.

---

## Key Features

- **Clean Vanilla Root (`./`) & `extras/` Isolation**:
  - `./` stays pure retail *Zuma Deluxe* Vanilla alongside `ZuLauncher` and `extras/`.
  - `extras/mods/<ModName>/`: Content, visual, audio, and level mods (e.g., *Zuma Compleluxe*, *Zuma Luxor Enhanced*, *Zuma Glitched Remake*, custom mods).
  - `extras/patch/<PatchName>/`: Pure engine layer (`Zuma.exe` / `popcapgame1.exe`, `modules/*.dll`, `properties/zucomplexconf.ini`, `properties/layout.xml`, `properties/resources_extra.xml`).
  - `extras/userdata/<slot>/`: Isolated per-Mod/Patch save data (or shared `./userdata/` via UI toggle).
- **Non-Destructive Multi-Layer Runtime Overlay**:
  - **Windows**: Ephemeral NTFS hardlink staging inside `extras/.runtime/` (`CreateHardLinkA`, zero extra disk duplication, copy fallback on FAT32/exFAT) with post-exit save sync and clean teardown.
  - **Linux, macOS, Android & iOS**: In-process Multi-Layer VFS (`zc_vfs`) routing reads with precedence `Patch (modules/exe/config) -> Mod -> Patch (assets) -> Vanilla ./`, plus embedded native runtime (`ZC_AOT_BUNDLE_VERSION = 7`, ARM64 NEON blitting, OpenGL ES `.bgr` shader swizzle, double-buffered swap, ADPF API 33+ hints, and `MSVCRT.DLL!strncat`).
- **Multi-Edition Retail Validation & Missing Asset Detection**:
  - Validates **GameHouse / PopCap Vanilla (`v1.0.0.1`)**, **RealArcade**, **PopCap Direct (`v1.1.0.0` UPX/VC80)**, **Steam (`AppID 3330` / `popcapgame1.exe`)**, and `main.pak` (`XOR 0xF7`) distributions.
- **Separate Existing Patched Folders (`Separate into extras/`)**:
  - Automatically detects already-patched *ZuCompleluxe* (Full-Game or Patch-Only) folders, restores `./` cleanly to Vanilla from `bak/`, and splits files into `extras/patch/<Patch>/` and `extras/mods/<Mod>/`.
- **Built-In Wizards (No External Tools Needed)**:
  - **ZuCompleluxe Wizard**: Downloads *ZuCompleluxe* (Full or Lite, Patch-Only or Full-Game) from GitHub/GitLab Releases or opens a local `.zip` / `.exe` / `.apk`, runs in isolated `extras/.installer_tmp/stage/`, and splits output into `extras/`.
  - **ZuLuxer Wizard**: Downloads or uses local *ZuLuxer* packages and synthesizes *Zuma Luxor Enhanced* directly using your own `data.mjz` (including in-process Android/iOS installation and clean font synthesis).
  - **ZuPather Wizard** *(Desktop Only: Windows / Linux / macOS)*: Downloads and launches *ZuPather* path & layout editor; Android/iOS display an explicit desktop-only notice.
- **Broad Archive Format Support (`src/core/zl_archive.c`)**:
  - **Desktop**: `.zip`, `.tar`, `.tar.gz` / `.tgz`, `.tar.bz2` / `.tbz2`, `.tar.xz` / `.txz`, `.tar.zst` / `.tzst`, `.rar`, and `.7z` (via built-in extractors, Windows 11 `bsdtar`, WinRAR/UnRAR, or 7-Zip / system `tar`).
  - **Android & iOS**: Built-in extraction for `.zip`, `.tar`, `.tar.gz`, and `.tgz`.
  - Includes 1-level parent/child directory probing when installing custom mod or patch archives/folders.
- **Lossless `.mo3` / IT215 Music Compressor (`src/core/zl_mo3_compress.c`)**:
  - Right-click any mod or patch (`Compress Music (.mo3)`) to losslessly compress uncompressed Impulse Tracker (`.it` / `IMPM`-named `.mo3`) music files in-place atomically to shrink load times and disk footprint.
- **Ecosystem-Exact Module & Dependency Checker**:
  - Synchronized across Windows, Linux, macOS, Android, and iOS to exact PC module parity: **`24` modules** for `ZuCompleluxe` Full, **`20` active modules** for `ZuCompleluxe Lite`, and **`18` modules** for `ZuLuxer` (including `zumaextraadv.dll` and `zumapopup.dll`).
- **Native Crash Catcher, Streaming Parity & Game Mode**:
  - Android (`libsigchain`-safe `SIGSEGV`/`SIGBUS`/`SIGFPE`/`SIGILL` + `sigaltstack` + `sigsetjmp` -> `crash.txt` + `showErrorReportDialog`) and iOS (`UIAlertController` with Copy Crash Log).
  - Smooth screen recording & Discord streaming support (no `singleTask` hijack, `onStop`/`onStart` sleep lifecycle, `FLAG_KEEP_SCREEN_ON`, EGL swap recovery, 15 Hz idle keep-alive re-present for Vanilla dirty-rect frames, `AAUDIO_ALLOW_CAPTURE_BY_ALL`, iOS `AVAudioSession` `MixWithOthers`), plus Android Game Mode and iOS Game Mode flags.
- **Uniform Clay GUI & DevTester Support**:
  - Shared Clay UI (`Atkinson Hyperlegible` + `JetBrains Mono`), Dark/Light theme switching, pinned Vanilla card, dual scrollable Mod / Patch panes, and virtual `DevTester` support (`zumatest.log`).

---

## Directory Isolation Structure (`./` + `extras/`)

```text
Zuma Deluxe/
├── Zuma.exe                     # Untouched retail vanilla executable (or popcapgame1.exe)
├── bass.dll / main.pak / ...    # Untouched retail vanilla files
├── ZuLauncher.exe / .AppImage   # ZuLauncher binary (optional to place in root)
└── extras/
    ├── .runtime/                # Ephemeral Windows hardlink staging (cleared on exit)
    ├── .installer_tmp/          # Temporary wizard staging directory
    ├── catalog.json             # Local registry of installed mods & patches
    ├── mods/
    │   └── <ModName>/           # Content mods (images/, imagescustomres/, levels/, fonts/, music/, sounds/)
    ├── patch/
    │   └── <PatchName>/         # Engine patches (Zuma.exe, modules/*.dll, properties/zucomplexconf.ini, layout.xml)
    └── userdata/
        └── <slot>/              # Isolated per-Mod/Patch save profiles
```

See [docs/mod_and_patch_packaging_guide.md](docs/mod_and_patch_packaging_guide.md) for full `partner.xml`, layer precedence, auto-detection, and `extras/catalog.json` specifications.

---

## Installation & Setup Instructions (All 5 Operating Systems)

Download the latest release for your OS from [GitHub Releases](https://github.com/rizkybayuu/ZuLauncher/releases) or [GitLab Releases](https://gitlab.com/rizkybayuu/ZuLauncher/-/releases).

### 1. Windows (`Windows XP SP3+`, `x86` / `x64` / `ARM64` Prism)
1. Download and extract **`ZuLauncher-v0.2.3-windows-x86-32bit.zip`**.
2. Place `ZuLauncher.exe` inside your clean *Zuma Deluxe* folder (alongside `Zuma.exe`), or run it from any folder and click **Browse...** to select your game folder.
3. Run **`ZuLauncher.exe`**. It runs as standard user (`asInvoker`); Windows UAC is only requested on demand when modifying protected paths like `C:\Program Files (x86)\...`.

### 2. Linux (`x86_64` AppImage)
1. Download and extract the tarball (or grab the AppImage directly):
   ```bash
   tar -xzf ZuLauncher-v0.2.3-linux-x86_64-64bit.tar.gz
   chmod +x ZuLauncher.AppImage
   ./ZuLauncher.AppImage
   ```
2. Select your retail *Zuma Deluxe* Windows folder via **Browse...** (or place `ZuLauncher.AppImage` directly inside that folder).
3. Ensure OpenGL 2.1 / GLES 2.0 drivers are installed (no Wine or Box64 needed).

### 3. Android (`Android 8.0+ / API 26+`, Unified `arm64-v8a` + `x86_64`)
1. Copy your retail *Zuma Deluxe* desktop folder (containing `Zuma.exe` and game assets) onto device storage (for example `/sdcard/Games/Zuma Deluxe`).
2. Extract **`ZuLauncher-v0.2.3-android-arm64-v8a_x86_64-64bit.zip`** and install **`ZuLauncher.apk`** (single Multi-ABI APK, `16 KB` page-aligned, no separate Runner APK needed).
3. Open **ZuLauncher**, grant **All Files Access** (`MANAGE_EXTERNAL_STORAGE`) when prompted, and select your *Zuma Deluxe* folder.
4. For `ZuLuxer`, also keep your legal *Luxor* `data.mjz` accessible in storage so the in-app wizard can select it.

### 4. macOS (`OS X 10.9+` Intel / `macOS 11.0+` Apple Silicon)
1. Download **`ZuLauncher-v0.2.3-macos-<arch>-64bit.tar.gz`** (`arm64`, `x86_64`, or `universal`) and extract it:
   ```bash
   tar -xzf ZuLauncher-v0.2.3-macos-arm64-64bit.tar.gz
   ```
2. Move `ZuLauncher.app` into `/Applications` (or your preferred folder).
3. Because the bundle is ad-hoc signed (not Apple Developer ID notarized), clear quarantine on first launch if downloaded via a browser:
   ```bash
   xattr -dr com.apple.quarantine ZuLauncher.app
   ```
4. Launch `ZuLauncher.app` and select your retail *Zuma Deluxe* folder via the native `NSOpenPanel` picker. See [compat/macos/README.md](compat/macos/README.md) for details.

### 5. iOS & iPadOS (`13.0+`, `arm64` `.ipa`)
1. Download **`ZuLauncher-v0.2.3-ios-arm64-64bit.ipa`**.
2. Sideload and sign the `.ipa` using **AltStore**, **SideStore**, **Sideloadly**, **TrollStore**, or **Xcode** with your Apple ID / developer certificate.
3. Copy your retail *Zuma Deluxe* folder into the Files app (On My iPhone/iPad) and open **ZuLauncher** to grant bookmark access via `UIDocumentPickerViewController`.
4. See [compat/ios/README.md](compat/ios/README.md) for sideloading and JIT notes.

---

## Quick-Start Usage Guide

1. **Select Your Game Folder**: Open ZuLauncher and verify the root *Zuma Deluxe* folder displays a valid retail detection badge.
2. **Existing Patched Folder? Click `Separate into extras/`**: If ZuLauncher detects an already-patched *ZuCompleluxe* installation in `./`, click **`Separate into extras/`** to cleanly restore Vanilla `./` from `bak/` and split assets/engine into `extras/mods/` and `extras/patch/`.
3. **Install Official / Partnered Packages via Wizards**:
   - Open the **ZuCompleluxe** wizard to install Full (`24` DLLs) or Lite (`20` DLLs), **Full-Game** or **Patch-Only**.
   - Open the **ZuLuxer** wizard to build *Zuma Luxor Enhanced* (`18` DLLs) from your *Luxor* `data.mjz`.
   - On desktop (Windows/Linux/macOS), open **ZuPather** to edit curves, layouts, and custom levels.
4. **Install Custom Mods or Patches**: Click **Install Mod / Patch** and choose an archive (`.zip`, `.tar.*`, `.rar`, `.7z` on desktop; `.zip`, `.tar`, `.tar.gz`, `.tgz` on mobile) or extracted folder. If the root sits one directory up or down, confirm the 1-level probe prompt.
5. **Manage Installed Entries**: Right-click (or long-press `420 ms` / 2-finger tap on mobile) any card to **Rename**, **Compress Music (.mo3)**, or **Remove**.
6. **Toggle Isolated vs Shared Saves**: Switch between per-Mod/Patch `extras/userdata/<slot>/` and shared `./userdata/` directly from the launcher controls.
7. **Select & Launch**: Click your Vanilla card or select a **Mod** + **Patch** combination and press **Play**.

> **Partnered Zuma Mods:** Custom mod authors can integrate directly with ZuLauncher's Featured/Partnered installer and clean `extras/` isolation using `partner.xml`. Read the [Mod & Patch Packaging Guide](docs/mod_and_patch_packaging_guide.md) or join our [Discord community](https://discord.gg/8cgTdExQUJ) to register a partnered mod.

---

## Controls & Input Reference

### Desktop (Windows / Linux / macOS)
- **Launcher UI**: Left-click to select/launch, **right-click** on a mod/patch card for context actions (`Rename`, `Compress Music (.mo3)`, `Remove`), mouse wheel to scroll panes.
- **In-Game**: Standard *Zuma Deluxe* mouse/keyboard controls plus `F11` / `Alt+Enter` fullscreen toggle (when supported by `zumadisplay.dll`).

### Mobile (Android & iOS)
- **ZuLauncher & Module Checker UI**:
  - **Single tap**: Select / click button (hover on press, click on short release).
  - **Long-press (`420 ms`)** or **2-finger tap**: Right-click context menu (`Rename`, `Compress Music (.mo3)`, `Remove`).
  - **Scroll**: Touch drag / 2-finger vertical scroll.
  - **Text Input**: Soft keyboard + hardware keyboard support.
- **In-Game Engine (6-Gesture Parity)**:
  - **1-finger tap**: Left-click / shoot (hover on press, left-click on short release).
  - **1-finger long-press (`420 ms`)** or **2-finger tap**: Right-click / swap ball color (without post-release double-click spam).
  - **2-finger long-press**: Middle-click (e.g., `DevTester` instant win).
  - **Double-tap + drag**: Left-button drag (movable dialogs).
  - **2-finger swipe**: Scroll (`WM_MOUSEWHEEL`).
  - **Hardware OTG Mouse & Keyboard**: Plug-and-play custom ARGB cursors, wheel, and physical nav keys (`KEYCODE_BACK` maps to `VK_ESCAPE` outside active gameplay).

---

## Building from Source

### Windows (`x86`, MinGW32 / CMake)
```bash
cmake -B build_win32 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw32.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build_win32 --parallel
```

### Linux (`x86_64` AppImage)
```bash
bash compat/linux/build_linux.sh
```

### macOS (`arm64` / `x86_64` / `universal`)
```bash
bash compat/macos/build_macos.sh --arm64
bash compat/macos/build_macos.sh --x86_64 --minos 10.9
bash compat/macos/build_macos.sh --universal
```

### iOS & iPadOS (`arm64`)
```bash
bash compat/ios/build_ios.sh --device
bash compat/ios/build_ios.sh --sim
```

### Android (`arm64-v8a` + `x86_64` Unified APK)
```bash
bash compat/android/build_android.sh
```

---

## Code Signing Policy & GPG Verification

Windows Authenticode signing via [SignPath Foundation](https://signpath.org/) (powered by [SignPath.io](https://about.signpath.io/)) is **planned / pending re-application and is NOT yet active**. Current releases are verified with **`SHA256SUMS.txt`**, **GPG2 detached signatures (`.asc` + release asset `KEYS.asc`)**, **Sigstore `cosign`** (Linux), **APK v2+v3** (Android), **ad-hoc `codesign`** (macOS), and **unsigned `.ipa`** (iOS). Full details: [SECURITY.md](SECURITY.md).

- **GPG Signing Key Fingerprint:** `6CC86944895CFB3EFF3BE21553A09B141189CCAA`
- **Verify Release Checksums & Signature:**
  ```bash
  gpg --import KEYS.asc
  sha256sum -c SHA256SUMS.txt
  gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt
  ```

| Platform | Artifact / Package ID | Signature Authority & Scheme | Verification |
| :--- | :--- | :--- | :--- |
| **Windows** (`x86`, WinXP SP3+) | `ZuLauncher.exe` | **SHA-256 + GPG2 (`.asc`)** *[Active]*; **SignPath Foundation** HSM Authenticode *[Planned / Pending Re-Application]* | `sha256sum -c SHA256SUMS.txt`<br>`gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt` |
| **Linux** (`x86_64`) | `ZuLauncher.AppImage`, `SHA256SUMS.txt` | **SHA-256**, **GPG2** (`.asc`), keyless **Sigstore `cosign`** (`.sigstore.json`) | `cosign verify-blob --bundle ZuLauncher.AppImage.sigstore.json --certificate-oidc-issuer https://gitlab.com --certificate-identity-regexp "^https://gitlab\.com/rizkybayuu/ZuLauncher//" ZuLauncher.AppImage` |
| **Android** (`arm64-v8a` + `x86_64`) | `ZuLauncher.apk` (`com.rizkybayuu.zulauncher`) | **APK Signature Scheme v2 + v3** (`v1` JAR disabled) | **Signer DN:** `CN=Rizky Bayuu, OU=ZuCompleluxe, O=ZuCompleluxe, C=ID`<br>**SHA-256:** `2B:00:87:AF:6A:84:59:F2:CE:94:DB:34:8B:87:3E:05:BA:10:B5:E6:AE:AD:B2:CB:5F:A9:57:D3:61:85:41:73`<br>`apksigner verify --print-certs ZuLauncher.apk` |
| **macOS** (`arm64` / `x86_64`) | `ZuLauncher.app` (`com.rizkybayuu.zulauncher`) | Ad-hoc / self-signed (`Entitlements.plist`) + **SHA-256 / GPG2 (`.asc`)** | `codesign --verify --deep --strict ZuLauncher.app` |
| **iOS & iPadOS** (`arm64`) | `ZuLauncher-v0.2.3-ios-arm64-64bit.ipa` | Unsigned sideloadable `.ipa` + **SHA-256 / GPG2 (`.asc`)** | `unzip -l ZuLauncher-v0.2.3-ios-arm64-64bit.ipa` |

---

## Troubleshooting & FAQ

- **Game folder rejected as invalid or missing files**: Confirm `./` contains a legal retail `Zuma.exe` (or `popcapgame1.exe` for Steam) plus its companion data (`main.pak` or unpacked `levels/` / `images/` / `properties/`).
- **Archive fails to extract (`.rar` / `.7z`)**: On Windows, install **7-Zip** or **WinRAR** (or use Windows 11 23H2+ built-in `tar.exe`). On Android/iOS, repackage custom mods as `.zip`, `.tar`, `.tar.gz`, or `.tgz`.
- **macOS says app is damaged or cannot be opened**: Run `xattr -dr com.apple.quarantine ZuLauncher.app` in Terminal after extraction (expected for ad-hoc signed builds).
- **Android cannot see `/sdcard/Games/...`**: Grant **All Files Access** (`MANAGE_EXTERNAL_STORAGE`) inside Android Settings -> Apps -> ZuLauncher.
- **Screen recording or Discord stream freezes**: Update to `v0.2.3+`, which enables 15 Hz idle keep-alive re-present (fixing Vanilla dirty-rect freezes), `AAUDIO_ALLOW_CAPTURE_BY_ALL`, and EGL swap recovery.
- **App crashed inside a mod**: Inspect `crash.txt` inside your game or mod folder and report it on [GitHub Issues](https://github.com/rizkybayuu/ZuLauncher/issues) or [Discord](https://discord.gg/8cgTdExQUJ).
- **Testing with `DevTester`**: Create an empty `zumatest.log` inside the root or mod folder to activate the virtual `DevTester` profile in supported patches (`ZuCompleluxe` / `ZuLuxer`).

---

## Documentation

- [Mod & Patch Packaging Guide](docs/mod_and_patch_packaging_guide.md) -- standard archive/folder layout, 1-level probing, `partner.xml`, layer precedence, and `extras/catalog.json` schema.
- [macOS Native Shell](compat/macos/README.md) -- macOS `10.9`--`26` build instructions, Cocoa bridge, and bundled Frameworks architecture.
- [iOS & iPadOS Native App](compat/ios/README.md) -- iOS/iPadOS `13.0`--`26` build instructions, sideloading, and unified runner stack.
- [Security & Code Signing Policy](SECURITY.md) -- signing status, privacy statement, and verification details.

---

## Community & Related Projects

- **Discord Community:** [discord.gg/8cgTdExQUJ](https://discord.gg/8cgTdExQUJ)
- **ZuCompleluxe (Full Edition, 24 DLLs):** [GitHub](https://github.com/rizkybayuu/ZuCompleluxe) | [GitLab](https://gitlab.com/rizkybayuu/ZuCompleluxe) | [Website](https://rizkybayuu.github.io/projects/ZuCompleluxe)
- **ZuCompleluxe Lite (20 DLLs, Zero WebP):** [GitHub](https://github.com/rizkybayuu/ZuCompleluxe-lite) | [GitLab](https://gitlab.com/rizkybayuu/ZuCompleluxe-lite)
- **ZuLuxer (Zuma Luxor Enhanced, 18 DLLs):** [GitHub](https://github.com/rizkybayuu/ZuLuxer) | [GitLab](https://gitlab.com/rizkybayuu/ZuLuxer)
- **ZuPather (Desktop Path & Layout Maker):** [GitHub](https://github.com/rizkybayuu/ZuPather) | [GitLab](https://gitlab.com/rizkybayuu/ZuPather) | [Website](https://rizkybayuu.github.io/projects/ZuPather)

---

## License

Licensed under the **GNU General Public License v3.0 (GPLv3)**. See [LICENSE.md](LICENSE.md).
