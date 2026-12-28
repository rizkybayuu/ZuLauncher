#define _POSIX_C_SOURCE 200809L
#include "zl_extras.h"
#include "zl_version.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

static int count_files_cb(const ZlWalkEntry *ent, void *ctx) {
    int *cnt = (int *)ctx;
    if (!ent->is_dir) (*cnt)++;
    return 0;
}

static int cmp_item(const void *a, const void *b) {
    const ZlExtraItem *ia = (const ZlExtraItem *)a;
    const ZlExtraItem *ib = (const ZlExtraItem *)b;
    return zl_stricmp(ia->name, ib->name);
}

static void inspect_extra_item(ZlExtraItem *it, bool is_patch) {
    zl_walk_dir(it->dir_path, count_files_cb, &it->file_count);
    char tmp[ZL_PATH_MAX];
    it->has_levels_xml = zl_resolve_ci_file(it->dir_path, "levels/levels.xml", tmp, sizeof(tmp));
    it->has_images = zl_resolve_ci_dir(it->dir_path, "images", tmp, sizeof(tmp));
    it->has_overlay_xml = zl_resolve_ci_file(it->dir_path, "properties/overlay.xml", tmp, sizeof(tmp));

    if (is_patch) {
        static const char *const kExes[] = {
            "Zuma.exe", "popcapgame1.exe", "Zuma Deluxe.exe", "ZumaDeluxe.exe"
        };
        for (size_t i = 0; i < sizeof(kExes) / sizeof(kExes[0]); ++i) {
            if (zl_resolve_ci_file(it->dir_path, kExes[i], tmp, sizeof(tmp))) {
                it->has_exe = true;
                snprintf(it->exe_name, sizeof(it->exe_name), "%s", zl_path_basename(tmp));
                break;
            }
        }
        char mod_dir[ZL_PATH_MAX];
        if (zl_resolve_ci_dir(it->dir_path, "modules", mod_dir, sizeof(mod_dir))) {
#ifdef _WIN32
            char pat[ZL_PATH_MAX];
            zl_path_join(pat, sizeof(pat), mod_dir, "*.dll");
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA(pat, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) it->dll_count++;
                } while (FindNextFileA(h, &fd));
                FindClose(h);
            }
#else
            DIR *d = opendir(mod_dir);
            if (d) {
                struct dirent *de;
                while ((de = readdir(d)) != NULL) {
                    size_t nl = strlen(de->d_name);
                    if (nl > 4 && zl_stricmp(de->d_name + nl - 4, ".dll") == 0) it->dll_count++;
                }
                closedir(d);
            }
#endif
        }
    }
}

static void scan_bucket(const char *bucket_dir, ZlExtraItem *arr, int *out_cnt, bool is_patch) {
    *out_cnt = 0;
    if (!zl_dir_exists(bucket_dir)) return;

#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), bucket_dir, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (fd.cFileName[0] == '.') continue;
            if (*out_cnt >= ZL_MAX_ITEMS) break;
            ZlExtraItem item;
            memset(&item, 0, sizeof(item));
            snprintf(item.name, sizeof(item.name), "%s", fd.cFileName);
            zl_path_join(item.dir_path, sizeof(item.dir_path), bucket_dir, fd.cFileName);
            inspect_extra_item(&item, is_patch);
            if (item.file_count > 0) {
                arr[(*out_cnt)++] = item;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(bucket_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && *out_cnt < ZL_MAX_ITEMS) {
            if (de->d_name[0] == '.') continue;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), bucket_dir, de->d_name);
            if (!zl_dir_exists(sub)) continue;
            ZlExtraItem item;
            memset(&item, 0, sizeof(item));
            snprintf(item.name, sizeof(item.name), "%.127s", de->d_name);
            snprintf(item.dir_path, sizeof(item.dir_path), "%s", sub);
            inspect_extra_item(&item, is_patch);
            if (item.file_count > 0) {
                arr[(*out_cnt)++] = item;
            }
        }
        closedir(d);
    }
#endif

    if (*out_cnt > 1) {
        qsort(arr, (size_t)*out_cnt, sizeof(ZlExtraItem), cmp_item);
    }
}

void zl_extras_scan(const char *game_root, ZlExtrasCatalog *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!game_root || !game_root[0]) return;

    char mods_dir[ZL_PATH_MAX], patch_dir[ZL_PATH_MAX];
    zl_path_join(mods_dir, sizeof(mods_dir), game_root, ZL_MODS_REL);
    zl_path_join(patch_dir, sizeof(patch_dir), game_root, ZL_PATCH_REL);

    scan_bucket(mods_dir, out->mods, &out->mod_count, false);
    scan_bucket(patch_dir, out->patches, &out->patch_count, true);
}

