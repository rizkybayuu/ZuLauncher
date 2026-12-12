#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "zc_clay_gles.h"
#include "zc_font_atlas_ft.h"
#include "zc_android_pe_patcher.h"
#include "zc_platform.h"

#include "zl_extras.h"
#include "zl_fs.h"
#include "zl_migrator.h"
#include "zl_mod_installer.h"
#include "zl_ui_state.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zc_installer.h"
#include "zl_zip.h"

#include <SDL2/SDL.h>
#include <GLES2/gl2.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <png.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

typedef enum {
    WORK_NONE = 0,
    WORK_SETUP_SEPARATE,
    WORK_INSTALL_ZC,
    WORK_LAUNCH_GAME
} ZlLinuxWorkKind;

static ZlUiState       g_ui;
static pthread_mutex_t g_ui_mtx = PTHREAD_MUTEX_INITIALIZER;
static SDL_Window     *g_win = NULL;
static SDL_GLContext   g_gl_ctx = NULL;
static char            g_self_dir[ZL_PATH_MAX] = {0};
static volatile int    g_worker_active = 0;
static volatile int    g_dirty = 1;

static void get_self_exe_dir(char *out, size_t cap) {
    char exe[ZL_PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
        char *sl = strrchr(exe, '/');
        if (sl) {
            *sl = '\0';
            snprintf(out, cap, "%s", exe);
            return;
        }
    }
    snprintf(out, cap, ".");
}

static bool has_executable_in_path(const char *cmd) {
    const char *path_env = getenv("PATH");
    if (!path_env) return false;
    char *dup = strdup(path_env);
    if (!dup) return false;
    bool found = false;
    char *save = NULL;
    for (char *tok = strtok_r(dup, ":", &save); tok; tok = strtok_r(NULL, ":", &save)) {
        char probe[ZL_PATH_MAX];
        snprintf(probe, sizeof(probe), "%s/%s", tok, cmd);
        if (access(probe, X_OK) == 0) {
            found = true;
            break;
        }
    }
    free(dup);
    return found;
}

static bool run_argv_capture(const char *const argv[], char *out_buf, size_t cap) {
    int pfd[2];
    if (pipe(pfd) != 0) return false;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return false;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t used = 0;
    while (used + 1 < cap) {
        ssize_t r = read(pfd[0], out_buf + used, cap - 1 - used);
        if (r <= 0) break;
        used += (size_t)r;
    }
    out_buf[used] = '\0';
    close(pfd[0]);
    int status = 1;
    waitpid(pid, &status, 0);
    while (used > 0 && (out_buf[used - 1] == '\n' || out_buf[used - 1] == '\r')) {
        out_buf[--used] = '\0';
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 && used > 0;
}

static bool pick_dialog_linux(bool is_folder, const char *title, const char *start_dir, char *out_path, size_t cap) {
    char start[ZL_PATH_MAX];
    snprintf(start, sizeof(start), "%s/", (start_dir && start_dir[0]) ? start_dir : ".");
    if (has_executable_in_path("zenity")) {
        if (is_folder) {
            const char *av[] = { "zenity", "--file-selection", "--directory", "--title", title, "--filename", start, NULL };
            if (run_argv_capture(av, out_path, cap)) return true;
        } else {
            const char *av[] = {
                "zenity", "--file-selection", "--title", title, "--filename", start,
                "--file-filter=Archives & Packages | *.zip *.rar *.7z *.tar *.tar.gz *.tgz *.tar.xz *.tar.bz2 *.tar.zst *.exe *.apk",
                "--file-filter=All Files | *",
                NULL
            };
            if (run_argv_capture(av, out_path, cap)) return true;
        }
        return false;
    }
    if (has_executable_in_path("kdialog")) {
        if (is_folder) {
            const char *av[] = { "kdialog", "--getexistingdirectory", (start_dir && start_dir[0]) ? start_dir : ".", "--title", title, NULL };
            if (run_argv_capture(av, out_path, cap)) return true;
        } else {
            const char *av[] = { "kdialog", "--getopenfilename", (start_dir && start_dir[0]) ? start_dir : ".", NULL };
            if (run_argv_capture(av, out_path, cap)) return true;
        }
    }
    return false;
}

static void linux_log_cb(const char *msg, void *ctx) {
    (void)ctx;
    if (!msg) return;
    pthread_mutex_lock(&g_ui_mtx);
    zl_ui_push_log(&g_ui, msg);
    g_dirty = 1;
    pthread_mutex_unlock(&g_ui_mtx);
}

static void patcher_log_bridge(const char *msg) {
    linux_log_cb(msg, NULL);
}

static bool linux_http_get(const char *url, char **out_body, size_t *out_len, void *ctx) {
    (void)ctx;
    if (!url || !out_body || !out_len) return false;
    *out_body = NULL;
    *out_len = 0;

    int pfd[2];
    if (pipe(pfd) != 0) return false;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return false;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        const char *av[] = {
            "curl", "-4", "--http1.1", "-fsSL", "--max-time", "25",
            "-A", "ZuLauncher/0.1",
            "-H", "Accept: application/vnd.github+json",
            url, NULL
        };
        execvp("curl", (char *const *)av);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 65536, used = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        close(pfd[0]);
        waitpid(pid, NULL, 0);
        return false;
    }
    for (;;) {
        if (used + 4096 >= cap) {
            if (cap >= 8u * 1024u * 1024u) break;
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        ssize_t r = read(pfd[0], buf + used, cap - 1 - used);
        if (r <= 0) break;
        used += (size_t)r;
    }
    close(pfd[0]);
    int status = 1;
    waitpid(pid, &status, 0);
    buf[used] = '\0';
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || used == 0) {
        free(buf);
        return false;
    }
    *out_body = buf;
    *out_len = used;
    return true;
}

