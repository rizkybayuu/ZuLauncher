#define _POSIX_C_SOURCE 200809L
#include "zl_validator.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

const char *zl_state_label(ZlFolderState st) {
    switch (st) {
        case ZL_STATE_VANILLA:        return "Vanilla Ready";
        case ZL_STATE_PATCHED_ONLY:   return "Patched (Patch-Only in Root)";
        case ZL_STATE_PATCHED_FULL:   return "Patched (Zuma Compleluxe Full in Root)";
        case ZL_STATE_MISSING_ASSETS: return "Missing Vanilla Assets";
        default:                      return "Not a Zuma Folder";
    }
}

const char *zl_edition_label(ZlRetailEdition ed) {
    switch (ed) {
        case ZL_EDITION_GAMEHOUSE:     return "GameHouse / PopCap Vanilla";
        case ZL_EDITION_REALARCADE:    return "RealArcade";
        case ZL_EDITION_POPCAP_DIRECT: return "PopCap Direct (v1.1.0.0)";
        case ZL_EDITION_STEAM:         return "Steam (AppID 3330)";
        default:                       return "PopCap Retail";
    }
}

static bool scan_pe_buf(const uint8_t *buf, size_t len, bool *out_patched, bool *out_upx, int *out_linker_major) {
    if (!buf || len < 0x100 || buf[0] != 'M' || buf[1] != 'Z') return false;
    uint32_t lfanew = rd32(buf + 0x3C);
    if ((uint64_t)lfanew + 0x20 > len || memcmp(buf + lfanew, "PE\0\0", 4) != 0) return false;
    uint16_t machine = rd16(buf + lfanew + 4);
    if (machine != 0x014Cu) return false; /* x86 PE32 */
    uint16_t num_sec = rd16(buf + lfanew + 6);
    uint16_t opt_sz = rd16(buf + lfanew + 20);
    size_t opt_off = lfanew + 24;
    if (opt_off + opt_sz > len || opt_sz < 28) return false;
    if (out_linker_major && *out_linker_major == 0) {
        *out_linker_major = (int)buf[opt_off + 2];
    }
    size_t sec_off = opt_off + opt_sz;
    for (uint16_t i = 0; i < num_sec; ++i) {
        if (sec_off + (i + 1u) * 40u > len) break;
        const char *sname = (const char *)(buf + sec_off + i * 40u);
        if (memcmp(sname, ".zdata", 6) == 0 || memcmp(sname, ".zldr", 5) == 0) {
            if (out_patched) *out_patched = true;
        }
        if (memcmp(sname, "UPX0", 4) == 0 || memcmp(sname, "UPX1", 4) == 0 || memcmp(sname, "UPX!", 4) == 0) {
            if (out_upx) *out_upx = true;
        }
    }
    return true;
}

bool zl_pe_inspect_exe(const char *exe_path, bool *out_patched, bool *out_steam, bool *out_upx, int *out_linker_major) {
    if (out_patched) *out_patched = false;
    if (out_steam) *out_steam = false;
    if (out_upx) *out_upx = false;
    if (out_linker_major) *out_linker_major = 0;

    uint8_t *buf = NULL;
    size_t len = 0;
    if (!zl_read_file_alloc(exe_path, &buf, &len, 32u * 1024u * 1024u)) return false;

    bool ok = scan_pe_buf(buf, len, out_patched, out_upx, out_linker_major);
    if (!ok) {
        free(buf);
        return false;
    }

    /* Check for PopCap/Steam !popcapdrmprotect! wrapper and inner PE32 */
    static const char drm_magic[] = "!popcapdrmprotect!";
    size_t mlen = sizeof(drm_magic) - 1;
    bool steam = false;
    for (size_t i = 0; i + mlen + 0x100 <= len; ++i) {
        if (buf[i] == '!' && memcmp(buf + i, drm_magic, mlen) == 0) {
            steam = true;
            for (size_t j = i + mlen; j + 0x100 < len && j < i + mlen + 4096; ++j) {
                if (buf[j] == 'M' && buf[j + 1] == 'Z') {
                    int inner_lnk = 0;
                    if (scan_pe_buf(buf + j, len - j, out_patched, out_upx, &inner_lnk)) {
                        if (out_linker_major && inner_lnk > 0) *out_linker_major = inner_lnk;
                        break;
                    }
                }
            }
            break;
        }
    }
    if (out_steam) *out_steam = steam;
    free(buf);
    return true;
}

static bool is_excluded_tool_exe(const char *name) {
    const char *skip[] = {
        "ZuLauncher.exe", "ZuCompleluxe.exe", "ZuCompleluxe-lite.exe",
        "ZuPather.exe", "unins000.exe", "uninstall.exe", "uninstal.exe", "setup.exe"
    };
    for (size_t i = 0; i < sizeof(skip) / sizeof(skip[0]); ++i) {
        if (zl_stricmp(name, skip[i]) == 0) return true;
    }
    return false;
}

