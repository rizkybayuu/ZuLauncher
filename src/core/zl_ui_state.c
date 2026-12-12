#define _POSIX_C_SOURCE 200809L
#include "zl_ui_state.h"
#include "zl_version.h"

#include "../../third_party/clay/clay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Exact ZuCompleluxe / ZuPather RGB Dark & Light Palettes (R, G, B, A packed RGBA32) */
static const ZlThemePalette s_dark = {
    .workspace_bg      = 0x1C1F25FFu, /* RGB(28, 31, 37) */
    .card_bg           = 0x1C2028FFu, /* RGB(28, 32, 40) */
    .card_active_bg    = 0x1B2E26FFu,
    .card_border       = 0x373E4BFFu, /* RGB(55, 62, 75) */
    .bar_bg            = 0x16181CFFu, /* RGB(22, 24, 28) */
    .bar_border        = 0x2C3038FFu, /* RGB(44, 48, 56) */
    .pane_bg           = 0x121419FFu, /* inset_bg RGB(18, 20, 25) */
    .btn_bg            = 0x242830FFu, /* RGB(36, 40, 48) */
    .btn_hover         = 0x2D3440FFu, /* RGB(45, 52, 64) */
    .btn_pressed       = 0x14161BFFu, /* RGB(20, 22, 27) */
    .btn_border        = 0x3E4552FFu, /* RGB(62, 69, 82) */
    .text_primary      = 0xDEE2EBFFu, /* RGB(222, 226, 235) */
    .text_secondary    = 0xA0A8B6FFu, /* RGB(160, 168, 182) */
    .text_accent_blue  = 0x61AFEFFFu, /* RGB(97, 175, 239) */
    .text_accent_green = 0x98C379FFu, /* RGB(152, 195, 121) */
    .text_accent_red   = 0xE06C75FFu, /* RGB(224, 108, 117) */
    .text_accent_amber = 0xE5C07BFFu, /* RGB(229, 192, 123) */
    .text_dim          = 0x6E7684FFu, /* RGB(110, 118, 132) */
    .ver_badge_bg      = 0x2D3441FFu, /* RGB(45, 52, 65) */
    .modal_backdrop    = 0x0A0C10C8u
};

static const ZlThemePalette s_light = {
    .workspace_bg      = 0xEEF0F4FFu, /* RGB(238, 240, 244) */
    .card_bg           = 0xFFFFFFFFu, /* RGB(255, 255, 255) */
    .card_active_bg    = 0xE7F3EAFFu,
    .card_border       = 0xD7DCE6FFu, /* RGB(215, 220, 230) */
    .bar_bg            = 0xE1E4EAFFu, /* RGB(225, 228, 234) */
    .bar_border        = 0xB4B9C3FFu, /* RGB(180, 185, 195) */
    .pane_bg           = 0xF4F6FAFFu, /* inset_bg RGB(244, 246, 250) */
    .btn_bg            = 0xFFFFFFFFu, /* RGB(255, 255, 255) */
    .btn_hover         = 0xEBF0F8FFu, /* RGB(235, 240, 248) */
    .btn_pressed       = 0xDADEE6FFu, /* RGB(218, 222, 230) */
    .btn_border        = 0xAFB6C2FFu, /* RGB(175, 182, 194) */
    .text_primary      = 0x20242CFFu, /* RGB(32, 36, 44) */
    .text_secondary    = 0x555C69FFu, /* RGB(85, 92, 105) */
    .text_accent_blue  = 0x185AAFFFu, /* RGB(24, 90, 175) */
    .text_accent_green = 0x167D32FFu, /* RGB(22, 125, 50) */
    .text_accent_red   = 0xB92D28FFu, /* RGB(185, 45, 40) */
    .text_accent_amber = 0xAF6E0AFFu, /* RGB(175, 110, 10) */
    .text_dim          = 0x737A87FFu, /* RGB(115, 122, 135) */
    .ver_badge_bg      = 0xDAE0EBFFu, /* RGB(218, 224, 235) */
    .modal_backdrop    = 0x181C24A0u
};

#ifdef __ANDROID__
#define ZL_UI_MENU_BAR_H    34.0f
#define ZL_UI_MENU_BTN_H    28.0f
#define ZL_UI_MENU_ITEM_H   34.0f
#define ZL_UI_TOOLBAR_H     42.0f
#define ZL_UI_TB_BTN_H      30.0f
#define ZL_UI_ACT_BTN_H     32.0f
#define ZL_UI_FOOTER_BTN_H  38.0f
#define ZL_UI_ITEM_ROW_H    32.0f
#define ZL_UI_MODAL_BTN_H   34.0f
#else
#define ZL_UI_MENU_BAR_H    22.0f
#define ZL_UI_MENU_BTN_H    20.0f
#define ZL_UI_MENU_ITEM_H   22.0f
#define ZL_UI_TOOLBAR_H     40.0f
#define ZL_UI_TB_BTN_H      26.0f
#define ZL_UI_ACT_BTN_H     28.0f
#define ZL_UI_FOOTER_BTN_H  28.0f
#define ZL_UI_ITEM_ROW_H    26.0f
#define ZL_UI_MODAL_BTN_H   28.0f
#endif

static Clay_Color c_col(uint32_t rgba) {
    return (Clay_Color){
        (float)((rgba >> 24) & 0xFFu),
        (float)((rgba >> 16) & 0xFFu),
        (float)((rgba >> 8) & 0xFFu),
        (float)(rgba & 0xFFu)
    };
}

static Clay_String c_str(const char *s) {
    if (!s) s = "";
    return (Clay_String){ .isStaticallyAllocated = false, .length = (int32_t)strlen(s), .chars = s };
}

static void middle_ellipsize_chars(const char *src, int max_chars, char *out, size_t cap) {
    if (!out || cap == 0) return;
    if (!src || !src[0]) { out[0] = '\0'; return; }
    size_t len = strlen(src);
    if (max_chars < 14 || (int)len <= max_chars) {
        snprintf(out, cap, "%s", src);
        return;
    }
    int head = (max_chars - 3) / 2;
    int tail = max_chars - 3 - head;
    if (head < 4) head = 4;
    if (tail < 4) tail = 4;
    if ((size_t)(head + tail + 3) >= len) {
        snprintf(out, cap, "%s", src);
        return;
    }
    snprintf(out, cap, "%.*s...%s", head, src, src + len - (size_t)tail);
}

static bool can_separate_root(const ZlUiState *st) {
    return st && !st->busy &&
           (st->report.state == ZL_STATE_PATCHED_ONLY ||
            st->report.state == ZL_STATE_PATCHED_FULL ||
            st->report.state == ZL_STATE_RESIDUAL_DIRTY);
}

static bool can_install_to_extras(const ZlUiState *st) {
    return st && !st->busy && st->report.state == ZL_STATE_VANILLA;
}

static bool can_launch_game(const ZlUiState *st) {
    return st && !st->busy && st->report.state == ZL_STATE_VANILLA;
}

const ZlThemePalette *zl_ui_palette(int theme) {
    return theme == 1 ? &s_light : &s_dark;
}

void zl_ui_push_log(ZlUiState *st, const char *line) {
    if (!st || !line) return;
    snprintf(st->status_line, sizeof(st->status_line), "%s", line);
    if (st->log_count >= ZL_MAX_LOG_LINES) {
        memmove(st->logs[0], st->logs[1], sizeof(st->logs[0]) * (ZL_MAX_LOG_LINES - 1));
        st->log_count = ZL_MAX_LOG_LINES - 1;
    }
    snprintf(st->logs[st->log_count++], sizeof(st->logs[0]), "%s", line);
}

void zl_ui_refresh(ZlUiState *st) {
    if (!st) return;
    zl_validate_zuma_dir(st->game_root, &st->report);
    zl_extras_scan(st->game_root, &st->catalog);
    zl_refresh_local_zupather(st->game_root, &st->zupather);

    if (st->cfg.selected_mod[0]) {
        bool found = false;
        for (int i = 0; i < st->catalog.mod_count; ++i) {
            if (strcmp(st->catalog.mods[i].name, st->cfg.selected_mod) == 0) { found = true; break; }
        }
        if (!found) st->cfg.selected_mod[0] = '\0';
    }
    if (st->cfg.selected_patch[0]) {
        bool found = false;
        for (int i = 0; i < st->catalog.patch_count; ++i) {
            if (strcmp(st->catalog.patches[i].name, st->cfg.selected_patch) == 0) { found = true; break; }
        }
        if (!found) st->cfg.selected_patch[0] = '\0';
    }
}

void zl_ui_set_game_dir(ZlUiState *st, const char *dir_path) {
    if (!st || !dir_path || !dir_path[0]) return;
    snprintf(st->game_root, sizeof(st->game_root), "%s", dir_path);
    zl_path_normalize_slashes(st->game_root);
    zl_config_load(st->game_root, &st->cfg);
    zl_ui_refresh(st);

    if (st->report.state == ZL_STATE_INVALID) {
        int n = zl_probe_nearby_zuma_dirs(st->game_root, st->nearby_cands, ZL_MAX_NEARBY_CANDS);
        if (n > 0) {
            st->nearby_count = n;
            st->nearby_selected = 0;
            st->modal = ZL_MODAL_NEARBY_ZUMA;
            zl_ui_push_log(st, "[PROBE] Zuma Deluxe found in adjacent folder. Confirm selection.");
        } else {
            zl_ui_push_log(st, "[WARN] Selected folder does not contain a valid Zuma Deluxe installation.");
        }
    } else if (st->report.state == ZL_STATE_MISSING_ASSETS) {
        zl_ui_push_log(st, "[WARN] Zuma folder detected, but required vanilla assets are missing.");
    } else if (st->report.state == ZL_STATE_RESIDUAL_DIRTY) {
        zl_ui_push_log(st, "[WARN] Unclean root detected (residual mod/patch files). Click 'Clean Residual Files'.");
    } else if (st->report.state == ZL_STATE_PATCHED_FULL || st->report.state == ZL_STATE_PATCHED_ONLY) {
        zl_ui_push_log(st, "[INFO] Patched root detected. Click 'Separate into extras/' to isolate into extras/.");
    } else {
        zl_ui_push_log(st, "[READY] Clean Vanilla Zuma Deluxe verified.");
    }
}

static void refresh_auth_labels(ZlUiState *st) {
    if (st->auth.gh_connected && st->auth.gh_user[0]) {
        snprintf(st->repo_status[0], sizeof(st->repo_status[0]), "Connected as @%s", st->auth.gh_user);
        snprintf(st->repo_detail[0], sizeof(st->repo_detail[0]), "%s",
                 st->auth.gh_repo_ok ? "Verified private access to rizkybayuu/ZuCompleluxe. Full Edition downloads & updates unlocked."
                                     : "Signed in; click Verify Access to check private rizkybayuu/ZuCompleluxe access.");
    } else {
        snprintf(st->repo_status[0], sizeof(st->repo_status[0]), "Not Connected");
        snprintf(st->repo_detail[0], sizeof(st->repo_detail[0]),
                 "Enter a GitHub Personal Access Token (repo scope) to download or update ZuCompleluxe (Full).");
    }
    if (st->auth.gl_connected && st->auth.gl_user[0]) {
        snprintf(st->repo_status[1], sizeof(st->repo_status[1]), "Connected as @%s", st->auth.gl_user);
        snprintf(st->repo_detail[1], sizeof(st->repo_detail[1]), "%s",
                 st->auth.gl_repo_ok ? "Verified private access to rizkybayuu/ZuCompleluxe. Full Edition downloads & updates unlocked."
                                     : "Signed in; click Verify Access to check private rizkybayuu/ZuCompleluxe access.");
    } else {
        snprintf(st->repo_status[1], sizeof(st->repo_status[1]), "Not Connected");
        snprintf(st->repo_detail[1], sizeof(st->repo_detail[1]),
                 "Enter a GitLab Personal Access Token (read_api scope) to download or update ZuCompleluxe (Full).");
    }
}

void zl_ui_init(ZlUiState *st, const char *initial_dir) {
    memset(st, 0, sizeof(*st));
    zl_config_defaults(&st->cfg);
    st->has_storage_perm = true;
    st->zc_opts.full_game = true;
    st->zc_opts.is_lite = false;
    st->zc_opts.official_spheres = true;
    st->zc_opts.target_w = 1200;
    st->zc_opts.target_h = 675;
    zl_repo_auth_init(&st->auth, NULL);
    refresh_auth_labels(st);
    if (initial_dir && initial_dir[0]) {
        zl_ui_set_game_dir(st, initial_dir);
    } else {
        zl_ui_push_log(st, "Select your Zuma Deluxe folder to begin.");
    }
}

