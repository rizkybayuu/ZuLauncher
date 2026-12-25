# ZuLauncher macOS Native Shell (`compat/macos/`)

Native macOS desktop shell for **ZuLauncher** reusing `src/core/`, `compat/common/`, `compat/native_runtime/`, and shared Clay/SDL2/OpenGL 2.1 modules.

## Supported OS Range & Stack
- **Architectures**: `arm64` (Apple Silicon), `x86_64` (Intel), or Universal (`arm64;x86_64`)
- **Minimum OS**:
  - **Intel `x86_64` / Universal**: **macOS 10.14 Mojave** (`LSMinimumSystemVersion=10.14`; zero Xcode/CLT/Homebrew needed at runtime)
  - **Apple Silicon `arm64`**: **macOS 11.0 Big Sur** (`LSMinimumSystemVersion=11.0`)
- **Maximum / Latest Tested OS**: **macOS 15 Sequoia / macOS 26 Tahoe** (no hard upper cap while OpenGL 2.1 Compatibility remains supported)
- **Cross-Version Intel Bundles**: Build bundled Frameworks dylibs with `MACOSX_DEPLOYMENT_TARGET=10.14` (`otool -l` verifies `minos 10.14`)
- **Window & Input**: SDL2 + Cocoa Objective-C bridge (`NSOpenPanel` folder/file picker, `NSWorkspace` URL opener, dark mode appearance detection)
- **Rendering**: Desktop OpenGL 2.1 Compatibility
- **Runtime / Overlay**: Multi-Layer VFS (`zc_vfs`) + W^X `.zcaot` bundles (`MAP_JIT` + `pthread_jit_write_protect_np` on `arm64`) with interpreter fallback + SDL2 Audio & dynamic `libopenmpt`

## Build
```bash
brew install cmake pkg-config sdl2 freetype jpeg-turbo libpng giflib webp libopenmpt
bash compat/macos/build_macos.sh --arm64      # Apple Silicon
bash compat/macos/build_macos.sh --x86_64     # Intel
bash compat/macos/build_macos.sh --universal  # Universal
```
