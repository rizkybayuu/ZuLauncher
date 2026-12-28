#ifndef ZL_MIGRATOR_H
#define ZL_MIGRATOR_H

#include "zl_fs.h"
#include "zl_validator.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Migrate an already-patched root directory (ZL_STATE_PATCHED_ONLY or ZL_STATE_PATCHED_FULL)
 * into extras/patch/<patch_name>/ and (when Full-Game) extras/mods/<mod_name>/,
 * restoring ./ to clean Vanilla. */
bool zl_migrate_root_to_extras(
    const char *game_root,
    const char *patch_name,
    const char *mod_name,
    zl_log_fn logger,
    void *log_ctx
);

/* Compare stage_dir against clean vanilla_dir and split ZuCompleluxe patch vs Full-Game mod
 * files cleanly into game_root/extras/patch/<patch_name>/ and game_root/extras/mods/<mod_name>/. */
bool zl_split_staged_zucompleluxe(
    const char *vanilla_dir,
    const char *stage_dir,
    bool is_full_game,
    const char *patch_name,
    const char *mod_name,
    zl_log_fn logger,
    void *log_ctx
);

/* Ensure patch_dir/properties/resources_extra.xml does not reference Full-Game-only
 * composite main menu button assets (MM_BUTTON / MM_BUTTON_TRIGGER) when mmbutton
 * is absent from patch_dir, and is delta-only (no legacy full-copy vanilla entries). */
bool zl_sanitize_patch_resources_extra(const char *game_root, const char *patch_dir);

/* Enforce pure-engine contract on patch_dir: if images/, imagescustomres/,
 * properties/overlay.xml, properties/transitions.xml, or properties/resources.xml
 * exist inside patch_dir, copy any missing visual assets into
 * game_root/extras/mods/Zuma Compleluxe/ (when present) before removing them. */
bool zl_prune_patch_non_engine_files(
    const char *game_root,
    const char *patch_dir,
    zl_log_fn logger,
    void *log_ctx
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_MIGRATOR_H */
