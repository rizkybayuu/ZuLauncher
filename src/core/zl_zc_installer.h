#ifndef ZL_ZC_INSTALLER_H
#define ZL_ZC_INSTALLER_H

#include "zl_fs.h"
#include "zl_repo_auth.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool is_lite;
    bool full_game;
    bool official_spheres;
    bool from_local_file;
    bool is_zuluxer;
    char local_pkg_path[ZL_PATH_MAX];
    char luxor_path[ZL_PATH_MAX];
    int  target_w;
    int  target_h;
} ZlZcInstallOpts;

typedef struct {
    bool (*http_get)(const char *url, char **out_body, size_t *out_len, void *ctx);
    bool (*http_download)(const char *url, const char *dst_path, void *ctx);
    bool (*run_patcher)(const char *pkg_or_exe_path, const char *assets_dir, const char *stage_dir,
                        const ZlZcInstallOpts *opts, zl_log_fn logger, void *log_ctx);
    const ZlHttpTransport *http;
    const ZlRepoAuth      *auth;
    void *ctx;
} ZlZcPlatformHooks;

/* Smart Release JSON Matcher (immune to nested "uploader": {...} objects per Rule 9.A.2). */
bool zl_pick_release_asset_url(
    const char *release_json,
    bool want_lite,
    bool prefer_windows_zip,
    char *out_url,
    size_t out_cap,
    char *out_tag,
    size_t tag_cap
);

/* Extract ZuCompleluxe executable / assets+modules from a .zip, .exe, or .apk into work_dir. */
bool zl_unpack_zucompleluxe_package(
    const char *pkg_path,
    const char *work_dir,
    char *out_exe_path,
    size_t exe_cap,
    char *out_assets_dir,
    size_t assets_cap,
    zl_log_fn logger,
    void *log_ctx
);

/* End-to-end Scenario 4: prepare isolated stage of Vanilla ./, run ZuCompleluxe, split to extras/, clean temp. */
bool zl_install_zucompleluxe(
    const char *game_root,
    const ZlZcInstallOpts *opts,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
);

/* Unpack a ZuCompleluxe-style patcher archive, run inside isolated staging, and split into extras/patch/<patch_slot> & extras/mods/<mod_slot>. */
bool zl_install_patcher_package_to_slots(
    const char *game_root,
    const char *pkg_path,
    const char *patch_slot,
    const char *mod_slot,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
);

/* Validate a Luxor source path (accepts direct data.mjz file, <dir>/data/data.mjz, or <dir>/data.mjz). */
bool zl_validate_luxor_source(
    const char *path,
    char *out_mjz_path,
    size_t mjz_cap,
    char *out_err,
    size_t err_cap
);

/* End-to-end ZuLuxer installer: validate data.mjz, fetch/use local package, run patcher in staging, split to extras/. */
bool zl_install_zuluxer(
    const char *game_root,
    const ZlZcInstallOpts *opts,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
);

/* Search current game_root, parent dir, and self_dir for local ZuCompleluxe (.apk/.zip/.exe/.AppImage/.tar.gz). */
bool zl_find_local_zc_package(const char *game_root, const char *self_dir, bool want_lite, char *out_path, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* ZL_ZC_INSTALLER_H */