static bool linux_http_download(const char *url, const char *dst_path, void *ctx) {
    (void)ctx;
    if (!url || !dst_path) return false;
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        const char *av[] = {
            "curl", "-4", "--http1.1", "-fsSL",
            "--retry", "3", "--retry-delay", "2",
            "--speed-limit", "1024", "--speed-time", "30",
            "-A", "ZuLauncher/0.1", "-o", dst_path, url, NULL
        };
        execvp("curl", (char *const *)av);
        _exit(127);
    }
    int status = 1;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 && zl_file_exists(dst_path);
}

static bool linux_run_zc_patcher(const char *pkg_or_exe_path, const char *assets_dir, const char *stage_dir,
                                 const ZlZcInstallOpts *opts, zl_log_fn logger, void *log_ctx) {
    (void)pkg_or_exe_path;
    (void)logger;
    (void)log_ctx;
    zc_android_patch_opts_t p;
    memset(&p, 0, sizeof(p));
    p.target_dir = stage_dir;
    p.assets_root_dir = assets_dir;
    p.is_lite = opts->is_lite;
    p.full_game_mode = opts->full_game && !opts->is_lite;
    p.official_spheres = opts->official_spheres;
    p.width = (opts->target_w > 0) ? opts->target_w : 1200;
    p.height = (opts->target_h > 0) ? opts->target_h : 675;
    p.comp_checked = NULL;
    p.logger = patcher_log_bridge;

    zc_android_patch_result_t res;
    memset(&res, 0, sizeof(res));
    bool ok = zc_android_patch_game(&p, &res);
    if (!ok && res.message[0]) {
        linux_log_cb(res.message, NULL);
    }
    return ok;
}

static bool resolve_runner_bin(char *out_bin, size_t cap) {
    const char *appdir = getenv("ZC_APPDIR");
    if (!appdir || !appdir[0]) appdir = getenv("APPDIR");
    if (appdir && appdir[0]) {
        snprintf(out_bin, cap, "%s/usr/bin/zulauncher-runner", appdir);
        if (access(out_bin, X_OK) == 0) return true;
    }
    snprintf(out_bin, cap, "%s/zulauncher-runner", g_self_dir);
    if (access(out_bin, X_OK) == 0) return true;
    snprintf(out_bin, cap, "%s/zucompleluxe-runner", g_self_dir);
    if (access(out_bin, X_OK) == 0) return true;
    return false;
}

