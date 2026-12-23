#define _POSIX_C_SOURCE 200809L
#include "zl_migrator.h"
#include "zl_version.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static void emit_log(zl_log_fn logger, void *ctx, const char *fmt, ...) {
    if (!logger) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    logger(buf, ctx);
}

static const char *const kPatchGenImages[] = {
    "baDotz_extra.gif", "baSymbol.jpg", "baDotSymbol.jpg", "_baSymbol.jpg", "_baDotSymbol.jpg",
    "zumacompleluxelogo.png", "DialogButtonLocked.jpg", "_Dialogbuttonlocked.gif",
    "advtemple5_tut.jpg", "advdoor5.jpg", "advtemple5.jpg", "_advtemple5.gif",
    "helpback_dev.jpg", "helpfront_dev.jpg", "_helpfront_dev.gif",
    "tut_mouse_m.jpg", "tut_mouse_m_.jpg", "outscreen.jpg",
    "MenuButtonGlow.png", "MenuButtonMask.png",
    "baBallOrange.gif", "baBallOrange.png", "baBallOrange.jpg",
    "baBallNavy.gif",   "baBallNavy.png",   "baBallNavy.jpg",
    "baBallCyan.gif",   "baBallCyan.png",   "baBallCyan.jpg",
    "baBallBlack.gif",  "baBallBlack.png",  "baBallBlack.jpg",
    "baBallCream.gif",  "baBallCream.png",  "baBallCream.jpg",
    "baBallBrown.gif",  "baBallBrown.png",  "baBallBrown.jpg",
    "baAccuracyOrange.gif", "baBackwardsOrange.gif", "baBombOrange.gif", "baLightOrange.gif", "baSlowOrange.gif",
    "baAccuracyNavy.gif",   "baBackwardsNavy.gif",   "baBombNavy.gif",   "baLightNavy.gif",   "baSlowNavy.gif",
    "baAccuracyCyan.gif",   "baBackwardsCyan.gif",   "baBombCyan.gif",   "baLightCyan.gif",   "baSlowCyan.gif",
    "baAccuracyBlack.gif",  "baBackwardsBlack.gif",  "baBombBlack.gif",  "baLightBlack.gif",  "baSlowBlack.gif",
    "baAccuracyCream.gif",  "baBackwardsCream.gif",  "baBombCream.gif",  "baLightCream.gif",  "baSlowCream.gif",
    "baAccuracyBrown.gif",  "baBackwardsBrown.gif",  "baBombBrown.gif",  "baLightBrown.gif",  "baSlowBrown.gif"
};

static bool is_patch_gen_image(const char *rel) {
    if (zl_stricmp(rel, "images/") == 0) return false;
    if (strncmp(rel, "images/", 7) != 0 && strncmp(rel, "IMAGES/", 7) != 0) {
        /* Case-insensitive check for "images/" prefix */
        if (strlen(rel) < 8) return false;
        char pref[8];
        memcpy(pref, rel, 7);
        pref[7] = '\0';
        if (zl_stricmp(pref, "images/") != 0) return false;
    }
    const char *fname = rel + 7;
    if (strchr(fname, '/')) return false;
    for (size_t i = 0; i < sizeof(kPatchGenImages) / sizeof(kPatchGenImages[0]); ++i) {
        if (zl_stricmp(fname, kPatchGenImages[i]) == 0) return true;
    }
    /* Menubar slice PNGs generated procedurally in Patch-Only */
    char low[128];
    snprintf(low, sizeof(low), "%s", fname);
    for (char *p = low; *p; ++p) *p = (char)tolower((unsigned char)*p);
    if ((strncmp(low, "menubar", 7) == 0 || strncmp(low, "_menubar", 8) == 0) &&
        strstr(low, ".png") != NULL) {
        return true;
    }
    return false;
}

static bool has_ci_prefix(const char *s, const char *pref) {
    size_t pl = strlen(pref);
    if (strlen(s) < pl) return false;
    for (size_t i = 0; i < pl; ++i) {
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)pref[i])) return false;
    }
    return true;
}

static bool has_ci_ext(const char *s, const char *ext) {
    size_t sl = strlen(s), el = strlen(ext);
    return sl >= el && zl_stricmp(s + sl - el, ext) == 0;
}

