# ZuLauncher Mod & Patch Packaging Guide

Standard specification for packaging custom **Zuma Mods** and **Engine Patches** as archives (`.zip`, etc.) or folders so **ZuLauncher** can validate, import, isolate, and launch them cleanly on **Windows**, **Linux**, **macOS**, **iOS**, and **Android**.

All rules in this guide match the exact implementation in `src/core/zl_mod_installer.c`, `src/core/zl_migrator.c`, `src/core/zl_archive.c`, `src/core/zl_extras.c`, `src/core/zl_stage_win.c`, `src/core/zl_fs.c`, and `compat/common/zc_vfs.c`.

---

## 1. Directory Isolation Layout (`./` + `extras/`)

ZuLauncher keeps the root *Zuma Deluxe* installation (`./`) strictly **Vanilla** and stores all add-ons, overlays, and profile saves inside `extras/`:

```text
<Zuma Deluxe Root>/
├── Zuma.exe (or popcapgame1.exe)   # Untouched Vanilla executable
├── images/ levels/ sounds/ ...     # Untouched Vanilla assets
├── userdata/                       # Vanilla saves (and shared saves when enabled)
├── ZuLauncher.exe / .AppImage / .app # Launcher binary (desktop)
└── extras/
    ├── mods/
    │   ├── Zuma Compleluxe/        # Asset/level/content mods
    │   └── Zuma Luxor Enhanced/    # (e.g. Zuma Compleluxe, Zuma Luxor Enhanced)
    ├── patch/
    │   ├── ZuCompleluxe/           # Pure-engine binary patches
    │   └── ZuLuxer/                # (e.g. ZuCompleluxe, ZuLuxer)
    ├── tools/
    │   └── ZuPather/               # Optional editor tools managed separately
    ├── userdata/
    │   ├── mod_<ModName>/          # Isolated saves (Mod only)
    │   ├── patch_<PatchName>/      # Isolated saves (Patch only)
    │   └── <ModName>__<PatchName>/ # Isolated saves (Mod + Patch combined)
    ├── catalog.json                # Optional local override for Official/Partnered catalog
    ├── zulauncher.ini              # Persisted launcher preferences & safeguards
    ├── .runtime/                   # Ephemeral Windows NTFS hardlink staging (auto-cleaned)
    ├── .installer_tmp/             # Temporary installer staging (auto-cleaned)
    └── .aot_cache/                 # Cached native AOT translation artifacts (Linux/macOS/iOS/Android)
```

---

## 2. Standard **Mod** Structure (`extras/mods/<ModName>/`)

Use a **Mod** package for levels, backgrounds, sprites, fonts, sounds, music, and property overrides that do **not** replace the engine executable or inject `modules/*.dll`.

### Direct Folder Layout

```text
MyCustomMod/
├── levels/
│   ├── levels.xml
│   └── <level folders & curve files (.dat)>
├── images/
│   └── <replacement or custom images>
├── imagescustomres/                # Optional resolution-scaled / widescreen / WebP / extra-color assets
│   └── ...
├── fonts/
│   └── <custom font definitions & textures>
├── sounds/
│   └── <custom .ogg / .wav sound effects>
├── music/
│   └── <custom music tracks (.mo3 / .ogg)>
└── properties/
    ├── resources.xml               # Optional base resource overrides
    ├── resources_extra.xml         # Optional extra resource definitions
    ├── layout.xml                  # Optional widescreen layout overrides
    ├── overlay.xml                 # Optional UI overlay definitions
    └── transitions.xml             # Optional transition definitions
```

> Only include the folders/files your mod actually adds or overrides. ZuLauncher automatically falls back to the active Patch and then Vanilla `./` for every missing file.

### Standard `.zip` Layout (Recommended)

Both of the following `.zip` layouts are accepted:

- **Option A — Root-level domains (Preferred, auto-detected immediately):**
  ```text
  MyCustomMod.zip
  ├── levels/
  │   └── levels.xml
  ├── images/
  │   └── ...
  └── properties/
      └── ...
  ```
- **Option B — Single top-level wrapper folder (1 level deep, prompts confirmation):**
  ```text
  MyCustomMod.zip
  └── MyCustomMod/
      ├── levels/
      │   └── levels.xml
      ├── images/
      │   └── ...
      └── properties/
          └── ...
  ```

