#define _POSIX_C_SOURCE 200809L
#include "zl_stage_win.h"
#include "zl_migrator.h"
#include "zl_res_merge.h"
#include "zl_version.h"

#include <stdio.h>
#include <string.h>

static bool has_ci_pref(const char *s, const char *p);

static bool is_mutable_cache_or_ini(const char *rel) {
    return zl_stricmp(rel, "properties/zucomplexconf.ini") == 0 ||
           zl_stricmp(rel, "cached_images") == 0 || has_ci_pref(rel, "cached_images/") ||
           zl_stricmp(rel, "levels/cached_thumbnails") == 0 || has_ci_pref(rel, "levels/cached_thumbnails/") ||
           has_ci_pref(rel, "sounds/cached_");
}

static bool is_skip_base_entry(const char *rel) {
    /* Exclude extras/, ZuLauncher binaries, root runtime caches, leftovers, and userdata/ */
    if (zl_stricmp(rel, "extras") == 0) return true;
    if (strlen(rel) >= 7) {
        char p[8];
        memcpy(p, rel, 7);
        p[7] = '\0';
        if (zl_stricmp(p, "extras/") == 0) return true;
    }
    if (zl_stricmp(rel, "userdata") == 0) return true;
    if (strlen(rel) >= 9) {
        char p[10];
        memcpy(p, rel, 9);
        p[9] = '\0';
        if (zl_stricmp(p, "userdata/") == 0) return true;
    }
    if (is_mutable_cache_or_ini(rel)) return true;
    if (zl_stricmp(rel, ".zc_linux_appimage") == 0 ||
        zl_stricmp(rel, "zuma_icon.png") == 0 ||
        zl_stricmp(rel, "crash.txt") == 0) return true;
    if (zl_stricmp(rel, "ZuLauncher.exe") == 0 || zl_stricmp(rel, "ZuLauncher") == 0 ||
        zl_stricmp(rel, "ZuLauncher.AppImage") == 0) return true;
    return false;
}

typedef struct {
    const char *src_dir;
    const char *dst_dir;
    bool        skip_base_specials;
    bool        skip_zumatest_log;
    bool        skip_partner_xml;
    bool        preserve_existing_exe_and_modules;
    const char *exe_name;
    bool        ok;
} ZlOverlayCtx;

static bool has_ci_pref(const char *s, const char *p) {
    size_t pl = strlen(p);
    if (strlen(s) < pl) return false;
    for (size_t i = 0; i < pl; ++i) {
        if ((s[i] | 32) != (p[i] | 32)) return false;
    }
    return true;
}

static void purge_legacy_siblings_for_native_alpha(const char *mod_root, const char *rt_root, const char *rel) {
    if (!has_ci_pref(rel, "images/") && !has_ci_pref(rel, "fonts/") && !has_ci_pref(rel, "levels/")) {
        return;
    }
    const char *slash = strrchr(rel, '/');
    if (!slash) return;
    const char *fname = slash + 1;
    if (fname[0] == '_') return;
    const char *dot = strrchr(fname, '.');
    if (!dot || dot == fname) return;
    if (zl_stricmp(dot, ".png") != 0 && zl_stricmp(dot, ".webp") != 0) return;

    size_t dlen = (size_t)(slash - rel);
    size_t slen = (size_t)(dot - fname);
    if (slen == 0 || dlen + slen + 16 >= ZL_PATH_MAX) return;

    static const char *const k_legacy_exts[3] = { ".jpg", ".jpeg", ".gif" };
    for (int i = 0; i < 3; ++i) {
        char sib_rel[ZL_PATH_MAX], sib_abs[ZL_PATH_MAX], mod_abs[ZL_PATH_MAX];
        snprintf(sib_rel, sizeof(sib_rel), "%.*s/%.*s%s", (int)dlen, rel, (int)slen, fname, k_legacy_exts[i]);
        if (!zl_resolve_ci_file(mod_root, sib_rel, mod_abs, sizeof(mod_abs)) &&
            zl_resolve_ci_file(rt_root, sib_rel, sib_abs, sizeof(sib_abs))) {
            zl_remove_file(sib_abs);
        }
        snprintf(sib_rel, sizeof(sib_rel), "%.*s/_%.*s%s", (int)dlen, rel, (int)slen, fname, k_legacy_exts[i]);
        if (!zl_resolve_ci_file(mod_root, sib_rel, mod_abs, sizeof(mod_abs)) &&
            zl_resolve_ci_file(rt_root, sib_rel, sib_abs, sizeof(sib_abs))) {
            zl_remove_file(sib_abs);
        }
    }
}