static bool is_vanilla_level_dir_name(const char *name) {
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

static bool is_compleluxe_level_overlay_file(const char *rel) {
    if (!has_ci_prefix(rel, "levels/")) return false;
    const char *sub = rel + 7;
    if (!sub[0] || has_ci_prefix(sub, "cached_thumbnails/")) return false;

    const char *sl = strchr(sub, '/');
    if (!sl) {
        return zl_stricmp(sub, "levels.xml") == 0 || zl_stricmp(sub, "levels_zcplx.xml") == 0;
    }

    char top[128];
    size_t tl = (size_t)(sl - sub);
    if (tl == 0 || tl >= sizeof(top)) return false;
    memcpy(top, sub, tl);
    top[tl] = '\0';

    if (zl_stricmp(top, "perm_thumbnails") == 0) {
        const char *leaf = zl_path_basename(rel);
        char stem[128];
        snprintf(stem, sizeof(stem), "%s", leaf);
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';
        return !is_vanilla_level_dir_name(stem);
    }

    if (!is_vanilla_level_dir_name(top)) {
        return true;
    }

    const char *leaf = zl_path_basename(rel);
    if (has_ci_ext(leaf, ".webp")) return true;
    if (zl_stricmp(leaf, "overlay.png") == 0 || zl_stricmp(leaf, "overlay.webp") == 0) return true;
    if (has_ci_prefix(leaf, "sprite") && (has_ci_ext(leaf, ".png") || has_ci_ext(leaf, ".webp"))) return true;
    if (zl_stricmp(top, "tripleserpent") != 0 &&
        has_ci_prefix(leaf, "_tunnel") && (has_ci_ext(leaf, ".jpg") || has_ci_ext(leaf, ".png"))) {
        return true;
    }
    if (zl_stricmp(top, "serpents") != 0 &&
        has_ci_prefix(leaf, "_quake") &&
        (has_ci_ext(leaf, ".gif") || has_ci_ext(leaf, ".jpg") || has_ci_ext(leaf, ".png"))) {
        return true;
    }
    return false;
}

static bool files_identical(const char *a, const char *b) {
    return zl_files_equal(a, b);
}

static bool is_fullgame_customres_rel(const char *rel) {
    if (!has_ci_prefix(rel, "imagescustomres/")) return false;
    const char *sub = rel + 16;
    if (has_ci_prefix(sub, "transitions/")) return true;
    static const char *const kFullGameCustomRes[] = {
        "loadingscreen.webp", "loadingscreen.png",
        "mmscreen.webp", "mmscreen.png",
        "mmbutton.png", "mmbutton_trigger.jpg",
        "mmmoregamesbutton.png", "mmquitbutton.png",
        "loaderbar.jpg", "_loaderbar.jpg"
    };
    for (size_t i = 0; i < sizeof(kFullGameCustomRes) / sizeof(kFullGameCustomRes[0]); ++i) {
        if (zl_stricmp(sub, kFullGameCustomRes[i]) == 0) return true;
    }
    return false;
}

static bool file_contains_ci_small(const char *path, size_t max_bytes, const char *needle) {
    if (!path || !needle || !needle[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t *buf = (uint8_t *)malloc(max_bytes + 1u);
    if (!buf) { fclose(f); return false; }
    size_t len = fread(buf, 1, max_bytes, f);
    fclose(f);
    buf[len] = '\0';
    size_t nl = strlen(needle);
    bool hit = false;
    for (size_t i = 0; i + nl <= len; ++i) {
        size_t j = 0;
        while (j < nl && tolower((unsigned char)buf[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nl) { hit = true; break; }
    }
    free(buf);
    return hit;
}

static bool layout_xml_is_fullgame(const char *path) {
    return file_contains_ci_small(path, 65536u, "<CompositeButton") ||
           file_contains_ci_small(path, 4096u, "fixed hardcoded Full-Game") ||
           file_contains_ci_small(path, 4096u, "scaled for 1200x675");
}

static bool span_contains_ci(const char *buf, size_t len, const char *needle) {
    if (!buf || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    if (len < nl) return false;
    for (size_t i = 0; i + nl <= len; ++i) {
        size_t j = 0;
        while (j < nl && tolower((unsigned char)buf[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nl) return true;
    }
    return false;
}

static bool write_resources_extra_without_mmbutton(const char *src_xml, const char *dst_xml) {
    if (!src_xml || !dst_xml) return false;
    uint8_t *raw = NULL;
    size_t raw_len = 0;
    if (!zl_read_file_alloc(src_xml, &raw, &raw_len, 4u * 1024u * 1024u) || !raw) {
        return false;
    }
    char *out = (char *)malloc(raw_len + 1u);
    if (!out) {
        free(raw);
        return false;
    }
    size_t out_len = 0;
    size_t pos = 0;
    while (pos < raw_len) {
        size_t line_start = pos;
        while (pos < raw_len && raw[pos] != '\n') pos++;
        if (pos < raw_len && raw[pos] == '\n') pos++;
        size_t line_len = pos - line_start;
        const char *line = (const char *)(raw + line_start);
        bool is_mmbtn = span_contains_ci(line, line_len, "<Image") &&
                        (span_contains_ci(line, line_len, "id=\"MM_BUTTON\"") ||
                         span_contains_ci(line, line_len, "id=\"MM_BUTTON_TRIGGER\""));
        if (!is_mmbtn) {
            memcpy(out + out_len, line, line_len);
            out_len += line_len;
        }
    }
    free(raw);

    char parent[ZL_PATH_MAX];
    zl_path_dirname(dst_xml, parent, sizeof(parent));
    if (parent[0]) zl_mkdir_p(parent);
    bool ok = zl_write_bytes(dst_xml, out, out_len);
    free(out);
    return ok;
}

static bool dir_has_mmbutton_asset(const char *dir) {
    char probe[ZL_PATH_MAX];
    return zl_resolve_ci_file(dir, "imagescustomres/mmbutton.png", probe, sizeof(probe)) ||
           zl_resolve_ci_file(dir, "images/mmbutton.png", probe, sizeof(probe));
}

static void propagate_full_rxml_to_mod_if_needed(const char *mod_sub, const char *patch_rxml) {
    char rxml_existing[ZL_PATH_MAX];
    if (!dir_has_mmbutton_asset(mod_sub)) return;
    if (zl_resolve_ci_file(mod_sub, "properties/resources_extra.xml", rxml_existing, sizeof(rxml_existing))) return;
    char dst[ZL_PATH_MAX];
    zl_path_join(dst, sizeof(dst), mod_sub, "properties/resources_extra.xml");
    zl_copy_file(patch_rxml, dst);
}

bool zl_sanitize_patch_resources_extra(const char *game_root, const char *patch_dir) {
    if (!patch_dir || !patch_dir[0]) return false;
    char patch_rxml[ZL_PATH_MAX];
    if (!zl_resolve_ci_file(patch_dir, "properties/resources_extra.xml", patch_rxml, sizeof(patch_rxml))) {
        return false;
    }
    if (!file_contains_ci_small(patch_rxml, 262144u, "id=\"MM_BUTTON\"") &&
        !file_contains_ci_small(patch_rxml, 262144u, "id=\"MM_BUTTON_TRIGGER\"")) {
        return false;
    }
    if (dir_has_mmbutton_asset(patch_dir)) {
        return false; /* Self-contained patch already provides mmbutton.png */
    }

    if (game_root && game_root[0]) {
        char mods_base[ZL_PATH_MAX];
        if (zl_resolve_ci_dir(game_root, ZL_MODS_REL, mods_base, sizeof(mods_base))) {
#ifdef _WIN32
            char pat[ZL_PATH_MAX];
            snprintf(pat, sizeof(pat), "%s\\*", mods_base);
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA(pat, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                    char mod_sub[ZL_PATH_MAX];
                    zl_path_join(mod_sub, sizeof(mod_sub), mods_base, fd.cFileName);
                    propagate_full_rxml_to_mod_if_needed(mod_sub, patch_rxml);
                } while (FindNextFileA(h, &fd));
                FindClose(h);
            }
#else
            DIR *d = opendir(mods_base);
            if (d) {
                struct dirent *de;
                while ((de = readdir(d)) != NULL) {
                    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
                    char mod_sub[ZL_PATH_MAX];
                    zl_path_join(mod_sub, sizeof(mod_sub), mods_base, de->d_name);
                    if (!zl_dir_exists(mod_sub)) continue;
                    propagate_full_rxml_to_mod_if_needed(mod_sub, patch_rxml);
                }
                closedir(d);
            }
#endif
        }
    }

    return write_resources_extra_without_mmbutton(patch_rxml, patch_rxml);
}

static bool is_patch_only_rel(const char *rel, const char *exe_name) {
    if (exe_name && exe_name[0] && zl_stricmp(rel, exe_name) == 0) return true;
    if (has_ci_prefix(rel, "modules/")) return true;
    if (has_ci_prefix(rel, "imagescustomres/")) return !is_fullgame_customres_rel(rel);
    if (zl_stricmp(rel, "properties/zucomplexconf.ini") == 0) return true;
    if (zl_stricmp(rel, "properties/zucomplexconf.inf") == 0) return true;
    if (zl_stricmp(rel, "properties/layout.xml") == 0) return true;
    if (zl_stricmp(rel, "properties/overlay.xml") == 0) return true;
    if (zl_stricmp(rel, "properties/transitions.xml") == 0) return true;
    if (zl_stricmp(rel, "properties/resources_extra.xml") == 0) return true;
    if (zl_stricmp(rel, "properties/resources.xml") == 0) return true;
    if (zl_stricmp(rel, "zuma_android_reg.ini") == 0) return true;
    if (is_patch_gen_image(rel)) return true;
    return false;
}

/* ---------- Scenario 4 Split: Stage Dir vs Clean Vanilla Dir ---------- */

typedef struct {
    const char *vanilla_dir;
    const char *stage_dir;
    const char *patch_dst;
    const char *mod_dst;
    const char *exe_name;
    bool        is_full_game;
    int         patch_files;
    int         mod_files;
    bool        ok;
} ZlSplitCtx;

static int split_stage_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlSplitCtx *s = (ZlSplitCtx *)ctx;
    if (ent->is_dir) return 0;
    const char *rel = ent->rel_path;

    /* Skip runtime/backup/log artifacts */
    if (has_ci_prefix(rel, "bak/") || zl_stricmp(rel, "bak") == 0) return 0;
    if (has_ci_prefix(rel, "extras/") || zl_stricmp(rel, "extras") == 0) return 0;
    if (has_ci_prefix(rel, "userdata/")) return 0;
    if (zl_stricmp(rel, "zumatest.log") == 0 || zl_stricmp(rel, "crash.txt") == 0) return 0;
    if (zl_stricmp(rel, "properties/resources.xml.bak") == 0) return 0;

    char stage_f[ZL_PATH_MAX];
    zl_path_join(stage_f, sizeof(stage_f), s->stage_dir, rel);

    /* Check if identical to clean vanilla file (skip untouched vanilla copies) */
    char van_f[ZL_PATH_MAX];
    if (zl_resolve_ci_file(s->vanilla_dir, rel, van_f, sizeof(van_f))) {
        if (files_identical(stage_f, van_f)) {
            return 0;
        }
    }

    /* Split Full-Game composite main menu button definitions out of Patch-Only resources_extra.xml */
    if (s->is_full_game && zl_stricmp(rel, "properties/resources_extra.xml") == 0 &&
        file_contains_ci_small(stage_f, 262144u, "id=\"MM_BUTTON\"")) {
        char mod_rxml[ZL_PATH_MAX], patch_rxml[ZL_PATH_MAX];
        zl_path_join(mod_rxml, sizeof(mod_rxml), s->mod_dst, "properties/resources_extra.xml");
        zl_path_join(patch_rxml, sizeof(patch_rxml), s->patch_dst, "properties/resources_extra.xml");
        if (!zl_copy_file(stage_f, mod_rxml) ||
            !write_resources_extra_without_mmbutton(stage_f, patch_rxml)) {
            s->ok = false;
            return -1;
        }
        s->mod_files++;
        s->patch_files++;
        return 0;
    }

    /* Route Full-Game exclusive UI overlays/layout to Mod bucket when Full-Game mode is active */
    if (s->is_full_game &&
        (is_fullgame_customres_rel(rel) ||
         (zl_stricmp(rel, "properties/layout.xml") == 0 && layout_xml_is_fullgame(stage_f)))) {
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), s->mod_dst, rel);
        if (!zl_copy_file(stage_f, dst)) {
            s->ok = false;
            return -1;
        }
        s->mod_files++;
        return 0;
    }

    if (is_patch_only_rel(rel, s->exe_name)) {
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), s->patch_dst, rel);
        if (!zl_copy_file(stage_f, dst)) {
            s->ok = false;
            return -1;
        }
        s->patch_files++;
        return 0;
    }

    if (s->is_full_game) {
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), s->mod_dst, rel);
        if (!zl_copy_file(stage_f, dst)) {
            s->ok = false;
            return -1;
        }
        s->mod_files++;
        return 0;
    }

    /* Any other modified asset in Patch-Only goes into Patch bucket */
    char dst[ZL_PATH_MAX];
    zl_path_join(dst, sizeof(dst), s->patch_dst, rel);
    if (!zl_copy_file(stage_f, dst)) {
        s->ok = false;
        return -1;
    }
    s->patch_files++;
    return 0;
}

