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
    .card_active_bg    = 0x1F2C2AFFu,
    .card_border       = 0x373E4BFFu, /* RGB(55, 62, 75) */
    .bar_bg            = 0x16181CFFu, /* RGB(22, 24, 28) */
    .bar_border        = 0x2C3038FFu, /* RGB(44, 48, 56) */
    .pane_bg           = 0x181B21FFu,
    .btn_bg            = 0x242830FFu, /* RGB(36, 40, 48) */
    .btn_hover         = 0x2D3441FFu, /* RGB(45, 52, 65) */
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
    .card_active_bg    = 0xE8F3EBFFu,
    .card_border       = 0xD7DCE6FFu, /* RGB(215, 220, 230) */
    .bar_bg            = 0xE1E4EAFFu, /* RGB(225, 228, 234) */
    .bar_border        = 0xB4B9C3FFu, /* RGB(180, 185, 195) */
    .pane_bg           = 0xF7F8FAFFu,
    .btn_bg            = 0xFFFFFFFFu, /* RGB(255, 255, 255) */
    .btn_hover         = 0xECF0F6FFu, /* RGB(236, 240, 246) */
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
    } else if (st->report.state == ZL_STATE_PATCHED_FULL || st->report.state == ZL_STATE_PATCHED_ONLY) {
        zl_ui_push_log(st, "[INFO] Patched root detected. Click 'Setup & Separate' to isolate into extras/.");
    } else {
        zl_ui_push_log(st, "[READY] Clean Vanilla Zuma Deluxe verified.");
    }
}

void zl_ui_init(ZlUiState *st, const char *initial_dir) {
    memset(st, 0, sizeof(*st));
    zl_config_defaults(&st->cfg);
    st->has_storage_perm = true;
    st->zc_opts.full_game = true;
    st->zc_opts.is_lite = false;
    st->zc_opts.target_w = 1200;
    st->zc_opts.target_h = 675;
    if (initial_dir && initial_dir[0]) {
        zl_ui_set_game_dir(st, initial_dir);
    } else {
        zl_ui_push_log(st, "Select your Zuma Deluxe folder to begin.");
    }
}

void zl_ui_begin_mod_source(ZlUiState *st, const char *source_path) {
    if (!st || !source_path || !source_path[0]) return;
    if (!zl_probe_mod_source(source_path, &st->mod_probe)) {
        zl_ui_push_log(st, "[ERROR] No valid Zuma mod or patch files found in source.");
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

void zl_ui_handle_scroll(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dy) {
    (void)win_h;
    if (!st || wheel_dy == 0.0f) return;
    float delta = -wheel_dy * 34.0f;
    bool side_by_side = (win_w >= 580.0f);
    if (side_by_side && pointer_x < win_w * 0.5f) {
        st->mods_scroll_y += delta;
        if (st->mods_scroll_y < 0.0f) st->mods_scroll_y = 0.0f;
        if (st->mods_scroll_y > st->mods_content_h) st->mods_scroll_y = st->mods_content_h;
    } else if (side_by_side) {
        st->patches_scroll_y += delta;
        if (st->patches_scroll_y < 0.0f) st->patches_scroll_y = 0.0f;
        if (st->patches_scroll_y > st->patches_content_h) st->patches_scroll_y = st->patches_content_h;
    } else {
        st->mods_scroll_y += delta;
        if (st->mods_scroll_y < 0.0f) st->mods_scroll_y = 0.0f;
        if (st->mods_scroll_y > st->mods_content_h) st->mods_scroll_y = st->mods_content_h;
    }
}

/* ---------- Hover Callbacks ---------- */

static void on_click_menu_btn(Clay_ElementId id, Clay_PointerData pd, void *ud, int menu_idx) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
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
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_SETUP_SEPARATE;
    }
}

static void on_click_vanilla_card(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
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
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->cfg.selected_mod[0] = '\0';
        zl_config_save(st->game_root, &st->cfg);
    }
}

static void on_click_patch_none(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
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

static void on_click_install_mod_zip(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_PICK_MOD_ZIP;
    }
}

static void on_click_install_mod_dir(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_PICK_MOD_DIR;
    }
}

static void on_click_install_patch_dir(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_PICK_PATCH_DIR;
    }
}

static void on_click_open_zc_modal(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->modal = ZL_MODAL_ZC_INSTALL;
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

static void on_click_launch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy &&
        st->report.state != ZL_STATE_INVALID && st->report.state != ZL_STATE_MISSING_ASSETS) {
        st->open_menu = 0;
        st->pending_action = ZL_ACTION_LAUNCH_GAME;
    }
}

