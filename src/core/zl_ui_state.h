#ifndef ZL_UI_STATE_H
#define ZL_UI_STATE_H

#include "zl_extras.h"
#include "zl_fs.h"
#include "zl_mod_installer.h"
#include "zl_validator.h"
#include "zl_zc_installer.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZL_MODAL_NONE = 0,
    ZL_MODAL_NEARBY_ZUMA,
    ZL_MODAL_MOD_SOURCE,
    ZL_MODAL_MOD_CONFIRM,
    ZL_MODAL_ZC_INSTALL,
    ZL_MODAL_PROGRESS,
    ZL_MODAL_ABOUT
} ZlModalKind;

typedef enum {
    ZL_ACTION_NONE = 0,
    ZL_ACTION_PICK_ZUMA_DIR,
    ZL_ACTION_PICK_MOD_ARCHIVE,
    ZL_ACTION_PICK_MOD_DIR,
    ZL_ACTION_PICK_MOD_UNIFIED,
    ZL_ACTION_PICK_ZC_LOCAL_FILE,
    ZL_ACTION_SETUP_SEPARATE,
    ZL_ACTION_RUN_ZC_INSTALL,
    ZL_ACTION_LAUNCH_GAME,
    ZL_ACTION_TOGGLE_THEME,
    ZL_ACTION_SAVE_CFG,
    ZL_ACTION_GRANT_STORAGE,
    ZL_ACTION_EXIT
} ZlPlatformAction;

#define ZL_MAX_LOG_LINES 14

typedef struct {
    char               game_root[ZL_PATH_MAX];
    ZlValidationReport report;
    ZlExtrasCatalog    catalog;
    ZlConfig           cfg;

    /* Android/permission capability flag (always true on Windows/Linux) */
    bool               has_storage_perm;

    /* Menu bar state (0=none, 1=File, 2=View, 3=Settings, 4=Help) */
    int                open_menu;

    /* Scroll offsets for dual rectangular panes (Left = Mods, Right = Patches) */
    float              mods_scroll_y;
    float              patches_scroll_y;
    float              mods_content_h;
    float              patches_content_h;
    float              mods_view_h;
    float              patches_view_h;
    bool               pointer_down;

    /* Modals */
    ZlModalKind        modal;
    ZlNearbyCandidate  nearby_cands[ZL_MAX_NEARBY_CANDS];
    int                nearby_count;
    int                nearby_selected;

    ZlModProbeResult   mod_probe;
    int                mod_cand_idx;
    ZlPackageKind      mod_kind_override;
    char               mod_custom_name[128];

    ZlZcInstallOpts    zc_opts;
    bool               busy;
    char               busy_title[128];
    char               status_line[256];
    char               logs[ZL_MAX_LOG_LINES][256];
    int                log_count;

    /* Queued action for the platform event loop */
    ZlPlatformAction   pending_action;
} ZlUiState;

typedef struct {
    uint32_t workspace_bg;
    uint32_t card_bg;
    uint32_t card_active_bg;
    uint32_t card_border;
    uint32_t bar_bg;
    uint32_t bar_border;
    uint32_t pane_bg;
    uint32_t btn_bg;
    uint32_t btn_hover;
    uint32_t btn_pressed;
    uint32_t btn_border;
    uint32_t text_primary;
    uint32_t text_secondary;
    uint32_t text_accent_blue;
    uint32_t text_accent_green;
    uint32_t text_accent_red;
    uint32_t text_accent_amber;
    uint32_t text_dim;
    uint32_t ver_badge_bg;
    uint32_t modal_backdrop;
} ZlThemePalette;

void zl_ui_init(ZlUiState *st, const char *initial_dir);
void zl_ui_set_game_dir(ZlUiState *st, const char *dir_path);
void zl_ui_refresh(ZlUiState *st);
void zl_ui_push_log(ZlUiState *st, const char *line);
void zl_ui_begin_mod_source(ZlUiState *st, const char *source_path);
const ZlThemePalette *zl_ui_palette(int theme);

/* Platform-agnostic Clay UI construction (must be wrapped in Clay_BeginLayout / Clay_EndLayout). */
void zl_ui_build_clay_tree(ZlUiState *st, float win_w, float win_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta);

/* Interactive scroll routing for dual rectangular Mod/Patch panes. */
void zl_ui_handle_scroll(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dy);

#ifdef __cplusplus
}
#endif

#endif /* ZL_UI_STATE_H */