bool zl_split_staged_zucompleluxe(
    const char *vanilla_dir,
    const char *stage_dir,
    bool is_full_game,
    const char *patch_name,
    const char *mod_name,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!vanilla_dir || !stage_dir || !patch_name || !patch_name[0]) return false;

    ZlValidationReport van_rep;
    zl_validate_zuma_dir(vanilla_dir, &van_rep);
    if (!van_rep.has_exe) {
        emit_log(logger, log_ctx, "[ERROR] Clean Vanilla executable missing during split.");
        return false;
    }

    char patch_base[ZL_PATH_MAX], patch_dst[ZL_PATH_MAX], mod_dst[ZL_PATH_MAX];
    zl_path_join(patch_base, sizeof(patch_base), vanilla_dir, ZL_PATCH_REL);
    zl_path_join(patch_dst, sizeof(patch_dst), patch_base, patch_name);

    mod_dst[0] = '\0';
    if (is_full_game) {
        const char *mn = (mod_name && mod_name[0]) ? mod_name : "Zuma Compleluxe";
        char mod_base[ZL_PATH_MAX];
        zl_path_join(mod_base, sizeof(mod_base), vanilla_dir, ZL_MODS_REL);
        zl_path_join(mod_dst, sizeof(mod_dst), mod_base, mn);
        zl_rm_tree(mod_dst);
        if (!zl_mkdir_p(mod_dst)) return false;
    }
    zl_rm_tree(patch_dst);
    if (!zl_mkdir_p(patch_dst)) return false;

    ZlSplitCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.vanilla_dir = vanilla_dir;
    ctx.stage_dir = stage_dir;
    ctx.patch_dst = patch_dst;
    ctx.mod_dst = mod_dst;
    ctx.exe_name = van_rep.exe_name;
    ctx.is_full_game = is_full_game;
    ctx.ok = true;

    if (zl_walk_dir(stage_dir, split_stage_cb, &ctx) != 0 || !ctx.ok) {
        emit_log(logger, log_ctx, "[ERROR] Failed while separating staged ZuCompleluxe files.");
        return false;
    }

    emit_log(logger, log_ctx, "[OK] Installed Patch '%s' (%d files) into %s.",
             patch_name, ctx.patch_files, ZL_PATCH_REL);
    if (is_full_game) {
        emit_log(logger, log_ctx, "[OK] Installed Mod '%s' (%d files) into %s.",
                 (mod_name && mod_name[0]) ? mod_name : "Zuma Compleluxe", ctx.mod_files, ZL_MODS_REL);
    }
    return ctx.patch_files > 0;
}

