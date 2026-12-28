#ifndef ZL_VALIDATOR_H
#define ZL_VALIDATOR_H

#include "zl_fs.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZL_STATE_INVALID = 0,
    ZL_STATE_MISSING_ASSETS,
    ZL_STATE_VANILLA,
    ZL_STATE_RESIDUAL_DIRTY,
    ZL_STATE_PATCHED_ONLY,
    ZL_STATE_PATCHED_FULL
} ZlFolderState;

typedef enum {
    ZL_EDITION_UNKNOWN = 0,
    ZL_EDITION_GAMEHOUSE,
    ZL_EDITION_REALARCADE,
    ZL_EDITION_POPCAP_DIRECT,
    ZL_EDITION_STEAM
} ZlRetailEdition;

#define ZL_MAX_MISSING_FILES 32
#define ZL_MAX_NEARBY_CANDS  8

typedef struct {
    char          root_dir[ZL_PATH_MAX];
    ZlFolderState state;
    ZlRetailEdition edition;
    char          edition_name[64];
    bool          dir_exists;
    bool          has_exe;
    char          exe_name[128];
    bool          is_pe_patched;
    bool          is_steam_container;
    bool          is_upx;
    bool          has_main_pak;
    int           pak_entries;
    bool          has_modules_dir;
    bool          has_bak;
    bool          has_bak_fullgame_flag;
    bool          has_extras_dir;
    bool          has_residual_files;
    bool          has_compleluxe_levels_xml;
    bool          has_zuluxer_levels_xml;
    bool          is_zuluxer;
    bool          has_zumatest_log;
    bool          is_lite_patched;
    int           missing_count;
    char          missing_files[ZL_MAX_MISSING_FILES][128];
} ZlValidationReport;

typedef struct {
    char          path[ZL_PATH_MAX];
    bool          is_parent;
    ZlValidationReport report;
} ZlNearbyCandidate;

const char *zl_state_label(ZlFolderState st);
const char *zl_edition_label(ZlRetailEdition ed);

/* Validate dir_path across GameHouse, RealArcade, PopCap Direct, Steam, and main.pak variants. */
void zl_validate_zuma_dir(const char *dir_path, ZlValidationReport *out);

/* When dir_path is INVALID, inspect 1 parent level and immediate children for valid Zuma folders. */
int  zl_probe_nearby_zuma_dirs(const char *dir_path, ZlNearbyCandidate *out_cands, int max_cands);

/* Helper: returns true if an executable (outer PE or inner Steam DRM PE) has .zdata / .zldr / .zres / .zabi. */
bool zl_pe_inspect_exe(const char *exe_path, bool *out_patched, bool *out_steam, bool *out_upx, int *out_linker_major);

/* Helper: checks whether a mod's levels/levels.xml uses ZuCompleluxe-only syntax (<Variant, colorramp, opacity, blend). */
bool zl_mod_requires_zucompleluxe(const char *mod_dir);

/* Helper: checks whether a mod is Zuma Luxor Enhanced / requires ZuLuxer (zumaluxorport / 7-color Luxor). */
bool zl_mod_requires_zuluxer(const char *mod_dir);

#ifdef __cplusplus
}
#endif

#endif /* ZL_VALIDATOR_H */
