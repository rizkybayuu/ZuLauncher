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
        case ZL_STATE_RESIDUAL_DIRTY: return "Unclean Root (Residual Mod/Patch Files)";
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
        if (memcmp(sname, ".zdata", 6) == 0 || memcmp(sname, ".zldr", 5) == 0 ||
            memcmp(sname, ".zres", 5) == 0  || memcmp(sname, ".zabi", 5) == 0) {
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

static bool has_ci_ext_val(const char *s, const char *ext) {
    size_t sl = strlen(s), el = strlen(ext);
    return sl >= el && zl_stricmp(s + sl - el, ext) == 0;
}

#ifndef _WIN32
static bool dir_has_ci_duplicates(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return false;
    char *names[256];
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < 256) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        names[n++] = strdup(de->d_name);
    }
    closedir(d);
    bool dup = false;
    for (int i = 0; i < n && !dup; ++i) {
        for (int j = i + 1; j < n; ++j) {
            if (zl_stricmp(names[i], names[j]) == 0) {
                dup = true;
                break;
            }
        }
    }
    for (int i = 0; i < n; ++i) free(names[i]);
    return dup;
}
#endif

static bool ci_contains_val(const char *hay, size_t hay_len, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    if (nl > hay_len) return false;
    for (size_t i = 0; i + nl <= hay_len; ++i) {
        size_t j = 0;
        while (j < nl && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nl) return true;
    }
    return false;
}

static bool file_contains_any_ci(const char *path, size_t max_bytes, const char *const *needles, int count) {
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!zl_read_file_alloc(path, &buf, &len, max_bytes) || !buf) {
        /* Fallback for files > max_bytes: read first chunk only */
        FILE *f = fopen(path, "rb");
        if (!f) return false;
        buf = (uint8_t *)malloc(max_bytes);
        if (!buf) { fclose(f); return false; }
        len = fread(buf, 1, max_bytes, f);
        fclose(f);
    }
    bool hit = false;
    for (int i = 0; i < count; ++i) {
        if (ci_contains_val((const char *)buf, len, needles[i])) {
            hit = true;
            break;
        }
    }
    free(buf);
    return hit;
}

static bool levels_xml_is_compleluxe(const char *levels_xml_path) {
    static const char *const kMarkers[] = {
        "<Variant", "tzompantli", "colorramp=", "opacity=", "blend="
    };
    return file_contains_any_ci(levels_xml_path, 131072u, kMarkers, (int)(sizeof(kMarkers) / sizeof(kMarkers[0])));
}

static bool levels_xml_is_zuluxer(const char *levels_xml_path) {
    static const char *const kMarkers[] = {
        "Spiral of Nerfetari", "pyramidbg", "spiralbgv23", "spiralbgv47"
    };
    return file_contains_any_ci(levels_xml_path, 131072u, kMarkers, (int)(sizeof(kMarkers) / sizeof(kMarkers[0])));
}

bool zl_mod_requires_zuluxer(const char *mod_dir) {
    if (!mod_dir || !mod_dir[0]) return false;
    char tmp[ZL_PATH_MAX];
    if (zl_resolve_ci_file(mod_dir, "images/zumaluxorlogo.png", tmp, sizeof(tmp)) ||
        zl_resolve_ci_file(mod_dir, "images/zumaluxorlogo.jpg", tmp, sizeof(tmp))) {
        return true;
    }
    if (zl_resolve_ci_file(mod_dir, "levels/levels.xml", tmp, sizeof(tmp)) &&
        levels_xml_is_zuluxer(tmp)) {
        return true;
    }
    if (zl_resolve_ci_file(mod_dir, "properties/resources_extra.xml", tmp, sizeof(tmp))) {
        static const char *const kRx[] = { "id=\"BLUE_BALL\"", "id=\"BLACK_BALL\"", "rows=\"32\"" };
        if (file_contains_any_ci(tmp, 65536u, &kRx[0], 1) &&
            file_contains_any_ci(tmp, 65536u, &kRx[1], 1) &&
            file_contains_any_ci(tmp, 65536u, &kRx[2], 1)) {
            return true;
        }
    }
    return false;
}