/* ---------- Scenario 2 & 3 Migration: Already-Patched Root -> extras/ ---------- */

typedef struct {
    char **items;
    int    count;
    int    cap;
} ZlStrSet;

static void strset_add(ZlStrSet *s, const char *val) {
    if (!val || !val[0]) return;
    char norm[ZL_PATH_MAX];
    snprintf(norm, sizeof(norm), "%s", val);
    for (char *p = norm; *p; ++p) {
        if (*p == '\\') *p = '/';
    }
    size_t len = strlen(norm);
    while (len > 0 && norm[len - 1] == '\r') norm[--len] = '\0';
    while (len > 0 && norm[len - 1] == '\n') norm[--len] = '\0';
    if (!norm[0]) return;

    for (int i = 0; i < s->count; ++i) {
        if (zl_stricmp(s->items[i], norm) == 0) return;
    }
    if (s->count >= s->cap) {
        int ncap = s->cap ? s->cap * 2 : 64;
        char **tmp = (char **)realloc(s->items, (size_t)ncap * sizeof(char *));
        if (!tmp) return;
        s->items = tmp;
        s->cap = ncap;
    }
    s->items[s->count++] = strdup(norm);
}

static bool strset_has(const ZlStrSet *s, const char *val) {
    for (int i = 0; i < s->count; ++i) {
        if (zl_stricmp(s->items[i], val) == 0) return true;
    }
    return false;
}

static void strset_free(ZlStrSet *s) {
    for (int i = 0; i < s->count; ++i) free(s->items[i]);
    free(s->items);
    memset(s, 0, sizeof(*s));
}

typedef struct {
    const char *game_root;
    const char *bak_root;
    const char *patch_dst;
    const char *mod_dst;
    const char *exe_name;
    bool        is_full_game;
    bool        residual_only;
    const ZlStrSet *fg_manifest;
    const ZlStrSet *bak_files;
    int         patch_files;
    int         mod_files;
    ZlStrSet    to_delete_from_root;
    bool        ok;
} ZlMigCtx;

static int collect_bak_files_cb(const ZlWalkEntry *ent, void *ctx) {
    if (ent->is_dir) return 0;
    const char *r = ent->rel_path;
    if (r[0] == '.') return 0;
    strset_add((ZlStrSet *)ctx, r);
    return 0;
}

static bool is_fullgame_mod_rel(const ZlMigCtx *m, const char *rel, const char *src_abs) {
    if (!m->is_full_game) return false;
    if (has_ci_prefix(rel, "levels/cached_thumbnails/")) return false;

    if (is_fullgame_customres_rel(rel)) return true;
    if (zl_stricmp(rel, "properties/layout.xml") == 0 && layout_xml_is_fullgame(src_abs)) return true;

    if (is_patch_only_rel(rel, m->exe_name)) return false;

    if (strset_has(m->fg_manifest, rel)) return true;

    /* Any file in root that was backed up into bak/<domain>/... was overridden by Full-Game mod */
    if (strset_has(m->bak_files, rel)) return true;

    /* All Compleluxe level assets: new level dirs (dummy, tzompantli), overlays, sprites, tunnels, webps */
    if (is_compleluxe_level_overlay_file(rel)) return true;

    /* Standalone WebP images added by Full-Game mod */
    if (has_ci_prefix(rel, "images/") && has_ci_ext(rel, ".webp")) return true;
    return false;
}

static int migrate_classify_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlMigCtx *m = (ZlMigCtx *)ctx;
    if (ent->is_dir) return 0;
    const char *rel = ent->rel_path;

    if (has_ci_prefix(rel, "extras/") || has_ci_prefix(rel, "bak/") ||
        has_ci_prefix(rel, "userdata/") || has_ci_prefix(rel, "modules/bak/")) {
        return 0;
    }
    if (zl_stricmp(rel, "ZuLauncher.exe") == 0 || zl_stricmp(rel, "ZuLauncher") == 0) {
        return 0;
    }

    char src[ZL_PATH_MAX];
    zl_path_join(src, sizeof(src), m->game_root, rel);

    /* Only remove stale ZuCompleluxe engine cache leftovers; never delete user files, logs, or AppImage/APK ports */
    if (zl_stricmp(rel, "levels/levels_zcplx.xml") == 0 ||
        zl_stricmp(rel, "libzuma_aot.so") == 0 ||
        has_ci_prefix(rel, "levels/cached_thumbnails/")) {
        strset_add(&m->to_delete_from_root, rel);
        return 0;
    }

    /* Check Full-Game Mod files BEFORE patch-only fallback */
    if (is_fullgame_mod_rel(m, rel, src)) {
        if (m->residual_only && zl_stricmp(rel, "levels/levels.xml") == 0) {
            bool xml_is_zc = file_contains_ci_small(src, 131072u, "<Variant") ||
                             file_contains_ci_small(src, 131072u, "tzompantli") ||
                             file_contains_ci_small(src, 131072u, "colorramp=") ||
                             file_contains_ci_small(src, 131072u, "opacity=") ||
                             file_contains_ci_small(src, 131072u, "blend=");
            if (!xml_is_zc) {
                return 0; /* Keep authentic Vanilla levels/levels.xml untouched! */
            }
            if (m->mod_dst[0]) {
                char dst[ZL_PATH_MAX];
                zl_path_join(dst, sizeof(dst), m->mod_dst, rel);
                if (!zl_file_exists(dst)) {
                    if (!zl_copy_file(src, dst)) { m->ok = false; return -1; }
                    m->mod_files++;
                }
            }
            strset_add(&m->to_delete_from_root, rel);
            return 0;
        }
        if (m->mod_dst[0]) {
            char dst[ZL_PATH_MAX];
            zl_path_join(dst, sizeof(dst), m->mod_dst, rel);
            if (!m->residual_only || !zl_file_exists(dst)) {
                if (!zl_copy_file(src, dst)) { m->ok = false; return -1; }
                m->mod_files++;
            }
        }
        if (!strset_has(m->bak_files, rel)) {
            strset_add(&m->to_delete_from_root, rel);
        }
        return 0;
    }

    if (m->residual_only) {
        /* Residual mode: root has Vanilla EXE and no module DLLs, so purge leftover
         * patch configs/generated files cleanly rather than creating a broken 0-DLL patch slot. */
        if (is_patch_only_rel(rel, m->exe_name) &&
            !(m->exe_name && m->exe_name[0] && zl_stricmp(rel, m->exe_name) == 0) &&
            zl_stricmp(rel, "properties/resources.xml") != 0) {
            strset_add(&m->to_delete_from_root, rel);
        }
        return 0;
    }

    /* Check Patch files */
    if (is_patch_only_rel(rel, m->exe_name)) {
        if (m->is_full_game && !m->residual_only &&
            zl_stricmp(rel, "properties/resources_extra.xml") == 0 &&
            file_contains_ci_small(src, 262144u, "id=\"MM_BUTTON\"")) {
            if (m->mod_dst[0]) {
                char mod_rxml[ZL_PATH_MAX];
                zl_path_join(mod_rxml, sizeof(mod_rxml), m->mod_dst, "properties/resources_extra.xml");
                if (!zl_copy_file(src, mod_rxml)) { m->ok = false; return -1; }
                m->mod_files++;
            }
            char patch_rxml[ZL_PATH_MAX];
            zl_path_join(patch_rxml, sizeof(patch_rxml), m->patch_dst, "properties/resources_extra.xml");
            if (!write_resources_extra_without_mmbutton(src, patch_rxml)) { m->ok = false; return -1; }
            m->patch_files++;
            strset_add(&m->to_delete_from_root, rel);
            return 0;
        }
        if (zl_stricmp(rel, "properties/resources.xml") == 0) {
            char rxml_bak[ZL_PATH_MAX];
            if (!zl_resolve_ci_file(m->game_root, "properties/resources.xml.bak", rxml_bak, sizeof(rxml_bak))) {
                return 0; /* Untouched vanilla resources.xml */
            }
        }
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), m->patch_dst, rel);
        if (!zl_copy_file(src, dst)) { m->ok = false; return -1; }
        m->patch_files++;
        if (zl_stricmp(rel, m->exe_name) != 0 && zl_stricmp(rel, "properties/resources.xml") != 0) {
            strset_add(&m->to_delete_from_root, rel);
        }
        return 0;
    }

    return 0;
}