static void on_click_close_modal(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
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

static void on_click_mod_kind_toggle(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->mod_kind_override = (st->mod_kind_override == ZL_PKG_MOD) ? ZL_PKG_PATCH : ZL_PKG_MOD;
    }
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
        st->modal = ZL_MODAL_NONE;
        zl_ui_refresh(st);
        zl_ui_push_log(st, "[INSTALL] Custom package added to extras/.");
    }
}

static void on_click_zc_mode_full(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.full_game = true;
        st->zc_opts.is_lite = false;
    }
}

static void on_click_zc_mode_patch_full(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.full_game = false;
        st->zc_opts.is_lite = false;
    }
}

static void on_click_zc_mode_lite(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.full_game = false;
        st->zc_opts.is_lite = true;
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

static void on_click_zc_res_cycle(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        if (st->zc_opts.target_w == 1200) { st->zc_opts.target_w = 1920; st->zc_opts.target_h = 1080; }
        else if (st->zc_opts.target_w == 1920) { st->zc_opts.target_w = 800; st->zc_opts.target_h = 600; }
        else if (st->zc_opts.target_w == 800) { st->zc_opts.target_w = 640; st->zc_opts.target_h = 480; }
        else { st->zc_opts.target_w = 1200; st->zc_opts.target_h = 675; }
    }
}

static void on_click_zc_start(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->modal = ZL_MODAL_PROGRESS;
        snprintf(st->busy_title, sizeof(st->busy_title), "Installing ZuCompleluxe...");
        st->pending_action = ZL_ACTION_RUN_ZC_INSTALL;
    }
}