static bool find_zuma_exe(const char *dir_path, ZlValidationReport *out) {
    static const char *const kPreferred[] = {
        "Zuma.exe", "popcapgame1.exe", "Zuma Deluxe.exe",
        "Zuma-Deluxe.exe", "ZumaDeluxe.exe", "popcap-zuma.exe"
    };
    char full[ZL_PATH_MAX];
    for (size_t i = 0; i < sizeof(kPreferred) / sizeof(kPreferred[0]); ++i) {
        if (zl_resolve_ci_file(dir_path, kPreferred[i], full, sizeof(full))) {
            uint64_t sz = 0;
            if (zl_get_file_info(full, &sz, NULL) && sz >= 200u * 1024u) {
                int lnk = 0;
                if (zl_pe_inspect_exe(full, &out->is_pe_patched, &out->is_steam_container, &out->is_upx, &lnk)) {
                    out->has_exe = true;
                    snprintf(out->exe_name, sizeof(out->exe_name), "%s", zl_path_basename(full));
                    return true;
                }
            }
        }
    }

    /* Fallback scan for any zuma* / popcap* PE32 executable >= 200KB */
#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), dir_path, "*.exe");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (is_excluded_tool_exe(fd.cFileName)) continue;
            uint64_t sz = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            if (sz < 200u * 1024u) continue;
            char low[260];
            snprintf(low, sizeof(low), "%s", fd.cFileName);
            for (char *q = low; *q; ++q) *q = (char)tolower((unsigned char)*q);
            if (strstr(low, "zuma") || strstr(low, "popcap")) {
                zl_path_join(full, sizeof(full), dir_path, fd.cFileName);
                int lnk = 0;
                if (zl_pe_inspect_exe(full, &out->is_pe_patched, &out->is_steam_container, &out->is_upx, &lnk)) {
                    FindClose(h);
                    out->has_exe = true;
                    snprintf(out->exe_name, sizeof(out->exe_name), "%s", fd.cFileName);
                    return true;
                }
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            size_t nl = strlen(de->d_name);
            if (nl < 5 || zl_stricmp(de->d_name + nl - 4, ".exe") != 0) continue;
            if (is_excluded_tool_exe(de->d_name)) continue;
            zl_path_join(full, sizeof(full), dir_path, de->d_name);
            uint64_t sz = 0;
            if (!zl_get_file_info(full, &sz, NULL) || sz < 200u * 1024u) continue;
            char low[260];
            snprintf(low, sizeof(low), "%s", de->d_name);
            for (char *q = low; *q; ++q) *q = (char)tolower((unsigned char)*q);
            if (strstr(low, "zuma") || strstr(low, "popcap")) {
                int lnk = 0;
                if (zl_pe_inspect_exe(full, &out->is_pe_patched, &out->is_steam_container, &out->is_upx, &lnk)) {
                    closedir(d);
                    out->has_exe = true;
                    snprintf(out->exe_name, sizeof(out->exe_name), "%s", de->d_name);
                    return true;
                }
            }
        }
        closedir(d);
    }
#endif
    return false;
}

/* Parse XOR-0xF7 PopCap main.pak directory entries into lowercase list */
typedef struct {
    char **names;
    int    count;
} ZlPakNames;

static void pak_names_free(ZlPakNames *pn) {
    for (int i = 0; i < pn->count; ++i) free(pn->names[i]);
    free(pn->names);
    memset(pn, 0, sizeof(*pn));
}

static bool pak_load_names(const char *pak_path, ZlPakNames *out) {
    memset(out, 0, sizeof(*out));
    FILE *fp = fopen(pak_path, "rb");
    if (!fp) return false;
    uint8_t hdr[8];
    if (fread(hdr, 1, 8, fp) != 8) { fclose(fp); return false; }
    for (int i = 0; i < 8; ++i) hdr[i] ^= 0xF7u;
    if (rd32(hdr) != 0xBAC04AC0u) { fclose(fp); return false; }

    int cap = 256;
    out->names = (char **)calloc((size_t)cap, sizeof(char *));
    if (!out->names) { fclose(fp); return false; }

    for (;;) {
        uint8_t flag = 0;
        if (fread(&flag, 1, 1, fp) != 1) break;
        flag ^= 0xF7u;
        if (flag & 0x80u) break;
        uint8_t nlen = 0;
        if (fread(&nlen, 1, 1, fp) != 1) break;
        nlen ^= 0xF7u;
        char nbuf[260];
        if (fread(nbuf, 1, nlen, fp) != nlen) break;
        for (int i = 0; i < nlen; ++i) {
            nbuf[i] = (char)tolower((unsigned char)(nbuf[i] ^ 0xF7u));
            if (nbuf[i] == '\\') nbuf[i] = '/';
        }
        nbuf[nlen] = '\0';
        if (fseek(fp, 12L, SEEK_CUR) != 0) break;
        if (out->count >= cap) {
            int ncap = cap * 2;
            char **tmp = (char **)realloc(out->names, (size_t)ncap * sizeof(char *));
            if (!tmp) break;
            out->names = tmp;
            cap = ncap;
        }
        out->names[out->count++] = strdup(nbuf);
        if (out->count > 20000) break;
    }
    fclose(fp);
    return out->count > 0;
}