bool zl_mod_requires_zucompleluxe(const char *mod_dir) {
    if (!mod_dir || !mod_dir[0]) return false;
    char lxp[ZL_PATH_MAX];
    if (zl_resolve_ci_file(mod_dir, "levels/levels.xml", lxp, sizeof(lxp))) {
        if (levels_xml_is_compleluxe(lxp)) return true;
    }
    char ov[ZL_PATH_MAX];
    if (zl_resolve_ci_file(mod_dir, "properties/overlay.xml", ov, sizeof(ov)) ||
        zl_resolve_ci_file(mod_dir, "properties/transitions.xml", ov, sizeof(ov)) ||
        zl_resolve_ci_file(mod_dir, "levels/blackswirley/overlay.webp", ov, sizeof(ov))) {
        return true;
    }
    return false;
}

static bool dir_has_any_dll(const char *mod_dir) {
    if (!mod_dir || !zl_dir_exists(mod_dir)) return false;
    bool found = false;
#ifdef _WIN32
    char pat[ZL_PATH_MAX];
    zl_path_join(pat, sizeof(pat), mod_dir, "*.dll");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { found = true; break; }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(mod_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (has_ci_ext_val(de->d_name, ".dll")) { found = true; break; }
        }
        closedir(d);
    }
#endif
    return found;
}

static bool dir_is_nonempty(const char *dir) {
    if (!dir || !zl_dir_exists(dir)) return false;
    bool nonempty = false;
#ifdef _WIN32
    char pat[ZL_PATH_MAX];
    zl_path_join(pat, sizeof(pat), dir, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(fd.cFileName, ".") != 0 && strcmp(fd.cFileName, "..") != 0) {
                nonempty = true;
                break;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..") != 0) {
                nonempty = true;
                break;
            }
        }
        closedir(d);
    }
#endif
    return nonempty;
}

static bool is_vanilla_level_dir_val(const char *name) {
    static const char *const kVanillaLevels[] = {
        "blackswirley", "claw", "coaster", "groovefest", "inversespiral",
        "longrange", "loopy", "overunder", "riverbed", "serpents",
        "snakepit", "space", "spaceinvaders", "spiral", "squaresville",
        "targetglyph", "tiltspiral", "triangle", "tripleblackswirley", "tripleserpent",
        "triplesnakepit", "tunnellevel", "turnaround", "underover", "warshak"
    };
    if (!name || !name[0]) return false;
    for (size_t i = 0; i < sizeof(kVanillaLevels) / sizeof(kVanillaLevels[0]); ++i) {
        if (zl_stricmp(name, kVanillaLevels[i]) == 0) return true;
    }
    return false;
}

static int check_levels_leftover_cb(const ZlWalkEntry *ent, void *ctx) {
    bool *found = (bool *)ctx;
    if (*found) return 1;
    if (ent->is_dir) {
        if (strchr(ent->rel_path, '/') == NULL) {
            if (!is_vanilla_level_dir_val(ent->rel_path) &&
                zl_stricmp(ent->rel_path, "perm_thumbnails") != 0 &&
                zl_stricmp(ent->rel_path, "cached_thumbnails") != 0) {
                *found = true;
                return 1;
            }
        }
        return 0;
    }
    const char *leaf = zl_path_basename(ent->rel_path);
    if (has_ci_ext_val(leaf, ".webp") || zl_stricmp(leaf, "overlay.png") == 0) {
        *found = true;
        return 1;
    }
    return 0;
}

static bool has_root_compleluxe_leftovers(const char *root_dir) {
    char tmp[ZL_PATH_MAX];
    if (zl_resolve_ci_file(root_dir, "properties/overlay.xml", tmp, sizeof(tmp)) ||
        zl_resolve_ci_file(root_dir, "properties/transitions.xml", tmp, sizeof(tmp)) ||
        zl_resolve_ci_file(root_dir, "levels/levels_zcplx.xml", tmp, sizeof(tmp)) ||
        zl_resolve_ci_dir(root_dir, "blackswirley", tmp, sizeof(tmp))) {
        return true;
    }
    char levels_dir[ZL_PATH_MAX];
    if (!zl_resolve_ci_dir(root_dir, "levels", levels_dir, sizeof(levels_dir))) {
        return false;
    }
    bool found = false;
    zl_walk_dir(levels_dir, check_levels_leftover_cb, &found);
    if (found) return true;
#ifndef _WIN32
    if (dir_has_ci_duplicates(levels_dir)) return true;
    DIR *ld = opendir(levels_dir);
    if (ld) {
        struct dirent *de;
        while ((de = readdir(ld)) != NULL && !found) {
            if (de->d_name[0] == '.') continue;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), levels_dir, de->d_name);
            if (zl_dir_exists(sub) && dir_has_ci_duplicates(sub)) {
                found = true;
            }
        }
        closedir(ld);
    }
