# ZuLauncher v0.2.1

Multi-Edition **Zuma Deluxe** ModLoader & Patch Manager for **Windows (XP SP3+, x86/x64)**, **Linux (`x86_64` AppImage)**, **Android (`8.0+`, Unified `arm64-v8a` + `x86_64` APK)**, **macOS (`10.14+`, `arm64` / `x86_64` / Universal `.app`)**, and **iOS / iPadOS (`13.0+`, `arm64` `.ipa`)**.

ZuLauncher keeps your root Zuma Deluxe installation (`./`) 100% clean Vanilla while isolating all mods, engine patches (including ZuCompleluxe), and per-profile save data inside `extras/`.

## Supported Operating Systems & Minimum / Maximum Specifications

| Platform | Minimum Supported OS | Maximum / Latest Tested OS | CPU / ABI & Binary Packaging | Runtime Engine & Key Requirements |
| :--- | :--- | :--- | :--- | :--- |
| **Windows** | **Windows XP SP3** (`NT 5.1`, 32-bit & 64-bit) | **Windows 11 (`24H2`/`25H2` — no hard upper cap)**; `x64` via WoW64 & `ARM64` via Prism | **32-bit `x86` (`i686`)** (`ZuLauncher.exe`; `PE Subsystem 5.1`, `-mno-sse -mno-sse2 -mstackrealign`, `-static`) | Ephemeral NTFS hardlink staging (`extras/.runtime/`), copy fallback on FAT32/exFAT, on-demand `asInvoker` manifest, zero Registry writes. |
| **Linux** | **`x86_64` glibc `>= 2.31` / CI Ubuntu 24.04 (`glibc 2.39`), Kernel `>= 4.15`**, OpenGL 2.1 / GLES 2.0 | **Latest rolling & LTS `x86_64` distros** (Void `glibc 2.41`, Arch, Fedora 41+, Ubuntu 24.04/25.04+, Debian 12/13, SteamOS — no hard upper cap) | **`x86_64`** (`ZuLauncher.AppImage` Type-2) | In-process Multi-Layer VFS (`zc_vfs`) + Native ELF64 AOT runner (`zulauncher-runner`), SDL2 + OpenMPT audio, Clay UI (`Atkinson Hyperlegible` + `JetBrains Mono`). |
| **Android** | **Android 8.0 Oreo (`API 26`, `minSdkVersion 26`)** *(32-bit & Android `<= 7.1` unsupported)* | **Android 16 (`API 36` & newer — no hard upper cap)**; `targetSdkVersion 34`, `compileSdk 35`, `16 KB` ELF page-aligned | Unified Single-APK Multi-ABI **`arm64-v8a` + `x86_64`** (`ZuLauncher.apk`) | In-process Multi-Layer VFS + Native ARM64/x86_64 AOT runner + OpenGL ES 2.0 + OpenMPT/AAudio (`0 REQUEST_INSTALL_PACKAGES`). Requires `MANAGE_EXTERNAL_STORAGE` for user-owned game folders. |
| **macOS** | **Intel `x86_64`:** **macOS 10.14 Mojave** (`10.14.6` live-verified)<br>**Apple Silicon `arm64`:** **macOS 11.0 Big Sur** | **macOS 15 Sequoia / macOS 26 Tahoe (latest — no hard upper cap while OpenGL 2.1 is present)**; `14.8.9 Sonoma` Intel & `26` Apple Silicon verified | **`x86_64`**, **`arm64`**, or **Universal (`arm64;x86_64`)** `.app` / `ZuLauncher-v0.2.1-macos-<arch>-64bit.tar.gz` | Native Cocoa bridge (`NSOpenPanel`, `NSWorkspace`, dark mode) + SDL2 / OpenGL 2.1 + `.zcaot` (`MAP_JIT` on `arm64`) + SDL2/OpenMPT audio; self-contained `Contents/Frameworks/` (`MACOSX_DEPLOYMENT_TARGET=10.14` for Intel). |
| **iOS & iPadOS** | **iOS / iPadOS 13.0** (`MinimumOSVersion 13.0`) | **iOS / iPadOS 18 / 26 (latest — no hard upper cap)**; verified on `arm64` Xcode/iOS Simulator | **`arm64`** unsigned/sideloadable `.ipa` (`ZuLauncher-v0.2.1-ios-arm64-64bit.ipa`; AltStore / SideStore / Sideloadly / TrollStore / Xcode) | Unified UIKit (`safeAreaLayoutGuide`) / OpenGL ES 2.0 (`CAEAGLLayer`) / CoreAudio `AudioQueue` / `NSURLSession` single-app with `UIDocumentPickerViewController` bookmarks and integrated `ZcNativeRunner` VFS. |