static bool pak_has_entry(const ZlPakNames *pn, const char *rel) {
    if (!pn || pn->count <= 0) return false;
    char low[260];
    snprintf(low, sizeof(low), "%s", rel);
    for (char *p = low; *p; ++p) {
        *p = (*p == '\\') ? '/' : (char)tolower((unsigned char)*p);
    }
    for (int i = 0; i < pn->count; ++i) {
        if (strcmp(pn->names[i], low) == 0) return true;
    }
    return false;
}

static void record_missing(ZlValidationReport *out, const char *rel) {
    if (out->missing_count < ZL_MAX_MISSING_FILES) {
        snprintf(out->missing_files[out->missing_count], sizeof(out->missing_files[0]), "%s", rel);
    }
    out->missing_count++;
}

static bool has_asset(const char *root, const ZlPakNames *pn, const char *rel) {
    char tmp[ZL_PATH_MAX];
    if (zl_resolve_ci_file(root, rel, tmp, sizeof(tmp))) return true;
    return pak_has_entry(pn, rel);
}

void zl_validate_zuma_dir(const char *dir_path, ZlValidationReport *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!dir_path || !dir_path[0]) return;
    snprintf(out->root_dir, sizeof(out->root_dir), "%s", dir_path);
    zl_path_normalize_slashes(out->root_dir);

    if (!zl_dir_exists(out->root_dir)) return;
    out->dir_exists = true;

    find_zuma_exe(out->root_dir, out);

    char tmp[ZL_PATH_MAX];
    char bak_root[ZL_PATH_MAX] = { 0 };
    zl_resolve_ci_dir(out->root_dir, "bak", bak_root, sizeof(bak_root));

    ZlPakNames pak = { 0 };
    if (zl_resolve_ci_file(out->root_dir, "main.pak", tmp, sizeof(tmp))) {
        out->has_main_pak = pak_load_names(tmp, &pak);
        out->pak_entries = pak.count;
    }

    /* Check core Zuma signatures before running full canonical asset audit */
    bool has_levels_xml = has_asset(out->root_dir, &pak, "levels/levels.xml");
    bool has_images_dir = zl_resolve_ci_dir(out->root_dir, "images", tmp, sizeof(tmp));
    bool has_prop_xml   = has_asset(out->root_dir, &pak, "properties/resources.xml");
    bool has_bass       = zl_resolve_ci_file(out->root_dir, "bass.dll", tmp, sizeof(tmp));

    if (!out->has_exe || (!has_levels_xml && !out->has_main_pak && !has_images_dir)) {
        out->state = ZL_STATE_INVALID;
        pak_names_free(&pak);
        return;
    }

    /* Canonical vanilla assets required for a complete retail copy */
    static const char *const kRequired[] = {
        "bass.dll",
        "levels/levels.xml",
        "properties/resources.xml",
        "music/zuma.mo3",
        "fonts/Arial12Bold.txt",
        "fonts/Cancun12.txt",
        "fonts/NativeAlien48.txt",
        "images/baBallRed.gif",
        "images/baBallBlue.gif",
        "images/baBallGreen.gif",
        "images/baBallYellow.gif",
        "images/_ballalpha.gif",
        "images/mmscreen.jpg",
        "images/loadingscreen.jpg",
        "images/Menubar.jpg",
        "levels/spiral/spiral.dat",
        "levels/claw/claw.dat",
        "levels/riverbed/riverbed.dat",
        "levels/space/space.dat"
    };

    if (!has_bass) {
        /* Note: bass.dll lives next to Zuma.exe on disk, never inside main.pak */
        record_missing(out, "bass.dll");
    }
    for (size_t i = 1; i < sizeof(kRequired) / sizeof(kRequired[0]); ++i) {
        bool ok = has_asset(out->root_dir, &pak, kRequired[i]);
        if (!ok && bak_root[0]) {
            ok = zl_resolve_ci_file(bak_root, kRequired[i], tmp, sizeof(tmp));
        }
        if (!ok) {
            record_missing(out, kRequired[i]);
        }
    }

    /* Inspect edition markers */
    if (out->is_steam_container ||
        zl_stricmp(out->exe_name, "popcapgame1.exe") == 0 ||
        zl_resolve_ci_file(out->root_dir, "steam_api.dll", tmp, sizeof(tmp))) {
        out->edition = ZL_EDITION_STEAM;
    } else if (zl_resolve_ci_file(out->root_dir, "adlist.txt", tmp, sizeof(tmp)) ||
               zl_resolve_ci_file(out->root_dir, "launch.ini", tmp, sizeof(tmp))) {
        out->edition = ZL_EDITION_REALARCADE;
    } else if (out->is_upx) {
        out->edition = ZL_EDITION_POPCAP_DIRECT;
    } else if (zl_resolve_ci_file(out->root_dir, "zumares.dll", tmp, sizeof(tmp))) {
        out->edition = ZL_EDITION_GAMEHOUSE;
    } else {
        char exe_full[ZL_PATH_MAX];
        zl_path_join(exe_full, sizeof(exe_full), out->root_dir, out->exe_name);
        int lnk = 0;
        bool p = false, s = false, u = false;
        if (zl_pe_inspect_exe(exe_full, &p, &s, &u, &lnk) && lnk >= 8) {
            out->edition = ZL_EDITION_POPCAP_DIRECT;
        } else {
            out->edition = ZL_EDITION_GAMEHOUSE;
        }
    }
    snprintf(out->edition_name, sizeof(out->edition_name), "%s", zl_edition_label(out->edition));

    out->has_modules_dir = zl_resolve_ci_dir(out->root_dir, "modules", tmp, sizeof(tmp));
    out->has_bak = zl_resolve_ci_dir(out->root_dir, "bak", tmp, sizeof(tmp));
    out->has_bak_fullgame_flag = zl_resolve_ci_file(out->root_dir, "bak/.fullgame_deployed", tmp, sizeof(tmp));
    out->has_extras_dir = zl_resolve_ci_dir(out->root_dir, "extras", tmp, sizeof(tmp));

    (void)has_prop_xml;
    pak_names_free(&pak);

    if (out->missing_count > 0) {
        out->state = ZL_STATE_MISSING_ASSETS;
        return;
    }

    bool has_overlay_xml = zl_resolve_ci_file(out->root_dir, "properties/overlay.xml", tmp, sizeof(tmp));
    bool has_trans_xml   = zl_resolve_ci_file(out->root_dir, "properties/transitions.xml", tmp, sizeof(tmp));
    bool has_overunder   = zl_resolve_ci_dir(out->root_dir, "levels/overunder", tmp, sizeof(tmp));

    if (out->is_pe_patched || out->has_modules_dir) {
        if (out->has_bak_fullgame_flag || has_overlay_xml || has_trans_xml || has_overunder) {
            out->state = ZL_STATE_PATCHED_FULL;
        } else {
            out->state = ZL_STATE_PATCHED_ONLY;
        }
    } else {
        out->state = ZL_STATE_VANILLA;
    }
}

