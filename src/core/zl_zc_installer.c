#define _POSIX_C_SOURCE 200809L
#include "zl_zc_installer.h"
#include "zl_migrator.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zip.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t hl = strlen(hay), nl = strlen(needle);
    if (nl > hl) return false;
    for (size_t i = 0; i + nl <= hl; ++i) {
        size_t j = 0;
        while (j < nl && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nl) return true;
    }
    return false;
}

static bool ci_ends_with(const char *s, const char *ext) {
    size_t sl = strlen(s), el = strlen(ext);
    return sl >= el && zl_stricmp(s + sl - el, ext) == 0;
}

static const char *extract_json_str_after(const char *p, const char *key, char *out, size_t cap, const char **out_next) {
    const char *k = strstr(p, key);
    if (!k) return NULL;
    const char *q = k + strlen(key);
    while (*q && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n' || *q == ':')) q++;
    if (*q != '"') return NULL;
    q++;
    size_t j = 0;
    while (*q && *q != '"') {
        if (*q == '\\' && q[1]) q++;
        if (j + 1 < cap) out[j++] = *q;
        q++;
    }
    out[j] = '\0';
    if (out_next) *out_next = (*q == '"') ? q + 1 : q;
    return out;
}

bool zl_pick_release_asset_url(
    const char *release_json,
    bool want_lite,
    bool prefer_windows_zip,
    char *out_url,
    size_t out_cap,
    char *out_tag,
    size_t tag_cap
) {
    if (!release_json || !out_url || out_cap == 0) return false;
    out_url[0] = '\0';
    if (out_tag && tag_cap > 0) {
        out_tag[0] = '\0';
        extract_json_str_after(release_json, "\"tag_name\"", out_tag, tag_cap, NULL);
    }

    int best_score = -1;
    char best_url[1024] = { 0 };
    const char *keys[] = { "\"browser_download_url\"", "\"direct_asset_url\"" };

    for (size_t ki = 0; ki < sizeof(keys) / sizeof(keys[0]); ++ki) {
        const char *cur = release_json;
        char url[1024];
        const char *next = NULL;
        while (extract_json_str_after(cur, keys[ki], url, sizeof(url), &next) != NULL) {
            cur = next;
            const char *slash = strrchr(url, '/');
            const char *fname = slash ? (slash + 1) : url;
            if (ci_ends_with(fname, ".asc") || ci_contains(fname, "SHA256SUMS") || ci_contains(fname, "KEYS")) {
                continue;
            }
            int score = 0;
            bool is_lite_name = ci_contains(fname, "-lite");
            if (want_lite && !is_lite_name) continue;
            if (!want_lite && is_lite_name) continue;

            if (prefer_windows_zip && ci_contains(fname, "windows") && ci_ends_with(fname, ".zip")) {
                score += 100;
            } else if (!prefer_windows_zip && ci_contains(fname, "android") && ci_ends_with(fname, ".zip")) {
                score += 90;
            } else if (ci_contains(fname, "windows") && ci_ends_with(fname, ".zip")) {
                score += 80;
            } else if (ci_contains(fname, "android") && ci_ends_with(fname, ".zip")) {
                score += 70;
            }
            if (score > best_score) {
                best_score = score;
                snprintf(best_url, sizeof(best_url), "%s", url);
            }
        }
    }

    if (best_score <= 0 || !best_url[0]) return false;
    snprintf(out_url, out_cap, "%s", best_url);
    return true;
}

static bool extract_assets_from_apk_or_exe(const char *bin_path, const char *assets_dst, const char *exe_copy_dst, zl_log_fn logger, void *log_ctx) {
    ZlZipArchive z;
    if (!zl_zip_open(bin_path, &z)) {
        if (logger) logger("[ERROR] Unable to open archive/executable overlay ZIP.", log_ctx);
        return false;
    }

    bool got_assets = false;
    for (size_t i = 0; i < z.count; ++i) {
        const ZlZipEntry *e = &z.entries[i];
        if (e->is_dir) continue;
        const char *rel = e->name;
        if (!zl_path_is_safe_rel(rel)) continue;

        /* Normalize both ZuCompleluxe.exe overlay (modules/, assets/) and ZuCompleluxe.apk (assets/modules/, assets/...) */
        const char *dst_rel = NULL;
        if (strncmp(rel, "assets/", 7) == 0) {
            dst_rel = rel + 7;
        } else if (strncmp(rel, "modules/", 8) == 0) {
            dst_rel = rel;
        }
        if (!dst_rel || !dst_rel[0]) continue;

        uint8_t *buf = NULL;
        size_t sz = 0;
        if (zl_zip_extract_entry_mem(&z, e, &buf, &sz)) {
            char dst[ZL_PATH_MAX];
            zl_path_join(dst, sizeof(dst), assets_dst, dst_rel);
            if (zl_write_bytes(dst, buf, sz)) {
                got_assets = true;
            }
            free(buf);
        }
    }
    zl_zip_close(&z);

    if (exe_copy_dst && exe_copy_dst[0] && ci_ends_with(bin_path, ".exe")) {
        zl_copy_file(bin_path, exe_copy_dst);
    }
    return got_assets;
}

bool zl_unpack_zucompleluxe_package(
    const char *pkg_path,
    const char *work_dir,
    char *out_exe_path,
    size_t exe_cap,
    char *out_assets_dir,
    size_t assets_cap,
    zl_log_fn logger,
    void *log_ctx
) {
    if (out_exe_path && exe_cap > 0) out_exe_path[0] = '\0';
    if (out_assets_dir && assets_cap > 0) out_assets_dir[0] = '\0';
    if (!pkg_path || !work_dir || !zl_file_exists(pkg_path)) return false;

    char assets_dir[ZL_PATH_MAX];
    zl_path_join(assets_dir, sizeof(assets_dir), work_dir, "zc_assets");
    zl_mkdir_p(assets_dir);

    if (ci_ends_with(pkg_path, ".exe") || ci_ends_with(pkg_path, ".apk")) {
        if (ci_ends_with(pkg_path, ".exe") && out_exe_path && exe_cap > 0) {
            snprintf(out_exe_path, exe_cap, "%s", pkg_path);
        }
        bool ok = extract_assets_from_apk_or_exe(pkg_path, assets_dir, NULL, logger, log_ctx);
        if (out_assets_dir && assets_cap > 0) snprintf(out_assets_dir, assets_cap, "%s", assets_dir);
        return ok || (out_exe_path && out_exe_path[0] != '\0');
    }

    if (ci_ends_with(pkg_path, ".zip")) {
        char ext_dir[ZL_PATH_MAX];
        zl_path_join(ext_dir, sizeof(ext_dir), work_dir, "pkg_unzip");
        ZlZipArchive z;
        if (!zl_zip_open(pkg_path, &z)) return false;
        bool extracted = zl_zip_extract_all(&z, ext_dir, NULL, true);
        zl_zip_close(&z);
        if (!extracted) return false;

        const char *cands[] = {
            "ZuCompleluxe.exe", "ZuCompleluxe-lite.exe",
            "ZuCompleluxe.apk", "ZuCompleluxe-lite.apk"
        };
        for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); ++i) {
            char inner[ZL_PATH_MAX];
            if (zl_resolve_ci_file(ext_dir, cands[i], inner, sizeof(inner))) {
                if (ci_ends_with(inner, ".exe") && out_exe_path && exe_cap > 0) {
                    snprintf(out_exe_path, exe_cap, "%s", inner);
                }
                bool ok = extract_assets_from_apk_or_exe(inner, assets_dir, NULL, logger, log_ctx);
                if (out_assets_dir && assets_cap > 0) snprintf(out_assets_dir, assets_cap, "%s", assets_dir);
                return ok || (out_exe_path && out_exe_path[0] != '\0');
            }
        }
    }
    return false;
}