> **Hardware Guidance:** Minimum ~512 MB RAM (desktop) / 2 GB RAM (Android/iOS). Recommended 2+ CPU cores and hardware OpenGL 2.1 / GLES 2.0 GPU for smooth `1200x675` animated WebP & 33 Affinity blend modes.

## Features

- **Clean Vanilla Root (`./`) + `extras/` Isolation Architecture**:
  - `./` stays pure retail *Zuma Deluxe* Vanilla + `ZuLauncher` + `extras/`.
  - `extras/mods/<ModName>/`: Asset/level/content mods (e.g., *Zuma Compleluxe*, *Zuma Glitched Remake*, custom mods).
  - `extras/patch/<PatchName>/`: Binary engine patches (`Zuma.exe` / `popcapgame1.exe`, `modules/*.dll`, generated assets, `imagescustomres/`, `properties/zucomplexconf.ini`, `properties/layout.xml`, `properties/resources_extra.xml`).
  - `extras/userdata/<slot>/`: Isolated per-Mod/Patch save data (or shared `./userdata/` via UI toggle).
- **Non-Destructive Multi-Layer Runtime Overlay**:
  - **Windows**: Ephemeral NTFS hardlink staging inside `extras/.runtime/` (`CreateHardLinkA`, zero extra disk usage, copy fallback on FAT32/exFAT) with post-exit save sync and clean teardown.
  - **Linux, macOS, Android & iOS**: In-process Multi-Layer VFS (`zc_vfs`) routing reads with precedence `Patch (modules/exe/config) -> Mod -> Patch (assets) -> Vanilla ./`, and routing writes/saves to `extras/userdata/<slot>/` & `extras/patch/<patch>/`.
- **Multi-Edition Retail Validation & Missing Asset Detection**:
  - Supports **GameHouse / PopCap Vanilla (`v1.0.0.1`)**, **RealArcade**, **PopCap Direct (`v1.1.0.0` UPX/VC80)**, **Steam (`AppID 3330` DRM Wrapper / `popcapgame1.exe`)**, and `main.pak` (`XOR 0xF7`) distributions.
- **Setup & Separate Existing Patched Folders**:
  - Automatically detects existing *Zuma Compleluxe* (Full-Game) or *ZuCompleluxe* (Patch-Only) installations, restores `./` from `bak/` cleanly to Vanilla, and separates files into `extras/patch/ZuCompleluxe/` and `extras/mods/Zuma Compleluxe/`.
- **Affiliated ZuCompleluxe Wizard**:
  - Downloads latest *ZuCompleluxe* (Full or Lite, Patch-Only or Full-Game) from GitHub/GitLab Releases or opens a local `.zip` / `.exe` / `.apk` package, runs in isolated `extras/.installer_tmp/stage/`, and splits output cleanly into `extras/`.
- **Custom Mod / Patch Installer & 1-Level Parent/Child Probing**:
  - Installs custom `.zip` archives or folders into `extras/mods/` or `extras/patch/`, probing 1 directory level up or down when the selected root needs confirmation.
- **Uniform Clay GUI Across Desktop & Mobile**:
  - Shared Clay UI layout (`Atkinson Hyperlegible` + `JetBrains Mono`), Dark/Light theme switching, pinned Vanilla card, and dual scrollable Mod / Patch rectangular panes.