static void build_button(
    const char *id_name,
    uint32_t idx,
    const char *label,
    uint32_t bg,
    uint32_t hover_bg,
    uint32_t border,
    uint32_t fg,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    Clay_ElementId eid = CLAY_SIDI(c_str(id_name), idx);
    CLAY(eid, {
        .layout = {
            .padding = { 10, 10, 5, 5 },
            .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(26) },
            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
        },
        .backgroundColor = c_col(Clay_Hovered() ? hover_bg : bg),
        .cornerRadius = CLAY_CORNER_RADIUS(4),
        .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(border) }
    }) {
        Clay_OnHover(cb, ud);
        CLAY_TEXT(c_str(label), CLAY_TEXT_CONFIG({
            .fontId = 1, .fontSize = 12, .textColor = c_col(fg), .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
    }
}

static void build_menu_dropdown_item(
    const char *id_name,
    uint32_t idx,
    const char *label,
    const ZlThemePalette *pal,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    CLAY(CLAY_SIDI(c_str(id_name), idx), {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) },
            .padding = { 10, 10, 4, 4 },
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
        },
        .backgroundColor = c_col(Clay_Hovered() ? pal->btn_hover : pal->bar_bg),
        .cornerRadius = CLAY_CORNER_RADIUS(3)
    }) {
        Clay_OnHover(cb, ud);
        CLAY_TEXT(c_str(label), CLAY_TEXT_CONFIG({
            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
    }
}

void zl_ui_build_clay_tree(ZlUiState *st, float win_w, float win_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta) {
    (void)pointer_x;
    (void)pointer_y;
    (void)wheel_delta;
    st->pointer_down = pointer_down;

    const ZlThemePalette *pal = zl_ui_palette(st->cfg.theme);
    uint32_t accent_blue = (st->cfg.theme == 1) ? 0x185AAFFFu : 0x61AFEFFFu;
    bool side_by_side = (win_w >= 580.0f);
    bool dark = (st->cfg.theme == 0);

    static char s_status_badge[256];
    static char s_active_summary[320];
    static char s_res_lbl[48];
    static char s_mod_meta[ZL_MAX_ITEMS][64];
    static char s_patch_meta[ZL_MAX_ITEMS][64];

    const char *badge_lbl = "INVALID";
    uint32_t state_col = pal->text_accent_red;
    if (st->report.state == ZL_STATE_VANILLA) {
        badge_lbl = "VALID";
        state_col = pal->text_accent_green;
    } else if (st->report.state == ZL_STATE_PATCHED_ONLY || st->report.state == ZL_STATE_PATCHED_FULL) {
        badge_lbl = "PATCHED";
        state_col = pal->text_accent_amber;
    } else if (st->report.state == ZL_STATE_MISSING_ASSETS) {
        badge_lbl = "MISSING";
        state_col = pal->text_accent_red;
    }

    if (st->report.state == ZL_STATE_INVALID) {
        snprintf(s_status_badge, sizeof(s_status_badge), "No valid Zuma folder selected");
    } else {
        snprintf(s_status_badge, sizeof(s_status_badge), "%s | %s (%s)",
                 st->report.edition_name, zl_state_label(st->report.state), st->report.exe_name);
    }

    CLAY(CLAY_ID("ZLRoot"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM
        },
        .backgroundColor = c_col(pal->workspace_bg)
    }) {
        /* 1. Top Menu Bar (File | View | Settings | Help — exact ZuCompleluxe parity) */
        CLAY(CLAY_ID("ZLMenuBar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) },
                .padding = { 6, 6, 0, 0 },
                .childGap = 2,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg),
            .border = { .width = { .bottom = 1 }, .color = c_col(pal->bar_border) }
        }) {
            const char *m_lbls[4] = { "File", "View", "Settings", "Help" };
            void (*m_cbs[4])(Clay_ElementId, Clay_PointerData, void *) = {
                on_click_menu_file, on_click_menu_view, on_click_menu_settings, on_click_menu_help
            };
            const char *m_ids[4] = { "ZLMenuFile", "ZLMenuView", "ZLMenuSettings", "ZLMenuHelp" };
            for (int m = 0; m < 4; ++m) {
                bool active = (st->open_menu == m + 1);
                bool hilite = active || Clay_Hovered();
                uint32_t mbg = hilite ? (dark ? 0x263652FFu : 0xDCE8FAFFu) : pal->bar_bg;
                uint32_t mbd = hilite ? (dark ? 0x466EB4FFu : 0x8CB4EBFFu) : pal->bar_bg;
                CLAY(CLAY_SIDI(c_str(m_ids[m]), 0), {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIT(38), CLAY_SIZING_FIXED(20) },
                        .padding = { 8, 8, 0, 0 },
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(mbg),
                    .cornerRadius = CLAY_CORNER_RADIUS(2),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(mbd) }
                }) {
                    Clay_OnHover(m_cbs[m], st);
                    CLAY_TEXT(c_str(m_lbls[m]), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
            }
        }

        /* 2. Sub-Toolbar (Folder Selector + Edition/Status Badge + Theme Button — matches ZCToolbar) */
        CLAY(CLAY_ID("ZLToolbar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(36) },
                .padding = { 12, 12, 4, 4 },
                .childGap = 8,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg),
            .border = { .width = { .bottom = 1 }, .color = c_col(pal->bar_border) }
        }) {
            CLAY(CLAY_ID("ZLDirInputBox"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) },
                    .padding = { 8, 8, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(pal->workspace_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->card_border) },
                .clip = { .horizontal = true }
            }) {
                CLAY_TEXT(c_str(st->game_root[0] ? st->game_root : "(Select Zuma Deluxe folder...)"), CLAY_TEXT_CONFIG({
                    .fontId = 2, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }

            build_button("BtnBrowseDir", 0, "Browse...", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_folder, st);

            CLAY(CLAY_ID("ZLBadgeStatus"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIT(62), CLAY_SIZING_FIXED(24) },
                    .padding = { 8, 8, 0, 0 },
                    .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(pal->card_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(state_col) }
            }) {
                CLAY_TEXT(c_str(badge_lbl), CLAY_TEXT_CONFIG({
                    .fontId = 3, .fontSize = 11, .textColor = c_col(state_col), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }

            build_button("BtnTheme", 0, dark ? "Light" : "Dark", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_theme, st);
        }

        /* 3. Main Content Wrapper (18px side padding, 10px childGap — exact ZCContent parity) */
        CLAY(CLAY_ID("ZLContent"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .padding = { side_by_side ? 18 : 12, side_by_side ? 18 : 12, 12, 12 },
                .childGap = 10
            }
        }) {
            /* 3a. Header Banner (exact ZCHeader + ZCHdrTitleRow + ZCVerBadge parity) */
            CLAY(CLAY_ID("ZCHeader"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(38) },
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
                            .sizing = { CLAY_SIZING_FIT(44), CLAY_SIZING_FIXED(18) },
                            .padding = { 6, 6, 0, 0 },
                            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                        },
                        .backgroundColor = c_col(pal->ver_badge_bg),
                        .cornerRadius = CLAY_CORNER_RADIUS(4),
                        .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->card_border) }
                    }) {
                        CLAY_TEXT(CLAY_STRING(ZL_VERSION_STR), CLAY_TEXT_CONFIG({
                            .fontId = 3, .fontSize = 12, .textColor = c_col(accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                    }
                }
                CLAY_TEXT(c_str(s_status_badge), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 13, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }

            /* 3b. Conditional Android Storage / Missing Assets / Setup Banner */
            if (!st->has_storage_perm) {
                CLAY(CLAY_ID("ZLPermBar"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                        .padding = { 12, 12, 8, 8 }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(pal->bar_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->text_accent_amber) }
                }) {
                    CLAY(CLAY_ID("ZLPermTxtWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                        CLAY_TEXT(CLAY_STRING("Storage access required: tap Grant Access to enable All Files Access."),
                                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_accent_amber) }));
                    }
                    build_button("BtnGrantPerm", 0, "Grant Access", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_grant_storage, st);
                }
            }

            if (st->report.state == ZL_STATE_MISSING_ASSETS) {
                static char s_miss_msg[300];
                snprintf(s_miss_msg, sizeof(s_miss_msg),
                         "Missing %d required Vanilla file(s), first missing: %s",
                         st->report.missing_count, st->report.missing_files[0]);
                CLAY(CLAY_ID("ZLMissBanner"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 8, 8 }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->text_accent_red) }
                }) {
                    CLAY_TEXT(c_str(s_miss_msg), CLAY_TEXT_CONFIG({
                        .fontId = 1, .fontSize = 12, .textColor = c_col(pal->text_accent_red)
                    }));
                }
            } else if (st->report.state == ZL_STATE_PATCHED_FULL || st->report.state == ZL_STATE_PATCHED_ONLY) {
                CLAY(CLAY_ID("ZLSetupBanner"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 8, 8 }, .childGap = 10, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->text_accent_amber) }
                }) {
                    CLAY(CLAY_ID("ZLSetupTxt"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 2 }
                    }) {
                        CLAY_TEXT(c_str(st->report.state == ZL_STATE_PATCHED_FULL
                            ? "Zuma Compleluxe Full-Game detected in root ./"
                            : "ZuCompleluxe Patch-Only files detected in root ./"),
                            CLAY_TEXT_CONFIG({ .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_accent_amber) }));
                        CLAY_TEXT(CLAY_STRING("Click Setup & Separate to clean ./ to Vanilla and move Mod/Patch into extras/."),
                            CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                    }
                    build_button("BtnSetupSep", 0, "Setup & Separate", pal->btn_bg, pal->btn_hover, pal->text_accent_amber, pal->text_accent_amber, on_click_setup_separate, st);
                }
            }

            /* 3c. Fixed Top Card: Zuma Deluxe Original / Vanilla */
            bool vanilla_sel = (!st->cfg.selected_mod[0] && !st->cfg.selected_patch[0]);
            CLAY(CLAY_ID("ZLVanillaCard"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .padding = { 14, 14, 10, 10 },
                    .childGap = 10,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(vanilla_sel ? pal->card_active_bg : pal->card_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(6),
                .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(vanilla_sel ? pal->text_accent_green : pal->card_border) }
            }) {
                Clay_OnHover(on_click_vanilla_card, st);
                CLAY(CLAY_ID("ZLVanInfo"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 2 }
                }) {
                    CLAY_TEXT(CLAY_STRING("ZUMA DELUXE (ORIGINAL / VANILLA)"), CLAY_TEXT_CONFIG({
                        .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_primary)
                    }));
                    CLAY_TEXT(CLAY_STRING("Authentic untouched retail folder in ./ (select to launch pure Vanilla)"), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                    }));
                }
                if (st->report.state == ZL_STATE_VANILLA) {
                    build_button("BtnQuickZC", 0, "+ Install ZuCompleluxe", pal->btn_bg, pal->btn_hover, accent_blue, accent_blue, on_click_open_zc_modal, st);
                }
            }

            /* 3d. Responsive Dual Scrollable Rectangles: Left = Zuma Mods | Right = Zuma Patches */
            CLAY(CLAY_ID("ZLDualArea"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                    .layoutDirection = side_by_side ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
                    .childGap = 12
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
                        .padding = { 12, 12, 10, 10 },
                        .childGap = 8
                    },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->card_border) }
                }) {
                    CLAY(CLAY_ID("ZLModsHdr"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY(CLAY_ID("ZLModsTitleWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                            CLAY_TEXT(CLAY_STRING("ZUMA MODS (extras/mods/)"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 12, .textColor = c_col(accent_blue)
                            }));
                        }
                        build_button("BtnAddModZip", 0, "+ ZIP", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_install_mod_zip, st);
                        build_button("BtnAddModDir", 0, "+ Folder", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_install_mod_dir, st);
                    }

                    CLAY(CLAY_ID("ZLModsScroll"), {
                        .layout = {
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .layoutDirection = CLAY_TOP_TO_BOTTOM,
                            .childGap = 6
                        },
                        .clip = { .vertical = true, .childOffset = { 0.0f, -st->mods_scroll_y } }
                    }) {
                        bool mod_none = (st->cfg.selected_mod[0] == '\0');
                        CLAY(CLAY_ID("ModNoneRow"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 10, 10, 8, 8 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = c_col(mod_none ? pal->card_active_bg : (Clay_Hovered() ? pal->btn_hover : pal->pane_bg)),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(mod_none ? pal->text_accent_green : pal->card_border) }
                        }) {
                            Clay_OnHover(on_click_mod_none, st);
                            CLAY_TEXT(CLAY_STRING("None (Use Vanilla Assets)"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_primary)
                            }));
                        }

                        for (int i = 0; i < st->catalog.mod_count; ++i) {
                            const ZlExtraItem *it = &st->catalog.mods[i];
                            bool sel = (strcmp(st->cfg.selected_mod, it->name) == 0);
                            s_mod_row_ctx[i].st = st;
                            s_mod_row_ctx[i].index = i;
                            snprintf(s_mod_meta[i], sizeof(s_mod_meta[0]), "%d files%s%s",
                                     it->file_count,
                                     it->has_levels_xml ? " | levels.xml" : "",
                                     it->has_overlay_xml ? " | overlay" : "");

                            CLAY(CLAY_IDI("ModItemRow", (uint32_t)i), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 10, 10, 7, 7 }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                                .backgroundColor = c_col(sel ? pal->card_active_bg : (Clay_Hovered() ? pal->btn_hover : pal->pane_bg)),
                                .cornerRadius = CLAY_CORNER_RADIUS(4),
                                .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(sel ? pal->text_accent_green : pal->card_border) }
                            }) {
                                Clay_OnHover(on_click_mod_item, &s_mod_row_ctx[i]);
                                CLAY(CLAY_IDI("ModItemInfo", (uint32_t)i), {
                                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 2 }
                                }) {
                                    CLAY_TEXT(c_str(it->name), CLAY_TEXT_CONFIG({
                                        .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_primary)
                                    }));
                                    CLAY_TEXT(c_str(s_mod_meta[i]), CLAY_TEXT_CONFIG({
                                        .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                                    }));
                                }
                                build_button("DelMod", (uint32_t)i, "X", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_accent_red, on_click_del_mod, &s_mod_row_ctx[i]);
                            }
                        }
                        st->mods_content_h = (float)(st->catalog.mod_count * 52);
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
                        .padding = { 12, 12, 10, 10 },
                        .childGap = 8
                    },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->card_border) }
                }) {
                    CLAY(CLAY_ID("ZLPatchesHdr"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY(CLAY_ID("ZLPatchesTitleWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                            CLAY_TEXT(CLAY_STRING("ZUMA PATCHES (extras/patch/)"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 12, .textColor = c_col(accent_blue)
                            }));
                        }
                        build_button("BtnAddPatchZC", 0, "+ ZuCompleluxe", pal->btn_bg, pal->btn_hover, accent_blue, accent_blue, on_click_open_zc_modal, st);
                        build_button("BtnAddPatchCustom", 0, "+ Custom", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_install_patch_dir, st);
                    }

                    CLAY(CLAY_ID("ZLPatchesScroll"), {
                        .layout = {
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .layoutDirection = CLAY_TOP_TO_BOTTOM,
                            .childGap = 6
                        },
                        .clip = { .vertical = true, .childOffset = { 0.0f, -st->patches_scroll_y } }
                    }) {
                        bool patch_none = (st->cfg.selected_patch[0] == '\0');
                        CLAY(CLAY_ID("PatchNoneRow"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 10, 10, 8, 8 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = c_col(patch_none ? pal->card_active_bg : (Clay_Hovered() ? pal->btn_hover : pal->pane_bg)),
                            .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(patch_none ? pal->text_accent_green : pal->card_border) }
                        }) {
                            Clay_OnHover(on_click_patch_none, st);
                            CLAY_TEXT(CLAY_STRING("None (Use Vanilla Engine)"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_primary)
                            }));
                        }

                        for (int i = 0; i < st->catalog.patch_count; ++i) {
                            const ZlExtraItem *it = &st->catalog.patches[i];
                            bool sel = (strcmp(st->cfg.selected_patch, it->name) == 0);
                            s_patch_row_ctx[i].st = st;
                            s_patch_row_ctx[i].index = i;
                            snprintf(s_patch_meta[i], sizeof(s_patch_meta[0]), "%d files | %d DLLs%s%s",
                                     it->file_count, it->dll_count,
                                     it->has_exe ? " | " : "", it->has_exe ? it->exe_name : "");

                            CLAY(CLAY_IDI("PatchItemRow", (uint32_t)i), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 10, 10, 7, 7 }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                                .backgroundColor = c_col(sel ? pal->card_active_bg : (Clay_Hovered() ? pal->btn_hover : pal->pane_bg)),
                                .cornerRadius = CLAY_CORNER_RADIUS(4),
                                .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(sel ? pal->text_accent_green : pal->card_border) }
                            }) {
                                Clay_OnHover(on_click_patch_item, &s_patch_row_ctx[i]);
                                CLAY(CLAY_IDI("PatchItemInfo", (uint32_t)i), {
                                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 2 }
                                }) {
                                    CLAY_TEXT(c_str(it->name), CLAY_TEXT_CONFIG({
                                        .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_primary)
                                    }));
                                    CLAY_TEXT(c_str(s_patch_meta[i]), CLAY_TEXT_CONFIG({
                                        .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                                    }));
                                }
                                build_button("DelPatch", (uint32_t)i, "X", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_accent_red, on_click_del_patch, &s_patch_row_ctx[i]);
                            }
                        }
                        st->patches_content_h = (float)(st->catalog.patch_count * 52);
                    }
                }
            }
        }

        /* 4. Bottom Action Footer Bar (bar_bg, top 1px bar_border) */
        snprintf(s_active_summary, sizeof(s_active_summary),
                 "Launch: Mod=%s | Patch=%s",
                 st->cfg.selected_mod[0] ? st->cfg.selected_mod : "Vanilla",
                 st->cfg.selected_patch[0] ? st->cfg.selected_patch : "Vanilla");
        CLAY(CLAY_ID("ZLBottomBar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { side_by_side ? 18 : 12, side_by_side ? 18 : 12, 8, 8 },
                .childGap = 10,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg),
            .border = { .width = { .top = 1 }, .color = c_col(pal->bar_border) }
        }) {
            CLAY(CLAY_ID("ZLStatusCol"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 2 }
            }) {
                CLAY_TEXT(c_str(s_active_summary), CLAY_TEXT_CONFIG({
                    .fontId = 1, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
                CLAY_TEXT(c_str(st->status_line), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }

            build_button("BtnShareUD", 0,
                         st->cfg.share_vanilla_userdata ? "[x] Share Vanilla userdata" : "[ ] Isolated userdata",
                         pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_secondary, on_click_toggle_share_ud, st);

            bool can_launch = (!st->busy && st->report.state != ZL_STATE_INVALID && st->report.state != ZL_STATE_MISSING_ASSETS);
            uint32_t l_bg = can_launch ? accent_blue : pal->btn_bg;
            uint32_t l_hov = can_launch ? pal->text_accent_green : pal->btn_bg;
            uint32_t l_fg = can_launch ? (dark ? 0x121418FFu : 0xFFFFFFFFu) : pal->text_dim;
            build_button("BtnLaunch", 0, st->busy ? "Working..." : "LAUNCH ZUMA",
                         l_bg, l_hov, can_launch ? l_bg : pal->btn_border, l_fg, on_click_launch, st);
        }

        /* 5. Top Menu Dropdown Popups */
        if (st->open_menu > 0 && st->modal == ZL_MODAL_NONE) {
            float menu_x = 6.0f + (float)(st->open_menu - 1) * 46.0f;
            CLAY(CLAY_ID("ZLDropMenu"), {
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_ROOT,
                    .offset = { menu_x, 26.0f },
                    .zIndex = 40
                },
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(210), CLAY_SIZING_FIT(0) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .padding = { 4, 4, 4, 4 },
                    .childGap = 2
                },
                .backgroundColor = c_col(pal->bar_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(pal->card_border) }
            }) {
                if (st->open_menu == 1) {
                    build_menu_dropdown_item("MFDir", 0, "Select Game Folder...", pal, on_click_folder, st);
                    build_menu_dropdown_item("MFZip", 0, "Install Mod (.zip)...", pal, on_click_install_mod_zip, st);
                    build_menu_dropdown_item("MFMod", 0, "Install Mod (Folder)...", pal, on_click_install_mod_dir, st);
                    build_menu_dropdown_item("MFZC", 0, "Install ZuCompleluxe...", pal, on_click_open_zc_modal, st);
                    build_menu_dropdown_item("MFLaunch", 0, "Launch Zuma", pal, on_click_launch, st);
                    build_menu_dropdown_item("MFExit", 0, "Exit", pal, on_click_exit, st);
                } else if (st->open_menu == 2) {
                    build_menu_dropdown_item("MVDark", 0, dark ? "* Dark Theme" : "  Dark Theme", pal, on_click_theme_dark, st);
                    build_menu_dropdown_item("MVLight", 0, !dark ? "* Light Theme" : "  Light Theme", pal, on_click_theme_light, st);
                    build_menu_dropdown_item("MVRef", 0, "Refresh Catalog", pal, on_click_refresh, st);
                } else if (st->open_menu == 3) {
                    build_menu_dropdown_item("MSUD", 0,
                                             st->cfg.share_vanilla_userdata ? "* Share Vanilla userdata" : "  Share Vanilla userdata",
                                             pal, on_click_toggle_share_ud, st);
                    build_menu_dropdown_item("MSPat", 0, "Install Custom Patch (Folder)...", pal, on_click_install_patch_dir, st);
                } else if (st->open_menu == 4) {
                    build_menu_dropdown_item("MHAbt", 0, "About ZuLauncher " ZL_VERSION_STR, pal, on_click_about, st);
                }
            }
        }

        /* 6. Centered Modals */
        if (st->modal != ZL_MODAL_NONE) {
            float mw = win_w * 0.76f;
            if (mw > 540.0f) mw = 540.0f;
            if (mw < 300.0f) mw = win_w - 24.0f;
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
                        .padding = { 16, 16, 14, 14 },
                        .childGap = 10
                    },
                    .backgroundColor = c_col(pal->card_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(6),
                    .border = { .width = { 1, 1, 1, 1, 0 }, .color = c_col(accent_blue) }
                }) {
                    if (st->modal == ZL_MODAL_NEARBY_ZUMA) {
                        CLAY_TEXT(CLAY_STRING("Zuma Deluxe Found in Adjacent Folder"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY_TEXT(CLAY_STRING("Selected folder was invalid. Did you mean one of these valid Zuma folders?"), CLAY_TEXT_CONFIG({
                            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                        }));
                        for (int i = 0; i < st->nearby_count && i < 5; ++i) {
                            s_mod_row_ctx[i].st = st;
                            s_mod_row_ctx[i].index = i;
                            build_button("NearCand", (uint32_t)i, st->nearby_cands[i].path,
                                         pal->btn_bg, pal->btn_hover, pal->btn_border, accent_blue, on_click_confirm_nearby, &s_mod_row_ctx[i]);
                        }
                        build_button("NearCancel", 0, "Cancel", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_secondary, on_click_close_modal, st);
                    } else if (st->modal == ZL_MODAL_MOD_CONFIRM) {
                        CLAY_TEXT(CLAY_STRING("Confirm Mod / Patch Installation"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY_TEXT(c_str(st->mod_probe.outcome == ZL_PROBE_DIRECT_VALID
                            ? "Valid package structure found directly at selected root."
                            : "Root did not match directly; found valid candidate(s) 1 level up/down. Confirm target:"),
                            CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
                        if (st->mod_probe.outcome == ZL_PROBE_NEEDS_CONFIRM) {
                            for (int i = 0; i < st->mod_probe.cand_count && i < 5; ++i) {
                                s_patch_row_ctx[i].st = st;
                                s_patch_row_ctx[i].index = i;
                                bool sel = (st->mod_cand_idx == i);
                                build_button("ModCandBtn", (uint32_t)i, st->mod_probe.cands[i].display_name,
                                             sel ? pal->card_active_bg : pal->btn_bg, pal->btn_hover,
                                             sel ? pal->text_accent_green : pal->btn_border,
                                             pal->text_primary, on_click_mod_cand, &s_patch_row_ctx[i]);
                            }
                        }
                        build_button("BtnKindToggle", 0,
                                     st->mod_kind_override == ZL_PKG_MOD ? "Target: extras/mods/ (Click to switch)" : "Target: extras/patch/ (Click to switch)",
                                     pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_accent_amber, on_click_mod_kind_toggle, st);
                        CLAY(CLAY_ID("ModConfirmActions"), { .layout = { .childGap = 8 } }) {
                            build_button("BtnModInstallOk", 0, "Install into extras/", pal->btn_bg, pal->btn_hover, pal->text_accent_green, pal->text_accent_green, on_click_mod_confirm_install, st);
                            build_button("BtnModCancel", 0, "Cancel", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_secondary, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_ZC_INSTALL) {
                        CLAY_TEXT(CLAY_STRING("Install ZuCompleluxe / Zuma Compleluxe"), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY_TEXT(CLAY_STRING("Patches isolated Vanilla staging and separates results cleanly into extras/patch/ & extras/mods/."), CLAY_TEXT_CONFIG({
                            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                        }));
                        build_button("BtnZcFullBoth", 0,
                                     (st->zc_opts.full_game && !st->zc_opts.is_lite) ? "[*] Full-Game (Zuma Compleluxe + ZuCompleluxe)" : "[ ] Full-Game (Zuma Compleluxe + ZuCompleluxe)",
                                     pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_zc_mode_full, st);
                        build_button("BtnZcPatchFull", 0,
                                     (!st->zc_opts.full_game && !st->zc_opts.is_lite) ? "[*] Patch-Only (ZuCompleluxe Full Patch)" : "[ ] Patch-Only (ZuCompleluxe Full Patch)",
                                     pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_zc_mode_patch_full, st);
                        build_button("BtnZcPatchLite", 0,
                                     st->zc_opts.is_lite ? "[*] Patch-Only (ZuCompleluxe Lite)" : "[ ] Patch-Only (ZuCompleluxe Lite)",
                                     pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_zc_mode_lite, st);
                        snprintf(s_res_lbl, sizeof(s_res_lbl), "Target Resolution: %dx%d (Click to cycle)", st->zc_opts.target_w, st->zc_opts.target_h);
                        build_button("BtnZcRes", 0, s_res_lbl, pal->btn_bg, pal->btn_hover, pal->btn_border, accent_blue, on_click_zc_res_cycle, st);
                        CLAY(CLAY_ID("ZcSrcRow"), { .layout = { .childGap = 8 } }) {
                            build_button("BtnZcSrcNet", 0, !st->zc_opts.from_local_file ? "[*] Online Latest" : "[ ] Online Latest",
                                         pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_zc_src_online, st);
                            build_button("BtnZcSrcLoc", 0, st->zc_opts.from_local_file ? "[*] Local File..." : "[ ] Local File...",
                                         pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_zc_src_local, st);
                        }
                        CLAY(CLAY_ID("ZcGoRow"), { .layout = { .childGap = 8 } }) {
                            build_button("BtnZcStart", 0, "Install Now", pal->btn_bg, pal->btn_hover, pal->text_accent_green, pal->text_accent_green, on_click_zc_start, st);
                            build_button("BtnZcClose", 0, "Cancel", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_secondary, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_PROGRESS) {
                        CLAY_TEXT(c_str(st->busy_title[0] ? st->busy_title : "Working..."), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_amber)
                        }));
                        for (int i = 0; i < st->log_count; ++i) {
                            CLAY_TEXT(c_str(st->logs[i]), CLAY_TEXT_CONFIG({
                                .fontId = 2, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                            }));
                        }
                        if (!st->busy) {
                            build_button("BtnProgDone", 0, "Done", pal->btn_bg, pal->btn_hover, pal->text_accent_green, pal->text_accent_green, on_click_close_modal, st);
                        }
                    } else if (st->modal == ZL_MODAL_ABOUT) {
                        CLAY_TEXT(CLAY_STRING("ZuLauncher " ZL_VERSION_STR), CLAY_TEXT_CONFIG({
                            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_primary)
                        }));
                        CLAY_TEXT(CLAY_STRING("Non-destructive Multi-Edition ModLoader & Patch Manager for Zuma Deluxe."), CLAY_TEXT_CONFIG({
                            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                        }));
                        CLAY_TEXT(CLAY_STRING("Keeps ./ pure retail Vanilla while organizing Mods (extras/mods/), Patches (extras/patch/), and per-slot saves (extras/userdata/)."), CLAY_TEXT_CONFIG({
                            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                        }));
                        build_button("BtnAboutOk", 0, "Close", pal->btn_bg, pal->btn_hover, pal->btn_border, pal->text_primary, on_click_close_modal, st);
                    }
                }
            }
        }
    }
}
