#ifndef ZL_UI_STATE_H
#define ZL_UI_STATE_H

#include "zl_extras.h"
#include "zl_featured.h"
#include "zl_fs.h"
#include "zl_mod_installer.h"
#include "zl_repo_auth.h"
#include "zl_updater.h"
#include "zl_validator.h"
#include "zl_zc_installer.h"
#include <stdbool.h>
#include <stdint.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
#define ZL_MOBILE_UI 1
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZL_MODAL_NONE = 0,
    ZL_MODAL_NEARBY_ZUMA,
    ZL_MODAL_MOD_SOURCE,
    ZL_MODAL_MOD_CONFIRM,
    ZL_MODAL_ZC_INSTALL,
    ZL_MODAL_ZULUXER_INSTALL,
    ZL_MODAL_GITHUB,
    ZL_MODAL_GITLAB,
    ZL_MODAL_UPDATES,
    ZL_MODAL_ZUPATHER,
    ZL_MODAL_PREFERENCES,
    ZL_MODAL_SHORTCUTS,
    ZL_MODAL_COFFEE,
    ZL_MODAL_PROGRESS,
    ZL_MODAL_ABOUT,
    ZL_MODAL_DELETE_CONFIRM,
    ZL_MODAL_SAFEGUARD,
    ZL_MODAL_RENAME_ITEM
} ZlModalKind;

typedef enum {
    ZL_ACTION_NONE = 0,
    ZL_ACTION_PICK_ZUMA_DIR,
    ZL_ACTION_PICK_MOD_ARCHIVE,
    ZL_ACTION_PICK_MOD_DIR,
    ZL_ACTION_PICK_MOD_UNIFIED,
    ZL_ACTION_PICK_ZC_LOCAL_FILE,
    ZL_ACTION_PICK_LUXOR_DIR,
    ZL_ACTION_PICK_LUXOR_MJZ,
    ZL_ACTION_PICK_ZULUXER_LOCAL_FILE,
    ZL_ACTION_RUN_ZULUXER_INSTALL,
    ZL_ACTION_SETUP_SEPARATE,
    ZL_ACTION_RUN_ZC_INSTALL,
    ZL_ACTION_LAUNCH_GAME,
    ZL_ACTION_QUIT_GAME,
    ZL_ACTION_TOGGLE_THEME,
    ZL_ACTION_SAVE_CFG,
    ZL_ACTION_GRANT_STORAGE,
    ZL_ACTION_VERIFY_REPO_AUTH,
    ZL_ACTION_DISCONNECT_REPO,
    ZL_ACTION_PASTE_TOKEN,
    ZL_ACTION_PROMPT_TOKEN_INPUT,
    ZL_ACTION_CHECK_UPDATES,
    ZL_ACTION_APPLY_LAUNCHER_UPDATE,
    ZL_ACTION_APPLY_ZC_UPDATE,
    ZL_ACTION_APPLY_ALL_UPDATES,
    ZL_ACTION_CHECK_ZUPATHER,
    ZL_ACTION_DOWNLOAD_ZUPATHER,
    ZL_ACTION_LAUNCH_ZUPATHER,
    ZL_ACTION_REFRESH_CATALOG,
    ZL_ACTION_INSTALL_FEATURED,
    ZL_ACTION_COMPRESS_MOD_MO3,
    ZL_ACTION_COPY_LOG,
    ZL_ACTION_OPEN_URL,
    ZL_ACTION_EXIT
} ZlPlatformAction;

#define ZL_MAX_LOG_LINES 256

#define ZL_KEY_LEFT   0x1001
#define ZL_KEY_RIGHT  0x1002
#define ZL_KEY_HOME   0x1003