static int overlay_copy_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlOverlayCtx *c = (ZlOverlayCtx *)ctx;
    if (c->skip_base_specials && is_skip_base_entry(ent->rel_path)) {
        return 0;
    }
    if (c->skip_zumatest_log && zl_stricmp(ent->rel_path, "zumatest.log") == 0) {
        return 0;
    }
    if (c->skip_partner_xml &&
        (zl_stricmp(ent->rel_path, "properties/partner.xml") == 0 ||
         zl_stricmp(ent->rel_path, "partner.xml") == 0)) {
        return 0;
    }
    if (c->preserve_existing_exe_and_modules) {
        if (has_ci_pref(ent->rel_path, "modules/") ||
            (c->exe_name && c->exe_name[0] && zl_stricmp(ent->rel_path, c->exe_name) == 0)) {
            return 0;
        }
    }

    char src[ZL_PATH_MAX], dst[ZL_PATH_MAX];
    zl_path_join(src, sizeof(src), c->src_dir, ent->rel_path);
    zl_path_join(dst, sizeof(dst), c->dst_dir, ent->rel_path);
    if (ent->is_dir) {
        if (!zl_mkdir_p(dst)) { c->ok = false; return -1; }
        return 0;
    }
    bool copied = is_mutable_cache_or_ini(ent->rel_path)
        ? zl_copy_file(src, dst)
        : zl_hardlink_or_copy(src, dst);
    if (!copied) {
        c->ok = false;
        return -1;
    }
    if (c->preserve_existing_exe_and_modules) {
        purge_legacy_siblings_for_native_alpha(c->src_dir, c->dst_dir, ent->rel_path);
    }
    return 0;
}

