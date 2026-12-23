#ifndef ZL_FEATURED_H
#define ZL_FEATURED_H

#include "zl_extras.h"
#include "zl_fs.h"
#include "zl_repo_auth.h"
#include "zl_zc_installer.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZL_MAX_FEATURED 16

typedef enum {
    ZL_TIER_OFFICIAL = 0,
    ZL_TIER_PARTNERED = 1
} ZlFeaturedTier;

typedef enum {
    ZL_FEAT_ZUCOMPLELUXE = 0,
    ZL_FEAT_PATCH = 1,
    ZL_FEAT_MOD = 2,
    ZL_FEAT_WEB = 3,
    ZL_FEAT_PATCHER = 4
} ZlFeaturedKind;

typedef struct {
    char           id[64];
    char           title[96];
    char           description[256];
    ZlFeaturedTier tier;
    ZlFeaturedKind kind;
    char           slot_name[96];
    char           mod_slot_name[96];
    char           github_repo[128];
    char           gitlab_repo[128];
    char           download_url[512];
    char           homepage_url[512];
    char           latest_tag[32];
    bool           coming_soon;
    bool           enabled;
    bool           installed;
} ZlFeaturedEntry;

typedef struct {
    ZlFeaturedEntry items[ZL_MAX_FEATURED];
    int             count;
    bool            online_loaded;
    bool            checking;
} ZlFeaturedCatalog;

void zl_featured_init_defaults(ZlFeaturedCatalog *cat);
void zl_featured_refresh_installed(const char *game_root, const ZlExtrasCatalog *extras, ZlFeaturedCatalog *cat);
bool zl_featured_merge_json(ZlFeaturedCatalog *cat, const char *json_text);
bool zl_featured_load_local(const char *game_root, ZlFeaturedCatalog *cat);
bool zl_featured_fetch_online(const char *game_root, const ZlHttpTransport *http, ZlFeaturedCatalog *out_cat);
bool zl_featured_install_entry(
    const char *game_root,
    const ZlFeaturedEntry *entry,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    const ZlZcPlatformHooks *zc_hooks,
    zl_log_fn logger,
    void *log_ctx
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_FEATURED_H */