void zl_ui_open_auth_modal(ZlUiState *st, int prov, ZlModalKind return_modal) {
    if (!st) return;
    st->open_menu = 0;
    st->pending_prov = (prov == ZL_PROV_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
    st->auth_return_modal = return_modal;
    st->repo_token_input[0] = '\0';
    refresh_auth_labels(st);
    st->modal = (st->pending_prov == ZL_PROV_GITLAB) ? ZL_MODAL_GITLAB : ZL_MODAL_GITHUB;
}

void zl_ui_open_updates_modal(ZlUiState *st, bool trigger_check) {
    if (!st) return;
    st->open_menu = 0;
    st->modal = ZL_MODAL_UPDATES;
    if (trigger_check && !st->updates.checking) {
        st->updates.checking = true;
        st->pending_action = ZL_ACTION_CHECK_UPDATES;
    }
}

void zl_ui_open_zupather_modal(ZlUiState *st, bool trigger_check) {
    if (!st) return;
    st->open_menu = 0;
    zl_refresh_local_zupather(st->game_root, &st->zupather);
    st->modal = ZL_MODAL_ZUPATHER;
    if (trigger_check && !st->zupather.checking) {
        st->zupather.checking = true;
        st->pending_action = ZL_ACTION_CHECK_ZUPATHER;
    }
}

void zl_ui_paste_token(ZlUiState *st, const char *clip_text) {
    if (!st || !clip_text) return;
    size_t out = 0;
    for (size_t i = 0; clip_text[i] && out + 1 < sizeof(st->repo_token_input); ++i) {
        unsigned char c = (unsigned char)clip_text[i];
        if (c >= 0x21 && c <= 0x7E) {
            st->repo_token_input[out++] = (char)c;
        }
    }
    st->repo_token_input[out] = '\0';
}

void zl_ui_on_text_input(ZlUiState *st, const char *utf8_text) {
    if (!st || !utf8_text) return;
    if (st->modal != ZL_MODAL_GITHUB && st->modal != ZL_MODAL_GITLAB) return;
    size_t cur = strlen(st->repo_token_input);
    for (size_t i = 0; utf8_text[i] && cur + 1 < sizeof(st->repo_token_input); ++i) {
        unsigned char c = (unsigned char)utf8_text[i];
        if (c >= 0x21 && c <= 0x7E) {
            st->repo_token_input[cur++] = (char)c;
        }
    }
    st->repo_token_input[cur] = '\0';
}

void zl_ui_on_key(ZlUiState *st, int key_code, bool ctrl_down) {
    if (!st) return;
    if (st->modal == ZL_MODAL_GITHUB || st->modal == ZL_MODAL_GITLAB) {
        int prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
        if (key_code == 8) { /* Backspace */
            size_t len = strlen(st->repo_token_input);
            if (len > 0) st->repo_token_input[len - 1] = '\0';
            return;
        }
        if (key_code == 13) { /* Enter */
            if (!st->repo_busy[prov]) {
                st->pending_prov = prov;
                st->repo_busy[prov] = true;
                st->pending_action = ZL_ACTION_VERIFY_REPO_AUTH;
            }
            return;
        }
        if (ctrl_down && (key_code == 'V' || key_code == 'v')) {
            st->pending_prov = prov;
            st->pending_action = ZL_ACTION_PASTE_TOKEN;
            return;
        }
        if (key_code == 27) { /* Escape */
            st->modal = st->auth_return_modal;
            st->auth_return_modal = ZL_MODAL_NONE;
            return;
        }
        return;
    }

    if (key_code == 27) { /* Escape closes menus/modals */
        if (st->open_menu != 0) { st->open_menu = 0; return; }
        if (st->modal != ZL_MODAL_NONE && !st->busy) { st->modal = ZL_MODAL_NONE; return; }
        return;
    }
    if (st->busy || st->modal != ZL_MODAL_NONE) return;

    if (key_code == 116) { /* F5 */
        st->open_menu = 0;
        zl_ui_refresh(st);
        zl_ui_push_log(st, "[REFRESH] Rescanned Zuma folder and extras/.");
        return;
    }
    if (!ctrl_down) return;
    switch (key_code) {
        case 'O': case 'o': st->open_menu = 0; st->pending_action = ZL_ACTION_PICK_ZUMA_DIR; break;
        case 'S': case 's': if (can_separate_root(st)) { st->open_menu = 0; st->pending_action = ZL_ACTION_SETUP_SEPARATE; } break;
        case 'I': case 'i': if (can_install_to_extras(st)) { st->open_menu = 0; st->modal = ZL_MODAL_ZC_INSTALL; } break;
        case 'M': case 'm': if (can_install_to_extras(st)) { st->open_menu = 0; st->modal = ZL_MODAL_MOD_SOURCE; } break;
        case 'L': case 'l': if (can_launch_game(st)) { st->open_menu = 0; st->pending_action = ZL_ACTION_LAUNCH_GAME; } break;
        case 'T': case 't':
            st->open_menu = 0;
            st->cfg.theme = st->cfg.theme ? 0 : 1;
            zl_config_save(st->game_root, &st->cfg);
            st->pending_action = ZL_ACTION_TOGGLE_THEME;
            break;
        case 'H': case 'h': st->open_menu = 0; st->modal = ZL_MODAL_SHORTCUTS; break;
        case ',': st->open_menu = 0; st->modal = ZL_MODAL_PREFERENCES; break;
        default: break;
    }
}

void zl_ui_begin_mod_source(ZlUiState *st, const char *source_path) {
    if (!st || !source_path || !source_path[0]) return;
    st->modal = ZL_MODAL_NONE;
    zl_probe_cleanup(&st->mod_probe);
    if (!zl_probe_mod_source(source_path, &st->mod_probe)) {
        zl_ui_push_log(st, st->mod_probe.error_msg[0]
            ? st->mod_probe.error_msg
            : "[ERROR] No valid Zuma mod or patch files found in source.");
        return;
    }
    if (st->mod_probe.outcome == ZL_PROBE_DIRECT_VALID) {
        st->mod_cand_idx = -1;
        st->mod_kind_override = st->mod_probe.direct.detected_kind;
        snprintf(st->mod_custom_name, sizeof(st->mod_custom_name), "%s", st->mod_probe.suggested_name);
    } else {
        st->mod_cand_idx = 0;
        st->mod_kind_override = st->mod_probe.cands[0].detected_kind;
        snprintf(st->mod_custom_name, sizeof(st->mod_custom_name), "%.127s",
                 st->mod_probe.cands[0].display_name[0] ? st->mod_probe.cands[0].display_name : st->mod_probe.suggested_name);
    }
    st->modal = ZL_MODAL_MOD_CONFIRM;
}

static void clamp_scroll(ZlUiState *st) {
    float max_m = st->mods_content_h - st->mods_view_h;
    if (max_m < 0.0f) max_m = 0.0f;
    if (st->mods_scroll_y < 0.0f) st->mods_scroll_y = 0.0f;
    if (st->mods_scroll_y > max_m) st->mods_scroll_y = max_m;

    float max_p = st->patches_content_h - st->patches_view_h;
    if (max_p < 0.0f) max_p = 0.0f;
    if (st->patches_scroll_y < 0.0f) st->patches_scroll_y = 0.0f;
    if (st->patches_scroll_y > max_p) st->patches_scroll_y = max_p;
}

void zl_ui_handle_scroll(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dy) {
    (void)win_h;
    if (!st || wheel_dy == 0.0f) return;
    float delta = -wheel_dy * 34.0f;
    bool side_by_side = (win_w >= 580.0f);
    if (side_by_side && pointer_x < win_w * 0.5f) {
        st->mods_scroll_y += delta;
    } else if (side_by_side) {
        st->patches_scroll_y += delta;
    } else {
        st->mods_scroll_y += delta;
    }
    clamp_scroll(st);
}

/* ---------- Hover & Click Callbacks ---------- */

static void on_click_menu_btn(Clay_ElementId id, Clay_PointerData pd, void *ud, int menu_idx) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->modal == ZL_MODAL_NONE) {
        st->open_menu = (st->open_menu == menu_idx) ? 0 : menu_idx;
    }
}
static void on_click_menu_file(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 1); }
static void on_click_menu_view(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 2); }
static void on_click_menu_settings(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 3); }
static void on_click_menu_help(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 4); }

static void on_click_folder(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_PICK_ZUMA_DIR;
    }
}

static void on_click_theme(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->cfg.theme = st->cfg.theme ? 0 : 1;
        zl_config_save(st->game_root, &st->cfg);
        st->pending_action = ZL_ACTION_TOGGLE_THEME;
    }
}

static void on_click_theme_dark(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->cfg.theme = 0;
        zl_config_save(st->game_root, &st->cfg);
        st->pending_action = ZL_ACTION_TOGGLE_THEME;
    }
}

static void on_click_theme_light(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->cfg.theme = 1;
        zl_config_save(st->game_root, &st->cfg);
        st->pending_action = ZL_ACTION_TOGGLE_THEME;
    }
}

static void on_click_refresh(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        zl_ui_refresh(st);
        zl_ui_push_log(st, "[REFRESH] Rescanned Zuma folder and extras/.");
    }
}

static void on_click_about(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->modal = ZL_MODAL_ABOUT;
    }
}

static void on_click_exit(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_EXIT;
    }
}

static void on_click_grant_storage(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->pending_action = ZL_ACTION_GRANT_STORAGE;
    }
}

static void on_click_setup_separate(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_separate_root(st)) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_SETUP_SEPARATE;
    }
}

static void sync_local_pkg_autodetect(ZlUiState *st) {
    if (!st->zc_opts.local_pkg_path[0] || !zl_file_exists(st->zc_opts.local_pkg_path)) {
        char auto_pkg[ZL_PATH_MAX] = { 0 };
        if (zl_find_local_zc_package(st->game_root, NULL, st->zc_opts.is_lite, auto_pkg, sizeof(auto_pkg))) {
            snprintf(st->zc_opts.local_pkg_path, sizeof(st->zc_opts.local_pkg_path), "%s", auto_pkg);
            st->zc_opts.from_local_file = true;
        }
    }
}

static void on_click_open_zc_modal(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->open_menu = 0;
        sync_local_pkg_autodetect(st);
        st->modal = ZL_MODAL_ZC_INSTALL;
    }
}

static void on_click_open_mod_installer(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->open_menu = 0;
#ifdef __ANDROID__
        st->pending_action = ZL_ACTION_PICK_MOD_UNIFIED;
#else
        st->modal = ZL_MODAL_MOD_SOURCE;
#endif
    }
}

static void on_click_pick_mod_archive(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->modal = ZL_MODAL_NONE;
        st->pending_action = ZL_ACTION_PICK_MOD_ARCHIVE;
    }
}

static void on_click_pick_mod_dir(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->modal = ZL_MODAL_NONE;
        st->pending_action = ZL_ACTION_PICK_MOD_DIR;
    }
}

static void on_click_vanilla_card(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->report.state == ZL_STATE_VANILLA) {
        st->open_menu = 0;
        st->cfg.selected_mod[0] = '\0';
        st->cfg.selected_patch[0] = '\0';
        zl_config_save(st->game_root, &st->cfg);
        zl_ui_push_log(st, "[SELECT] Zuma Deluxe (Original / Vanilla)");
    }
}

static void on_click_mod_none(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->cfg.selected_mod[0]) {
        st->open_menu = 0;
        st->cfg.selected_mod[0] = '\0';
        zl_config_save(st->game_root, &st->cfg);
    }
}

static void on_click_patch_none(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->cfg.selected_patch[0]) {
        st->open_menu = 0;
        st->cfg.selected_patch[0] = '\0';
        zl_config_save(st->game_root, &st->cfg);
    }
}

typedef struct {
    ZlUiState *st;
    int        index;
} ZlRowCtx;

static ZlRowCtx s_mod_row_ctx[ZL_MAX_ITEMS];
static ZlRowCtx s_patch_row_ctx[ZL_MAX_ITEMS];

static void on_click_mod_item(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !rc->st->busy &&
        rc->index >= 0 && rc->index < rc->st->catalog.mod_count) {
        rc->st->open_menu = 0;
        snprintf(rc->st->cfg.selected_mod, sizeof(rc->st->cfg.selected_mod), "%s",
                 rc->st->catalog.mods[rc->index].name);
        zl_config_save(rc->st->game_root, &rc->st->cfg);
    }
}

static void on_click_patch_item(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !rc->st->busy &&
        rc->index >= 0 && rc->index < rc->st->catalog.patch_count) {
        rc->st->open_menu = 0;
        snprintf(rc->st->cfg.selected_patch, sizeof(rc->st->cfg.selected_patch), "%s",
                 rc->st->catalog.patches[rc->index].name);
        zl_config_save(rc->st->game_root, &rc->st->cfg);
    }
}

static void on_click_del_mod(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !rc->st->busy &&
        rc->index >= 0 && rc->index < rc->st->catalog.mod_count) {
        const char *nm = rc->st->catalog.mods[rc->index].name;
        if (zl_extras_delete_item(rc->st->game_root, false, nm)) {
            zl_ui_push_log(rc->st, "[DELETE] Removed mod from extras/mods/.");
            zl_ui_refresh(rc->st);
            zl_config_save(rc->st->game_root, &rc->st->cfg);
        }
    }
}

static void on_click_del_patch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !rc->st->busy &&
        rc->index >= 0 && rc->index < rc->st->catalog.patch_count) {
        const char *nm = rc->st->catalog.patches[rc->index].name;
        if (zl_extras_delete_item(rc->st->game_root, true, nm)) {
            zl_ui_push_log(rc->st, "[DELETE] Removed patch from extras/patch/.");
            zl_ui_refresh(rc->st);
            zl_config_save(rc->st->game_root, &rc->st->cfg);
        }
    }
}

static void on_click_toggle_share_ud(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->cfg.share_vanilla_userdata = !st->cfg.share_vanilla_userdata;
        zl_config_save(st->game_root, &st->cfg);
    }
}

static void on_click_toggle_zumatest_log(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->cfg.use_zumatest_log = !st->cfg.use_zumatest_log;
        zl_config_save(st->game_root, &st->cfg);
        zl_ui_push_log(st, st->cfg.use_zumatest_log
            ? "[DEV] zumatest.log enabled for next launch."
            : "[DEV] zumatest.log disabled for next launch (file untouched in ./).");
    }
}

static void on_click_open_prefs(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        refresh_auth_labels(st);
        st->modal = ZL_MODAL_PREFERENCES;
    }
}

static void on_click_open_shortcuts(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->shortcuts_page = 0;
        st->modal = ZL_MODAL_SHORTCUTS;
    }
}

static void on_click_open_coffee(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->modal = ZL_MODAL_COFFEE;
    }
}

static void on_click_open_github(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        ZlModalKind ret = (st->modal == ZL_MODAL_ZC_INSTALL || st->modal == ZL_MODAL_UPDATES || st->modal == ZL_MODAL_PREFERENCES) ? st->modal : ZL_MODAL_NONE;
        zl_ui_open_auth_modal(st, ZL_PROV_GITHUB, ret);
    }
}

static void on_click_open_gitlab(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        ZlModalKind ret = (st->modal == ZL_MODAL_ZC_INSTALL || st->modal == ZL_MODAL_UPDATES || st->modal == ZL_MODAL_PREFERENCES) ? st->modal : ZL_MODAL_NONE;
        zl_ui_open_auth_modal(st, ZL_PROV_GITLAB, ret);
    }
}

static void on_click_open_updates(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        zl_ui_open_updates_modal(st, true);
    }
}

static void on_click_open_zupather(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        zl_ui_open_zupather_modal(st, true);
    }
}

static void on_click_cycle_auto_update(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->cfg.auto_update_mode = (st->cfg.auto_update_mode + 1) % 3;
        zl_config_save(st->game_root, &st->cfg);
    }
}

static void on_click_auto_upd_0(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->cfg.auto_update_mode = 0; zl_config_save(st->game_root, &st->cfg); }
}
static void on_click_auto_upd_1(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->cfg.auto_update_mode = 1; zl_config_save(st->game_root, &st->cfg); }
}
static void on_click_auto_upd_2(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->cfg.auto_update_mode = 2; zl_config_save(st->game_root, &st->cfg); }
}

static void on_click_repo_paste(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->pending_prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
        st->pending_action = ZL_ACTION_PASTE_TOKEN;
    }
}

static void on_click_repo_token_box(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
#ifdef __ANDROID__
        st->pending_prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
        st->pending_action = ZL_ACTION_PROMPT_TOKEN_INPUT;
#else
        (void)st;
#endif
    }
}

static void on_click_repo_pri(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    int prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->repo_busy[prov]) {
        st->pending_prov = prov;
        st->repo_busy[prov] = true;
        st->pending_action = ZL_ACTION_VERIFY_REPO_AUTH;
    }
}

static void on_click_repo_sec(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    int prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
    bool conn = (prov == ZL_PROV_GITLAB) ? st->auth.gl_connected : st->auth.gh_connected;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->repo_busy[prov]) {
        if (conn) {
            st->pending_prov = prov;
            st->pending_action = ZL_ACTION_DISCONNECT_REPO;
        } else {
            snprintf(st->pending_url, sizeof(st->pending_url), "%s",
                     (prov == ZL_PROV_GITLAB)
                     ? "https://gitlab.com/-/user_settings/personal_access_tokens?name=ZuLauncher-Updater&scopes=read_api"
                     : "https://github.com/settings/tokens/new?description=ZuLauncher-Updater&scopes=repo");
            st->pending_action = ZL_ACTION_OPEN_URL;
        }
    }
}