bool zl_prepare_launch_plan(
    const char *game_root,
    const ZlValidationReport *rep,
    const ZlConfig *cfg,
    ZlLaunchPlan *out_plan,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !rep || !cfg || !out_plan || !rep->has_exe) return false;
    memset(out_plan, 0, sizeof(*out_plan));
    snprintf(out_plan->game_root, sizeof(out_plan->game_root), "%s", game_root);
    snprintf(out_plan->exe_rel, sizeof(out_plan->exe_rel), "%s", rep->exe_name);
    zl_resolve_userdata_dir(game_root, cfg, out_plan->userdata_dir, sizeof(out_plan->userdata_dir));

    if (cfg->selected_patch[0]) {
        char base[ZL_PATH_MAX];
        zl_path_join(base, sizeof(base), game_root, ZL_PATCH_REL);
        zl_path_join(out_plan->patch_dir, sizeof(out_plan->patch_dir), base, cfg->selected_patch);
    }
    if (cfg->selected_mod[0]) {
        char base[ZL_PATH_MAX];
        zl_path_join(base, sizeof(base), game_root, ZL_MODS_REL);
        zl_path_join(out_plan->mod_dir, sizeof(out_plan->mod_dir), base, cfg->selected_mod);
    }

    if (rep->state != ZL_STATE_VANILLA) {
        if (logger) logger("[ERROR] Separate patched root files into extras/ before launching.", log_ctx);
        return false;
    }

    bool suppress_ztl = !cfg->use_zumatest_log;
    bool need_overlay = (cfg->selected_mod[0] != '\0') || (cfg->selected_patch[0] != '\0') ||
                        (rep->has_zumatest_log && suppress_ztl);
    if (!need_overlay) {
        /* Clean Vanilla launch directly in ./ */
        out_plan->use_staging = false;
        snprintf(out_plan->runtime_dir, sizeof(out_plan->runtime_dir), "%s", game_root);
        if (logger) logger("[LAUNCH] Launching clean Vanilla directly from root.", log_ctx);
        return true;
    }

    out_plan->use_staging = true;
    zl_path_join(out_plan->runtime_dir, sizeof(out_plan->runtime_dir), game_root, ZL_RUNTIME_REL);
    zl_rm_tree(out_plan->runtime_dir);
    if (!zl_mkdir_p(out_plan->runtime_dir)) {
        if (logger) logger("[ERROR] Failed creating extras/.runtime/ staging directory.", log_ctx);
        return false;
    }

    /* Layer 1: Base Vanilla ./ */
    ZlOverlayCtx base_ctx = { game_root, out_plan->runtime_dir, true, suppress_ztl, false, false, rep->exe_name, true };
    if (zl_walk_dir(game_root, overlay_copy_cb, &base_ctx) != 0 || !base_ctx.ok) {
        if (logger) logger("[ERROR] Failed linking Vanilla base files into staging.", log_ctx);
        return false;
    }

    /* Layer 2: Pure-engine Patch (EXE, modules, delta resources_extra.xml, dynamic layout.xml) */
    if (out_plan->patch_dir[0] && zl_dir_exists(out_plan->patch_dir)) {
        zl_prune_patch_non_engine_files(game_root, out_plan->patch_dir, logger, log_ctx);
        zl_sanitize_patch_resources_extra(game_root, out_plan->patch_dir);
        ZlOverlayCtx patch_ctx = { out_plan->patch_dir, out_plan->runtime_dir, false, suppress_ztl, true, false, rep->exe_name, true };
        if (zl_walk_dir(out_plan->patch_dir, overlay_copy_cb, &patch_ctx) != 0 || !patch_ctx.ok) {
            if (logger) logger("[ERROR] Failed overlaying Patch layer into staging.", log_ctx);
            return false;
        }
    }

    /* Layer 3: Mod (overrides assets/levels/music/sounds/fonts; preserves Patch EXE/modules when Patch active) */
    if (out_plan->mod_dir[0] && zl_dir_exists(out_plan->mod_dir)) {
        bool keep_patch_bin = (out_plan->patch_dir[0] != '\0');
        ZlOverlayCtx mod_ctx = { out_plan->mod_dir, out_plan->runtime_dir, false, suppress_ztl, true, keep_patch_bin, rep->exe_name, true };
        if (zl_walk_dir(out_plan->mod_dir, overlay_copy_cb, &mod_ctx) != 0 || !mod_ctx.ok) {
            if (logger) logger("[ERROR] Failed overlaying Mod layer into staging.", log_ctx);
            return false;
        }
    }

    /* Layer 3b: Merge Patch + Mod delta properties/resources_extra.xml when both layers define one */
    if (out_plan->patch_dir[0] && out_plan->mod_dir[0] &&
        zl_dir_exists(out_plan->patch_dir) && zl_dir_exists(out_plan->mod_dir)) {
        char patch_rxml[ZL_PATH_MAX], mod_rxml[ZL_PATH_MAX], rt_rxml[ZL_PATH_MAX];
        if (zl_resolve_ci_file(out_plan->patch_dir, "properties/resources_extra.xml", patch_rxml, sizeof(patch_rxml)) &&
            zl_resolve_ci_file(out_plan->mod_dir, "properties/resources_extra.xml", mod_rxml, sizeof(mod_rxml))) {
            if (!zl_resolve_ci_file(out_plan->runtime_dir, "properties/resources_extra.xml", rt_rxml, sizeof(rt_rxml))) {
                zl_path_join(rt_rxml, sizeof(rt_rxml), out_plan->runtime_dir, "properties/resources_extra.xml");
            }
            char rt_prop[ZL_PATH_MAX];
            zl_path_dirname(rt_rxml, rt_prop, sizeof(rt_prop));
            if (rt_prop[0]) zl_mkdir_p(rt_prop);
            /* Critical: unlink hardlink before writing so Mod's original file is never mutated */
            remove(rt_rxml);
            if (!zl_merge_resources_extra_files(patch_rxml, mod_rxml, rt_rxml)) {
                if (logger) logger("[ERROR] Failed merging Patch + Mod properties/resources_extra.xml delta.", log_ctx);
                return false;
            }
            if (logger) logger("[LAUNCH] Merged Patch + Mod properties/resources_extra.xml delta.", log_ctx);
        }
    }

    /* Layer 4: Userdata slot (COPY regular files instead of hardlink so saves remain isolated cleanly) */
    char rt_ud[ZL_PATH_MAX];
    zl_path_join(rt_ud, sizeof(rt_ud), out_plan->runtime_dir, "userdata");
    zl_mkdir_p(out_plan->userdata_dir);
    zl_copy_tree(out_plan->userdata_dir, rt_ud, false);

    /* Ensure Steam AppID marker inside staging when launching Steam build directly */
    if (rep->edition == ZL_EDITION_STEAM) {
        char appid_p[ZL_PATH_MAX];
        zl_path_join(appid_p, sizeof(appid_p), out_plan->runtime_dir, "steam_appid.txt");
        if (!zl_file_exists(appid_p)) {
            zl_write_bytes(appid_p, "3330\n", 5);
        }
    }

    if (logger) {
        char msg[512];
        snprintf(msg, sizeof(msg), "[LAUNCH] Prepared hardlink staging (%s + %s).",
                 cfg->selected_mod[0] ? cfg->selected_mod : "Vanilla",
                 cfg->selected_patch[0] ? cfg->selected_patch : "Vanilla EXE");
        logger(msg, log_ctx);
    }
    return true;
}

