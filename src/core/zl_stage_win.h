#ifndef ZL_STAGE_WIN_H
#define ZL_STAGE_WIN_H

#include "zl_extras.h"
#include "zl_fs.h"
#include "zl_validator.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char game_root[ZL_PATH_MAX];
    char runtime_dir[ZL_PATH_MAX];
    char userdata_dir[ZL_PATH_MAX];
    char patch_dir[ZL_PATH_MAX];
    char mod_dir[ZL_PATH_MAX];
    char exe_rel[128];
    bool use_staging;
} ZlLaunchPlan;

/* Prepare staging directory (Windows: extras/.runtime/ hardlinks; POSIX: direct root when vanilla or path metadata). */
bool zl_prepare_launch_plan(
    const char *game_root,
    const ZlValidationReport *rep,
    const ZlConfig *cfg,
    ZlLaunchPlan *out_plan,
    zl_log_fn logger,
    void *log_ctx
);

/* Sync saved userdata & zucomplexconf.ini back out of runtime_dir and remove extras/.runtime/. */
void zl_finish_launch_plan(const ZlLaunchPlan *plan, zl_log_fn logger, void *log_ctx);

#ifdef __cplusplus
}
#endif

#endif /* ZL_STAGE_WIN_H */