static void on_click_repo_close(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->modal = st->auth_return_modal;
        st->auth_return_modal = ZL_MODAL_NONE;
    }
}

static void on_click_upd_check_again(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->updates.checking && !st->busy) {
        st->updates.checking = true;
        st->pending_action = ZL_ACTION_CHECK_UPDATES;
    }
}
static void on_click_upd_launcher(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->log_count = 0;
        st->modal = ZL_MODAL_PROGRESS;
        snprintf(st->busy_title, sizeof(st->busy_title), "Updating ZuLauncher...");
        st->pending_action = ZL_ACTION_APPLY_LAUNCHER_UPDATE;
    }
}
static void on_click_upd_zc(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->log_count = 0;
        st->modal = ZL_MODAL_PROGRESS;
        snprintf(st->busy_title, sizeof(st->busy_title), "Updating ZuCompleluxe...");
        st->pending_action = ZL_ACTION_APPLY_ZC_UPDATE;
    }
}
static void on_click_upd_all(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->log_count = 0;
        st->modal = ZL_MODAL_PROGRESS;
        snprintf(st->busy_title, sizeof(st->busy_title), "Updating ZuCompleluxe & ZuLauncher...");
        st->pending_action = ZL_ACTION_APPLY_ALL_UPDATES;
    }
}
static void on_click_upd_releases(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s",
                 st->updates.compleluxe.html_url[0] ? st->updates.compleluxe.html_url : ZL_GH_LITE_LATEST_WEB);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_zp_dl(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->log_count = 0;
        st->modal = ZL_MODAL_PROGRESS;
        snprintf(st->busy_title, sizeof(st->busy_title), "Downloading ZuPather...");
        st->pending_action = ZL_ACTION_DOWNLOAD_ZUPATHER;
    }
}
static void on_click_zp_launch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->zupather.installed_locally) {
        st->modal = ZL_MODAL_NONE;
        st->pending_action = ZL_ACTION_LAUNCH_ZUPATHER;
    }
}
static void on_click_zp_rel(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s",
                 st->zupather.release.html_url[0] ? st->zupather.release.html_url : ZL_GH_ZUPATHER_WEB);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_open_kofi(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s", ZL_KOFI_URL);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_open_web_zc(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s", ZL_WEB_ZC);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_open_web_zp(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s", ZL_WEB_ZP);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_sc_prev(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st->shortcuts_page > 0) st->shortcuts_page--;
}
static void on_click_sc_next(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st->shortcuts_page < 1) st->shortcuts_page++;
}

static void on_click_launch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_launch_game(st)) {
        st->open_menu = 0;
        if (st->cfg.selected_mod[0] && !st->cfg.selected_patch[0]) {
            char mod_base[ZL_PATH_MAX], mod_dir[ZL_PATH_MAX];
            zl_path_join(mod_base, sizeof(mod_base), st->game_root, ZL_MODS_REL);
            zl_path_join(mod_dir, sizeof(mod_dir), mod_base, st->cfg.selected_mod);
            if (zl_mod_requires_zucompleluxe(mod_dir)) {
                const char *picked_patch = NULL;
                for (int i = 0; i < st->catalog.patch_count; ++i) {
                    if (zl_stricmp(st->catalog.patches[i].name, "ZuCompleluxe") == 0) {
                        picked_patch = st->catalog.patches[i].name;
                        break;
                    }
                    if (!picked_patch && zl_stricmp(st->catalog.patches[i].name, "ZuCompleluxe-lite") == 0) {
                        picked_patch = st->catalog.patches[i].name;
                    }
                }
                if (picked_patch) {
                    snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", picked_patch);
                    zl_config_save(st->game_root, &st->cfg);
                    zl_ui_push_log(st, "[AUTO] Auto-enabled ZuCompleluxe patch required by this mod.");
                } else {
                    zl_ui_push_log(st, "[WARN] Selected mod uses ZuCompleluxe levels.xml syntax! Install ZuCompleluxe patch first.");
                    return;
                }
            }
        }
        st->pending_action = ZL_ACTION_LAUNCH_GAME;
    }
}

static void on_click_close_menu(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
    }
}

static void on_click_close_modal(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        if (st->modal == ZL_MODAL_MOD_CONFIRM) {
            zl_probe_cleanup(&st->mod_probe);
        }
        st->modal = ZL_MODAL_NONE;
    }
}

static void on_click_confirm_nearby(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME &&
        rc->index >= 0 && rc->index < rc->st->nearby_count) {
        char chosen[ZL_PATH_MAX];
        snprintf(chosen, sizeof(chosen), "%s", rc->st->nearby_cands[rc->index].path);
        rc->st->modal = ZL_MODAL_NONE;
        zl_ui_set_game_dir(rc->st, chosen);
    }
}

static void on_click_mod_cand(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME &&
        rc->index >= 0 && rc->index < rc->st->mod_probe.cand_count) {
        rc->st->mod_cand_idx = rc->index;
        rc->st->mod_kind_override = rc->st->mod_probe.cands[rc->index].detected_kind;
    }
}

static void on_click_mod_kind_mod(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->mod_kind_override = ZL_PKG_MOD;
}

static void on_click_mod_kind_patch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->mod_kind_override = ZL_PKG_PATCH;
}

static void on_click_mod_confirm_install(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        const ZlModCandidate *cand = (st->mod_probe.outcome == ZL_PROBE_DIRECT_VALID)
            ? &st->mod_probe.direct
            : &st->mod_probe.cands[st->mod_cand_idx];
        zl_install_mod_candidate(
            st->game_root, &st->mod_probe, cand, st->mod_kind_override,
            st->mod_custom_name, NULL, NULL
        );
        zl_probe_cleanup(&st->mod_probe);
        st->modal = ZL_MODAL_NONE;
        zl_ui_refresh(st);
        zl_ui_push_log(st, "[INSTALL] Package added cleanly to extras/.");
    }
}

static void on_click_zc_ed_full(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.is_lite = false;
        st->zc_opts.local_pkg_path[0] = '\0';
        sync_local_pkg_autodetect(st);
    }
}

static void on_click_zc_ed_lite(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.is_lite = true;
        st->zc_opts.local_pkg_path[0] = '\0';
        sync_local_pkg_autodetect(st);
    }
}

static void on_click_zc_mode_fullgame(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.full_game = true;
        st->zc_opts.target_w = 1200;
        st->zc_opts.target_h = 675;
        st->zc_opts.official_spheres = true;
    }
}

static void on_click_zc_mode_patchonly(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.full_game = false;
    }
}

static void on_click_zc_res_640(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.target_w = 640; st->zc_opts.target_h = 480;
    }
}

static void on_click_zc_res_1200(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.target_w = 1200; st->zc_opts.target_h = 675;
    }
}

static void on_click_zc_res_1920(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.target_w = 1920; st->zc_opts.target_h = 1080;
    }
}

static void on_click_zc_sph_official(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.official_spheres = true;
    }
}

static void on_click_zc_sph_legacy(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.official_spheres = false;
    }
}

static void on_click_zc_src_online(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->zc_opts.from_local_file = false;
}

static void on_click_zc_src_local(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->pending_action = ZL_ACTION_PICK_ZC_LOCAL_FILE;
}

static void on_click_zc_start(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->log_count = 0;
        st->modal = ZL_MODAL_PROGRESS;
        snprintf(st->busy_title, sizeof(st->busy_title), "Installing ZuCompleluxe...");
        st->pending_action = ZL_ACTION_RUN_ZC_INSTALL;
    }
}

/* ---------- Exact ZuCompleluxe Variant Button Helper (0..4) ---------- */

typedef enum {
    ZL_BTN_NEUTRAL = 0,       /* variant 0: standard neutral */
    ZL_BTN_PRIMARY_BLUE = 1,  /* variant 1: solid primary blue (#61AFEF dark / #185AAF light) */
    ZL_BTN_PRIMARY_GREEN = 2, /* variant 2: solid primary green (Launch / Install Now) */
    ZL_BTN_DANGER = 3,        /* variant 3: red danger */
    ZL_BTN_AMBER = 4          /* variant 4: solid warm amber (Separate / Clean Residual) */
} ZlBtnVariant;

static bool s_ptr_down_frame = false;

static void build_zc_btn(
    const char *id_name,
    uint32_t idx,
    const char *label,
    ZlBtnVariant variant,
    bool enabled,
    float fixed_w,
    float height,
    bool grow_w,
    uint16_t font_sz,
    const ZlThemePalette *pal,
    bool dark,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    Clay_ElementId eid = CLAY_SIDI(c_str(id_name), idx);
    bool hov = enabled && Clay_PointerOver(eid);
    bool prs = hov && s_ptr_down_frame;

    uint32_t bg = pal->btn_bg;
    uint32_t bd = pal->btn_border;
    uint32_t fg = pal->text_primary;

    if (!enabled) {
        bg = pal->bar_bg;
        bd = pal->card_border;
        fg = pal->text_dim;
    } else if (variant == ZL_BTN_PRIMARY_BLUE) {
        if (dark) {
            bg = prs ? 0x4891D2FFu : (hov ? 0x78BEFAFFu : pal->text_accent_blue);
            fg = 0x0C0F14FFu;
        } else {
            bg = prs ? 0x12468CFFu : (hov ? 0x286EC8FFu : pal->text_accent_blue);
            fg = 0xFFFFFFFFu;
        }
        bd = pal->text_accent_blue;
    } else if (variant == ZL_BTN_PRIMARY_GREEN) {
        if (dark) {
            bg = prs ? 0x1D5430FFu : (hov ? 0x2E7846FFu : 0x246238FFu);
        } else {
            bg = prs ? 0x105D24FFu : (hov ? 0x1C963EFFu : 0x167D32FFu);
        }
        bd = pal->text_accent_green;
        fg = 0xFFFFFFFFu;
    } else if (variant == ZL_BTN_DANGER) {
        bg = hov ? (dark ? 0x341A1EFFu : 0xFCE8E8FFu) : pal->bar_bg;
        bd = pal->text_accent_red;
        fg = pal->text_accent_red;
    } else if (variant == ZL_BTN_AMBER) {
        if (dark) {
            bg = prs ? 0xC37D0AFFu : (hov ? 0xFAAF28FFu : 0xEB9B0FFFu);
            bd = 0xC8780AFFu;
            fg = 0x0C0F14FFu;
        } else {
            bg = prs ? 0xB46905FFu : (hov ? 0xEB9614FFu : 0xD7820AFFu);
            bd = 0xA05A05FFu;
            fg = 0xFFFFFFFFu;
        }
    } else {
        bg = prs ? pal->btn_pressed : (hov ? pal->btn_hover : pal->btn_bg);
        bd = hov ? pal->text_accent_blue : pal->btn_border;
        fg = pal->text_primary;
    }

    bool bold_font = (variant != ZL_BTN_NEUTRAL && enabled);
    CLAY(eid, {
        .layout = {
            .padding = (fixed_w > 0.0f) ? (Clay_Padding){ 4, 4, 0, 0 } : (Clay_Padding){ 10, 10, 0, 0 },
            .sizing = {
                (fixed_w > 0.0f) ? CLAY_SIZING_FIXED(fixed_w)
                                 : (grow_w ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0)),
                CLAY_SIZING_FIXED(height)
            },
            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
        },
        .backgroundColor = c_col(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(4),
        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(bd) }
    }) {
        if (enabled && cb) Clay_OnHover(cb, ud);
        CLAY_TEXT(c_str(label), CLAY_TEXT_CONFIG({
            .fontId = bold_font ? 1 : 0, .fontSize = font_sz, .textColor = c_col(fg), .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
    }
}

static void render_checkbox_row(
    const char *row_name,
    const char *cb_name,
    const char *label,
    bool checked,
    bool enabled,
    float row_h,
    const ZlThemePalette *pal,
    bool dark,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    Clay_ElementId rid = CLAY_SIDI(c_str(row_name), 0);
    Clay_ElementId cbid = CLAY_SIDI(c_str(cb_name), 0);
    bool hov = enabled && Clay_PointerOver(rid);
    uint32_t row_bg = hov ? (dark ? 0x2D3C55FFu : 0xD7E6FCFFu) : 0x00000000u;
    uint32_t cb_bg  = !enabled ? pal->bar_bg
                    : (checked ? pal->text_accent_blue : (dark ? 0x14171EFFu : 0xFFFFFFFFu));
    uint32_t cb_bd  = !enabled ? pal->card_border : (checked ? pal->text_accent_blue : pal->btn_border);
    uint32_t fg     = !enabled ? pal->text_dim
                    : (hov ? (dark ? 0xFFFFFFFFu : 0x0A1E3CFFu) : pal->text_primary);

    CLAY(rid, {
        .layout = {
            .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(row_h) },
            .padding = { 6, 8, 0, 0 },
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
            .childGap = 8
        },
        .backgroundColor = c_col(row_bg),
        .cornerRadius = CLAY_CORNER_RADIUS(4)
    }) {
        if (enabled && cb) Clay_OnHover(cb, ud);
        CLAY(cbid, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(14), CLAY_SIZING_FIXED(14) } },
            .backgroundColor = c_col(cb_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(3),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(cb_bd) }
        }) {
            if (checked) {
                CLAY(CLAY_SIDI(c_str(cb_name), 99), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) } },
                    .custom = { .customData = (void *)(uintptr_t)1 }
                }) {}
            }
        }
        CLAY_TEXT(c_str(label), CLAY_TEXT_CONFIG({
            .fontId = 0, .fontSize = 13, .textColor = c_col(fg), .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
    }
}

static void build_menu_dropdown_item_sc(
    const char *id_name,
    uint32_t idx,
    const char *label,
    const char *shortcut,
    bool enabled,
    bool checked,
    const ZlThemePalette *pal,
    bool dark,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    Clay_ElementId eid = CLAY_SIDI(c_str(id_name), idx);
    bool hov = enabled && Clay_PointerOver(eid);
    uint32_t row_bg = hov ? (dark ? 0x263652FFu : 0xDCE8FAFFu) : 0x00000000u;
    uint32_t row_bd = hov ? (dark ? 0x466EB4FFu : 0x8CB4EBFFu) : 0x00000000u;
    uint32_t tc     = !enabled ? pal->text_dim
                    : (hov ? (dark ? 0xFFFFFFFFu : 0x0A1428FFu) : (checked ? pal->text_accent_blue : pal->text_primary));
    uint32_t sc_col = !enabled ? pal->text_dim : pal->text_secondary;
    CLAY(eid, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MENU_ITEM_H) },
            .padding = { 4, 8, 0, 0 },
            .childGap = 4,
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
        },
        .backgroundColor = c_col(row_bg),
        .cornerRadius = CLAY_CORNER_RADIUS(2),
        .border = hov ? (Clay_BorderElementConfig){ .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(row_bd) }
                      : (Clay_BorderElementConfig){ 0 }
    }) {
        if (enabled && cb) Clay_OnHover(cb, ud);
        CLAY(CLAY_SIDI(c_str(id_name), 91), {
            .layout = {
                .sizing = { CLAY_SIZING_FIXED(16), CLAY_SIZING_FIXED(14) },
                .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
            }
        }) {
            if (checked) {
                CLAY(CLAY_SIDI(c_str(id_name), 92), {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(12), CLAY_SIZING_FIXED(12) } },
                    .custom = { .customData = (void *)(uintptr_t)(dark ? 11 : 12) }
                }) {}
            }
        }
        CLAY_TEXT(c_str(label), CLAY_TEXT_CONFIG({
            .fontId = checked ? 1 : 0, .fontSize = 13,
            .textColor = c_col(tc),
            .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
        CLAY(CLAY_SIDI(c_str(id_name), 93), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
        if (shortcut && shortcut[0]) {
            CLAY_TEXT(c_str(shortcut), CLAY_TEXT_CONFIG({
                .fontId = 2, .fontSize = 11,
                .textColor = c_col(sc_col),
                .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
        }
    }
}

static void build_menu_dropdown_sep(const char *id_name, const ZlThemePalette *pal) {
    CLAY(CLAY_SIDI(c_str(id_name), 0), {
        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(5) }, .padding = { 4, 4, 2, 2 } }
    }) {
        CLAY(CLAY_SIDI(c_str(id_name), 1), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
            .backgroundColor = c_col(pal->bar_border)
        }) {}
    }
}

static uint32_t console_line_color(const char *s, const ZlThemePalette *pal) {
    if (strstr(s, "[ERROR]") || strstr(s, "FAIL") || strstr(s, "ERROR")) return pal->text_accent_red;
    if (strstr(s, "[OK]") || strstr(s, "[DONE]") || strstr(s, "[SUCCESS]") || strstr(s, "[READY]") || strstr(s, "[INSTALL]")) {
        return pal->text_accent_green;
    }
    if (strstr(s, "[WARN]")) return pal->text_accent_amber;
    if (strstr(s, "[NET]") || strstr(s, "[UNPACK]") || strstr(s, "[STAGE]") ||
        strstr(s, "[PATCH]") || strstr(s, "[SETUP]") || strstr(s, "[LAUNCH]")) {
        return pal->text_accent_blue;
    }
    return pal->text_secondary;
}

static void render_vertical_scrollbar(
    const char *track_id,
    const char *thumb_id,
    float view_h,
    float content_h,
    float scroll_y,
    bool dark
) {
    uint32_t track_bg = dark ? 0x191C23FFu : 0xE8ECF2FFu;
    bool need_sb = (content_h > view_h + 2.0f && view_h > 20.0f);
    Clay_ElementId tr_eid = CLAY_SIDI(c_str(track_id), 0);
    Clay_ElementData tr_ed = Clay_GetElementData(tr_eid);
    float def_h = (view_h > 20.0f) ? view_h : 120.0f;
    float track_h = (tr_ed.found && tr_ed.boundingBox.height > 20.0f) ? tr_ed.boundingBox.height : def_h;
    float ratio = need_sb ? (view_h / content_h) : 1.0f;
    float thumb_h = track_h * ratio;
    if (thumb_h < 22.0f) thumb_h = 22.0f;
    if (thumb_h > track_h) thumb_h = track_h;
    float max_sc = content_h - view_h;
    float thumb_top = (need_sb && max_sc > 0.0f) ? (scroll_y / max_sc) * (track_h - thumb_h) : 0.0f;
    if (thumb_top < 0.0f) thumb_top = 0.0f;
    if (thumb_top > track_h - thumb_h) thumb_top = track_h - thumb_h;

    Clay_ElementId th_eid = CLAY_SIDI(c_str(thumb_id), 0);
    bool hov_th = Clay_PointerOver(th_eid);
    uint32_t thumb_col = hov_th
        ? (dark ? 0x5F697DFFu : 0x8C94A0FFu)
        : (dark ? 0x414B5AFFu : 0xAFB6C3FFu);

    CLAY(tr_eid, {
        .layout = {
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .sizing = { CLAY_SIZING_FIXED(6), CLAY_SIZING_GROW(0) }
        },
        .backgroundColor = c_col(track_bg)
    }) {
        if (need_sb) {
            CLAY(th_eid, {
                .layout = { .sizing = { CLAY_SIZING_FIXED(6), CLAY_SIZING_FIXED(thumb_h) } },
                .backgroundColor = c_col(thumb_col),
                .cornerRadius = CLAY_CORNER_RADIUS(3),
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_PARENT,
                    .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_LEFT_TOP },
                    .offset = { 0, thumb_top },
                    .clipTo = CLAY_CLIP_TO_ATTACHED_PARENT,
                    .zIndex = 5
                }
            }) {}
        }
    }
}