bool zl_extras_delete_item(const char *game_root, bool is_patch, const char *name) {
    if (!game_root || !name || !name[0] || !zl_path_is_safe_rel(name)) return false;
    char bucket[ZL_PATH_MAX], target[ZL_PATH_MAX];
    zl_path_join(bucket, sizeof(bucket), game_root, is_patch ? ZL_PATCH_REL : ZL_MODS_REL);
    zl_path_join(target, sizeof(target), bucket, name);
    if (!zl_dir_exists(target)) return false;
    return zl_rm_tree(target);
}

bool zl_extras_rename_item(const char *game_root, bool is_patch, const char *old_name, const char *new_name, char *err_buf, size_t err_cap) {
    if (err_buf && err_cap > 0) err_buf[0] = '\0';
    if (!game_root || !game_root[0] || !old_name || !old_name[0] || !new_name || !new_name[0]) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Invalid item name.");
        return false;
    }
    if (strcmp(new_name, ".") == 0 || strcmp(new_name, "..") == 0 || !zl_path_is_safe_rel(new_name)) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Name contains invalid path characters.");
        return false;
    }
    for (const char *p = new_name; *p; ++p) {
        if (*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' ||
            *p == '"' || *p == '<' || *p == '>' || *p == '|') {
            if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Name cannot contain / \\ : * ? \" < > |");
            return false;
        }
    }
    if (strcmp(old_name, new_name) == 0) return true;

    char bucket[ZL_PATH_MAX], old_dir[ZL_PATH_MAX], new_dir[ZL_PATH_MAX];
    zl_path_join(bucket, sizeof(bucket), game_root, is_patch ? ZL_PATCH_REL : ZL_MODS_REL);
    zl_path_join(old_dir, sizeof(old_dir), bucket, old_name);
    zl_path_join(new_dir, sizeof(new_dir), bucket, new_name);
    if (!zl_dir_exists(old_dir)) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Source folder not found.");
        return false;
    }
    if (zl_dir_exists(new_dir) && zl_stricmp(old_name, new_name) != 0) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "An item with that name already exists.");
        return false;
    }
    if (!zl_rename_path(old_dir, new_dir)) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Failed to rename folder on disk (check if in use).");
        return false;
    }
    return true;
}

void zl_config_defaults(ZlConfig *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->share_vanilla_userdata = false;
    cfg->use_zumatest_log = true;
    cfg->remember_selections = true;
    cfg->auto_scroll_console = true;
    cfg->minimize_on_launch = false;
    memset(cfg->warn_perm, 0, sizeof(cfg->warn_perm));
    cfg->theme = ZL_THEME_SYSTEM;
    cfg->auto_update_mode = 1;
}

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

