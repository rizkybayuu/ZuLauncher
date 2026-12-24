# ZuLauncher v0.1

Multi-Edition **Zuma Deluxe** ModLoader & Patch Manager for **Windows**, **Linux (x86_64 AppImage)**, and **Android (Unified arm64-v8a + x86_64 APK)**.

ZuLauncher keeps your root Zuma Deluxe installation (`./`) 100% clean Vanilla while isolating all mods, engine patches (including ZuCompleluxe), and per-profile save data inside `extras/`.

## Features

- **Clean Vanilla Root (`./`) + `extras/` Isolation Architecture**:
  - `./` stays pure retail *Zuma Deluxe* Vanilla + `ZuLauncher` + `extras/`.
  - `extras/mods/<ModName>/`: Asset/level/content mods (e.g., *Zuma Compleluxe*, *Zuma Glitched Remake*, custom mods).
  - `extras/patch/<PatchName>/`: Binary engine patches (`Zuma.exe` / `popcapgame1.exe`, `modules/*.dll`, generated assets, `imagescustomres/`, `properties/zucomplexconf.ini`, `properties/layout.xml`, `properties/resources_extra.xml`).
  - `extras/userdata/<slot>/`: Isolated per-Mod/Patch save data (or shared `./userdata/` via UI toggle).
- **Non-Destructive Multi-Layer Runtime Overlay**:
  - **Windows**: Ephemeral NTFS hardlink staging inside `extras/.runtime/` (`CreateHardLinkA`, zero extra disk usage, copy fallback on FAT32/exFAT) with post-exit save sync and clean teardown.
  - **Linux & Android**: In-process Multi-Layer VFS (`zc_vfs`) routing reads with precedence `Patch (modules/exe/config) -> Mod -> Patch (assets) -> Vanilla ./`, and routing writes/saves to `extras/userdata/<slot>/` & `extras/patch/<patch>/`.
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

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/). Full policy, privacy statement, team roles, and security reporting details are documented in [SECURITY.md](SECURITY.md).

| Platform | Artifact / Package ID | Signature Authority & Scheme | Verification |
| :--- | :--- | :--- | :--- |
| **Windows** (`x86`, WinXP SP3+) | `ZuLauncher.exe` | **SignPath Foundation** HSM Authenticode (CI/CD) | `Get-AuthenticodeSignature .\ZuLauncher.exe` |
| **Linux** (`x86_64`) | `ZuLauncher.AppImage`, `SHA256SUMS.txt` | **SHA-256**, **GPG2** (`.asc`), keyless **Sigstore `cosign`** (`.sigstore.json`) | `sha256sum -c SHA256SUMS.txt`<br>`gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt` |
| **Android** (`arm64-v8a` + `x86_64`) | `ZuLauncher.apk` (`com.rizkybayuu.zulauncher`) | **APK Signature Scheme v2 + v3** (`v1` JAR disabled) | **Signer DN:** `CN=Rizky Bayuu, OU=ZuCompleluxe, O=ZuCompleluxe, C=ID`<br>**SHA-256:** `2B:00:87:AF:6A:84:59:F2:CE:94:DB:34:8B:87:3E:05:BA:10:B5:E6:AE:AD:B2:CB:5F:A9:57:D3:61:85:41:73`<br>`apksigner verify --print-certs ZuLauncher.apk` |

## Documentation

- [Mod & Patch Packaging Guide](docs/mod_and_patch_packaging_guide.md) — standard `.zip` / archive and folder structure, auto-detection & 1-level probing rules, `partner.xml` handling, layer precedence, and `extras/catalog.json` schema.
- [Security & Code Signing Policy](SECURITY.md) — SignPath Foundation policy, privacy statement, and verification details.

## Related Projects

- [ZuCompleluxe](https://rizkybayuu.github.io/projects/ZuCompleluxe)
- [ZuPather](https://rizkybayuu.github.io/projects/ZuPather)

## License

See [LICENSE.md](LICENSE.md).
