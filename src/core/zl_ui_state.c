#define _POSIX_C_SOURCE 200809L
#include "zl_ui_state.h"
#include "zl_version.h"

#include "../../third_party/clay/clay.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void clamp_scroll(ZlUiState *st);

/* Exact ZuCompleluxe / ZuPather RGB Dark & Light Palettes (R, G, B, A packed RGBA32) */
static const ZlThemePalette s_dark = {
    .workspace_bg      = 0x1C1F25FFu, /* RGB(28, 31, 37) */
    .card_bg           = 0x1C2028FFu, /* RGB(28, 32, 40) */
    .card_active_bg    = 0x1B2E26FFu,
    .card_border       = 0x373E4BFFu, /* RGB(55, 62, 75) */
    .bar_bg            = 0x16181CFFu, /* RGB(22, 24, 28) */
    .bar_border        = 0x2C3038FFu, /* RGB(44, 48, 56) */
    .pane_bg           = 0x121419FFu, /* inset RGB(18, 20, 25) */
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
    .pane_bg           = 0xF4F6FAFFu, /* inset RGB(244, 246, 250) */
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

#ifdef ZL_MOBILE_UI
#define ZL_UI_MENU_BAR_H    34.0f
#define ZL_UI_MENU_BTN_H    26.0f
#define ZL_UI_MENU_ITEM_H   34.0f
#define ZL_UI_MENU_POPUP_W  264.0f
#define ZL_UI_TOOLBAR_H     42.0f
#define ZL_UI_TB_BTN_H      32.0f
#define ZL_UI_ACT_BTN_H     30.0f
#define ZL_UI_FOOTER_BTN_H  38.0f
#define ZL_UI_ITEM_ROW_H    28.0f
#define ZL_UI_MODAL_BTN_H   34.0f
#else
#define ZL_UI_MENU_BAR_H    22.0f
#define ZL_UI_MENU_BTN_H    20.0f
#define ZL_UI_MENU_ITEM_H   22.0f
#define ZL_UI_MENU_POPUP_W  244.0f
#define ZL_UI_TOOLBAR_H     40.0f
#define ZL_UI_TB_BTN_H      26.0f
#define ZL_UI_ACT_BTN_H     24.0f
#define ZL_UI_FOOTER_BTN_H  28.0f
#define ZL_UI_ITEM_ROW_H    22.0f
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

static const char *const s_safeguard_names[ZL_SAFEGUARD_COUNT] = {
    "1. Remove Mod / Patch / Tool Confirmation",
    "2. Separate / Clean Root Directory Confirmation",
    "3. Launch Mod Without Patch Warning",
    "4. Share Vanilla Saves Warning",
    "5. Completion & Warning Sound Alerts"
};

const ZlThemePalette *zl_ui_palette(int theme) {
    return theme == ZL_THEME_LIGHT ? &s_light : &s_dark;
}

void zl_ui_set_system_dark(ZlUiState *st, bool is_dark) {
    if (!st) return;
    st->system_dark = is_dark;
}

bool zl_ui_is_dark(const ZlUiState *st) {
    if (!st) return true;
    if (st->cfg.theme == ZL_THEME_SYSTEM) return st->system_dark;
    return st->cfg.theme != ZL_THEME_LIGHT;
}

const ZlThemePalette *zl_ui_palette_for(const ZlUiState *st) {
    return zl_ui_is_dark(st) ? &s_dark : &s_light;
}

bool zl_ui_safeguard_is_muted(const ZlUiState *st, int safe_id) {
    if (!st || safe_id < 0 || safe_id >= ZL_SAFEGUARD_COUNT) return false;
    return st->warn_session[safe_id] || st->cfg.warn_perm[safe_id];
}

static void apply_safeguard_mute(ZlUiState *st, int safe_id, bool mute_session, bool mute_perm) {
    if (!st || safe_id < 0 || safe_id >= ZL_SAFEGUARD_COUNT) return;
    if (mute_perm) {
        st->cfg.warn_perm[safe_id] = true;
        st->warn_session[safe_id] = true;
        zl_config_save(st->game_root, &st->cfg);
    } else if (mute_session) {
        st->warn_session[safe_id] = true;
    }
}

static void open_safeguard_modal(
    ZlUiState *st,
    int safe_id,
    int flow,
    bool is_danger,
    const char *title,
    const char *header,
    const char *path_box,
    const char *body,
    const char *ok_lbl,
    const char *cancel_lbl,
    float ok_w
) {
    if (!st) return;
    st->open_menu = 0;
    st->show_view_theme_sub = false;
    st->show_help_autoupd_sub = false;
    st->open_zc_combo = 0;
    st->open_pref_combo = 0;
    st->safe_id = safe_id;
    st->safe_flow = flow;
    st->safe_is_danger = is_danger;
    snprintf(st->safe_title, sizeof(st->safe_title), "%s", title ? title : "Notice");
    snprintf(st->safe_header, sizeof(st->safe_header), "%s", header ? header : "");
    snprintf(st->safe_path_box, sizeof(st->safe_path_box), "%s", path_box ? path_box : "");
    snprintf(st->safe_body, sizeof(st->safe_body), "%s", body ? body : "");
    snprintf(st->safe_ok_lbl, sizeof(st->safe_ok_lbl), "%s", (ok_lbl && ok_lbl[0]) ? ok_lbl : "Continue");
    snprintf(st->safe_cancel_lbl, sizeof(st->safe_cancel_lbl), "%s", (cancel_lbl && cancel_lbl[0]) ? cancel_lbl : "Cancel");
    st->safe_ok_w = (ok_w > 0.0f) ? ok_w : 108.0f;
    st->safe_chk_session = false;
    st->safe_chk_perm = false;
    if (!zl_ui_safeguard_is_muted(st, ZL_SAFE_SOUND_ALERTS)) {
        st->pending_beep = true;
        st->pending_beep_warn = true;
    }
    st->modal = ZL_MODAL_SAFEGUARD;
}

static void execute_setup_separate(ZlUiState *st) {
    if (!st || !can_separate_root(st)) return;
    st->open_menu = 0;
    st->modal = ZL_MODAL_NONE;
    snprintf(st->busy_title, sizeof(st->busy_title),
             st->report.state == ZL_STATE_RESIDUAL_DIRTY ? "Cleaning Residual Files..." : "Separating ZuCompleluxe into extras/...");
    zl_ui_push_log(st, st->report.state == ZL_STATE_RESIDUAL_DIRTY
                           ? "[START] Cleaning residual files in root ./..."
                           : "[START] Separating ZuCompleluxe into extras/...");
    st->pending_action = ZL_ACTION_SETUP_SEPARATE;
}

static void execute_pending_delete(ZlUiState *st) {
    if (!st || st->busy || !st->del_confirm_name[0]) return;
    int kind = st->del_confirm_kind;
    char nm[128];
    snprintf(nm, sizeof(nm), "%s", st->del_confirm_name);
    st->del_confirm_name[0] = '\0';
    if (kind == 2) {
        char target[ZL_PATH_MAX];
        zl_path_join(target, sizeof(target), st->game_root, ZL_TOOLS_ZUPATHER_REL);
        if (zl_dir_exists(target) && zl_rm_tree(target)) {
            zl_ui_push_log(st, "[DELETE] Removed ZuPather from extras/tools/ZuPather.");
            zl_ui_refresh(st);
        } else {
            zl_ui_push_log(st, "[WARN] Failed to remove ZuPather from extras/tools/ZuPather.");
        }
    } else {
        bool is_patch = (kind == 1);
        if (zl_extras_delete_item(st->game_root, is_patch, nm)) {
            char msg[256];
            snprintf(msg, sizeof(msg), "[DELETE] Removed %s '%s' from extras/%s/.",
                     is_patch ? "patch" : "mod", nm, is_patch ? "patch" : "mods");
            zl_ui_push_log(st, msg);
            zl_ui_refresh(st);
            zl_config_save(st->game_root, &st->cfg);
        } else {
            zl_ui_push_log(st, "[WARN] Failed to remove item from extras/.");
        }
    }
}

void zl_ui_push_log(ZlUiState *st, const char *line) {
    if (!st || !line) return;
    snprintf(st->status_line, sizeof(st->status_line), "%s", line);
    if (st->log_count >= ZL_MAX_LOG_LINES) {
        memmove(st->logs[0], st->logs[1], sizeof(st->logs[0]) * (ZL_MAX_LOG_LINES - 1));
        st->log_count = ZL_MAX_LOG_LINES - 1;
    }
    snprintf(st->logs[st->log_count++], sizeof(st->logs[0]), "%s", line);
    if (st->cfg.auto_scroll_console) {
        st->scroll_console_to_bottom = true;
        float max_cs = st->console_content_h - st->console_view_h;
        if (max_cs > 0.0f) st->console_scroll_y = max_cs;
    }
}

void zl_ui_format_all_logs(const ZlUiState *st, char *out_buf, size_t cap) {
    if (!out_buf || cap == 0) return;
    out_buf[0] = '\0';
    if (!st) return;
    size_t pos = 0;
    for (int i = 0; i < st->log_count && pos + 2 < cap; ++i) {
        int wr = snprintf(out_buf + pos, cap - pos, "%s%s", (i > 0) ? "\n" : "", st->logs[i]);
        if (wr <= 0) break;
        if ((size_t)wr >= cap - pos) { pos = cap - 1; break; }
        pos += (size_t)wr;
    }
}

static bool str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        size_t k = 0;
        while (k < nlen && p[k]) {
            char a = p[k], b = needle[k];
            if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
            if (b >= 'A' && b <= 'Z') b = (char)(b + ('a' - 'A'));
            if (a != b) break;
            k++;
        }
        if (k == nlen) return true;
    }
    return false;
}

static bool is_compleluxe_mod_name(const char *name) {
    return str_icontains(name, "compleluxe");
}

static bool is_compleluxe_patch_name(const char *name) {
    return str_icontains(name, "compleluxe");
}

static bool is_zuluxer_mod_name(const char *name) {
    return str_icontains(name, "luxor") || str_icontains(name, "zuluxer");
}

static bool is_zuluxer_patch_name(const char *name) {
    return str_icontains(name, "zuluxer") || str_icontains(name, "luxor");
}

static const char *find_compleluxe_patch_name(const ZlUiState *st) {
    if (!st) return NULL;
    if (st->cfg.selected_patch[0] && is_compleluxe_patch_name(st->cfg.selected_patch)) {
        for (int i = 0; i < st->catalog.patch_count; ++i) {
            if (strcmp(st->catalog.patches[i].name, st->cfg.selected_patch) == 0) {
                return st->catalog.patches[i].name;
            }
        }
    }
    for (int i = 0; i < st->catalog.patch_count; ++i) {
        if (strcmp(st->catalog.patches[i].name, "ZuCompleluxe") == 0) return st->catalog.patches[i].name;
    }
    for (int i = 0; i < st->catalog.patch_count; ++i) {
        if (strcmp(st->catalog.patches[i].name, "ZuCompleluxe-lite") == 0) return st->catalog.patches[i].name;
    }
    for (int i = 0; i < st->catalog.patch_count; ++i) {
        if (is_compleluxe_patch_name(st->catalog.patches[i].name)) return st->catalog.patches[i].name;
    }
    return NULL;
}

static const char *find_zuluxer_patch_name(const ZlUiState *st) {
    if (!st) return NULL;
    if (st->cfg.selected_patch[0] && is_zuluxer_patch_name(st->cfg.selected_patch)) {
        for (int i = 0; i < st->catalog.patch_count; ++i) {
            if (strcmp(st->catalog.patches[i].name, st->cfg.selected_patch) == 0) {
                return st->catalog.patches[i].name;
            }
        }
    }
    for (int i = 0; i < st->catalog.patch_count; ++i) {
        if (zl_stricmp(st->catalog.patches[i].name, "ZuLuxer") == 0) return st->catalog.patches[i].name;
    }
    for (int i = 0; i < st->catalog.patch_count; ++i) {
        if (is_zuluxer_patch_name(st->catalog.patches[i].name)) return st->catalog.patches[i].name;
    }
    return NULL;
}

static bool patch_matches_selected_mod_lock(const ZlUiState *st, const char *patch_name) {
    if (!st || !st->cfg.selected_mod[0] || !patch_name || !patch_name[0]) return false;
    if (is_compleluxe_mod_name(st->cfg.selected_mod)) return is_compleluxe_patch_name(patch_name);
    if (is_zuluxer_mod_name(st->cfg.selected_mod)) return is_zuluxer_patch_name(patch_name);
    return false;
}

static const char *required_patch_label_for_mod(const ZlUiState *st) {
    if (!st || !st->cfg.selected_mod[0]) return "required patch";
    if (is_zuluxer_mod_name(st->cfg.selected_mod)) return "ZuLuxer";
    return "ZuCompleluxe";
}

static bool is_patch_locked_by_mod(const ZlUiState *st) {
    if (!st || !st->cfg.selected_mod[0]) return false;
    if (is_compleluxe_mod_name(st->cfg.selected_mod) && find_compleluxe_patch_name(st) != NULL) return true;
    if (is_zuluxer_mod_name(st->cfg.selected_mod) && find_zuluxer_patch_name(st) != NULL) return true;
    return false;
}

static bool has_any_compleluxe_installed(const ZlUiState *st) {
    if (!st) return false;
    for (int i = 0; i < st->catalog.mod_count; ++i) {
        if (is_compleluxe_mod_name(st->catalog.mods[i].name)) return true;
    }
    for (int i = 0; i < st->catalog.patch_count; ++i) {
        if (is_compleluxe_patch_name(st->catalog.patches[i].name)) return true;
    }
    return false;
}

static void sync_mods_mode_from_selection(ZlUiState *st) {
    if (!st) return;
    st->mods_mode = (st->cfg.selected_mod[0] != '\0' || st->cfg.selected_patch[0] != '\0');
}

void zl_ui_refresh(ZlUiState *st) {
    if (!st) return;
    zl_validate_zuma_dir(st->game_root, &st->report);
    zl_extras_scan(st->game_root, &st->catalog);
    zl_refresh_local_zupather(st->game_root, &st->zupather);
    if (!st->featured.online_loaded) {
        zl_featured_init_defaults(&st->featured);
        zl_featured_load_local(st->game_root, &st->featured);
    }
    zl_featured_refresh_installed(st->game_root, &st->catalog, &st->featured);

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
    if (st->cfg.selected_mod[0] && is_compleluxe_mod_name(st->cfg.selected_mod)) {
        if (!st->cfg.selected_patch[0] || !is_compleluxe_patch_name(st->cfg.selected_patch)) {
            const char *req_p = find_compleluxe_patch_name(st);
            if (req_p) {
                snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", req_p);
            }
        }
    } else if (st->cfg.selected_mod[0] && is_zuluxer_mod_name(st->cfg.selected_mod)) {
        if (!st->cfg.selected_patch[0] || !is_zuluxer_patch_name(st->cfg.selected_patch)) {
            const char *req_p = find_zuluxer_patch_name(st);
            if (req_p) {
                snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", req_p);
            }
        }
    }
    sync_mods_mode_from_selection(st);

    /* Keep installed ZuCompleluxe update metadata in sync after install/update/remove */
    bool zc_present = false, zc_lite = false, zc_fg = true, zc_off_sph = true;
    int zc_w = 1200, zc_h = 675;
    char zc_tag[64] = { 0 };
    zl_zc_read_installed_meta(st->game_root, &zc_present, &zc_lite, zc_tag, sizeof(zc_tag),
                              &zc_fg, &zc_w, &zc_h, &zc_off_sph);
    st->updates.installed_zc_valid = zc_present;
    st->updates.installed_zc_is_lite = zc_lite;
    st->updates.installed_zc_full_game = zc_fg;
    st->updates.installed_zc_w = zc_w;
    st->updates.installed_zc_h = zc_h;
    st->updates.installed_zc_official_spheres = zc_off_sph;
    snprintf(st->updates.installed_zc_tag, sizeof(st->updates.installed_zc_tag), "%s", zc_tag);
    if (st->updates.checked && st->updates.compleluxe.has_release) {
        st->updates.compleluxe.update_available =
            (!zc_present || !zc_tag[0] || zl_compare_semver(st->updates.compleluxe.tag, zc_tag) > 0);
    }
}

void zl_ui_set_game_dir(ZlUiState *st, const char *dir_path) {
    if (!st || !dir_path || !dir_path[0]) return;
    snprintf(st->game_root, sizeof(st->game_root), "%s", dir_path);
    zl_config_load(st->game_root, &st->cfg);
    if (!st->cfg.remember_selections) {
        st->cfg.selected_mod[0] = '\0';
        st->cfg.selected_patch[0] = '\0';
        st->mods_mode = false;
    }
    zl_ui_refresh(st);

    if (st->report.state == ZL_STATE_INVALID) {
        st->nearby_count = zl_probe_nearby_zuma_dirs(st->game_root, st->nearby_cands, ZL_MAX_NEARBY_CANDS);
        if (st->nearby_count > 0) {
            st->nearby_selected = 0;
            st->modal = ZL_MODAL_NEARBY_ZUMA;
            zl_ui_push_log(st, "[INFO] Folder does not contain Zuma.exe directly; nearby Zuma folder found.");
        } else {
            zl_ui_push_log(st, "[WARN] Selected folder is not a valid Zuma Deluxe directory.");
        }
    } else if (st->report.state == ZL_STATE_PATCHED_FULL) {
        if (st->report.is_zuluxer) {
            zl_ui_push_log(st, "[INFO] Zuma Luxor Enhanced (ZuLuxer) root detected. Click 'Separate into extras/' to clean ./ back to Vanilla.");
        } else {
            zl_ui_push_log(st, "[INFO] Zuma Compleluxe root detected. Click 'Separate into extras/' to clean ./ back to Vanilla.");
        }
    } else if (st->report.state == ZL_STATE_PATCHED_ONLY) {
        if (st->report.is_zuluxer) {
            zl_ui_push_log(st, "[INFO] ZuLuxer patch-only root detected. Click 'Separate into extras/' to isolate.");
        } else {
            zl_ui_push_log(st, "[INFO] ZuCompleluxe patch-only root detected. Click 'Separate into extras/' to isolate.");
        }
    } else if (st->report.state == ZL_STATE_RESIDUAL_DIRTY) {
        zl_ui_push_log(st, st->report.is_zuluxer
            ? "[WARN] Residual ZuLuxer files found in ./. Click 'Clean Residual' to tidy root."
            : "[WARN] Residual Compleluxe files found in ./. Click 'Clean Residual' to tidy root.");
    } else if (st->report.state == ZL_STATE_MISSING_ASSETS) {
        char msg[256];
        snprintf(msg, sizeof(msg), "[WARN] Missing %d required vanilla Zuma asset(s): %s",
                 st->report.missing_count, st->report.missing_files[0]);
        zl_ui_push_log(st, msg);
    } else {
        char msg[256];
        snprintf(msg, sizeof(msg), "[READY] %s | %d Mod(s), %d Patch(es) in extras/.",
                 st->report.edition_name, st->catalog.mod_count, st->catalog.patch_count);
        zl_ui_push_log(st, msg);
    }
}

static void refresh_auth_labels(ZlUiState *st) {
    if (!st) return;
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
    st->system_dark = true;
    st->zc_opts.full_game = true;
    st->zc_opts.is_lite = false;
    st->zc_opts.from_local_file = false;
    st->zc_opts.official_spheres = true;
    st->zc_opts.target_w = 1200;
    st->zc_opts.target_h = 675;
    st->zc_res_preset = 1;
    st->console_view_h = 180.0f;
    st->console_view_w = 560.0f;
    zl_featured_init_defaults(&st->featured);
    zl_repo_auth_init(&st->auth, NULL);
    refresh_auth_labels(st);
    zl_ui_push_log(st, "[READY] ZuLauncher " ZL_VERSION_STR " initialized.");
    if (initial_dir && initial_dir[0]) {
        zl_ui_set_game_dir(st, initial_dir);
    } else {
        zl_ui_push_log(st, "Select your Zuma Deluxe folder to begin.");
    }
}

static void sync_prefs_draft(ZlUiState *st) {
    if (!st) return;
    st->pref_draft_theme = (st->cfg.theme >= 0 && st->cfg.theme <= 2) ? st->cfg.theme : ZL_THEME_SYSTEM;
    st->pref_draft_upd = (st->cfg.auto_update_mode >= 0 && st->cfg.auto_update_mode <= 2) ? st->cfg.auto_update_mode : 1;
    st->pref_draft_remember = st->cfg.remember_selections;
    st->pref_draft_autoscroll = st->cfg.auto_scroll_console;
    st->pref_draft_min_launch = st->cfg.minimize_on_launch;
    st->pref_draft_share_saves = st->cfg.share_vanilla_userdata;
    st->pref_draft_use_ztl = st->cfg.use_zumatest_log;
    for (int i = 0; i < ZL_SAFEGUARD_COUNT; ++i) {
        st->pref_draft_warn_sess[i] = st->warn_session[i];
        st->pref_draft_warn_perm[i] = st->cfg.warn_perm[i];
    }
    st->pref_sel_safeguard = 0;
    st->open_pref_combo = 0;
}

