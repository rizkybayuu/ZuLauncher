# ZuLauncher iOS & iPadOS Native App (`compat/ios/`)

Unified single-app iOS/iPadOS shell for **ZuLauncher v0.2.3** combining the Clay mod loader UI, native `NSURLSession` GitHub/GitLab updater & catalog client, `UIDocumentPickerViewController` folder/archive selection, in-process patcher, and Multi-Layer VFS native game runner (`ZcNativeRunner`).

## Supported OS Range & Stack
- **Architecture**: `arm64` (iPhone & iPad; `UIDeviceFamily` `[1, 2]`)
- **Minimum OS**: **iOS / iPadOS 13.0** (`MinimumOSVersion=13.0`, iPhone 6s / iPad Air 2 or newer)
- **Maximum / Latest Tested OS**: **iOS / iPadOS 18 / 26** (no hard upper cap; verified on `arm64` Xcode/iOS Simulator)
- **UI & Rendering**: UIKit (`safeAreaLayoutGuide` anchored) + `CAEAGLLayer` OpenGL ES 2.0 + FreeType2 (`Atkinson Hyperlegible` + `JetBrains Mono`)
- **Audio**: CoreAudio `AudioQueue` (`AudioToolbox` + `AVFoundation`)
- **Storage & Files**: `UIDocumentPickerViewController` (`UTTypeFolder` / `UTTypeArchive` / `UTTypeItem` with iOS 13 fallback) + security-scoped `NSUserDefaults` bookmarks + `UIFileSharingEnabled`
- **Networking**: Native `NSURLSession` with cross-host redirect header stripping (`Authorization` / `PRIVATE-TOKEN`)
- **Execution Mode**: **Zero-JIT** W^X interpreter + native C blitter/WebP on stock iOS; optional `MAP_JIT` `.zcaot` execution when `CS_DEBUGGED` is granted (AltJIT / SideStore / Xcode)

## Build & Sideloading
```bash
bash compat/ios/build_ios.sh --device   # Produces unsigned/sideloadable ZuLauncher-v0.2.3-ios-arm64-64bit.ipa
bash compat/ios/build_ios.sh --sim      # Builds ad-hoc signed Simulator .app
```
Sideload `.ipa` onto device via **AltStore**, **SideStore**, **Sideloadly**, **TrollStore**, or **Xcode**.