typedef struct {
    ZlLinuxWorkKind kind;
    char game_root[ZL_PATH_MAX];
    char selected_mod[128];
    char selected_patch[128];
    bool share_userdata;
    ZlZcInstallOpts zc_opts;
} WorkerArgs;

static void *worker_thread_main(void *arg) {
    WorkerArgs *wa = (WorkerArgs *)arg;
    bool ok = false;

    if (wa->kind == WORK_SETUP_SEPARATE) {
        ok = zl_migrate_root_to_extras(wa->game_root, "ZuCompleluxe", "Zuma Compleluxe", linux_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZC) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = linux_http_get;
        hooks.http_download = linux_http_download;
        hooks.run_patcher = linux_run_zc_patcher;
        ok = zl_install_zucompleluxe(wa->game_root, &wa->zc_opts, &hooks, linux_log_cb, NULL);
    } else if (wa->kind == WORK_LAUNCH_GAME) {
        char runner_bin[ZL_PATH_MAX];
        if (!resolve_runner_bin(runner_bin, sizeof(runner_bin))) {
            linux_log_cb("[ERROR] zulauncher-runner binary not found next to zulauncher-gui.", NULL);
        } else {
            char mod_dir[ZL_PATH_MAX] = {0};
            char patch_dir[ZL_PATH_MAX] = {0};
            char userdata_dir[ZL_PATH_MAX] = {0};
            char aot_dir[ZL_PATH_MAX] = {0};

            if (wa->selected_mod[0]) {
                snprintf(mod_dir, sizeof(mod_dir), "%s/%s/%s", wa->game_root, ZL_MODS_REL, wa->selected_mod);
            }
            if (wa->selected_patch[0]) {
                snprintf(patch_dir, sizeof(patch_dir), "%s/%s/%s", wa->game_root, ZL_PATCH_REL, wa->selected_patch);
            }

            ZlConfig tmp_cfg;
            zl_config_defaults(&tmp_cfg);
            snprintf(tmp_cfg.selected_mod, sizeof(tmp_cfg.selected_mod), "%s", wa->selected_mod);
            snprintf(tmp_cfg.selected_patch, sizeof(tmp_cfg.selected_patch), "%s", wa->selected_patch);
            tmp_cfg.share_vanilla_userdata = wa->share_userdata;
            zl_resolve_userdata_dir(wa->game_root, &tmp_cfg, userdata_dir, sizeof(userdata_dir));
            zl_mkdir_p(userdata_dir);

            const char *slot = wa->selected_patch[0] ? wa->selected_patch : (wa->selected_mod[0] ? wa->selected_mod : "vanilla");
            snprintf(aot_dir, sizeof(aot_dir), "%s/extras/.aot_cache/%s", wa->game_root, slot);
            zl_mkdir_p(aot_dir);

            linux_log_cb("[LAUNCH] Starting zulauncher-runner with isolated extras/ overlay...", NULL);
            pid_t pid = fork();
            if (pid == 0) {
                const char *av[16];
                int ai = 0;
                av[ai++] = runner_bin;
                if (mod_dir[0])   { av[ai++] = "--mod-dir";      av[ai++] = mod_dir; }
                if (patch_dir[0]) { av[ai++] = "--patch-dir";    av[ai++] = patch_dir; }
                av[ai++] = "--userdata-dir"; av[ai++] = userdata_dir;
                av[ai++] = "--aot-dir";      av[ai++] = aot_dir;
                av[ai++] = wa->game_root;
                av[ai] = NULL;
                execv(runner_bin, (char *const *)av);
                _exit(127);
            } else if (pid > 0) {
                int st = 0;
                waitpid(pid, &st, 0);
                ok = true;
            }
        }
    }

    pthread_mutex_lock(&g_ui_mtx);
    g_ui.busy = false;
    zl_ui_refresh(&g_ui);
    if (wa->kind == WORK_SETUP_SEPARATE) {
        zl_ui_push_log(&g_ui, ok ? "[DONE] Separated into extras/ cleanly!" : "[FAIL] Separation failed.");
    } else if (wa->kind == WORK_INSTALL_ZC) {
        zl_ui_push_log(&g_ui, ok ? "[DONE] ZuCompleluxe installed into extras/!" : "[FAIL] ZuCompleluxe install failed.");
    } else if (wa->kind == WORK_LAUNCH_GAME) {
        zl_ui_push_log(&g_ui, "[READY] Session ended.");
    }
    g_worker_active = 0;
    g_dirty = 1;
    pthread_mutex_unlock(&g_ui_mtx);

    free(wa);
    return NULL;
}