void zl_ui_build_clay_tree(ZlUiState *st, float win_w, float win_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta) {
    (void)pointer_x;
    (void)pointer_y;
    (void)wheel_delta;
    st->pointer_down = pointer_down;
    st->caret_anim_t += 0.016f;
    s_ptr_down_frame = pointer_down;

    const ZlThemePalette *pal = zl_ui_palette(st->cfg.theme);
    bool side_by_side = (win_w >= 580.0f);
    bool dark = (st->cfg.theme == 0);
    float pad_x = side_by_side ? 18.0f : 12.0f;

    uint32_t inset_bd = dark ? 0x2A303CFFu : 0xDADEE6FFu;
    uint32_t dir_box_bg = dark ? 0x14161BFFu : 0xF4F7FCFFu;

    /* Read previous frame's viewport heights for accurate scrollbars & path truncation */
    Clay_ElementData mbox_ed = Clay_GetElementData(CLAY_ID("ZLModsScroll"));
    if (mbox_ed.found && mbox_ed.boundingBox.height > 20.0f) st->mods_view_h = mbox_ed.boundingBox.height;
    Clay_ElementData pbox_ed = Clay_GetElementData(CLAY_ID("ZLPatchesScroll"));
    if (pbox_ed.found && pbox_ed.boundingBox.height > 20.0f) st->patches_view_h = pbox_ed.boundingBox.height;
    clamp_scroll(st);

    Clay_ElementData dir_ed = Clay_GetElementData(CLAY_ID("ZLDirInputBox"));
    int max_dir_chars = (dir_ed.found && dir_ed.boundingBox.width > 40.0f)
        ? (int)((dir_ed.boundingBox.width - 20.0f) / 7.2f)
        : 62;
    static char s_dir_ellip[ZL_PATH_MAX];
    middle_ellipsize_chars(st->game_root[0] ? st->game_root : "(Select Zuma Deluxe folder...)",
                           max_dir_chars, s_dir_ellip, sizeof(s_dir_ellip));

    static char s_subtitle[320];
    static char s_top_hint[320];

    const char *badge_lbl = "INVALID";
    uint32_t badge_bg = pal->text_accent_red;
    if (st->report.state == ZL_STATE_VANILLA) {
        badge_lbl = "VANILLA";
        badge_bg = pal->text_accent_green;
    } else if (st->report.state == ZL_STATE_PATCHED_ONLY || st->report.state == ZL_STATE_PATCHED_FULL) {
        badge_lbl = "PATCHED";
        badge_bg = pal->text_accent_blue;
    } else if (st->report.state == ZL_STATE_RESIDUAL_DIRTY) {
        badge_lbl = "RESIDUAL";
        badge_bg = pal->text_accent_amber;
    } else if (st->report.state == ZL_STATE_MISSING_ASSETS) {
        badge_lbl = "MISSING";
        badge_bg = pal->text_accent_red;
    }

    uint32_t badge_fg = (badge_bg == pal->text_accent_red || !dark) ? 0xFFFFFFFFu : 0x0C0F14FFu;

    if (st->report.state == ZL_STATE_INVALID) {
        snprintf(s_subtitle, sizeof(s_subtitle),
                 "Multi-Edition Zuma Deluxe ModLoader & Patch Manager | Select a valid Zuma folder");
    } else {
        snprintf(s_subtitle, sizeof(s_subtitle),
                 "%s | %s | extras/: %d Mod(s), %d Patch(es)",
                 st->report.edition_name, zl_state_label(st->report.state),
                 st->catalog.mod_count, st->catalog.patch_count);
    }

    bool sep_enabled = can_separate_root(st);
    bool inst_enabled = can_install_to_extras(st);
    bool launch_enabled = can_launch_game(st);
    const char *sep_label = (st->report.state == ZL_STATE_RESIDUAL_DIRTY)
        ? "Clean Residual Files" : "Separate into extras/";

    if (st->report.state == ZL_STATE_MISSING_ASSETS) {
        snprintf(s_top_hint, sizeof(s_top_hint),
                 "Missing %d required Vanilla file(s) (first: %s). Restore original files before installing or launching.",
                 st->report.missing_count, st->report.missing_files[0]);
    } else if (st->report.state == ZL_STATE_RESIDUAL_DIRTY) {
        snprintf(s_top_hint, sizeof(s_top_hint),
                 "Vanilla executable found, but residual mod/patch files remain in ./. Click 'Clean Residual Files'.");
    } else if (st->report.state == ZL_STATE_PATCHED_FULL) {
        snprintf(s_top_hint, sizeof(s_top_hint),
                 "Zuma Compleluxe Full-Game detected in ./. Click 'Separate into extras/' to clean ./ back to Vanilla.");
    } else if (st->report.state == ZL_STATE_PATCHED_ONLY) {
        snprintf(s_top_hint, sizeof(s_top_hint),
                 "ZuCompleluxe Patch detected in ./. Click 'Separate into extras/' to isolate it into extras/patch/.");
    } else if (st->report.state == ZL_STATE_VANILLA) {
        snprintf(s_top_hint, sizeof(s_top_hint),
                 "Clean Vanilla root ./ verified. Install ZuCompleluxe or custom Mods/Patches into extras/.");
    } else {
        snprintf(s_top_hint, sizeof(s_top_hint),
                 "Browse to your retail Zuma Deluxe directory to enable separation, installers, and launching.");
    }

    CLAY(CLAY_ID("ZLRoot"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM
        },
        .backgroundColor = c_col(pal->workspace_bg)
    }) {
        /* 1. Top Menu Bar (File | View | Settings | Help — 1:1 ZuCompleluxe) */
        CLAY(CLAY_ID("ZLMenuBar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MENU_BAR_H) },
                .padding = { 6, 6, 0, 0 },
                .childGap = 2,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg)
#ifdef __ANDROID__
            , .border = { .width = { .bottom = 1 }, .color = c_col(pal->bar_border) }
#endif
        }) {
            const char *m_lbls[4] = { "File", "View", "Settings", "Help" };
            void (*m_cbs[4])(Clay_ElementId, Clay_PointerData, void *) = {
                on_click_menu_file, on_click_menu_view, on_click_menu_settings, on_click_menu_help
            };
            const char *m_ids[4] = { "ZLMenuFile", "ZLMenuView", "ZLMenuSettings", "ZLMenuHelp" };
            for (int m = 0; m < 4; ++m) {
                Clay_ElementId meid = CLAY_SIDI(c_str(m_ids[m]), 0);
                bool active = (st->open_menu == m + 1);
                bool hilite = (st->modal == ZL_MODAL_NONE) && (active || Clay_PointerOver(meid));
                uint32_t mbg = hilite ? (dark ? 0x263652FFu : 0xDCE8FAFFu) : 0x00000000u;
                uint32_t mbd = hilite ? (dark ? 0x466EB4FFu : 0x8CB4EBFFu) : 0x00000000u;
                uint32_t mfg = hilite ? (dark ? 0xFFFFFFFFu : 0x0A1428FFu) : pal->text_primary;
                CLAY(meid, {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIT(36), CLAY_SIZING_FIXED(ZL_UI_MENU_BTN_H) },
                        .padding = { 8, 8, 0, 0 },
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(mbg),
                    .cornerRadius = CLAY_CORNER_RADIUS(2),
                    .border = hilite
                        ? (Clay_BorderElementConfig){ .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(mbd) }
                        : (Clay_BorderElementConfig){ 0 }
                }) {
                    Clay_OnHover(m_cbs[m], st);
                    CLAY_TEXT(c_str(m_lbls[m]), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 13, .textColor = c_col(mfg), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
            }
        }

        /* 2. Sub-Toolbar (Target Folder Box + Browse + Solid Status Pill + Theme Toggle) */
        CLAY(CLAY_ID("ZLToolbar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_TOOLBAR_H) },
                .padding = { pad_x, pad_x, 0, 0 },
                .childGap = 8,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg),
            .border = { .width = { .bottom = 1 }, .color = c_col(pal->bar_border) }
        }) {
            CLAY(CLAY_ID("ZLDirInputBox"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_TB_BTN_H) },
                    .padding = { 8, 8, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(dir_box_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->btn_border) },
                .clip = { .horizontal = true }
            }) {
                CLAY_TEXT(c_str(s_dir_ellip), CLAY_TEXT_CONFIG({
                    .fontId = 2, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }

            build_zc_btn("BtnBrowseDir", 0, "Browse...", ZL_BTN_NEUTRAL, !st->busy,
                         78.0f, ZL_UI_TB_BTN_H, false, 12, pal, dark, on_click_folder, st);

            CLAY(CLAY_ID("ZCBadgeDir"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(76), CLAY_SIZING_FIXED(ZL_UI_TB_BTN_H) },
                    .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(badge_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4)
            }) {
                CLAY_TEXT(c_str(badge_lbl), CLAY_TEXT_CONFIG({
                    .fontId = 3, .fontSize = 11, .textColor = c_col(badge_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
        }

        /* 3. Header Banner (Matches ZuCompleluxe ZCHeader + ZCVerBadge) */
        CLAY(CLAY_ID("ZCHeader"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(40) },
                .padding = { pad_x, pad_x, 10, 6 },
                .childGap = 2
            }
        }) {
            CLAY(CLAY_ID("ZCHdrTitleRow"), {
                .layout = {
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(22) },
                    .childGap = 8,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                }
            }) {
                CLAY_TEXT(CLAY_STRING(ZL_APP_NAME), CLAY_TEXT_CONFIG({
                    .fontId = 4, .fontSize = 18, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
                CLAY(CLAY_ID("ZCVerBadge"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(19) },
                        .padding = { 7, 7, 0, 0 },
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(pal->ver_badge_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(4),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
                }) {
                    CLAY_TEXT(CLAY_STRING(ZL_VERSION_STR), CLAY_TEXT_CONFIG({
                        .fontId = 3, .fontSize = 12, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
            }
            CLAY_TEXT(c_str(s_subtitle), CLAY_TEXT_CONFIG({
                .fontId = 0, .fontSize = 13, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
        }

        /* 4. Main Workspace Content */
        CLAY(CLAY_ID("ZLContent"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .padding = { pad_x, pad_x, 2, 8 },
                .childGap = 10
            }
        }) {
            if (!st->has_storage_perm) {
                CLAY(CLAY_ID("ZLPermBar"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                        .padding = { 12, 12, 8, 8 }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(pal->bar_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_amber) }
                }) {
                    CLAY(CLAY_ID("ZLPermTxtWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                        CLAY_TEXT(CLAY_STRING("Storage access required: tap Grant Access to enable All Files Access."),
                                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_accent_amber) }));
                    }
                    build_zc_btn("BtnGrantPerm", 0, "Grant Access", ZL_BTN_AMBER, true,
                                 112.0f, ZL_UI_ACT_BTN_H, false, 12, pal, dark, on_click_grant_storage, st);
                }
            }

            /* 4a. Unified Top Action Panel (ALWAYS visible: clickable / unclickable instead of hiding) */
            CLAY(CLAY_ID("ZLActionPanel"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .padding = { 12, 12, 9, 9 },
                    .childGap = 7
                },
                .backgroundColor = c_col(pal->card_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(6),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
            }) {
                CLAY(CLAY_ID("ZLActHdrRow"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(18) },
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                    }
                }) {
                    CLAY(CLAY_ID("ZLActTitleWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                        CLAY_TEXT(CLAY_STRING("SETUP & MANAGEMENT"), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                    }
                    CLAY_TEXT(c_str(st->report.state == ZL_STATE_VANILLA ? "Extras Ready" : "Action Needed"), CLAY_TEXT_CONFIG({
                        .fontId = 1, .fontSize = 11,
                        .textColor = c_col(st->report.state == ZL_STATE_VANILLA ? pal->text_accent_green : badge_bg),
                        .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }

                CLAY(CLAY_ID("ZLActSep"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                    .backgroundColor = c_col(pal->card_border)
                }) {}

                CLAY(CLAY_ID("ZLActBtnRow"), {
                    .layout = {
                        .layoutDirection = side_by_side ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                        .childGap = 8,
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                    }
                }) {
                    build_zc_btn("BtnSetupSep", 0, sep_label, ZL_BTN_AMBER, sep_enabled,
                                 0.0f, ZL_UI_ACT_BTN_H, true, 12, pal, dark, on_click_setup_separate, st);
                    build_zc_btn("BtnInstallZC", 0, "Install ZuCompleluxe", ZL_BTN_PRIMARY_BLUE, inst_enabled,
                                 0.0f, ZL_UI_ACT_BTN_H, true, 12, pal, dark, on_click_open_zc_modal, st);
                    build_zc_btn("BtnInstallMod", 0, "Install Mod / Patch...", ZL_BTN_NEUTRAL, inst_enabled,
                                 0.0f, ZL_UI_ACT_BTN_H, true, 12, pal, dark, on_click_open_mod_installer, st);
                    build_zc_btn("BtnOpenZuPather", 0, "ZuPather...", ZL_BTN_NEUTRAL, !st->busy,
                                 106.0f, ZL_UI_ACT_BTN_H, false, 12, pal, dark, on_click_open_zupather, st);
                }

                uint32_t hint_col = pal->text_secondary;
                if (st->report.state == ZL_STATE_MISSING_ASSETS || st->report.state == ZL_STATE_INVALID) {
                    hint_col = (st->report.state == ZL_STATE_MISSING_ASSETS) ? pal->text_accent_red : pal->text_dim;
                } else if (sep_enabled) {
                    hint_col = pal->text_accent_amber;
                }
                CLAY_TEXT(c_str(s_top_hint), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 12, .textColor = c_col(hint_col)
                }));
            }

            /* 4b. Fixed Original / Vanilla Base Profile Row */
            bool vanilla_active = (st->report.state == ZL_STATE_VANILLA);
            bool vanilla_sel = vanilla_active && (!st->cfg.selected_mod[0] && !st->cfg.selected_patch[0]);
            Clay_ElementId vcard_id = CLAY_ID("ZLVanillaCard");
            bool vcard_hov = vanilla_active && !st->busy && Clay_PointerOver(vcard_id);
            uint32_t vcard_bg = vanilla_sel ? pal->card_active_bg : (vcard_hov ? pal->btn_hover : pal->card_bg);
            uint32_t vcard_bd = vanilla_sel ? pal->text_accent_green : pal->card_border;
            CLAY(vcard_id, {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .padding = { 12, 12, 8, 8 },
                    .childGap = 10,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(vcard_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(6),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(vcard_bd) }
            }) {
                if (vanilla_active && !st->busy) Clay_OnHover(on_click_vanilla_card, st);

                CLAY(CLAY_ID("ZLVanRadio"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIXED(14), CLAY_SIZING_FIXED(14) },
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(pal->pane_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(7),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(vanilla_sel ? pal->text_accent_green : pal->btn_border) }
                }) {
                    if (vanilla_sel) {
                        CLAY(CLAY_ID("ZLVanDot"), {
                            .layout = { .sizing = { CLAY_SIZING_FIXED(8), CLAY_SIZING_FIXED(8) } },
                            .backgroundColor = c_col(pal->text_accent_green),
                            .cornerRadius = CLAY_CORNER_RADIUS(4)
                        }) {}
                    }
                }

                CLAY(CLAY_ID("ZLVanInfo"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 1 }
                }) {
                    CLAY_TEXT(CLAY_STRING("Zuma Deluxe (Original / Vanilla)"), CLAY_TEXT_CONFIG({
                        .fontId = 1, .fontSize = 13,
                        .textColor = c_col(vanilla_active ? pal->text_primary : pal->text_dim),
                        .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                    CLAY_TEXT(CLAY_STRING("Authentic untouched retail folder in ./"), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }

                CLAY_TEXT(c_str(st->report.has_exe ? st->report.edition_name : "No Executable"), CLAY_TEXT_CONFIG({
                    .fontId = 2, .fontSize = 11, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }

            /* 4c. Dual Scrollable Rectangular Panes (Left = Zuma Mods | Right = Zuma Patches) */
            CLAY(CLAY_ID("ZLDualArea"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                    .layoutDirection = side_by_side ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
                    .childGap = 10
                }
            }) {
                /* LEFT RECTANGLE: Zuma Mods */
                CLAY(CLAY_ID("ZLModsPane"), {
                    .layout = {
                        .sizing = {
                            side_by_side ? CLAY_SIZING_PERCENT(0.5f) : CLAY_SIZING_GROW(0),
                            CLAY_SIZING_GROW(0)
                        },
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .padding = { 12, 12, 9, 10 },
                        .childGap = 7
                    },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
                }) {
                    CLAY(CLAY_ID("ZLModsHdr"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY(CLAY_ID("ZLModsTitleWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                            CLAY_TEXT(CLAY_STRING("ZUMA MODS"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                        build_zc_btn("BtnClearMod", 0, "Clear", ZL_BTN_NEUTRAL,
                                     (!st->busy && st->cfg.selected_mod[0] != '\0'),
                                     52.0f, 20.0f, false, 11, pal, dark, on_click_mod_none, st);
                    }

                    CLAY(CLAY_ID("ZLModsSep"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                        .backgroundColor = c_col(pal->card_border)
                    }) {}

                    CLAY(CLAY_ID("ZLModsListBox"), {
                        .layout = {
                            .layoutDirection = CLAY_LEFT_TO_RIGHT,
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .padding = { 4, 4, 4, 4 },
                            .childGap = 4
                        },
                        .backgroundColor = c_col(pal->pane_bg),
                        .cornerRadius = CLAY_CORNER_RADIUS(4),
                        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                    }) {
                        CLAY(CLAY_ID("ZLModsScroll"), {
                            .layout = {
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .childGap = 1
                            },
                            .clip = { .vertical = true, .childOffset = { 0.0f, -st->mods_scroll_y } }
                        }) {
                            if (st->catalog.mod_count == 0) {
                                CLAY(CLAY_ID("ModsEmptyRow"), {
                                    .layout = {
                                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) },
                                        .padding = { 8, 8, 0, 0 },
                                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                    }
                                }) {
                                    CLAY_TEXT(CLAY_STRING("No mods installed in extras/mods/"), CLAY_TEXT_CONFIG({
                                        .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                                    }));
                                }
                            }
                            for (int i = 0; i < st->catalog.mod_count; ++i) {
                                const ZlExtraItem *it = &st->catalog.mods[i];
                                bool sel = (strcmp(st->cfg.selected_mod, it->name) == 0);
                                s_mod_row_ctx[i].st = st;
                                s_mod_row_ctx[i].index = i;
                                Clay_ElementId mrid = CLAY_IDI("ModItemRow", (uint32_t)i);
                                bool mhov = !st->busy && Clay_PointerOver(mrid);

                                uint32_t rbg = sel ? (dark ? 0x1E324AFFu : 0xDCEBFCFFu)
                                             : (mhov ? (dark ? 0x202530FFu : 0xE8EDF6FFu) : 0x00000000u);
                                CLAY(mrid, {
                                    .layout = {
                                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) },
                                        .padding = { 8, 6, 0, 0 },
                                        .childGap = 8,
                                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                    },
                                    .backgroundColor = c_col(rbg),
                                    .cornerRadius = CLAY_CORNER_RADIUS(3)
                                }) {
                                    Clay_OnHover(on_click_mod_item, &s_mod_row_ctx[i]);
                                    CLAY(CLAY_IDI("ModRadio", (uint32_t)i), {
                                        .layout = { .sizing = { CLAY_SIZING_FIXED(8), CLAY_SIZING_FIXED(8) } },
                                        .backgroundColor = c_col(sel ? pal->text_accent_blue : (dark ? 0x3A4252FFu : 0xC4CBD8FFu)),
                                        .cornerRadius = CLAY_CORNER_RADIUS(4)
                                    }) {}
                                    CLAY(CLAY_IDI("ModItemInfo", (uint32_t)i), {
                                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                                        .clip = { .horizontal = true }
                                    }) {
                                        CLAY_TEXT(c_str(it->name), CLAY_TEXT_CONFIG({
                                            .fontId = sel ? 1 : 0, .fontSize = 13,
                                            .textColor = c_col(sel ? (dark ? 0xFFFFFFFFu : pal->text_accent_blue) : pal->text_primary),
                                            .wrapMode = CLAY_TEXT_WRAP_NONE
                                        }));
                                    }
                                    if (sel || mhov) {
                                        build_zc_btn("DelMod", (uint32_t)i, "Remove", ZL_BTN_DANGER, !st->busy,
                                                     54.0f, 19.0f, false, 11, pal, dark, on_click_del_mod, &s_mod_row_ctx[i]);
                                    }
                                }
                            }
                            st->mods_content_h = (float)(st->catalog.mod_count * (int)(ZL_UI_ITEM_ROW_H + 1.0f));
                        }
                        render_vertical_scrollbar("ZLModsSBTrack", "ZLModsSBThumb",
                                                  st->mods_view_h, st->mods_content_h, st->mods_scroll_y, dark);
                    }
                }

                /* RIGHT RECTANGLE: Zuma Patches */
                CLAY(CLAY_ID("ZLPatchesPane"), {
                    .layout = {
                        .sizing = {
                            side_by_side ? CLAY_SIZING_PERCENT(0.5f) : CLAY_SIZING_GROW(0),
                            CLAY_SIZING_GROW(0)
                        },
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .padding = { 12, 12, 9, 10 },
                        .childGap = 7
                    },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
                }) {
                    CLAY(CLAY_ID("ZLPatchesHdr"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY(CLAY_ID("ZLPatchesTitleWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                            CLAY_TEXT(CLAY_STRING("ZUMA PATCHES"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                        build_zc_btn("BtnClearPatch", 0, "Clear", ZL_BTN_NEUTRAL,
                                     (!st->busy && st->cfg.selected_patch[0] != '\0'),
                                     52.0f, 20.0f, false, 11, pal, dark, on_click_patch_none, st);
                    }

                    CLAY(CLAY_ID("ZLPatchesSep"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                        .backgroundColor = c_col(pal->card_border)
                    }) {}

                    CLAY(CLAY_ID("ZLPatchesListBox"), {
                        .layout = {
                            .layoutDirection = CLAY_LEFT_TO_RIGHT,
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .padding = { 4, 4, 4, 4 },
                            .childGap = 4
                        },
                        .backgroundColor = c_col(pal->pane_bg),
                        .cornerRadius = CLAY_CORNER_RADIUS(4),
                        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                    }) {
                        CLAY(CLAY_ID("ZLPatchesScroll"), {
                            .layout = {
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .childGap = 1
                            },
                            .clip = { .vertical = true, .childOffset = { 0.0f, -st->patches_scroll_y } }
                        }) {
                            if (st->catalog.patch_count == 0) {
                                CLAY(CLAY_ID("PatchesEmptyRow"), {
                                    .layout = {
                                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) },
                                        .padding = { 8, 8, 0, 0 },
                                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                    }
                                }) {
                                    CLAY_TEXT(CLAY_STRING("No patches installed in extras/patch/"), CLAY_TEXT_CONFIG({
                                        .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                                    }));
                                }
                            }
                            for (int i = 0; i < st->catalog.patch_count; ++i) {
                                const ZlExtraItem *it = &st->catalog.patches[i];
                                bool sel = (strcmp(st->cfg.selected_patch, it->name) == 0);
                                s_patch_row_ctx[i].st = st;
                                s_patch_row_ctx[i].index = i;
                                Clay_ElementId prid = CLAY_IDI("PatchItemRow", (uint32_t)i);
                                bool phov = !st->busy && Clay_PointerOver(prid);

                                uint32_t rbg = sel ? (dark ? 0x1E324AFFu : 0xDCEBFCFFu)
                                             : (phov ? (dark ? 0x202530FFu : 0xE8EDF6FFu) : 0x00000000u);
                                CLAY(prid, {
                                    .layout = {
                                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) },
                                        .padding = { 8, 6, 0, 0 },
                                        .childGap = 8,
                                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                    },
                                    .backgroundColor = c_col(rbg),
                                    .cornerRadius = CLAY_CORNER_RADIUS(3)
                                }) {
                                    Clay_OnHover(on_click_patch_item, &s_patch_row_ctx[i]);
                                    CLAY(CLAY_IDI("PatchRadio", (uint32_t)i), {
                                        .layout = { .sizing = { CLAY_SIZING_FIXED(8), CLAY_SIZING_FIXED(8) } },
                                        .backgroundColor = c_col(sel ? pal->text_accent_blue : (dark ? 0x3A4252FFu : 0xC4CBD8FFu)),
                                        .cornerRadius = CLAY_CORNER_RADIUS(4)
                                    }) {}
                                    CLAY(CLAY_IDI("PatchItemInfo", (uint32_t)i), {
                                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                                        .clip = { .horizontal = true }
                                    }) {
                                        CLAY_TEXT(c_str(it->name), CLAY_TEXT_CONFIG({
                                            .fontId = sel ? 1 : 0, .fontSize = 13,
                                            .textColor = c_col(sel ? (dark ? 0xFFFFFFFFu : pal->text_accent_blue) : pal->text_primary),
                                            .wrapMode = CLAY_TEXT_WRAP_NONE
                                        }));
                                    }
                                    if (sel || phov) {
                                        build_zc_btn("DelPatch", (uint32_t)i, "Remove", ZL_BTN_DANGER, !st->busy,
                                                     54.0f, 19.0f, false, 11, pal, dark, on_click_del_patch, &s_patch_row_ctx[i]);
                                    }
                                }
                            }
                            st->patches_content_h = (float)(st->catalog.patch_count * (int)(ZL_UI_ITEM_ROW_H + 1.0f));
                        }
                        render_vertical_scrollbar("ZLPatchesSBTrack", "ZLPatchesSBThumb",
                                                  st->patches_view_h, st->patches_content_h, st->patches_scroll_y, dark);
                    }
                }
            }
        }

        /* 5. Footer Status + Action Row (1:1 ZuCompleluxe ZCFooter parity) */
        uint32_t led_col = pal->text_dim;
        if (st->report.state == ZL_STATE_VANILLA) led_col = pal->text_accent_green;
        else if (sep_enabled) led_col = pal->text_accent_amber;
        else if (st->report.state == ZL_STATE_MISSING_ASSETS) led_col = pal->text_accent_red;

        CLAY(CLAY_ID("ZCFooter"), {
            .layout = {
                .layoutDirection = side_by_side ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(side_by_side ? 44.0f : 56.0f) },
                .padding = { pad_x, pad_x, side_by_side ? 2 : 8, side_by_side ? 14 : 10 },
                .childGap = 8,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(side_by_side ? pal->workspace_bg : pal->bar_bg)
#ifdef __ANDROID__
            , .border = { .width = { .top = 1 }, .color = c_col(pal->bar_border) }
#endif
        }) {
            CLAY(CLAY_ID("ZCStatusArea"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(20) },
                    .childGap = 7,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .clip = { .horizontal = side_by_side }
            }) {
                CLAY(CLAY_ID("ZCStatusLed"), {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(7), CLAY_SIZING_FIXED(7) } },
                    .backgroundColor = c_col(led_col),
                    .cornerRadius = CLAY_CORNER_RADIUS(3.5f)
                }) {}
                CLAY_TEXT(c_str(st->status_line), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 13, .textColor = c_col(led_col),
                    .wrapMode = side_by_side ? CLAY_TEXT_WRAP_NONE : CLAY_TEXT_WRAP_WORDS
                }));
            }

            CLAY(CLAY_ID("ZCFootBtns"), {
                .layout = {
                    .sizing = { side_by_side ? CLAY_SIZING_FIT(0) : CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_FOOTER_BTN_H) },
                    .childGap = 8,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                }
            }) {
                if (st->report.has_zumatest_log) {
                    render_checkbox_row("ChkZumaTestLog", "ChkZumaTestLogBox", "zumatest.log",
                                        st->cfg.use_zumatest_log, !st->busy, ZL_UI_FOOTER_BTN_H,
                                        pal, dark, on_click_toggle_zumatest_log, st);
                }
                render_checkbox_row("ChkShareUD", "ChkShareUDBox", "Share Vanilla Saves",
                                    st->cfg.share_vanilla_userdata, !st->busy, ZL_UI_FOOTER_BTN_H,
                                    pal, dark, on_click_toggle_share_ud, st);
                build_zc_btn("BtnLaunch", 0, st->busy ? "Launching..." : "Launch Zuma",
                             ZL_BTN_PRIMARY_GREEN, launch_enabled, 118.0f, ZL_UI_FOOTER_BTN_H, false, 13,
                             pal, dark, on_click_launch, st);
            }
        }

        /* 6. Top Menu Dropdown Popups (1:1 ZuCompleluxe Parity) */
        if (st->open_menu > 0 && st->modal == ZL_MODAL_NONE) {
            CLAY(CLAY_ID("ZLDropBackdrop"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_ROOT, .zIndex = 35 },
                .layout = { .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) } }
            }) {
                Clay_OnHover(on_click_close_menu, st);
            }
            static char s_gh_menu_lbl[96];
            static char s_gl_menu_lbl[96];
            static char s_auto_menu_lbl[64];
            if (st->auth.gh_connected && st->auth.gh_user[0]) {
                snprintf(s_gh_menu_lbl, sizeof(s_gh_menu_lbl), "GitHub Connected (@%s)...", st->auth.gh_user);
            } else {
                snprintf(s_gh_menu_lbl, sizeof(s_gh_menu_lbl), "Connect to GitHub...");
            }
            if (st->auth.gl_connected && st->auth.gl_user[0]) {
                snprintf(s_gl_menu_lbl, sizeof(s_gl_menu_lbl), "GitLab Connected (@%s)...", st->auth.gl_user);
            } else {
                snprintf(s_gl_menu_lbl, sizeof(s_gl_menu_lbl), "Connect to GitLab...");
            }
            const char *am_txt = (st->cfg.auto_update_mode == 0) ? "Off"
                               : ((st->cfg.auto_update_mode == 2) ? "Auto" : "Always Ask");
            snprintf(s_auto_menu_lbl, sizeof(s_auto_menu_lbl), "Auto-Update: %s", am_txt);

            float menu_x = 6.0f;
            if (st->open_menu == 2) menu_x = 46.0f;
            else if (st->open_menu == 3) menu_x = 92.0f;
            else if (st->open_menu == 4) menu_x = 156.0f;
            float pop_w = (st->open_menu == 4) ? 268.0f : 254.0f;

            CLAY(CLAY_ID("ZLDropMenu"), {
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_ROOT,
                    .offset = { menu_x, ZL_UI_MENU_BAR_H },
                    .zIndex = 40
                },
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(pop_w), CLAY_SIZING_FIT(0) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .padding = { 4, 4, 4, 4 },
                    .childGap = 2
                },
                .backgroundColor = c_col(pal->bar_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
            }) {
                if (st->open_menu == 1) {
                    build_menu_dropdown_item_sc("MFDir", 0, "Select Game Folder...", "Ctrl+O", !st->busy, false, pal, dark, on_click_folder, st);
                    build_menu_dropdown_item_sc("MFSep", 0, sep_label, "Ctrl+S", sep_enabled, false, pal, dark, on_click_setup_separate, st);
                    build_menu_dropdown_item_sc("MFZC", 0, "Install ZuCompleluxe...", "Ctrl+I", inst_enabled, false, pal, dark, on_click_open_zc_modal, st);
                    build_menu_dropdown_item_sc("MFMod", 0, "Install Mod / Patch...", "Ctrl+M", inst_enabled, false, pal, dark, on_click_open_mod_installer, st);
                    build_menu_dropdown_item_sc("MFZP", 0, "Download ZuPather...", NULL, !st->busy, false, pal, dark, on_click_open_zupather, st);
                    build_menu_dropdown_item_sc("MFLaunch", 0, "Launch Zuma", "Ctrl+L", launch_enabled, false, pal, dark, on_click_launch, st);
                    build_menu_dropdown_sep("MFSep1", pal);
                    build_menu_dropdown_item_sc("MFExit", 0, "Exit", "Alt+F4", true, false, pal, dark, on_click_exit, st);
                } else if (st->open_menu == 2) {
                    build_menu_dropdown_item_sc("MVLight", 0, "Light Mode", NULL, true, !dark, pal, dark, on_click_theme_light, st);
                    build_menu_dropdown_item_sc("MVDark", 0, "Dark Mode", NULL, true, dark, pal, dark, on_click_theme_dark, st);
                    build_menu_dropdown_item_sc("MVTog", 0, "Toggle Theme", "Ctrl+T", true, false, pal, dark, on_click_theme, st);
                    build_menu_dropdown_sep("MVSep1", pal);
                    build_menu_dropdown_item_sc("MVRef", 0, "Rescan Game & Extras", "F5", !st->busy, false, pal, dark, on_click_refresh, st);
                } else if (st->open_menu == 3) {
                    build_menu_dropdown_item_sc("MSPref", 0, "Preferences...", "Ctrl+,", !st->busy, false, pal, dark, on_click_open_prefs, st);
                    build_menu_dropdown_sep("MSSep1", pal);
                    build_menu_dropdown_item_sc("MSUD", 0, "Share Vanilla Saves", NULL, !st->busy,
                                                st->cfg.share_vanilla_userdata, pal, dark, on_click_toggle_share_ud, st);
                    if (st->report.has_zumatest_log) {
                        build_menu_dropdown_item_sc("MSZTL", 0, "Use zumatest.log", NULL, !st->busy,
                                                    st->cfg.use_zumatest_log, pal, dark, on_click_toggle_zumatest_log, st);
                    }
                } else if (st->open_menu == 4) {
                    build_menu_dropdown_item_sc("MHKeys", 0, "Keyboard Shortcuts...", "Ctrl+H", true, false, pal, dark, on_click_open_shortcuts, st);
                    build_menu_dropdown_sep("MHSep1", pal);
                    build_menu_dropdown_item_sc("MHGH", 0, s_gh_menu_lbl, NULL, !st->busy, st->auth.gh_connected, pal, dark, on_click_open_github, st);
                    build_menu_dropdown_item_sc("MHGL", 0, s_gl_menu_lbl, NULL, !st->busy, st->auth.gl_connected, pal, dark, on_click_open_gitlab, st);
                    build_menu_dropdown_item_sc("MHUpd", 0, "Check for Updates...", NULL, !st->busy, false, pal, dark, on_click_open_updates, st);
                    build_menu_dropdown_item_sc("MHAuto", 0, s_auto_menu_lbl, NULL, !st->busy, (st->cfg.auto_update_mode != 0), pal, dark, on_click_cycle_auto_update, st);
                    build_menu_dropdown_item_sc("MHZP", 0, "Download ZuPather...", NULL, !st->busy, false, pal, dark, on_click_open_zupather, st);
                    build_menu_dropdown_sep("MHSep2", pal);
                    build_menu_dropdown_item_sc("MHCoffee", 0, "Buy Me a Coffee...", NULL, true, false, pal, dark, on_click_open_coffee, st);
                    build_menu_dropdown_sep("MHSep3", pal);
                    build_menu_dropdown_item_sc("MHAbt", 0, "About " ZL_APP_NAME " " ZL_VERSION_STR, NULL, true, false, pal, dark, on_click_about, st);
                }
            }
        }

        /* 7. Centered Modals (1:1 ZuCompleluxe ZCPresetsEditorBox & Modal Card Styling) */
        if (st->modal != ZL_MODAL_NONE) {
            float mw = win_w * 0.78f;
            if (mw > 560.0f) mw = 560.0f;
            if (mw < 320.0f) mw = win_w - 24.0f;
            CLAY(CLAY_ID("ZLModalOverlay"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_ROOT, .zIndex = 60 },
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) },
                    .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(pal->modal_backdrop)
            }) {
                CLAY(CLAY_ID("ZLModalCard"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIXED(mw), CLAY_SIZING_FIT(0) },
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .padding = { 18, 18, 16, 16 },
                        .childGap = 10
                    },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(10),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_blue) }
                }) {
                    if (st->modal == ZL_MODAL_NEARBY_ZUMA) {
                        CLAY_TEXT(CLAY_STRING("Zuma Deluxe Found in Adjacent Folder"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY(CLAY_ID("ModalSepNear"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY_TEXT(CLAY_STRING("Selected folder was invalid. Did you mean one of these valid Zuma folders?"), CLAY_TEXT_CONFIG({
                            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                        }));
                        CLAY(CLAY_ID("NearInset"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                .padding = { 10, 10, 10, 10 },
                                .childGap = 6
                            },
                            .backgroundColor = c_col(pal->pane_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            for (int i = 0; i < st->nearby_count && i < 5; ++i) {
                                s_mod_row_ctx[i].st = st;
                                s_mod_row_ctx[i].index = i;
                                build_zc_btn("NearCand", (uint32_t)i, st->nearby_cands[i].path, ZL_BTN_PRIMARY_BLUE,
                                             true, 0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_confirm_nearby, &s_mod_row_ctx[i]);
                            }
                        }
                        CLAY(CLAY_ID("NearFoot"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            CLAY(CLAY_ID("NearFootSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("NearCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_MOD_SOURCE) {
                        CLAY_TEXT(CLAY_STRING("Install Custom Mod or Patch"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY(CLAY_ID("ModalSepModSrc"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY_TEXT(CLAY_STRING("Choose a compressed archive (.zip, .rar, .7z, .tar, .tar.gz, .tar.xz, .tar.bz2) or an extracted mod/patch folder, or drag & drop files directly onto this window."),
                                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                        CLAY(CLAY_ID("ModSrcBtns"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 8 }
                        }) {
                            build_zc_btn("BtnPickModArch", 0, "Select Archive...", ZL_BTN_PRIMARY_BLUE, true,
                                         0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_pick_mod_archive, st);
                            build_zc_btn("BtnPickModFolder", 0, "Select Folder...", ZL_BTN_NEUTRAL, true,
                                         0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_pick_mod_dir, st);
                        }
                        CLAY(CLAY_ID("ModSrcFoot"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            CLAY(CLAY_ID("ModSrcFootSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnModSrcCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_MOD_CONFIRM) {
                        CLAY_TEXT(CLAY_STRING("Confirm Mod / Patch Installation"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY(CLAY_ID("ModalSepModCfm"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY_TEXT(c_str(st->mod_probe.outcome == ZL_PROBE_DIRECT_VALID
                            ? "Valid package structure detected directly at selected source."
                            : "Root did not match directly; found valid candidate(s) 1 level up/down. Confirm target:"),
                            CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                        CLAY(CLAY_ID("ModCfmInset"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                .padding = { 12, 12, 12, 12 },
                                .childGap = 8
                            },
                            .backgroundColor = c_col(pal->pane_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            if (st->mod_probe.outcome == ZL_PROBE_NEEDS_CONFIRM) {
                                for (int i = 0; i < st->mod_probe.cand_count && i < 5; ++i) {
                                    s_patch_row_ctx[i].st = st;
                                    s_patch_row_ctx[i].index = i;
                                    bool sel = (st->mod_cand_idx == i);
                                    build_zc_btn("ModCandBtn", (uint32_t)i, st->mod_probe.cands[i].display_name,
                                                 sel ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, true,
                                                 0.0f, 26.0f, true, 12, pal, dark, on_click_mod_cand, &s_patch_row_ctx[i]);
                                }
                            }
                            CLAY(CLAY_ID("ModKindRow"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("ModKindLbl"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Install As:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                build_zc_btn("BtnKindMod", 0, "Mod (extras/mods/)",
                                             st->mod_kind_override == ZL_PKG_MOD ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_mod_kind_mod, st);
                                build_zc_btn("BtnKindPatch", 0, "Patch (extras/patch/)",
                                             st->mod_kind_override == ZL_PKG_PATCH ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_mod_kind_patch, st);
                            }
                        }
                        CLAY(CLAY_ID("ModConfirmActions"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            CLAY(CLAY_ID("ModCfmSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnModCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                            build_zc_btn("BtnModInstallOk", 0, "Install into extras/", ZL_BTN_PRIMARY_GREEN, true,
                                         140.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_mod_confirm_install, st);
                        }
                    } else if (st->modal == ZL_MODAL_ZC_INSTALL) {
                        static char s_src_note[320];
                        bool is_lite = st->zc_opts.is_lite;
                        bool is_full_game = st->zc_opts.full_game;
                        int tw = is_full_game ? 1200 : st->zc_opts.target_w;
                        bool off_sph = is_full_game ? true : st->zc_opts.official_spheres;
                        bool priv_ok = (st->auth.gh_connected && st->auth.gh_repo_ok) ||
                                       (st->auth.gl_connected && st->auth.gl_repo_ok);

                        if (st->zc_opts.from_local_file) {
                            if (st->zc_opts.local_pkg_path[0]) {
                                snprintf(s_src_note, sizeof(s_src_note), "Local: %s",
                                         zl_path_basename(st->zc_opts.local_pkg_path));
                            } else {
                                snprintf(s_src_note, sizeof(s_src_note), "Click 'Local File...' to choose .apk / .zip / .exe / .AppImage");
                            }
                        } else if (!is_lite) {
                            if (priv_ok) {
                                snprintf(s_src_note, sizeof(s_src_note),
                                         "Online: authenticated private ZuCompleluxe (Full) release.");
                            } else {
                                snprintf(s_src_note, sizeof(s_src_note),
                                         "Private Full repo: connect GitHub/GitLab or use Local File.");
                            }
                        } else {
                            snprintf(s_src_note, sizeof(s_src_note),
                                     "Online: latest public ZuCompleluxe-lite release (GitHub / GitLab).");
                        }

                        CLAY_TEXT(CLAY_STRING("Install ZuCompleluxe / Zuma Compleluxe"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY(CLAY_ID("ModalSepZC"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY_TEXT(CLAY_STRING("Patches isolated Vanilla staging and separates results cleanly into extras/patch/ & extras/mods/."),
                                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));

                        /* Inset Configuration Container — 1:1 ZCPresetsEditorBox */
                        CLAY(CLAY_ID("ZCEditorBox"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                .padding = { 12, 12, 12, 12 },
                                .childGap = 8
                            },
                            .backgroundColor = c_col(pal->pane_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            /* Row 1: Edition */
                            CLAY(CLAY_ID("ZCRowEd"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("ZCLblEd"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Edition:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                CLAY(CLAY_ID("ZCGrpEd"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6 } }) {
                                    build_zc_btn("BtnZcEdFull", 0, "ZuCompleluxe (Full)", !is_lite ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_ed_full, st);
                                    build_zc_btn("BtnZcEdLite", 0, "ZuCompleluxe Lite", is_lite ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_ed_lite, st);
                                }
                            }

                            /* Row 2: Mode (Both Full & Lite support Full-Game and Patch-Only) */
                            CLAY(CLAY_ID("ZCRowMode"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("ZCLblMode"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Mode:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                CLAY(CLAY_ID("ZCGrpMode"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6 } }) {
                                    build_zc_btn("BtnZcModeFull", 0, "Full-Game", is_full_game ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_mode_fullgame, st);
                                    build_zc_btn("BtnZcModePO", 0, "Patch-Only", !is_full_game ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_mode_patchonly, st);
                                }
                            }

                            /* Row 3: Resolution */
                            CLAY(CLAY_ID("ZCRowModalRes"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("ZCLblMRes"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Resolution:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                CLAY(CLAY_ID("ZCGrpMRes"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6 } }) {
                                    build_zc_btn("BtnZcR640", 0, "640x480", (!is_full_game && tw == 640) ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 !is_full_game, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_res_640, st);
                                    build_zc_btn("BtnZcR1200", 0, is_full_game ? "1200x675 [Locked]" : "1200x675", (!is_full_game && tw == 1200) ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 !is_full_game, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_res_1200, st);
                                    build_zc_btn("BtnZcR1920", 0, "1920x1080", (!is_full_game && tw == 1920) ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 !is_full_game, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_res_1920, st);
                                }
                            }

                            /* Row 4: Ball Spheres */
                            CLAY(CLAY_ID("ZCRowSph"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("ZCLblSph"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Ball Spheres:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                CLAY(CLAY_ID("ZCGrpSph"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6 } }) {
                                    build_zc_btn("BtnZcSph0", 0, is_full_game ? "Official [Locked]" : "Official Spheres", (!is_full_game && off_sph) ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 !is_full_game, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_sph_official, st);
                                    build_zc_btn("BtnZcSph1", 0, "Legacy LUT", (!is_full_game && !off_sph) ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 !is_full_game, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_sph_legacy, st);
                                }
                            }

                            /* Row 5: Source */
                            CLAY(CLAY_ID("ZCRowSrc"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("ZCLblSrc"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Source:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                CLAY(CLAY_ID("ZCGrpSrc"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6 } }) {
                                    build_zc_btn("BtnZcSrcNet", 0, "Online Latest", !st->zc_opts.from_local_file ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_src_online, st);
                                    build_zc_btn("BtnZcSrcLoc", 0, "Local File...", st->zc_opts.from_local_file ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                                 true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_src_local, st);
                                }
                            }

                            /* Row 6: Source Info Strip */
                            CLAY(CLAY_ID("ZCSrcInfoBox"), {
                                .layout = {
                                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) },
                                    .padding = { 8, 8, 0, 0 },
                                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                },
                                .backgroundColor = c_col(dir_box_bg),
                                .cornerRadius = CLAY_CORNER_RADIUS(3),
                                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) },
                                .clip = { .horizontal = true }
                            }) {
                                CLAY_TEXT(c_str(s_src_note), CLAY_TEXT_CONFIG({
                                    .fontId = 0, .fontSize = 11,
                                    .textColor = c_col((!st->zc_opts.from_local_file && !is_lite && !priv_ok) ? pal->text_accent_amber : pal->text_secondary),
                                    .wrapMode = CLAY_TEXT_WRAP_NONE
                                }));
                            }

                            /* Optional Quick Repo Auth Row when Full + Online selected without private auth */
                            if (!st->zc_opts.from_local_file && !is_lite && !priv_ok) {
                                CLAY(CLAY_ID("ZCSrcAuthRow"), {
                                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6 }
                                }) {
                                    build_zc_btn("BtnZcConnGH", 0, "Connect GitHub...", ZL_BTN_PRIMARY_BLUE, true,
                                                 0.0f, 24.0f, true, 11, pal, dark, on_click_open_github, st);
                                    build_zc_btn("BtnZcConnGL", 0, "Connect GitLab...", ZL_BTN_NEUTRAL, true,
                                                 0.0f, 24.0f, true, 11, pal, dark, on_click_open_gitlab, st);
                                }
                            }
                        }

                        /* Right-aligned Footer: [ Cancel ] [ Install Now ] */
                        bool can_start = st->zc_opts.from_local_file
                            ? (st->zc_opts.local_pkg_path[0] != '\0')
                            : (is_lite || priv_ok);
                        CLAY(CLAY_ID("ZcGoRow"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            CLAY(CLAY_ID("ZcGoSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnZcClose", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                            build_zc_btn("BtnZcStart", 0, "Install Now", ZL_BTN_PRIMARY_GREEN, can_start,
                                         116.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zc_start, st);
                        }
                    } else if (st->modal == ZL_MODAL_GITHUB || st->modal == ZL_MODAL_GITLAB) {
                        /* 1:1 ZuCompleluxe ZCRepoCard layout (zc_patcher_clay_app.c:L6278-6480) */
                        int prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
                        bool conn = (prov == ZL_PROV_GITLAB) ? st->auth.gl_connected : st->auth.gh_connected;
                        bool repo_ok = (prov == ZL_PROV_GITLAB) ? st->auth.gl_repo_ok : st->auth.gh_repo_ok;
                        bool busy = st->repo_busy[prov];
                        uint32_t r_card_bg = dark ? 0x1A202CFFu : 0xFFFFFFFFu;
                        uint32_t r_card_bd = dark ? 0x303A4EFFu : 0xD4DCE8FFu;
                        uint32_t st_col = conn ? (repo_ok ? pal->text_accent_green : pal->text_accent_amber) : pal->text_primary;

                        static char s_tok_masked[128];
                        size_t tlen = strlen(st->repo_token_input);
                        size_t mlen = (tlen > 48) ? 48 : tlen;
                        for (size_t ti = 0; ti < mlen; ++ti) s_tok_masked[ti] = '*';
                        s_tok_masked[mlen] = '\0';
                        bool caret_on = (((int)(st->caret_anim_t * 2.0f) % 2) == 0);

                        CLAY_TEXT(c_str(prov == ZL_PROV_GITLAB ? "Connect to GitLab" : "Connect to GitHub"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY_TEXT(c_str(prov == ZL_PROV_GITLAB
                            ? "Save a GitLab session for Full beta-tester downloads & updates."
                            : "Save a GitHub session for Full beta-tester downloads & updates."), CLAY_TEXT_CONFIG({
                            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                        }));

                        CLAY(CLAY_ID("ZCRepoCard"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                .padding = { 14, 14, 12, 12 },
                                .childGap = 8
                            },
                            .backgroundColor = c_col(r_card_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(8),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(r_card_bd) }
                        }) {
                            CLAY_TEXT(c_str(st->repo_status[prov][0] ? st->repo_status[prov] : "Not Connected"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13, .textColor = c_col(st_col)
                            }));
                            CLAY_TEXT(c_str(st->repo_detail[prov]), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                            }));

                            if (!conn) {
                                CLAY(CLAY_ID("ZCRepoTokenRow"), {
                                    .layout = {
                                        .layoutDirection = CLAY_LEFT_TO_RIGHT,
                                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) },
                                        .childGap = 8,
                                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                    }
                                }) {
                                    CLAY(CLAY_ID("ZCRepoTokenLbl"), {
                                        .layout = { .sizing = { CLAY_SIZING_FIXED(48), CLAY_SIZING_FIXED(26) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                                    }) {
                                        CLAY_TEXT(CLAY_STRING("Token:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                    }
                                    Clay_ElementId tbid = CLAY_ID("ZCRepoTokenBox");
                                    CLAY(tbid, {
                                        .layout = {
                                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) },
                                            .padding = { 8, 8, 0, 0 },
                                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                        },
                                        .backgroundColor = c_col(dark ? 0x0F1218FFu : 0xFFFFFFFFu),
                                        .cornerRadius = CLAY_CORNER_RADIUS(4),
                                        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_blue) },
                                        .clip = { .horizontal = true }
                                    }) {
                                        Clay_OnHover(on_click_repo_token_box, st);
                                        if (tlen > 0) {
                                            CLAY_TEXT(c_str(s_tok_masked), CLAY_TEXT_CONFIG({
                                                .fontId = 2, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                                            }));
                                        } else {
                                            CLAY_TEXT(c_str(caret_on ? "| Paste or type token (Ctrl+V)..." : "  Paste or type token (Ctrl+V)..."), CLAY_TEXT_CONFIG({
                                                .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                                            }));
                                        }
                                    }
                                    build_zc_btn("ZCRepoTokPaste", 0, "Paste", ZL_BTN_NEUTRAL, !busy,
                                                 62.0f, 26.0f, false, 11, pal, dark, on_click_repo_paste, st);
                                }
                            }
                        }

                        CLAY(CLAY_ID("ZCRepoBtns"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            build_zc_btn("ZCRepoPriBtn", 0,
                                         busy ? "Working..." : (conn ? "Verify Access" : "Verify & Connect"),
                                         ZL_BTN_PRIMARY_BLUE, !busy, 0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_repo_pri, st);
                            build_zc_btn("ZCRepoSecBtn", 0,
                                         busy ? "Wait..." : (conn ? "Disconnect" : "Open Token Page"),
                                         conn ? ZL_BTN_DANGER : ZL_BTN_NEUTRAL, !busy, 0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_repo_sec, st);
                            build_zc_btn("ZCRepoCloseBtn", 0, busy ? "Wait" : "Close", ZL_BTN_NEUTRAL, !busy,
                                         82.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_repo_close, st);
                        }
                    } else if (st->modal == ZL_MODAL_UPDATES) {
                        static char s_zl_hdr[128], s_zl_sub[256];
                        static char s_zc_hdr[128], s_zc_sub[256];
                        const ZlReleaseInfo *rl = &st->updates.launcher;
                        const ZlReleaseInfo *rz = &st->updates.compleluxe;

                        if (st->updates.checking) {
                            snprintf(s_zl_hdr, sizeof(s_zl_hdr), "ZuLauncher (" ZL_VERSION_STR ") - Checking...");
                            snprintf(s_zl_sub, sizeof(s_zl_sub), "Querying GitHub & GitLab Releases...");
                            snprintf(s_zc_hdr, sizeof(s_zc_hdr), "ZuCompleluxe - Checking...");
                            snprintf(s_zc_sub, sizeof(s_zc_sub), "Checking Full / Lite installed edition...");
                        } else {
                            if (rl->update_available) {
                                snprintf(s_zl_hdr, sizeof(s_zl_hdr), "ZuLauncher: Update Available (%s -> %s)", ZL_VERSION_STR, rl->tag);
                                snprintf(s_zl_sub, sizeof(s_zl_sub), "%s", rl->asset_name[0] ? rl->asset_name : "Ready to self-update.");
                            } else if (rl->has_release) {
                                snprintf(s_zl_hdr, sizeof(s_zl_hdr), "ZuLauncher: Up to date (%s)", ZL_VERSION_STR);
                                snprintf(s_zl_sub, sizeof(s_zl_sub), "Latest release: %s", rl->tag);
                            } else {
                                snprintf(s_zl_hdr, sizeof(s_zl_hdr), "ZuLauncher (%s)", ZL_VERSION_STR);
                                snprintf(s_zl_sub, sizeof(s_zl_sub), "%s", rl->err[0] ? rl->err : "No release published yet.");
                            }

                            const char *ed_lbl = st->updates.installed_zc_is_lite ? "ZuCompleluxe Lite" : "ZuCompleluxe";
                            if (!st->updates.installed_zc_valid) {
                                snprintf(s_zc_hdr, sizeof(s_zc_hdr), "ZuCompleluxe: Not installed in extras/");
                                snprintf(s_zc_sub, sizeof(s_zc_sub), "%s",
                                         rz->has_release ? rz->tag : (rz->auth_required ? "Connect GitHub/GitLab for Full, or install Lite." : (rz->err[0] ? rz->err : "Install via Setup & Management.")));
                            } else if (rz->update_available) {
                                snprintf(s_zc_hdr, sizeof(s_zc_hdr), "%s: Update Available (%s -> %s)",
                                         ed_lbl, st->updates.installed_zc_tag[0] ? st->updates.installed_zc_tag : "installed", rz->tag);
                                snprintf(s_zc_sub, sizeof(s_zc_sub), "%s", rz->asset_name[0] ? rz->asset_name : "Ready to update in extras/.");
                            } else if (rz->has_release) {
                                snprintf(s_zc_hdr, sizeof(s_zc_hdr), "%s: Up to date (%s)", ed_lbl, rz->tag);
                                snprintf(s_zc_sub, sizeof(s_zc_sub), "Patch & Full/Patch-Only layers in extras/ match latest.");
                            } else {
                                snprintf(s_zc_hdr, sizeof(s_zc_hdr), "%s", ed_lbl);
                                snprintf(s_zc_sub, sizeof(s_zc_sub), "%s", rz->err[0] ? rz->err : "Could not check latest release.");
                            }
                        }

                        CLAY_TEXT(CLAY_STRING("Software Updates (ZuLauncher & ZuCompleluxe)"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY(CLAY_ID("ModalSepUpd"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}

                        /* Card 1: ZuLauncher */
                        CLAY(CLAY_ID("ZLUpdCard1"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 9, 9 }, .childGap = 4 },
                            .backgroundColor = c_col(pal->pane_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            CLAY_TEXT(c_str(s_zl_hdr), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13,
                                .textColor = c_col(rl->update_available ? pal->text_accent_green : pal->text_primary)
                            }));
                            CLAY_TEXT(c_str(s_zl_sub), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                            }));
                        }

                        /* Card 2: ZuCompleluxe */
                        CLAY(CLAY_ID("ZLUpdCard2"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 9, 9 }, .childGap = 4 },
                            .backgroundColor = c_col(pal->pane_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            CLAY_TEXT(c_str(s_zc_hdr), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13,
                                .textColor = c_col(rz->update_available ? pal->text_accent_green : (rz->auth_required ? pal->text_accent_amber : pal->text_primary))
                            }));
                            CLAY_TEXT(c_str(s_zc_sub), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                            }));
                        }

                        bool can_u_zl = !st->updates.checking && rl->update_available && rl->browser_url[0];
                        bool can_u_zc = !st->updates.checking && rz->update_available && rz->browser_url[0] &&
                                        (st->report.state == ZL_STATE_VANILLA) && st->updates.installed_zc_valid;
                        bool need_auth = !st->updates.checking && rz->auth_required;

                        if (need_auth) {
                            CLAY(CLAY_ID("ZLUpdAuthRow"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8 }
                            }) {
                                build_zc_btn("UpdConnGH", 0, "Connect GitHub...", ZL_BTN_PRIMARY_BLUE, true, 0.0f, 26.0f, true, 11, pal, dark, on_click_open_github, st);
                                build_zc_btn("UpdConnGL", 0, "Connect GitLab...", ZL_BTN_NEUTRAL, true, 0.0f, 26.0f, true, 11, pal, dark, on_click_open_gitlab, st);
                            }
                        }

                        CLAY(CLAY_ID("ZLUpdActRow"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 6 }
                        }) {
                            if (can_u_zl && can_u_zc) {
                                build_zc_btn("BtnUpdAll", 0, "Update Both", ZL_BTN_PRIMARY_GREEN, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_upd_all, st);
                            } else if (can_u_zc) {
                                build_zc_btn("BtnUpdZC", 0, "Update ZuCompleluxe", ZL_BTN_PRIMARY_GREEN, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_upd_zc, st);
                            } else if (can_u_zl) {
                                build_zc_btn("BtnUpdZL", 0, "Update ZuLauncher", ZL_BTN_PRIMARY_GREEN, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_upd_launcher, st);
                            }
                            build_zc_btn("BtnUpdChk", 0, st->updates.checking ? "Checking..." : "Check Again",
                                         ZL_BTN_NEUTRAL, !st->updates.checking, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_upd_check_again, st);
                            build_zc_btn("BtnUpdRel", 0, "Open Releases", ZL_BTN_NEUTRAL, true, 108.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_upd_releases, st);
                            build_zc_btn("BtnUpdClose", 0, "Close", ZL_BTN_NEUTRAL, true, 72.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_ZUPATHER) {
                        static char s_zp_hdr[160], s_zp_sub[256];
                        if (st->zupather.checking) {
                            snprintf(s_zp_hdr, sizeof(s_zp_hdr), "Checking ZuPather releases...");
                            snprintf(s_zp_sub, sizeof(s_zp_sub), "Target folder: %s/", ZL_TOOLS_ZUPATHER_REL);
                        } else if (st->zupather.release.has_release) {
                            snprintf(s_zp_hdr, sizeof(s_zp_hdr), "Latest: %s (%s)",
                                     st->zupather.release.tag,
                                     st->zupather.release.asset_name[0] ? st->zupather.release.asset_name : "Release package");
                            snprintf(s_zp_sub, sizeof(s_zp_sub),
                                     st->zupather.installed_locally
                                     ? "Installed locally in extras/tools/ZuPather/ (%s)."
                                     : "Downloads & extracts standalone ZuPather into extras/tools/ZuPather/.",
                                     st->zupather.installed_tag[0] ? st->zupather.installed_tag : "ready");
                        } else {
                            snprintf(s_zp_hdr, sizeof(s_zp_hdr), "ZuPather - Vector Path & Level Composer");
                            snprintf(s_zp_sub, sizeof(s_zp_sub), "%s",
                                     st->zupather.release.err[0] ? st->zupather.release.err : "Ready to download from GitHub / GitLab.");
                        }

                        CLAY_TEXT(CLAY_STRING("ZuPather - Path Editor & Asset Composer"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY(CLAY_ID("ModalSepZP"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}

                        CLAY(CLAY_ID("ZLZPCard"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 10, 10 }, .childGap = 6 },
                            .backgroundColor = c_col(pal->pane_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            CLAY_TEXT(c_str(s_zp_hdr), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13,
                                .textColor = c_col(st->zupather.installed_locally ? pal->text_accent_green : pal->text_primary)
                            }));
                            CLAY_TEXT(c_str(s_zp_sub), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                            }));
                        }

                        CLAY(CLAY_ID("ZLZPBtns"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            bool can_dl_zp = !st->zupather.checking && st->zupather.release.browser_url[0] && st->game_root[0];
                            build_zc_btn("BtnZPDl", 0, st->zupather.installed_locally ? "Reinstall / Update" : "Download & Install",
                                         ZL_BTN_PRIMARY_BLUE, can_dl_zp, 0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_zp_dl, st);
                            build_zc_btn("BtnZPLaunch", 0, "Launch ZuPather", ZL_BTN_PRIMARY_GREEN,
                                         st->zupather.installed_locally, 0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_zp_launch, st);
                            build_zc_btn("BtnZPRel", 0, "Releases", ZL_BTN_NEUTRAL, true, 84.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zp_rel, st);
                            build_zc_btn("BtnZPClose", 0, "Close", ZL_BTN_NEUTRAL, true, 72.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_PREFERENCES) {
                        CLAY_TEXT(CLAY_STRING("Preferences"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY(CLAY_ID("ModalSepPref"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY(CLAY_ID("ZLPrefBox"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 10, 10 }, .childGap = 8 },
                            .backgroundColor = c_col(pal->pane_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            CLAY(CLAY_ID("PrefRowTheme"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("PrefLblTh"), { .layout = { .sizing = { CLAY_SIZING_FIXED(100), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Theme:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                build_zc_btn("PrefThDark", 0, "Dark Mode", dark ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_theme_dark, st);
                                build_zc_btn("PrefThLight", 0, "Light Mode", !dark ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_theme_light, st);
                            }
                            CLAY(CLAY_ID("PrefRowAuto"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("PrefLblAuto"), { .layout = { .sizing = { CLAY_SIZING_FIXED(100), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Auto-Update:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                build_zc_btn("PrefUpd0", 0, "Off", st->cfg.auto_update_mode == 0 ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_auto_upd_0, st);
                                build_zc_btn("PrefUpd1", 0, "Always Ask", st->cfg.auto_update_mode == 1 ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_auto_upd_1, st);
                                build_zc_btn("PrefUpd2", 0, "Automatic", st->cfg.auto_update_mode == 2 ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_auto_upd_2, st);
                            }
                            CLAY(CLAY_ID("PrefRowAuth"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY(CLAY_ID("PrefLblAuth"), { .layout = { .sizing = { CLAY_SIZING_FIXED(100), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                    CLAY_TEXT(CLAY_STRING("Repo Sessions:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                                }
                                build_zc_btn("PrefGHBtn", 0, st->auth.gh_connected ? "GitHub Connected" : "Connect GitHub...",
                                             st->auth.gh_connected ? ZL_BTN_PRIMARY_GREEN : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_open_github, st);
                                build_zc_btn("PrefGLBtn", 0, st->auth.gl_connected ? "GitLab Connected" : "Connect GitLab...",
                                             st->auth.gl_connected ? ZL_BTN_PRIMARY_GREEN : ZL_BTN_NEUTRAL, true, 0.0f, 24.0f, true, 11, pal, dark, on_click_open_gitlab, st);
                            }
                            render_checkbox_row("PrefChkUD", "PrefChkUDBox", "Share Vanilla userdata/ across Mod & Patch profiles",
                                                st->cfg.share_vanilla_userdata, !st->busy, 26.0f, pal, dark, on_click_toggle_share_ud, st);
                            if (st->report.has_zumatest_log) {
                                render_checkbox_row("PrefChkZTL", "PrefChkZTLBox", "Enable zumatest.log Developer Mode during launch",
                                                    st->cfg.use_zumatest_log, !st->busy, 26.0f, pal, dark, on_click_toggle_zumatest_log, st);
                            }
                        }
                        CLAY(CLAY_ID("PrefFoot"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            CLAY(CLAY_ID("PrefSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnPrefClose", 0, "Close", ZL_BTN_PRIMARY_BLUE, true, 88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_SHORTCUTS) {
                        CLAY_TEXT(CLAY_STRING("Keyboard Shortcuts"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY(CLAY_ID("ModalSepKeys"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY(CLAY_ID("ZLKeysBox"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 10, 10 }, .childGap = 6 },
                            .backgroundColor = c_col(pal->pane_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            static const char *const k0_l[5] = { "Select Game Folder...", "Separate / Clean Root", "Install ZuCompleluxe...", "Install Mod / Patch...", "Launch Zuma" };
                            static const char *const k0_r[5] = { "Ctrl+O", "Ctrl+S", "Ctrl+I", "Ctrl+M", "Ctrl+L" };
                            static const char *const k1_l[4] = { "Toggle Dark / Light Theme", "Rescan Game & Extras", "Preferences...", "Close Modal / Menu" };
                            static const char *const k1_r[4] = { "Ctrl+T", "F5", "Ctrl+,", "Esc" };
                            int cnt = (st->shortcuts_page == 0) ? 5 : 4;
                            for (int ki = 0; ki < cnt; ++ki) {
                                CLAY(CLAY_IDI("KeyRow", (uint32_t)ki), {
                                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                                }) {
                                    CLAY(CLAY_IDI("KeyL", (uint32_t)ki), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                                        CLAY_TEXT(c_str(st->shortcuts_page == 0 ? k0_l[ki] : k1_l[ki]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary) }));
                                    }
                                    CLAY_TEXT(c_str(st->shortcuts_page == 0 ? k0_r[ki] : k1_r[ki]), CLAY_TEXT_CONFIG({ .fontId = 3, .fontSize = 12, .textColor = c_col(pal->text_accent_blue) }));
                                }
                            }
                        }
                        CLAY(CLAY_ID("KeysFoot"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            build_zc_btn("BtnKeyPrev", 0, "< Prev", ZL_BTN_NEUTRAL, st->shortcuts_page > 0, 76.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_sc_prev, st);
                            build_zc_btn("BtnKeyNext", 0, "Next >", ZL_BTN_NEUTRAL, st->shortcuts_page < 1, 76.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_sc_next, st);
                            CLAY(CLAY_ID("KeySp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnKeyClose", 0, "Close", ZL_BTN_PRIMARY_BLUE, true, 82.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_COFFEE) {
                        CLAY_TEXT(CLAY_STRING("Buy Me a Coffee"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY(CLAY_ID("ModalSepCof"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY_TEXT(CLAY_STRING("Support ongoing ZuLauncher, ZuCompleluxe, and ZuPather cross-platform development!"),
                                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                        CLAY(CLAY_ID("CofBtns"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            build_zc_btn("BtnCofOpen", 0, "Open Ko-fi Support Page", ZL_BTN_AMBER, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_open_kofi, st);
                            build_zc_btn("BtnCofClose", 0, "Close", ZL_BTN_NEUTRAL, true, 82.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_PROGRESS) {
                        CLAY_TEXT(c_str(st->busy_title[0] ? st->busy_title : "Working..."), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
                        }));
                        CLAY(CLAY_ID("ModalSepProg"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY(CLAY_ID("ZLProgConsole"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(240) },
                                .padding = { 8, 8, 8, 8 },
                                .childGap = 3
                            },
                            .backgroundColor = c_col(pal->pane_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) },
                            .clip = { .vertical = true, .horizontal = true }
                        }) {
                            for (int i = 0; i < st->log_count; ++i) {
                                CLAY_TEXT(c_str(st->logs[i]), CLAY_TEXT_CONFIG({
                                    .fontId = 2, .fontSize = 11,
                                    .textColor = c_col(console_line_color(st->logs[i], pal)),
                                    .wrapMode = CLAY_TEXT_WRAP_NONE
                                }));
                            }
                        }
                        if (!st->busy) {
                            CLAY(CLAY_ID("ProgFootRow"), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                            }) {
                                CLAY(CLAY_ID("ProgFootSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                                build_zc_btn("BtnProgDone", 0, "Done", ZL_BTN_PRIMARY_GREEN, true,
                                             96.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                            }
                        }
                    } else if (st->modal == ZL_MODAL_ABOUT) {
                        CLAY_TEXT(CLAY_STRING(ZL_APP_NAME " " ZL_VERSION_STR), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY(CLAY_ID("ModalSepAbout"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                        CLAY(CLAY_ID("AboutInset"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                .padding = { 12, 12, 12, 12 },
                                .childGap = 8
                            },
                            .backgroundColor = c_col(pal->pane_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                        }) {
                            CLAY_TEXT(CLAY_STRING("Non-destructive Multi-Edition ModLoader & Patch Manager for Zuma Deluxe."), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 12, .textColor = c_col(pal->text_primary)
                            }));
                            CLAY_TEXT(CLAY_STRING("Keeps ./ pure retail Vanilla while organizing Mods (extras/mods/), Patches (extras/patch/), and per-slot saves (extras/userdata/)."), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                            }));
                        }
                        CLAY(CLAY_ID("AboutLinksRow"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8 }
                        }) {
                            build_zc_btn("AbtUpdBtn", 0, "Check Updates...", ZL_BTN_PRIMARY_BLUE, true, 0.0f, 26.0f, true, 11, pal, dark, on_click_open_updates, st);
                            build_zc_btn("AbtWebZC", 0, "ZuCompleluxe Web", ZL_BTN_NEUTRAL, true, 0.0f, 26.0f, true, 11, pal, dark, on_click_open_web_zc, st);
                            build_zc_btn("AbtWebZP", 0, "ZuPather Web", ZL_BTN_NEUTRAL, true, 0.0f, 26.0f, true, 11, pal, dark, on_click_open_web_zp, st);
                        }
                        CLAY(CLAY_ID("AboutFootRow"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
                        }) {
                            build_zc_btn("AbtCofBtn", 0, "Buy Me a Coffee", ZL_BTN_AMBER, true, 128.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_open_kofi, st);
                            CLAY(CLAY_ID("AboutFootSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnAboutOk", 0, "Close", ZL_BTN_NEUTRAL, true,
                                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
                        }
                    }
                }
            }
        }
    }
}