typedef struct {
    char                game_root[ZL_PATH_MAX];
    ZlValidationReport  report;
    ZlExtrasCatalog     catalog;
    ZlConfig            cfg;

    /* Android/permission capability flag (always true on Windows/Linux) */
    bool                has_storage_perm;

    /* Menu bar state (0=none, 1=File, 2=View, 3=Settings, 4=Help) */
    int                 open_menu;
    bool                show_view_theme_sub;
    bool                show_help_autoupd_sub;

    /* Segmented mode switch matching ZuCompleluxe ZCToolbar (false=Vanilla, true=Mods & Patches) */
    bool                mods_mode;

    /* Modal dropdown / draft controls */
    int                 open_zc_combo;       /* 0=none, 1=Resolution, 2=Ball Spheres */
    int                 zc_res_preset;       /* 0=640x480, 1=1200x675, 2=Custom */
    int                 open_pref_combo;     /* 0=none, 1=Theme, 2=Auto-Update, 3=Safeguard Rule */
    int                 pref_draft_theme;    /* 0=Dark, 1=Light, 2=System Default */
    int                 pref_draft_upd;
    bool                pref_draft_remember;
    bool                pref_draft_autoscroll;
    bool                pref_draft_min_launch;
    bool                pref_draft_share_saves;
    bool                pref_draft_use_ztl;
    bool                pref_draft_warn_sess[ZL_SAFEGUARD_COUNT];
    bool                pref_draft_warn_perm[ZL_SAFEGUARD_COUNT];
    int                 pref_sel_safeguard;

    /* System theme & session safeguards */
    bool                system_dark;
    bool                warn_session[ZL_SAFEGUARD_COUNT];
    bool                pending_beep;
    bool                pending_beep_warn;

    /* Safeguard / confirmation modal state */
    int                 safe_id;
    int                 safe_flow;           /* 1=RemoveItem, 2=SeparateRoot, 3=LaunchModNoPatch, 4=EnableShareSaves */
    bool                safe_is_danger;
    char                safe_title[96];
    char                safe_header[128];
    char                safe_path_box[256];
    char                safe_body[512];
    char                safe_ok_lbl[48];
    char                safe_cancel_lbl[48];
    float               safe_ok_w;
    bool                safe_chk_session;
    bool                safe_chk_perm;

    /* Scroll offsets for dual rectangular panes & Diagnostic Console */
    float               mods_scroll_y;
    float               patches_scroll_y;
    float               mods_content_h;
    float               patches_content_h;
    float               mods_view_h;
    float               patches_view_h;
    float               console_scroll_y;
    float               console_content_h;
    float               console_view_h;
    float               console_scroll_x;
    float               console_content_w;
    float               console_view_w;
    int                 scroll_drag_kind;    /* 0=none, 1=ModsVSB, 2=PatchesVSB, 3=ConVSB, 4=ConHSB, 5=ConPan */
    float               scroll_drag_start_x;
    float               scroll_drag_start_y;
    float               scroll_drag_start_sx;
    float               scroll_drag_start_sy;
    bool                scroll_console_to_bottom;
    float               modal_scroll_y;
    int                 copy_log_ticks;
    bool                pointer_down;

    /* Modals */
    ZlModalKind         modal;
    ZlNearbyCandidate   nearby_cands[ZL_MAX_NEARBY_CANDS];
    int                 nearby_count;
    int                 nearby_selected;

    ZlModProbeResult    mod_probe;
    int                 mod_cand_idx;
    ZlPackageKind       mod_kind_override;
    char                mod_custom_name[128];

    int                 del_confirm_kind;    /* 0=Mod, 1=Patch, 2=Tool (ZuPather) */
    char                del_confirm_name[128];

    /* Right-click context menu for Mods / Patches / ZuPather rows */
    int                 ctx_menu_kind;       /* 0=none, 1=Mod, 2=Patch, 3=Tool (ZuPather) */
    int                 ctx_menu_index;
    char                ctx_menu_name[128];
    float               ctx_menu_x;
    float               ctx_menu_y;

    /* Rename modal state */
    int                 rename_kind;         /* 0=Mod, 1=Patch */
    char                rename_old_name[128];
    char                rename_input[128];
    char                rename_error[160];
    char                compress_mod_name[128];

    ZlZcInstallOpts     zc_opts;
    ZlZcInstallOpts     zlx_opts;
    bool                busy;
    bool                game_running;
    char                busy_title[128];
    char                status_line[256];
    char                logs[ZL_MAX_LOG_LINES][256];
    int                 log_count;

    /* Auth, Dual Updates, Featured Catalog & ZuPather */
    ZlRepoAuth          auth;
    ZlUpdateCheckResult updates;
    ZlZuPatherInfo      zupather;
    ZlFeaturedCatalog   featured;
    int                 selected_featured_idx;
    char                repo_token_input[512];
    char                repo_status[2][160];
    char                repo_detail[2][256];
    bool                repo_busy[2];
    float               caret_anim_t;
    int                 shortcuts_page;
    int                 pending_prov;
    char                pending_url[512];
    ZlModalKind         auth_return_modal;

    /* Queued action for the platform event loop */
    ZlPlatformAction    pending_action;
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
void zl_ui_set_system_dark(ZlUiState *st, bool is_dark);
bool zl_ui_is_dark(const ZlUiState *st);
const ZlThemePalette *zl_ui_palette_for(const ZlUiState *st);
bool zl_ui_safeguard_is_muted(const ZlUiState *st, int safe_id);

/* Platform-agnostic Clay UI construction (must be wrapped in Clay_BeginLayout / Clay_EndLayout). */
void zl_ui_build_clay_tree(ZlUiState *st, float win_w, float win_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta);
bool zl_ui_sync_scroll_metrics(ZlUiState *st);

/* Desktop native-window modal specification & Clay tree (used by Linux/Win32 separate modal window). */
bool zl_ui_get_modal_spec(const ZlUiState *st, int *out_kind, char *out_title, size_t title_cap, int *out_w, int *out_h);
int  zl_ui_measure_modal_height(ZlUiState *st, int modal_w, int max_h);
void zl_ui_build_modal_clay_tree(ZlUiState *st, float modal_w, float modal_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta);

/* Format all console log lines into out_buf (separated by \n) for Copy button. */
void zl_ui_format_all_logs(const ZlUiState *st, char *out_buf, size_t cap);

/* Interactive scroll routing for dual rectangular Mod/Patch panes & Diagnostic Console. */
void zl_ui_handle_scroll(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dy);
void zl_ui_handle_scroll_ex(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dx, float wheel_dy, bool shift_down);
bool zl_ui_handle_pointer_down(ZlUiState *st, float px, float py);
bool zl_ui_handle_pointer_move(ZlUiState *st, float px, float py);
void zl_ui_handle_pointer_up(ZlUiState *st);
bool zl_ui_handle_right_click(ZlUiState *st, float px, float py);

/* Keyboard & token-input helpers for shortcuts & Connect to GitHub/GitLab modals. */
void zl_ui_on_text_input(ZlUiState *st, const char *utf8_text);
void zl_ui_on_key(ZlUiState *st, int key_code, bool ctrl_down);
void zl_ui_paste_token(ZlUiState *st, const char *clip_text);

/* Modal launchers & close helper usable from CLI/host shortcuts. */
void zl_ui_open_auth_modal(ZlUiState *st, int prov, ZlModalKind return_modal);
void zl_ui_open_updates_modal(ZlUiState *st, bool trigger_check);
void zl_ui_open_zupather_modal(ZlUiState *st, bool trigger_check);
void zl_ui_close_modal(ZlUiState *st);

#ifdef __cplusplus
}
#endif

#endif /* ZL_UI_STATE_H */