void zl_ui_open_auth_modal(ZlUiState *st, int prov, ZlModalKind return_modal) {
    if (!st) return;
    st->open_menu = 0;
    st->show_view_theme_sub = false;
    st->show_help_autoupd_sub = false;
    st->open_zc_combo = 0;
    st->open_pref_combo = 0;
    st->pending_prov = (prov == ZL_PROV_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
    st->auth_return_modal = return_modal;
    st->repo_token_input[0] = '\0';
    refresh_auth_labels(st);
    st->modal = (st->pending_prov == ZL_PROV_GITLAB) ? ZL_MODAL_GITLAB : ZL_MODAL_GITHUB;
}

void zl_ui_open_updates_modal(ZlUiState *st, bool trigger_check) {
    if (!st) return;
    st->open_menu = 0;
    st->show_view_theme_sub = false;
    st->show_help_autoupd_sub = false;
    st->modal = ZL_MODAL_UPDATES;
    if (trigger_check && !st->updates.checking) {
        st->updates.checking = true;
        st->pending_action = ZL_ACTION_CHECK_UPDATES;
    }
}

void zl_ui_open_zupather_modal(ZlUiState *st, bool trigger_check) {
    if (!st) return;
    st->open_menu = 0;
    st->show_view_theme_sub = false;
    st->show_help_autoupd_sub = false;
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
    if (st->modal == ZL_MODAL_RENAME_ITEM) {
        size_t cur = strlen(st->rename_input);
        for (size_t i = 0; utf8_text[i] && cur + 1 < sizeof(st->rename_input); ++i) {
            unsigned char c = (unsigned char)utf8_text[i];
            if (c >= 0x20 && c <= 0x7E &&
                c != '/' && c != '\\' && c != ':' && c != '*' && c != '?' &&
                c != '"' && c != '<' && c != '>' && c != '|') {
                st->rename_input[cur++] = (char)c;
                st->rename_error[0] = '\0';
            }
        }
        st->rename_input[cur] = '\0';
        return;
    }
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

static void sync_local_pkg_autodetect(ZlUiState *st) {
    if (!st || st->zc_opts.local_pkg_path[0]) return;
    char cand[ZL_PATH_MAX];
    const char *dir = st->game_root;
    char parent[ZL_PATH_MAX];
    zl_path_dirname(dir, parent, sizeof(parent));

    if (st->zc_opts.is_lite) {
        static const char *const lite_cands[] = { "ZuCompleluxe-lite.exe", "ZuCompleluxe-lite.apk" };
        for (size_t i = 0; i < 2; ++i) {
            zl_path_join(cand, sizeof(cand), dir, lite_cands[i]);
            if (zl_file_exists(cand)) { snprintf(st->zc_opts.local_pkg_path, sizeof(st->zc_opts.local_pkg_path), "%s", cand); return; }
            if (parent[0]) {
                zl_path_join(cand, sizeof(cand), parent, lite_cands[i]);
                if (zl_file_exists(cand)) { snprintf(st->zc_opts.local_pkg_path, sizeof(st->zc_opts.local_pkg_path), "%s", cand); return; }
            }
        }
    } else {
        static const char *const full_cands[] = { "ZuCompleluxe.exe", "ZuCompleluxe-v0.9-windows-x86-32bit.zip", "ZuCompleluxe.apk" };
        for (size_t i = 0; i < 3; ++i) {
            zl_path_join(cand, sizeof(cand), dir, full_cands[i]);
            if (zl_file_exists(cand)) { snprintf(st->zc_opts.local_pkg_path, sizeof(st->zc_opts.local_pkg_path), "%s", cand); return; }
            if (parent[0]) {
                zl_path_join(cand, sizeof(cand), parent, full_cands[i]);
                if (zl_file_exists(cand)) { snprintf(st->zc_opts.local_pkg_path, sizeof(st->zc_opts.local_pkg_path), "%s", cand); return; }
            }
        }
    }
}

static void execute_pending_rename(ZlUiState *st) {
    if (!st || st->busy) return;
    char trimmed[128];
    const char *s = st->rename_input;
    while (*s == ' ' || *s == '\t') s++;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) len--;
    if (len == 0) {
        snprintf(st->rename_error, sizeof(st->rename_error), "Name cannot be empty.");
        return;
    }
    if (len >= sizeof(trimmed)) len = sizeof(trimmed) - 1;
    memcpy(trimmed, s, len);
    trimmed[len] = '\0';

    if (strcmp(trimmed, st->rename_old_name) == 0) {
        st->rename_error[0] = '\0';
        st->modal = ZL_MODAL_NONE;
        return;
    }

    char err[160];
    if (!zl_extras_rename_item(st->game_root, st->rename_kind == 1, st->rename_old_name, trimmed, err, sizeof(err))) {
        snprintf(st->rename_error, sizeof(st->rename_error), "%s", err[0] ? err : "Failed to rename item.");
        return;
    }

    if (st->rename_kind == 0 && strcmp(st->cfg.selected_mod, st->rename_old_name) == 0) {
        snprintf(st->cfg.selected_mod, sizeof(st->cfg.selected_mod), "%s", trimmed);
    } else if (st->rename_kind == 1 && strcmp(st->cfg.selected_patch, st->rename_old_name) == 0) {
        snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", trimmed);
    }

    char msg[320];
    snprintf(msg, sizeof(msg), "[RENAME] Renamed %s '%s' -> '%s'.",
             st->rename_kind == 1 ? "patch" : "mod", st->rename_old_name, trimmed);
    st->rename_error[0] = '\0';
    st->modal = ZL_MODAL_NONE;
    zl_ui_refresh(st);
    zl_config_save(st->game_root, &st->cfg);
    zl_ui_push_log(st, msg);
}

void zl_ui_on_key(ZlUiState *st, int key_code, bool ctrl_down) {
    if (!st) return;
    if (st->modal == ZL_MODAL_RENAME_ITEM) {
        if (key_code == 8) { /* Backspace */
            size_t len = strlen(st->rename_input);
            if (len > 0) {
                st->rename_input[len - 1] = '\0';
                st->rename_error[0] = '\0';
            }
            return;
        }
        if (key_code == 13) { /* Enter */
            execute_pending_rename(st);
            return;
        }
        if (key_code == 27) { /* Escape */
            st->rename_error[0] = '\0';
            st->modal = ZL_MODAL_NONE;
            return;
        }
        return;
    }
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

    if (key_code == 27) { /* Escape closes menus/dropdowns/modals */
        if (st->ctx_menu_kind != 0) { st->ctx_menu_kind = 0; return; }
        if (st->open_pref_combo != 0) { st->open_pref_combo = 0; return; }
        if (st->open_zc_combo != 0) { st->open_zc_combo = 0; return; }
        if (st->open_menu != 0) {
            st->open_menu = 0;
            st->show_view_theme_sub = false;
            st->show_help_autoupd_sub = false;
            return;
        }
        if (st->modal != ZL_MODAL_NONE && !st->busy) { st->modal = ZL_MODAL_NONE; return; }
        return;
    }
    if (ctrl_down && (key_code == 'H' || key_code == 'h') && st->modal == ZL_MODAL_SHORTCUTS) {
        st->modal = ZL_MODAL_NONE;
        return;
    }
    if (st->modal == ZL_MODAL_NONE && st->open_menu == 0) {
        if (key_code == ZL_KEY_LEFT) {
            st->console_scroll_x -= 48.0f;
            clamp_scroll(st);
            return;
        }
        if (key_code == ZL_KEY_RIGHT) {
            st->console_scroll_x += 48.0f;
            clamp_scroll(st);
            return;
        }
        if (key_code == ZL_KEY_HOME) {
            st->console_scroll_x = 0.0f;
            clamp_scroll(st);
            return;
        }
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
        case 'S': case 's':
            if (can_separate_root(st)) {
                if (zl_ui_safeguard_is_muted(st, ZL_SAFE_SEPARATE_ROOT)) {
                    execute_setup_separate(st);
                } else {
                    open_safeguard_modal(
                        st, ZL_SAFE_SEPARATE_ROOT, 2, false,
                        st->report.state == ZL_STATE_RESIDUAL_DIRTY ? "Clean Residual Files" : "Separate into extras/",
                        st->report.state == ZL_STATE_RESIDUAL_DIRTY ? "Clean residual files from root ./?" : "Isolate patched files into extras/?",
                        st->game_root,
                        "Non-vanilla files in ./ will be moved cleanly into extras/ so the retail Zuma Deluxe root remains untouched.",
                        "Continue", "Cancel", 104.0f
                    );
                }
            }
            break;
        case 'I': case 'i':
            if (can_install_to_extras(st)) {
                st->open_menu = 0;
                st->open_zc_combo = 0;
                sync_local_pkg_autodetect(st);
                st->modal = ZL_MODAL_ZC_INSTALL;
            }
            break;
        case 'M': case 'm': if (can_install_to_extras(st)) { st->open_menu = 0; st->modal = ZL_MODAL_MOD_SOURCE; } break;
        case 'L': case 'l':
            if (can_launch_game(st)) {
                st->open_menu = 0;
                if (st->mods_mode && st->cfg.selected_mod[0] && !st->cfg.selected_patch[0] &&
                    !zl_ui_safeguard_is_muted(st, ZL_SAFE_MOD_WITHOUT_PATCH)) {
                    open_safeguard_modal(
                        st, ZL_SAFE_MOD_WITHOUT_PATCH, 3, false,
                        "Launch Mod Without Patch",
                        "Launch Selected Mod Without a Patch?",
                        st->cfg.selected_mod,
                        "No patch is selected in Zuma Patches. Mods that rely on custom resolutions or engine hooks may crash or misbehave without a compatible patch.",
                        "Launch Anyway", "Cancel", 124.0f
                    );
                } else {
                    st->pending_action = ZL_ACTION_LAUNCH_GAME;
                }
            }
            break;
        case 'T': case 't':
            st->open_menu = 0;
            st->cfg.theme = zl_ui_is_dark(st) ? ZL_THEME_LIGHT : ZL_THEME_DARK;
            zl_config_save(st->game_root, &st->cfg);
            st->pending_action = ZL_ACTION_TOGGLE_THEME;
            break;
        case 'H': case 'h': st->open_menu = 0; st->shortcuts_page = 0; st->modal = ZL_MODAL_SHORTCUTS; break;
        case ',': st->open_menu = 0; refresh_auth_labels(st); sync_prefs_draft(st); st->modal = ZL_MODAL_PREFERENCES; break;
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

    float max_c = st->console_content_h - st->console_view_h;
    if (max_c < 0.0f) max_c = 0.0f;
    if (st->console_scroll_y < 0.0f) st->console_scroll_y = 0.0f;
    if (st->console_scroll_y > max_c) st->console_scroll_y = max_c;

    float max_cx = st->console_content_w - st->console_view_w;
    if (max_cx < 0.0f) max_cx = 0.0f;
    if (st->console_scroll_x < 0.0f) st->console_scroll_x = 0.0f;
    if (st->console_scroll_x > max_cx) st->console_scroll_x = max_cx;
}

bool zl_ui_sync_scroll_metrics(ZlUiState *st) {
    if (!st || !Clay_GetCurrentContext()) return false;
    Clay_ScrollContainerData msd = Clay_GetScrollContainerData(CLAY_ID("ZLModsScroll"));
    if (msd.found) {
        st->mods_view_h    = msd.scrollContainerDimensions.height;
        st->mods_content_h = msd.contentDimensions.height;
    }
    Clay_ScrollContainerData psd = Clay_GetScrollContainerData(CLAY_ID("ZLPatchesScroll"));
    if (psd.found) {
        st->patches_view_h    = psd.scrollContainerDimensions.height;
        st->patches_content_h = psd.contentDimensions.height;
    }
    bool snapped = false;
    bool prev_need_hsb = (st->console_content_w > st->console_view_w + 2.0f && st->console_view_w > 20.0f);
    float prev_cw = st->console_content_w;
    Clay_ScrollContainerData lsd = Clay_GetScrollContainerData(CLAY_ID("ZLConsoleScroll"));
    if (lsd.found) {
        st->console_view_w    = lsd.scrollContainerDimensions.width;
        st->console_content_w = lsd.contentDimensions.width;
        st->console_view_h    = lsd.scrollContainerDimensions.height;
        st->console_content_h = lsd.contentDimensions.height;
        float max_c = st->console_content_h - st->console_view_h;
        if (max_c < 0.0f) max_c = 0.0f;
        if (st->scroll_console_to_bottom) {
            float diff = max_c - st->console_scroll_y;
            st->console_scroll_y = max_c;
            st->scroll_console_to_bottom = false;
            if (diff < -0.5f || diff > 0.5f) snapped = true;
        }
    }
    bool now_need_hsb = (st->console_content_w > st->console_view_w + 2.0f && st->console_view_w > 20.0f);
    if (prev_need_hsb != now_need_hsb) snapped = true;
    if (now_need_hsb && fabsf(st->console_content_w - prev_cw) > 1.0f) snapped = true;
    float before_c = st->console_scroll_y;
    float before_cx = st->console_scroll_x;
    clamp_scroll(st);
    if (st->console_scroll_y != before_c || st->console_scroll_x != before_cx) snapped = true;
    return snapped;
}

void zl_ui_handle_scroll_ex(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dx, float wheel_dy, bool shift_down) {
    (void)win_w;
    (void)win_h;
    (void)pointer_x;
    if (!st || (wheel_dx == 0.0f && wheel_dy == 0.0f)) return;
    st->ctx_menu_kind = 0;
    if (st->modal != ZL_MODAL_NONE) {
        if (wheel_dy != 0.0f) {
            st->modal_scroll_y -= wheel_dy * 34.0f;
            if (st->modal_scroll_y < 0.0f) st->modal_scroll_y = 0.0f;
        }
        return;
    }
    if (wheel_dx != 0.0f) {
        st->console_scroll_x += wheel_dx * 42.0f;
    }
    if (wheel_dy != 0.0f) {
        if (shift_down ||
            Clay_PointerOver(CLAY_ID("ZLConHSBTrack")) ||
            Clay_PointerOver(CLAY_ID("ZLConHSBThumb"))) {
            st->console_scroll_x -= wheel_dy * 48.0f;
        } else if (Clay_PointerOver(CLAY_ID("ZLModsScroll"))) {
            st->mods_scroll_y -= wheel_dy * 34.0f;
        } else if (Clay_PointerOver(CLAY_ID("ZLPatchesScroll"))) {
            st->patches_scroll_y -= wheel_dy * 34.0f;
        } else {
            st->console_scroll_y -= wheel_dy * 34.0f;
        }
    }
    clamp_scroll(st);
}

void zl_ui_handle_scroll(ZlUiState *st, float win_w, float win_h, float pointer_x, float wheel_dy) {
    zl_ui_handle_scroll_ex(st, win_w, win_h, pointer_x, 0.0f, wheel_dy, false);
}

static bool pt_in_clay_elem_sc(Clay_ElementId id, float px, float py) {
    Clay_ElementData ed = Clay_GetElementData(id);
    if (!ed.found) return false;
    Clay_BoundingBox bb = ed.boundingBox;
    return px >= bb.x && px <= bb.x + bb.width && py >= bb.y && py <= bb.y + bb.height;
}

bool zl_ui_handle_pointer_down(ZlUiState *st, float px, float py) {
    if (!st || st->modal != ZL_MODAL_NONE || st->open_menu != 0 || st->ctx_menu_kind != 0 || !Clay_GetCurrentContext()) return false;
    st->scroll_drag_kind = 0;

    if (pt_in_clay_elem_sc(CLAY_ID("ZLConHSBThumb"), px, py)) {
        st->scroll_drag_kind = 4;
        st->scroll_drag_start_x = px;
        st->scroll_drag_start_sx = st->console_scroll_x;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLConHSBTrack"), px, py)) {
        Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLConHSBTrack"));
        float max_cx = st->console_content_w - st->console_view_w;
        if (tr.found && tr.boundingBox.width > 1.0f && max_cx > 0.0f) {
            float frac = (px - tr.boundingBox.x) / tr.boundingBox.width;
            st->console_scroll_x = frac * max_cx;
            clamp_scroll(st);
        }
        st->scroll_drag_kind = 4;
        st->scroll_drag_start_x = px;
        st->scroll_drag_start_sx = st->console_scroll_x;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLConSBThumb"), px, py)) {
        st->scroll_drag_kind = 3;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sy = st->console_scroll_y;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLConSBTrack"), px, py)) {
        Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLConSBTrack"));
        float max_cy = st->console_content_h - st->console_view_h;
        if (tr.found && tr.boundingBox.height > 1.0f && max_cy > 0.0f) {
            float frac = (py - tr.boundingBox.y) / tr.boundingBox.height;
            st->console_scroll_y = frac * max_cy;
            clamp_scroll(st);
        }
        st->scroll_drag_kind = 3;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sy = st->console_scroll_y;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLModsSBThumb"), px, py)) {
        st->scroll_drag_kind = 1;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sy = st->mods_scroll_y;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLModsSBTrack"), px, py)) {
        Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLModsSBTrack"));
        float max_my = st->mods_content_h - st->mods_view_h;
        if (tr.found && tr.boundingBox.height > 1.0f && max_my > 0.0f) {
            float frac = (py - tr.boundingBox.y) / tr.boundingBox.height;
            st->mods_scroll_y = frac * max_my;
            clamp_scroll(st);
        }
        st->scroll_drag_kind = 1;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sy = st->mods_scroll_y;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLPatchesSBThumb"), px, py)) {
        st->scroll_drag_kind = 2;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sy = st->patches_scroll_y;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLPatchesSBTrack"), px, py)) {
        Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLPatchesSBTrack"));
        float max_py = st->patches_content_h - st->patches_view_h;
        if (tr.found && tr.boundingBox.height > 1.0f && max_py > 0.0f) {
            float frac = (py - tr.boundingBox.y) / tr.boundingBox.height;
            st->patches_scroll_y = frac * max_py;
            clamp_scroll(st);
        }
        st->scroll_drag_kind = 2;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sy = st->patches_scroll_y;
        return true;
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLConsoleScroll"), px, py)) {
        st->scroll_drag_kind = 5;
        st->scroll_drag_start_x = px;
        st->scroll_drag_start_y = py;
        st->scroll_drag_start_sx = st->console_scroll_x;
        st->scroll_drag_start_sy = st->console_scroll_y;
        return true;
    }
    return false;
}

bool zl_ui_handle_pointer_move(ZlUiState *st, float px, float py) {
    if (!st || st->scroll_drag_kind == 0 || !Clay_GetCurrentContext()) return false;
    switch (st->scroll_drag_kind) {
        case 1: {
            Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLModsSBTrack"));
            Clay_ElementData th = Clay_GetElementData(CLAY_ID("ZLModsSBThumb"));
            float max_my = st->mods_content_h - st->mods_view_h;
            float avail = (tr.found && th.found) ? (tr.boundingBox.height - th.boundingBox.height) : 0.0f;
            if (avail > 1.0f && max_my > 0.0f) {
                st->mods_scroll_y = st->scroll_drag_start_sy + ((py - st->scroll_drag_start_y) / avail) * max_my;
            }
            break;
        }
        case 2: {
            Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLPatchesSBTrack"));
            Clay_ElementData th = Clay_GetElementData(CLAY_ID("ZLPatchesSBThumb"));
            float max_py = st->patches_content_h - st->patches_view_h;
            float avail = (tr.found && th.found) ? (tr.boundingBox.height - th.boundingBox.height) : 0.0f;
            if (avail > 1.0f && max_py > 0.0f) {
                st->patches_scroll_y = st->scroll_drag_start_sy + ((py - st->scroll_drag_start_y) / avail) * max_py;
            }
            break;
        }
        case 3: {
            Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLConSBTrack"));
            Clay_ElementData th = Clay_GetElementData(CLAY_ID("ZLConSBThumb"));
            float max_cy = st->console_content_h - st->console_view_h;
            float avail = (tr.found && th.found) ? (tr.boundingBox.height - th.boundingBox.height) : 0.0f;
            if (avail > 1.0f && max_cy > 0.0f) {
                st->console_scroll_y = st->scroll_drag_start_sy + ((py - st->scroll_drag_start_y) / avail) * max_cy;
            }
            break;
        }
        case 4: {
            Clay_ElementData tr = Clay_GetElementData(CLAY_ID("ZLConHSBTrack"));
            Clay_ElementData th = Clay_GetElementData(CLAY_ID("ZLConHSBThumb"));
            float max_cx = st->console_content_w - st->console_view_w;
            float avail = (tr.found && th.found) ? (tr.boundingBox.width - th.boundingBox.width) : 0.0f;
            if (avail > 1.0f && max_cx > 0.0f) {
                st->console_scroll_x = st->scroll_drag_start_sx + ((px - st->scroll_drag_start_x) / avail) * max_cx;
            }
            break;
        }
        case 5:
            st->console_scroll_x = st->scroll_drag_start_sx - (px - st->scroll_drag_start_x);
            st->console_scroll_y = st->scroll_drag_start_sy - (py - st->scroll_drag_start_y);
            break;
        default:
            return false;
    }
    clamp_scroll(st);
    return true;
}

void zl_ui_handle_pointer_up(ZlUiState *st) {
    if (!st) return;
    st->scroll_drag_kind = 0;
}

bool zl_ui_handle_right_click(ZlUiState *st, float px, float py) {
    if (!st || st->busy || st->modal != ZL_MODAL_NONE || !Clay_GetCurrentContext()) {
        if (st) st->ctx_menu_kind = 0;
        return false;
    }
    st->open_menu = 0;
    st->show_view_theme_sub = false;
    st->show_help_autoupd_sub = false;

    if (pt_in_clay_elem_sc(CLAY_ID("ZLModsScroll"), px, py)) {
        for (int i = 0; i < st->catalog.mod_count; ++i) {
            if (pt_in_clay_elem_sc(CLAY_IDI("ModItemRow", (uint32_t)i), px, py)) {
                st->ctx_menu_kind = 1;
                st->ctx_menu_index = i;
                snprintf(st->ctx_menu_name, sizeof(st->ctx_menu_name), "%s", st->catalog.mods[i].name);
                st->ctx_menu_x = px;
                st->ctx_menu_y = py;
                return true;
            }
        }
    }
    if (pt_in_clay_elem_sc(CLAY_ID("ZLPatchesScroll"), px, py)) {
        if (st->zupather.installed_locally && pt_in_clay_elem_sc(CLAY_ID("PatchZuPatherRow"), px, py)) {
            st->ctx_menu_kind = 3;
            st->ctx_menu_index = 0;
            snprintf(st->ctx_menu_name, sizeof(st->ctx_menu_name), "ZuPather");
            st->ctx_menu_x = px;
            st->ctx_menu_y = py;
            return true;
        }
        for (int i = 0; i < st->catalog.patch_count; ++i) {
            if (pt_in_clay_elem_sc(CLAY_IDI("PatchItemRow", (uint32_t)i), px, py)) {
                st->ctx_menu_kind = 2;
                st->ctx_menu_index = i;
                snprintf(st->ctx_menu_name, sizeof(st->ctx_menu_name), "%s", st->catalog.patches[i].name);
                st->ctx_menu_x = px;
                st->ctx_menu_y = py;
                return true;
            }
        }
    }
    st->ctx_menu_kind = 0;
    return false;
}

/* ---------- Hover & Click Callbacks ---------- */

static void on_click_menu_btn(Clay_ElementId id, Clay_PointerData pd, void *ud, int menu_idx) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->modal == ZL_MODAL_NONE) {
        st->open_menu = (st->open_menu == menu_idx) ? 0 : menu_idx;
        st->show_view_theme_sub = false;
        st->show_help_autoupd_sub = false;
    }
}
static void on_click_menu_file(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 1); }
static void on_click_menu_view(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 2); }
static void on_click_menu_settings(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 3); }
static void on_click_menu_help(Clay_ElementId id, Clay_PointerData pd, void *ud) { on_click_menu_btn(id, pd, ud, 4); }

static void on_click_toggle_view_theme_sub(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->show_view_theme_sub = !st->show_view_theme_sub;
    }
}
static void on_click_toggle_help_auto_sub(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->show_help_autoupd_sub = !st->show_help_autoupd_sub;
    }
}

static void on_click_seg_vanilla(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        st->mods_mode = false;
        st->cfg.selected_mod[0] = '\0';
        st->cfg.selected_patch[0] = '\0';
        zl_config_save(st->game_root, &st->cfg);
        zl_ui_push_log(st, "[SELECT] Mode: Vanilla (Original Zuma Deluxe in ./).");
    }
}

static void on_click_seg_mods(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        if (st->catalog.mod_count == 0 && st->catalog.patch_count == 0) {
            st->mods_mode = false;
            zl_ui_push_log(st, "[INFO] No Mods or Patches installed in extras/.");
            return;
        }
        if (!st->cfg.selected_mod[0] && !st->cfg.selected_patch[0]) {
            if (st->catalog.mod_count > 0) {
                snprintf(st->cfg.selected_mod, sizeof(st->cfg.selected_mod), "%s", st->catalog.mods[0].name);
            }
            if (st->cfg.selected_mod[0] && is_compleluxe_mod_name(st->cfg.selected_mod)) {
                const char *req_p = find_compleluxe_patch_name(st);
                if (req_p) {
                    snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", req_p);
                } else if (st->catalog.patch_count > 0) {
                    snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", st->catalog.patches[0].name);
                }
            } else if (st->catalog.patch_count > 0) {
                snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", st->catalog.patches[0].name);
            }
            zl_config_save(st->game_root, &st->cfg);
        }
        sync_mods_mode_from_selection(st);
        zl_ui_push_log(st, "[SELECT] Mode: Mods & Patches (extras/ overlay active).");
    }
}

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
        st->show_view_theme_sub = false;
        st->cfg.theme = zl_ui_is_dark(st) ? ZL_THEME_LIGHT : ZL_THEME_DARK;
        zl_config_save(st->game_root, &st->cfg);
        st->pending_action = ZL_ACTION_TOGGLE_THEME;
    }
}

static void on_click_theme_dark(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->cfg.theme = ZL_THEME_DARK;
        zl_config_save(st->game_root, &st->cfg);
        st->pending_action = ZL_ACTION_TOGGLE_THEME;
    }
}

static void on_click_theme_light(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->cfg.theme = ZL_THEME_LIGHT;
        zl_config_save(st->game_root, &st->cfg);
        st->pending_action = ZL_ACTION_TOGGLE_THEME;
    }
}

static void on_click_theme_system(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->cfg.theme = ZL_THEME_SYSTEM;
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

static void on_click_copy_log(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->copy_log_ticks = 90;
        st->pending_action = ZL_ACTION_COPY_LOG;
    }
}

static void on_click_clear_log(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->log_count = 0;
        st->console_content_h = 0.0f;
        st->console_scroll_y = 0.0f;
        st->console_content_w = 0.0f;
        st->console_scroll_x = 0.0f;
    }
}

static void on_click_about(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->show_help_autoupd_sub = false;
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
        if (zl_ui_safeguard_is_muted(st, ZL_SAFE_SEPARATE_ROOT)) {
            execute_setup_separate(st);
        } else {
            bool is_clean = (st->report.state == ZL_STATE_RESIDUAL_DIRTY);
            open_safeguard_modal(
                st, ZL_SAFE_SEPARATE_ROOT, 2, false,
                is_clean ? "Clean Residual Files" : "Separate into extras/",
                is_clean ? "Clean residual files from root ./?" : "Isolate patched files into extras/?",
                st->game_root,
                is_clean
                    ? "Residual mod or patch files in ./ will be cleaned so the retail Zuma Deluxe root stays Vanilla."
                    : "Non-vanilla files in ./ will be moved cleanly into extras/mods/ & extras/patch/ while keeping your retail Zuma Deluxe root untouched.",
                "Continue", "Cancel", 104.0f
            );
        }
    }
}

static void on_click_open_zc_modal(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->open_menu = 0;
        st->open_zc_combo = 0;
        sync_local_pkg_autodetect(st);
        st->modal = ZL_MODAL_ZC_INSTALL;
    }
}

static void on_click_open_mod_installer(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->open_menu = 0;
        st->modal = ZL_MODAL_MOD_SOURCE;
        if (!st->featured.online_loaded && !st->featured.checking) {
            st->featured.checking = true;
            st->pending_action = ZL_ACTION_REFRESH_CATALOG;
        }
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

static void on_click_pick_mod_unified(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && can_install_to_extras(st)) {
        st->modal = ZL_MODAL_NONE;
        st->pending_action = ZL_ACTION_PICK_MOD_UNIFIED;
    }
}

static void on_click_mod_none(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->cfg.selected_mod[0]) {
        st->open_menu = 0;
        st->ctx_menu_kind = 0;
        st->cfg.selected_mod[0] = '\0';
        sync_mods_mode_from_selection(st);
        zl_config_save(st->game_root, &st->cfg);
        if (!st->mods_mode) {
            zl_ui_push_log(st, "[SELECT] Cleared selection -> switched to Vanilla mode.");
        } else {
            zl_ui_push_log(st, "[SELECT] Cleared mod selection.");
        }
    }
}

static void on_click_patch_none(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->cfg.selected_patch[0]) {
        if (is_patch_locked_by_mod(st)) {
            char msg[256];
            snprintf(msg, sizeof(msg), "[INFO] Required by %s. Deselect %s first.",
                     st->cfg.selected_mod, st->cfg.selected_mod);
            zl_ui_push_log(st, msg);
            return;
        }
        st->open_menu = 0;
        st->ctx_menu_kind = 0;
        st->cfg.selected_patch[0] = '\0';
        sync_mods_mode_from_selection(st);
        zl_config_save(st->game_root, &st->cfg);
        if (!st->mods_mode) {
            zl_ui_push_log(st, "[SELECT] Cleared selection -> switched to Vanilla mode.");
        } else {
            zl_ui_push_log(st, "[SELECT] Cleared patch selection.");
        }
    }
}

typedef struct {
    ZlUiState *st;
    int        index;
} ZlRowCtx;

static ZlRowCtx s_mod_row_ctx[ZL_MAX_ITEMS];
static ZlRowCtx s_patch_row_ctx[ZL_MAX_ITEMS];
static ZlRowCtx s_feat_row_ctx[ZL_MAX_FEATURED];

static void on_click_zlx_src_online(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy) {
        st->zlx_opts.from_local_file = false;
    }
}
static void on_click_zlx_src_local(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy) {
        st->zlx_opts.from_local_file = true;
        st->pending_action = ZL_ACTION_PICK_ZULUXER_LOCAL_FILE;
    }
}
static void on_click_zlx_pick_luxor_dir(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy) {
        st->pending_action = ZL_ACTION_PICK_LUXOR_DIR;
    }
}
static void on_click_zlx_pick_luxor_mjz(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy) {
        st->pending_action = ZL_ACTION_PICK_LUXOR_MJZ;
    }
}
static void on_click_zlx_install_go(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy) {
        char mjz_p[ZL_PATH_MAX], err[192];
        if (!zl_validate_luxor_source(st->zlx_opts.luxor_path, mjz_p, sizeof(mjz_p), err, sizeof(err))) {
            return;
        }
        if (st->zlx_opts.from_local_file && !st->zlx_opts.local_pkg_path[0]) {
            return;
        }
        st->zlx_opts.is_zuluxer = true;
        st->zlx_opts.full_game = true;
        st->modal = ZL_MODAL_NONE;
        st->pending_action = ZL_ACTION_RUN_ZULUXER_INSTALL;
    }
}

static void on_click_featured_action(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state != CLAY_POINTER_DATA_PRESSED_THIS_FRAME || !rc || !rc->st || rc->st->busy) return;
    ZlUiState *st = rc->st;
    if (rc->index < 0 || rc->index >= st->featured.count) return;
    const ZlFeaturedEntry *e = &st->featured.items[rc->index];
    st->open_menu = 0;
    if (e->coming_soon && !e->installed) {
        return;
    }
    if (e->kind == ZL_FEAT_ZUCOMPLELUXE) {
        st->open_zc_combo = 0;
        sync_local_pkg_autodetect(st);
        st->modal = ZL_MODAL_ZC_INSTALL;
    } else if (zl_stricmp(e->id, "zuluxer") == 0) {
        st->open_zc_combo = 0;
        st->zlx_opts.is_zuluxer = true;
        st->zlx_opts.full_game = true;
        st->zlx_opts.target_w = 1200;
        st->zlx_opts.target_h = 675;
        st->zc_res_preset = 1;
        if (!st->zlx_opts.local_pkg_path[0]) {
            char cand[ZL_PATH_MAX];
            if (st->game_root[0]) {
                zl_path_join(cand, sizeof(cand), st->game_root, "ZuLuxer.AppImage");
                if (zl_file_exists(cand)) {
                    snprintf(st->zlx_opts.local_pkg_path, sizeof(st->zlx_opts.local_pkg_path), "%s", cand);
                    st->zlx_opts.from_local_file = true;
                }
            }
        }
        st->modal = ZL_MODAL_ZULUXER_INSTALL;
    } else if (e->kind == ZL_FEAT_WEB) {
        if (e->homepage_url[0]) {
            snprintf(st->pending_url, sizeof(st->pending_url), "%s", e->homepage_url);
            st->modal = ZL_MODAL_NONE;
            st->pending_action = ZL_ACTION_OPEN_URL;
        }
    } else {
        st->selected_featured_idx = rc->index;
        st->modal = ZL_MODAL_NONE;
        st->pending_action = ZL_ACTION_INSTALL_FEATURED;
    }
}

static void on_click_mod_item(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !rc->st->busy &&
        rc->index >= 0 && rc->index < rc->st->catalog.mod_count) {
        ZlUiState *st = rc->st;
        const char *nm = st->catalog.mods[rc->index].name;
        st->open_menu = 0;
        st->ctx_menu_kind = 0;
        if (st->mods_mode && strcmp(st->cfg.selected_mod, nm) == 0) {
            st->cfg.selected_mod[0] = '\0';
            sync_mods_mode_from_selection(st);
            zl_config_save(st->game_root, &st->cfg);
            char msg[256];
            if (!st->mods_mode) {
                snprintf(msg, sizeof(msg), "[SELECT] Deselected mod '%s' -> switched to Vanilla mode.", nm);
            } else {
                snprintf(msg, sizeof(msg), "[SELECT] Deselected mod '%s'.", nm);
            }
            zl_ui_push_log(st, msg);
            return;
        }
        snprintf(st->cfg.selected_mod, sizeof(st->cfg.selected_mod), "%s", nm);
        st->mods_mode = true;
        char msg[256];
        if (is_compleluxe_mod_name(nm)) {
            const char *req_p = find_compleluxe_patch_name(st);
            if (req_p) {
                snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", req_p);
                snprintf(msg, sizeof(msg), "[SELECT] Mod: %s (locked required Patch: %s).", nm, req_p);
            } else {
                snprintf(msg, sizeof(msg), "[SELECT] Mod: %s.", nm);
            }
        } else if (is_zuluxer_mod_name(nm)) {
            const char *req_p = find_zuluxer_patch_name(st);
            if (req_p) {
                snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", req_p);
                snprintf(msg, sizeof(msg), "[SELECT] Mod: %s (locked required Patch: %s).", nm, req_p);
            } else {
                snprintf(msg, sizeof(msg), "[SELECT] Mod: %s.", nm);
            }
        } else {
            snprintf(msg, sizeof(msg), "[SELECT] Mod: %s.", nm);
        }
        zl_ui_push_log(st, msg);
        zl_config_save(st->game_root, &st->cfg);
    }
}

