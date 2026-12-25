#ifndef ZL_UPDATER_H
#define ZL_UPDATER_H

#include "zl_fs.h"
#include "zl_repo_auth.h"
#include "zl_zc_installer.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZL_TARGET_OS_WINDOWS = 0,
    ZL_TARGET_OS_LINUX,
    ZL_TARGET_OS_ANDROID,
    ZL_TARGET_OS_MACOS,
    ZL_TARGET_OS_IOS
} ZlTargetOs;

typedef enum {
    ZL_APP_ZULAUNCHER = 0,
    ZL_APP_ZUCOMPLELUXE,
    ZL_APP_ZUPATHER,
    ZL_APP_ZULUXER
} ZlTargetApp;

typedef struct {
    bool has_release;
    bool network_ok;
    bool auth_required;
    bool update_available;
    int  provider;            /* ZL_PROV_GITHUB or ZL_PROV_GITLAB */
    long http_code;
    char tag[64];
    char title[160];
    char notes[512];
    char html_url[512];
    char browser_url[1024];
    char api_asset_url[1024];
    char asset_name[256];
    char err[256];
} ZlReleaseInfo;

typedef struct {
    bool          checked;
    bool          checking;
    bool          installed_locally;
    char          installed_bin_path[ZL_PATH_MAX];
    char          installed_tag[64];
    ZlReleaseInfo release;
} ZlZuPatherInfo;

typedef struct {
    bool           checked;
    bool           checking;
    char           installed_zc_tag[64];
    bool           installed_zc_valid;
    bool           installed_zc_is_lite;
    bool           installed_zc_full_game;
    int            installed_zc_w;
    int            installed_zc_h;
    bool           installed_zc_official_spheres;
    ZlReleaseInfo  launcher;
    ZlReleaseInfo  compleluxe;
    ZlZuPatherInfo zupather;
    ZlReleaseInfo  zuluxer;
    bool           installed_zuluxer_valid;
    char           installed_zuluxer_tag[64];
    bool           zuluxer_coming_soon;
} ZlUpdateCheckResult;

/* Compare semver strings like v0.1, 0.8.1, v0.8.0.4, v0.6.1.2. Returns -1, 0, +1. */
int zl_compare_semver(const char *a, const char *b);

/* Current compile-time OS enum. */
ZlTargetOs zl_current_target_os(void);

/* Parse GitHub /releases/latest OR GitLab /releases?per_page=1 JSON immune to nested "uploader":{}. */
bool zl_parse_release_json(
    const char *json,
    int provider,
    ZlTargetApp app,
    bool want_lite,
    ZlTargetOs os_kind,
    bool for_zc_assets_unpack,
    ZlReleaseInfo *out
);

/* Read / write .zl_zc_meta.ini inside extras/patch/<slot>/. */
bool zl_zc_write_installed_meta(
    const char *game_root,
    const char *patch_slot,
    bool is_lite,
    const char *tag,
    bool full_game,
    int target_w,
    int target_h,
    bool official_spheres,
    const char *provider_str
);

bool zl_zc_read_installed_meta(
    const char *game_root,
    bool *out_present,
    bool *out_is_lite,
    char *out_tag,
    size_t tag_cap,
    bool *out_full_game,
    int *out_w,
    int *out_h,
    bool *out_official_spheres
);

/* Check both ZuLauncher and ZuCompleluxe (Full if auth/installed, plus Lite fallback) simultaneously. */
void zl_check_all_updates(
    const char *game_root,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    ZlUpdateCheckResult *out
);

/* Download a release asset cleanly using auth when private (GitHub API Accept: octet-stream, GitLab headers). */
bool zl_download_release_asset(
    const ZlReleaseInfo *rel,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    const char *dst_path,
    zl_log_fn logger,
    void *log_ctx
);

/* Clean old .old / .new files left by self-update atomic swap. */
void zl_updater_cleanup_self_residuals(const char *self_path);

/* Apply self-update for ZuLauncher: download, verify PE/ELF magic, atomic self-swap & relaunch. */
bool zl_apply_launcher_self_update(
    const ZlReleaseInfo *rel,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    const char *self_path,
    zl_log_fn logger,
    void *log_ctx,
    bool *out_should_exit
);

/* Download and apply latest ZuCompleluxe/ZuCompleluxe-lite into extras/ preserving installed options. */
bool zl_apply_zucompleluxe_update(
    const char *game_root,
    const ZlUpdateCheckResult *chk,
    const ZlRepoAuth *auth,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
);

/* Inspect local extras/tools/ZuPather/ and fetch latest ZuPather release metadata. */
void zl_refresh_local_zupather(const char *game_root, ZlZuPatherInfo *out);
void zl_check_zupather(
    const char *game_root,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    ZlZuPatherInfo *out
);

/* Download and extract ZuPather into <game_root>/extras/tools/ZuPather/. */
bool zl_download_zupather(
    const char *game_root,
    ZlZuPatherInfo *info,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    zl_log_fn logger,
    void *log_ctx
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_UPDATER_H */
