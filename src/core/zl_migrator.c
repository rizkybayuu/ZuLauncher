#define _POSIX_C_SOURCE 200809L
#include "zl_migrator.h"
#include "zl_version.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static bool files_identical(const char *a, const char *b) {
    return zl_files_equal(a, b);
}

static bool is_patch_only_rel(const char *rel, const char *exe_name) {
    if (exe_name && exe_name[0] && zl_stricmp(rel, exe_name) == 0) return true;
    if (has_ci_prefix(rel, "modules/")) return true;
    if (has_ci_prefix(rel, "imagescustomres/")) return true;
    if (zl_stricmp(rel, "properties/zucomplexconf.ini") == 0) return true;
    if (zl_stricmp(rel, "properties/zucomplexconf.inf") == 0) return true;
    if (zl_stricmp(rel, "properties/layout.xml") == 0) return true;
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

static bool is_fullgame_mod_rel(const ZlMigCtx *m, const char *rel) {
    if (!m->is_full_game) return false;
    if (has_ci_prefix(rel, "imagescustomres/")) return false;
    if (is_patch_only_rel(rel, m->exe_name)) return false;

    if (zl_stricmp(rel, "properties/overlay.xml") == 0) return true;
    if (zl_stricmp(rel, "properties/transitions.xml") == 0) return true;
    if (strset_has(m->fg_manifest, rel)) return true;

    /* Any file in root that was backed up into bak/<domain>/... was overridden by Full-Game mod */
    if (strset_has(m->bak_files, rel)) return true;

    /* Common Full-Game added files for legacy installs lacking .zc_deployed_manifest.txt */
    if (has_ci_prefix(rel, "levels/overunder/") ||
        zl_stricmp(rel, "levels/perm_thumbnails/overunder.jpg") == 0 ||
        zl_stricmp(rel, "levels/levels.xml") == 0) {
        return true;
    }
    if (has_ci_prefix(rel, "levels/")) {
        size_t nl = strlen(rel);
        if (nl > 5 && zl_stricmp(rel + nl - 5, ".webp") == 0) return true;
    }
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

    /* Legacy patch/runtime logs cleaned from root */
    if (zl_stricmp(rel, "zumatest.log") == 0 || zl_stricmp(rel, "levels/levels_zcplx.xml") == 0) {
        strset_add(&m->to_delete_from_root, rel);
        return 0;
    }

    /* Check Full-Game Mod files BEFORE patch-only fallback */
    if (is_fullgame_mod_rel(m, rel)) {
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), m->mod_dst, rel);
        if (!zl_copy_file(src, dst)) { m->ok = false; return -1; }
        m->mod_files++;
        if (!strset_has(m->bak_files, rel)) {
            /* New file not present in vanilla -> remove from ./ after restore */
            strset_add(&m->to_delete_from_root, rel);
        }
        return 0;
    }

    /* Check Patch files */
    if (is_patch_only_rel(rel, m->exe_name)) {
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
    if (rep.state != ZL_STATE_PATCHED_ONLY && rep.state != ZL_STATE_PATCHED_FULL) {
        emit_log(logger, log_ctx, "[INFO] Directory is not in a root-patched state (%s).", zl_state_label(rep.state));
        return false;
    }

    /* Find vanilla EXE backup cleanly before moving anything */
    char bak_exe[ZL_PATH_MAX] = { 0 };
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

    const char *pname = (patch_name && patch_name[0]) ? patch_name : "ZuCompleluxe";
    const char *mname = (mod_name && mod_name[0]) ? mod_name : "Zuma Compleluxe";
    bool is_full = (rep.state == ZL_STATE_PATCHED_FULL);

    char patch_base[ZL_PATH_MAX], patch_dst[ZL_PATH_MAX], mod_dst[ZL_PATH_MAX];
    zl_path_join(patch_base, sizeof(patch_base), game_root, ZL_PATCH_REL);
    zl_path_join(patch_dst, sizeof(patch_dst), patch_base, pname);
    zl_rm_tree(patch_dst);
    if (!zl_mkdir_p(patch_dst)) return false;

    mod_dst[0] = '\0';
    if (is_full) {
        char mod_base[ZL_PATH_MAX];
        zl_path_join(mod_base, sizeof(mod_base), game_root, ZL_MODS_REL);
        zl_path_join(mod_dst, sizeof(mod_dst), mod_base, mname);
        zl_rm_tree(mod_dst);
        if (!zl_mkdir_p(mod_dst)) return false;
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
    m.fg_manifest = &fg_manifest;
    m.bak_files = &bak_files;
    m.ok = true;

    emit_log(logger, log_ctx, "[SETUP] Extracting ZuCompleluxe patch/mod files into extras/...");
    if (zl_walk_dir(game_root, migrate_classify_cb, &m) != 0 || !m.ok) {
        strset_free(&fg_manifest);
        strset_free(&bak_files);
        strset_free(&m.to_delete_from_root);
        emit_log(logger, log_ctx, "[ERROR] Failed classifying patched root assets.");
        return false;
    }

    /* 1. Restore vanilla executable from backup */
    char root_exe[ZL_PATH_MAX];
    zl_path_join(root_exe, sizeof(root_exe), game_root, rep.exe_name);
    if (!zl_copy_file(bak_exe, root_exe)) {
        strset_free(&fg_manifest);
        strset_free(&bak_files);
        strset_free(&m.to_delete_from_root);
        emit_log(logger, log_ctx, "[ERROR] Failed restoring vanilla %s from backup.", rep.exe_name);
        return false;
    }

    /* 2. Restore properties/resources.xml.bak if present */
    char rxml_bak[ZL_PATH_MAX];
    if (zl_resolve_ci_file(game_root, "properties/resources.xml.bak", rxml_bak, sizeof(rxml_bak))) {
        char rxml_dst[ZL_PATH_MAX];
        zl_path_join(rxml_dst, sizeof(rxml_dst), game_root, "properties/resources.xml");
        zl_copy_file(rxml_bak, rxml_dst);
        zl_remove_file(rxml_bak);
    }

    /* 3. Remove mod/patch-only added files from root BEFORE restoring bak/ domains */
    for (int i = 0; i < m.to_delete_from_root.count; ++i) {
        char del_p[ZL_PATH_MAX];
        zl_path_join(del_p, sizeof(del_p), game_root, m.to_delete_from_root.items[i]);
        zl_remove_file(del_p);
    }
    char extra_dir[ZL_PATH_MAX];
    if (zl_resolve_ci_dir(game_root, "modules", extra_dir, sizeof(extra_dir))) zl_rm_tree(extra_dir);
    if (zl_resolve_ci_dir(game_root, "imagescustomres", extra_dir, sizeof(extra_dir))) zl_rm_tree(extra_dir);
    if (zl_resolve_ci_dir(game_root, "levels/overunder", extra_dir, sizeof(extra_dir))) zl_rm_tree(extra_dir);
    /* Remove empty level subdirectories created by Full-Game if not in vanilla */
    if (is_full && zl_resolve_ci_file(game_root, "levels/perm_thumbnails/overunder.jpg", extra_dir, sizeof(extra_dir))) {
        zl_remove_file(extra_dir);
    }

    /* 4. Restore every backed-up domain inside bak/<domain>/ back into root ./ */
    if (bak_root[0]) {
        static const char *const kDomains[] = {
            "images", "levels", "fonts", "sounds", "music", "properties"
        };
        for (size_t i = 0; i < sizeof(kDomains) / sizeof(kDomains[0]); ++i) {
            char bdom[ZL_PATH_MAX], rdom[ZL_PATH_MAX];
            if (zl_resolve_ci_dir(bak_root, kDomains[i], bdom, sizeof(bdom))) {
                zl_path_join(rdom, sizeof(rdom), game_root, kDomains[i]);
                if (!zl_copy_tree(bdom, rdom, false)) {
                    emit_log(logger, log_ctx, "[WARN] Partial issue restoring bak/%s.", kDomains[i]);
                }
            }
        }
        zl_rm_tree(bak_root);
    }

    strset_free(&fg_manifest);
    strset_free(&bak_files);
    strset_free(&m.to_delete_from_root);

    ZlValidationReport post;
    zl_validate_zuma_dir(game_root, &post);
    emit_log(logger, log_ctx,
             "[SETUP] Separated Patch (%d files -> extras/patch/%s)%s. Root state: %s.",
             m.patch_files, pname,
             is_full ? ", Full-Game Mod -> extras/mods" : "",
             zl_state_label(post.state));
    return post.state == ZL_STATE_VANILLA;
}