static void on_click_patch_item(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !rc->st->busy &&
        rc->index >= 0 && rc->index < rc->st->catalog.patch_count) {
        ZlUiState *st = rc->st;
        const char *nm = st->catalog.patches[rc->index].name;
        bool locked = is_patch_locked_by_mod(st);
        st->open_menu = 0;
        st->ctx_menu_kind = 0;
        if (st->mods_mode && strcmp(st->cfg.selected_patch, nm) == 0) {
            if (locked && patch_matches_selected_mod_lock(st, nm)) {
                char msg[256];
                snprintf(msg, sizeof(msg), "[INFO] Patch '%s' is required by %s. Deselect %s first.",
                         nm, st->cfg.selected_mod, st->cfg.selected_mod);
                zl_ui_push_log(st, msg);
                return;
            }
            st->cfg.selected_patch[0] = '\0';
            sync_mods_mode_from_selection(st);
            zl_config_save(st->game_root, &st->cfg);
            char msg[256];
            if (!st->mods_mode) {
                snprintf(msg, sizeof(msg), "[SELECT] Deselected patch '%s' -> switched to Vanilla mode.", nm);
            } else {
                snprintf(msg, sizeof(msg), "[SELECT] Deselected patch '%s'.", nm);
            }
            zl_ui_push_log(st, msg);
            return;
        }
        if (locked && !patch_matches_selected_mod_lock(st, nm)) {
            char msg[256];
            snprintf(msg, sizeof(msg), "[INFO] %s requires a %s patch. Deselect %s first.",
                     st->cfg.selected_mod, required_patch_label_for_mod(st), st->cfg.selected_mod);
            zl_ui_push_log(st, msg);
            return;
        }
        snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", nm);
        st->mods_mode = true;
        {
            char msg[256];
            snprintf(msg, sizeof(msg), "[SELECT] Patch: %s.", nm);
            zl_ui_push_log(st, msg);
        }
        zl_config_save(st->game_root, &st->cfg);
    }
}

static void open_remove_safeguard_or_delete(ZlUiState *st, int kind, const char *name) {
    st->open_menu = 0;
    st->del_confirm_kind = kind;
    snprintf(st->del_confirm_name, sizeof(st->del_confirm_name), "%s", name ? name : "");
    if (zl_ui_safeguard_is_muted(st, ZL_SAFE_REMOVE_ITEM)) {
        execute_pending_delete(st);
        return;
    }
    char pbox[256];
    const char *ttl = (kind == 2) ? "Remove Tool" : (kind == 1 ? "Remove Patch" : "Remove Mod");
    const char *hdr = (kind == 2) ? "Remove Installed Tool?"
                    : (kind == 1 ? "Remove Installed Patch?" : "Remove Installed Mod?");
    const char *body = (kind == 2)
        ? "This permanently deletes the folder from extras/tools/. Retail Vanilla Zuma Deluxe files in ./ are NOT affected."
        : "This permanently deletes the folder from extras/. Retail Vanilla Zuma Deluxe files in ./ are NOT affected.";
    if (kind == 2) {
        snprintf(pbox, sizeof(pbox), "%s", ZL_TOOLS_ZUPATHER_REL);
    } else {
        snprintf(pbox, sizeof(pbox), "extras/%s/%s", kind == 1 ? "patch" : "mods", name ? name : "(unknown)");
    }
    open_safeguard_modal(st, ZL_SAFE_REMOVE_ITEM, 1, true, ttl, hdr, pbox, body, "Remove Permanently", "Cancel", 152.0f);
}

static void on_click_close_ctx_menu(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st) {
        st->ctx_menu_kind = 0;
    }
}

static void on_click_ctx_rename(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy &&
        (st->ctx_menu_kind == 1 || st->ctx_menu_kind == 2) && st->ctx_menu_name[0]) {
        st->rename_kind = (st->ctx_menu_kind == 2) ? 1 : 0;
        snprintf(st->rename_old_name, sizeof(st->rename_old_name), "%s", st->ctx_menu_name);
        snprintf(st->rename_input, sizeof(st->rename_input), "%s", st->ctx_menu_name);
        st->rename_error[0] = '\0';
        st->ctx_menu_kind = 0;
        st->modal = ZL_MODAL_RENAME_ITEM;
    }
}

static void on_click_ctx_remove(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy &&
        st->ctx_menu_kind > 0 && st->ctx_menu_name[0]) {
        int kind = st->ctx_menu_kind;
        char nm[128];
        snprintf(nm, sizeof(nm), "%s", st->ctx_menu_name);
        st->ctx_menu_kind = 0;
        if (kind == 2 && is_patch_locked_by_mod(st) && strcmp(st->cfg.selected_patch, nm) == 0) {
            char msg[256];
            snprintf(msg, sizeof(msg), "[INFO] Required by %s. Deselect %s first.",
                     st->cfg.selected_mod, st->cfg.selected_mod);
            zl_ui_push_log(st, msg);
            return;
        }
        open_remove_safeguard_or_delete(st, (kind == 3) ? 2 : (kind == 2 ? 1 : 0), nm);
    }
}

static void on_click_rename_ok(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && st && !st->busy) {
        execute_pending_rename(st);
    }
}

static void on_click_del_zupather(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->zupather.installed_locally) {
        st->pending_action = ZL_ACTION_NONE;
        open_remove_safeguard_or_delete(st, 2, "ZuPather");
    }
}

static void on_click_del_confirm_ok(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->del_confirm_name[0]) {
        st->modal = ZL_MODAL_NONE;
        execute_pending_delete(st);
    }
}

static void on_click_safe_chk_sess(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->safe_chk_perm) {
        st->safe_chk_session = !st->safe_chk_session;
    }
}

static void on_click_safe_chk_perm(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->safe_chk_perm = !st->safe_chk_perm;
        if (st->safe_chk_perm) st->safe_chk_session = true;
    }
}

static void on_click_safe_ok(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state != CLAY_POINTER_DATA_PRESSED_THIS_FRAME || st->busy) return;
    int flow = st->safe_flow;
    apply_safeguard_mute(st, st->safe_id, st->safe_chk_session, st->safe_chk_perm);
    st->modal = ZL_MODAL_NONE;
    st->safe_flow = 0;
    if (flow == 1) {
        execute_pending_delete(st);
    } else if (flow == 2) {
        execute_setup_separate(st);
    } else if (flow == 3) {
        st->pending_action = ZL_ACTION_LAUNCH_GAME;
    } else if (flow == 4) {
        st->cfg.share_vanilla_userdata = true;
        zl_config_save(st->game_root, &st->cfg);
        zl_ui_push_log(st, "[SETTINGS] Share Vanilla Saves enabled.");
    }
}

static void on_click_safe_cancel(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state != CLAY_POINTER_DATA_PRESSED_THIS_FRAME) return;
    if (st->safe_flow == 1) st->del_confirm_name[0] = '\0';
    st->safe_flow = 0;
    st->modal = ZL_MODAL_NONE;
}

static void on_click_toggle_share_ud(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_menu = 0;
        if (!st->cfg.share_vanilla_userdata && !zl_ui_safeguard_is_muted(st, ZL_SAFE_SHARE_SAVES)) {
            open_safeguard_modal(
                st, ZL_SAFE_SHARE_SAVES, 4, false,
                "Share Vanilla Saves",
                "Share Vanilla userdata/ Across Profiles?",
                "userdata/",
                "Mods and patches will read and write directly to your retail Vanilla save directory. Custom level progress or incompatible profiles may overwrite Vanilla highscores.",
                "Enable Anyway", "Cancel", 122.0f
            );
            return;
        }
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
        sync_prefs_draft(st);
        st->modal = ZL_MODAL_PREFERENCES;
    }
}

static void on_click_open_shortcuts(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->show_help_autoupd_sub = false;
        st->shortcuts_page = 0;
        st->modal = ZL_MODAL_SHORTCUTS;
    }
}

static void on_click_open_coffee(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->show_help_autoupd_sub = false;
        st->modal = ZL_MODAL_COFFEE;
    }
}

static void on_click_open_github(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        ZlModalKind ret = (st->modal == ZL_MODAL_ZC_INSTALL || st->modal == ZL_MODAL_ZULUXER_INSTALL || st->modal == ZL_MODAL_UPDATES || st->modal == ZL_MODAL_PREFERENCES) ? st->modal : ZL_MODAL_NONE;
        zl_ui_open_auth_modal(st, ZL_PROV_GITHUB, ret);
    }
}

static void on_click_open_gitlab(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        ZlModalKind ret = (st->modal == ZL_MODAL_ZC_INSTALL || st->modal == ZL_MODAL_ZULUXER_INSTALL || st->modal == ZL_MODAL_UPDATES || st->modal == ZL_MODAL_PREFERENCES) ? st->modal : ZL_MODAL_NONE;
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

static void on_click_auto_upd_0(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0; st->show_help_autoupd_sub = false;
        st->cfg.auto_update_mode = 0; zl_config_save(st->game_root, &st->cfg);
    }
}
static void on_click_auto_upd_1(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0; st->show_help_autoupd_sub = false;
        st->cfg.auto_update_mode = 1; zl_config_save(st->game_root, &st->cfg);
    }
}
static void on_click_auto_upd_2(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0; st->show_help_autoupd_sub = false;
        st->cfg.auto_update_mode = 2; zl_config_save(st->game_root, &st->cfg);
    }
}

static void on_click_pref_combo_theme(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_pref_combo = (st->open_pref_combo == 1) ? 0 : 1;
    }
}
static void on_click_pref_combo_upd(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_pref_combo = (st->open_pref_combo == 2) ? 0 : 2;
    }
}
static void on_click_pref_combo_safe(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_pref_combo = (st->open_pref_combo == 3) ? 0 : 3;
    }
}
static void on_click_pref_opt_th_0(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->pref_draft_theme = ZL_THEME_LIGHT; st->open_pref_combo = 0; }
}
static void on_click_pref_opt_th_1(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->pref_draft_theme = ZL_THEME_DARK; st->open_pref_combo = 0; }
}
static void on_click_pref_opt_th_2(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->pref_draft_theme = ZL_THEME_SYSTEM; st->open_pref_combo = 0; }
}
static void on_click_pref_opt_upd_0(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->pref_draft_upd = 0; st->open_pref_combo = 0; }
}
static void on_click_pref_opt_upd_1(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->pref_draft_upd = 1; st->open_pref_combo = 0; }
}
static void on_click_pref_opt_upd_2(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->pref_draft_upd = 2; st->open_pref_combo = 0; }
}
static ZlRowCtx s_safe_opt_ctx[ZL_SAFEGUARD_COUNT];
static void on_click_pref_opt_safe(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlRowCtx *rc = (ZlRowCtx *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && rc && rc->st &&
        rc->index >= 0 && rc->index < ZL_SAFEGUARD_COUNT) {
        rc->st->pref_sel_safeguard = rc->index;
        rc->st->open_pref_combo = 0;
    }
}
static void on_click_pref_toggle_remember(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->pref_draft_remember = !st->pref_draft_remember;
}
static void on_click_pref_toggle_autoscroll(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->pref_draft_autoscroll = !st->pref_draft_autoscroll;
}
static void on_click_pref_toggle_min_launch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->pref_draft_min_launch = !st->pref_draft_min_launch;
}
static void on_click_pref_toggle_saves(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->pref_draft_share_saves = !st->pref_draft_share_saves;
}
static void on_click_pref_toggle_ztl(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->pref_draft_use_ztl = !st->pref_draft_use_ztl;
}
static void on_click_pref_safe_sess(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        int sg = (st->pref_sel_safeguard >= 0 && st->pref_sel_safeguard < ZL_SAFEGUARD_COUNT) ? st->pref_sel_safeguard : 0;
        if (!st->pref_draft_warn_perm[sg]) {
            st->pref_draft_warn_sess[sg] = !st->pref_draft_warn_sess[sg];
        }
    }
}
static void on_click_pref_safe_perm(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        int sg = (st->pref_sel_safeguard >= 0 && st->pref_sel_safeguard < ZL_SAFEGUARD_COUNT) ? st->pref_sel_safeguard : 0;
        st->pref_draft_warn_perm[sg] = !st->pref_draft_warn_perm[sg];
        if (st->pref_draft_warn_perm[sg]) st->pref_draft_warn_sess[sg] = true;
    }
}
static void on_click_pref_safe_reset_all(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        for (int i = 0; i < ZL_SAFEGUARD_COUNT; ++i) {
            st->pref_draft_warn_sess[i] = false;
            st->pref_draft_warn_perm[i] = false;
        }
    }
}
static void on_click_pref_reset(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->pref_draft_theme = ZL_THEME_SYSTEM;
        st->pref_draft_upd = 1;
        st->pref_draft_remember = true;
        st->pref_draft_autoscroll = true;
        st->pref_draft_min_launch = false;
        st->pref_draft_share_saves = false;
        st->pref_draft_use_ztl = true;
        for (int i = 0; i < ZL_SAFEGUARD_COUNT; ++i) {
            st->pref_draft_warn_sess[i] = false;
            st->pref_draft_warn_perm[i] = false;
        }
        st->open_pref_combo = 0;
    }
}
static void on_click_pref_save(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        bool was_dark = zl_ui_is_dark(st);
        bool theme_chg = (st->cfg.theme != st->pref_draft_theme);
        st->cfg.theme = st->pref_draft_theme;
        st->cfg.auto_update_mode = st->pref_draft_upd;
        st->cfg.remember_selections = st->pref_draft_remember;
        st->cfg.auto_scroll_console = st->pref_draft_autoscroll;
        st->cfg.minimize_on_launch = st->pref_draft_min_launch;
        st->cfg.share_vanilla_userdata = st->pref_draft_share_saves;
        st->cfg.use_zumatest_log = st->pref_draft_use_ztl;
        for (int i = 0; i < ZL_SAFEGUARD_COUNT; ++i) {
            st->cfg.warn_perm[i] = st->pref_draft_warn_perm[i];
            st->warn_session[i] = st->pref_draft_warn_perm[i] || st->pref_draft_warn_sess[i];
        }
        zl_config_save(st->game_root, &st->cfg);
        st->open_pref_combo = 0;
        st->modal = ZL_MODAL_NONE;
        if (theme_chg || was_dark != zl_ui_is_dark(st)) st->pending_action = ZL_ACTION_TOGGLE_THEME;
        else zl_ui_push_log(st, "[SETTINGS] Preferences saved.");
    }
}
static void on_click_pref_cancel(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_pref_combo = 0;
        st->modal = ZL_MODAL_NONE;
    }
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
#ifdef ZL_MOBILE_UI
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
        st->modal = ZL_MODAL_NONE;
        snprintf(st->busy_title, sizeof(st->busy_title), "Updating ZuLauncher...");
        zl_ui_push_log(st, "[START] Updating ZuLauncher...");
        st->pending_action = ZL_ACTION_APPLY_LAUNCHER_UPDATE;
    }
}
static void on_click_upd_zc(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->modal = ZL_MODAL_NONE;
        snprintf(st->busy_title, sizeof(st->busy_title), "Updating ZuCompleluxe...");
        zl_ui_push_log(st, "[START] Updating ZuCompleluxe...");
        st->pending_action = ZL_ACTION_APPLY_ZC_UPDATE;
    }
}
static void on_click_upd_releases(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s",
                 st->updates.launcher.html_url[0] ? st->updates.launcher.html_url : ZL_GH_LAUNCHER_WEB);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_upd_install_zc(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_zc_combo = 0;
        st->zc_opts.from_local_file = false;
        sync_local_pkg_autodetect(st);
        st->modal = ZL_MODAL_ZC_INSTALL;
    }
}
#ifndef ZL_MOBILE_UI
static void on_click_upd_zp(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        if (st->updates.zupather.release.browser_url[0]) {
            st->zupather = st->updates.zupather;
        }
        st->modal = ZL_MODAL_NONE;
        snprintf(st->busy_title, sizeof(st->busy_title), "Downloading ZuPather...");
        zl_ui_push_log(st, "[START] Downloading ZuPather...");
        st->pending_action = ZL_ACTION_DOWNLOAD_ZUPATHER;
    }
}
#else
static void on_click_upd_zp_releases(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        const char *url = st->updates.zupather.release.html_url[0]
            ? st->updates.zupather.release.html_url
            : (st->zupather.release.html_url[0] ? st->zupather.release.html_url : ZL_GH_ZUPATHER_WEB);
        snprintf(st->pending_url, sizeof(st->pending_url), "%s", url);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
#endif
static void on_click_upd_zuluxer_open(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME &&
        !st->updates.zuluxer_coming_soon && st->updates.zuluxer.has_release) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s",
                 st->updates.zuluxer.html_url[0] ? st->updates.zuluxer.html_url : ZL_GH_ZULUXER_WEB);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}

static void on_click_zp_dl(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->modal = ZL_MODAL_NONE;
        snprintf(st->busy_title, sizeof(st->busy_title), "Downloading ZuPather...");
        zl_ui_push_log(st, "[START] Downloading ZuPather...");
        st->pending_action = ZL_ACTION_DOWNLOAD_ZUPATHER;
    }
}
static void on_click_zp_launch(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy && st->zupather.installed_locally) {
        st->open_menu = 0;
        st->ctx_menu_kind = 0;
        st->modal = ZL_MODAL_NONE;
        zl_ui_push_log(st, "[ZUPATHER] Launching ZuPather...");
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
static void on_click_open_gh_dev(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "https://github.com/rizkybayuu");
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_open_gl_dev(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "https://gitlab.com/rizkybayuu");
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_open_gh_launcher(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s", ZL_GH_LAUNCHER_WEB);
        st->pending_action = ZL_ACTION_OPEN_URL;
    }
}
static void on_click_open_gl_launcher(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id; ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        snprintf(st->pending_url, sizeof(st->pending_url), "%s", ZL_GL_LAUNCHER_WEB);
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
            } else if (zl_mod_requires_zuluxer(mod_dir)) {
                const char *picked_patch = find_zuluxer_patch_name(st);
                if (picked_patch) {
                    snprintf(st->cfg.selected_patch, sizeof(st->cfg.selected_patch), "%s", picked_patch);
                    zl_config_save(st->game_root, &st->cfg);
                    zl_ui_push_log(st, "[AUTO] Auto-enabled ZuLuxer patch required by this mod.");
                } else {
                    zl_ui_push_log(st, "[WARN] Selected mod requires ZuLuxer patch! Install/separate ZuLuxer first.");
                    return;
                }
            }
        }
        if (st->mods_mode && st->cfg.selected_mod[0] && !st->cfg.selected_patch[0] &&
            !zl_ui_safeguard_is_muted(st, ZL_SAFE_MOD_WITHOUT_PATCH)) {
            open_safeguard_modal(
                st, ZL_SAFE_MOD_WITHOUT_PATCH, 3, false,
                "Launch Mod Without Patch",
                "Launch Selected Mod Without a Patch?",
                st->cfg.selected_mod,
                "No patch is selected in Zuma Patches. Mods that rely on custom resolutions or engine hooks may crash or misbehave without a compatible patch.",
                "Launch Anyway", "Cancel", 124.0f
            );
            return;
        }
        st->pending_action = ZL_ACTION_LAUNCH_GAME;
    }
}

static void on_click_close_menu(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->open_menu = 0;
        st->show_view_theme_sub = false;
        st->show_help_autoupd_sub = false;
    }
}

static void on_click_close_zc_combo(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->open_zc_combo = 0;
}

static void on_click_close_pref_combo(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) st->open_pref_combo = 0;
}

void zl_ui_close_modal(ZlUiState *st) {
    if (!st || st->busy) return;
    if (st->modal == ZL_MODAL_GITHUB || st->modal == ZL_MODAL_GITLAB) {
        st->modal = st->auth_return_modal;
        st->auth_return_modal = ZL_MODAL_NONE;
        return;
    }
    if (st->modal == ZL_MODAL_MOD_CONFIRM) {
        zl_probe_cleanup(&st->mod_probe);
    }
    if (st->modal == ZL_MODAL_SAFEGUARD && st->safe_flow == 1) {
        st->del_confirm_name[0] = '\0';
        st->safe_flow = 0;
    }
    st->open_zc_combo = 0;
    st->open_pref_combo = 0;
    st->modal = ZL_MODAL_NONE;
}

static void on_click_close_modal(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        zl_ui_close_modal(st);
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
        snprintf(rc->st->mod_custom_name, sizeof(rc->st->mod_custom_name), "%s",
                 rc->st->mod_probe.cands[rc->index].display_name);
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

static void ui_log_shim(const char *m, void *c) {
    zl_ui_push_log((ZlUiState *)c, m);
}

static void on_click_mod_confirm_install(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        const ZlModCandidate *chosen =
            (st->mod_probe.outcome == ZL_PROBE_DIRECT_VALID || st->mod_cand_idx < 0)
                ? &st->mod_probe.direct
                : ((st->mod_cand_idx < st->mod_probe.cand_count)
                       ? &st->mod_probe.cands[st->mod_cand_idx]
                       : NULL);
        bool ok = chosen && zl_install_mod_candidate(st->game_root, &st->mod_probe, chosen,
                                                     st->mod_kind_override, st->mod_custom_name,
                                                     ui_log_shim, st);
        zl_probe_cleanup(&st->mod_probe);
        st->modal = ZL_MODAL_NONE;
        if (ok) {
            zl_ui_refresh(st);
            zl_ui_push_log(st, "[INSTALL] Package added cleanly to extras/.");
        }
    }
}

static void on_click_zc_ed_full(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.is_lite = false;
        st->zc_opts.from_local_file = false;
        st->zc_opts.local_pkg_path[0] = '\0';
        sync_local_pkg_autodetect(st);
    }
}
static void on_click_zc_ed_lite(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        st->zc_opts.is_lite = true;
        st->zc_opts.from_local_file = false;
        st->zc_opts.local_pkg_path[0] = '\0';
        sync_local_pkg_autodetect(st);
    }
}
static void on_click_zc_mode_fullgame(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        ZlZcInstallOpts *o = (st->modal == ZL_MODAL_ZULUXER_INSTALL) ? &st->zlx_opts : &st->zc_opts;
        o->full_game = true;
        o->target_w = 1200;
        o->target_h = 675;
        o->official_spheres = true;
        st->zc_res_preset = 1;
        st->open_zc_combo = 0;
    }
}
static void on_click_zc_mode_patchonly(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) {
        ZlZcInstallOpts *o = (st->modal == ZL_MODAL_ZULUXER_INSTALL) ? &st->zlx_opts : &st->zc_opts;
        o->full_game = false;
        st->open_zc_combo = 0;
    }
}
static void on_click_zc_combo_res(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    ZlZcInstallOpts *o = (st->modal == ZL_MODAL_ZULUXER_INSTALL) ? &st->zlx_opts : &st->zc_opts;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !o->full_game) {
        st->open_zc_combo = (st->open_zc_combo == 1) ? 0 : 1;
    }
}
static void on_click_zc_combo_sph(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->open_zc_combo = (st->open_zc_combo == 2) ? 0 : 2;
    }
}
static void on_click_zc_res_640(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    ZlZcInstallOpts *o = (st->modal == ZL_MODAL_ZULUXER_INSTALL) ? &st->zlx_opts : &st->zc_opts;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !o->full_game) {
        st->zc_res_preset = 0; o->target_w = 640; o->target_h = 480; st->open_zc_combo = 0;
    }
}
static void on_click_zc_res_1200(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    ZlZcInstallOpts *o = (st->modal == ZL_MODAL_ZULUXER_INSTALL) ? &st->zlx_opts : &st->zc_opts;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !o->full_game) {
        st->zc_res_preset = 1; o->target_w = 1200; o->target_h = 675; st->open_zc_combo = 0;
    }
}
static void on_click_zc_res_1920(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    ZlZcInstallOpts *o = (st->modal == ZL_MODAL_ZULUXER_INSTALL) ? &st->zlx_opts : &st->zc_opts;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !o->full_game) {
        st->zc_res_preset = 2; o->target_w = 1920; o->target_h = 1080; st->open_zc_combo = 0;
    }
}
static void on_click_zc_sph_official(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.official_spheres = true; st->open_zc_combo = 0;
    }
}
static void on_click_zc_sph_legacy(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->zc_opts.full_game) {
        st->zc_opts.official_spheres = false; st->open_zc_combo = 0;
    }
}
static void on_click_zc_src_online(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->zc_opts.from_local_file = false; st->open_zc_combo = 0; }
}
static void on_click_zc_src_local(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME) { st->open_zc_combo = 0; st->pending_action = ZL_ACTION_PICK_ZC_LOCAL_FILE; }
}
static void on_click_zc_start(Clay_ElementId id, Clay_PointerData pd, void *ud) {
    (void)id;
    ZlUiState *st = (ZlUiState *)ud;
    if (pd.state == CLAY_POINTER_DATA_PRESSED_THIS_FRAME && !st->busy) {
        st->open_zc_combo = 0;
        st->modal = ZL_MODAL_NONE;
        snprintf(st->busy_title, sizeof(st->busy_title), "Installing ZuCompleluxe...");
        zl_ui_push_log(st, "[START] Installing ZuCompleluxe...");
        st->pending_action = ZL_ACTION_RUN_ZC_INSTALL;
    }
}

/* ---------- Exact ZuCompleluxe Variant Button Helper (0..4) ---------- */

typedef enum {
    ZL_BTN_NEUTRAL = 0,       /* standard neutral button */
    ZL_BTN_PRIMARY_BLUE = 1,  /* solid primary blue (#61AFEF dark / #185AAF light) */
    ZL_BTN_PRIMARY_GREEN = 2, /* solid primary green (Launch Zuma / Install Now) */
    ZL_BTN_DANGER = 3,        /* red outline */
    ZL_BTN_AMBER = 4          /* warm amber highlight (Coffee / Separate needed) */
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
        bg = pal->card_bg;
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
            bg = prs ? 0x73A55AFFu : (hov ? 0xAAD48CFFu : pal->text_accent_green);
            fg = 0x0C0F14FFu;
        } else {
            bg = prs ? 0x106426FFu : (hov ? 0x1C963EFFu : pal->text_accent_green);
            fg = 0xFFFFFFFFu;
        }
        bd = bg;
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
            .fontId = 0, .fontSize = 12, .textColor = c_col(fg), .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
    }
}

static void render_combobox(
    const char *eid_name,
    const char *text,
    bool disabled,
    bool is_open,
    const ZlThemePalette *pal,
    bool dark,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    Clay_ElementId eid = CLAY_SID(c_str(eid_name));
    bool hov = !disabled && (is_open || Clay_PointerOver(eid));
    uint32_t bg = disabled ? (dark ? 0x1A1E26FFu : 0xE8ECF2FFu)
                : (dark ? (hov ? 0x262C38FFu : 0x20242CFFu) : (hov ? 0xF5F8FDFFu : 0xFFFFFFFFu));
    uint32_t bd = disabled ? pal->card_border : (hov ? pal->text_accent_blue : pal->btn_border);
    uint32_t fg = disabled ? pal->text_dim : pal->text_primary;

    CLAY(eid, {
        .layout = {
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) },
            .padding = { 8, 8, 0, 0 },
            .childGap = 6,
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
        },
        .backgroundColor = c_col(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(3),
        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(bd) },
        .clip = { .horizontal = true }
    }) {
        if (!disabled && cb) Clay_OnHover(cb, ud);
        CLAY_TEXT(c_str(text), CLAY_TEXT_CONFIG({
            .fontId = 0, .fontSize = 12, .textColor = c_col(fg), .wrapMode = CLAY_TEXT_WRAP_NONE
        }));
        CLAY(CLAY_SIDI(c_str(eid_name), 88), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
        if (!disabled) {
            CLAY(CLAY_SIDI(c_str(eid_name), 89), {
                .layout = { .sizing = { CLAY_SIZING_FIXED(12), CLAY_SIZING_FIXED(12) } },
                .custom = { .customData = (void *)(uintptr_t)(dark ? 7 : 10) }
            }) {}
        }
    }
}