typedef struct {
    const char *vanilla_dir;
    const char *stage_dir;
    bool        ok;
} ZlStageVanillaCtx;

static bool ci_starts_with(const char *s, const char *p) {
    size_t pl = strlen(p);
    if (strlen(s) < pl) return false;
    for (size_t i = 0; i < pl; ++i) {
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)p[i])) return false;
    }
    return true;
}

static int stage_vanilla_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlStageVanillaCtx *c = (ZlStageVanillaCtx *)ctx;
    const char *rel = ent->rel_path;
    if (zl_stricmp(rel, "extras") == 0 || ci_starts_with(rel, "extras/") ||
        zl_stricmp(rel, "userdata") == 0 || ci_starts_with(rel, "userdata/") ||
        zl_stricmp(rel, "ZuLauncher.exe") == 0 || zl_stricmp(rel, "ZuLauncher") == 0) {
        return 0;
    }
    char src[ZL_PATH_MAX], dst[ZL_PATH_MAX];
    zl_path_join(src, sizeof(src), c->vanilla_dir, rel);
    zl_path_join(dst, sizeof(dst), c->stage_dir, rel);
    if (ent->is_dir) {
        if (!zl_mkdir_p(dst)) { c->ok = false; return -1; }
        return 0;
    }
    /* Copy mutable files (EXE, XMLs, properties) so patching never alters Vanilla via hardlink! */
    bool mutable_file = ci_ends_with(rel, ".exe") || ci_ends_with(rel, ".xml") ||
                        ci_ends_with(rel, ".ini") || ci_starts_with(rel, "properties/");
    bool ok = mutable_file ? zl_copy_file(src, dst) : zl_hardlink_or_copy(src, dst);
    if (!ok) { c->ok = false; return -1; }
    return 0;
}

