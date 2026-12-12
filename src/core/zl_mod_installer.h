#ifndef ZL_MOD_INSTALLER_H
#define ZL_MOD_INSTALLER_H

#include "zl_fs.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZL_PKG_MOD = 0,
    ZL_PKG_PATCH
} ZlPackageKind;

typedef enum {
    ZL_PROBE_INVALID = 0,
    ZL_PROBE_DIRECT_VALID,
    ZL_PROBE_NEEDS_CONFIRM
} ZlProbeOutcome;

#define ZL_MAX_PKG_CANDS 8

typedef struct {
    char          display_name[256];
    char          resolved_path[ZL_PATH_MAX]; /* Folder path or ZIP internal prefix ("", "sub/") */
    bool          is_parent;
    bool          is_zip;
    ZlPackageKind detected_kind;
    int           file_count;
} ZlModCandidate;

typedef struct {
    ZlProbeOutcome outcome;
    bool           is_zip;
    char           source_path[ZL_PATH_MAX];
    char           temp_extract_dir[ZL_PATH_MAX];
    char           error_msg[256];
    ZlModCandidate direct;
    ZlModCandidate cands[ZL_MAX_PKG_CANDS];
    int            cand_count;
    char           suggested_name[128];
} ZlModProbeResult;

/* Inspect an archive (.zip/.rar/.7z/.tar*) or folder (with 1-level parent & child fallback). */
bool zl_probe_mod_source(const char *source_path, ZlModProbeResult *out);

/* Clean up any temporary extracted directory held by probe. */
void zl_probe_cleanup(ZlModProbeResult *probe);

/* Install a validated direct or confirmed candidate into extras/mods/<name> or extras/patch/<name>. */
bool zl_install_mod_candidate(
    const char *game_root,
    const ZlModProbeResult *probe,
    const ZlModCandidate *chosen,
    ZlPackageKind kind,
    const char *custom_name,
    zl_log_fn logger,
    void *log_ctx
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_MOD_INSTALLER_H */