static bool pt_in_clay_elem(Clay_ElementId id, float px, float py) {
    Clay_ElementData ed = Clay_GetElementData(id);
    if (!ed.found) return false;
    Clay_BoundingBox bb = ed.boundingBox;
    return px >= bb.x && px <= bb.x + bb.width && py >= bb.y && py <= bb.y + bb.height;
}

static void build_menu_dropdown_item_ex(
    const char *id_name,
    uint32_t idx,
    const char *label,
    const char *shortcut,
    bool enabled,
    bool checked,
    bool has_sub,
    bool sub_active,
    const ZlThemePalette *pal,
    bool dark,
    void (*cb)(Clay_ElementId, Clay_PointerData, void *),
    void *ud
) {
    Clay_ElementId eid = CLAY_SIDI(c_str(id_name), idx);
    bool hov = enabled && (sub_active || Clay_PointerOver(eid));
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
        if (has_sub) {
            CLAY(CLAY_SIDI(c_str(id_name), 94), {
                .layout = { .sizing = { CLAY_SIZING_FIXED(10), CLAY_SIZING_FIXED(10) } },
                .custom = { .customData = (void *)(uintptr_t)(hov ? (dark ? 15 : 16) : (dark ? 13 : 14)) }
            }) {}
        } else if (shortcut && shortcut[0]) {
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
        strstr(s, "[PATCH]") || strstr(s, "[SETUP]") || strstr(s, "[LAUNCH]") ||
        strstr(s, "[SELECT]") || strstr(s, "[AUTO]") || strstr(s, "[DEV]")) {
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
    bool dark,
    bool active_drag
) {
    uint32_t track_bg = dark ? 0x191C23FFu : 0xE8ECF2FFu;
    bool need_sb = (content_h > view_h + 2.0f && view_h > 20.0f);
    Clay_ElementId tr_eid = CLAY_SID(c_str(track_id));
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

    Clay_ElementId th_eid = CLAY_SID(c_str(thumb_id));
    bool hov_th = Clay_PointerOver(th_eid) || active_drag;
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

static void render_horizontal_scrollbar(
    const char *track_id,
    const char *thumb_id,
    float view_w,
    float content_w,
    float scroll_x,
    bool dark,
    bool active_drag
) {
    uint32_t track_bg = dark ? 0x191C23FFu : 0xE8ECF2FFu;
    float max_sc = content_w - view_w;
    if (max_sc < 0.0f) max_sc = 0.0f;
    Clay_ElementId tr_eid = CLAY_SID(c_str(track_id));
    Clay_ElementData tr_ed = Clay_GetElementData(tr_eid);
    float def_w = (view_w > 20.0f) ? view_w : 240.0f;
    float track_w = (tr_ed.found && tr_ed.boundingBox.width > 20.0f) ? tr_ed.boundingBox.width : def_w;
    float ratio = (content_w > 1.0f) ? (view_w / content_w) : 1.0f;
    float thumb_w = track_w * ratio;
    if (thumb_w < 28.0f) thumb_w = 28.0f;
    if (thumb_w > track_w) thumb_w = track_w;
    float thumb_left = (max_sc > 0.0f) ? (scroll_x / max_sc) * (track_w - thumb_w) : 0.0f;
    if (thumb_left < 0.0f) thumb_left = 0.0f;
    if (thumb_left > track_w - thumb_w) thumb_left = track_w - thumb_w;

    Clay_ElementId th_eid = CLAY_SID(c_str(thumb_id));
    bool hov_th = Clay_PointerOver(th_eid) || active_drag;
    uint32_t thumb_col = hov_th
        ? (dark ? 0x5F697DFFu : 0x8C94A0FFu)
        : (dark ? 0x414B5AFFu : 0xAFB6C3FFu);

    CLAY(tr_eid, {
        .layout = {
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(6) }
        },
        .backgroundColor = c_col(track_bg)
    }) {
        CLAY(th_eid, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(thumb_w), CLAY_SIZING_FIXED(6) } },
            .backgroundColor = c_col(thumb_col),
            .cornerRadius = CLAY_CORNER_RADIUS(3),
            .floating = {
                .attachTo = CLAY_ATTACH_TO_PARENT,
                .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_LEFT_TOP },
                .offset = { thumb_left, 0 },
                .clipTo = CLAY_CLIP_TO_ATTACHED_PARENT,
                .zIndex = 5
            }
        }) {}
    }
}

/* ---------- Modal Spec & Shared Content Renderer (Desktop Separate Window / Android Card) ---------- */

bool zl_ui_get_modal_spec(const ZlUiState *st, int *out_kind, char *out_title, size_t title_cap, int *out_w, int *out_h) {
    if (!st || st->modal == ZL_MODAL_NONE) return false;
    const char *ttl = "ZuLauncher";
    int w = 520, h = 280;
    switch (st->modal) {
        case ZL_MODAL_NEARBY_ZUMA:
            ttl = "Locate Zuma Deluxe";
            w = 520; h = 280;
            break;
        case ZL_MODAL_MOD_SOURCE:
            ttl = "Install Mod / Patch";
            w = 580; h = 440;
            break;
        case ZL_MODAL_MOD_CONFIRM:
            ttl = "Confirm Mod / Patch Installation";
            w = 520; h = 300;
            break;
        case ZL_MODAL_ZC_INSTALL:
            ttl = "Install ZuCompleluxe / Zuma Compleluxe";
            w = 560; h = 340;
            break;
        case ZL_MODAL_ZULUXER_INSTALL:
            ttl = "Install ZuLuxer / Zuma Luxor Enhanced";
            w = 560; h = 340;
            break;
        case ZL_MODAL_GITHUB:
            ttl = "Connect to GitHub";
            w = 540; h = 280;
            break;
        case ZL_MODAL_GITLAB:
            ttl = "Connect to GitLab";
            w = 540; h = 280;
            break;
        case ZL_MODAL_UPDATES:
            ttl = "Software Updates";
            w = 568; h = 396;
            break;
        case ZL_MODAL_ZUPATHER:
            ttl = "ZuPather - Path Editor & Asset Composer";
            w = 560; h = 200;
            break;
        case ZL_MODAL_PREFERENCES:
            ttl = "Settings & Preferences";
            w = 584; h = 520;
            break;
        case ZL_MODAL_SHORTCUTS:
            ttl = "Keyboard Shortcuts";
            w = 540; h = 290;
            break;
        case ZL_MODAL_COFFEE:
            ttl = "Buy Me a Coffee";
            w = 480; h = 170;
            break;
        case ZL_MODAL_PROGRESS:
            ttl = st->busy_title[0] ? st->busy_title : "Working...";
            w = 540; h = 340;
            break;
        case ZL_MODAL_ABOUT:
            ttl = "About " ZL_APP_NAME;
            w = 580; h = 400;
            break;
        case ZL_MODAL_DELETE_CONFIRM:
            ttl = (st->del_confirm_kind == 2) ? "Remove Tool" : (st->del_confirm_kind == 1 ? "Remove Patch" : "Remove Mod");
            w = 480; h = 210;
            break;
        case ZL_MODAL_RENAME_ITEM:
            ttl = (st->rename_kind == 1) ? "Rename Patch" : "Rename Mod";
            w = 460; h = 210;
            break;
        case ZL_MODAL_SAFEGUARD:
            ttl = st->safe_title[0] ? st->safe_title : "Warning";
            w = 500; h = 250;
            break;
        default:
            break;
    }
    if (out_kind) *out_kind = (int)st->modal;
    if (out_title && title_cap > 0) snprintf(out_title, title_cap, "%s", ttl);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return true;
}