void zl_finish_launch_plan(const ZlLaunchPlan *plan, zl_log_fn logger, void *log_ctx) {
    if (!plan || !plan->use_staging || !plan->runtime_dir[0]) return;

    /* 1. Sync userdata back to slot */
    char rt_ud[ZL_PATH_MAX];
    zl_path_join(rt_ud, sizeof(rt_ud), plan->runtime_dir, "userdata");
    if (zl_dir_exists(rt_ud) && plan->userdata_dir[0]) {
        zl_mkdir_p(plan->userdata_dir);
        zl_copy_tree(rt_ud, plan->userdata_dir, false);
    }

    /* 2. Sync modified portable patch config / crash logs back to Patch slot */
    if (plan->patch_dir[0]) {
        char rt_ini[ZL_PATH_MAX], dst_ini[ZL_PATH_MAX];
        if (zl_resolve_ci_file(plan->runtime_dir, "properties/zucomplexconf.ini", rt_ini, sizeof(rt_ini))) {
            zl_path_join(dst_ini, sizeof(dst_ini), plan->patch_dir, "properties/zucomplexconf.ini");
            zl_copy_file(rt_ini, dst_ini);
        }
        char rt_var[ZL_PATH_MAX], dst_var[ZL_PATH_MAX];
        if (zl_resolve_ci_file(plan->runtime_dir, "userdata/variants.ini", rt_var, sizeof(rt_var)) &&
            plan->userdata_dir[0]) {
            zl_path_join(dst_var, sizeof(dst_var), plan->userdata_dir, "variants.ini");
            zl_copy_file(rt_var, dst_var);
        }
    }

    /* 3. Clean ephemeral staging workspace */
    zl_rm_tree(plan->runtime_dir);
    if (logger) logger("[LAUNCH] Synced userdata and cleaned extras/.runtime/.", log_ctx);
}