static void start_worker(ZlLinuxWorkKind kind, const char *title) {
    if (g_worker_active) return;
    WorkerArgs *wa = (WorkerArgs *)calloc(1, sizeof(WorkerArgs));
    if (!wa) return;
    wa->kind = kind;
    snprintf(wa->game_root, sizeof(wa->game_root), "%s", g_ui.game_root);
    snprintf(wa->selected_mod, sizeof(wa->selected_mod), "%s", g_ui.cfg.selected_mod);
    snprintf(wa->selected_patch, sizeof(wa->selected_patch), "%s", g_ui.cfg.selected_patch);
    wa->share_userdata = g_ui.cfg.share_vanilla_userdata;
    wa->zc_opts = g_ui.zc_opts;

    g_ui.busy = true;
    snprintf(g_ui.busy_title, sizeof(g_ui.busy_title), "%s", title);
    if (kind != WORK_LAUNCH_GAME) {
        g_ui.modal = ZL_MODAL_PROGRESS;
    }
    g_worker_active = 1;
    g_dirty = 1;

    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&tid, &attr, worker_thread_main, wa) != 0) {
        g_ui.busy = false;
        g_worker_active = 0;
        free(wa);
    }
    pthread_attr_destroy(&attr);
}

static bool handle_pending_action_unlocked(void) {
    ZlPlatformAction act = g_ui.pending_action;
    g_ui.pending_action = ZL_ACTION_NONE;
    if (act == ZL_ACTION_NONE) return true;

    char picked[ZL_PATH_MAX] = {0};
    switch (act) {
        case ZL_ACTION_PICK_ZUMA_DIR:
            if (pick_dialog_linux(true, "Select Zuma Deluxe Game Folder", g_ui.game_root, picked, sizeof(picked))) {
                zl_ui_set_game_dir(&g_ui, picked);
            }
            break;
        case ZL_ACTION_PICK_MOD_ARCHIVE:
            if (pick_dialog_linux(false, "Select Mod or Patch Archive (.zip/.rar/.7z/.tar*)", g_ui.game_root, picked, sizeof(picked))) {
                zl_ui_begin_mod_source(&g_ui, picked);
            }
            break;
        case ZL_ACTION_PICK_MOD_DIR:
            if (pick_dialog_linux(true, "Select Mod or Patch Folder", g_ui.game_root, picked, sizeof(picked))) {
                zl_ui_begin_mod_source(&g_ui, picked);
            }
            break;
        case ZL_ACTION_PICK_ZC_LOCAL_FILE: {
            if (has_executable_in_path("zenity")) {
                char start[ZL_PATH_MAX];
                snprintf(start, sizeof(start), "%s/", g_ui.game_root[0] ? g_ui.game_root : ".");
                const char *av[] = {
                    "zenity", "--file-selection", "--title", "Select ZuCompleluxe Package", "--filename", start,
                    "--file-filter=ZuCompleluxe Packages | *.apk *.zip *.exe *.AppImage *.tar.gz *.tgz",
                    "--file-filter=All Files | *",
                    NULL
                };
                if (run_argv_capture(av, picked, sizeof(picked))) {
                    g_ui.zc_opts.from_local_file = true;
                    snprintf(g_ui.zc_opts.local_pkg_path, sizeof(g_ui.zc_opts.local_pkg_path), "%s", picked);
                }
            } else if (pick_dialog_linux(false, "Select ZuCompleluxe Package", g_ui.game_root, picked, sizeof(picked))) {
                g_ui.zc_opts.from_local_file = true;
                snprintf(g_ui.zc_opts.local_pkg_path, sizeof(g_ui.zc_opts.local_pkg_path), "%s", picked);
            }
            break;
        }
        case ZL_ACTION_SETUP_SEPARATE:
            start_worker(WORK_SETUP_SEPARATE, "Separating into extras/...");
            break;
        case ZL_ACTION_RUN_ZC_INSTALL:
            start_worker(WORK_INSTALL_ZC, "Installing ZuCompleluxe...");
            break;
        case ZL_ACTION_LAUNCH_GAME:
            start_worker(WORK_LAUNCH_GAME, "Running Zuma Deluxe...");
            break;
        case ZL_ACTION_EXIT:
            return false;
        default:
            break;
    }
    g_dirty = 1;
    return true;
}

