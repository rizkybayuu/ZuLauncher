# Security & Code Signing Policy (`ZuLauncher`)

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

## Code Signing Policy

### Scope of Signed Artifacts

Official release binaries built from [`https://github.com/rizkybayuu/ZuLauncher`](https://github.com/rizkybayuu/ZuLauncher) and [`https://gitlab.com/rizkybayuu/ZuLauncher`](https://gitlab.com/rizkybayuu/ZuLauncher) cover all three supported platforms:

| Platform | Signed Artifact(s) | Signing Authority / Mechanism | Certificate / Verification Details |
| :--- | :--- | :--- | :--- |
| **Windows** (`x86`, WinXP SP3+) | `ZuLauncher.exe` | **SignPath Foundation** (HSM Authenticode via automated CI/CD) | Subject / Issuer: `SignPath Foundation`; consistent `ProductName` (`ZuLauncher`) and `ProductVersion` metadata stamped from `res/zulauncher.rc`. |
| **Linux** (`x86_64`) | `ZuLauncher.AppImage`, `SHA256SUMS.txt` | **Sigstore `cosign`** (keyless GitLab CI OIDC `.sigstore.json`) + **GPG2** detached signature (`.asc`) | Verified against `https://gitlab.com/rizkybayuu/ZuLauncher` OIDC identity and `SHA256SUMS.txt`. |
| **Android** (`arm64-v8a`, `x86_64`) | `ZuLauncher.apk` (`com.rizkybayuu.zulauncher`) | **APK Signature Scheme v2 + v3** (`v1` JAR signing disabled) | Signer DN: `CN=Rizky Bayuu, OU=ZuCompleluxe, O=ZuCompleluxe, C=ID`<br>SHA-256 Digest: `2B:00:87:AF:6A:84:59:F2:CE:94:DB:34:8B:87:3E:05:BA:10:B5:E6:AE:AD:B2:CB:5F:A9:57:D3:61:85:41:73` |

### Build Provenance

- Every signed binary is compiled exclusively from tagged commits or protected branches on automated **GitLab CI/CD** (`.gitlab-ci.yml`) or **GitHub Actions** (`.github/workflows/ci.yml`) directly from public source in this repository.
- Artifacts are transferred directly from CI build jobs to SignPath HSM without local manual tampering or third-party uploaders; every release requires manual signing approval.

### Team Roles & Access Control

- **Committer, Reviewer, Approver**: Rizky Bayuu (`@rizkybayuu`)
- Multi-factor authentication (MFA) is enforced on SignPath and source code repository accounts.
- Repository signing tokens and release keystores are stored exclusively as **masked & protected CI/CD variables/secrets** and are never committed to source control.

### Privacy Policy

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it. Optional network requests (checking for updates or downloading user-selected packages) contact only public release APIs on GitHub (`api.github.com` / `github.com`) and GitLab (`gitlab.com`).

### Open-Source & Clean-Room Compliance

- **License**: **GNU General Public License v3.0 (GPLv3)** (see [`LICENSE.md`](LICENSE.md)).
- **No Proprietary Third-Party Binaries**: Neither the repository nor any signed release contains retail commercial executables, `.pak` archives, audio tracks, or proprietary SDKs.
- **No Credential Harvesting / Telemetry**: Binaries contain zero telemetry, zero advertising SDKs, and do not read external application credentials from Windows Credential Manager or system stores.
- **Permission Justification (Android)**: `MANAGE_EXTERNAL_STORAGE` is required strictly because the user must select their own external *Zuma Deluxe* folder so ZuLauncher can keep the root directory clean Vanilla while managing isolated `extras/mods/`, `extras/patch/`, and `extras/userdata/` overlays non-destructively. Legacy `READ_EXTERNAL_STORAGE` / `WRITE_EXTERNAL_STORAGE` are capped at `maxSdkVersion="29"`. The APK does **not** request `REQUEST_INSTALL_PACKAGES`, sets `usesCleartextTraffic="false"` and `allowBackup="false"`, and keeps internal `ZumaRunnerActivity` `exported="false"`.

## Reporting a Vulnerability

Please report security issues, false-positive AV/SmartScreen/Play Protect detections, or build integrity concerns via:
- **GitLab Confidential Issues**: [`https://gitlab.com/rizkybayuu/ZuLauncher/-/issues`](https://gitlab.com/rizkybayuu/ZuLauncher/-/issues) (`This issue is confidential`)
- **GitHub Security / Issues**: [`https://github.com/rizkybayuu/ZuLauncher/security`](https://github.com/rizkybayuu/ZuLauncher/security)