int zl_probe_nearby_zuma_dirs(const char *dir_path, ZlNearbyCandidate *out_cands, int max_cands) {
    if (!dir_path || !dir_path[0] || !out_cands || max_cands <= 0) return 0;
    int found = 0;

    /* 1. Check parent directory (1 level up) */
    char parent[ZL_PATH_MAX];
    zl_path_dirname(dir_path, parent, sizeof(parent));
    if (parent[0] && strcmp(parent, dir_path) != 0 && zl_dir_exists(parent)) {
        ZlValidationReport rep;
        zl_validate_zuma_dir(parent, &rep);
        if (rep.state != ZL_STATE_INVALID) {
            snprintf(out_cands[found].path, sizeof(out_cands[found].path), "%s", rep.root_dir);
            out_cands[found].is_parent = true;
            out_cands[found].report = rep;
            found++;
        }
    }

    if (!zl_dir_exists(dir_path) || found >= max_cands) return found;

    /* 2. Check immediate subdirectories (1 level down) */
#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), dir_path, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
            if (found >= max_cands) break;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), dir_path, fd.cFileName);
            ZlValidationReport rep;
            zl_validate_zuma_dir(sub, &rep);
            if (rep.state != ZL_STATE_INVALID) {
                snprintf(out_cands[found].path, sizeof(out_cands[found].path), "%s", rep.root_dir);
                out_cands[found].is_parent = false;
                out_cands[found].report = rep;
                found++;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && found < max_cands) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), dir_path, de->d_name);
            if (!zl_dir_exists(sub)) continue;
            ZlValidationReport rep;
            zl_validate_zuma_dir(sub, &rep);
            if (rep.state != ZL_STATE_INVALID) {
                snprintf(out_cands[found].path, sizeof(out_cands[found].path), "%s", rep.root_dir);
                out_cands[found].is_parent = false;
                out_cands[found].report = rep;
                found++;
            }
        }
        closedir(d);
    }
#endif
    return found;
}