static void find_fonts_dir(char *out, size_t cap) {
    const char *appdir = getenv("ZC_APPDIR");
    if (!appdir || !appdir[0]) appdir = getenv("APPDIR");
    if (appdir && appdir[0]) {
        snprintf(out, cap, "%s/usr/share/zulauncher/fonts", appdir);
        if (zl_dir_exists(out)) return;
    }
    snprintf(out, cap, "%s/../share/zulauncher/fonts", g_self_dir);
    if (zl_dir_exists(out)) return;
    snprintf(out, cap, "%s/res/fonts", g_self_dir);
    if (zl_dir_exists(out)) return;
    snprintf(out, cap, "res/fonts");
}

static void pick_initial_game_dir(const char *cli_dir, char *out, size_t cap) {
    if (cli_dir && cli_dir[0]) {
        snprintf(out, cap, "%s", cli_dir);
        return;
    }
    const char *appimg = getenv("APPIMAGE");
    if (appimg && appimg[0]) {
        char parent[ZL_PATH_MAX];
        zl_path_dirname(appimg, parent, sizeof(parent));
        ZlValidationReport r;
        zl_validate_zuma_dir(parent, &r);
        if (r.state != ZL_STATE_INVALID) {
            snprintf(out, cap, "%s", parent);
            return;
        }
        snprintf(out, cap, "%s", parent);
        return;
    }
    snprintf(out, cap, ".");
}

static bool load_png_rgba(const char *path, uint8_t **out_rgba, int *out_w, int *out_h) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    uint8_t sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        fclose(fp);
        return false;
    }
    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info_ptr = png_ptr ? png_create_info_struct(png_ptr) : NULL;
    if (!png_ptr || !info_ptr || setjmp(png_jmpbuf(png_ptr))) {
        png_destroy_read_struct(png_ptr ? &png_ptr : NULL, info_ptr ? &info_ptr : NULL, NULL);
        fclose(fp);
        return false;
    }
    png_init_io(png_ptr, fp);
    png_set_sig_bytes(png_ptr, 8);
    png_read_info(png_ptr, info_ptr);

    png_uint_32 w = png_get_image_width(png_ptr, info_ptr);
    png_uint_32 h = png_get_image_height(png_ptr, info_ptr);
    png_byte ctype = png_get_color_type(png_ptr, info_ptr);
    png_byte bdepth = png_get_bit_depth(png_ptr, info_ptr);

    if (bdepth == 16) png_set_strip_16(png_ptr);
    if (ctype == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png_ptr);
    if (ctype == PNG_COLOR_TYPE_GRAY && bdepth < 8) png_set_expand_gray_1_2_4_to_8(png_ptr);
    if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png_ptr);
    if (ctype == PNG_COLOR_TYPE_RGB || ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);
    }
    if (ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png_ptr);
    }
    png_read_update_info(png_ptr, info_ptr);

    size_t rowbytes = png_get_rowbytes(png_ptr, info_ptr);
    uint8_t *rgba = (uint8_t *)malloc((size_t)h * rowbytes);
    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rgba || !rows) {
        free(rgba); free(rows);
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        fclose(fp);
        return false;
    }
    for (png_uint_32 y = 0; y < h; ++y) rows[y] = rgba + (size_t)y * rowbytes;
    png_read_image(png_ptr, rows);
    free(rows);
    png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
    fclose(fp);

    *out_rgba = rgba;
    *out_w = (int)w;
    *out_h = (int)h;
    return true;
}