/* Remove any case-insensitive file collisions in dst_dir before copying regular file */
static void remove_ci_file_siblings(const char *dst_dir, const char *fname) {
#ifdef _WIN32
    (void)dst_dir;
    (void)fname;
#else
    DIR *d = opendir(dst_dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (zl_stricmp(de->d_name, fname) == 0) {
            char cand[ZL_PATH_MAX];
            zl_path_join(cand, sizeof(cand), dst_dir, de->d_name);
            if (zl_file_exists(cand)) {
                zl_remove_file(cand);
            }
        }
    }
    closedir(d);
#endif
}

/* Copy src_dir -> dst_dir while eliminating POSIX case-variant duplicate folders/files */
static bool copy_tree_ci_overwrite(const char *src_dir, const char *dst_dir) {
    if (!zl_dir_exists(src_dir)) return false;
    if (!zl_mkdir_p(dst_dir)) return false;
#ifdef _WIN32
    return zl_copy_tree(src_dir, dst_dir, false);
#else
    DIR *d = opendir(src_dir);
    if (!d) return false;
    bool ok = true;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char s_sub[ZL_PATH_MAX], d_sub[ZL_PATH_MAX];
        zl_path_join(s_sub, sizeof(s_sub), src_dir, de->d_name);

        if (zl_dir_exists(s_sub)) {
            /* Unify any existing case-variant sibling directory in dst_dir to de->d_name */
            zl_path_join(d_sub, sizeof(d_sub), dst_dir, de->d_name);
            DIR *dd = opendir(dst_dir);
            if (dd) {
                struct dirent *dde;
                while ((dde = readdir(dd)) != NULL) {
                    if (dde->d_name[0] == '.') continue;
                    if (strcmp(dde->d_name, de->d_name) != 0 && zl_stricmp(dde->d_name, de->d_name) == 0) {
                        char alt[ZL_PATH_MAX];
                        zl_path_join(alt, sizeof(alt), dst_dir, dde->d_name);
                        if (zl_dir_exists(alt)) {
                            if (!zl_dir_exists(d_sub)) {
                                rename(alt, d_sub);
                            } else {
                                copy_tree_ci_overwrite(alt, d_sub);
                                zl_rm_tree(alt);
                            }
                        }
                    }
                }
                closedir(dd);
            }
            if (!copy_tree_ci_overwrite(s_sub, d_sub)) { ok = false; break; }
        } else {
            remove_ci_file_siblings(dst_dir, de->d_name);
            zl_path_join(d_sub, sizeof(d_sub), dst_dir, de->d_name);
            if (!zl_copy_file(s_sub, d_sub)) { ok = false; break; }
        }
    }
    closedir(d);
    return ok;
#endif
}

static int collect_purge_nonvanilla_levels_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlStrSet *purge = (ZlStrSet *)ctx;
    if (ent->is_dir) return 0;
    char rel[ZL_PATH_MAX];
    zl_path_join(rel, sizeof(rel), "levels", ent->rel_path);
    zl_path_normalize_slashes(rel);
    for (char *p = rel; *p; ++p) if (*p == '\\') *p = '/';
    if (is_compleluxe_level_overlay_file(rel) && zl_stricmp(rel, "levels/levels.xml") != 0) {
        strset_add(purge, rel);
    }
    return 0;
}

