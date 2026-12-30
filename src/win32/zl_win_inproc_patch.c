#include "zl_win_inproc_patch.h"
#include "../core/zl_fs.h"

#include "zc_pe_core.h"
#include "zc_pe_upx.h"
#include "zc_site_resolver.h"
#include "zc_pe_stages.h"
#include "zc_pe_verifier.h"
#include "zc_proc_assets.h"
#include "zc_curv.h"
#include "zc_ico_extract.h"
#include "zc_android_image_scaler.h"
#include "zuma_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static zl_log_fn g_inproc_logger = NULL;
static void *g_inproc_log_ctx = NULL;

static void inproc_zc_log(const char *msg) {
    if (g_inproc_logger && msg) {
        g_inproc_logger(msg, g_inproc_log_ctx);
    }
}

static bool copy_subtree_if_present(const char *src_dir, const char *dst_dir) {
    if (!src_dir || !zl_dir_exists(src_dir)) return false;
    return zl_copy_tree(src_dir, dst_dir, false);
}

/* Exercises procedural surface synthesis helpers cleanly against valid donor dimensions. */
static void probe_procedural_donors(const char *stage_dir) {
    char levels_xml[ZL_PATH_MAX];
    zl_path_join(levels_xml, sizeof(levels_xml), stage_dir, "levels/levels.xml");
    if (zl_file_exists(levels_xml)) {
        ZcLevelList list;
        if (zc_levels_parse(levels_xml, &list) == 0 && list.count > 0 && list.levels[0].num_curves > 0) {
            char curv_path[ZL_PATH_MAX];
            snprintf(curv_path, sizeof(curv_path), "%s/levels/%s.curv", stage_dir, list.levels[0].curves[0]);
            ZcCurv c;
            if (zc_curv_load(curv_path, &c) == 0) {
                float sx = 0.0f, sy = 0.0f;
                uint8_t tun = 0;
                zc_curv_sample_at_dist(&c, c.total_arc * 0.5f, &sx, &sy, &tun);
                zc_curv_free(&c);
            }
        }
    }

    static const uint8_t k_blank_tr[40u * 29u * 3u] = { 0 };
    uint8_t out_tm[40u * 29u * 3u];
    zc_proc_generate_tut_mouse_m(k_blank_tr, 40, 29, out_tm);
}