static bool save_png_rgba(const char *path, int w, int h, const uint8_t *rgba_bottom_up) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info_ptr = png_ptr ? png_create_info_struct(png_ptr) : NULL;
    if (!png_ptr || !info_ptr || setjmp(png_jmpbuf(png_ptr))) {
        png_destroy_write_struct(png_ptr ? &png_ptr : NULL, info_ptr ? &info_ptr : NULL);
        fclose(fp);
        return false;
    }
    png_init_io(png_ptr, fp);
    png_set_IHDR(png_ptr, info_ptr, (png_uint_32)w, (png_uint_32)h, 8,
                 PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png_ptr, info_ptr);
    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (rows) {
        for (int y = 0; y < h; ++y) {
            rows[y] = (png_bytep)(rgba_bottom_up + (size_t)(h - 1 - y) * (size_t)w * 4u);
        }
        png_write_image(png_ptr, rows);
        free(rows);
    }
    png_write_end(png_ptr, NULL);
    png_destroy_write_struct(&png_ptr, &info_ptr);
    fclose(fp);
    return true;
}

static void setup_launcher_icon(SDL_Window *win) {
    char cands[5][ZL_PATH_MAX];
    int n = 0;
    const char *appdir = getenv("ZC_APPDIR");
    if (!appdir || !appdir[0]) appdir = getenv("APPDIR");
    if (appdir && appdir[0]) {
        snprintf(cands[n++], ZL_PATH_MAX, "%s/zulauncher.png", appdir);
        snprintf(cands[n++], ZL_PATH_MAX, "%s/usr/share/zulauncher/zulauncher.png", appdir);
    }
    snprintf(cands[n++], ZL_PATH_MAX, "%s/zulauncher.png", g_self_dir);
    snprintf(cands[n++], ZL_PATH_MAX, "%s/../share/zulauncher/zulauncher.png", g_self_dir);
    snprintf(cands[n++], ZL_PATH_MAX, "%s/ZuLauncher.AppDir/zulauncher.png", g_self_dir);

    for (int i = 0; i < n; ++i) {
        if (!zl_file_exists(cands[i])) continue;
        uint8_t *rgba = NULL;
        int w = 0, h = 0;
        if (load_png_rgba(cands[i], &rgba, &w, &h) && rgba && w > 0 && h > 0) {
            SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom(
                rgba, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32);
            if (surf) {
                SDL_SetWindowIcon(win, surf);
                SDL_FreeSurface(surf);
            }
            free(rgba);
            return;
        }
        free(rgba);
    }
}