static void purge_nonvanilla_root_leftovers(const char *game_root, const char *bak_root, bool is_full) {
    char root_levels[ZL_PATH_MAX];
    if (zl_resolve_ci_dir(game_root, "levels", root_levels, sizeof(root_levels))) {
        char ct[ZL_PATH_MAX];
        if (zl_resolve_ci_dir(root_levels, "cached_thumbnails", ct, sizeof(ct))) {
            zl_rm_tree(ct);
        }

        /* Remove any directory under levels/ not present in retail Vanilla or listed in .zc_created_dirs.txt */
        ZlStrSet created_dirs = { 0 };
        if (bak_root && bak_root[0]) {
            char cd_txt[ZL_PATH_MAX];
            if (zl_resolve_ci_file(bak_root, ".zc_created_dirs.txt", cd_txt, sizeof(cd_txt))) {
                FILE *cf = fopen(cd_txt, "r");
                if (cf) {
                    char line[ZL_PATH_MAX];
                    while (fgets(line, sizeof(line), cf)) strset_add(&created_dirs, line);
                    fclose(cf);
                }
            }
        }
        for (int i = 0; i < created_dirs.count; ++i) {
            char abs[ZL_PATH_MAX];
            if (zl_resolve_ci_dir(game_root, created_dirs.items[i], abs, sizeof(abs))) {
                zl_rm_tree(abs);
            }
        }
        strset_free(&created_dirs);

#ifndef _WIN32
        DIR *ld = opendir(root_levels);
        if (ld) {
            struct dirent *de;
            while ((de = readdir(ld)) != NULL) {
                if (de->d_name[0] == '.') continue;
                char sub[ZL_PATH_MAX];
                zl_path_join(sub, sizeof(sub), root_levels, de->d_name);
                if (!zl_dir_exists(sub)) continue;
                if (!is_vanilla_level_dir_name(de->d_name) &&
                    zl_stricmp(de->d_name, "perm_thumbnails") != 0) {
                    zl_rm_tree(sub);
                }
            }
            closedir(ld);
        }
#else
        char search[ZL_PATH_MAX];
        zl_path_join(search, sizeof(search), root_levels, "*");
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(search, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (fd.cFileName[0] == '.') continue;
                if (!is_vanilla_level_dir_name(fd.cFileName) &&
                    zl_stricmp(fd.cFileName, "perm_thumbnails") != 0) {
                    char sub[ZL_PATH_MAX];
                    zl_path_join(sub, sizeof(sub), root_levels, fd.cFileName);
                    zl_rm_tree(sub);
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
#endif

        ZlStrSet extra_lvl_files = { 0 };
        zl_walk_dir(root_levels, collect_purge_nonvanilla_levels_cb, &extra_lvl_files);
        for (int i = 0; i < extra_lvl_files.count; ++i) {
            char abs[ZL_PATH_MAX];
            zl_path_join(abs, sizeof(abs), game_root, extra_lvl_files.items[i]);
            zl_remove_file(abs);
        }
        strset_free(&extra_lvl_files);
    }

    if (is_full) {
        char root_imgs[ZL_PATH_MAX];
        if (zl_resolve_ci_dir(game_root, "images", root_imgs, sizeof(root_imgs))) {
            /* Purge any leftover .webp files inside root/images */
#ifndef _WIN32
            DIR *id = opendir(root_imgs);
            if (id) {
                struct dirent *de;
                while ((de = readdir(id)) != NULL) {
                    if (has_ci_ext(de->d_name, ".webp")) {
                        char wf[ZL_PATH_MAX];
                        zl_path_join(wf, sizeof(wf), root_imgs, de->d_name);
                        zl_remove_file(wf);
                    }
                }
                closedir(id);
            }
#else
            char search[ZL_PATH_MAX];
            zl_path_join(search, sizeof(search), root_imgs, "*.webp");
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA(search, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                        char wf[ZL_PATH_MAX];
                        zl_path_join(wf, sizeof(wf), root_imgs, fd.cFileName);
                        zl_remove_file(wf);
                    }
                } while (FindNextFileA(h, &fd));
                FindClose(h);
            }
#endif
        }
    }
}

static void dedup_dir_files_ci_prefer_vanilla(const char *dir_abs, const char *mod_sub_abs) {
#ifdef _WIN32
    (void)dir_abs;
    (void)mod_sub_abs;
#else
    DIR *d = opendir(dir_abs);
    if (!d) return;
    char *names[256];
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < 256) {
        if (de->d_name[0] == '.') continue;
        char full[ZL_PATH_MAX];
        zl_path_join(full, sizeof(full), dir_abs, de->d_name);
        if (zl_file_exists(full)) {
            names[n++] = strdup(de->d_name);
        }
    }
    closedir(d);

    for (int i = 0; i < n; ++i) {
        if (!names[i]) continue;
        for (int j = i + 1; j < n; ++j) {
            if (!names[j] || zl_stricmp(names[i], names[j]) != 0) continue;
            char pa[ZL_PATH_MAX], pb[ZL_PATH_MAX];
            zl_path_join(pa, sizeof(pa), dir_abs, names[i]);
            zl_path_join(pb, sizeof(pb), dir_abs, names[j]);
            uint64_t sza = 0, szb = 0;
            zl_get_file_info(pa, &sza, NULL);
            zl_get_file_info(pb, &szb, NULL);

            int drop_idx = -1;
            if (mod_sub_abs && mod_sub_abs[0] && zl_dir_exists(mod_sub_abs)) {
                char mod_f[ZL_PATH_MAX];
                if (zl_resolve_ci_file(mod_sub_abs, names[i], mod_f, sizeof(mod_f))) {
                    if (zl_files_equal(pa, mod_f)) drop_idx = i;
                    else if (zl_files_equal(pb, mod_f)) drop_idx = j;
                }
            }
            if (drop_idx < 0) {
                drop_idx = (sza >= szb) ? i : j;
            }
            const char *drop_path = (drop_idx == i) ? pa : pb;
            if (mod_sub_abs && mod_sub_abs[0]) {
                char mod_dst_f[ZL_PATH_MAX];
                if (!zl_resolve_ci_file(mod_sub_abs, names[drop_idx], mod_dst_f, sizeof(mod_dst_f))) {
                    zl_path_join(mod_dst_f, sizeof(mod_dst_f), mod_sub_abs, names[drop_idx]);
                    zl_copy_file(drop_path, mod_dst_f);
                }
            }
            zl_remove_file(drop_path);
            free(names[drop_idx]);
            names[drop_idx] = NULL;
            if (drop_idx == i) break;
        }
    }
    for (int i = 0; i < n; ++i) free(names[i]);
#endif
}

