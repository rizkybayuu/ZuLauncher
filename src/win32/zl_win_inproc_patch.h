#ifndef ZL_WIN_INPROC_PATCH_H
#define ZL_WIN_INPROC_PATCH_H

#include "../core/zl_zc_installer.h"
#include "../core/zl_validator.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Runs pure-C in-process PE patching and asset staging when an asset bundle (.apk/.zip) is used. */
bool zl_win_inproc_patch_stage(
    const char *assets_dir,
    const char *stage_dir,
    const ZlZcInstallOpts *opts,
    zl_log_fn logger,
    void *log_ctx
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_WIN_INPROC_PATCH_H */