> **Do NOT nest more than 1 folder deep** (e.g., `MyCustomMod.zip/release/MyCustomMod/levels/` will be rejected as invalid because probing only checks the root and 1 immediate subdirectory level).

---

## 3. Standard **Patch** Structure (`extras/patch/<PatchName>/`)

Use a **Patch** package strictly for the **pure-engine layer**: a patched executable, sidecar DLL modules, and engine configuration/manifests (matching live `extras/patch/ZuCompleluxe/` and `extras/patch/ZuLuxer/`).

```text
MyEnginePatch/
├── Zuma.exe                        # Optional patched PE (or popcapgame1.exe / Zuma Deluxe.exe)
├── modules/
│   └── *.dll                       # Sidecar DLL plugins (e.g. zumadisplay.dll, zumacustommap.dll, ...)
└── properties/
    ├── zucomplexconf.ini           # Engine / sidecar enable-disable configuration
    ├── layout.xml                  # Dynamic / widescreen layout manifest
    └── resources_extra.xml         # Extra engine resource definitions (optional)
```

> **Pure-Engine Contract (`zl_migrator.c`):**
> - Do **NOT** place `images/`, `imagescustomres/`, `levels/`, `fonts/`, `sounds/`, `music/`, `properties/resources.xml`, `properties/overlay.xml`, or `properties/transitions.xml` inside `extras/patch/<PatchName>/`. Those content and visual assets belong in **`extras/mods/<ModName>/`**.
> - `.zl_zc_meta.ini` (seen inside `extras/patch/ZuCompleluxe/`) is internal metadata managed automatically by ZuLauncher — do **not** author or bundle it manually.

---

## 4. Automatic Classification & Validation Rules

When you import a folder or archive via **Install Mod / Patch...**, `zl_probe_mod_source()` validates it using these exact rules:

### Recognized Top-Level Domain Folders (Case-Insensitive)

| Folder | Valid Package? | Classification Signal | Destination Under Pure-Engine Contract |
| :--- | :--- | :--- | :--- |
| `levels/` | Yes | Mod | `extras/mods/<ModName>/` |
| `images/` | Yes | Mod | `extras/mods/<ModName>/` |
| `imagescustomres/` | Yes | Probe signal (`Patch`), **routed to Mod by `zl_migrator.c`** | `extras/mods/<ModName>/` (do not keep in `extras/patch/`) |
| `fonts/` | Yes | Mod | `extras/mods/<ModName>/` |
| `sounds/` | Yes | Mod | `extras/mods/<ModName>/` |
| `music/` | Yes | Mod | `extras/mods/<ModName>/` |
| `properties/` | Yes | Mod (`zucomplexconf.ini`, `layout.xml`, `resources_extra.xml` allowed in Patch) | Split by role (`resources.xml`, `overlay.xml`, `transitions.xml` -> Mod) |
| `modules/` | Yes | **Patch** (for folders, `modules/` containing `*.dll` or top-level `modules/` marks Patch) | `extras/patch/<PatchName>/` |

### Recognized Patched Executables

| Context | Executables Checked | Condition |
| :--- | :--- | :--- |
| **Folder / non-ZIP archive** | `Zuma.exe`, `popcapgame1.exe`, `Zuma Deluxe.exe` | Must pass `zl_pe_inspect_exe()` with `is_patched == true` -> classified as **Patch**. |
| **ZIP archive** | `Zuma.exe`, `popcapgame1.exe` (at root or 1 folder down) | Classified as **Patch**. |

> Empty folders or archives with `0` files are always rejected.

### 1-Level Probing Outcomes

1. **Directly Valid (`ZL_PROBE_DIRECT_VALID`)**: Selected root folder or archive root contains at least one recognized domain folder (or patched EXE) and at least one file.
2. **Needs Confirmation (`ZL_PROBE_NEEDS_CONFIRM`)**:
   - **Folders**: Probes **1 level UP** (parent directory) and **1 level DOWN** (immediate non-hidden child directories) and asks the user to confirm a valid candidate.
   - **Archives**: Probes **1 level DOWN** (top-level subdirectories inside the archive; hidden dot-directories are skipped on extracted non-ZIP archives).