static void dedup_levels_case_variants(const char *game_root, const char *mod_dst) {
#ifdef _WIN32
    (void)game_root;
    (void)mod_dst;
#else
    char root_levels[ZL_PATH_MAX];
    if (!zl_resolve_ci_dir(game_root, "levels", root_levels, sizeof(root_levels))) return;

    DIR *d = opendir(root_levels);
    if (!d) return;
    char *dirs[128];
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < 128) {
        if (de->d_name[0] == '.') continue;
        char sub[ZL_PATH_MAX];
        zl_path_join(sub, sizeof(sub), root_levels, de->d_name);
        if (zl_dir_exists(sub)) dirs[n++] = strdup(de->d_name);
    }
    closedir(d);

    for (int i = 0; i < n; ++i) {
        if (!dirs[i]) continue;
        for (int j = i + 1; j < n; ++j) {
            if (!dirs[j] || zl_stricmp(dirs[i], dirs[j]) != 0) continue;
            char da[ZL_PATH_MAX], db[ZL_PATH_MAX];
            zl_path_join(da, sizeof(da), root_levels, dirs[i]);
            zl_path_join(db, sizeof(db), root_levels, dirs[j]);

            /* If one contains .webp / overlay.png, that one is Compleluxe; else remove exact-lowercase sibling */
            bool a_lower = (strcmp(dirs[i], dirs[j]) > 0); /* lowercase ASCII > uppercase ASCII */
            int drop_idx = a_lower ? i : j;
            const char *drop_dir = (drop_idx == i) ? da : db;
            if (mod_dst && mod_dst[0]) {
                char mod_lvls[ZL_PATH_MAX], mod_sub[ZL_PATH_MAX];
                zl_path_join(mod_lvls, sizeof(mod_lvls), mod_dst, "levels");
                zl_path_join(mod_sub, sizeof(mod_sub), mod_lvls, dirs[drop_idx]);
                if (!zl_dir_exists(mod_sub)) {
                    zl_copy_tree(drop_dir, mod_sub, false);
                }
            }
            zl_rm_tree(drop_dir);
            free(dirs[drop_idx]);
            dirs[drop_idx] = NULL;
            if (drop_idx == i) break;
        }
    }
    for (int i = 0; i < n; ++i) {
        if (!dirs[i]) continue;
        char sub[ZL_PATH_MAX], mod_sub[ZL_PATH_MAX] = { 0 };
        zl_path_join(sub, sizeof(sub), root_levels, dirs[i]);
        if (mod_dst && mod_dst[0]) {
            char ml[ZL_PATH_MAX];
            zl_path_join(ml, sizeof(ml), mod_dst, "levels");
            if (!zl_resolve_ci_dir(mod_dst, "levels", ml, sizeof(ml))) {
                zl_path_join(ml, sizeof(ml), mod_dst, "levels");
            }
            if (!zl_resolve_ci_dir(ml, dirs[i], mod_sub, sizeof(mod_sub))) {
                zl_path_join(mod_sub, sizeof(mod_sub), ml, dirs[i]);
            }
        }
        dedup_dir_files_ci_prefer_vanilla(sub, mod_sub);
        free(dirs[i]);
    }
#endif
}