bool zl_install_zucompleluxe(
    const char *game_root,
    const ZlZcInstallOpts *opts,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !opts || !hooks || !hooks->run_patcher) return false;

    ZlValidationReport rep;
    zl_validate_zuma_dir(game_root, &rep);
    if (rep.state != ZL_STATE_VANILLA) {
        if (logger) {
            logger("[ERROR] Root directory must be clean Vanilla before installing ZuCompleluxe into extras/.", log_ctx);
        }
        return false;
    }

    char tmp_root[ZL_PATH_MAX], stage_dir[ZL_PATH_MAX];
    zl_path_join(tmp_root, sizeof(tmp_root), game_root, ZL_INSTALL_TMP);
    zl_path_join(stage_dir, sizeof(stage_dir), tmp_root, "stage");
    zl_rm_tree(tmp_root);
    if (!zl_mkdir_p(stage_dir)) return false;

    char pkg_path[ZL_PATH_MAX] = { 0 };
    if (opts->from_local_file) {
        snprintf(pkg_path, sizeof(pkg_path), "%s", opts->local_pkg_path);
    } else {
        if (!hooks->http_get || !hooks->http_download) {
            zl_rm_tree(tmp_root);
            return false;
        }
        const char *gh_url = opts->is_lite ? ZL_GH_LITE_LATEST : ZL_GH_FULL_LATEST;
        const char *gl_url = opts->is_lite ? ZL_GL_LITE_LIST : ZL_GL_FULL_LIST;
        if (logger) logger("[NET] Checking latest ZuCompleluxe release metadata...", log_ctx);

        char *json = NULL;
        size_t jlen = 0;
        char asset_url[1024] = { 0 }, tag[64] = { 0 };
        if (hooks->http_get(gh_url, &json, &jlen, hooks->ctx) && json) {
            zl_pick_release_asset_url(json, opts->is_lite, true, asset_url, sizeof(asset_url), tag, sizeof(tag));
            free(json);
        }
        if (!asset_url[0]) {
            if (logger) logger("[NET] GitHub release lookup empty; trying GitLab mirror...", log_ctx);
            json = NULL;
            if (hooks->http_get(gl_url, &json, &jlen, hooks->ctx) && json) {
                zl_pick_release_asset_url(json, opts->is_lite, true, asset_url, sizeof(asset_url), tag, sizeof(tag));
                free(json);
            }
        }
        if (!asset_url[0]) {
            if (logger) logger("[ERROR] Could not locate downloadable ZuCompleluxe archive online.", log_ctx);
            zl_rm_tree(tmp_root);
            return false;
        }

        zl_path_join(pkg_path, sizeof(pkg_path), tmp_root, zl_path_basename(asset_url));
        char msg[512];
        snprintf(msg, sizeof(msg), "[NET] Downloading %s (%s)...", zl_path_basename(asset_url), tag[0] ? tag : "latest");
        if (logger) logger(msg, log_ctx);
        if (!hooks->http_download(asset_url, pkg_path, hooks->ctx)) {
            if (logger) logger("[ERROR] Download failed.", log_ctx);
            zl_rm_tree(tmp_root);
            return false;
        }
    }

    char exe_path[ZL_PATH_MAX] = { 0 }, assets_dir[ZL_PATH_MAX] = { 0 };
    if (logger) logger("[UNPACK] Extracting ZuCompleluxe installer payload...", log_ctx);
    if (!zl_unpack_zucompleluxe_package(pkg_path, tmp_root, exe_path, sizeof(exe_path), assets_dir, sizeof(assets_dir), logger, log_ctx)) {
        if (logger) logger("[ERROR] Failed unpacking ZuCompleluxe package.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    if (logger) logger("[STAGE] Preparing isolated copy of Vanilla Zuma...", log_ctx);
    ZlStageVanillaCtx sc = { game_root, stage_dir, true };
    if (zl_walk_dir(game_root, stage_vanilla_cb, &sc) != 0 || !sc.ok) {
        if (logger) logger("[ERROR] Failed preparing isolated staging copy.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    if (logger) logger("[PATCH] Running ZuCompleluxe inside isolated staging...", log_ctx);
    bool patched = hooks->run_patcher(exe_path[0] ? exe_path : pkg_path, assets_dir, stage_dir, opts, logger, log_ctx);
    if (!patched) {
        if (logger) logger("[ERROR] ZuCompleluxe patcher failed in staging.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    bool full_mode = opts->full_game && !opts->is_lite;
    const char *patch_slot = opts->is_lite ? "ZuCompleluxe-lite" : "ZuCompleluxe";
    bool split_ok = zl_split_staged_zucompleluxe(
        game_root, stage_dir, full_mode, patch_slot, "Zuma Compleluxe", logger, log_ctx
    );

    zl_rm_tree(tmp_root);
    return split_ok;
}
