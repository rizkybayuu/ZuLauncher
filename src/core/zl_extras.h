#ifndef ZL_EXTRAS_H
#define ZL_EXTRAS_H

#include "zl_fs.h"
#include "zl_validator.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZL_MAX_ITEMS 128

typedef struct {
    char name[128];
    char dir_path[ZL_PATH_MAX];
    int  file_count;
    bool has_levels_xml;
    bool has_images;
    bool has_overlay_xml;
    bool has_exe;
    char exe_name[128];
    int  dll_count;
} ZlExtraItem;

typedef struct {
    ZlExtraItem mods[ZL_MAX_ITEMS];
    int         mod_count;
    ZlExtraItem patches[ZL_MAX_ITEMS];
    int         patch_count;
} ZlExtrasCatalog;

typedef struct {
    char last_game_dir[ZL_PATH_MAX];
    char selected_mod[128];     /* "" = Vanilla Assets */
    char selected_patch[128];   /* "" = Vanilla Engine */
    bool share_vanilla_userdata;
    bool use_zumatest_log;      /* Applies ONLY when root zumatest.log exists */
    int  theme;                 /* 0 = Dark, 1 = Light */
    int  auto_update_mode;      /* 0 = Off, 1 = Always Ask, 2 = Update Automatically */
} ZlConfig;

void zl_extras_scan(const char *game_root, ZlExtrasCatalog *out);
bool zl_extras_delete_item(const char *game_root, bool is_patch, const char *name);

void zl_config_defaults(ZlConfig *cfg);
bool zl_config_load(const char *game_root, ZlConfig *cfg);
bool zl_config_save(const char *game_root, const ZlConfig *cfg);

/* Compute isolated or shared userdata directory for the active (mod, patch) pair. */
void zl_resolve_userdata_dir(
    const char *game_root,
    const ZlConfig *cfg,
    char *out_dir,
    size_t cap
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_EXTRAS_H */