bool zl_migrate_root_to_extras(
    const char *game_root,
    const char *patch_name,
    const char *mod_name,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !game_root[0]) return false;
    ZlValidationReport rep;
    zl_validate_zuma_dir(game_root, &rep);
    if (rep.state != ZL_STATE_PATCHED_ONLY &&
        rep.state != ZL_STATE_PATCHED_FULL &&
        rep.state != ZL_STATE_RESIDUAL_DIRTY) {
        emit_log(logger, log_ctx, "[INFO] Directory does not need root separation (%s).", zl_state_label(rep.state));
        return false;
    }

    bool residual_only = (rep.state == ZL_STATE_RESIDUAL_DIRTY) || (!rep.is_pe_patched && !rep.has_modules_dir);

    /* Find vanilla EXE backup cleanly when EXE is still patched in root */
    char bak_exe[ZL_PATH_MAX] = { 0 };
    if (!residual_only) {
        const char *exe_cands[] = {
            "bak/%s", "bak/Zuma.exe", "modules/bak/%s", "modules/bak/Zuma.exe"
        };
        for (size_t i = 0; i < sizeof(exe_cands) / sizeof(exe_cands[0]); ++i) {
            char rel[ZL_PATH_MAX];
            if (i == 0 || i == 2) snprintf(rel, sizeof(rel), exe_cands[i], rep.exe_name);
            else snprintf(rel, sizeof(rel), "%s", exe_cands[i]);
            if (zl_resolve_ci_file(game_root, rel, bak_exe, sizeof(bak_exe))) {
                bool is_p = false, is_s = false, is_u = false;
                int lnk = 0;
                if (zl_pe_inspect_exe(bak_exe, &is_p, &is_s, &is_u, &lnk) && !is_p) {
                    break;
                }
                bak_exe[0] = '\0';
            }
        }
        if (!bak_exe[0]) {
            emit_log(logger, log_ctx, "[ERROR] Clean vanilla backup EXE not found in bak/ or modules/bak/.");
            return false;
        }
    }

    const char *pname = (patch_name && patch_name[0]) ? patch_name : "ZuCompleluxe";
    const char *mname = (mod_name && mod_name[0]) ? mod_name : "Zuma Compleluxe";
    bool is_full = (rep.state == ZL_STATE_PATCHED_FULL) ||
                   (rep.state == ZL_STATE_RESIDUAL_DIRTY && rep.has_residual_files);

    char patch_base[ZL_PATH_MAX], patch_dst[ZL_PATH_MAX], mod_dst[ZL_PATH_MAX];
    zl_path_join(patch_base, sizeof(patch_base), game_root, ZL_PATCH_REL);
    zl_path_join(patch_dst, sizeof(patch_dst), patch_base, pname);
    if (!residual_only) {
        zl_rm_tree(patch_dst);
    }

    mod_dst[0] = '\0';
    if (is_full) {
        char mod_base[ZL_PATH_MAX];
        zl_path_join(mod_base, sizeof(mod_base), game_root, ZL_MODS_REL);
        zl_path_join(mod_dst, sizeof(mod_dst), mod_base, mname);
        if (!residual_only) {
            zl_rm_tree(mod_dst);
        }
    }

    /* Clean up stray root ./blackswirley/ directory caused by older path-join bug if it holds Zuma level files */
    char stray_bs[ZL_PATH_MAX];
    if (zl_resolve_ci_dir(game_root, "blackswirley", stray_bs, sizeof(stray_bs))) {
        char bs_dat[ZL_PATH_MAX], bs_jpg[ZL_PATH_MAX], root_lvls[ZL_PATH_MAX];
        bool looks_like_bs = zl_resolve_ci_file(stray_bs, "blackswirley.dat", bs_dat, sizeof(bs_dat)) ||
                             zl_resolve_ci_file(stray_bs, "blackswirley.jpg", bs_jpg, sizeof(bs_jpg));
        if (looks_like_bs && zl_resolve_ci_dir(game_root, "levels", root_lvls, sizeof(root_lvls))) {
            if (is_full && mod_dst[0]) {
                char ml[ZL_PATH_MAX], mbs[ZL_PATH_MAX];
                zl_path_join(ml, sizeof(ml), mod_dst, "levels");
                zl_path_join(mbs, sizeof(mbs), ml, "blackswirley");
                if (!zl_dir_exists(mbs)) zl_copy_tree(stray_bs, mbs, false);
            }
            zl_rm_tree(stray_bs);
            emit_log(logger, log_ctx, "[CLEAN] Removed stray root blackswirley/ folder.");
        }
    }

    ZlStrSet fg_manifest = { 0 };
    ZlStrSet bak_files = { 0 };
    char bak_root[ZL_PATH_MAX] = { 0 };
    if (zl_resolve_ci_dir(game_root, "bak", bak_root, sizeof(bak_root))) {
        zl_walk_dir(bak_root, collect_bak_files_cb, &bak_files);
        char man_p[ZL_PATH_MAX];
        if (zl_resolve_ci_file(bak_root, ".zc_deployed_manifest.txt", man_p, sizeof(man_p))) {
            FILE *mf = fopen(man_p, "r");
            if (mf) {
                char line[ZL_PATH_MAX];
                while (fgets(line, sizeof(line), mf)) strset_add(&fg_manifest, line);
                fclose(mf);
            }
        }
    }

    ZlMigCtx m;
    memset(&m, 0, sizeof(m));
    m.game_root = game_root;
    m.bak_root = bak_root;
    m.patch_dst = patch_dst;
    m.mod_dst = mod_dst;
    m.exe_name = rep.exe_name;
    m.is_full_game = is_full;
    m.residual_only = residual_only;
    m.fg_manifest = &fg_manifest;
    m.bak_files = &bak_files;
    m.ok = true;

    emit_log(logger, log_ctx, residual_only
        ? "[SETUP] Cleaning residual Compleluxe files from root into extras/..."
        : "[SETUP] Extracting ZuCompleluxe patch/mod files into extras/...");
    if (zl_walk_dir(game_root, migrate_classify_cb, &m) != 0 || !m.ok) {
        strset_free(&fg_manifest);
        strset_free(&bak_files);
        strset_free(&m.to_delete_from_root);
        emit_log(logger, log_ctx, "[ERROR] Failed classifying patched root assets.");
        return false;
    }

    /* 1. Restore vanilla executable from backup */
    if (!residual_only) {
        char root_exe[ZL_PATH_MAX];
        zl_path_join(root_exe, sizeof(root_exe), game_root, rep.exe_name);
        if (!zl_copy_file(bak_exe, root_exe)) {
            strset_free(&fg_manifest);
            strset_free(&bak_files);
            strset_free(&m.to_delete_from_root);
            emit_log(logger, log_ctx, "[ERROR] Failed restoring vanilla %s from backup.", rep.exe_name);
            return false;
        }
    }

    /* 2. Restore properties/resources.xml.bak if present */
    char rxml_bak[ZL_PATH_MAX];
    if (zl_resolve_ci_file(game_root, "properties/resources.xml.bak", rxml_bak, sizeof(rxml_bak))) {
        char rxml_dst[ZL_PATH_MAX];
        zl_path_join(rxml_dst, sizeof(rxml_dst), game_root, "properties/resources.xml");
        zl_copy_file(rxml_bak, rxml_dst);
        zl_remove_file(rxml_bak);
    }

    /* 3. Remove mod/patch-only added files and non-vanilla Compleluxe assets from root BEFORE restoring bak/ */
    for (int i = 0; i < m.to_delete_from_root.count; ++i) {
        char del_p[ZL_PATH_MAX];
        zl_path_join(del_p, sizeof(del_p), game_root, m.to_delete_from_root.items[i]);
        zl_remove_file(del_p);
    }
    char extra_dir[ZL_PATH_MAX];
    if (zl_resolve_ci_dir(game_root, "modules", extra_dir, sizeof(extra_dir))) zl_rm_tree(extra_dir);
    if (zl_resolve_ci_dir(game_root, "imagescustomres", extra_dir, sizeof(extra_dir))) zl_rm_tree(extra_dir);
    if (zl_resolve_ci_file(game_root, "properties/zucomplexconf.ini", extra_dir, sizeof(extra_dir))) zl_remove_file(extra_dir);
    if (zl_resolve_ci_file(game_root, "properties/zucomplexconf.inf", extra_dir, sizeof(extra_dir))) zl_remove_file(extra_dir);
    if (zl_resolve_ci_file(game_root, "libzuma_aot.so", extra_dir, sizeof(extra_dir))) zl_remove_file(extra_dir);

    purge_nonvanilla_root_leftovers(game_root, bak_root, is_full);

    /* 4. Restore every backed-up domain inside bak/<domain>/ back into root ./ (case-insensitive overwrite) */
    if (bak_root[0]) {
        static const char *const kDomains[] = {
            "images", "levels", "fonts", "sounds", "music", "properties"
        };
        for (size_t i = 0; i < sizeof(kDomains) / sizeof(kDomains[0]); ++i) {
            char bdom[ZL_PATH_MAX], rdom[ZL_PATH_MAX];
            if (zl_resolve_ci_dir(bak_root, kDomains[i], bdom, sizeof(bdom))) {
                if (!zl_resolve_ci_dir(game_root, kDomains[i], rdom, sizeof(rdom))) {
                    zl_path_join(rdom, sizeof(rdom), game_root, kDomains[i]);
                }
                if (!copy_tree_ci_overwrite(bdom, rdom)) {
                    emit_log(logger, log_ctx, "[WARN] Partial issue restoring bak/%s.", kDomains[i]);
                }
            }
        }
        zl_rm_tree(bak_root);
    }

    dedup_levels_case_variants(game_root, mod_dst);

    strset_free(&fg_manifest);
    strset_free(&bak_files);
    strset_free(&m.to_delete_from_root);

    ZlValidationReport post;
    zl_validate_zuma_dir(game_root, &post);
    if (post.state == ZL_STATE_MISSING_ASSETS && rep.has_compleluxe_levels_xml) {
        emit_log(logger, log_ctx,
                 "[WARN] Compleluxe levels/levels.xml was moved to extras/mods/, and no bak/levels/levels.xml backup existed. Restore original Vanilla levels/levels.xml.");
    }
    if (m.patch_files > 0) {
        emit_log(logger, log_ctx,
                 "[SETUP] Separated Patch (%d files -> extras/patch/%s)%s. Root state: %s.",
                 m.patch_files, pname,
                 (is_full && m.mod_files > 0) ? ", Full-Game Mod -> extras/mods" : "",
                 zl_state_label(post.state));
    } else {
        emit_log(logger, log_ctx,
                 "[SETUP] Cleaned residual files%s. Root state: %s.",
                 (is_full && m.mod_files > 0) ? ", Full-Game Mod -> extras/mods" : "",
                 zl_state_label(post.state));
    }
    return post.state == ZL_STATE_VANILLA;
}