#endif
    return found;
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
    char partner_path[ZL_PATH_MAX] = { 0 };
    zl_resolve_ci_file(out->root_dir, "properties/partner.xml", partner_path, sizeof(partner_path));
    if (!partner_path[0] && bak_root[0]) {
        zl_resolve_ci_file(bak_root, "properties/partner.xml", partner_path, sizeof(partner_path));
    }

    static const char *const kRealMarkers[] = { "real.com", "realone", "realarcade" };
    static const char *const kPopcapMarkers[] = { "popcap.com" };
    static const char *const kGhMarkers[] = { "gamehouse.com" };

    if (out->is_steam_container ||
        zl_stricmp(out->exe_name, "popcapgame1.exe") == 0 ||
        zl_resolve_ci_file(out->root_dir, "steam_api.dll", tmp, sizeof(tmp))) {
        out->edition = ZL_EDITION_STEAM;
    } else if (zl_resolve_ci_file(out->root_dir, "adlist.txt", tmp, sizeof(tmp)) ||
               zl_resolve_ci_file(out->root_dir, "launch.ini", tmp, sizeof(tmp)) ||
               (partner_path[0] && file_contains_any_ci(partner_path, 8192u, kRealMarkers, 3))) {
        out->edition = ZL_EDITION_REALARCADE;
    } else if (out->is_upx ||
               zl_resolve_ci_file(out->root_dir, "drm.xml.bin", tmp, sizeof(tmp)) ||
               zl_resolve_ci_file(out->root_dir, "PopUninstall.exe", tmp, sizeof(tmp)) ||
               (partner_path[0] && file_contains_any_ci(partner_path, 8192u, kPopcapMarkers, 1))) {
        out->edition = ZL_EDITION_POPCAP_DIRECT;
    } else if (zl_resolve_ci_file(out->root_dir, "zumares.dll", tmp, sizeof(tmp)) ||
               (partner_path[0] && file_contains_any_ci(partner_path, 8192u, kGhMarkers, 1))) {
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

    char mod_dir_path[ZL_PATH_MAX] = { 0 };
    out->has_modules_dir = zl_resolve_ci_dir(out->root_dir, "modules", mod_dir_path, sizeof(mod_dir_path)) &&
                           dir_has_any_dll(mod_dir_path);
    bool has_zl_dll = out->has_modules_dir &&
                      zl_resolve_ci_file(mod_dir_path, "zumaluxorport.dll", tmp, sizeof(tmp));
    bool has_zl_manifest = zl_resolve_ci_file(out->root_dir, "bak/.zl_deployed_manifest.txt", tmp, sizeof(tmp));
    bool has_luxor_logo = zl_resolve_ci_file(out->root_dir, "images/zumaluxorlogo.png", tmp, sizeof(tmp)) ||
                          zl_resolve_ci_file(out->root_dir, "images/zumaluxorlogo.jpg", tmp, sizeof(tmp));
    out->has_bak = zl_resolve_ci_dir(out->root_dir, "bak", tmp, sizeof(tmp));
    out->has_bak_fullgame_flag = zl_resolve_ci_file(out->root_dir, "bak/.fullgame_deployed", tmp, sizeof(tmp));
    out->has_extras_dir = zl_resolve_ci_dir(out->root_dir, "extras", tmp, sizeof(tmp));

    char lxp[ZL_PATH_MAX] = { 0 };
    if (zl_resolve_ci_file(out->root_dir, "levels/levels.xml", lxp, sizeof(lxp))) {
        out->has_compleluxe_levels_xml = levels_xml_is_compleluxe(lxp);
        out->has_zuluxer_levels_xml = levels_xml_is_zuluxer(lxp);
    }
    out->is_zuluxer = has_zl_dll || has_zl_manifest || has_luxor_logo || out->has_zuluxer_levels_xml;
    if (out->has_modules_dir && !out->is_zuluxer) {
        if (!zl_resolve_ci_file(mod_dir_path, "zumawebploader.dll", tmp, sizeof(tmp)) &&
            !zl_resolve_ci_file(mod_dir_path, "zumaoverlay.dll", tmp, sizeof(tmp))) {
            out->is_lite_patched = true;
        }
    }
    out->has_zumatest_log = zl_resolve_ci_file(out->root_dir, "zumatest.log", tmp, sizeof(tmp));

    char cust_dir[ZL_PATH_MAX] = { 0 };
    bool has_customres = zl_resolve_ci_dir(out->root_dir, "imagescustomres", cust_dir, sizeof(cust_dir)) &&
                         dir_is_nonempty(cust_dir);
    bool has_zc_ini = zl_resolve_ci_file(out->root_dir, "properties/zucomplexconf.ini", tmp, sizeof(tmp)) ||
                      zl_resolve_ci_file(out->root_dir, "properties/zucomplexconf.inf", tmp, sizeof(tmp)) ||
                      zl_resolve_ci_file(out->root_dir, "properties/resources_extra.xml", tmp, sizeof(tmp));
    bool has_bak_manifest = zl_resolve_ci_file(out->root_dir, "bak/.zc_deployed_manifest.txt", tmp, sizeof(tmp)) ||
                            has_zl_manifest ||
                            out->has_bak_fullgame_flag;
    bool has_fg_leftovers = has_root_compleluxe_leftovers(out->root_dir);

    out->has_residual_files = out->has_compleluxe_levels_xml || out->has_zuluxer_levels_xml ||
                              has_customres || has_zc_ini || has_bak_manifest || has_fg_leftovers || has_luxor_logo;

    (void)has_prop_xml;
    pak_names_free(&pak);

    if (out->missing_count > 0) {
        out->state = ZL_STATE_MISSING_ASSETS;
        return;
    }

    bool has_tzompantli  = zl_resolve_ci_dir(out->root_dir, "levels/tzompantli", tmp, sizeof(tmp));
    bool has_dummy_lvl   = zl_resolve_ci_dir(out->root_dir, "levels/dummy", tmp, sizeof(tmp));
    bool has_fg_overlay  = zl_resolve_ci_file(out->root_dir, "levels/blackswirley/overlay.webp", tmp, sizeof(tmp)) ||
                           zl_resolve_ci_file(out->root_dir, "levels/blackswirley/overlay.png", tmp, sizeof(tmp));
    bool has_fg_mm       = zl_resolve_ci_file(out->root_dir, "imagescustomres/mmscreen.webp", tmp, sizeof(tmp)) ||
                           zl_resolve_ci_file(out->root_dir, "imagescustomres/loadingscreen.webp", tmp, sizeof(tmp)) ||
                           zl_resolve_ci_dir(out->root_dir, "imagescustomres/transitions", tmp, sizeof(tmp));
    bool has_zl_bak_mo3  = zl_resolve_ci_file(out->root_dir, "bak/music/zuma.mo3", tmp, sizeof(tmp));

    if (out->is_pe_patched || out->has_modules_dir) {
        if (out->is_zuluxer) {
            if (out->has_zuluxer_levels_xml || has_zl_manifest || has_luxor_logo || has_zl_bak_mo3) {
                out->state = ZL_STATE_PATCHED_FULL;
            } else {
                out->state = ZL_STATE_PATCHED_ONLY;
            }
        } else if (out->has_bak_fullgame_flag || out->has_compleluxe_levels_xml ||
                   has_tzompantli || has_dummy_lvl || has_fg_overlay || has_fg_mm) {
            out->state = ZL_STATE_PATCHED_FULL;
        } else {
            out->state = ZL_STATE_PATCHED_ONLY;
        }
    } else if (out->has_residual_files) {
        out->state = ZL_STATE_RESIDUAL_DIRTY;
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