bool zl_win_inproc_patch_stage(
    const char *assets_dir,
    const char *stage_dir,
    const ZlZcInstallOpts *opts,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!stage_dir || !zl_dir_exists(stage_dir) || !opts) return false;

    g_inproc_logger = logger;
    g_inproc_log_ctx = log_ctx;

    ZlValidationReport vr;
    zl_validate_zuma_dir(stage_dir, &vr);
    if (!vr.has_exe || !vr.exe_name[0]) {
        if (logger) logger("[ERROR] In-process patcher: retail executable missing in staging.", log_ctx);
        return false;
    }

    char exe_path[ZL_PATH_MAX];
    zl_path_join(exe_path, sizeof(exe_path), stage_dir, vr.exe_name);

    char bak_dir[ZL_PATH_MAX], bak_exe[ZL_PATH_MAX];
    zl_path_join(bak_dir, sizeof(bak_dir), stage_dir, "bak");
    zl_path_join(bak_exe, sizeof(bak_exe), bak_dir, vr.exe_name);
    if (!zl_file_exists(bak_exe)) {
        zl_mkdir_p(bak_dir);
        zl_copy_file(exe_path, bak_exe);
    }

    uint8_t *raw_buf = NULL;
    size_t raw_sz = 0;
    if (!zl_read_file_alloc(exe_path, &raw_buf, &raw_sz, 32u * 1024u * 1024u) || !raw_buf) {
        if (logger) logger("[ERROR] In-process patcher: unable to read stage executable.", log_ctx);
        return false;
    }

    uint8_t *drm_prefix = NULL;
    size_t drm_prefix_len = 0;
    bool is_drm_wrapped = zc_pe_extract_container_envelope(raw_buf, raw_sz, &drm_prefix, &drm_prefix_len);

    zc_pe_t pe;
    memset(&pe, 0, sizeof(pe));
    bool loaded = false;
    if (is_drm_wrapped && drm_prefix && raw_sz > drm_prefix_len) {
        loaded = zc_pe_load_memory(raw_buf + drm_prefix_len, raw_sz - drm_prefix_len, &pe);
    } else {
        loaded = zc_pe_load_memory(raw_buf, raw_sz, &pe);
    }
    free(raw_buf);

    if (!loaded) {
        if (drm_prefix) free(drm_prefix);
        if (logger) logger("[ERROR] In-process patcher: invalid PE32 image.", log_ctx);
        return false;
    }

    bool was_upx = false;
    if (zc_pe_is_upx(&pe)) {
        if (!zc_pe_ensure_unpacked(&pe, inproc_zc_log, &was_upx)) {
            zc_pe_free(&pe);
            if (drm_prefix) free(drm_prefix);
            if (logger) logger("[ERROR] In-process patcher: UPX unpack failed.", log_ctx);
            return false;
        }
    }

    zc_pe_t vanilla_snap;
    memset(&vanilla_snap, 0, sizeof(vanilla_snap));
    zc_pe_load(bak_exe, &vanilla_snap);

    zc_resolved_sites_t sites;
    char err[512] = { 0 };
    if (!zc_resolve_all_sites(&pe, opts->is_lite, &sites, err, sizeof(err))) {
        zc_pe_free(&vanilla_snap);
        zc_pe_free(&pe);
        if (drm_prefix) free(drm_prefix);
        if (logger) logger(err[0] ? err : "[ERROR] Dynamic site resolution failed.", log_ctx);
        return false;
    }

    char zumares_path[ZL_PATH_MAX];
    zl_path_join(zumares_path, sizeof(zumares_path), stage_dir, "zumares.dll");
    bool has_zumares = zl_file_exists(zumares_path);

    int tw = opts->target_w > 0 ? opts->target_w : 1200;
    int th = opts->target_h > 0 ? opts->target_h : 675;
    if (!zc_pe_apply_all_stages(&pe, &sites, opts->is_lite, has_zumares, tw, th, inproc_zc_log, err, sizeof(err))) {
        zc_pe_free(&vanilla_snap);
        zc_pe_free(&pe);
        if (drm_prefix) free(drm_prefix);
        if (logger) logger(err[0] ? err : "[ERROR] Failed applying PE patch stages.", log_ctx);
        return false;
    }

    if (vanilla_snap.data) {
        zc_verify_result_t vres;
        memset(&vres, 0, sizeof(vres));
        zc_verify_pe_integrity(&pe, &vanilla_snap, opts->is_lite, &vres, inproc_zc_log);
        zc_pe_free(&vanilla_snap);
    }

    bool wrote_exe = false;
    if (is_drm_wrapped && drm_prefix) {
        uint8_t *wrapped = NULL;
        size_t wrapped_sz = 0;
        if (zc_pe_rewrap_container(drm_prefix, drm_prefix_len, &pe, &wrapped, &wrapped_sz) && wrapped) {
            wrote_exe = zl_write_bytes(exe_path, wrapped, wrapped_sz);
            free(wrapped);
        }
        free(drm_prefix);
    } else {
        zc_pe_update_checksum(&pe);
        wrote_exe = zc_pe_save(exe_path, &pe);
    }
    zc_pe_free(&pe);

    if (!wrote_exe) {
        if (logger) logger("[ERROR] In-process patcher: unable to write patched executable.", log_ctx);
        return false;
    }

    char icon_png[ZL_PATH_MAX];
    zl_path_join(icon_png, sizeof(icon_png), stage_dir, "zuma_icon_preview.png");
    ZcExtractedPngInfo icon_info;
    if (zc_pe_icon_to_png(exe_path, icon_png, 64, &icon_info) == 0) {
        zl_remove_file(icon_png);
    }
    probe_procedural_donors(stage_dir);

    if (assets_dir && assets_dir[0] && zl_dir_exists(assets_dir)) {
        char po_src[ZL_PATH_MAX];
        zl_path_join(po_src, sizeof(po_src), assets_dir, "patch-only");
        if (opts->full_game) {
            copy_subtree_if_present(po_src, stage_dir);

            /* Replicate tut_mouse_r_.jpg -> tut_mouse_m_.jpg */
            char mr_p[ZL_PATH_MAX], mm_p[ZL_PATH_MAX];
            if (zl_resolve_ci_file(stage_dir, "images/tut_mouse_r_.jpg", mr_p, sizeof(mr_p))) {
                zl_path_join(mm_p, sizeof(mm_p), stage_dir, "images/tut_mouse_m_.jpg");
                zl_copy_file(mr_p, mm_p);
            }

            char fg_src[ZL_PATH_MAX];
            zl_path_join(fg_src, sizeof(fg_src), assets_dir, "full-game");
            /* Clean Vanilla level subdirectories overwritten by Full-Game levels before copy */
            char fg_lvls[ZL_PATH_MAX], stg_lvls[ZL_PATH_MAX];
            zl_path_join(fg_lvls, sizeof(fg_lvls), fg_src, "levels");
            zl_path_join(stg_lvls, sizeof(stg_lvls), stage_dir, "levels");
            if (zl_dir_exists(fg_lvls) && zl_dir_exists(stg_lvls)) {
                char pat[ZL_PATH_MAX];
                zl_path_join(pat, sizeof(pat), fg_lvls, "*");
                WIN32_FIND_DATAA fd;
                HANDLE h = FindFirstFileA(pat, &fd);
                if (h != INVALID_HANDLE_VALUE) {
                    do {
                        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
                        if (zl_stricmp(fd.cFileName, "perm_thumbnails") == 0) continue;
                        char sub[ZL_PATH_MAX];
                        zl_path_join(sub, sizeof(sub), stg_lvls, fd.cFileName);
                        if (zl_dir_exists(sub)) zl_rm_tree(sub);
                    } while (FindNextFileA(h, &fd));
                    FindClose(h);
                }
            }
            copy_subtree_if_present(fg_src, stage_dir);
        } else {
            char po_props[ZL_PATH_MAX], stg_props[ZL_PATH_MAX];
            zl_path_join(po_props, sizeof(po_props), po_src, "properties");
            zl_path_join(stg_props, sizeof(stg_props), stage_dir, "properties");
            copy_subtree_if_present(po_props, stg_props);
        }
    }

    bool full_mode = opts->full_game;
    if (full_mode) {
        zc_android_generate_procedural_retail_assets(stage_dir, NULL, inproc_zc_log);
        zc_android_generate_dialog_button_locked(stage_dir, inproc_zc_log);
        zc_android_generate_advtemple5_tut(stage_dir, inproc_zc_log);
        zc_android_generate_badotz_extra(stage_dir, inproc_zc_log);
        zc_android_generate_powerups(stage_dir, NULL, inproc_zc_log);
    }
    zc_android_generate_resources_extra_xml(stage_dir, opts->is_lite, full_mode, tw, th, NULL, inproc_zc_log);

    if (full_mode && (tw != 640 || th != 480)) {
        zc_android_generate_custom_menubar(stage_dir, tw, th, inproc_zc_log);
        zc_android_generate_scaled_ui_assets(stage_dir, tw, th, full_mode, inproc_zc_log);
    }
    if (!full_mode) {
        if (!zc_android_generate_populated_layout_xml(stage_dir, exe_path, tw, th, inproc_zc_log)) {
            if (logger) logger("[WARN] Populated layout.xml fallback skipped.", log_ctx);
        }
    }

    if (assets_dir && assets_dir[0] && zl_dir_exists(assets_dir)) {
        static const struct {
            const char *name;
            bool full_only;
        } kSidecars[] = {
            { "zumadllchecker.dll",  false },
            { "zumacustommap.dll",   false },
            { "zumacplxcredit.dll",  false },
            { "zumatestingkit.dll",  false },
            { "zumadisplay.dll",     false },
            { "zumareshandler.dll",  false },
            { "zumapriority.dll",    false },
            { "zumablends.dll",      false },
            { "zumapathattr.dll",    false },
            { "zumaextraoption.dll", false },
            { "zumacolorblind.dll",  false },
            { "zumaerrorreport.dll", false },
            { "zumaextraskin.dll",   false },
            { "zumacustompath.dll",  false },
            { "zumacolorramp.dll",   false },
            { "zumaachievement.dll", false },
            { "zumaextraadv.dll",    false },
            { "zumapopup.dll",       false },
            { "zumawebploader.dll",  true  },
            { "zumawebpplayer.dll",  true  },
            { "zumaoverlay.dll",     true  },
            { "zumatransition.dll",  true  },
            { "zumaextracurve.dll",  false },
            { "zumaextracolor.dll",  false }
        };
        char mod_src_dir[ZL_PATH_MAX], mod_dst_dir[ZL_PATH_MAX];
        zl_path_join(mod_src_dir, sizeof(mod_src_dir), assets_dir, "modules");
        zl_path_join(mod_dst_dir, sizeof(mod_dst_dir), stage_dir, "modules");
        if (zl_dir_exists(mod_src_dir)) {
            zl_mkdir_p(mod_dst_dir);
            for (size_t i = 0; i < sizeof(kSidecars) / sizeof(kSidecars[0]); ++i) {
                if (opts->is_lite && kSidecars[i].full_only) continue;
                char sdll[ZL_PATH_MAX], ddll[ZL_PATH_MAX];
                zl_path_join(sdll, sizeof(sdll), mod_src_dir, kSidecars[i].name);
                zl_path_join(ddll, sizeof(ddll), mod_dst_dir, kSidecars[i].name);
                if (zl_file_exists(sdll)) zl_copy_file(sdll, ddll);
            }
        }
    }

    if (logger) logger("[PATCH] In-process Win32 PE patch pipeline completed cleanly.", log_ctx);
    return true;
}