static void render_modal_contents(ZlUiState *st, float mw, const ZlThemePalette *pal, bool dark) {
    uint32_t inset_bd = dark ? 0x2A303CFFu : 0xDADEE6FFu;
    uint32_t dir_box_bg = dark ? 0x14161BFFu : 0xF4F7FCFFu;

    if (st->modal == ZL_MODAL_NEARBY_ZUMA) {
        CLAY_TEXT(CLAY_STRING("Zuma Deluxe Found in Adjacent Folder"), CLAY_TEXT_CONFIG({
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_primary)
        }));
        CLAY(CLAY_ID("ModalSepNear"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
            .backgroundColor = c_col(pal->card_border)
        }) {}
        CLAY_TEXT(CLAY_STRING("Selected folder did not contain Zuma.exe directly. Select a detected Zuma Deluxe folder:"), CLAY_TEXT_CONFIG({
            .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
        }));
        CLAY(CLAY_ID("NearInset"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 10, 10, 10, 10 },
                .childGap = 6
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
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
        bool zc_inst = has_any_compleluxe_installed(st);
        bool zp_inst = st->zupather.installed_locally;
        uint32_t pill_ok_bg = dark ? 0x1E3A2Bu : 0xDCF5E6FFu;
        uint32_t pill_ok_fg = pal->text_accent_green;
        uint32_t pill_in_bg = dark ? 0x1E2E44u : 0xDCEBFCFFu;
        uint32_t pill_in_fg = pal->text_accent_blue;
        uint32_t pill_tl_bg = pal->ver_badge_bg;
        uint32_t pill_tl_fg = pal->text_secondary;
        /* Ensure full RGBA alpha on dark pills */
        if (dark) { pill_ok_bg = 0x1E3A2BFFu; pill_in_bg = 0x1E2E44FFu; }

        CLAY(CLAY_ID("ModSrcHdr"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
        }) {
            CLAY_TEXT(CLAY_STRING("Install Mod / Patch"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_primary)
            }));
            CLAY_TEXT(CLAY_STRING("Install featured packages (online or local), companion tools, or custom mods/patches."),
                      CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
        }

        /* Card 1: Official & Partnered Projects (multi-item catalog) */
        CLAY(CLAY_ID("ModSrcCardFeat"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 14, 14, 11, 11 },
                .childGap = 8
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("OFFICIAL & PARTNERED PROJECTS (ONLINE / LOCAL)"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ModSrcSep1"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            uint32_t pill_pt_bg = dark ? 0x3A2E18FFu : 0xFCECC8FFu;
            uint32_t pill_pt_fg = pal->text_accent_amber;
            int visible_cnt = 0;
            for (int fi = 0; fi < st->featured.count && fi < ZL_MAX_FEATURED; ++fi) {
                if (st->featured.items[fi].enabled) visible_cnt++;
            }
            bool scroll_feat = (visible_cnt > 3);
            CLAY(CLAY_ID("ModSrcFeatList"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_GROW(0), scroll_feat ? CLAY_SIZING_FIXED(210) : CLAY_SIZING_FIT(0) },
                    .childGap = 8
                },
                .clip = { .vertical = scroll_feat, .childOffset = Clay_GetScrollOffset() }
            }) {
                int shown = 0;
                for (int fi = 0; fi < st->featured.count && fi < ZL_MAX_FEATURED; ++fi) {
                    const ZlFeaturedEntry *fe = &st->featured.items[fi];
                    if (!fe->enabled) continue;
                    if (shown > 0) {
                        CLAY(CLAY_IDI("ModSrcFeatSep", (uint32_t)fi), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = c_col(pal->card_border)
                        }) {}
                    }
                    shown++;
                    s_feat_row_ctx[fi].st = st;
                    s_feat_row_ctx[fi].index = fi;
                    bool is_off = (fe->tier == ZL_TIER_OFFICIAL);
                    bool is_soon = (fe->coming_soon && !fe->installed);
                    const char *tier_lbl = is_off ? "Official" : "Partnered";
                    const char *stat_lbl = fe->installed ? "Installed"
                        : (is_soon ? "Coming Soon"
                        : (fe->latest_tag[0] ? fe->latest_tag
                        : ((fe->kind == ZL_FEAT_ZUCOMPLELUXE || fe->kind == ZL_FEAT_PATCHER) ? "Online / Local"
                        : (fe->kind == ZL_FEAT_PATCH ? "Patch"
                        : (fe->kind == ZL_FEAT_MOD ? "Mod" : "Web")))));
                    uint32_t stat_bg = fe->installed ? pill_ok_bg : (is_soon ? pill_tl_bg : (fe->latest_tag[0] ? pill_in_bg : pill_tl_bg));
                    uint32_t stat_fg = fe->installed ? pill_ok_fg : (is_soon ? pill_tl_fg : (fe->latest_tag[0] ? pill_in_fg : pill_tl_fg));
                    const char *btn_lbl = is_soon ? "Coming Soon"
                        : ((fe->kind == ZL_FEAT_ZUCOMPLELUXE || fe->kind == ZL_FEAT_PATCHER) ? "Configure..."
                        : (fe->kind == ZL_FEAT_WEB ? "Open Web..."
                        : (fe->installed ? "Reinstall" : "Install")));
                    ZlBtnVariant btn_style = is_soon ? ZL_BTN_NEUTRAL
                        : ((fe->kind == ZL_FEAT_ZUCOMPLELUXE || fe->kind == ZL_FEAT_PATCHER) ? ZL_BTN_PRIMARY_BLUE
                        : (fe->kind == ZL_FEAT_WEB ? ZL_BTN_NEUTRAL
                        : (fe->installed ? ZL_BTN_NEUTRAL : ZL_BTN_PRIMARY_BLUE)));
                    bool btn_en = !is_soon && !st->busy;
                    CLAY(CLAY_IDI("ModSrcFeatRow", (uint32_t)fi), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 12, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY(CLAY_IDI("ModSrcFeatInfo", (uint32_t)fi), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 3 }
                        }) {
                            CLAY(CLAY_IDI("ModSrcFeatTitleRow", (uint32_t)fi), {
                                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                            }) {
                                CLAY_TEXT(c_str(fe->title), CLAY_TEXT_CONFIG({
                                    .fontId = 1, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                                }));
                                CLAY(CLAY_IDI("ModSrcFeatTier", (uint32_t)fi), {
                                    .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(17) }, .padding = { 6, 6, 0, 0 }, .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER } },
                                    .backgroundColor = c_col(is_off ? pill_in_bg : pill_pt_bg),
                                    .cornerRadius = CLAY_CORNER_RADIUS(3)
                                }) {
                                    CLAY_TEXT(c_str(tier_lbl), CLAY_TEXT_CONFIG({
                                        .fontId = 1, .fontSize = 10, .textColor = c_col(is_off ? pill_in_fg : pill_pt_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                                    }));
                                }
                                CLAY(CLAY_IDI("ModSrcFeatPill", (uint32_t)fi), {
                                    .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(17) }, .padding = { 6, 6, 0, 0 }, .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER } },
                                    .backgroundColor = c_col(stat_bg),
                                    .cornerRadius = CLAY_CORNER_RADIUS(3)
                                }) {
                                    CLAY_TEXT(c_str(stat_lbl), CLAY_TEXT_CONFIG({
                                        .fontId = 1, .fontSize = 10, .textColor = c_col(stat_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                                    }));
                                }
                            }
                            if (fe->description[0]) {
                                CLAY_TEXT(c_str(fe->description),
                                          CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .lineHeight = 15, .textColor = c_col(pal->text_secondary) }));
                            }
                        }
                        build_zc_btn("BtnFeatAct", (uint32_t)fi, btn_lbl, btn_style,
                                     btn_en, 108.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark,
                                     on_click_featured_action, &s_feat_row_ctx[fi]);
                    }
                }
            }
        }

        /* Card 2: Companion Tool (Standalone — Not a Mod) */
        CLAY(CLAY_ID("ModSrcCardTools"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 14, 14, 11, 11 },
                .childGap = 8
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("COMPANION TOOL (STANDALONE - NOT A MOD)"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ModSrcSep2"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            CLAY(CLAY_ID("ModSrcZPRow"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 12, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ModSrcZPInfo"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 3 }
                }) {
                    CLAY(CLAY_ID("ModSrcZPTitleRow"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY_TEXT(CLAY_STRING("ZuPather"), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                        CLAY(CLAY_ID("ModSrcZPPill"), {
                            .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(17) }, .padding = { 6, 6, 0, 0 }, .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = c_col(zp_inst ? pill_ok_bg : pill_tl_bg),
                            .cornerRadius = CLAY_CORNER_RADIUS(3)
                        }) {
                            CLAY_TEXT(c_str(zp_inst ? "Installed" : "Standalone Tool"), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 10, .textColor = c_col(zp_inst ? pill_ok_fg : pill_tl_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                    }
                    CLAY_TEXT(CLAY_STRING("Vector path editor & asset composer installed separately in extras/tools/ZuPather/."),
                              CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .lineHeight = 15, .textColor = c_col(pal->text_secondary) }));
                }
                build_zc_btn("BtnModSrcZP", 0, zp_inst ? "Open / Launch..." : "Install...", ZL_BTN_NEUTRAL, true,
                             112.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_open_zupather, st);
            }
        }

        /* Card 3: Custom Local / Offline Mod or Patch */
        CLAY(CLAY_ID("ModSrcCardLocal"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 14, 14, 11, 11 },
                .childGap = 8
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("CUSTOM LOCAL / OFFLINE MOD OR PATCH"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ModSrcSep3"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            CLAY_TEXT(CLAY_STRING("Install any custom mod or patch from a local archive (.zip, .rar, .7z, .tar) or extracted folder."),
                      CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .lineHeight = 15, .textColor = c_col(pal->text_secondary) }));
            CLAY(CLAY_ID("ModSrcLocalBtns"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
            }) {
#ifdef ZL_MOBILE_UI
                build_zc_btn("BtnPickModUnified", 0, "Browse Local File / Folder...", ZL_BTN_NEUTRAL, true,
                             0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_pick_mod_unified, st);
#else
                build_zc_btn("BtnPickModArch", 0, "Select Archive...", ZL_BTN_NEUTRAL, true,
                             0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_pick_mod_archive, st);
                build_zc_btn("BtnPickModFolder", 0, "Select Folder...", ZL_BTN_NEUTRAL, true,
                             0.0f, ZL_UI_MODAL_BTN_H, true, 12, pal, dark, on_click_pick_mod_dir, st);
#endif
            }
        }

        CLAY(CLAY_ID("ModSrcFoot"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
        }) {
            CLAY(CLAY_ID("ModSrcFootSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnModSrcCancel", 0, "Close", ZL_BTN_NEUTRAL, true,
                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
        }
    } else if (st->modal == ZL_MODAL_MOD_CONFIRM) {
        CLAY_TEXT(CLAY_STRING("Confirm Mod / Patch Installation"), CLAY_TEXT_CONFIG({
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_primary)
        }));
        CLAY_TEXT(c_str(st->mod_probe.outcome == ZL_PROBE_DIRECT_VALID
            ? "Valid package structure detected directly at selected source."
            : "Root did not match directly; found valid candidate(s) 1 level up/down. Confirm target:"),
            CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary) }));
        CLAY(CLAY_ID("ModCfmCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 12, 12, 10, 10 },
                .childGap = 8
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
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
                CLAY(CLAY_ID("ModKindLbl"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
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
                         146.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_mod_confirm_install, st);
        }
    } else if (st->modal == ZL_MODAL_ZULUXER_INSTALL) {
        static char s_zlx_src_note[320];
        static char s_zlx_mjz_note[320];
        static char s_zlx_res_disp[128];
        bool is_full_game = st->zlx_opts.full_game;
        bool use_local = st->zlx_opts.from_local_file;
        char mjz_p[ZL_PATH_MAX], mjz_err[192];
        bool mjz_ok = zl_validate_luxor_source(st->zlx_opts.luxor_path, mjz_p, sizeof(mjz_p), mjz_err, sizeof(mjz_err));
        bool can_go = mjz_ok && (!use_local || st->zlx_opts.local_pkg_path[0] != '\0');

        if (is_full_game) {
            snprintf(s_zlx_res_disp, sizeof(s_zlx_res_disp), "1200x675 - Zuma Luxor Enhanced (16:9 HD) [Locked]");
        } else if (st->zc_res_preset == 0 || st->zlx_opts.target_w == 640) {
            snprintf(s_zlx_res_disp, sizeof(s_zlx_res_disp), "1. Vanilla Default (640x480)");
        } else if (st->zc_res_preset == 1 || st->zlx_opts.target_w == 1200) {
            snprintf(s_zlx_res_disp, sizeof(s_zlx_res_disp), "2. Zuma Luxor Enhanced Standard (1200x675)");
        } else {
            snprintf(s_zlx_res_disp, sizeof(s_zlx_res_disp), "3. Full HD Widescreen (1920x1080)");
        }

        if (use_local) {
            if (st->zlx_opts.local_pkg_path[0]) {
                snprintf(s_zlx_src_note, sizeof(s_zlx_src_note), "Local: %s", zl_path_basename(st->zlx_opts.local_pkg_path));
            } else {
                snprintf(s_zlx_src_note, sizeof(s_zlx_src_note), "Click 'Local File...' to choose .apk / .zip / .exe / .AppImage");
            }
        } else {
            snprintf(s_zlx_src_note, sizeof(s_zlx_src_note), "Online: latest public ZuLuxer release (GitHub / GitLab).");
        }
        snprintf(s_zlx_mjz_note, sizeof(s_zlx_mjz_note), "%s",
                 mjz_err[0] ? mjz_err : "Select Luxor folder or data.mjz file.");

        CLAY(CLAY_ID("ZLXHdrModal"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
        }) {
            CLAY_TEXT(CLAY_STRING("Install ZuLuxer / Zuma Luxor Enhanced"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_primary)
            }));
            CLAY_TEXT(CLAY_STRING("Patches isolated Vanilla staging cleanly into extras/patch/ & extras/mods/."),
                      CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
        }

        CLAY(CLAY_ID("ZLXEditorBox"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 12, 12, 10, 10 },
                .childGap = 7
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("INSTALL CONFIGURATION"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ZLXEdSep"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                .backgroundColor = c_col(pal->card_border)
            }) {}

            CLAY(CLAY_ID("ZLXRowMode"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLXLblMode"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Mode:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                build_zc_btn("BtnZlxModeFG", 0, "Full-Game", is_full_game ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_mode_fullgame, st);
                build_zc_btn("BtnZlxModePO", 0, "Patch-Only", !is_full_game ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_mode_patchonly, st);
            }

            CLAY(CLAY_ID("ZLXRowRes"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLXLblRes"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Resolution:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                render_combobox("ZLXComboRes", s_zlx_res_disp, is_full_game, st->open_zc_combo == 1, pal, dark, on_click_zc_combo_res, st);
            }

            CLAY(CLAY_ID("ZLXRowSrc"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLXLblSrc"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Source:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                build_zc_btn("BtnZlxSrcNet", 0, "Online Latest", !use_local ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zlx_src_online, st);
                build_zc_btn("BtnZlxSrcLoc", 0, "Local File...", use_local ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zlx_src_local, st);
            }

            CLAY(CLAY_ID("ZLXSrcInfoBox"), {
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
                CLAY_TEXT(c_str(s_zlx_src_note), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
            }

            CLAY(CLAY_ID("ZLXRowMjz"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLXLblMjz"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Luxor Data:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                build_zc_btn("BtnZlxPickDir", 0, "Luxor Folder...", ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zlx_pick_luxor_dir, st);
                build_zc_btn("BtnZlxPickMjz", 0, "data.mjz File...", ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zlx_pick_luxor_mjz, st);
            }

            CLAY(CLAY_ID("ZLXMjzInfoBox"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) },
                    .padding = { 8, 8, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(dir_box_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(3),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(mjz_ok ? 0x22C55EFFu : 0xD97706FFu) },
                .clip = { .horizontal = true }
            }) {
                CLAY_TEXT(c_str(s_zlx_mjz_note), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 11,
                    .textColor = c_col(mjz_ok ? 0x22C55EFFu : 0xF59E0BFFu),
                    .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
        }

        CLAY(CLAY_ID("ZLXFooter"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .x = CLAY_ALIGN_X_RIGHT, .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            CLAY(CLAY_ID("ZLXFootSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnZlxCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true, 88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
            build_zc_btn("BtnZlxInstall", 0, use_local ? "Install from File" : "Download & Install",
                         can_go ? ZL_BTN_PRIMARY_GREEN : ZL_BTN_NEUTRAL,
                         can_go, 156.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zlx_install_go, st);
        }
    } else if (st->modal == ZL_MODAL_ZC_INSTALL) {
        static char s_src_note[320];
        static char s_res_disp[128];
        bool is_lite = st->zc_opts.is_lite;
        bool is_full_game = st->zc_opts.full_game;
        bool off_sph = is_full_game ? true : st->zc_opts.official_spheres;
        bool use_local = st->zc_opts.from_local_file;

        if (is_full_game) {
            snprintf(s_res_disp, sizeof(s_res_disp), "1200x675 - Zuma Compleluxe (16:9 HD) [Locked]");
        } else if (st->zc_res_preset == 0 || st->zc_opts.target_w == 640) {
            snprintf(s_res_disp, sizeof(s_res_disp), "1. Vanilla Default (640x480)");
        } else if (st->zc_res_preset == 1 || st->zc_opts.target_w == 1200) {
            snprintf(s_res_disp, sizeof(s_res_disp), "2. Zuma Compleluxe Standard (1200x675)");
        } else {
            snprintf(s_res_disp, sizeof(s_res_disp), "3. Full HD Widescreen (1920x1080)");
        }
        const char *sph_disp = is_full_game
            ? "Zuma Compleluxe Standard Assets [Locked]"
            : (off_sph ? "1. Official Handcrafted Extra Spheres [Default]"
                       : "2. Legacy Algorithmic Color Transformation (LUT)");

        if (use_local) {
            if (st->zc_opts.local_pkg_path[0]) {
                snprintf(s_src_note, sizeof(s_src_note), "Local: %s", zl_path_basename(st->zc_opts.local_pkg_path));
            } else {
                snprintf(s_src_note, sizeof(s_src_note), "Click 'Local File...' to choose .apk / .zip / .exe / .AppImage");
            }
        } else {
            snprintf(s_src_note, sizeof(s_src_note),
                     is_lite
                         ? "Online: latest public ZuCompleluxe Lite release (GitHub / GitLab)."
                         : "Online: latest public ZuCompleluxe Full release (GitHub / GitLab).");
        }

        CLAY(CLAY_ID("ZCHdrModal"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
        }) {
            CLAY_TEXT(CLAY_STRING("Install ZuCompleluxe / Zuma Compleluxe"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_primary)
            }));
            CLAY_TEXT(CLAY_STRING("Patches isolated Vanilla staging cleanly into extras/patch/ & extras/mods/."),
                      CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
        }

        CLAY(CLAY_ID("ZCEditorBox"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 12, 12, 10, 10 },
                .childGap = 7
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("INSTALL CONFIGURATION"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ZCEdSep"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                .backgroundColor = c_col(pal->card_border)
            }) {}

            CLAY(CLAY_ID("ZCRowEdition"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZCLblEd"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Edition:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                build_zc_btn("BtnZcEdLite", 0, "ZuCompleluxe Lite", is_lite ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_ed_lite, st);
                build_zc_btn("BtnZcEdFull", 0, "ZuCompleluxe (Full)", !is_lite ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_ed_full, st);
            }

            CLAY(CLAY_ID("ZCRowMode"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZCLblMode"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Mode:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                build_zc_btn("BtnZcModeFG", 0, "Full-Game", is_full_game ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_mode_fullgame, st);
                build_zc_btn("BtnZcModePO", 0, "Patch-Only", !is_full_game ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_mode_patchonly, st);
            }

            CLAY(CLAY_ID("ZCRowRes"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZCLblRes"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Resolution:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                render_combobox("ZCComboRes", s_res_disp, is_full_game, st->open_zc_combo == 1, pal, dark, on_click_zc_combo_res, st);
            }

            CLAY(CLAY_ID("ZCRowSph"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZCLblSph"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Ball Spheres:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                render_combobox("ZCComboSph", sph_disp, is_full_game, st->open_zc_combo == 2, pal, dark, on_click_zc_combo_sph, st);
            }

            CLAY(CLAY_ID("ZCRowSrc"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZCLblSrc"), { .layout = { .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_FIXED(20) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Source:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                build_zc_btn("BtnZcSrcNet", 0, "Online Latest", !use_local ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_src_online, st);
                build_zc_btn("BtnZcSrcLoc", 0, "Local File...", use_local ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                             true, 0.0f, 24.0f, true, 11, pal, dark, on_click_zc_src_local, st);
            }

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
                    .textColor = c_col(pal->text_secondary),
                    .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
        }

        bool can_start = use_local
            ? (st->zc_opts.local_pkg_path[0] != '\0')
            : true;
        CLAY(CLAY_ID("ZcGoRow"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8 }
        }) {
            CLAY(CLAY_ID("ZcGoSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnZcClose", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
            build_zc_btn("BtnZcStart", 0, "Install Now", ZL_BTN_PRIMARY_GREEN, can_start,
                         116.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zc_start, st);
        }

        if (st->open_zc_combo != 0) {
            CLAY(CLAY_ID("ZCDropComboBg"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_PARENT, .zIndex = 115 },
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) } }
            }) {
                Clay_OnHover(on_click_close_zc_combo, st);
            }
            Clay_ElementId anc = (st->open_zc_combo == 1) ? CLAY_ID("ZCComboRes") : CLAY_ID("ZCComboSph");
            Clay_ElementData aed = Clay_GetElementData(anc);
            float dd_w = (aed.found && aed.boundingBox.width > 100.0f) ? aed.boundingBox.width : 320.0f;
            uint32_t dd_bg = dark ? 0x20242CFFu : 0xFFFFFFFFu;
            uint32_t dd_sel = dark ? 0x2D3C55FFu : 0xD7E6FCFFu;
            CLAY(CLAY_ID("ZCDropdownPopup"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_FIXED(dd_w), CLAY_SIZING_FIT(24) },
                    .padding = { 2, 2, 2, 2 },
                    .childGap = 1
                },
                .backgroundColor = c_col(dd_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_blue) },
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_ELEMENT_WITH_ID,
                    .parentId = anc.id,
                    .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_LEFT_BOTTOM },
                    .offset = { 0, 1 },
                    .zIndex = 120
                }
            }) {
                if (st->open_zc_combo == 1) {
                    const char *r_opts[3] = {
                        "1. Vanilla Default (640x480)",
                        "2. Zuma Compleluxe Standard (1200x675)",
                        "3. Full HD Widescreen (1920x1080)"
                    };
                    void (*r_cbs[3])(Clay_ElementId, Clay_PointerData, void *) = {
                        on_click_zc_res_640, on_click_zc_res_1200, on_click_zc_res_1920
                    };
                    for (int ri = 0; ri < 3; ++ri) {
                        Clay_ElementId oid = CLAY_IDI("ZCROpt", (uint32_t)ri);
                        bool hi = (st->zc_res_preset == ri) || Clay_PointerOver(oid);
                        CLAY(oid, {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) }, .padding = { 8, 8, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = hi ? c_col(dd_sel) : (Clay_Color){ 0, 0, 0, 0 }
                        }) {
                            Clay_OnHover(r_cbs[ri], st);
                            CLAY_TEXT(c_str(r_opts[ri]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                } else {
                    const char *s_opts[2] = {
                        "1. Official Handcrafted Extra Spheres [Default]",
                        "2. Legacy Algorithmic Color Transformation (LUT)"
                    };
                    void (*s_cbs[2])(Clay_ElementId, Clay_PointerData, void *) = {
                        on_click_zc_sph_official, on_click_zc_sph_legacy
                    };
                    for (int si = 0; si < 2; ++si) {
                        Clay_ElementId oid = CLAY_IDI("ZCSOpt", (uint32_t)si);
                        bool sel = (si == 0) ? st->zc_opts.official_spheres : !st->zc_opts.official_spheres;
                        bool hi = sel || Clay_PointerOver(oid);
                        CLAY(oid, {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) }, .padding = { 8, 8, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = hi ? c_col(dd_sel) : (Clay_Color){ 0, 0, 0, 0 }
                        }) {
                            Clay_OnHover(s_cbs[si], st);
                            CLAY_TEXT(c_str(s_opts[si]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                }
            }
        }
    } else if (st->modal == ZL_MODAL_GITHUB || st->modal == ZL_MODAL_GITLAB) {
        int prov = (st->modal == ZL_MODAL_GITLAB) ? ZL_PROV_GITLAB : ZL_PROV_GITHUB;
        bool conn = (prov == ZL_PROV_GITLAB) ? st->auth.gl_connected : st->auth.gh_connected;
        bool rep_ok = (prov == ZL_PROV_GITLAB) ? st->auth.gl_repo_ok : st->auth.gh_repo_ok;
        bool busy = st->repo_busy[prov];
        static char s_tok_masked[128];
        size_t tlen = strlen(st->repo_token_input);
        size_t mlen = tlen > 90 ? 90 : tlen;
        for (size_t i = 0; i < mlen; ++i) s_tok_masked[i] = '*';
        s_tok_masked[mlen] = '\0';
        bool caret_on = (((int)(st->caret_anim_t * 2.0f) % 2) == 0);
        uint32_t r_card_bg = dark ? 0x1A202CFFu : 0xFFFFFFFFu;
        uint32_t r_card_bd = dark ? 0x303A4EFFu : 0xD4DCE8FFu;

        CLAY(CLAY_ID("ZCRepoHdr"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 3 }
        }) {
            CLAY_TEXT(c_str(prov == ZL_PROV_GITLAB ? "Connect to GitLab" : "Connect to GitHub"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY_TEXT(c_str(prov == ZL_PROV_GITLAB
                ? "Save a GitLab session for Full beta-tester downloads & updates."
                : "Save a GitHub session for Full beta-tester downloads & updates."),
                CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
        }

        CLAY(CLAY_ID("ZCRepoCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .padding = { 14, 14, 12, 12 },
                .childGap = 8
            },
            .backgroundColor = c_col(r_card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(8),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(r_card_bd) }
        }) {
            uint32_t st_col = conn ? (rep_ok ? pal->text_accent_green : pal->text_accent_amber) : pal->text_primary;
            CLAY_TEXT(c_str(st->repo_status[prov]), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 13, .textColor = c_col(st_col), .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
            CLAY_TEXT(c_str(st->repo_detail[prov]), CLAY_TEXT_CONFIG({
                .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
            }));
            if (!conn) {
                CLAY(CLAY_ID("ZCRepoTokRow"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                }) {
                    CLAY_TEXT(CLAY_STRING("Token:"), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary)
                    }));
                    CLAY(CLAY_ID("ZCRepoTokBox"), {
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
                            CLAY_TEXT(c_str(caret_on ? "| Paste token (Ctrl+V or click Paste)..." : "  Paste token (Ctrl+V or click Paste)..."), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                    }
                    build_zc_btn("ZCRepoTokPaste", 0, "Paste", ZL_BTN_NEUTRAL, !busy,
                                 60.0f, 26.0f, false, 11, pal, dark, on_click_repo_paste, st);
                }
            }
        }

        CLAY(CLAY_ID("ZCRepoBtns"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(30) }, .childGap = 10, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            build_zc_btn("ZCRepoPriBtn", 0,
                         busy ? "Working..." : (conn ? "Verify Access" : "Verify & Connect"),
                         ZL_BTN_PRIMARY_BLUE, !busy, 178.0f, 30.0f, false, 12, pal, dark, on_click_repo_pri, st);
            build_zc_btn("ZCRepoSecBtn", 0,
                         busy ? "Wait..." : (conn ? "Disconnect" : "Open Token Page"),
                         conn ? ZL_BTN_DANGER : ZL_BTN_NEUTRAL, !busy, 0.0f, 30.0f, true, 12, pal, dark, on_click_repo_sec, st);
            build_zc_btn("ZCRepoCloseBtn", 0, busy ? "Wait" : "Close", ZL_BTN_NEUTRAL, !busy,
                         96.0f, 30.0f, false, 12, pal, dark, on_click_repo_close, st);
        }
    } else if (st->modal == ZL_MODAL_UPDATES) {
        static char s_zl_hdr[160], s_zl_sub[320], s_zl_pill[48];
        static char s_zc_title[96], s_zc_sub[256], s_zc_pill[40];
        static char s_zp_title[96], s_zp_sub[256], s_zp_pill[40];
        static char s_zx_title[96], s_zx_sub[256], s_zx_pill[40];
        const ZlReleaseInfo *rl = &st->updates.launcher;
        const ZlReleaseInfo *rz = &st->updates.compleluxe;
        const ZlZuPatherInfo *zp = &st->updates.zupather;
        const ZlReleaseInfo *rx = &st->updates.zuluxer;

        uint32_t pill_green_bg = dark ? 0x1E3A28FFu : 0xDCFCE7FFu;
        uint32_t pill_green_fg = dark ? 0x7EE787FFu : 0x166534FFu;
        uint32_t pill_blue_bg  = dark ? 0x1B314EFFu : 0xDBEAFEFFu;
        uint32_t pill_blue_fg  = dark ? 0x79C0FFFFu : 0x1D4ED8FFu;
        uint32_t pill_amber_bg = dark ? 0x3D2E14FFu : 0xFEF3C7FFu;
        uint32_t pill_amber_fg = dark ? 0xF2CC60FFu : 0x92400EFFu;
        uint32_t pill_dim_bg   = dark ? 0x262B36FFu : 0xE2E8F0FFu;
        uint32_t pill_dim_fg   = dark ? 0x9AA2B2FFu : 0x475569FFu;
        uint32_t div_col       = dark ? 0x2B313EFFu : 0xE2E7F0FFu;

        uint32_t zl_pill_bg = pill_dim_bg, zl_pill_fg = pill_dim_fg;
        uint32_t zc_pill_bg = pill_dim_bg, zc_pill_fg = pill_dim_fg;
        uint32_t zp_pill_bg = pill_dim_bg, zp_pill_fg = pill_dim_fg;
        uint32_t zx_pill_bg = pill_amber_bg, zx_pill_fg = pill_amber_fg;

        snprintf(s_zc_title, sizeof(s_zc_title), "%s",
                 st->updates.installed_zc_valid
                     ? (st->updates.installed_zc_is_lite ? "ZuCompleluxe Lite" : "ZuCompleluxe (Full)")
                     : "ZuCompleluxe");
        snprintf(s_zp_title, sizeof(s_zp_title), "ZuPather");
        snprintf(s_zx_title, sizeof(s_zx_title), "ZuLuxer");

        if (st->updates.checking) {
            snprintf(s_zl_hdr, sizeof(s_zl_hdr), "ZuLauncher (" ZL_VERSION_STR ")");
            snprintf(s_zl_pill, sizeof(s_zl_pill), "Checking...");
            zl_pill_bg = pill_blue_bg; zl_pill_fg = pill_blue_fg;
            snprintf(s_zl_sub, sizeof(s_zl_sub), "Querying GitHub & GitLab Releases...");

            snprintf(s_zc_pill, sizeof(s_zc_pill), "Checking");
            snprintf(s_zc_sub, sizeof(s_zc_sub), "Checking Full / Lite edition...");

            snprintf(s_zp_pill, sizeof(s_zp_pill), "Checking");
            snprintf(s_zp_sub, sizeof(s_zp_sub), "Checking latest path editor release...");

            snprintf(s_zx_pill, sizeof(s_zx_pill), "Checking");
            zx_pill_bg = pill_dim_bg; zx_pill_fg = pill_dim_fg;
            snprintf(s_zx_sub, sizeof(s_zx_sub), "Zuma Luxor Enhanced - checking upstream...");
        } else {
            /* Primary: ZuLauncher */
            snprintf(s_zl_hdr, sizeof(s_zl_hdr), "ZuLauncher (" ZL_VERSION_STR ")");
            if (rl->update_available) {
                snprintf(s_zl_pill, sizeof(s_zl_pill), "Update Available");
                zl_pill_bg = pill_green_bg; zl_pill_fg = pill_green_fg;
                snprintf(s_zl_sub, sizeof(s_zl_sub), "New version %.32s ready (%s).",
                         rl->tag, rl->asset_name[0] ? rl->asset_name : "ready to self-update");
            } else if (rl->has_release) {
                snprintf(s_zl_pill, sizeof(s_zl_pill), "Up to date");
                zl_pill_bg = pill_green_bg; zl_pill_fg = pill_green_fg;
                snprintf(s_zl_sub, sizeof(s_zl_sub), "You are running the latest release (%.32s).", rl->tag);
            } else {
                snprintf(s_zl_pill, sizeof(s_zl_pill), "Local Build");
                zl_pill_bg = pill_dim_bg; zl_pill_fg = pill_dim_fg;
                snprintf(s_zl_sub, sizeof(s_zl_sub), "%s",
                         rl->err[0] ? rl->err : "No upstream release published yet (local " ZL_VERSION_STR " build).");
            }

            /* Secondary 1: ZuCompleluxe */
            if (st->updates.installed_zc_valid) {
                const char *itag = st->updates.installed_zc_tag[0] ? st->updates.installed_zc_tag : "installed";
                if (rz->update_available) {
                    snprintf(s_zc_pill, sizeof(s_zc_pill), "Update");
                    zc_pill_bg = pill_green_bg; zc_pill_fg = pill_green_fg;
                    snprintf(s_zc_sub, sizeof(s_zc_sub), "%.24s -> %.24s available (%s).",
                             itag, rz->tag, rz->asset_name[0] ? rz->asset_name : "extras/ update");
                } else if (rz->has_release) {
                    snprintf(s_zc_pill, sizeof(s_zc_pill), "Up to date");
                    zc_pill_bg = pill_green_bg; zc_pill_fg = pill_green_fg;
                    snprintf(s_zc_sub, sizeof(s_zc_sub), "Installed %.24s | synchronized with %.24s.", itag, rz->tag);
                } else {
                    snprintf(s_zc_pill, sizeof(s_zc_pill), "Installed");
                    zc_pill_bg = pill_dim_bg; zc_pill_fg = pill_dim_fg;
                    snprintf(s_zc_sub, sizeof(s_zc_sub), "Installed %.24s | %s",
                             itag, rz->err[0] ? rz->err : "unable to check upstream.");
                }
            } else {
                snprintf(s_zc_pill, sizeof(s_zc_pill), "Not installed");
                zc_pill_bg = pill_dim_bg; zc_pill_fg = pill_dim_fg;
                if (rz->has_release) {
                    snprintf(s_zc_sub, sizeof(s_zc_sub), "Latest: %.24s | not installed in extras/.", rz->tag);
                } else {
                    snprintf(s_zc_sub, sizeof(s_zc_sub), "%s",
                             rz->err[0] ? rz->err : "Not installed in extras/.");
                }
            }

            /* Secondary 2: ZuPather */
#ifdef ZL_MOBILE_UI
            snprintf(s_zp_pill, sizeof(s_zp_pill), "Desktop Tool");
            zp_pill_bg = pill_blue_bg; zp_pill_fg = pill_blue_fg;
            if (zp->release.has_release) {
                snprintf(s_zp_sub, sizeof(s_zp_sub), "Path Editor (Windows/Linux) | Latest %.24s.", zp->release.tag);
            } else {
                snprintf(s_zp_sub, sizeof(s_zp_sub), "Path Editor (Windows/Linux) | view releases online.");
            }
#else
            if (zp->installed_locally) {
                const char *zptag = zp->installed_tag[0] ? zp->installed_tag : "installed";
                if (zp->release.update_available && zp->release.has_release) {
                    snprintf(s_zp_pill, sizeof(s_zp_pill), "Update");
                    zp_pill_bg = pill_green_bg; zp_pill_fg = pill_green_fg;
                    snprintf(s_zp_sub, sizeof(s_zp_sub), "%.24s -> %.24s available.", zptag, zp->release.tag);
                } else if (zp->release.has_release) {
                    snprintf(s_zp_pill, sizeof(s_zp_pill), "Up to date");
                    zp_pill_bg = pill_green_bg; zp_pill_fg = pill_green_fg;
                    snprintf(s_zp_sub, sizeof(s_zp_sub), "Installed %.24s in extras/tools/ZuPather/.", zptag);
                } else {
                    snprintf(s_zp_pill, sizeof(s_zp_pill), "Path Editor");
                    zp_pill_bg = pill_blue_bg; zp_pill_fg = pill_blue_fg;
                    snprintf(s_zp_sub, sizeof(s_zp_sub), "Installed %.24s | %s",
                             zptag, zp->release.err[0] ? zp->release.err : "unable to check upstream.");
                }
            } else {
                snprintf(s_zp_pill, sizeof(s_zp_pill), "Not installed");
                zp_pill_bg = pill_dim_bg; zp_pill_fg = pill_dim_fg;
                if (zp->release.has_release) {
                    snprintf(s_zp_sub, sizeof(s_zp_sub), "Latest %.24s | standalone path editor.", zp->release.tag);
                } else {
                    snprintf(s_zp_sub, sizeof(s_zp_sub), "Standalone path editor (not installed).");
                }
            }
#endif

            /* Secondary 3: ZuLuxer */
            if (st->updates.zuluxer_coming_soon || !rx->has_release) {
                snprintf(s_zx_pill, sizeof(s_zx_pill), "Coming Soon");
                zx_pill_bg = pill_amber_bg; zx_pill_fg = pill_amber_fg;
                snprintf(s_zx_sub, sizeof(s_zx_sub), "Zuma Luxor Enhanced | Partnered mod/patch (upcoming).");
            } else if (st->updates.installed_zuluxer_valid) {
                const char *xtag = st->updates.installed_zuluxer_tag[0] ? st->updates.installed_zuluxer_tag : "installed";
                if (rx->update_available) {
                    snprintf(s_zx_pill, sizeof(s_zx_pill), "Update");
                    zx_pill_bg = pill_green_bg; zx_pill_fg = pill_green_fg;
                    snprintf(s_zx_sub, sizeof(s_zx_sub), "Zuma Luxor Enhanced | %.24s -> %.24s.", xtag, rx->tag);
                } else {
                    snprintf(s_zx_pill, sizeof(s_zx_pill), "Up to date");
                    zx_pill_bg = pill_green_bg; zx_pill_fg = pill_green_fg;
                    snprintf(s_zx_sub, sizeof(s_zx_sub), "Zuma Luxor Enhanced | %.24s.", xtag);
                }
            } else {
                snprintf(s_zx_pill, sizeof(s_zx_pill), "Available");
                zx_pill_bg = pill_green_bg; zx_pill_fg = pill_green_fg;
                snprintf(s_zx_sub, sizeof(s_zx_sub), "Zuma Luxor Enhanced | Latest %.24s.", rx->tag);
            }
        }

        bool zl_can_upd = !st->updates.checking && rl->update_available && rl->browser_url[0] != '\0';
        bool zc_can_upd = !st->updates.checking && st->updates.installed_zc_valid && rz->update_available && rz->browser_url[0] != '\0';
        bool zc_show_inst = !st->updates.checking && !st->updates.installed_zc_valid;
#ifndef ZL_MOBILE_UI
        bool zp_can_dl = !st->updates.checking && zp->release.has_release && zp->release.browser_url[0] != '\0' &&
                         (!zp->installed_locally || zp->release.update_available);
#endif
        bool zx_can_open = !st->updates.checking && !st->updates.zuluxer_coming_soon && rx->has_release;

        CLAY(CLAY_ID("ZLUpdHdr"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
        }) {
            CLAY_TEXT(CLAY_STRING("Software Updates"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY_TEXT(CLAY_STRING("Primary launcher updates and secondary ecosystem packages."), CLAY_TEXT_CONFIG({
                .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
        }

        /* Primary Card: ZuLauncher Self-Update ONLY */
        CLAY(CLAY_ID("ZLUpdPriCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 12, 12, 9, 10 },
                .childGap = 7
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(rl->update_available ? pal->text_accent_blue : pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("ZULAUNCHER - PRIMARY"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 10, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
            CLAY(CLAY_ID("ZLUpdPriDiv"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                .backgroundColor = c_col(div_col)
            }) {}
            CLAY(CLAY_ID("ZLUpdPriRow"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = 10,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                }
            }) {
                CLAY(CLAY_ID("ZLUpdPriInfo"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 3 }
                }) {
                    CLAY(CLAY_ID("ZLUpdPriTitleRow"), {
                        .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY_TEXT(c_str(s_zl_hdr), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 13,
                            .textColor = c_col(rl->update_available ? pal->text_accent_green : pal->text_primary),
                            .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                        CLAY(CLAY_ID("ZLUpdPriPill"), {
                            .layout = { .padding = { 6, 6, 1, 1 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = c_col(zl_pill_bg), .cornerRadius = CLAY_CORNER_RADIUS(4)
                        }) {
                            CLAY_TEXT(c_str(s_zl_pill), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 10, .textColor = c_col(zl_pill_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                    }
                    CLAY_TEXT(c_str(s_zl_sub), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                    }));
                }
                if (zl_can_upd) {
                    build_zc_btn("BtnUpdPriSelf", 0, "Update Now", ZL_BTN_PRIMARY_BLUE, true,
                                 98.0f, 26.0f, false, 11, pal, dark, on_click_upd_launcher, st);
                }
            }
        }

        /* Single Grouped Secondary Card: ZuCompleluxe, ZuPather, ZuLuxer */
        CLAY(CLAY_ID("ZLUpdSecCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 12, 12, 9, 8 },
                .childGap = 6
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("ECOSYSTEM PACKAGES & TOOLS (SECONDARY)"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 10, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
            CLAY(CLAY_ID("ZLUpdSecDiv0"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                .backgroundColor = c_col(div_col)
            }) {}

            /* Row 1: ZuCompleluxe */
            CLAY(CLAY_ID("ZLUpdRowZC"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 0, 0, 2, 2 }, .childGap = 10, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLUpdRowZCInfo"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
                }) {
                    CLAY(CLAY_ID("ZLUpdZCTitleRow"), {
                        .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY_TEXT(c_str(s_zc_title), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 12,
                            .textColor = c_col(zc_can_upd ? pal->text_accent_green : pal->text_primary),
                            .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                        CLAY(CLAY_ID("ZLUpdZCPill"), {
                            .layout = { .padding = { 5, 5, 1, 1 } },
                            .backgroundColor = c_col(zc_pill_bg), .cornerRadius = CLAY_CORNER_RADIUS(4)
                        }) {
                            CLAY_TEXT(c_str(s_zc_pill), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 9, .textColor = c_col(zc_pill_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                    }
                    CLAY_TEXT(c_str(s_zc_sub), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                    }));
                }
                if (zc_can_upd) {
                    build_zc_btn("BtnUpdZC", 0, "Update", ZL_BTN_PRIMARY_BLUE, true,
                                 88.0f, 24.0f, false, 11, pal, dark, on_click_upd_zc, st);
                } else if (zc_show_inst) {
                    build_zc_btn("BtnUpdZCInst", 0, "Install...", ZL_BTN_NEUTRAL, !st->busy,
                                 88.0f, 24.0f, false, 11, pal, dark, on_click_upd_install_zc, st);
                } else {
                    build_zc_btn("BtnUpdZCIdle", 0, st->updates.checking ? "Checking" : "Up to date", ZL_BTN_NEUTRAL, false,
                                 88.0f, 24.0f, false, 11, pal, dark, NULL, st);
                }
            }

            CLAY(CLAY_ID("ZLUpdSecDiv1"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                .backgroundColor = c_col(div_col)
            }) {}

            /* Row 2: ZuPather */
            CLAY(CLAY_ID("ZLUpdRowZP"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 0, 0, 2, 2 }, .childGap = 10, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLUpdRowZPInfo"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
                }) {
                    CLAY(CLAY_ID("ZLUpdZPTitleRow"), {
                        .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY_TEXT(c_str(s_zp_title), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 12,
                            .textColor = c_col((zp->installed_locally && zp->release.update_available) ? pal->text_accent_green : pal->text_primary),
                            .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                        CLAY(CLAY_ID("ZLUpdZPPill"), {
                            .layout = { .padding = { 5, 5, 1, 1 } },
                            .backgroundColor = c_col(zp_pill_bg), .cornerRadius = CLAY_CORNER_RADIUS(4)
                        }) {
                            CLAY_TEXT(c_str(s_zp_pill), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 9, .textColor = c_col(zp_pill_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                    }
                    CLAY_TEXT(c_str(s_zp_sub), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                    }));
                }
#ifdef ZL_MOBILE_UI
                build_zc_btn("BtnUpdZPRel", 0, "Releases", ZL_BTN_NEUTRAL, true,
                             88.0f, 24.0f, false, 11, pal, dark, on_click_upd_zp_releases, st);
#else
                if (zp_can_dl) {
                    build_zc_btn("BtnUpdZP", 0, zp->installed_locally ? "Update" : "Install",
                                 zp->installed_locally ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL, !st->busy,
                                 88.0f, 24.0f, false, 11, pal, dark, on_click_upd_zp, st);
                } else {
                    build_zc_btn("BtnUpdZPIdle", 0, st->updates.checking ? "Checking" : "Up to date", ZL_BTN_NEUTRAL, false,
                                 88.0f, 24.0f, false, 11, pal, dark, NULL, st);
                }
#endif
            }

            CLAY(CLAY_ID("ZLUpdSecDiv2"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                .backgroundColor = c_col(div_col)
            }) {}

            /* Row 3: ZuLuxer */
            CLAY(CLAY_ID("ZLUpdRowZX"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 0, 0, 2, 2 }, .childGap = 10, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLUpdRowZXInfo"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
                }) {
                    CLAY(CLAY_ID("ZLUpdZXTitleRow"), {
                        .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                    }) {
                        CLAY_TEXT(c_str(s_zx_title), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 12,
                            .textColor = c_col(zx_can_open && rx->update_available ? pal->text_accent_green : pal->text_primary),
                            .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                        CLAY(CLAY_ID("ZLUpdZXPill"), {
                            .layout = { .padding = { 5, 5, 1, 1 } },
                            .backgroundColor = c_col(zx_pill_bg), .cornerRadius = CLAY_CORNER_RADIUS(4)
                        }) {
                            CLAY_TEXT(c_str(s_zx_pill), CLAY_TEXT_CONFIG({
                                .fontId = 1, .fontSize = 9, .textColor = c_col(zx_pill_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                        }
                    }
                    CLAY_TEXT(c_str(s_zx_sub), CLAY_TEXT_CONFIG({
                        .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
                    }));
                }
                if (zx_can_open) {
                    build_zc_btn("BtnUpdZXView", 0, "Releases", ZL_BTN_NEUTRAL, true,
                                 88.0f, 24.0f, false, 11, pal, dark, on_click_upd_zuluxer_open, st);
                } else {
                    build_zc_btn("BtnUpdZXSoon", 0, st->updates.checking ? "Checking" : "Soon", ZL_BTN_NEUTRAL, false,
                                 88.0f, 24.0f, false, 11, pal, dark, NULL, st);
                }
            }
        }

        /* Bottom Action Bar: Primary (ZuLauncher) actions */
        CLAY(CLAY_ID("ZLUpdBtns"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            if (zl_can_upd) {
                build_zc_btn("BtnUpdSelf", 0, "Update ZuLauncher", ZL_BTN_PRIMARY_BLUE, true,
                             138.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_upd_launcher, st);
                build_zc_btn("BtnUpdChk", 0, "Check Again", ZL_BTN_NEUTRAL, true,
                             96.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_upd_check_again, st);
            } else {
                build_zc_btn("BtnUpdChk", 0, st->updates.checking ? "Checking..." : "Check Again", ZL_BTN_PRIMARY_BLUE,
                             !st->updates.checking, 108.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_upd_check_again, st);
            }
            build_zc_btn("BtnUpdRel", 0, "ZuLauncher Releases", ZL_BTN_NEUTRAL, true,
                         142.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_upd_releases, st);
            CLAY(CLAY_ID("ZLUpdSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnUpdCls", 0, "Close", ZL_BTN_NEUTRAL, true, 72.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
        }
    } else if (st->modal == ZL_MODAL_ZUPATHER) {
        static char s_zp_hdr[160], s_zp_sub[320];
        if (st->zupather.checking) {
            snprintf(s_zp_hdr, sizeof(s_zp_hdr), "Checking latest ZuPather release...");
            snprintf(s_zp_sub, sizeof(s_zp_sub), "Querying GitHub & GitLab...");
        } else if (st->zupather.release.has_release) {
            snprintf(s_zp_hdr, sizeof(s_zp_hdr), "Latest: %.24s (%.96s)",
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
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_accent_blue)
        }));
        CLAY(CLAY_ID("ZLZPCard"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 10, 10 }, .childGap = 6 },
            .backgroundColor = c_col(pal->card_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(c_str(s_zp_hdr), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 13,
                .textColor = c_col(st->zupather.installed_locally ? pal->text_accent_green : pal->text_primary)
            }));
            CLAY_TEXT(c_str(s_zp_sub), CLAY_TEXT_CONFIG({
                .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary)
            }));
        }
        CLAY(CLAY_ID("ZLZPBtns"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            bool can_dl_zp = !st->zupather.checking && st->zupather.release.browser_url[0] && st->game_root[0];
            build_zc_btn("BtnZPDl", 0, st->zupather.installed_locally ? "Reinstall / Update" : "Download & Install",
                         ZL_BTN_PRIMARY_BLUE, can_dl_zp, 138.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zp_dl, st);
            build_zc_btn("BtnZPLaunch", 0, "Launch ZuPather", ZL_BTN_PRIMARY_GREEN,
                         st->zupather.installed_locally, 124.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zp_launch, st);
            if (st->zupather.installed_locally) {
                build_zc_btn("BtnZPRemove", 0, "Remove", ZL_BTN_DANGER, !st->busy,
                             72.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_del_zupather, st);
            }
            build_zc_btn("BtnZPRel", 0, "Releases", ZL_BTN_NEUTRAL, true, 80.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_zp_rel, st);
            CLAY(CLAY_ID("ZLZPSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnZPClose", 0, "Close", ZL_BTN_NEUTRAL, true, 70.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
        }
    } else if (st->modal == ZL_MODAL_PREFERENCES) {
        static const char *s_th_lbls[3] = { "Dark", "Light", "System Default" };
        static const char *s_up_lbls[3] = { "Off (Manual)", "Ask on Launch", "Automatic" };
        int th_idx = (st->pref_draft_theme >= 0 && st->pref_draft_theme <= 2) ? st->pref_draft_theme : ZL_THEME_SYSTEM;
        int up_idx = (st->pref_draft_upd >= 0 && st->pref_draft_upd <= 2) ? st->pref_draft_upd : 1;
        int sg = (st->pref_sel_safeguard >= 0 && st->pref_sel_safeguard < ZL_SAFEGUARD_COUNT) ? st->pref_sel_safeguard : 0;
        static char s_pref_dir[256];
        middle_ellipsize_chars(st->game_root[0] ? st->game_root : "(Not selected)", 36, s_pref_dir, sizeof(s_pref_dir));

        CLAY(CLAY_ID("ZLPrefHdr"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
        }) {
            CLAY_TEXT(CLAY_STRING("Settings & Preferences"), CLAY_TEXT_CONFIG({
                .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_primary)
            }));
            CLAY_TEXT(CLAY_STRING("Configure launcher behavior, workspace appearance, update mode, and safeguards."),
                      CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
        }

        /* Card 1: LAUNCHER & CONSOLE BEHAVIOR */
        CLAY(CLAY_ID("ZLPrefCardBeh"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 9, 10 }, .childGap = 5 },
            .backgroundColor = c_col(pal->card_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("LAUNCHER & CONSOLE BEHAVIOR"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ZLPrefSep2"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}

            CLAY(CLAY_ID("ZLPrefRemGroup"), { .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 0 } }) {
                render_checkbox_row("PrefChkRem", "PrefChkRemBox", "Remember last mod, patch & UI selections on startup",
                                    st->pref_draft_remember, !st->busy, 20.0f, pal, dark, on_click_pref_toggle_remember, st);
                CLAY(CLAY_ID("ZLPrefRemHint"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 28, 0, 0, 0 } } }) {
                    CLAY_TEXT(CLAY_STRING("Restores previously selected mod/patch profile when opening a folder"),
                              CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 10, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
            }
            CLAY(CLAY_ID("ZLPrefAutoScrGroup"), { .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 0 } }) {
                render_checkbox_row("PrefChkAutoScr", "PrefChkAutoScrBox", "Auto-scroll diagnostic console to bottom on new output",
                                    st->pref_draft_autoscroll, !st->busy, 20.0f, pal, dark, on_click_pref_toggle_autoscroll, st);
                CLAY(CLAY_ID("ZLPrefAutoScrHint"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 28, 0, 0, 0 } } }) {
                    CLAY_TEXT(CLAY_STRING("Keeps diagnostic console scrolled to newest log lines during operations"),
                              CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 10, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
            }
            CLAY(CLAY_ID("ZLPrefMinGroup"), { .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 0 } }) {
                render_checkbox_row("PrefChkMin", "PrefChkMinBox", "Minimize launcher automatically when launching Zuma Deluxe",
                                    st->pref_draft_min_launch, !st->busy, 20.0f, pal, dark, on_click_pref_toggle_min_launch, st);
                CLAY(CLAY_ID("ZLPrefMinHint"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 28, 0, 0, 0 } } }) {
                    CLAY_TEXT(CLAY_STRING("Minimizes the launcher window automatically when Zuma Deluxe starts"),
                              CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 10, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
            }
            CLAY(CLAY_ID("ZLPrefUDGroup"), { .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 0 } }) {
                render_checkbox_row("PrefChkUD", "PrefChkUDBox", "Share Vanilla userdata/ across Mod & Patch profiles",
                                    st->pref_draft_share_saves, !st->busy, 20.0f, pal, dark, on_click_pref_toggle_saves, st);
                CLAY(CLAY_ID("ZLPrefUDHint"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 28, 0, 0, 0 } } }) {
                    CLAY_TEXT(CLAY_STRING("When disabled, each mod/patch keeps isolated saves inside extras/"),
                              CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 10, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
            }
            if (st->report.has_zumatest_log) {
                CLAY(CLAY_ID("ZLPrefZTLGroup"), { .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 0 } }) {
                    render_checkbox_row("PrefChkZTL", "PrefChkZTLBox", "Enable zumatest.log Developer Mode during launch",
                                        st->pref_draft_use_ztl, !st->busy, 20.0f, pal, dark, on_click_pref_toggle_ztl, st);
                    CLAY(CLAY_ID("ZLPrefZTLHint"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 28, 0, 0, 0 } } }) {
                        CLAY_TEXT(CLAY_STRING("Detected zumatest.log in Zuma folder; toggles diagnostic logging on launch"),
                                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 10, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                    }
                }
            }
        }

        /* Card 2: WORKSPACE & ENVIRONMENT */
        CLAY(CLAY_ID("ZLPrefCardWork"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 9, 10 }, .childGap = 7 },
            .backgroundColor = c_col(pal->card_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("WORKSPACE & ENVIRONMENT"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ZLPrefSep1"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            CLAY(CLAY_ID("ZLPrefWorkRow1"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLPrefLblTh"), { .layout = { .sizing = { CLAY_SIZING_FIXED(50), CLAY_SIZING_FIXED(24) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Theme:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                CLAY(CLAY_ID("ZLPrefThWrap"), { .layout = { .sizing = { CLAY_SIZING_FIXED(136), CLAY_SIZING_FIXED(24) } } }) {
                    render_combobox("PrefComboTheme", s_th_lbls[th_idx], false, st->open_pref_combo == 1, pal, dark, on_click_pref_combo_theme, st);
                }
                CLAY(CLAY_ID("ZLPrefLblUp"), { .layout = { .sizing = { CLAY_SIZING_FIXED(84), CLAY_SIZING_FIXED(24) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Auto-Update:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                render_combobox("PrefComboUpd", s_up_lbls[up_idx], false, st->open_pref_combo == 2, pal, dark, on_click_pref_combo_upd, st);
            }

            CLAY(CLAY_ID("ZLPrefDirRow"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLPrefLblDir"), { .layout = { .sizing = { CLAY_SIZING_FIXED(84), CLAY_SIZING_FIXED(24) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Zuma Folder:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                CLAY(CLAY_ID("ZLPrefDirBox"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .padding = { 8, 8, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                    .backgroundColor = c_col(pal->pane_bg), .cornerRadius = CLAY_CORNER_RADIUS(3),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) },
                    .clip = { .horizontal = true }
                }) {
                    CLAY_TEXT(c_str(s_pref_dir), CLAY_TEXT_CONFIG({
                        .fontId = 2, .fontSize = 11,
                        .textColor = c_col(st->report.state == ZL_STATE_VANILLA ? pal->text_accent_green : pal->text_primary),
                        .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
                build_zc_btn("PrefBtnChg", 0, "Change...", ZL_BTN_NEUTRAL, !st->busy, 78.0f, 24.0f, false, 11, pal, dark, on_click_folder, st);
            }
        }

        /* Card 3: NOTIFICATIONS & SAFEGUARDS */
        CLAY(CLAY_ID("ZLPrefCardSafe"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 9, 10 }, .childGap = 8 },
            .backgroundColor = c_col(pal->card_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("NOTIFICATIONS & SAFEGUARDS"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ZLPrefSafeSep"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            CLAY(CLAY_ID("ZLPrefSafeRow1"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZLPrefSafeLbl"), { .layout = { .sizing = { CLAY_SIZING_FIXED(98), CLAY_SIZING_FIXED(24) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Safeguard Rule:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                render_combobox("PrefComboSafe", s_safeguard_names[sg], false, st->open_pref_combo == 3, pal, dark, on_click_pref_combo_safe, st);
            }
            CLAY(CLAY_ID("ZLPrefSafeRow2"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 10, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                bool sg_perm = st->pref_draft_warn_perm[sg];
                bool sg_sess = sg_perm || st->pref_draft_warn_sess[sg];
                int muted_cnt = 0;
                for (int k = 0; k < ZL_SAFEGUARD_COUNT; ++k) {
                    if (st->pref_draft_warn_sess[k] || st->pref_draft_warn_perm[k]) muted_cnt++;
                }
                static char s_rst_lbl[32];
                if (muted_cnt > 0) snprintf(s_rst_lbl, sizeof(s_rst_lbl), "Reset All (%d)", muted_cnt);
                else snprintf(s_rst_lbl, sizeof(s_rst_lbl), "Reset All");
                render_checkbox_row("PrefSafeChkSess", "PrefSafeChkSessBox", "Mute this session",
                                    sg_sess, !sg_perm, 22.0f, pal, dark, on_click_pref_safe_sess, st);
                render_checkbox_row("PrefSafeChkPerm", "PrefSafeChkPermBox", "Mute permanently",
                                    sg_perm, true, 22.0f, pal, dark, on_click_pref_safe_perm, st);
                CLAY(CLAY_ID("PrefSafeSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                build_zc_btn("BtnPrefSafeRst", 0, s_rst_lbl, ZL_BTN_NEUTRAL, muted_cnt > 0, 96.0f, 24.0f, false, 11, pal, dark, on_click_pref_safe_reset_all, st);
            }
        }

        CLAY(CLAY_ID("ZLPrefBottomRow"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            build_zc_btn("BtnPrefRst", 0, "Reset Defaults", ZL_BTN_NEUTRAL, true, 118.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_pref_reset, st);
            CLAY(CLAY_ID("PrefBottomSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnPrefCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true, 86.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_pref_cancel, st);
            build_zc_btn("BtnPrefSave", 0, "Save & Apply", ZL_BTN_PRIMARY_BLUE, true, 110.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_pref_save, st);
        }

        if (st->open_pref_combo != 0) {
            CLAY(CLAY_ID("ZLPrefComboBg"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_PARENT, .zIndex = 115 },
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) } }
            }) {
                Clay_OnHover(on_click_close_pref_combo, st);
            }
            bool open_up = (st->open_pref_combo == 3);
            Clay_ElementId anc = (st->open_pref_combo == 1) ? CLAY_ID("PrefComboTheme")
                               : (st->open_pref_combo == 2 ? CLAY_ID("PrefComboUpd") : CLAY_ID("PrefComboSafe"));
            Clay_ElementData aed = Clay_GetElementData(anc);
            float dd_w = (aed.found && aed.boundingBox.width > 60.0f) ? aed.boundingBox.width : 140.0f;
            uint32_t dd_bg = dark ? 0x20242CFFu : 0xFFFFFFFFu;
            uint32_t dd_sel = dark ? 0x2D3C55FFu : 0xD7E6FCFFu;
            CLAY(CLAY_ID("ZCPrefComboPopup"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_FIXED(dd_w), CLAY_SIZING_FIT(24) },
                    .padding = { 2, 2, 2, 2 },
                    .childGap = 1
                },
                .backgroundColor = c_col(dd_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_blue) },
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_ELEMENT_WITH_ID,
                    .parentId = anc.id,
                    .attachPoints = open_up
                        ? (Clay_FloatingAttachPoints){ .element = CLAY_ATTACH_POINT_LEFT_BOTTOM, .parent = CLAY_ATTACH_POINT_LEFT_TOP }
                        : (Clay_FloatingAttachPoints){ .element = CLAY_ATTACH_POINT_LEFT_TOP,    .parent = CLAY_ATTACH_POINT_LEFT_BOTTOM },
                    .offset = { 0, open_up ? -2.0f : 2.0f },
                    .zIndex = 120
                }
            }) {
                if (st->open_pref_combo == 1) {
                    static const char *t_opts[3] = { "Light", "Dark", "System Default" };
                    static const int t_vals[3] = { ZL_THEME_LIGHT, ZL_THEME_DARK, ZL_THEME_SYSTEM };
                    void (*t_cbs[3])(Clay_ElementId, Clay_PointerData, void *) = { on_click_pref_opt_th_0, on_click_pref_opt_th_1, on_click_pref_opt_th_2 };
                    for (int t = 0; t < 3; ++t) {
                        Clay_ElementId oid = CLAY_IDI("ZCPrefThOpt", (uint32_t)t);
                        bool hi = (st->pref_draft_theme == t_vals[t]) || Clay_PointerOver(oid);
                        CLAY(oid, {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) }, .padding = { 8, 8, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = hi ? c_col(dd_sel) : (Clay_Color){ 0, 0, 0, 0 }
                        }) {
                            Clay_OnHover(t_cbs[t], st);
                            CLAY_TEXT(c_str(t_opts[t]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                } else if (st->open_pref_combo == 2) {
                    static const char *u_opts[3] = { "Off (Manual)", "Ask on Launch", "Automatic" };
                    void (*u_cbs[3])(Clay_ElementId, Clay_PointerData, void *) = { on_click_pref_opt_upd_0, on_click_pref_opt_upd_1, on_click_pref_opt_upd_2 };
                    for (int u = 0; u < 3; ++u) {
                        Clay_ElementId oid = CLAY_IDI("ZCPrefUpOpt", (uint32_t)u);
                        bool hi = (st->pref_draft_upd == u) || Clay_PointerOver(oid);
                        CLAY(oid, {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) }, .padding = { 8, 8, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = hi ? c_col(dd_sel) : (Clay_Color){ 0, 0, 0, 0 }
                        }) {
                            Clay_OnHover(u_cbs[u], st);
                            CLAY_TEXT(c_str(u_opts[u]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                } else {
                    for (int k = 0; k < ZL_SAFEGUARD_COUNT; ++k) {
                        s_safe_opt_ctx[k].st = st;
                        s_safe_opt_ctx[k].index = k;
                        Clay_ElementId oid = CLAY_IDI("ZCPrefSafeOpt", (uint32_t)k);
                        bool hi = (sg == k) || Clay_PointerOver(oid);
                        CLAY(oid, {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(22) }, .padding = { 8, 8, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                            .backgroundColor = hi ? c_col(dd_sel) : (Clay_Color){ 0, 0, 0, 0 },
                            .clip = { .horizontal = true }
                        }) {
                            Clay_OnHover(on_click_pref_opt_safe, &s_safe_opt_ctx[k]);
                            CLAY_TEXT(c_str(s_safeguard_names[k]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                }
            }
        }
    } else if (st->modal == ZL_MODAL_SHORTCUTS) {
        CLAY_TEXT(CLAY_STRING("Keyboard Shortcuts"), CLAY_TEXT_CONFIG({
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_accent_blue)
        }));
        CLAY(CLAY_ID("ZLKeysBox"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 12, 10, 10 }, .childGap = 6 },
            .backgroundColor = c_col(pal->card_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(c_str(st->shortcuts_page == 0 ? "GENERAL & LAUNCHER" : "VIEW, CONSOLE & SETTINGS"), CLAY_TEXT_CONFIG({
                .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue)
            }));
            CLAY(CLAY_ID("ZLKeysSep"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            static const char *const k0_l[4] = { "Select Game Folder...", "Separate / Clean Root", "Install Mod / Patch...", "Launch Zuma" };
            static const char *const k0_r[4] = { "Ctrl+O", "Ctrl+S", "Ctrl+M", "Ctrl+L" };
            static const char *const k1_l[5] = { "Toggle Dark / Light Theme", "Rescan Game & Extras", "Scroll Console Horizontally", "Settings & Preferences...", "Close Modal / Menu" };
            static const char *const k1_r[5] = { "Ctrl+T", "F5", "Shift+Wheel / Left / Right / Home", "Ctrl+,", "Esc" };
            int cnt = (st->shortcuts_page == 0) ? 4 : 5;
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
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            CLAY_TEXT(CLAY_STRING("Press Ctrl+H or Esc to close"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
            CLAY(CLAY_ID("KeySp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnKeyPrev", 0, "< Prev", ZL_BTN_NEUTRAL, st->shortcuts_page > 0, 72.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_sc_prev, st);
            build_zc_btn("BtnKeyNext", 0, "Next >", ZL_BTN_NEUTRAL, st->shortcuts_page < 1, 72.0f, ZL_UI_MODAL_BTN_H, false, 11, pal, dark, on_click_sc_next, st);
            build_zc_btn("BtnKeyClose", 0, "Close", ZL_BTN_PRIMARY_BLUE, true, 80.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
        }
    } else if (st->modal == ZL_MODAL_COFFEE) {
        CLAY_TEXT(CLAY_STRING("Buy Me a Coffee"), CLAY_TEXT_CONFIG({
            .fontId = 4, .fontSize = 16, .textColor = c_col(pal->text_accent_blue)
        }));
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
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_accent_blue)
        }));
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
            int start = (st->log_count > 16) ? (st->log_count - 16) : 0;
            for (int i = start; i < st->log_count; ++i) {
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
        static const char *a_lbls[6] = {
            "Target Game:", "UI Layout Engine:", "VFS & Staging:",
            "Mod Architecture:", "Software License:", "Copyright:"
        };
        static const char *a_vals[6] = {
            "Zuma Deluxe (GameHouse / RealArcade / PopCap / Steam)",
            "Clay UI by Nic Barker (zlib License)",
            "Non-Destructive Extras Isolation + Per-Profile Saves",
            "Root ./ | extras/mods/ | extras/patch/ | extras/tools/",
            "GPLv3 License (Copyleft Open Source)",
            "Copyright (c) 2026 Rizky Bayuu. All rights reserved."
        };
        CLAY(CLAY_ID("ZCAboutHdrRow"), {
            .layout = { .layoutDirection = CLAY_LEFT_TO_RIGHT, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(54) }, .childGap = 12, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            CLAY(CLAY_ID("ZCAboutIcon"), {
                .layout = { .sizing = { CLAY_SIZING_FIXED(48), CLAY_SIZING_FIXED(48) } },
                .custom = { .customData = (void *)(uintptr_t)6 }
            }) {}
            CLAY(CLAY_ID("ZCAboutHdrStack"), {
                .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .childGap = 2 }
            }) {
                CLAY_TEXT(CLAY_STRING(ZL_APP_NAME), CLAY_TEXT_CONFIG({ .fontId = 4, .fontSize = 17, .textColor = c_col(pal->text_accent_blue) }));
                CLAY_TEXT(CLAY_STRING("Zuma Deluxe Mod Loader & Expansion Launcher"), CLAY_TEXT_CONFIG({ .fontId = 1, .fontSize = 12, .textColor = c_col(pal->text_primary) }));
                CLAY_TEXT(CLAY_STRING("Version " ZL_VERSION_STR), CLAY_TEXT_CONFIG({ .fontId = 3, .fontSize = 11, .textColor = c_col(pal->text_accent_green) }));
            }
        }
        CLAY_TEXT(CLAY_STRING("Non-destructive Multi-Edition ModLoader & Patch Manager keeping retail ./ Vanilla while managing Mods, Patches, ZuCompleluxe, and ZuPather."),
                  CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .lineHeight = 16, .textColor = c_col(pal->text_secondary) }));

        CLAY(CLAY_ID("ZCAboutCard"), {
            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 14, 14, 12, 12 }, .childGap = 6 },
            .backgroundColor = c_col(pal->card_bg), .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(CLAY_STRING("SOFTWARE INFORMATION"), CLAY_TEXT_CONFIG({ .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_accent_blue) }));
            CLAY(CLAY_ID("ZCAboutSep"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } }, .backgroundColor = c_col(pal->card_border) }) {}
            CLAY(CLAY_ID("ZCAboutDevRow"), {
                .layout = { .layoutDirection = CLAY_LEFT_TO_RIGHT, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                CLAY(CLAY_ID("ZCAboutDevLbl"), { .layout = { .sizing = { CLAY_SIZING_FIXED(124), CLAY_SIZING_FIXED(18) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                    CLAY_TEXT(CLAY_STRING("Author / Creator:"), CLAY_TEXT_CONFIG({ .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                CLAY_TEXT(CLAY_STRING("Rizky Bayuu"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                Clay_ElementId gh_dev = CLAY_ID("ZCAboutDevGh");
                CLAY(gh_dev, {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(20), CLAY_SIZING_FIXED(20) } },
                    .backgroundColor = Clay_PointerOver(gh_dev) ? c_col(pal->btn_hover) : (Clay_Color){ 0, 0, 0, 0 },
                    .cornerRadius = CLAY_CORNER_RADIUS(4)
                }) {
                    Clay_OnHover(on_click_open_gh_dev, st);
                    CLAY(CLAY_ID("ZCAboutDevGhIcon"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) } },
                        .custom = { .customData = (void *)(uintptr_t)(dark ? 3 : 5) }
                    }) {}
                }
                Clay_ElementId gl_dev = CLAY_ID("ZCAboutDevGl");
                CLAY(gl_dev, {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(20), CLAY_SIZING_FIXED(20) } },
                    .backgroundColor = Clay_PointerOver(gl_dev) ? c_col(pal->btn_hover) : (Clay_Color){ 0, 0, 0, 0 },
                    .cornerRadius = CLAY_CORNER_RADIUS(4)
                }) {
                    Clay_OnHover(on_click_open_gl_dev, st);
                    CLAY(CLAY_ID("ZCAboutDevGlIcon"), {
                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) } },
                        .custom = { .customData = (void *)(uintptr_t)4 }
                    }) {}
                }
            }
            for (int ar = 0; ar < 6; ++ar) {
                CLAY(CLAY_IDI("ZCAboutRowD", (uint32_t)ar), {
                    .layout = { .layoutDirection = CLAY_LEFT_TO_RIGHT, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(18) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                }) {
                    CLAY(CLAY_IDI("ZCAboutLblD", (uint32_t)ar), { .layout = { .sizing = { CLAY_SIZING_FIXED(124), CLAY_SIZING_FIXED(18) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                        CLAY_TEXT(c_str(a_lbls[ar]), CLAY_TEXT_CONFIG({ .fontId = 1, .fontSize = 11, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                    }
                    CLAY(CLAY_IDI("ZCAboutValD", (uint32_t)ar), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(18) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                        CLAY_TEXT(c_str(a_vals[ar]), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_primary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                    }
                }
            }
        }

        bool narrow_abt = (mw < 500.0f);
        if (narrow_abt) {
            CLAY(CLAY_ID("ZCAboutBtns1"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 6 } }) {
                build_zc_btn("ZCAboutUpdBtn", 0, "Check for Updates", ZL_BTN_PRIMARY_BLUE, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_open_updates, st);
                build_zc_btn("ZCAboutCoffeeBtn", 0, "Buy Me a Coffee", ZL_BTN_AMBER, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_open_coffee, st);
            }
            CLAY(CLAY_ID("ZCAboutBtns2"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 6 } }) {
                build_zc_btn("ZCAboutGhBtn", 0, "GitHub", ZL_BTN_NEUTRAL, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_open_gh_launcher, st);
                build_zc_btn("ZCAboutGlBtn", 0, "GitLab", ZL_BTN_NEUTRAL, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_open_gl_launcher, st);
                build_zc_btn("ZCAboutClsBtn", 0, "Close", ZL_BTN_NEUTRAL, true, 0.0f, ZL_UI_MODAL_BTN_H, true, 11, pal, dark, on_click_close_modal, st);
            }
        } else {
            CLAY(CLAY_ID("ZCAboutBottomBar"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(30) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
            }) {
                build_zc_btn("ZCAboutUpdBtn", 0, "Check for Updates", ZL_BTN_PRIMARY_BLUE, true, 134.0f, 30.0f, false, 11, pal, dark, on_click_open_updates, st);
                build_zc_btn("ZCAboutCoffeeBtn", 0, "Buy Me a Coffee", ZL_BTN_AMBER, true, 124.0f, 30.0f, false, 11, pal, dark, on_click_open_coffee, st);
                CLAY(CLAY_ID("ZCAboutBtnSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                build_zc_btn("ZCAboutGhBtn", 0, "GitHub", ZL_BTN_NEUTRAL, true, 66.0f, 30.0f, false, 11, pal, dark, on_click_open_gh_launcher, st);
                build_zc_btn("ZCAboutGlBtn", 0, "GitLab", ZL_BTN_NEUTRAL, true, 66.0f, 30.0f, false, 11, pal, dark, on_click_open_gl_launcher, st);
                build_zc_btn("ZCAboutClsBtn", 0, "Close", ZL_BTN_NEUTRAL, true, 66.0f, 30.0f, false, 11, pal, dark, on_click_close_modal, st);
            }
        }
    } else if (st->modal == ZL_MODAL_DELETE_CONFIRM) {
        static char s_del_path[256];
        int dk = st->del_confirm_kind;
        const char *del_hdr = (dk == 2) ? "Remove Installed Tool?"
                            : (dk == 1 ? "Remove Installed Patch?" : "Remove Installed Mod?");
        const char *del_warn = (dk == 2)
            ? "This permanently deletes the folder from extras/tools/. Retail Vanilla Zuma Deluxe files in ./ are NOT affected."
            : "This permanently deletes the folder from extras/. Retail Vanilla Zuma Deluxe files in ./ are NOT affected.";
        if (dk == 2) {
            snprintf(s_del_path, sizeof(s_del_path), "%s", ZL_TOOLS_ZUPATHER_REL);
        } else {
            snprintf(s_del_path, sizeof(s_del_path), "extras/%s/%s",
                     dk == 1 ? "patch" : "mods",
                     st->del_confirm_name[0] ? st->del_confirm_name : "(unknown)");
        }

        CLAY_TEXT(c_str(del_hdr), CLAY_TEXT_CONFIG({
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_accent_red)
        }));
        CLAY(CLAY_ID("ZLDelConfirmCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 14, 14, 11, 11 },
                .childGap = 8
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY(CLAY_ID("ZLDelPathBox"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) },
                    .padding = { 10, 10, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(pal->pane_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) },
                .clip = { .horizontal = true }
            }) {
                CLAY_TEXT(c_str(s_del_path), CLAY_TEXT_CONFIG({
                    .fontId = 2, .fontSize = 12,
                    .textColor = c_col(pal->text_primary),
                    .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
            CLAY_TEXT(c_str(del_warn),
                      CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .lineHeight = 16, .textColor = c_col(pal->text_secondary) }));
        }
        CLAY(CLAY_ID("ZLDelConfirmBtns"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            CLAY(CLAY_ID("ZLDelSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnDelCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
            build_zc_btn("BtnDelConfirm", 0, "Remove Permanently", ZL_BTN_DANGER, true,
                         152.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_del_confirm_ok, st);
        }
    } else if (st->modal == ZL_MODAL_RENAME_ITEM) {
        static char s_ren_path[256];
        static char s_ren_disp[144];
        bool is_patch = (st->rename_kind == 1);
        const char *ren_hdr = is_patch ? "Rename Installed Patch" : "Rename Installed Mod";
        snprintf(s_ren_path, sizeof(s_ren_path), "extras/%s/%s",
                 is_patch ? "patch" : "mods",
                 st->rename_old_name[0] ? st->rename_old_name : "(unknown)");
        bool caret_on = (((int)(st->caret_anim_t * 2.0f) % 2) == 0);
        snprintf(s_ren_disp, sizeof(s_ren_disp), "%s%s", st->rename_input, caret_on ? "|" : "");

        CLAY_TEXT(c_str(ren_hdr), CLAY_TEXT_CONFIG({
            .fontId = 4, .fontSize = 15, .textColor = c_col(pal->text_accent_blue)
        }));
        CLAY(CLAY_ID("ZLRenameCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 14, 14, 11, 11 },
                .childGap = 8
            },
            .backgroundColor = c_col(pal->card_bg),
            .cornerRadius = CLAY_CORNER_RADIUS(6),
            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
        }) {
            CLAY_TEXT(c_str(s_ren_path), CLAY_TEXT_CONFIG({
                .fontId = 2, .fontSize = 11,
                .textColor = c_col(pal->text_dim),
                .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
            CLAY(CLAY_ID("ZLRenameInputBox"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(28) },
                    .padding = { 8, 8, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(dark ? 0x0F1218FFu : 0xFFFFFFFFu),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_blue) },
                .clip = { .horizontal = true }
            }) {
                CLAY_TEXT(c_str(s_ren_disp), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 12,
                    .textColor = c_col(pal->text_primary),
                    .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
            if (st->rename_error[0]) {
                CLAY_TEXT(c_str(st->rename_error), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 11,
                    .textColor = c_col(pal->text_accent_red)
                }));
            }
        }
        CLAY(CLAY_ID("ZLRenameBtns"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            CLAY(CLAY_ID("ZLRenSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnRenCancel", 0, "Cancel", ZL_BTN_NEUTRAL, true,
                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_close_modal, st);
            build_zc_btn("BtnRenConfirm", 0, "Rename", ZL_BTN_PRIMARY_BLUE, !st->busy,
                         96.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_rename_ok, st);
        }
    } else if (st->modal == ZL_MODAL_SAFEGUARD) {
        uint32_t badge_col = st->safe_is_danger ? pal->text_accent_red : (dark ? 0xE58C1EFFu : 0xD27814FFu);
        bool sess_chk = st->safe_chk_perm || st->safe_chk_session;
        CLAY(CLAY_ID("ZLSafeTopRow"), {
            .layout = {
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 2, 2, 2, 0 },
                .childGap = 14
            }
        }) {
            CLAY(CLAY_ID("ZLSafeBadge"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(36), CLAY_SIZING_FIXED(36) },
                    .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(badge_col),
                .cornerRadius = CLAY_CORNER_RADIUS(18)
            }) {
                CLAY_TEXT(CLAY_STRING("!"), CLAY_TEXT_CONFIG({
                    .fontId = 4, .fontSize = 18, .textColor = c_col(0xFFFFFFFFu), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
            CLAY(CLAY_ID("ZLSafeTextCol"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .childGap = 7
                }
            }) {
                CLAY_TEXT(c_str(st->safe_header), CLAY_TEXT_CONFIG({
                    .fontId = 4, .fontSize = 15, .textColor = c_col(st->safe_is_danger ? pal->text_accent_red : pal->text_primary)
                }));
                if (st->safe_path_box[0]) {
                    CLAY(CLAY_ID("ZLSafePathBox"), {
                        .layout = {
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) },
                            .padding = { 10, 10, 0, 0 },
                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                        },
                        .backgroundColor = c_col(pal->pane_bg),
                        .cornerRadius = CLAY_CORNER_RADIUS(4),
                        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) },
                        .clip = { .horizontal = true }
                    }) {
                        CLAY_TEXT(c_str(st->safe_path_box), CLAY_TEXT_CONFIG({
                            .fontId = 2, .fontSize = 12,
                            .textColor = c_col(pal->text_primary),
                            .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                    }
                }
                CLAY_TEXT(c_str(st->safe_body), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 12, .lineHeight = 16, .textColor = c_col(pal->text_secondary)
                }));
                CLAY(CLAY_ID("ZLSafeChkStack"), {
                    .layout = {
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                        .padding = { 0, 0, 4, 0 },
                        .childGap = 2
                    }
                }) {
                    render_checkbox_row("ZLSafeChkSess", "ZLSafeChkSessBox", "Don't show again this session",
                                        sess_chk, !st->safe_chk_perm, 20.0f, pal, dark, on_click_safe_chk_sess, st);
                    render_checkbox_row("ZLSafeChkPerm", "ZLSafeChkPermBox", "Never show this warning again",
                                        st->safe_chk_perm, true, 20.0f, pal, dark, on_click_safe_chk_perm, st);
                }
            }
        }
        CLAY(CLAY_ID("ZLSafeBtnRow"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MODAL_BTN_H) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
        }) {
            CLAY(CLAY_ID("ZLSafeSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
            build_zc_btn("BtnSafeCancel", 0, st->safe_cancel_lbl[0] ? st->safe_cancel_lbl : "Cancel", ZL_BTN_NEUTRAL, true,
                         88.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_safe_cancel, st);
            build_zc_btn("BtnSafeOk", 0, st->safe_ok_lbl[0] ? st->safe_ok_lbl : "Continue",
                         st->safe_is_danger ? ZL_BTN_DANGER : ZL_BTN_PRIMARY_BLUE, true,
                         st->safe_ok_w > 0.0f ? st->safe_ok_w : 112.0f, ZL_UI_MODAL_BTN_H, false, 12, pal, dark, on_click_safe_ok, st);
        }
    }
}

void zl_ui_build_modal_clay_tree(ZlUiState *st, float modal_w, float modal_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta) {
    (void)pointer_x;
    (void)pointer_y;
    (void)wheel_delta;
    if (!st) return;
    st->pointer_down = pointer_down;
    st->caret_anim_t += 0.016f;
    s_ptr_down_frame = pointer_down;
    bool dark = zl_ui_is_dark(st);
    const ZlThemePalette *pal = zl_ui_palette_for(st);

    CLAY(CLAY_ID("ZLModalWinRoot"), {
        .layout = {
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .sizing = { CLAY_SIZING_FIXED(modal_w), CLAY_SIZING_FIXED(modal_h) }
        },
        .backgroundColor = c_col(pal->bar_bg)
    }) {
        CLAY(CLAY_ID("ZLModalCard"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                .padding = { 18, 18, 16, 16 },
                .childGap = 10
            },
            .backgroundColor = c_col(pal->bar_bg)
        }) {
            render_modal_contents(st, modal_w - 36.0f, pal, dark);
        }
    }
}

int zl_ui_measure_modal_height(ZlUiState *st, int modal_w, int max_h) {
    int fallback_h = 300;
    int mw = modal_w > 200 ? modal_w : 540;
    int mh_cap = max_h > 200 ? max_h : 680;
    if (!st || st->modal == ZL_MODAL_NONE) return fallback_h;
    zl_ui_get_modal_spec(st, NULL, NULL, 0, NULL, &fallback_h);
    if (!Clay_GetCurrentContext()) return fallback_h;
    int measured = fallback_h;
    for (int pass = 0; pass < 2; ++pass) {
        Clay_SetLayoutDimensions((Clay_Dimensions){ (float)mw, (float)mh_cap });
        Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
        Clay_BeginLayout();
        zl_ui_build_modal_clay_tree(st, (float)mw, (float)mh_cap, -1.0f, -1.0f, false, 0.0f);
        Clay_EndLayout(0.016f);
        Clay_ElementData ed = Clay_GetElementData(CLAY_ID("ZLModalCard"));
        if (ed.found && ed.boundingBox.height > 80.0f) {
            measured = (int)(ed.boundingBox.height + 2.5f);
        }
    }
    if (measured < 150) measured = 150;
    if (measured > mh_cap) measured = mh_cap;
    return measured;
}

/* ---------- Main Window Clay Layout Construction (1:1 ZuCompleluxe) ---------- */

void zl_ui_build_clay_tree(ZlUiState *st, float win_w, float win_h, float pointer_x, float pointer_y, bool pointer_down, float wheel_delta) {
    (void)pointer_x;
    (void)pointer_y;
    (void)wheel_delta;
    if (!st) return;
    st->pointer_down = pointer_down;
    st->caret_anim_t += 0.016f;
    s_ptr_down_frame = pointer_down;
    if (st->copy_log_ticks > 0) st->copy_log_ticks--;

    bool dark = zl_ui_is_dark(st);
    const ZlThemePalette *pal = zl_ui_palette_for(st);

    bool is_wide_layout = (win_w >= 1040.0f);
#ifdef ZL_MOBILE_UI
    bool portrait = (win_h > win_w);
    bool side_by_side = (win_w >= 620.0f);
    float pad_x = 12.0f;
#else
    bool portrait = false;
    bool side_by_side = (win_w >= 580.0f);
    float pad_x = 18.0f;
#endif

    clamp_scroll(st);

    uint32_t badge_bg = pal->text_accent_red;
    uint32_t badge_fg = 0xFFFFFFFFu;
    const char *badge_lbl = "INVALID";
    switch (st->report.state) {
        case ZL_STATE_VANILLA:
            badge_bg = pal->text_accent_green;
            badge_fg = dark ? 0x0C0F14FFu : 0xFFFFFFFFu;
            badge_lbl = "READY";
            break;
        case ZL_STATE_PATCHED_ONLY:
        case ZL_STATE_PATCHED_FULL:
            badge_bg = pal->text_accent_blue;
            badge_fg = dark ? 0x0C0F14FFu : 0xFFFFFFFFu;
            badge_lbl = "PATCHED";
            break;
        case ZL_STATE_RESIDUAL_DIRTY:
            badge_bg = pal->text_accent_amber;
            badge_fg = dark ? 0x0C0F14FFu : 0xFFFFFFFFu;
            badge_lbl = "DIRTY";
            break;
        case ZL_STATE_MISSING_ASSETS:
            badge_bg = pal->text_accent_red;
            badge_fg = 0xFFFFFFFFu;
            badge_lbl = "MISSING";
            break;
        default:
            break;
    }

    static char s_dir_ellip[ZL_PATH_MAX];
    int path_chars = (int)((win_w - 340.0f) / 8.2f);
    if (path_chars < 22) path_chars = 22;
    if (path_chars > 96) path_chars = 96;
    middle_ellipsize_chars(st->game_root[0] ? st->game_root : "(Click Browse... to select Zuma Deluxe folder)",
                           path_chars, s_dir_ellip, sizeof(s_dir_ellip));

    bool sep_enabled    = can_separate_root(st);
    bool inst_enabled   = can_install_to_extras(st);
    bool launch_enabled = can_launch_game(st);

    const char *sep_label = (st->report.state == ZL_STATE_RESIDUAL_DIRTY)
        ? "Clean Residual"
        : "Separate into extras/";

    uint32_t inset_bd   = dark ? 0x2A303CFFu : 0xDADEE6FFu;
    uint32_t dir_box_bg = dark ? 0x14161BFFu : 0xF4F7FCFFu;

    CLAY(CLAY_ID("ZCRoot"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM
        },
        .backgroundColor = c_col(pal->workspace_bg)
    }) {
        /* 1. Top Menu Bar (File | View | Settings | Help — exact ZuCompleluxe parity) */
        CLAY(CLAY_ID("ZCMenuBar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_MENU_BAR_H) },
                .padding = { 6, 6, 0, 0 },
                .childGap = 2,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg)
#ifdef ZL_MOBILE_UI
            , .border = { .width = { .bottom = 1 }, .color = c_col(pal->bar_border) }
#endif
        }) {
            const char *m_lbls[4] = { "File", "View", "Settings", "Help" };
            void (*m_cbs[4])(Clay_ElementId, Clay_PointerData, void *) = {
                on_click_menu_file, on_click_menu_view, on_click_menu_settings, on_click_menu_help
            };
            const char *m_ids[4] = { "ZCMenuBtnFile", "ZCMenuBtnView", "ZCMenuBtnSettings", "ZCMenuBtnHelp" };
            for (int m = 0; m < 4; ++m) {
                Clay_ElementId meid = CLAY_SID(c_str(m_ids[m]));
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

        /* 2. Sub-Toolbar: Flat Sharp Segmented Switch (Vanilla | Mods & Patches) + Hint (Exact ZuCompleluxe ZCToolbar) */
        CLAY(CLAY_ID("ZCToolbar"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_TOOLBAR_H) },
#ifdef ZL_MOBILE_UI
                .padding = { 12, 12, 0, 0 },
                .childGap = 10,
#else
                .padding = { 8, 8, 5, 9 },
                .childGap = 16,
#endif
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
            .backgroundColor = c_col(pal->bar_bg),
            .border = { .width = { .bottom = 1 }, .color = c_col(pal->bar_border) }
        }) {
            CLAY(CLAY_ID("ZCSegWrap"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIT(218), CLAY_SIZING_FIXED(ZL_UI_TB_BTN_H) },
#ifdef ZL_MOBILE_UI
                    .childGap = 2
#else
                    .childGap = 0
#endif
                }
#ifdef ZL_MOBILE_UI
                , .backgroundColor = c_col(pal->workspace_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(5),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
#endif
            }) {
                bool has_extras = (st->catalog.mod_count > 0 || st->catalog.patch_count > 0);
                bool v_on = !st->mods_mode;
                bool m_on = st->mods_mode;
                Clay_ElementId v_eid = CLAY_ID("ZCSegVanilla");
                Clay_ElementId m_eid = CLAY_ID("ZCSegMods");
                bool hov_v = !st->busy && !v_on && Clay_PointerOver(v_eid);
                bool hov_m = !st->busy && has_extras && !m_on && Clay_PointerOver(m_eid);
                uint32_t act_fg = dark ? 0x121418FFu : 0xFFFFFFFFu;
                uint32_t in_bg = dark ? 0x242830FFu : 0xECF0F6FFu;
                uint32_t hv_bg = dark ? 0x2D3441FFu : 0xDEE4EEFFu;

                CLAY(v_eid, {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIXED(92), CLAY_SIZING_GROW(0) },
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(v_on ? pal->text_accent_blue : (hov_v ? hv_bg : in_bg)),
                    .cornerRadius = CLAY_CORNER_RADIUS(0),
                    .border = v_on
                        ? (Clay_BorderElementConfig){ 0 }
                        : (Clay_BorderElementConfig){ .width = { .left = 1, .top = 1, .bottom = 1 }, .color = c_col(pal->btn_border) }
                }) {
                    if (!st->busy) Clay_OnHover(on_click_seg_vanilla, st);
                    CLAY_TEXT(CLAY_STRING("Vanilla"), CLAY_TEXT_CONFIG({
                        .fontId = v_on ? 1 : 0, .fontSize = 13,
                        .textColor = c_col(v_on ? act_fg : (hov_v ? pal->text_primary : pal->text_secondary)),
                        .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }

                CLAY(m_eid, {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIXED(126), CLAY_SIZING_GROW(0) },
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                    },
                    .backgroundColor = c_col(m_on ? pal->text_accent_blue : (hov_m ? hv_bg : in_bg)),
                    .cornerRadius = CLAY_CORNER_RADIUS(0),
                    .border = m_on
                        ? (Clay_BorderElementConfig){ 0 }
                        : (Clay_BorderElementConfig){ .width = { .right = 1, .top = 1, .bottom = 1 }, .color = c_col(pal->btn_border) }
                }) {
                    if (!st->busy && has_extras) Clay_OnHover(on_click_seg_mods, st);
                    CLAY_TEXT(CLAY_STRING("Mods & Patches"), CLAY_TEXT_CONFIG({
                        .fontId = m_on ? 1 : 0, .fontSize = 13,
                        .textColor = c_col(m_on ? act_fg : (!has_extras ? pal->text_dim : (hov_m ? pal->text_primary : pal->text_secondary))),
                        .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
            }

            CLAY(CLAY_ID("ZCTbHint"), {
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                .clip = { .horizontal = true }
            }) {
                const char *tb_hint = st->mods_mode
                    ? "Mods & Patches: Overlay selected extras/mods/ & extras/patch/ with Vanilla fallback"
                    : "Vanilla: Authentic untouched retail Zuma Deluxe in ./ (all extras isolated in extras/)";
                CLAY_TEXT(c_str(tb_hint), CLAY_TEXT_CONFIG({
                    .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                }));
            }
        }

        /* 3. Header Banner (Matches ZuCompleluxe ZCHeader + ZCVerBadge 1:1) */
        CLAY(CLAY_ID("ZCHeader"), {
            .layout = {
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(40) },
                .padding = { pad_x, pad_x, 12, 6 },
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
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
                }) {
                    CLAY_TEXT(CLAY_STRING(ZL_VERSION_STR), CLAY_TEXT_CONFIG({
                        .fontId = 3, .fontSize = 12, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
            }
            CLAY_TEXT(CLAY_STRING("Zuma Deluxe Mod Loader & Expansion Launcher"), CLAY_TEXT_CONFIG({
                .fontId = 0, .fontSize = 13, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
            }));
        }

        if (!st->has_storage_perm) {
            CLAY(CLAY_ID("ZLPermBar"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .padding = { 12, 12, 6, 6 }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                },
                .backgroundColor = c_col(pal->bar_bg)
            }) {
                CLAY(CLAY_ID("ZLPermTxtWrap"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) } } }) {
                    CLAY_TEXT(CLAY_STRING("Storage access required: tap Grant Access to enable All Files Access."),
                              CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_accent_amber) }));
                }
                build_zc_btn("BtnGrantPerm", 0, "Grant Access", ZL_BTN_AMBER, true,
                             108.0f, 26.0f, false, 11, pal, dark, on_click_grant_storage, st);
            }
        }

        /* 4. Two-Card Main Workspace (1:1 ZuCompleluxe: Card 1 Configuration + Card 2 Diagnostic Console) */
        CLAY(CLAY_ID("ZCRootScroll"), {
            .layout = {
                .layoutDirection = (portrait || !is_wide_layout) ? CLAY_TOP_TO_BOTTOM : CLAY_LEFT_TO_RIGHT,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
#ifdef ZL_MOBILE_UI
                .padding = { 12, 12, 4, 8 },
                .childGap = 10
#else
                .padding = { 18, 18, 4, 10 },
                .childGap = is_wide_layout ? 12 : 10
#endif
            }
        }) {
            /* CARD 1: LAUNCHER CONFIGURATION */
            float ws_avail = win_h - 178.0f - 10.0f;
            float cfg_pct_or_h = (ws_avail + 86.0f) * 0.5f;
            if (cfg_pct_or_h < 256.0f) cfg_pct_or_h = 256.0f;
            if (cfg_pct_or_h > ws_avail - 160.0f && ws_avail > 420.0f) cfg_pct_or_h = ws_avail - 160.0f;
            CLAY(CLAY_ID("ZCCardConfig"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = is_wide_layout
                        ? (Clay_Sizing){ CLAY_SIZING_PERCENT(0.56f), CLAY_SIZING_GROW(0) }
                        : (Clay_Sizing){ CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(cfg_pct_or_h) },
                    .padding = { 12, 12, 8, 10 },
                    .childGap = 6
                },
                .backgroundColor = c_col(pal->card_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(6),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
            }) {
                CLAY(CLAY_ID("ZCCfgHdrRow"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                }) {
                    CLAY_TEXT(CLAY_STRING("LAUNCHER CONFIGURATION"), CLAY_TEXT_CONFIG({
                        .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                    CLAY(CLAY_ID("ZCCfgHdrSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                    CLAY_TEXT(c_str(st->report.has_exe ? st->report.edition_name : "No Retail Executable"), CLAY_TEXT_CONFIG({
                        .fontId = 2, .fontSize = 11, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                }
                CLAY(CLAY_ID("ZCCfgHdrSep"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                    .backgroundColor = c_col(pal->card_border)
                }) {}

                /* Row 1: Game Folder (exact ZCRowFolder parity) */
                CLAY(CLAY_ID("ZCRowFolder"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 8, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                }) {
                    if (side_by_side) {
                        CLAY(CLAY_ID("ZCLblFolder"), { .layout = { .sizing = { CLAY_SIZING_FIXED(96), CLAY_SIZING_FIXED(24) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                            CLAY_TEXT(CLAY_STRING("Game Folder:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                    CLAY(CLAY_ID("ZCInputDir"), {
                        .layout = {
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) },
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
                                 78.0f, 24.0f, false, 12, pal, dark, on_click_folder, st);
                    CLAY(CLAY_ID("ZCBadgeStatus"), {
                        .layout = {
                            .sizing = { CLAY_SIZING_FIXED(68), CLAY_SIZING_FIXED(24) },
                            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                        },
                        .backgroundColor = c_col(badge_bg),
                        .cornerRadius = CLAY_CORNER_RADIUS(4)
                    }) {
                        CLAY_TEXT(c_str(badge_lbl), CLAY_TEXT_CONFIG({
                            .fontId = 1, .fontSize = 11, .textColor = c_col(badge_fg), .wrapMode = CLAY_TEXT_WRAP_NONE
                        }));
                    }
                }

                /* Row 2: Setup & Tools (clickable / unclickable crisp 24px controls) */
                CLAY(CLAY_ID("ZCRowTools"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(24) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                }) {
                    if (side_by_side) {
                        CLAY(CLAY_ID("ZCLblTools"), { .layout = { .sizing = { CLAY_SIZING_FIXED(88), CLAY_SIZING_FIXED(24) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                            CLAY_TEXT(CLAY_STRING("Setup & Tools:"), CLAY_TEXT_CONFIG({ .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE }));
                        }
                    }
                    build_zc_btn("BtnSetupSep", 0, sep_label, sep_enabled ? ZL_BTN_PRIMARY_BLUE : ZL_BTN_NEUTRAL,
                                 sep_enabled, 0.0f, 24.0f, true, 11, pal, dark, on_click_setup_separate, st);
                    build_zc_btn("BtnInstallMod", 0, "Install Mod / Patch...", ZL_BTN_PRIMARY_BLUE,
                                 inst_enabled, 0.0f, 24.0f, true, 11, pal, dark, on_click_open_mod_installer, st);
                }

                /* Row 3: Dual Rectangular Scrollable Panes (Left = Zuma Mods | Right = Zuma Patches) */
                CLAY(CLAY_ID("ZLDualArea"), {
                    .layout = {
                        .layoutDirection = side_by_side ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                        .childGap = 10
                    }
                }) {
                    /* LEFT PANE: Zuma Mods */
                    CLAY(CLAY_ID("ZLModsCol"), {
                        .layout = {
                            .layoutDirection = CLAY_TOP_TO_BOTTOM,
                            .sizing = { side_by_side ? CLAY_SIZING_PERCENT(0.5f) : CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .childGap = 4
                        }
                    }) {
                        CLAY(CLAY_ID("ZLModsHdr"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                        }) {
                            CLAY_TEXT(CLAY_STRING("Zuma Mods:"), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                            CLAY(CLAY_ID("ZLModsSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnClearMod", 0, "Clear", ZL_BTN_NEUTRAL,
                                         (!st->busy && st->cfg.selected_mod[0] != '\0'),
                                         52.0f, 19.0f, false, 11, pal, dark, on_click_mod_none, st);
                        }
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
                                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) }, .padding = { 6, 6, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                                    }) {
                                        CLAY_TEXT(CLAY_STRING("No mods installed in extras/mods/"), CLAY_TEXT_CONFIG({
                                            .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                                        }));
                                    }
                                }
                                for (int i = 0; i < st->catalog.mod_count; ++i) {
                                    const ZlExtraItem *it = &st->catalog.mods[i];
                                    bool sel = st->mods_mode && (strcmp(st->cfg.selected_mod, it->name) == 0);
                                    s_mod_row_ctx[i].st = st;
                                    s_mod_row_ctx[i].index = i;
                                    Clay_ElementId mrid = CLAY_IDI("ModItemRow", (uint32_t)i);
                                    bool mhov = !st->busy && Clay_PointerOver(mrid);

                                    uint32_t rbg = sel ? (dark ? 0x1E324AFFu : 0xDCEBFCFFu)
                                                 : (mhov ? (dark ? 0x202530FFu : 0xE8EDF6FFu) : 0x00000000u);
                                    CLAY(mrid, {
                                        .layout = {
                                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) },
                                            .padding = { 6, 6, 0, 0 },
                                            .childGap = 7,
                                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                        },
                                        .backgroundColor = c_col(rbg),
                                        .cornerRadius = CLAY_CORNER_RADIUS(3)
                                    }) {
                                        Clay_OnHover(on_click_mod_item, &s_mod_row_ctx[i]);
                                        CLAY(CLAY_IDI("ModRadio", (uint32_t)i), {
                                            .layout = { .sizing = { CLAY_SIZING_FIXED(7), CLAY_SIZING_FIXED(7) } },
                                            .backgroundColor = c_col(sel ? pal->text_accent_blue : (dark ? 0x3A4252FFu : 0xC4CBD8FFu)),
                                            .cornerRadius = CLAY_CORNER_RADIUS(3.5f)
                                        }) {}
                                        CLAY(CLAY_IDI("ModItemInfo", (uint32_t)i), {
                                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                                            .clip = { .horizontal = true }
                                        }) {
                                            CLAY_TEXT(c_str(it->name), CLAY_TEXT_CONFIG({
                                                .fontId = sel ? 1 : 0, .fontSize = 12,
                                                .textColor = c_col(sel ? (dark ? 0xFFFFFFFFu : pal->text_accent_blue) : pal->text_primary),
                                                .wrapMode = CLAY_TEXT_WRAP_NONE
                                            }));
                                        }
                                    }
                                }
                            }
                            render_vertical_scrollbar("ZLModsSBTrack", "ZLModsSBThumb",
                                                      st->mods_view_h, st->mods_content_h, st->mods_scroll_y, dark, st->scroll_drag_kind == 1);
                        }
                    }

                    /* RIGHT PANE: Zuma Patches */
                    bool patch_locked = is_patch_locked_by_mod(st);
                    CLAY(CLAY_ID("ZLPatchesCol"), {
                        .layout = {
                            .layoutDirection = CLAY_TOP_TO_BOTTOM,
                            .sizing = { side_by_side ? CLAY_SIZING_PERCENT(0.5f) : CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .childGap = 4
                        }
                    }) {
                        CLAY(CLAY_ID("ZLPatchesHdr"), {
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                        }) {
                            CLAY_TEXT(CLAY_STRING("Zuma Patches:"), CLAY_TEXT_CONFIG({
                                .fontId = 0, .fontSize = 12, .textColor = c_col(pal->text_secondary), .wrapMode = CLAY_TEXT_WRAP_NONE
                            }));
                            CLAY(CLAY_ID("ZLPatchesSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                            build_zc_btn("BtnClearPatch", 0, "Clear", ZL_BTN_NEUTRAL,
                                         (!st->busy && st->cfg.selected_patch[0] != '\0' && !patch_locked),
                                         52.0f, 19.0f, false, 11, pal, dark, on_click_patch_none, st);
                        }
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
                                if (st->zupather.installed_locally) {
                                    Clay_ElementId zprid = CLAY_ID("PatchZuPatherRow");
                                    bool zp_hov = !st->busy && Clay_PointerOver(zprid);
                                    uint32_t zp_bg = zp_hov ? (dark ? 0x3A2E18FFu : 0xFCECC8FFu)
                                                            : (dark ? 0x2B2314FFu : 0xFEF6E2FFu);
                                    uint32_t zp_bd = dark ? 0x6A5124FFu : 0xDFBF78FFu;
                                    uint32_t zp_pill_bg = dark ? 0x443518FFu : 0xF7E1B2FFu;
                                    CLAY(zprid, {
                                        .layout = {
                                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H + 2.0f) },
                                            .padding = { 6, 6, 0, 0 },
                                            .childGap = 5,
                                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                        },
                                        .backgroundColor = c_col(zp_bg),
                                        .cornerRadius = CLAY_CORNER_RADIUS(3),
                                        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(zp_bd) }
                                    }) {
                                        CLAY(CLAY_ID("PatchZPLabelGroup"), {
                                            .layout = {
                                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                                                .childGap = 6,
                                                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                            }
                                        }) {
                                            CLAY(CLAY_ID("PatchZPDot"), {
                                                .layout = { .sizing = { CLAY_SIZING_FIXED(7), CLAY_SIZING_FIXED(7) } },
                                                .backgroundColor = c_col(pal->text_accent_amber),
                                                .cornerRadius = CLAY_CORNER_RADIUS(3.5f)
                                            }) {}
                                            CLAY_TEXT(CLAY_STRING("ZuPather"), CLAY_TEXT_CONFIG({
                                                .fontId = 1, .fontSize = 12,
                                                .textColor = c_col(pal->text_accent_amber),
                                                .wrapMode = CLAY_TEXT_WRAP_NONE
                                            }));
                                            CLAY(CLAY_ID("PatchZPPill"), {
                                                .layout = {
                                                    .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(17) },
                                                    .padding = { 6, 6, 0, 0 },
                                                    .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
                                                },
                                                .backgroundColor = c_col(zp_pill_bg),
                                                .cornerRadius = CLAY_CORNER_RADIUS(3)
                                            }) {
                                                CLAY_TEXT(CLAY_STRING("Zuma Editor"), CLAY_TEXT_CONFIG({
                                                    .fontId = 1, .fontSize = 10,
                                                    .textColor = c_col(pal->text_accent_amber),
                                                    .wrapMode = CLAY_TEXT_WRAP_NONE
                                                }));
                                            }
                                        }
                                        build_zc_btn("BtnPatchZPLaunch", 0, "Launch", ZL_BTN_AMBER, !st->busy,
                                                     50.0f, 18.0f, false, 10, pal, dark, on_click_zp_launch, st);
                                    }
                                    CLAY(CLAY_ID("PatchZPSepWrap"), {
                                        .layout = {
                                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(5) },
                                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                        }
                                    }) {
                                        CLAY(CLAY_ID("PatchZPSep"), {
                                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                                            .backgroundColor = c_col(pal->card_border)
                                        }) {}
                                    }
                                }
                                if (st->catalog.patch_count == 0) {
                                    CLAY(CLAY_ID("PatchesEmptyRow"), {
                                        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) }, .padding = { 6, 6, 0, 0 }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                                    }) {
                                        CLAY_TEXT(CLAY_STRING("No patches installed in extras/patch/"), CLAY_TEXT_CONFIG({
                                            .fontId = 0, .fontSize = 11, .textColor = c_col(pal->text_dim), .wrapMode = CLAY_TEXT_WRAP_NONE
                                        }));
                                    }
                                }
                                for (int i = 0; i < st->catalog.patch_count; ++i) {
                                    const ZlExtraItem *it = &st->catalog.patches[i];
                                    bool sel = st->mods_mode && (strcmp(st->cfg.selected_patch, it->name) == 0);
                                    s_patch_row_ctx[i].st = st;
                                    s_patch_row_ctx[i].index = i;
                                    Clay_ElementId prid = CLAY_IDI("PatchItemRow", (uint32_t)i);
                                    bool phov = !st->busy && Clay_PointerOver(prid);

                                    uint32_t rbg = sel ? (dark ? 0x1E324AFFu : 0xDCEBFCFFu)
                                                 : (phov ? (dark ? 0x202530FFu : 0xE8EDF6FFu) : 0x00000000u);
                                    CLAY(prid, {
                                        .layout = {
                                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(ZL_UI_ITEM_ROW_H) },
                                            .padding = { 6, 6, 0, 0 },
                                            .childGap = 7,
                                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                        },
                                        .backgroundColor = c_col(rbg),
                                        .cornerRadius = CLAY_CORNER_RADIUS(3)
                                    }) {
                                        Clay_OnHover(on_click_patch_item, &s_patch_row_ctx[i]);
                                        CLAY(CLAY_IDI("PatchRadio", (uint32_t)i), {
                                            .layout = { .sizing = { CLAY_SIZING_FIXED(7), CLAY_SIZING_FIXED(7) } },
                                            .backgroundColor = c_col(sel ? pal->text_accent_blue : (dark ? 0x3A4252FFu : 0xC4CBD8FFu)),
                                            .cornerRadius = CLAY_CORNER_RADIUS(3.5f)
                                        }) {}
                                        CLAY(CLAY_IDI("PatchItemInfo", (uint32_t)i), {
                                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) }, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
                                            .clip = { .horizontal = true }
                                        }) {
                                            CLAY_TEXT(c_str(it->name), CLAY_TEXT_CONFIG({
                                                .fontId = sel ? 1 : 0, .fontSize = 12,
                                                .textColor = c_col(sel ? (dark ? 0xFFFFFFFFu : pal->text_accent_blue) : pal->text_primary),
                                                .wrapMode = CLAY_TEXT_WRAP_NONE
                                            }));
                                        }
                                        bool row_locked = patch_locked && sel && patch_matches_selected_mod_lock(st, it->name);
                                        if (row_locked) {
                                            CLAY(CLAY_IDI("PatchReqBadge", (uint32_t)i), {
                                                .layout = { .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(17) }, .padding = { 6, 6, 0, 0 }, .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER } },
                                                .backgroundColor = c_col(pal->ver_badge_bg),
                                                .cornerRadius = CLAY_CORNER_RADIUS(3)
                                            }) {
                                                CLAY_TEXT(CLAY_STRING("Required"), CLAY_TEXT_CONFIG({
                                                    .fontId = 1, .fontSize = 10, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                                                }));
                                            }
                                        }
                                    }
                                }
                            }
                            render_vertical_scrollbar("ZLPatchesSBTrack", "ZLPatchesSBThumb",
                                                      st->patches_view_h, st->patches_content_h, st->patches_scroll_y, dark, st->scroll_drag_kind == 2);
                        }
                    }
                }
            }

            /* CARD 2: DIAGNOSTIC CONSOLE (1:1 ZuCompleluxe ZCCardConsole) */
            CLAY(CLAY_ID("ZCCardConsole"), {
                .layout = {
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                    .padding = { 12, 12, 8, 10 },
                    .childGap = 6
                },
                .backgroundColor = c_col(pal->card_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(6),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->card_border) }
            }) {
                CLAY(CLAY_ID("ZCConHdr"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } }
                }) {
                    CLAY_TEXT(CLAY_STRING("DIAGNOSTIC CONSOLE"), CLAY_TEXT_CONFIG({
                        .fontId = 1, .fontSize = 13, .textColor = c_col(pal->text_accent_blue), .wrapMode = CLAY_TEXT_WRAP_NONE
                    }));
                    CLAY(CLAY_ID("ZCConSp"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {}
                    build_zc_btn("ZCBtnCopyLog", 0, (st->copy_log_ticks > 0) ? "Copied!" : "Copy", ZL_BTN_NEUTRAL,
                                 st->log_count > 0, (st->copy_log_ticks > 0) ? 62.0f : 52.0f, 20.0f, false, 11, pal, dark, on_click_copy_log, st);
                    build_zc_btn("ZCBtnClearLog", 0, "Clear", ZL_BTN_NEUTRAL,
                                 st->log_count > 0, 52.0f, 20.0f, false, 11, pal, dark, on_click_clear_log, st);
                }
                CLAY(CLAY_ID("ZCConHdrSep"), {
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                    .backgroundColor = c_col(pal->card_border)
                }) {}
                bool need_hsb = (st->console_content_w > st->console_view_w + 2.0f && st->console_view_w > 20.0f);
                CLAY(CLAY_ID("ZCConsoleFrame"), {
                    .layout = {
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                        .padding = { 6, 6, 5, 5 },
                        .childGap = 3
                    },
                    .backgroundColor = c_col(pal->pane_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(4),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(inset_bd) }
                }) {
                    CLAY(CLAY_ID("ZCConsoleTopRow"), {
                        .layout = {
                            .layoutDirection = CLAY_LEFT_TO_RIGHT,
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                            .childGap = 4
                        }
                    }) {
                        CLAY(CLAY_ID("ZLConsoleScroll"), {
                            .layout = {
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                                .padding = { 0, 12, 0, 8 },
                                .childGap = 2
                            },
                            .clip = { .vertical = true, .horizontal = true, .childOffset = { -st->console_scroll_x, -st->console_scroll_y } }
                        }) {
                            for (int i = 0; i < st->log_count; ++i) {
                                CLAY(CLAY_IDI("ZLLogLine", (uint32_t)i), {
                                    .layout = {
                                        .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
                                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
                                    }
                                }) {
                                    CLAY_TEXT(c_str(st->logs[i]), CLAY_TEXT_CONFIG({
                                        .fontId = 2, .fontSize = 11,
                                        .textColor = c_col(console_line_color(st->logs[i], pal)),
                                        .wrapMode = CLAY_TEXT_WRAP_NONE
                                    }));
                                }
                            }
                        }
                        render_vertical_scrollbar("ZLConSBTrack", "ZLConSBThumb",
                                                  st->console_view_h, st->console_content_h, st->console_scroll_y, dark, st->scroll_drag_kind == 3);
                    }
                    if (need_hsb) {
                        render_horizontal_scrollbar("ZLConHSBTrack", "ZLConHSBThumb",
                                                    st->console_view_w, st->console_content_w, st->console_scroll_x, dark, st->scroll_drag_kind == 4);
                    }
                }
            }
        }

        /* 5. Footer Status + Action Row (1:1 ZuCompleluxe ZCFooter parity) */
        uint32_t led_col = pal->text_dim;
        if (st->busy) led_col = pal->text_accent_blue;
        else if (st->report.state == ZL_STATE_VANILLA) led_col = pal->text_accent_green;
        else if (sep_enabled) led_col = pal->text_accent_amber;
        else if (st->report.state == ZL_STATE_MISSING_ASSETS) led_col = pal->text_accent_red;

        const char *short_status = "Select Zuma Deluxe folder";
        if (st->busy) {
            short_status = st->busy_title[0] ? st->busy_title : "Working...";
        } else if (st->report.state == ZL_STATE_VANILLA) {
            short_status = st->mods_mode ? "Ready to launch selected Mod/Patch" : "Ready (Vanilla Zuma Deluxe)";
        } else if (st->report.state == ZL_STATE_PATCHED_FULL || st->report.state == ZL_STATE_PATCHED_ONLY) {
            short_status = "Patched root in ./ (Click Separate)";
        } else if (st->report.state == ZL_STATE_RESIDUAL_DIRTY) {
            short_status = "Residual files in ./ (Click Clean)";
        } else if (st->report.state == ZL_STATE_MISSING_ASSETS) {
            short_status = "Missing vanilla game assets";
        } else {
            short_status = "Invalid Zuma Deluxe directory";
        }

        CLAY(CLAY_ID("ZCFooter"), {
            .layout = {
                .layoutDirection = side_by_side ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(side_by_side ? 46.0f : 56.0f) },
#ifdef ZL_MOBILE_UI
                .padding = { 12, 12, 8, 10 },
#else
                .padding = { 18, 18, 0, 16 },
#endif
                .childGap = 8,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER }
            },
#ifdef ZL_MOBILE_UI
            .backgroundColor = c_col(pal->bar_bg),
            .border = { .width = { .top = 1 }, .color = c_col(pal->bar_border) }
#else
            .backgroundColor = c_col(pal->workspace_bg)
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
                CLAY_TEXT(c_str(short_status), CLAY_TEXT_CONFIG({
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

        /* 6. Top Menu Dropdown Popups + Cascading Submenus (1:1 ZuCompleluxe Parity) */
        if (st->open_menu > 0 && st->modal == ZL_MODAL_NONE) {
#ifndef ZL_MOBILE_UI
            if (!pointer_down && pointer_x >= 0.0f && pointer_y >= 0.0f) {
                int prev_m = st->open_menu;
                if (pt_in_clay_elem(CLAY_ID("ZCMenuBtnFile"), pointer_x, pointer_y))          st->open_menu = 1;
                else if (pt_in_clay_elem(CLAY_ID("ZCMenuBtnView"), pointer_x, pointer_y))     st->open_menu = 2;
                else if (pt_in_clay_elem(CLAY_ID("ZCMenuBtnSettings"), pointer_x, pointer_y)) st->open_menu = 3;
                else if (pt_in_clay_elem(CLAY_ID("ZCMenuBtnHelp"), pointer_x, pointer_y))     st->open_menu = 4;
                if (st->open_menu != prev_m) {
                    st->show_view_theme_sub = false;
                    st->show_help_autoupd_sub = false;
                }
                if (st->open_menu == 2) {
                    if (pt_in_clay_elem(CLAY_IDI("ZCMViewTheme", 0), pointer_x, pointer_y) ||
                        (st->show_view_theme_sub && pt_in_clay_elem(CLAY_ID("ZCSubMenuPopup"), pointer_x, pointer_y))) {
                        st->show_view_theme_sub = true;
                    } else if (pt_in_clay_elem(CLAY_ID("ZCMenuPopup"), pointer_x, pointer_y)) {
                        st->show_view_theme_sub = false;
                    }
                } else if (st->open_menu == 4) {
                    if (pt_in_clay_elem(CLAY_IDI("ZCMHelpAutoUpd", 0), pointer_x, pointer_y) ||
                        (st->show_help_autoupd_sub && pt_in_clay_elem(CLAY_ID("ZCSubMenuPopup"), pointer_x, pointer_y))) {
                        st->show_help_autoupd_sub = true;
                    } else if (pt_in_clay_elem(CLAY_ID("ZCMenuPopup"), pointer_x, pointer_y)) {
                        st->show_help_autoupd_sub = false;
                    }
                }
            }
#endif
            CLAY(CLAY_ID("ZLDropBackdrop"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_ROOT, .offset = { 0, ZL_UI_MENU_BAR_H }, .zIndex = 35 },
                .layout = { .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h - ZL_UI_MENU_BAR_H) } }
            }) {
                Clay_OnHover(on_click_close_menu, st);
            }
            Clay_ElementId anchor =
                (st->open_menu == 1) ? CLAY_ID("ZCMenuBtnFile") :
                (st->open_menu == 2) ? CLAY_ID("ZCMenuBtnView") :
                (st->open_menu == 3) ? CLAY_ID("ZCMenuBtnSettings") :
                                       CLAY_ID("ZCMenuBtnHelp");
            float menu_w = ZL_UI_MENU_POPUP_W;
            if (win_w > 40.0f && menu_w > win_w - 12.0f) menu_w = win_w - 12.0f;
            Clay_ElementData anchor_ed = Clay_GetElementData(anchor);
            float anchor_x = anchor_ed.found ? anchor_ed.boundingBox.x : 6.0f;
            float menu_off_x = 0.0f;
            if (anchor_x + menu_w > win_w - 6.0f) menu_off_x = (win_w - 6.0f) - (anchor_x + menu_w);
            if (anchor_x + menu_off_x < 6.0f) menu_off_x = 6.0f - anchor_x;
            float menu_right = anchor_x + menu_off_x + menu_w;
            bool view_sub_inline = (menu_right + 210.0f > win_w - 6.0f);
            bool help_sub_inline = (menu_right + 190.0f > win_w - 6.0f);
            uint32_t mpopup_bd = dark ? 0x374152FFu : 0xB4BECDu;
            uint32_t sub_in_bg = dark ? 0x21252EFFu : 0xD3D8E2FFu;
            uint32_t sub_in_bd = dark ? 0x3A4456FFu : 0xACB4C4FFu;

            CLAY(CLAY_ID("ZCMenuPopup"), {
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_ELEMENT_WITH_ID,
                    .parentId = anchor.id,
                    .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_LEFT_BOTTOM },
                    .offset = { menu_off_x, 1 },
                    .zIndex = 50
                },
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(menu_w), CLAY_SIZING_FIT(28) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .padding = { 3, 3, 3, 3 },
                    .childGap = 1
                },
                .backgroundColor = c_col(pal->bar_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(mpopup_bd) }
            }) {
                if (st->open_menu == 1) {
                    build_menu_dropdown_item_ex("MFDir", 0, "Select Game Folder...", "Ctrl+O", !st->busy, false, false, false, pal, dark, on_click_folder, st);
                    build_menu_dropdown_item_ex("MFSep", 0, sep_label, "Ctrl+S", sep_enabled, false, false, false, pal, dark, on_click_setup_separate, st);
                    build_menu_dropdown_item_ex("MFMod", 0, "Install Mod / Patch...", "Ctrl+M", inst_enabled, false, false, false, pal, dark, on_click_open_mod_installer, st);
                    build_menu_dropdown_item_ex("MFLaunch", 0, "Launch Zuma", "Ctrl+L", launch_enabled, false, false, false, pal, dark, on_click_launch, st);
                    build_menu_dropdown_sep("MFSep1", pal);
                    build_menu_dropdown_item_ex("MFExit", 0, "Exit", "Alt+F4", true, false, false, false, pal, dark, on_click_exit, st);
                } else if (st->open_menu == 2) {
                    build_menu_dropdown_item_ex("ZCMViewTheme", 0, "Theme", NULL, true, false, true, st->show_view_theme_sub, pal, dark, on_click_toggle_view_theme_sub, st);
                    if (view_sub_inline && st->show_view_theme_sub) {
                        CLAY(CLAY_ID("ZCSubMenuPopup"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 4, 3, 3 }, .childGap = 1 },
                            .backgroundColor = c_col(sub_in_bg), .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(sub_in_bd) }
                        }) {
                            build_menu_dropdown_item_ex("ZCMViewLight", 0, "Light Mode", NULL, true, st->cfg.theme == ZL_THEME_LIGHT, false, false, pal, dark, on_click_theme_light, st);
                            build_menu_dropdown_item_ex("ZCMViewDark", 0, "Dark Mode", NULL, true, st->cfg.theme == ZL_THEME_DARK, false, false, pal, dark, on_click_theme_dark, st);
                            build_menu_dropdown_item_ex("ZCMViewSystem", 0, "Use System Default", NULL, true, st->cfg.theme == ZL_THEME_SYSTEM, false, false, pal, dark, on_click_theme_system, st);
                            build_menu_dropdown_sep("ZCMThemeSep1", pal);
                            build_menu_dropdown_item_ex("ZCMViewToggle", 0, "Toggle Theme", "Ctrl+T", true, false, false, false, pal, dark, on_click_theme, st);
                        }
                    }
                    build_menu_dropdown_sep("MVSep1", pal);
                    build_menu_dropdown_item_ex("MVRef", 0, "Rescan Game & Extras", "F5", !st->busy, false, false, false, pal, dark, on_click_refresh, st);
                } else if (st->open_menu == 3) {
                    build_menu_dropdown_item_ex("MSPref", 0, "Preferences...", "Ctrl+,", !st->busy, false, false, false, pal, dark, on_click_open_prefs, st);
                    build_menu_dropdown_sep("MSSep1", pal);
                    build_menu_dropdown_item_ex("MSUD", 0, "Share Vanilla Saves", NULL, !st->busy,
                                                st->cfg.share_vanilla_userdata, false, false, pal, dark, on_click_toggle_share_ud, st);
                    if (st->report.has_zumatest_log) {
                        build_menu_dropdown_item_ex("MSZTL", 0, "Use zumatest.log", NULL, !st->busy,
                                                    st->cfg.use_zumatest_log, false, false, pal, dark, on_click_toggle_zumatest_log, st);
                    }
                } else if (st->open_menu == 4) {
                    build_menu_dropdown_item_ex("MHKeys", 0, "Keyboard Shortcuts...", "Ctrl+H", true, false, false, false, pal, dark, on_click_open_shortcuts, st);
                    build_menu_dropdown_sep("MHSep1", pal);
                    build_menu_dropdown_item_ex("MHUpd", 0, "Check for Updates...", NULL, !st->busy, false, false, false, pal, dark, on_click_open_updates, st);
                    build_menu_dropdown_item_ex("ZCMHelpAutoUpd", 0, "Auto-Update", NULL, true, false, true, st->show_help_autoupd_sub, pal, dark, on_click_toggle_help_auto_sub, st);
                    if (help_sub_inline && st->show_help_autoupd_sub) {
                        CLAY(CLAY_ID("ZCSubMenuPopup"), {
                            .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 12, 4, 3, 3 }, .childGap = 1 },
                            .backgroundColor = c_col(sub_in_bg), .cornerRadius = CLAY_CORNER_RADIUS(4),
                            .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(sub_in_bd) }
                        }) {
                            build_menu_dropdown_item_ex("ZCMHelpAutoOff", 0, "Off", NULL, true, st->cfg.auto_update_mode == 0, false, false, pal, dark, on_click_auto_upd_0, st);
                            build_menu_dropdown_item_ex("ZCMHelpAutoAsk", 0, "Always Ask", NULL, true, st->cfg.auto_update_mode == 1, false, false, pal, dark, on_click_auto_upd_1, st);
                            build_menu_dropdown_item_ex("ZCMHelpAutoOn", 0, "Update Automatically", NULL, true, st->cfg.auto_update_mode == 2, false, false, pal, dark, on_click_auto_upd_2, st);
                        }
                    }
                    build_menu_dropdown_sep("MHSep2", pal);
                    build_menu_dropdown_item_ex("MHCoffee", 0, "Buy Me a Coffee...", NULL, true, false, false, false, pal, dark, on_click_open_coffee, st);
                    build_menu_dropdown_sep("MHSep3", pal);
                    build_menu_dropdown_item_ex("MHAbt", 0, "About " ZL_APP_NAME "...", NULL, true, false, false, false, pal, dark, on_click_about, st);
                }
            }

            if (st->open_menu == 2 && st->show_view_theme_sub && !view_sub_inline) {
                CLAY(CLAY_ID("ZCSubMenuPopup"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_FIXED(210), CLAY_SIZING_FIT(28) }, .padding = { 3, 3, 3, 3 }, .childGap = 1 },
                    .backgroundColor = c_col(pal->bar_bg), .cornerRadius = CLAY_CORNER_RADIUS(4),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(mpopup_bd) },
                    .floating = {
                        .attachTo = CLAY_ATTACH_TO_ELEMENT_WITH_ID,
                        .parentId = CLAY_IDI("ZCMViewTheme", 0).id,
                        .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_RIGHT_TOP },
                        .offset = { 2, -3 },
                        .zIndex = 55
                    }
                }) {
                    build_menu_dropdown_item_ex("ZCMViewLight", 0, "Light Mode", NULL, true, st->cfg.theme == ZL_THEME_LIGHT, false, false, pal, dark, on_click_theme_light, st);
                    build_menu_dropdown_item_ex("ZCMViewDark", 0, "Dark Mode", NULL, true, st->cfg.theme == ZL_THEME_DARK, false, false, pal, dark, on_click_theme_dark, st);
                    build_menu_dropdown_item_ex("ZCMViewSystem", 0, "Use System Default", NULL, true, st->cfg.theme == ZL_THEME_SYSTEM, false, false, pal, dark, on_click_theme_system, st);
                    build_menu_dropdown_sep("ZCMThemeSep1", pal);
                    build_menu_dropdown_item_ex("ZCMViewToggle", 0, "Toggle Theme", "Ctrl+T", true, false, false, false, pal, dark, on_click_theme, st);
                }
            } else if (st->open_menu == 4 && st->show_help_autoupd_sub && !help_sub_inline) {
                CLAY(CLAY_ID("ZCSubMenuPopup"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_FIXED(190), CLAY_SIZING_FIT(28) }, .padding = { 3, 3, 3, 3 }, .childGap = 1 },
                    .backgroundColor = c_col(pal->bar_bg), .cornerRadius = CLAY_CORNER_RADIUS(4),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(mpopup_bd) },
                    .floating = {
                        .attachTo = CLAY_ATTACH_TO_ELEMENT_WITH_ID,
                        .parentId = CLAY_IDI("ZCMHelpAutoUpd", 0).id,
                        .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_RIGHT_TOP },
                        .offset = { 2, -3 },
                        .zIndex = 55
                    }
                }) {
                    build_menu_dropdown_item_ex("ZCMHelpAutoOff", 0, "Off", NULL, true, st->cfg.auto_update_mode == 0, false, false, pal, dark, on_click_auto_upd_0, st);
                    build_menu_dropdown_item_ex("ZCMHelpAutoAsk", 0, "Always Ask", NULL, true, st->cfg.auto_update_mode == 1, false, false, pal, dark, on_click_auto_upd_1, st);
                    build_menu_dropdown_item_ex("ZCMHelpAutoOn", 0, "Update Automatically", NULL, true, st->cfg.auto_update_mode == 2, false, false, pal, dark, on_click_auto_upd_2, st);
                }
            }
        }

        /* 6b. Right-Click Context Menu for Mod / Patch / ZuPather rows */
        if (st->ctx_menu_kind > 0 && st->modal == ZL_MODAL_NONE) {
            float ctx_w = 148.0f;
            float ctx_h = (st->ctx_menu_kind == 3) ? 34.0f : 62.0f;
            float cx = st->ctx_menu_x;
            float cy = st->ctx_menu_y;
            if (cx + ctx_w > win_w - 6.0f) cx = win_w - ctx_w - 6.0f;
            if (cy + ctx_h > win_h - 6.0f) cy = win_h - ctx_h - 6.0f;
            if (cx < 6.0f) cx = 6.0f;
            if (cy < ZL_UI_MENU_BAR_H + 2.0f) cy = ZL_UI_MENU_BAR_H + 2.0f;
            uint32_t cpopup_bd = dark ? 0x374152FFu : 0xB4BECDu;

            CLAY(CLAY_ID("ZLCtxBackdrop"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_ROOT, .offset = { 0, 0 }, .zIndex = 36 },
                .layout = { .sizing = { CLAY_SIZING_FIXED(win_w), CLAY_SIZING_FIXED(win_h) } }
            }) {
                Clay_OnHover(on_click_close_ctx_menu, st);
            }
            CLAY(CLAY_ID("ZLCtxMenuPopup"), {
                .floating = { .attachTo = CLAY_ATTACH_TO_ROOT, .offset = { cx, cy }, .zIndex = 52 },
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(ctx_w), CLAY_SIZING_FIT(28) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .padding = { 3, 3, 3, 3 },
                    .childGap = 1
                },
                .backgroundColor = c_col(pal->bar_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(4),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(cpopup_bd) }
            }) {
                if (st->ctx_menu_kind == 1 || st->ctx_menu_kind == 2) {
                    build_menu_dropdown_item_ex("CtxRename", 0, "Rename", NULL, !st->busy, false, false, false, pal, dark, on_click_ctx_rename, st);
                    build_menu_dropdown_item_ex("CtxRemove", 0, "Remove", NULL, !st->busy, false, false, false, pal, dark, on_click_ctx_remove, st);
                } else {
                    build_menu_dropdown_item_ex("CtxRemove", 0, "Remove", NULL, !st->busy, false, false, false, pal, dark, on_click_ctx_remove, st);
                }
            }
        }

#ifdef ZL_MOBILE_UI
        /* Mobile in-canvas overlay modal (desktop Linux & Windows render native OS modal windows via zl_ui_build_modal_clay_tree) */
        if (st->modal != ZL_MODAL_NONE) {
            float mw = win_w * 0.88f;
            if (mw > 560.0f) mw = 560.0f;
            if (mw < 300.0f) mw = win_w - 20.0f;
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
                    .backgroundColor = c_col(pal->workspace_bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(10),
                    .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = c_col(pal->text_accent_blue) }
                }) {
                    render_modal_contents(st, mw - 32.0f, pal, dark);
                }
            }
        }
#endif
    }
}