int main(int argc, char **argv) {
    const char *cli_dir = NULL;
    const char *cli_validate = NULL;
    const char *cli_screenshot = NULL;
    const char *cli_modal = NULL;
    bool        cli_light = false;

    for (int i = 1; i < argc; ++i) {
        if ((strcmp(argv[i], "--validate") == 0) && i + 1 < argc) {
            cli_validate = argv[++i];
        } else if ((strcmp(argv[i], "--dir") == 0) && i + 1 < argc) {
            cli_dir = argv[++i];
        } else if ((strcmp(argv[i], "--screenshot") == 0) && i + 1 < argc) {
            cli_screenshot = argv[++i];
        } else if ((strcmp(argv[i], "--modal") == 0) && i + 1 < argc) {
            cli_modal = argv[++i];
        } else if (strcmp(argv[i], "--light") == 0) {
            cli_light = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("ZuLauncher %s - Multi-Edition Zuma Deluxe ModLoader & Patch Manager\n", ZL_VERSION_STR);
            printf("Usage: %s [--dir <game_dir>] [--validate <game_dir>] [--screenshot <out.png>]\n", argv[0]);
            return 0;
        }
    }

    if (cli_validate && cli_validate[0]) {
        ZlValidationReport r;
        zl_validate_zuma_dir(cli_validate, &r);
        printf("state=%s edition=%s exe=%s missing=%d\n",
               zl_state_label(r.state), r.edition_name, r.exe_name, r.missing_count);
        return (r.state == ZL_STATE_INVALID) ? 1 : 0;
    }

    get_self_exe_dir(g_self_dir, sizeof(g_self_dir));

    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    uint32_t win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (cli_screenshot) win_flags |= SDL_WINDOW_HIDDEN;

    g_win = SDL_CreateWindow("ZuLauncher " ZL_VERSION_STR,
                             SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             860, 620, win_flags);
    if (!g_win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    setup_launcher_icon(g_win);

    g_gl_ctx = SDL_GL_CreateContext(g_win);
    if (!g_gl_ctx) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(g_win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    char fonts_dir[ZL_PATH_MAX];
    find_fonts_dir(fonts_dir, sizeof(fonts_dir));
    zc_font_atlas_init_ft(fonts_dir);

    if (!zc_clay_gles_init_sdl(g_win, g_gl_ctx)) {
        fprintf(stderr, "zc_clay_gles_init_sdl failed\n");
        SDL_GL_DeleteContext(g_gl_ctx);
        SDL_DestroyWindow(g_win);
        SDL_Quit();
        return 1;
    }
    zc_clay_gles_set_sdl_window(g_win);

    char init_dir[ZL_PATH_MAX];
    pick_initial_game_dir(cli_dir, init_dir, sizeof(init_dir));
    zl_ui_init(&g_ui, init_dir);
    g_ui.has_storage_perm = true;
    if (cli_light) g_ui.cfg.theme = 1;
    if (cli_modal) {
        if (strcmp(cli_modal, "zc") == 0) g_ui.modal = ZL_MODAL_ZC_INSTALL;
        else if (strcmp(cli_modal, "mod") == 0) g_ui.modal = ZL_MODAL_MOD_SOURCE;
        else if (strcmp(cli_modal, "about") == 0) g_ui.modal = ZL_MODAL_ABOUT;
    }

    if (cli_screenshot && cli_screenshot[0]) {
        const ZlThemePalette *pal = zl_ui_palette(g_ui.cfg.theme);
        float cr = (float)((pal->workspace_bg >> 24) & 0xFFu) / 255.0f;
        float cg = (float)((pal->workspace_bg >> 16) & 0xFFu) / 255.0f;
        float cb = (float)((pal->workspace_bg >>  8) & 0xFFu) / 255.0f;
        float lw = zc_clay_gles_logical_w();
        float lh = zc_clay_gles_logical_h();
        for (int f = 0; f < 3; ++f) {
            if (zc_clay_gles_begin_frame(cr, cg, cb)) {
                Clay_SetLayoutDimensions((Clay_Dimensions){ lw, lh });
                Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
                Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, 0.016f);
                Clay_BeginLayout();
                zl_ui_build_clay_tree(&g_ui, lw, lh, -1.0f, -1.0f, false, 0.0f);
                Clay_RenderCommandArray cmds = Clay_EndLayout(0.016f);
                zc_clay_gles_render_commands(cmds);
                if (f == 2) {
                    int pw = 0, ph = 0;
                    SDL_GL_GetDrawableSize(g_win, &pw, &ph);
                    if (pw > 0 && ph > 0) {
                        uint8_t *px = (uint8_t *)malloc((size_t)pw * (size_t)ph * 4u);
                        if (px) {
                            glFinish();
                            glReadPixels(0, 0, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, px);
                            save_png_rgba(cli_screenshot, pw, ph, px);
                            free(px);
                        }
                    }
                }
                zc_clay_gles_end_frame();
            }
        }
        zc_clay_gles_shutdown();
        SDL_GL_DeleteContext(g_gl_ctx);
        SDL_DestroyWindow(g_win);
        SDL_Quit();
        return 0;
    }

    bool running = true;
    float mx = 0.0f, my = 0.0f;
    bool mouse_down = false;
    uint32_t last_ticks = SDL_GetTicks();

    while (running) {
        SDL_Event ev;
        int wait_ms = (g_dirty || g_worker_active) ? 16 : 250;
        bool has_ev = (SDL_WaitEventTimeout(&ev, wait_ms) == 1);

        float wheel_dy = 0.0f;
        bool clicked_this_frame = false;

        while (has_ev) {
            switch (ev.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_WINDOWEVENT:
                    if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                        ev.window.event == SDL_WINDOWEVENT_EXPOSED) {
                        zc_clay_gles_set_sdl_window(g_win);
                        g_dirty = 1;
                    }
                    break;
                case SDL_MOUSEMOTION:
                    mx = (float)ev.motion.x;
                    my = (float)ev.motion.y;
                    g_dirty = 1;
                    break;
                case SDL_MOUSEBUTTONDOWN:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        mx = (float)ev.button.x;
                        my = (float)ev.button.y;
                        mouse_down = true;
                        clicked_this_frame = true;
                        g_dirty = 1;
                    }
                    break;
                case SDL_MOUSEBUTTONUP:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        mx = (float)ev.button.x;
                        my = (float)ev.button.y;
                        mouse_down = false;
                        g_dirty = 1;
                    }
                    break;
                case SDL_MOUSEWHEEL: {
                    float dy = (float)ev.wheel.y;
                    wheel_dy += dy;
                    pthread_mutex_lock(&g_ui_mtx);
                    zl_ui_handle_scroll(&g_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(), mx, dy);
                    pthread_mutex_unlock(&g_ui_mtx);
                    g_dirty = 1;
                    break;
                }
                case SDL_DROPFILE:
                    if (ev.drop.file) {
                        pthread_mutex_lock(&g_ui_mtx);
                        if (zl_dir_exists(ev.drop.file)) {
                            ZlValidationReport vr;
                            zl_validate_zuma_dir(ev.drop.file, &vr);
                            if (vr.state != ZL_STATE_INVALID) {
                                zl_ui_set_game_dir(&g_ui, ev.drop.file);
                            } else {
                                zl_ui_begin_mod_source(&g_ui, ev.drop.file);
                            }
                        } else {
                            zl_ui_begin_mod_source(&g_ui, ev.drop.file);
                        }
                        pthread_mutex_unlock(&g_ui_mtx);
                        SDL_free(ev.drop.file);
                        g_dirty = 1;
                    }
                    break;
                default:
                    break;
            }
            has_ev = (SDL_PollEvent(&ev) == 1);
        }

        if (!running) break;

        if (g_dirty || g_worker_active) {
            uint32_t now = SDL_GetTicks();
            float dt = (float)(now - last_ticks) / 1000.0f;
            if (dt <= 0.0f || dt > 0.1f) dt = 0.016f;
            last_ticks = now;

            pthread_mutex_lock(&g_ui_mtx);
            const ZlThemePalette *pal = zl_ui_palette(g_ui.cfg.theme);
            float cr = (float)((pal->workspace_bg >> 24) & 0xFFu) / 255.0f;
            float cg = (float)((pal->workspace_bg >> 16) & 0xFFu) / 255.0f;
            float cb = (float)((pal->workspace_bg >>  8) & 0xFFu) / 255.0f;

            if (zc_clay_gles_begin_frame(cr, cg, cb)) {
                float lw = zc_clay_gles_logical_w();
                float lh = zc_clay_gles_logical_h();
                Clay_SetLayoutDimensions((Clay_Dimensions){ lw, lh });
                Clay_SetPointerState((Clay_Vector2){ mx, my }, clicked_this_frame || mouse_down);
                Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, dt);

                Clay_BeginLayout();
                zl_ui_build_clay_tree(&g_ui, lw, lh, mx, my, clicked_this_frame, wheel_dy);
                Clay_RenderCommandArray cmds = Clay_EndLayout(dt);
                zc_clay_gles_render_commands(cmds);
                zc_clay_gles_end_frame();
            }

            if (!handle_pending_action_unlocked()) {
                running = false;
            }
            g_dirty = 0;
            pthread_mutex_unlock(&g_ui_mtx);
        }
    }

    zc_clay_gles_shutdown();
    SDL_GL_DeleteContext(g_gl_ctx);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