bool zl_config_load(const char *game_root, ZlConfig *cfg) {
    zl_config_defaults(cfg);
    if (!game_root || !game_root[0]) return false;
    snprintf(cfg->last_game_dir, sizeof(cfg->last_game_dir), "%s", game_root);

    char ini_path[ZL_PATH_MAX];
    zl_path_join(ini_path, sizeof(ini_path), game_root, ZL_INI_REL);
    FILE *fp = fopen(ini_path, "r");
    if (!fp) return false;

    char line[ZL_PATH_MAX + 64];
    while (fgets(line, sizeof(line), fp)) {
        trim_crlf(line);
        if (!line[0] || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;
        if (strcmp(k, "SelectedMod") == 0) {
            snprintf(cfg->selected_mod, sizeof(cfg->selected_mod), "%s", v);
        } else if (strcmp(k, "SelectedPatch") == 0) {
            snprintf(cfg->selected_patch, sizeof(cfg->selected_patch), "%s", v);
        } else if (strcmp(k, "ShareVanillaUserdata") == 0) {
            cfg->share_vanilla_userdata = (atoi(v) != 0);
        } else if (strcmp(k, "UseZumaTestLog") == 0) {
            cfg->use_zumatest_log = (atoi(v) != 0);
        } else if (strcmp(k, "RememberSelections") == 0) {
            cfg->remember_selections = (atoi(v) != 0);
        } else if (strcmp(k, "AutoScrollConsole") == 0) {
            cfg->auto_scroll_console = (atoi(v) != 0);
        } else if (strcmp(k, "MinimizeOnLaunch") == 0) {
            cfg->minimize_on_launch = (atoi(v) != 0);
        } else if (strcmp(k, "MuteRemovePerm") == 0) {
            cfg->warn_perm[ZL_SAFE_REMOVE_ITEM] = (atoi(v) != 0);
        } else if (strcmp(k, "MuteSeparatePerm") == 0) {
            cfg->warn_perm[ZL_SAFE_SEPARATE_ROOT] = (atoi(v) != 0);
        } else if (strcmp(k, "MuteModNoPatchPerm") == 0) {
            cfg->warn_perm[ZL_SAFE_MOD_WITHOUT_PATCH] = (atoi(v) != 0);
        } else if (strcmp(k, "MuteShareSavesPerm") == 0) {
            cfg->warn_perm[ZL_SAFE_SHARE_SAVES] = (atoi(v) != 0);
        } else if (strcmp(k, "MuteSoundAlertsPerm") == 0) {
            cfg->warn_perm[ZL_SAFE_SOUND_ALERTS] = (atoi(v) != 0);
        } else if (strcmp(k, "Theme") == 0) {
            int th = atoi(v);
            cfg->theme = (th >= 0 && th <= 2) ? th : ZL_THEME_SYSTEM;
        } else if (strcmp(k, "AutoUpdateMode") == 0) {
            int m = atoi(v);
            cfg->auto_update_mode = (m >= 0 && m <= 2) ? m : 1;
        } else if (strcmp(k, "LastGameDir") == 0 && v[0]) {
            snprintf(cfg->last_game_dir, sizeof(cfg->last_game_dir), "%s", v);
        }
    }
    fclose(fp);
    return true;
}

bool zl_config_save(const char *game_root, const ZlConfig *cfg) {
    if (!game_root || !game_root[0] || !cfg) return false;
    char ini_path[ZL_PATH_MAX];
    zl_path_join(ini_path, sizeof(ini_path), game_root, ZL_INI_REL);
    char extras_dir[ZL_PATH_MAX];
    zl_path_join(extras_dir, sizeof(extras_dir), game_root, ZL_EXTRAS_DIR);
    if (!zl_mkdir_p(extras_dir)) return false;

    FILE *fp = fopen(ini_path, "w");
    if (!fp) return false;
    fprintf(fp,
        "[ZuLauncher]\n"
        "SelectedMod=%s\n"
        "SelectedPatch=%s\n"
        "ShareVanillaUserdata=%d\n"
        "UseZumaTestLog=%d\n"
        "RememberSelections=%d\n"
        "AutoScrollConsole=%d\n"
        "MinimizeOnLaunch=%d\n"
        "MuteRemovePerm=%d\n"
        "MuteSeparatePerm=%d\n"
        "MuteModNoPatchPerm=%d\n"
        "MuteShareSavesPerm=%d\n"
        "MuteSoundAlertsPerm=%d\n"
        "Theme=%d\n"
        "AutoUpdateMode=%d\n"
        "LastGameDir=%s\n",
        cfg->selected_mod,
        cfg->selected_patch,
        cfg->share_vanilla_userdata ? 1 : 0,
        cfg->use_zumatest_log ? 1 : 0,
        cfg->remember_selections ? 1 : 0,
        cfg->auto_scroll_console ? 1 : 0,
        cfg->minimize_on_launch ? 1 : 0,
        cfg->warn_perm[ZL_SAFE_REMOVE_ITEM] ? 1 : 0,
        cfg->warn_perm[ZL_SAFE_SEPARATE_ROOT] ? 1 : 0,
        cfg->warn_perm[ZL_SAFE_MOD_WITHOUT_PATCH] ? 1 : 0,
        cfg->warn_perm[ZL_SAFE_SHARE_SAVES] ? 1 : 0,
        cfg->warn_perm[ZL_SAFE_SOUND_ALERTS] ? 1 : 0,
        cfg->theme,
        cfg->auto_update_mode,
        cfg->last_game_dir[0] ? cfg->last_game_dir : game_root
    );
    fclose(fp);
    return true;
}

void zl_resolve_userdata_dir(
    const char *game_root,
    const ZlConfig *cfg,
    char *out_dir,
    size_t cap
) {
    if (!out_dir || cap == 0) return;
    out_dir[0] = '\0';
    if (!game_root || !game_root[0]) return;

    bool is_vanilla = (!cfg || (!cfg->selected_mod[0] && !cfg->selected_patch[0]));
    if (is_vanilla || (cfg && cfg->share_vanilla_userdata)) {
        zl_path_join(out_dir, cap, game_root, "userdata");
        return;
    }

    char raw_slot[300];
    if (cfg->selected_mod[0] && cfg->selected_patch[0]) {
        snprintf(raw_slot, sizeof(raw_slot), "%s__%s", cfg->selected_mod, cfg->selected_patch);
    } else if (cfg->selected_mod[0]) {
        snprintf(raw_slot, sizeof(raw_slot), "mod_%s", cfg->selected_mod);
    } else {
        snprintf(raw_slot, sizeof(raw_slot), "patch_%s", cfg->selected_patch);
    }
    char safe_slot[256];
    zl_sanitize_slot_name(raw_slot, safe_slot, sizeof(safe_slot));

    char ud_root[ZL_PATH_MAX];
    zl_path_join(ud_root, sizeof(ud_root), game_root, ZL_USERDATA_REL);
    zl_path_join(out_dir, cap, ud_root, safe_slot);
}