## Code Signing Policy & Verification

Windows Authenticode signing via [SignPath Foundation](https://signpath.org/) (powered by [SignPath.io](https://about.signpath.io/)) is **planned / pending re-application and is NOT yet active** (deferred until broader public community adoption). Current releases rely on **`SHA256SUMS.txt`**, **GPG2 detached signatures (`.asc`, `KEYS.asc`)**, **Sigstore `cosign`** (Linux), **APK v2+v3** (Android), **ad-hoc `codesign`** (macOS), and **unsigned `.ipa`** (iOS). Full policy, privacy statement, team roles, and security reporting details are documented in [SECURITY.md](SECURITY.md).

| Platform | Artifact / Package ID | Signature Authority & Scheme | Verification |
| :--- | :--- | :--- | :--- |
| **Windows** (`x86`, WinXP SP3+) | `ZuLauncher.exe` | **SHA-256 + GPG2 (`.asc`)** *[Active]*; **SignPath Foundation** HSM Authenticode *[Planned / Pending Re-Application]* | `sha256sum -c SHA256SUMS.txt`<br>`gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt` *(and `Get-AuthenticodeSignature .\ZuLauncher.exe` once SignPath is active)* |
| **Linux** (`x86_64`) | `ZuLauncher.AppImage`, `SHA256SUMS.txt` | **SHA-256**, **GPG2** (`.asc`), keyless **Sigstore `cosign`** (`.sigstore.json`) | `sha256sum -c SHA256SUMS.txt`<br>`gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt` |
| **Android** (`arm64-v8a` + `x86_64`) | `ZuLauncher.apk` (`com.rizkybayuu.zulauncher`) | **APK Signature Scheme v2 + v3** (`v1` JAR disabled) | **Signer DN:** `CN=Rizky Bayuu, OU=ZuCompleluxe, O=ZuCompleluxe, C=ID`<br>**SHA-256:** `2B:00:87:AF:6A:84:59:F2:CE:94:DB:34:8B:87:3E:05:BA:10:B5:E6:AE:AD:B2:CB:5F:A9:57:D3:61:85:41:73`<br>`apksigner verify --print-certs ZuLauncher.apk` |
| **macOS** (`arm64` / `x86_64`) | `ZuLauncher.app` (`com.rizkybayuu.zulauncher`) | Ad-hoc / self-signed (`Entitlements.plist`) + **SHA-256 / GPG2 (`.asc`)** | `codesign --verify --deep --strict ZuLauncher.app` |
| **iOS & iPadOS** (`arm64`) | `ZuLauncher-v0.2.1-ios-arm64-64bit.ipa` | Unsigned sideloadable `.ipa` + **SHA-256 / GPG2 (`.asc`)** (signed at install by AltStore / SideStore / Sideloadly / Xcode) | `unzip -l ZuLauncher-v0.2.1-ios-arm64-64bit.ipa` |

## Documentation

- [Mod & Patch Packaging Guide](docs/mod_and_patch_packaging_guide.md) — standard `.zip` / archive and folder structure, auto-detection & 1-level probing rules, `partner.xml` handling, layer precedence, and `extras/catalog.json` schema.
- [macOS Native Shell](compat/macos/README.md) — macOS `10.14`–`26` build instructions, Cocoa bridge, and bundled Frameworks architecture.
- [iOS & iPadOS Native App](compat/ios/README.md) — iOS/iPadOS `13.0`–`26` build instructions, sideloading, and unified runner stack.
- [Security & Code Signing Policy](SECURITY.md) — Code signing status (including planned SignPath Foundation), privacy statement, and verification details.

## Related Projects

- [ZuCompleluxe](https://rizkybayuu.github.io/projects/ZuCompleluxe)
- [ZuPather](https://rizkybayuu.github.io/projects/ZuPather)

## License

See [LICENSE.md](LICENSE.md).