3. **Invalid (`ZL_PROBE_INVALID`)**: No valid domain folder or patched executable found at the root or within 1 level, or an unsafe path was detected.

---

## 5. Supported Archive Formats

| Extension | Built-in Pure-C Extractor | Notes |
| :--- | :--- | :--- |
| `.zip` | **Yes** (all platforms) | **Recommended.** Zero external dependencies; validated in-place before extraction. |
| `.tar`, `.tar.gz`, `.tgz` | **Yes** (all platforms) | Extracted directly using built-in stream reader + `zlib`. |
| `.rar`, `.7z`, `.tar.bz2`, `.tbz2`, `.tar.xz`, `.txz`, `.tar.zst`, `.tzst` | No (external tool) | Windows: `tar.exe` (Win10/11), `UnRAR.exe`, or `7z.exe`. Linux: `unrar`, `bsdtar`, `tar`, or `7z`. |

> For maximum compatibility across **Windows XP–11**, **Linux**, and **Android**, always distribute mods and patches as **`.zip`** (DEFLATE compression).

---

## 6. Path Safety & Slot Naming Rules

### Archive Path Validation (`zl_path_is_safe_rel`)

An entire `.zip` archive is **rejected** if **any** entry violates these rules:

- No absolute paths (`/foo`, `\foo`) or drive-letter prefixes (`C:\...`).
- No `.` or `..` path traversal segments.
- No control characters (`< 0x20`) or forbidden filename characters: `< > | ? * "`.

### Slot Name Sanitization (`zl_sanitize_slot_name`)

The installed folder name under `extras/mods/` or `extras/patch/` is derived from the archive filename (minus extension) or folder name (unless renamed during import):

- Allowed characters: ASCII letters, digits, space (` `), hyphen (`-`), underscore (`_`), and dot (`.`).
- Any other character is replaced with `_`.
- Trailing spaces and dots are trimmed.
- Empty or unsafe names fall back to `default` / `custom`.

*(Avoid relying on case-only filename differences; use consistent lowercase or canonical retail names for cross-platform Linux/Android compatibility.)*

---

## 7. Runtime Layer Precedence & Ignored Files

### Layer Precedence Order

When launching a **Mod + Patch** pair:

- **Engine/Patch-priority files** (`modules/*`, root `*.exe`, and on Linux/macOS/iOS/Android `properties/zucomplexconf.ini` / `.inf`):
  `Patch -> Mod -> Vanilla ./`
- **Content/Asset files** (`levels/`, `images/`, `imagescustomres/`, `fonts/`, `sounds/`, `music/`, `properties/`):
  `Mod -> Patch -> Vanilla ./`
  - *Windows (`zl_stage_win.c`)*: Hardlinks `Vanilla ./` -> overlays `Patch` -> overlays `Mod` (preserving `Patch` `modules/` and `<GameExe>` when a Patch is active).
  - *Linux, macOS, iOS & Android (`zc_vfs.c`)*: Resolves reads dynamically through `Patch -> Mod -> Vanilla ./` for patch-priority paths and `Mod -> Patch -> Vanilla ./` for all other paths.

### Special / Ignored Files

| File | Behavior |
| :--- | :--- |
| `properties/partner.xml`, `partner.xml` | **Always ignored inside Mods and Patches.** ZuLauncher always uses the original retail Vanilla `properties/partner.xml` to prevent modder-bundled distributor mismatches. |
| `zumatest.log` | Suppressed by default unless the root `zumatest.log` exists **and** the user checks the `zumatest.log` checkbox in the launcher. |
| `extras/`, `userdata/`, `ZuLauncher.exe`, `ZuLauncher` | Excluded from Windows base hardlink staging so launcher state and saves stay isolated. |

---

## 8. Save Data (`userdata/`) Isolation

By default, every combination of Mod and Patch gets its own isolated save directory:

| Active Selection | Save Directory |
| :--- | :--- |
| Vanilla only (or **Share Vanilla Saves** checked) | `<ZumaRoot>/userdata/` |
| Mod only | `<ZumaRoot>/extras/userdata/mod_<ModName>/` |
| Patch only | `<ZumaRoot>/extras/userdata/patch_<PatchName>/` |
| Mod + Patch | `<ZumaRoot>/extras/userdata/<ModName>__<PatchName>/` |

Do **not** bundle your personal `userdata/` folder inside mod/patch archives so players do not accidentally overwrite their own saves.

---

## 9. Optional Partnered / Featured Catalog (`extras/catalog.json`)

For teams or partnered projects integrating with ZuLauncher's online catalog (`extras/catalog.json` overrides the built-in catalog):

```json
{
  "schema": 1,
  "entries": [
    {
      "id": "myproject",
      "title": "MyProject / My Mod",
      "description": "Short summary shown in Install Mod / Patch...",
      "tier": "partnered",
      "kind": "patcher",
      "slot_name": "MyProject",
      "mod_slot_name": "My Mod",
      "github_repo": "owner/MyProject",
      "gitlab_repo": "owner/MyProject",
      "homepage_url": "https://example.com/myproject",
      "coming_soon": false,
      "enabled": true
    }
  ]
}
```

- Supported `kind` values in the installer include `patcher` (tries patcher staging + split first, then falls back to direct mod/patch probing), `patch`, `mod`, and `zucompleluxe`.

---

## 10. Quick Packaging Checklist & Commands

Before sharing your `.zip` mod or patch:

- [ ] Domain folders (`levels/`, `images/`, `imagescustomres/`, `sounds/`, `music/`, `fonts/`, `properties/`, `modules/`) are at the archive root (or at most **1 wrapper folder** deep).
- [ ] `extras/patch/<PatchName>/` obeys the pure-engine contract only (`Zuma.exe`, `modules/*.dll`, `properties/{zucomplexconf.ini,layout.xml,resources_extra.xml}`) — no `images/`, `imagescustomres/`, `levels/`, `fonts/`, `sounds/`, `music/`, `resources.xml`, `overlay.xml`, or `transitions.xml`.
- [ ] No `userdata/` saves, `.zl_zc_meta.ini`, `zumatest.log`, `bak/` backups, or `partner.xml` included.
- [ ] No retail commercial `.exe` / `.pak` files bundled in public open-source releases (only your own modified assets/levels or patcher output).
- [ ] No `..` paths, absolute paths, or forbidden characters (`< > | ? * "`).
- [ ] Compressed as standard **`.zip` (DEFLATE)** for full Windows/Linux/macOS/iOS/Android compatibility.

### Example Packaging Commands

**From inside the mod folder (preferred Option A — root-level domains):**

```bash
# Linux / macOS
cd MyCustomMod
zip -r -9 ../MyCustomMod.zip levels images fonts sounds music properties
```

```python
# Cross-platform Python (include only existing folders)
import os, zipfile

root = "MyCustomMod"
out_zip = "MyCustomMod.zip"
domains = {"levels", "images", "fonts", "sounds", "music", "properties", "modules", "imagescustomres"}

with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
    for entry in sorted(os.listdir(root)):
        full = os.path.join(root, entry)
        if os.path.isdir(full) and entry.lower() in domains:
            for dirpath, _, filenames in os.walk(full):
                for fn in sorted(filenames):
                    fp = os.path.join(dirpath, fn)
                    rel = os.path.relpath(fp, root).replace("\\", "/")
                    if rel.lower() in ("properties/partner.xml", "partner.xml"):
                        continue
                    zf.write(fp, rel)
print("Created:", out_zip)
```

---

## Common Mistakes to Avoid

| Mistake | Why It Fails | Fix |
| :--- | :--- | :--- |
| Double-nested wrapper (`Mod.zip/Release/Mod/levels/`) | Probing only checks root and 1 level deep | Put `levels/` at ZIP root or under a single `Mod/` folder |
| Including `properties/partner.xml` | Ignored at runtime (falls back to Vanilla) | Remove `partner.xml` from your package |
| Shipping a `.rar` / `.7z` for Android or WinXP | Built-in extractor handles `.zip`/`.tar`/`.tar.gz`/`.tgz` only | Re-pack as `.zip` (DEFLATE) |
| Bundling `modules/*.dll` inside a content-only Mod | Detected and routed as a **Patch**, not a Mod | Split DLLs/patched EXE into `extras/patch/<Patch>/` and assets into `extras/mods/<Mod>/` |
| Bundling `userdata/` | Overwrites user profiles | Remove `userdata/` before zipping |
