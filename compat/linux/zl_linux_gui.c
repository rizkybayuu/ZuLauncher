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
#include "zl_mo3_compress.h"
#include "zl_repo_auth.h"
#include "zl_ui_state.h"
#include "zl_updater.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zc_installer.h"
#include "zl_zip.h"

#include <SDL2/SDL.h>
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/gl.h>
#include "../macos/zl_macos_bridge.h"
#else
#include <GLES2/gl2.h>
#endif
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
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
    WORK_LAUNCH_GAME,
    WORK_UPD_LAUNCHER,
    WORK_UPD_ZC,
    WORK_UPD_ALL,
    WORK_DL_ZUPATHER,
    WORK_INSTALL_FEATURED,
    WORK_INSTALL_ZULUXER,
    WORK_COMPRESS_MO3
} ZlLinuxWorkKind;

static ZlUiState       g_ui;
static pthread_mutex_t g_ui_mtx = PTHREAD_MUTEX_INITIALIZER;
static SDL_Window     *g_win = NULL;
static SDL_Window     *g_modal_win = NULL;
static SDL_GLContext   g_gl_ctx = NULL;
static Clay_Context   *g_main_clay_ctx = NULL;
static Clay_Context   *g_modal_clay_ctx = NULL;
static uint8_t        *g_modal_clay_mem = NULL;
static int             g_modal_kind = 0;
static char            g_modal_title[160] = {0};
static int             g_modal_w = 520;
static int             g_modal_h = 280;
static char            g_self_dir[ZL_PATH_MAX] = {0};
static char          **g_orig_argv = NULL;
static volatile int    g_worker_active = 0;
static volatile pid_t  g_game_pid = 0;
static volatile int    g_dirty = 1;
static volatile int    g_main_dirty = 1;
static volatile int    g_modal_dirty = 0;
static int             g_main_warmup_frames = 2;
static int             g_modal_warmup_frames = 0;
static volatile int    g_should_exit = 0;

static pthread_mutex_t g_browse_mtx = PTHREAD_MUTEX_INITIALIZER;
static volatile int    g_browse_open = 0;
static bool            g_browse_done = false;
static bool            g_browse_ok = false;
static ZlPlatformAction g_browse_action = ZL_ACTION_NONE;
static char            g_browse_picked[ZL_PATH_MAX] = {0};

static void dummy_clay_err_handler(Clay_ErrorData err) {
    (void)err;
}

static void zl_clay_dispatch_click(float x, float y, bool still_down) {
    Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
    Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
    Clay_SetPointerState((Clay_Vector2){ x, y }, true);
    Clay_SetPointerState((Clay_Vector2){ x, y }, still_down);
}

static void init_modal_clay_context(int w, int h) {
    if (g_modal_clay_ctx) return;
    uint32_t arena_sz = Clay_MinMemorySize();
    if (arena_sz < 8u * 1024u * 1024u) arena_sz = 8u * 1024u * 1024u;
    g_modal_clay_mem = (uint8_t *)calloc(1, arena_sz);
    if (!g_modal_clay_mem) return;
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(arena_sz, g_modal_clay_mem);
    g_modal_clay_ctx = Clay_Initialize(arena, (Clay_Dimensions){ (float)w, (float)h },
                                       (Clay_ErrorHandler){ dummy_clay_err_handler, NULL });
    Clay_SetMeasureTextFunction(zc_clay_gles_measure_text, NULL);
    if (g_main_clay_ctx) Clay_SetCurrentContext(g_main_clay_ctx);
}

static void destroy_modal_window(void) {
    if (g_modal_win) {
        if (g_main_clay_ctx) Clay_SetCurrentContext(g_main_clay_ctx);
        if (g_win) zc_clay_gles_set_sdl_window(g_win);
        SDL_DestroyWindow(g_modal_win);
        g_modal_win = NULL;
        g_modal_kind = 0;
        g_modal_title[0] = '\0';
        g_modal_dirty = 0;
        g_modal_warmup_frames = 0;
        g_main_dirty = 1;
        g_dirty = 1;
    }
}

static void center_modal_on_parent(SDL_Window *modal, SDL_Window *parent, int mw, int mh) {
    if (!modal || !parent) return;
    int px = 0, py = 0, pw = 780, ph = 756;
    SDL_GetWindowPosition(parent, &px, &py);
    SDL_GetWindowSize(parent, &pw, &ph);
    int mx = px + (pw - mw) / 2;
    int my = py + (ph - mh) / 2;
    if (mx < 0) mx = 0;
    if (my < 0) my = 0;
    SDL_SetWindowPosition(modal, mx, my);
}

static void get_self_exe_dir(char *out, size_t cap) {
    char exe[ZL_PATH_MAX];
    if (zc_get_self_exe_path(exe, sizeof(exe))) {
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

static bool pick_dialog_linux(bool is_folder, const char *title, const char *start_dir, char *out_path, size_t cap);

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
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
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
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    while (used > 0 && (out_buf[used - 1] == '\n' || out_buf[used - 1] == '\r')) {
        out_buf[--used] = '\0';
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 && used > 0;
}

typedef struct {
    ZlPlatformAction action;
    char start_dir[ZL_PATH_MAX];
} BrowseJobArgs;

static void *browse_worker_main(void *arg) {
    BrowseJobArgs *job = (BrowseJobArgs *)arg;
    char picked[ZL_PATH_MAX] = {0};
    bool ok = false;

    if (job->action == ZL_ACTION_PICK_ZUMA_DIR) {
        ok = pick_dialog_linux(true, "Select Zuma Deluxe Game Folder", job->start_dir, picked, sizeof(picked));
    } else if (job->action == ZL_ACTION_PICK_MOD_ARCHIVE) {
        ok = pick_dialog_linux(false, "Select Mod or Patch Archive (.zip/.rar/.7z/.tar*)", job->start_dir, picked, sizeof(picked));
    } else if (job->action == ZL_ACTION_PICK_MOD_DIR) {
        ok = pick_dialog_linux(true, "Select Mod or Patch Folder", job->start_dir, picked, sizeof(picked));
    } else if (job->action == ZL_ACTION_PICK_ZC_LOCAL_FILE) {
#if defined(__APPLE__)
        ok = (zl_macos_pick_file(job->start_dir, "Select ZuCompleluxe Package", picked, sizeof(picked)) == 1);
#else
        if (has_executable_in_path("zenity")) {
            char start[ZL_PATH_MAX];
            snprintf(start, sizeof(start), "%s/", job->start_dir[0] ? job->start_dir : ".");
            const char *av[] = {
                "zenity", "--file-selection", "--title", "Select ZuCompleluxe Package", "--filename", start,
                "--file-filter=ZuCompleluxe Packages | *.apk *.zip *.exe *.AppImage *.tar.gz *.tgz",
                "--file-filter=All Files | *",
                NULL
            };
            ok = run_argv_capture(av, picked, sizeof(picked));
        } else {
            ok = pick_dialog_linux(false, "Select ZuCompleluxe Package", job->start_dir, picked, sizeof(picked));
        }
#endif
    } else if (job->action == ZL_ACTION_PICK_LUXOR_DIR) {
        ok = pick_dialog_linux(true, "Select Luxor Folder (containing data/data.mjz)", job->start_dir, picked, sizeof(picked));
    } else if (job->action == ZL_ACTION_PICK_LUXOR_MJZ) {
#if defined(__APPLE__)
        ok = (zl_macos_pick_file(job->start_dir, "Select Luxor data.mjz File", picked, sizeof(picked)) == 1);
#else
        if (has_executable_in_path("zenity")) {
            char start[ZL_PATH_MAX];
            snprintf(start, sizeof(start), "%s/", job->start_dir[0] ? job->start_dir : ".");
            const char *av[] = {
                "zenity", "--file-selection", "--title", "Select Luxor data.mjz File", "--filename", start,
                "--file-filter=Luxor Archive (data.mjz) | *.mjz *.MJZ",
                "--file-filter=All Files | *",
                NULL
            };
            ok = run_argv_capture(av, picked, sizeof(picked));
        } else {
            ok = pick_dialog_linux(false, "Select Luxor data.mjz File", job->start_dir, picked, sizeof(picked));
        }
#endif
    } else if (job->action == ZL_ACTION_PICK_ZULUXER_LOCAL_FILE) {
#if defined(__APPLE__)
        ok = (zl_macos_pick_file(job->start_dir, "Select ZuLuxer Package", picked, sizeof(picked)) == 1);
#else
        if (has_executable_in_path("zenity")) {
            char start[ZL_PATH_MAX];
            snprintf(start, sizeof(start), "%s/", job->start_dir[0] ? job->start_dir : ".");
            const char *av[] = {
                "zenity", "--file-selection", "--title", "Select ZuLuxer Package", "--filename", start,
                "--file-filter=ZuLuxer Packages | *.AppImage *.appimage *.zip *.exe",
                "--file-filter=All Files | *",
                NULL
            };
            ok = run_argv_capture(av, picked, sizeof(picked));
        } else {
            ok = pick_dialog_linux(false, "Select ZuLuxer Package", job->start_dir, picked, sizeof(picked));
        }
#endif
    }

    pthread_mutex_lock(&g_browse_mtx);
    g_browse_action = job->action;
    g_browse_ok = ok;
    if (ok) snprintf(g_browse_picked, sizeof(g_browse_picked), "%s", picked);
    else g_browse_picked[0] = '\0';
    g_browse_done = true;
    g_browse_open = 0;
    pthread_mutex_unlock(&g_browse_mtx);
    free(job);
    return NULL;
}

static void start_async_browse(ZlPlatformAction action, const char *start_dir) {
    pthread_mutex_lock(&g_browse_mtx);
    if (g_browse_open) {
        pthread_mutex_unlock(&g_browse_mtx);
        return;
    }
    g_browse_open = 1;
    g_browse_done = false;
    g_browse_ok = false;
    g_browse_picked[0] = '\0';
    pthread_mutex_unlock(&g_browse_mtx);

    BrowseJobArgs *job = (BrowseJobArgs *)calloc(1, sizeof(BrowseJobArgs));
    if (!job) {
        g_browse_open = 0;
        return;
    }
    job->action = action;
    snprintf(job->start_dir, sizeof(job->start_dir), "%s", (start_dir && start_dir[0]) ? start_dir : ".");
    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&tid, &attr, browse_worker_main, job) != 0) {
        free(job);
        g_browse_open = 0;
    }
    pthread_attr_destroy(&attr);
}

static bool pick_dialog_linux(bool is_folder, const char *title, const char *start_dir, char *out_path, size_t cap) {
#if defined(__APPLE__)
    if (is_folder) {
        return zl_macos_pick_folder(start_dir, title, out_path, cap) == 1;
    }
    return zl_macos_pick_file(start_dir, title, out_path, cap) == 1;
#else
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
#endif
}

static void linux_log_cb(const char *msg, void *ctx) {
    (void)ctx;
    if (!msg) return;
    pthread_mutex_lock(&g_ui_mtx);
    zl_ui_push_log(&g_ui, msg);
    g_main_dirty = 1;
    g_dirty = 1;
    pthread_mutex_unlock(&g_ui_mtx);
}

static void patcher_log_bridge(const char *msg) {
    linux_log_cb(msg, NULL);
}

/* ---- Dynamic libcurl HTTP Transport (matches ZuCompleluxe/compat/linux/zc_linux_updater.c) ---- */
#define ZL_CURL_GLOBAL_DEFAULT    3L
#define ZL_CURLOPT_WRITEDATA      10001
#define ZL_CURLOPT_URL            10002
#define ZL_CURLOPT_USERAGENT      10018
#define ZL_CURLOPT_HTTPHEADER     10023
#define ZL_CURLOPT_TIMEOUT        13
#define ZL_CURLOPT_NOPROGRESS     43
#define ZL_CURLOPT_FOLLOWLOCATION 52
#define ZL_CURLOPT_MAXREDIRS      68
#define ZL_CURLOPT_CONNECTTIMEOUT 78
#define ZL_CURLOPT_WRITEFUNCTION  20011
#define ZL_CURLINFO_RESPONSE_CODE 0x200002

typedef void ZL_CURL;
struct zl_curl_slist { char *data; struct zl_curl_slist *next; };

static struct {
    bool inited;
    bool ok;
    void *dl;
    int  (*global_init)(long);
    ZL_CURL *(*easy_init)(void);
    int  (*easy_setopt)(ZL_CURL *, int, ...);
    int  (*easy_perform)(ZL_CURL *);
    int  (*easy_getinfo)(ZL_CURL *, int, ...);
    void (*easy_cleanup)(ZL_CURL *);
    struct zl_curl_slist *(*slist_append)(struct zl_curl_slist *, const char *);
    void (*slist_free_all)(struct zl_curl_slist *);
} s_curl;

static pthread_mutex_t s_curl_init_mtx = PTHREAD_MUTEX_INITIALIZER;

static bool ensure_libcurl(void) {
    pthread_mutex_lock(&s_curl_init_mtx);
    if (!s_curl.inited) {
        s_curl.inited = true;
        const char *cands[] = { "libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.so" };
        for (size_t i = 0; i < 3; ++i) {
            void *h = dlopen(cands[i], RTLD_LAZY | RTLD_LOCAL);
            if (!h) continue;
            s_curl.global_init    = dlsym(h, "curl_global_init");
            s_curl.easy_init      = dlsym(h, "curl_easy_init");
            s_curl.easy_setopt    = dlsym(h, "curl_easy_setopt");
            s_curl.easy_perform   = dlsym(h, "curl_easy_perform");
            s_curl.easy_getinfo   = dlsym(h, "curl_easy_getinfo");
            s_curl.easy_cleanup   = dlsym(h, "curl_easy_cleanup");
            s_curl.slist_append   = dlsym(h, "curl_slist_append");
            s_curl.slist_free_all = dlsym(h, "curl_slist_free_all");
            if (s_curl.global_init && s_curl.easy_init && s_curl.easy_setopt &&
                s_curl.easy_perform && s_curl.easy_getinfo && s_curl.easy_cleanup &&
                s_curl.slist_append && s_curl.slist_free_all) {
                s_curl.dl = h;
                s_curl.global_init(ZL_CURL_GLOBAL_DEFAULT);
                s_curl.ok = true;
                break;
            }
            dlclose(h);
        }
    }
    bool avail = s_curl.ok;
    pthread_mutex_unlock(&s_curl_init_mtx);
    return avail;
}

typedef struct {
    char  *buf;
    size_t len;
    size_t cap;
} ZlMemBuf;

static size_t curl_mem_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t n = size * nmemb;
    ZlMemBuf *m = (ZlMemBuf *)userdata;
    if (!m || n == 0) return n;
    if (m->len + n + 1 > m->cap) {
        size_t ncap = m->cap ? m->cap * 2 : 32768;
        while (ncap < m->len + n + 1) ncap *= 2;
        if (ncap > 16u * 1024u * 1024u) return 0;
        char *nb = (char *)realloc(m->buf, ncap);
        if (!nb) return 0;
        m->buf = nb;
        m->cap = ncap;
    }
    memcpy(m->buf + m->len, ptr, n);
    m->len += n;
    m->buf[m->len] = '\0';
    return n;
}

static size_t curl_file_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    return fwrite(ptr, size, nmemb, (FILE *)userdata);
}

static bool linux_curl_exec(
    const char *url,
    const char *auth_hdr,
    const char *accept_hdr,
    long *out_http_code,
    char **out_body,
    size_t *out_len,
    const char *dst_path
) {
    if (out_http_code) *out_http_code = 0;
    if (out_body) *out_body = NULL;
    if (out_len) *out_len = 0;
    if (!url || !url[0]) return false;

    if (ensure_libcurl()) {
        ZL_CURL *c = s_curl.easy_init();
        if (!c) return false;
        struct zl_curl_slist *hdrs = NULL;
        if (accept_hdr && accept_hdr[0]) {
            hdrs = s_curl.slist_append(hdrs, accept_hdr);
        }
        if (auth_hdr && auth_hdr[0]) {
            hdrs = s_curl.slist_append(hdrs, auth_hdr);
        }

        ZlMemBuf mb = { 0 };
        FILE *fp = NULL;
        if (dst_path) {
            fp = fopen(dst_path, "wb");
            if (!fp) {
                if (hdrs) s_curl.slist_free_all(hdrs);
                s_curl.easy_cleanup(c);
                return false;
            }
            s_curl.easy_setopt(c, ZL_CURLOPT_WRITEFUNCTION, curl_file_cb);
            s_curl.easy_setopt(c, ZL_CURLOPT_WRITEDATA, fp);
            s_curl.easy_setopt(c, ZL_CURLOPT_TIMEOUT, 180L);
        } else {
            mb.cap = 16384;
            mb.buf = (char *)calloc(1, mb.cap);
            s_curl.easy_setopt(c, ZL_CURLOPT_WRITEFUNCTION, curl_mem_cb);
            s_curl.easy_setopt(c, ZL_CURLOPT_WRITEDATA, &mb);
            s_curl.easy_setopt(c, ZL_CURLOPT_TIMEOUT, 25L);
        }

        s_curl.easy_setopt(c, ZL_CURLOPT_URL, url);
        s_curl.easy_setopt(c, ZL_CURLOPT_USERAGENT, ZL_APP_NAME "/" ZL_VERSION_NUM);
        s_curl.easy_setopt(c, ZL_CURLOPT_CONNECTTIMEOUT, 15L);
        s_curl.easy_setopt(c, ZL_CURLOPT_FOLLOWLOCATION, 1L);
        s_curl.easy_setopt(c, ZL_CURLOPT_MAXREDIRS, 8L);
        s_curl.easy_setopt(c, ZL_CURLOPT_NOPROGRESS, 1L);
        if (hdrs) s_curl.easy_setopt(c, ZL_CURLOPT_HTTPHEADER, hdrs);

        int rc = s_curl.easy_perform(c);
        long code = 0;
        s_curl.easy_getinfo(c, ZL_CURLINFO_RESPONSE_CODE, &code);
        if (out_http_code) *out_http_code = code;

        if (hdrs) s_curl.slist_free_all(hdrs);
        s_curl.easy_cleanup(c);

        if (fp) {
            fclose(fp);
            if (rc != 0 || code < 200 || code >= 300 || !zl_file_exists(dst_path)) {
                zl_remove_file(dst_path);
                return false;
            }
            return true;
        }
        if (rc != 0) {
            free(mb.buf);
            return false;
        }
        *out_body = mb.buf;
        *out_len = mb.len;
        return true;
    }

    /* CLI curl fallback via stdin -K - (never exposes auth headers in /proc/cmdline) */
    if (dst_path) {
        int pfd[2];
        if (pipe(pfd) != 0) return false;
        pid_t pid = fork();
        if (pid == 0) {
            close(pfd[1]);
            dup2(pfd[0], STDIN_FILENO);
            close(pfd[0]);
            const char *av[] = { "curl", "-4", "--http1.1", "-fsSL", "-K", "-", "-o", dst_path, url, NULL };
            execvp("curl", (char *const *)av);
            _exit(127);
        }
        close(pfd[0]);
        if (accept_hdr && accept_hdr[0]) { dprintf(pfd[1], "header = \"%s\"\n", accept_hdr); }
        if (auth_hdr && auth_hdr[0])     { dprintf(pfd[1], "header = \"%s\"\n", auth_hdr); }
        dprintf(pfd[1], "user-agent = \"" ZL_APP_NAME "/" ZL_VERSION_NUM "\"\n");
        close(pfd[1]);
        int st = 1;
        waitpid(pid, &st, 0);
        if (out_http_code) *out_http_code = (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 200 : 0;
        return WIFEXITED(st) && WEXITSTATUS(st) == 0 && zl_file_exists(dst_path);
    }

    int pfd_in[2], pfd_out[2];
    if (pipe(pfd_in) != 0 || pipe(pfd_out) != 0) return false;
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd_in[1]); close(pfd_out[0]);
        dup2(pfd_in[0], STDIN_FILENO);
        dup2(pfd_out[1], STDOUT_FILENO);
        close(pfd_in[0]); close(pfd_out[1]);
        const char *av[] = { "curl", "-4", "--http1.1", "-sSL", "-w", "\n__ZL_HTTP:%{http_code}__", "-K", "-", url, NULL };
        execvp("curl", (char *const *)av);
        _exit(127);
    }
    close(pfd_in[0]); close(pfd_out[1]);
    if (accept_hdr && accept_hdr[0]) { dprintf(pfd_in[1], "header = \"%s\"\n", accept_hdr); }
    if (auth_hdr && auth_hdr[0])     { dprintf(pfd_in[1], "header = \"%s\"\n", auth_hdr); }
    dprintf(pfd_in[1], "user-agent = \"" ZL_APP_NAME "/" ZL_VERSION_NUM "\"\n");
    close(pfd_in[1]);

    size_t cap = 65536, used = 0;
    char *buf = (char *)malloc(cap);
    for (;;) {
        if (used + 4096 >= cap) {
            if (cap >= 8u * 1024u * 1024u) break;
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        ssize_t r = read(pfd_out[0], buf + used, cap - 1 - used);
        if (r <= 0) break;
        used += (size_t)r;
    }
    close(pfd_out[0]);
    int st = 1;
    waitpid(pid, &st, 0);
    if (!buf) return false;
    buf[used] = '\0';
    char *marker = strstr(buf, "\n__ZL_HTTP:");
    if (marker) {
        if (out_http_code) *out_http_code = atol(marker + 11);
        *marker = '\0';
        used = (size_t)(marker - buf);
    }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        free(buf);
        return false;
    }
    *out_body = buf;
    *out_len = used;
    return true;
}

static bool linux_req_mem(const char *url, const char *auth_hdr, const char *accept_hdr, long *out_http_code, char **out_body, size_t *out_len, void *ctx) {
    (void)ctx;
    return linux_curl_exec(url, auth_hdr, accept_hdr, out_http_code, out_body, out_len, NULL);
}

static bool linux_dl_file(const char *url, const char *auth_hdr, const char *accept_hdr, const char *dst_path, long *out_http_code, void *ctx) {
    (void)ctx;
    return linux_curl_exec(url, auth_hdr, accept_hdr, out_http_code, NULL, NULL, dst_path);
}

static const ZlHttpTransport s_linux_http = {
    .request_mem = linux_req_mem,
    .download_file = linux_dl_file,
    .ctx = NULL
};

static bool linux_http_get(const char *url, char **out_body, size_t *out_len, void *ctx) {
    (void)ctx;
    long code = 0;
    bool ok = linux_curl_exec(url, NULL, "Accept: application/vnd.github+json", &code, out_body, out_len, NULL);
    return ok && code >= 200 && code < 300;
}

static bool linux_http_download(const char *url, const char *dst_path, void *ctx) {
    (void)ctx;
    long code = 0;
    bool ok = linux_curl_exec(url, NULL, NULL, &code, NULL, NULL, dst_path);
    return ok && code >= 200 && code < 300;
}

static void open_url_linux(const char *url) {
    if (!url || !url[0]) return;
#if defined(__APPLE__)
    zl_macos_open_url(url);
    return;
#endif
    pid_t pid = fork();
    if (pid == 0) {
        if (fork() == 0) {
            const char *av[] = { "xdg-open", url, NULL };
            execvp("xdg-open", (char *const *)av);
            _exit(127);
        }
        _exit(0);
    } else if (pid > 0) {
        int st = 0;
        waitpid(pid, &st, 0);
    }
}

static bool linux_run_zc_patcher(const char *pkg_or_exe_path, const char *assets_dir, const char *stage_dir,
                                 const ZlZcInstallOpts *opts, zl_log_fn logger, void *log_ctx) {
    if (opts && opts->is_zuluxer) {
        if (!pkg_or_exe_path || !pkg_or_exe_path[0]) {
            if (logger) logger("[ERROR] ZuLuxer package path is empty.", log_ctx);
            return false;
        }
        char resolved_exec[ZL_PATH_MAX];
        snprintf(resolved_exec, sizeof(resolved_exec), "%s", pkg_or_exe_path);
#if defined(__APPLE__)
        size_t plen = strlen(resolved_exec);
        while (plen > 1 && resolved_exec[plen - 1] == '/') resolved_exec[--plen] = '\0';
        if (plen > 4 && strcasecmp(resolved_exec + plen - 4, ".app") == 0) {
            char inner[ZL_PATH_MAX];
            snprintf(inner, sizeof(inner), "%s/Contents/MacOS/zucompleluxe-patcher", resolved_exec);
            snprintf(resolved_exec, sizeof(resolved_exec), "%s", inner);
        }
#endif
        chmod(resolved_exec, 0755);
        int pfd[2];
        if (pipe(pfd) != 0) return false;
        pid_t pid = fork();
        if (pid == 0) {
            close(pfd[0]);
            dup2(pfd[1], STDOUT_FILENO);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
            setenv("APPIMAGE_EXTRACT_AND_RUN", "1", 1);
            char res_arg[32];
            snprintf(res_arg, sizeof(res_arg), "%dx%d",
                     opts->target_w > 0 ? opts->target_w : 1200,
                     opts->target_h > 0 ? opts->target_h : 675);
            char *av[12];
            int ac = 0;
            av[ac++] = resolved_exec;
            av[ac++] = (char *)"patch";
            av[ac++] = (char *)stage_dir;
            av[ac++] = (char *)"--luxor-dir";
            av[ac++] = (char *)opts->luxor_path;
            if (opts->full_game) {
                av[ac++] = (char *)"--full-game";
            } else {
                av[ac++] = (char *)"--patch-only";
                av[ac++] = (char *)"--res";
                av[ac++] = res_arg;
            }
            av[ac] = NULL;
            execv(resolved_exec, av);
            perror("execv ZuLuxer failed");
            _exit(127);
        }
        close(pfd[1]);
        FILE *fp = fdopen(pfd[0], "r");
        if (fp) {
            char line[512];
            while (fgets(line, sizeof(line), fp)) {
                size_t l = strlen(line);
                while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
                if (l > 0 && logger) logger(line, log_ctx);
            }
            fclose(fp);
        } else {
            close(pfd[0]);
        }
        int st = 1;
        waitpid(pid, &st, 0);
        return WIFEXITED(st) && WEXITSTATUS(st) == 0;
    }

    (void)pkg_or_exe_path;
    (void)logger;
    (void)log_ctx;
    zc_android_patch_opts_t p;
    memset(&p, 0, sizeof(p));
    p.target_dir = stage_dir;
    p.assets_root_dir = assets_dir;
    p.is_lite = opts->is_lite;
    p.full_game_mode = opts->full_game;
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
    bool use_zumatest_log;
    bool suppress_zumatest_log;
    ZlZcInstallOpts zc_opts;
    ZlRepoAuth auth_copy;
    ZlUpdateCheckResult upd_copy;
    ZlZuPatherInfo zp_copy;
    ZlFeaturedEntry feat_entry;
} WorkerArgs;

typedef struct {
    int  kind; /* 1=verify auth, 2=check updates, 3=check zupather, 4=refresh catalog */
    int  prov;
    char game_root[ZL_PATH_MAX];
    char token_input[512];
    ZlRepoAuth auth_copy;
} LinuxAsyncArgs;

static void *async_task_main(void *arg) {
    LinuxAsyncArgs *aa = (LinuxAsyncArgs *)arg;
    if (aa->kind == 1) {
        char st[160] = { 0 }, dt[256] = { 0 };
        bool ok = zl_repo_auth_verify(&aa->auth_copy, aa->prov,
                                      aa->token_input[0] ? aa->token_input : NULL,
                                      &s_linux_http, st, sizeof(st), dt, sizeof(dt));
        pthread_mutex_lock(&g_ui_mtx);
        int p = (aa->prov == ZL_PROV_GITLAB) ? 1 : 0;
        g_ui.repo_busy[p] = false;
        if (ok) {
            g_ui.auth = aa->auth_copy;
            g_ui.repo_token_input[0] = '\0';
            zl_ui_push_log(&g_ui, p == 1 ? "[AUTH] GitLab session verified." : "[AUTH] GitHub session verified.");
        }
        if (st[0]) snprintf(g_ui.repo_status[p], sizeof(g_ui.repo_status[p]), "%s", st);
        if (dt[0]) snprintf(g_ui.repo_detail[p], sizeof(g_ui.repo_detail[p]), "%s", dt);
        g_dirty = 1;
        pthread_mutex_unlock(&g_ui_mtx);
    } else if (aa->kind == 2) {
        ZlUpdateCheckResult res;
        zl_check_all_updates(aa->game_root, &aa->auth_copy, &s_linux_http, &res);
        pthread_mutex_lock(&g_ui_mtx);
        g_ui.updates = res;
        g_ui.updates.checking = false;
        g_ui.zupather = res.zupather;
        g_ui.zupather.checking = false;
        if (g_ui.updates.launcher.update_available) {
            char umsg[256];
            snprintf(umsg, sizeof(umsg), "[UPDATE] ZuLauncher %s is available! Open Help -> Check for Updates...",
                     g_ui.updates.launcher.tag);
            zl_ui_push_log(&g_ui, umsg);
        } else if ((g_ui.updates.installed_zc_valid && g_ui.updates.compleluxe.update_available) ||
                   (g_ui.updates.zupather.installed_locally && g_ui.updates.zupather.release.update_available)) {
            zl_ui_push_log(&g_ui, "[UPDATE] Ecosystem package/tool update available! Open Help -> Check for Updates...");
        }
        g_dirty = 1;
        pthread_mutex_unlock(&g_ui_mtx);
    } else if (aa->kind == 3) {
        ZlZuPatherInfo zp;
        zl_check_zupather(aa->game_root, &aa->auth_copy, &s_linux_http, &zp);
        pthread_mutex_lock(&g_ui_mtx);
        g_ui.zupather = zp;
        g_ui.zupather.checking = false;
        g_dirty = 1;
        pthread_mutex_unlock(&g_ui_mtx);
    } else if (aa->kind == 4) {
        ZlFeaturedCatalog cat;
        zl_featured_fetch_online(aa->game_root, &s_linux_http, &cat);
        pthread_mutex_lock(&g_ui_mtx);
        cat.checking = false;
        g_ui.featured = cat;
        zl_featured_refresh_installed(g_ui.game_root, &g_ui.catalog, &g_ui.featured);
        g_modal_dirty = 1;
        g_dirty = 1;
        pthread_mutex_unlock(&g_ui_mtx);
    }
    free(aa);
    return NULL;
}

static void spawn_linux_async(int kind, int prov) {
    LinuxAsyncArgs *aa = (LinuxAsyncArgs *)calloc(1, sizeof(LinuxAsyncArgs));
    if (!aa) return;
    aa->kind = kind;
    aa->prov = prov;
    snprintf(aa->game_root, sizeof(aa->game_root), "%s", g_ui.game_root);
    snprintf(aa->token_input, sizeof(aa->token_input), "%s", g_ui.repo_token_input);
    aa->auth_copy = g_ui.auth;
    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&tid, &attr, async_task_main, aa) != 0) free(aa);
    pthread_attr_destroy(&attr);
}

static void *worker_thread_main(void *arg) {
    WorkerArgs *wa = (WorkerArgs *)arg;
    bool ok = false;
    bool exit_relaunch = false;

    if (wa->kind == WORK_SETUP_SEPARATE) {
        ok = zl_migrate_root_to_extras(wa->game_root, NULL, NULL, linux_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZC) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = linux_http_get;
        hooks.http_download = linux_http_download;
        hooks.run_patcher = linux_run_zc_patcher;
        hooks.http = &s_linux_http;
        hooks.auth = &wa->auth_copy;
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
                zl_prune_patch_non_engine_files(wa->game_root, patch_dir, linux_log_cb, NULL);
                zl_sanitize_patch_resources_extra(wa->game_root, patch_dir);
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
                if (wa->suppress_zumatest_log) {
                    setenv("ZL_NO_ZUMATEST_LOG", "1", 1);
                } else {
                    unsetenv("ZL_NO_ZUMATEST_LOG");
                }
                char pver[64] = { 0 };
                if (patch_dir[0]) {
                    char mp[ZL_PATH_MAX];
                    snprintf(mp, sizeof(mp), "%s/.zl_zc_meta.ini", patch_dir);
                    FILE *mfp = fopen(mp, "r");
                    if (mfp) {
                        char ml[160];
                        while (fgets(ml, sizeof(ml), mfp)) {
                            if (strncmp(ml, "tag=", 4) == 0) {
                                size_t ll = strlen(ml + 4);
                                while (ll > 0 && (ml[4 + ll - 1] == '\n' || ml[4 + ll - 1] == '\r')) ml[4 + --ll] = '\0';
                                snprintf(pver, sizeof(pver), "%s", ml + 4);
                                break;
                            }
                        }
                        fclose(mfp);
                    }
                }
                if (pver[0]) setenv("ZL_PATCH_VER", pver, 1);
                else unsetenv("ZL_PATCH_VER");
                {
                    char zlx_found[ZL_PATH_MAX];
                    bool is_zlx = (patch_dir[0] && zl_resolve_ci_file(patch_dir, "modules/zumaluxorport.dll", zlx_found, sizeof(zlx_found))) ||
                                  (mod_dir[0] && zl_resolve_ci_file(mod_dir, "modules/zumaluxorport.dll", zlx_found, sizeof(zlx_found)));
                    if (is_zlx) setenv("ZL_IS_ZULUXER", "1", 1);
                    else unsetenv("ZL_IS_ZULUXER");
                }
                const char *av[18];
                int ai = 0;
                av[ai++] = runner_bin;
                if (mod_dir[0])   { av[ai++] = "--mod-dir";      av[ai++] = mod_dir; }
                if (patch_dir[0]) { av[ai++] = "--patch-dir";    av[ai++] = patch_dir; }
                av[ai++] = "--userdata-dir"; av[ai++] = userdata_dir;
                av[ai++] = "--aot-dir";      av[ai++] = aot_dir;
                if (wa->suppress_zumatest_log) av[ai++] = "--no-zumatest-log";
                av[ai++] = wa->game_root;
                av[ai] = NULL;
                execv(runner_bin, (char *const *)av);
                _exit(127);
            } else if (pid > 0) {
                g_game_pid = pid;
                pthread_mutex_lock(&g_ui_mtx);
                g_ui.game_running = true;
                pthread_mutex_unlock(&g_ui_mtx);
                g_main_dirty = 1;
                g_dirty = 1;
                int st = 0;
                waitpid(pid, &st, 0);
                g_game_pid = 0;
                pthread_mutex_lock(&g_ui_mtx);
                g_ui.game_running = false;
                pthread_mutex_unlock(&g_ui_mtx);
                g_main_dirty = 1;
                g_dirty = 1;
                ok = true;
            }
        }
    } else if (wa->kind == WORK_UPD_LAUNCHER) {
#if defined(__APPLE__)
        char app_path[ZL_PATH_MAX] = {0};
        if (!zl_macos_get_app_bundle_path(app_path, sizeof(app_path))) {
            linux_log_cb("[ERROR] Self-update requires running from ZuLauncher.app.", NULL);
        } else {
            ok = zl_apply_launcher_self_update(&wa->upd_copy.launcher, &wa->auth_copy, &s_linux_http, app_path,
                                               linux_log_cb, NULL, &exit_relaunch);
        }
#else
        const char *appimg = getenv("APPIMAGE");
        if (!appimg || !appimg[0]) {
            linux_log_cb("[ERROR] Self-update requires running ZuLauncher.AppImage.", NULL);
        } else {
            ok = zl_apply_launcher_self_update(&wa->upd_copy.launcher, &wa->auth_copy, &s_linux_http, appimg,
                                               linux_log_cb, NULL, &exit_relaunch);
        }
#endif
    } else if (wa->kind == WORK_UPD_ZC) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = linux_http_get;
        hooks.http_download = linux_http_download;
        hooks.run_patcher = linux_run_zc_patcher;
        hooks.http = &s_linux_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_apply_zucompleluxe_update(wa->game_root, &wa->upd_copy, &wa->auth_copy, &hooks, linux_log_cb, NULL);
    } else if (wa->kind == WORK_UPD_ALL) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = linux_http_get;
        hooks.http_download = linux_http_download;
        hooks.run_patcher = linux_run_zc_patcher;
        hooks.http = &s_linux_http;
        hooks.auth = &wa->auth_copy;
        bool zc_ok = zl_apply_zucompleluxe_update(wa->game_root, &wa->upd_copy, &wa->auth_copy, &hooks, linux_log_cb, NULL);
#if defined(__APPLE__)
        char app_path[ZL_PATH_MAX] = {0};
        bool zl_ok = zl_macos_get_app_bundle_path(app_path, sizeof(app_path))
            ? zl_apply_launcher_self_update(&wa->upd_copy.launcher, &wa->auth_copy, &s_linux_http, app_path, linux_log_cb, NULL, &exit_relaunch)
            : false;
#else
        const char *appimg = getenv("APPIMAGE");
        bool zl_ok = (appimg && appimg[0])
            ? zl_apply_launcher_self_update(&wa->upd_copy.launcher, &wa->auth_copy, &s_linux_http, appimg, linux_log_cb, NULL, &exit_relaunch)
            : false;
#endif
        ok = zc_ok && zl_ok;
    } else if (wa->kind == WORK_DL_ZUPATHER) {
        ok = zl_download_zupather(wa->game_root, &wa->zp_copy, &wa->auth_copy, &s_linux_http, linux_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_FEATURED) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = linux_http_get;
        hooks.http_download = linux_http_download;
        hooks.run_patcher = linux_run_zc_patcher;
        hooks.http = &s_linux_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_featured_install_entry(wa->game_root, &wa->feat_entry, &wa->auth_copy, &s_linux_http, &hooks, linux_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZULUXER) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = linux_http_get;
        hooks.http_download = linux_http_download;
        hooks.run_patcher = linux_run_zc_patcher;
        hooks.http = &s_linux_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_install_zuluxer(wa->game_root, &wa->zc_opts, &hooks, linux_log_cb, NULL);
    } else if (wa->kind == WORK_COMPRESS_MO3) {
        char mod_dir[ZL_PATH_MAX], mo3_p[ZL_PATH_MAX];
        snprintf(mod_dir, sizeof(mod_dir), "%s/%s/%s", wa->game_root, ZL_MODS_REL, wa->selected_mod);
        if (!zl_resolve_ci_file(mod_dir, "music/zuma.mo3", mo3_p, sizeof(mo3_p))) {
            linux_log_cb("[INFO] No music/zuma.mo3 found in this mod.", NULL);
            ok = false;
        } else {
            ZlMo3CompressStats cs;
            ok = zl_mo3_compress_file_in_place(mo3_p, &cs, linux_log_cb, NULL);
            if (ok && cs.already_compressed) {
                linux_log_cb("[INFO] music/zuma.mo3 is already compressed.", NULL);
            } else if (ok && cs.samples_compressed == 0) {
                linux_log_cb("[INFO] music/zuma.mo3 could not be reduced further.", NULL);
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
    } else if (wa->kind == WORK_UPD_LAUNCHER || wa->kind == WORK_UPD_ALL) {
        if (exit_relaunch) g_should_exit = 1;
        else zl_ui_push_log(&g_ui, ok ? "[DONE] Update applied." : "[FAIL] Self-update failed.");
    } else if (wa->kind == WORK_UPD_ZC) {
        zl_ui_push_log(&g_ui, ok ? "[DONE] ZuCompleluxe updated!" : "[FAIL] ZuCompleluxe update failed.");
    } else if (wa->kind == WORK_DL_ZUPATHER) {
        if (ok) g_ui.zupather = wa->zp_copy;
        zl_ui_push_log(&g_ui, ok ? "[DONE] ZuPather installed into extras/tools/ZuPather/." : "[FAIL] ZuPather download failed.");
    } else if (wa->kind == WORK_INSTALL_FEATURED) {
        zl_ui_push_log(&g_ui, ok ? "[DONE] Partnered package installed into extras/." : "[FAIL] Partnered package install failed.");
    } else if (wa->kind == WORK_INSTALL_ZULUXER) {
        zl_ui_push_log(&g_ui, ok ? "[DONE] ZuLuxer installed into extras/!" : "[FAIL] ZuLuxer install failed.");
    } else if (wa->kind == WORK_COMPRESS_MO3) {
        zl_ui_push_log(&g_ui, ok ? "[DONE] Music compression finished." : "[INFO] Music compression skipped.");
    }
    g_worker_active = 0;
    g_main_dirty = 1;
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
    snprintf(wa->selected_mod, sizeof(wa->selected_mod), "%s",
             (kind == WORK_COMPRESS_MO3 && g_ui.compress_mod_name[0]) ? g_ui.compress_mod_name : g_ui.cfg.selected_mod);
    snprintf(wa->selected_patch, sizeof(wa->selected_patch), "%s", g_ui.cfg.selected_patch);
    wa->share_userdata = g_ui.cfg.share_vanilla_userdata;
    wa->use_zumatest_log = g_ui.cfg.use_zumatest_log;
    wa->suppress_zumatest_log = (g_ui.report.has_zumatest_log && !g_ui.cfg.use_zumatest_log);
    wa->zc_opts = (kind == WORK_INSTALL_ZULUXER) ? g_ui.zlx_opts : g_ui.zc_opts;
    wa->auth_copy = g_ui.auth;
    wa->upd_copy = g_ui.updates;
    wa->zp_copy = g_ui.zupather;
    if (g_ui.selected_featured_idx >= 0 && g_ui.selected_featured_idx < g_ui.featured.count) {
        wa->feat_entry = g_ui.featured.items[g_ui.selected_featured_idx];
    }

    g_ui.busy = true;
    snprintf(g_ui.busy_title, sizeof(g_ui.busy_title), "%s", title);
    g_ui.modal = ZL_MODAL_NONE;
    g_main_dirty = 1;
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

static int detect_system_dark_hint(void) {
#if defined(__APPLE__)
    return zl_macos_is_dark_mode() ? 1 : 0;
#else
    const char *gtk = getenv("GTK_THEME");
    if (gtk && strcasestr(gtk, "dark") != NULL) return 1;
    if (gtk && strcasestr(gtk, "light") != NULL) return 0;
    FILE *pp = popen("gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null", "r");
    if (pp) {
        char out[128] = {0};
        if (fgets(out, sizeof(out), pp) != NULL) {
            pclose(pp);
            if (strstr(out, "prefer-dark") != NULL) return 1;
            if (strstr(out, "prefer-light") != NULL) return 0;
        } else {
            pclose(pp);
        }
    }
    const char *home = getenv("HOME");
    if (home && home[0]) {
        char kde[ZL_PATH_MAX];
        snprintf(kde, sizeof(kde), "%s/.config/kdeglobals", home);
        FILE *fp = fopen(kde, "r");
        if (fp) {
            char line[256];
            while (fgets(line, sizeof(line), fp)) {
                if (strncasecmp(line, "ColorScheme=", 12) == 0) {
                    int is_d = (strcasestr(line + 12, "dark") != NULL) ? 1 : 0;
                    fclose(fp);
                    return is_d;
                }
            }
            fclose(fp);
        }
    }
    return 1;
#endif
}

static bool handle_pending_action_unlocked(void) {
    ZlPlatformAction act = g_ui.pending_action;
    g_ui.pending_action = ZL_ACTION_NONE;
    if (act == ZL_ACTION_NONE) return true;

    switch (act) {
        case ZL_ACTION_PICK_ZUMA_DIR:
        case ZL_ACTION_PICK_MOD_ARCHIVE:
        case ZL_ACTION_PICK_MOD_DIR:
        case ZL_ACTION_PICK_ZC_LOCAL_FILE:
        case ZL_ACTION_PICK_LUXOR_DIR:
        case ZL_ACTION_PICK_LUXOR_MJZ:
        case ZL_ACTION_PICK_ZULUXER_LOCAL_FILE:
            start_async_browse(act, g_ui.game_root);
            break;
        case ZL_ACTION_SETUP_SEPARATE:
            start_worker(WORK_SETUP_SEPARATE, "Separating into extras/...");
            break;
        case ZL_ACTION_RUN_ZC_INSTALL:
            start_worker(WORK_INSTALL_ZC, "Installing ZuCompleluxe...");
            break;
        case ZL_ACTION_RUN_ZULUXER_INSTALL:
            start_worker(WORK_INSTALL_ZULUXER, "Installing ZuLuxer...");
            break;
        case ZL_ACTION_COMPRESS_MOD_MO3:
            start_worker(WORK_COMPRESS_MO3, "Compressing music (.mo3)...");
            break;
        case ZL_ACTION_LAUNCH_GAME:
            if (g_ui.cfg.minimize_on_launch && g_win) {
                SDL_MinimizeWindow(g_win);
            }
            start_worker(WORK_LAUNCH_GAME, "Running Zuma Deluxe...");
            break;
        case ZL_ACTION_QUIT_GAME: {
            pid_t p = g_game_pid;
            if (p > 0) {
                kill(p, SIGTERM);
                zl_ui_push_log(&g_ui, "[LAUNCH] Stopping Zuma Deluxe...");
            }
            break;
        }
        case ZL_ACTION_TOGGLE_THEME:
            if (g_ui.cfg.theme == ZL_THEME_SYSTEM) {
                zl_ui_set_system_dark(&g_ui, detect_system_dark_hint() != 0);
            }
            g_main_dirty = 1;
            g_modal_dirty = 1;
            g_dirty = 1;
            break;
        case ZL_ACTION_VERIFY_REPO_AUTH:
            spawn_linux_async(1, g_ui.pending_prov);
            break;
        case ZL_ACTION_DISCONNECT_REPO:
            zl_repo_auth_disconnect(&g_ui.auth, g_ui.pending_prov);
            g_ui.repo_token_input[0] = '\0';
            snprintf(g_ui.repo_status[g_ui.pending_prov], 160, "Not Connected");
            snprintf(g_ui.repo_detail[g_ui.pending_prov], 256, "Disconnected. Enter a Personal Access Token to reconnect.");
            break;
        case ZL_ACTION_PASTE_TOKEN: {
            char *clip = SDL_GetClipboardText();
            if (clip) {
                zl_ui_paste_token(&g_ui, clip);
                SDL_free(clip);
            }
            break;
        }
        case ZL_ACTION_CHECK_UPDATES:
            spawn_linux_async(2, 0);
            break;
        case ZL_ACTION_APPLY_LAUNCHER_UPDATE:
            start_worker(WORK_UPD_LAUNCHER, "Updating ZuLauncher...");
            break;
        case ZL_ACTION_APPLY_ZC_UPDATE:
            start_worker(WORK_UPD_ZC, "Updating ZuCompleluxe...");
            break;
        case ZL_ACTION_APPLY_ALL_UPDATES:
            start_worker(WORK_UPD_ALL, "Updating ZuCompleluxe & ZuLauncher...");
            break;
        case ZL_ACTION_CHECK_ZUPATHER:
            spawn_linux_async(3, 0);
            break;
        case ZL_ACTION_DOWNLOAD_ZUPATHER:
            start_worker(WORK_DL_ZUPATHER, "Downloading ZuPather...");
            break;
        case ZL_ACTION_REFRESH_CATALOG:
            spawn_linux_async(4, 0);
            break;
        case ZL_ACTION_INSTALL_FEATURED:
            start_worker(WORK_INSTALL_FEATURED, "Installing partnered package...");
            break;
        case ZL_ACTION_LAUNCH_ZUPATHER:
            if (g_ui.zupather.installed_bin_path[0]) {
                pid_t pid = fork();
                if (pid == 0) {
                    if (fork() == 0) {
                        if (g_ui.game_root[0]) {
                            setenv("ZULAUNCHER_ROOT", g_ui.game_root, 1);
                        }
                        setenv("ZULAUNCHER_MOD", g_ui.cfg.selected_mod, 1);
                        setenv("ZULAUNCHER_PATCH", g_ui.cfg.selected_patch, 1);
                        const char *av[] = { g_ui.zupather.installed_bin_path, g_ui.game_root[0] ? g_ui.game_root : NULL, NULL };
                        execv(g_ui.zupather.installed_bin_path, (char *const *)av);
                        _exit(127);
                    }
                    _exit(0);
                } else if (pid > 0) {
                    int st = 0;
                    waitpid(pid, &st, 0);
                }
            }
            break;
        case ZL_ACTION_COPY_LOG: {
            char *buf = (char *)malloc(65536);
            if (buf) {
                zl_ui_format_all_logs(&g_ui, buf, 65536);
                SDL_SetClipboardText(buf);
                free(buf);
            }
            break;
        }
        case ZL_ACTION_OPEN_URL:
            open_url_linux(g_ui.pending_url);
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
    snprintf(out, cap, "%s/../Resources/fonts", g_self_dir);
    if (zl_dir_exists(out)) return;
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
#if defined(__APPLE__)
    char app_path[ZL_PATH_MAX] = {0};
    if (zl_macos_get_app_bundle_path(app_path, sizeof(app_path))) {
        char parent[ZL_PATH_MAX];
        zl_path_dirname(app_path, parent, sizeof(parent));
        if (parent[0]) {
            snprintf(out, cap, "%s", parent);
            return;
        }
    }
#endif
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
    char cands[6][ZL_PATH_MAX];
    int n = 0;
    snprintf(cands[n++], ZL_PATH_MAX, "%s/../Resources/zulauncher.png", g_self_dir);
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
            zc_clay_gles_set_app_icon_rgba(rgba, w, h);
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

    g_orig_argv = argv;
#if defined(__APPLE__)
    {
        char app_path[ZL_PATH_MAX] = {0};
        if (zl_macos_get_app_bundle_path(app_path, sizeof(app_path))) {
            zl_updater_cleanup_self_residuals(app_path);
        }
    }
#else
    zl_updater_cleanup_self_residuals(getenv("APPIMAGE"));
#endif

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

#if defined(__APPLE__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    uint32_t win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (cli_screenshot) win_flags |= SDL_WINDOW_HIDDEN;

    g_win = SDL_CreateWindow("ZuLauncher " ZL_VERSION_STR,
                             SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             780, 756, win_flags);
    if (!g_win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(g_win, 640, 628);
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
    g_main_clay_ctx = Clay_GetCurrentContext();
    init_modal_clay_context(540, 360);

    char init_dir[ZL_PATH_MAX];
    pick_initial_game_dir(cli_dir, init_dir, sizeof(init_dir));
    zl_ui_init(&g_ui, init_dir);
    zl_ui_set_system_dark(&g_ui, detect_system_dark_hint() != 0);
    g_ui.has_storage_perm = true;
    if (cli_light) g_ui.cfg.theme = 1;
    if (cli_modal) {
        if (strcmp(cli_modal, "zc") == 0) g_ui.modal = ZL_MODAL_ZC_INSTALL;
        else if (strcmp(cli_modal, "mod") == 0) g_ui.modal = ZL_MODAL_MOD_SOURCE;
        else if (strcmp(cli_modal, "github") == 0) zl_ui_open_auth_modal(&g_ui, ZL_PROV_GITHUB, ZL_MODAL_NONE);
        else if (strcmp(cli_modal, "gitlab") == 0) zl_ui_open_auth_modal(&g_ui, ZL_PROV_GITLAB, ZL_MODAL_NONE);
        else if (strcmp(cli_modal, "updates") == 0) {
            g_ui.modal = ZL_MODAL_UPDATES;
            g_ui.updates.checked = true;
            g_ui.updates.launcher.has_release = false;
            snprintf(g_ui.updates.launcher.err, sizeof(g_ui.updates.launcher.err), "Click Check Again to query GitHub & GitLab.");
        } else if (strcmp(cli_modal, "zupather") == 0) {
            zl_refresh_local_zupather(g_ui.game_root, &g_ui.zupather);
            g_ui.modal = ZL_MODAL_ZUPATHER;
        } else if (strcmp(cli_modal, "prefs") == 0) g_ui.modal = ZL_MODAL_PREFERENCES;
        else if (strcmp(cli_modal, "shortcuts") == 0) g_ui.modal = ZL_MODAL_SHORTCUTS;
        else if (strcmp(cli_modal, "about") == 0) g_ui.modal = ZL_MODAL_ABOUT;
        else if (strcmp(cli_modal, "delconfirm") == 0) {
            g_ui.del_confirm_kind = 0;
            snprintf(g_ui.del_confirm_name, sizeof(g_ui.del_confirm_name), "Zuma Compleluxe");
            g_ui.modal = ZL_MODAL_DELETE_CONFIRM;
        }
    }

    if (cli_screenshot && cli_screenshot[0]) {
        const ZlThemePalette *pal = zl_ui_palette_for(&g_ui);
        int sw = 780, sh = 756;
        bool shot_modal = zl_ui_get_modal_spec(&g_ui, NULL, NULL, 0, &sw, &sh);
        uint32_t bg_hex = shot_modal ? pal->bar_bg : pal->workspace_bg;
        float cr = (float)((bg_hex >> 24) & 0xFFu) / 255.0f;
        float cg = (float)((bg_hex >> 16) & 0xFFu) / 255.0f;
        float cb = (float)((bg_hex >>  8) & 0xFFu) / 255.0f;
        if (shot_modal && g_modal_clay_ctx) {
            Clay_SetCurrentContext(g_modal_clay_ctx);
            sh = zl_ui_measure_modal_height(&g_ui, sw, 680);
            SDL_SetWindowMinimumSize(g_win, sw, sh);
            SDL_SetWindowSize(g_win, sw, sh);
            int dw = sw, dh = sh;
            SDL_GL_GetDrawableSize(g_win, &dw, &dh);
            float dens = (sw > 0 && dw > 0) ? ((float)dw / (float)sw) : 1.0f;
            zc_clay_gles_resize(dw, dh, dens);
        }
        for (int f = 0; f < 4; ++f) {
            if (zc_clay_gles_begin_frame(cr, cg, cb)) {
                float lw = zc_clay_gles_logical_w();
                float lh = zc_clay_gles_logical_h();
                Clay_SetLayoutDimensions((Clay_Dimensions){ lw, lh });
                Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
                Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, 0.016f);
                Clay_BeginLayout();
                if (shot_modal) {
                    zl_ui_build_modal_clay_tree(&g_ui, lw, lh, -1.0f, -1.0f, false, 0.0f);
                } else {
                    zl_ui_build_clay_tree(&g_ui, lw, lh, -1.0f, -1.0f, false, 0.0f);
                }
                Clay_RenderCommandArray cmds = Clay_EndLayout(0.016f);
                if (!shot_modal) {
                    zl_ui_sync_scroll_metrics(&g_ui);
                }
                zc_clay_gles_render_commands(cmds);
                if (f == 3) {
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
    SDL_StartTextInput();
    if (g_ui.cfg.auto_update_mode > 0) {
        g_ui.updates.checking = true;
        spawn_linux_async(2, 0);
    }
    float main_mx = -1.0f, main_my = -1.0f;
    float modal_mx = -1.0f, modal_my = -1.0f;
    bool mouse_down = false;
    uint32_t last_ticks = SDL_GetTicks();

    while (running) {
        if (g_should_exit) {
#if defined(__APPLE__)
            char app_path[ZL_PATH_MAX] = {0};
            if (zl_macos_get_app_bundle_path(app_path, sizeof(app_path))) {
                if (fork() == 0) {
                    const char *av[] = { "/usr/bin/open", "-n", app_path, NULL };
                    execv("/usr/bin/open", (char *const *)av);
                    _exit(127);
                }
            }
#else
            const char *appimg = getenv("APPIMAGE");
            if (appimg && appimg[0] && g_orig_argv) {
                execv(appimg, g_orig_argv);
            }
#endif
            running = false;
            break;
        }
        Uint32 main_id = SDL_GetWindowID(g_win);
        Uint32 modal_id = g_modal_win ? SDL_GetWindowID(g_modal_win) : 0;

        SDL_Event ev;
        int wait_ms = (g_dirty || g_main_dirty || g_modal_dirty ||
                       g_main_warmup_frames > 0 || g_modal_warmup_frames > 0 ||
                       g_worker_active || g_browse_open || g_ui.copy_log_ticks > 0) ? 16 : 250;
        bool has_ev = (SDL_WaitEventTimeout(&ev, wait_ms) == 1);

        float wheel_dy = 0.0f;
        bool clicked_main = false;
        bool clicked_modal = false;

        while (has_ev) {
            switch (ev.type) {
                case SDL_QUIT:
                    if (!g_modal_win) running = false;
                    break;
                case SDL_WINDOWEVENT:
                    if (ev.window.event == SDL_WINDOWEVENT_CLOSE) {
                        if (g_modal_win && ev.window.windowID == modal_id) {
                            pthread_mutex_lock(&g_ui_mtx);
                            zl_ui_close_modal(&g_ui);
                            pthread_mutex_unlock(&g_ui_mtx);
                            g_modal_dirty = 1;
                            g_main_dirty = 1;
                            g_dirty = 1;
                        } else if (ev.window.windowID == main_id) {
                            if (g_modal_win) SDL_RaiseWindow(g_modal_win);
                            else running = false;
                        }
                    } else if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                               ev.window.event == SDL_WINDOWEVENT_EXPOSED ||
                               ev.window.event == SDL_WINDOWEVENT_SHOWN) {
                        if (g_modal_win && ev.window.windowID == modal_id) {
                            g_modal_dirty = 1;
                            if (g_modal_warmup_frames < 1) g_modal_warmup_frames = 1;
                        } else {
                            g_main_dirty = 1;
                            if (g_main_warmup_frames < 1) g_main_warmup_frames = 1;
                        }
                        g_dirty = 1;
                    } else if (ev.window.event == SDL_WINDOWEVENT_LEAVE) {
                        if (g_modal_win && ev.window.windowID == modal_id) {
                            modal_mx = -1.0f; modal_my = -1.0f; g_modal_dirty = 1;
                        } else if (ev.window.windowID == main_id) {
                            main_mx = -1.0f; main_my = -1.0f; g_main_dirty = 1;
                        }
                        g_dirty = 1;
                    } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                        mouse_down = false;
                        pthread_mutex_lock(&g_ui_mtx);
                        zl_ui_handle_pointer_up(&g_ui);
                        pthread_mutex_unlock(&g_ui_mtx);
                    }
                    break;
                case SDL_MOUSEMOTION:
                    if (g_modal_win && ev.motion.windowID == modal_id) {
                        modal_mx = (float)ev.motion.x;
                        modal_my = (float)ev.motion.y;
                        g_modal_dirty = 1;
                        g_dirty = 1;
                    } else if (!g_modal_win && ev.motion.windowID == main_id) {
                        main_mx = (float)ev.motion.x;
                        main_my = (float)ev.motion.y;
                        if (mouse_down) {
                            pthread_mutex_lock(&g_ui_mtx);
                            Clay_SetCurrentContext(g_main_clay_ctx);
                            zl_ui_handle_pointer_move(&g_ui, main_mx, main_my);
                            pthread_mutex_unlock(&g_ui_mtx);
                        }
                        g_main_dirty = 1;
                        g_dirty = 1;
                    }
                    break;
                case SDL_MOUSEBUTTONDOWN:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        if (g_modal_win && ev.button.windowID == modal_id) {
                            modal_mx = (float)ev.button.x;
                            modal_my = (float)ev.button.y;
                            mouse_down = true;
                            clicked_modal = true;
                            g_modal_dirty = 1;
                            g_dirty = 1;
                        } else if (!g_modal_win && ev.button.windowID == main_id) {
                            main_mx = (float)ev.button.x;
                            main_my = (float)ev.button.y;
                            mouse_down = true;
                            bool consumed = false;
                            pthread_mutex_lock(&g_ui_mtx);
                            Clay_SetCurrentContext(g_main_clay_ctx);
                            consumed = zl_ui_handle_pointer_down(&g_ui, main_mx, main_my);
                            pthread_mutex_unlock(&g_ui_mtx);
                            clicked_main = !consumed;
                            g_main_dirty = 1;
                            g_dirty = 1;
                        } else if (g_modal_win && ev.button.windowID == main_id) {
                            SDL_RaiseWindow(g_modal_win);
                        }
                    } else if (ev.button.button == SDL_BUTTON_RIGHT && !g_modal_win && ev.button.windowID == main_id) {
                        main_mx = (float)ev.button.x;
                        main_my = (float)ev.button.y;
                        pthread_mutex_lock(&g_ui_mtx);
                        Clay_SetCurrentContext(g_main_clay_ctx);
                        zl_ui_handle_right_click(&g_ui, main_mx, main_my);
                        pthread_mutex_unlock(&g_ui_mtx);
                        g_main_dirty = 1;
                        g_dirty = 1;
                    }
                    break;
                case SDL_MOUSEBUTTONUP:
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        if (g_modal_win && ev.button.windowID == modal_id) {
                            modal_mx = (float)ev.button.x;
                            modal_my = (float)ev.button.y;
                            g_modal_dirty = 1;
                        } else if (ev.button.windowID == main_id) {
                            main_mx = (float)ev.button.x;
                            main_my = (float)ev.button.y;
                            g_main_dirty = 1;
                        }
                        pthread_mutex_lock(&g_ui_mtx);
                        zl_ui_handle_pointer_up(&g_ui);
                        pthread_mutex_unlock(&g_ui_mtx);
                        mouse_down = false;
                        g_dirty = 1;
                    }
                    break;
                case SDL_TEXTINPUT:
                    pthread_mutex_lock(&g_ui_mtx);
                    zl_ui_on_text_input(&g_ui, ev.text.text);
                    pthread_mutex_unlock(&g_ui_mtx);
                    g_modal_dirty = 1;
                    g_main_dirty = 1;
                    g_dirty = 1;
                    break;
                case SDL_KEYDOWN: {
                    bool ctrl = (ev.key.keysym.mod & KMOD_CTRL) != 0;
                    SDL_Keycode sym = ev.key.keysym.sym;
                    int kc = 0;
                    if (sym == SDLK_BACKSPACE) kc = 8;
                    else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) kc = 13;
                    else if (sym == SDLK_ESCAPE) kc = 27;
                    else if (sym == SDLK_LEFT) kc = ZL_KEY_LEFT;
                    else if (sym == SDLK_RIGHT) kc = ZL_KEY_RIGHT;
                    else if (sym == SDLK_HOME) kc = ZL_KEY_HOME;
                    else if (sym == SDLK_F5) kc = 116;
                    else if (sym == SDLK_COMMA) kc = ',';
                    else if (sym >= SDLK_a && sym <= SDLK_z) kc = (int)sym;
                    if (kc) {
                        pthread_mutex_lock(&g_ui_mtx);
                        zl_ui_on_key(&g_ui, kc, ctrl);
                        if (!handle_pending_action_unlocked()) running = false;
                        pthread_mutex_unlock(&g_ui_mtx);
                        g_modal_dirty = 1;
                        g_main_dirty = 1;
                        g_dirty = 1;
                    }
                    break;
                }
                case SDL_MOUSEWHEEL: {
                    float dx = (float)ev.wheel.x;
                    float dy = (float)ev.wheel.y;
                    if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
                        dx = -dx;
                        dy = -dy;
                    }
                    bool shift = (SDL_GetModState() & KMOD_SHIFT) != 0;
                    wheel_dy += dy;
                    bool on_modal = (g_modal_win && ev.wheel.windowID == modal_id);
                    pthread_mutex_lock(&g_ui_mtx);
                    Clay_SetCurrentContext(on_modal && g_modal_clay_ctx ? g_modal_clay_ctx : g_main_clay_ctx);
                    zc_clay_gles_set_sdl_window(on_modal ? g_modal_win : g_win);
                    zl_ui_handle_scroll_ex(&g_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(),
                                           on_modal ? modal_mx : main_mx, dx, dy, shift);
                    pthread_mutex_unlock(&g_ui_mtx);
                    if (on_modal) g_modal_dirty = 1;
                    else g_main_dirty = 1;
                    g_dirty = 1;
                    break;
                }
                case SDL_DROPFILE:
                    if (ev.drop.file && !g_modal_win) {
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
                        g_main_dirty = 1;
                        g_dirty = 1;
                    }
                    if (ev.drop.file) SDL_free(ev.drop.file);
                    break;
                default:
                    break;
            }
            has_ev = (SDL_PollEvent(&ev) == 1);
        }

        if (!running) break;

        /* Apply completed asynchronous zenity/kdialog picker result on UI thread */
        {
            bool b_done = false, b_ok = false;
            ZlPlatformAction b_act = ZL_ACTION_NONE;
            char b_path[ZL_PATH_MAX] = {0};
            pthread_mutex_lock(&g_browse_mtx);
            if (g_browse_done) {
                g_browse_done = false;
                b_done = true;
                b_ok = g_browse_ok;
                b_act = g_browse_action;
                if (b_ok) snprintf(b_path, sizeof(b_path), "%s", g_browse_picked);
            }
            pthread_mutex_unlock(&g_browse_mtx);
            if (b_done) {
                if (b_ok && b_path[0]) {
                    pthread_mutex_lock(&g_ui_mtx);
                    if (b_act == ZL_ACTION_PICK_ZUMA_DIR) {
                        zl_ui_set_game_dir(&g_ui, b_path);
                    } else if (b_act == ZL_ACTION_PICK_MOD_ARCHIVE || b_act == ZL_ACTION_PICK_MOD_DIR) {
                        zl_ui_begin_mod_source(&g_ui, b_path);
                    } else if (b_act == ZL_ACTION_PICK_ZC_LOCAL_FILE) {
                        g_ui.zc_opts.from_local_file = true;
                        snprintf(g_ui.zc_opts.local_pkg_path, sizeof(g_ui.zc_opts.local_pkg_path), "%s", b_path);
                    } else if (b_act == ZL_ACTION_PICK_LUXOR_DIR || b_act == ZL_ACTION_PICK_LUXOR_MJZ) {
                        snprintf(g_ui.zlx_opts.luxor_path, sizeof(g_ui.zlx_opts.luxor_path), "%s", b_path);
                    } else if (b_act == ZL_ACTION_PICK_ZULUXER_LOCAL_FILE) {
                        g_ui.zlx_opts.from_local_file = true;
                        snprintf(g_ui.zlx_opts.local_pkg_path, sizeof(g_ui.zlx_opts.local_pkg_path), "%s", b_path);
                    }
                    pthread_mutex_unlock(&g_ui_mtx);
                }
                mouse_down = false;
                g_main_dirty = 1;
                g_modal_dirty = 1;
                g_dirty = 1;
                if (g_modal_win) SDL_RaiseWindow(g_modal_win);
                else if (g_win) SDL_RaiseWindow(g_win);
            }
        }

        uint32_t now = SDL_GetTicks();
        float dt = (float)(now - last_ticks) / 1000.0f;
        if (dt <= 0.0f || dt > 0.1f) dt = 0.016f;
        last_ticks = now;

        pthread_mutex_lock(&g_ui_mtx);
        int spec_kind = 0, spec_w = 520, spec_h = 280;
        char spec_title[160] = {0};
        bool want_modal = zl_ui_get_modal_spec(&g_ui, &spec_kind, spec_title, sizeof(spec_title), &spec_w, &spec_h);
        if (!want_modal && g_modal_win) {
            destroy_modal_window();
            SDL_RaiseWindow(g_win);
            g_main_dirty = 1;
            g_main_warmup_frames = 1;
            g_dirty = 1;
        } else if (want_modal && (!g_modal_win || spec_kind != g_modal_kind || strcmp(spec_title, g_modal_title) != 0)) {
            if (g_modal_win) destroy_modal_window();
            int exact_h = spec_h;
            if (g_modal_clay_ctx) {
                Clay_SetCurrentContext(g_modal_clay_ctx);
                exact_h = zl_ui_measure_modal_height(&g_ui, spec_w, 680);
                if (g_main_clay_ctx) Clay_SetCurrentContext(g_main_clay_ctx);
            }
            spec_h = exact_h;
            int px = 0, py = 0, pw = 780, ph = 756;
            SDL_GetWindowPosition(g_win, &px, &py);
            SDL_GetWindowSize(g_win, &pw, &ph);
            Uint32 mflags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI;
            g_modal_win = SDL_CreateWindow(spec_title, px + (pw - spec_w) / 2, py + (ph - spec_h) / 2, spec_w, spec_h, mflags);
            if (g_modal_win) {
                setup_launcher_icon(g_modal_win);
                SDL_SetWindowModalFor(g_modal_win, g_win);
                g_modal_kind = spec_kind;
                snprintf(g_modal_title, sizeof(g_modal_title), "%s", spec_title);
                g_modal_w = spec_w;
                g_modal_h = spec_h;
                modal_mx = -1.0f;
                modal_my = -1.0f;
                mouse_down = false;
                center_modal_on_parent(g_modal_win, g_win, spec_w, spec_h);
                SDL_RaiseWindow(g_modal_win);
                g_main_dirty = 1;
                g_modal_dirty = 1;
                g_modal_warmup_frames = 2;
                g_dirty = 1;
            }
        }

        if (g_dirty || g_main_dirty || g_modal_dirty || g_main_warmup_frames > 0 || g_modal_warmup_frames > 0 || g_worker_active || g_ui.copy_log_ticks > 0) {
            const ZlThemePalette *pal = zl_ui_palette_for(&g_ui);
            float cr = (float)((pal->workspace_bg >> 24) & 0xFFu) / 255.0f;
            float cg = (float)((pal->workspace_bg >> 16) & 0xFFu) / 255.0f;
            float cb = (float)((pal->workspace_bg >>  8) & 0xFFu) / 255.0f;

            if (!g_modal_win || g_main_dirty || g_main_warmup_frames > 0) {
                Clay_SetCurrentContext(g_main_clay_ctx);
                zc_clay_gles_set_sdl_window(g_win);
                if (zc_clay_gles_begin_frame(cr, cg, cb)) {
                    float lw = zc_clay_gles_logical_w();
                    float lh = zc_clay_gles_logical_h();
                    float ux = g_modal_win ? -1.0f : main_mx;
                    float uy = g_modal_win ? -1.0f : main_my;
                    bool udown = !g_modal_win && mouse_down;
                    Clay_SetLayoutDimensions((Clay_Dimensions){ lw, lh });
                    if (!g_modal_win && clicked_main) {
                        zl_clay_dispatch_click(ux, uy, udown);
                    } else {
                        Clay_SetPointerState((Clay_Vector2){ ux, uy }, udown);
                    }
                    Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, dt);

                    Clay_BeginLayout();
                    zl_ui_build_clay_tree(&g_ui, lw, lh, ux, uy, !g_modal_win && clicked_main, wheel_dy);
                    Clay_RenderCommandArray cmds = Clay_EndLayout(dt);
                    if (zl_ui_sync_scroll_metrics(&g_ui)) {
                        g_main_dirty = 1;
                        g_dirty = 1;
                    }
                    zc_clay_gles_render_commands(cmds);
                    zc_clay_gles_end_frame();
                }
                g_main_dirty = 0;
                if (g_main_warmup_frames > 0) g_main_warmup_frames--;
            }

            if (g_modal_win && zl_ui_get_modal_spec(&g_ui, NULL, NULL, 0, NULL, NULL) && g_modal_clay_ctx) {
                float mr = (float)((pal->bar_bg >> 24) & 0xFFu) / 255.0f;
                float mg = (float)((pal->bar_bg >> 16) & 0xFFu) / 255.0f;
                float mb = (float)((pal->bar_bg >>  8) & 0xFFu) / 255.0f;
                int mh_now = g_modal_h;
                Clay_SetCurrentContext(g_modal_clay_ctx);
                zc_clay_gles_set_sdl_window(g_modal_win);
                if (zc_clay_gles_begin_frame(mr, mg, mb)) {
                    float mlw = zc_clay_gles_logical_w();
                    float mlh = zc_clay_gles_logical_h();
                    Clay_SetLayoutDimensions((Clay_Dimensions){ mlw, mlh });
                    if (clicked_modal) {
                        zl_clay_dispatch_click(modal_mx, modal_my, mouse_down);
                    } else {
                        Clay_SetPointerState((Clay_Vector2){ modal_mx, modal_my }, mouse_down);
                    }
                    Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, dt);

                    Clay_BeginLayout();
                    zl_ui_build_modal_clay_tree(&g_ui, mlw, mlh, modal_mx, modal_my, clicked_modal, wheel_dy);
                    Clay_RenderCommandArray mcmds = Clay_EndLayout(dt);
                    Clay_ElementData card_ed = Clay_GetElementData(CLAY_ID("ZLModalCard"));
                    if (card_ed.found && card_ed.boundingBox.height > 80.0f) {
                        int fit_h = (int)(card_ed.boundingBox.height + 2.5f);
                        if (fit_h < 150) fit_h = 150;
                        if (fit_h > 680) fit_h = 680;
                        mh_now = fit_h;
                    }
                    zc_clay_gles_render_commands(mcmds);
                    zc_clay_gles_end_frame();
                }
                if (mh_now > 0 && abs(mh_now - g_modal_h) > 6) {
                    g_modal_h = mh_now;
                    SDL_SetWindowSize(g_modal_win, g_modal_w, g_modal_h);
                    center_modal_on_parent(g_modal_win, g_win, g_modal_w, g_modal_h);
                    g_modal_warmup_frames = 1;
                }
                g_modal_dirty = 0;
                if (g_modal_warmup_frames > 0) g_modal_warmup_frames--;
            }

            if (clicked_main || clicked_modal || g_ui.pending_action != ZL_ACTION_NONE) {
                if (clicked_main || g_ui.pending_action != ZL_ACTION_NONE) {
                    g_main_dirty = 1;
                    g_main_warmup_frames = 1;
                }
                if (clicked_modal || g_ui.pending_action != ZL_ACTION_NONE) {
                    g_modal_dirty = 1;
                    g_modal_warmup_frames = 1;
                }
            }
            if (!handle_pending_action_unlocked()) {
                running = false;
            }
            g_dirty = 0;
        }
        pthread_mutex_unlock(&g_ui_mtx);
    }

    destroy_modal_window();
    if (g_main_clay_ctx) Clay_SetCurrentContext(g_main_clay_ctx);
    zc_clay_gles_shutdown();
    free(g_modal_clay_mem);
    g_modal_clay_mem = NULL;
    g_modal_clay_ctx = NULL;
    SDL_GL_DeleteContext(g_gl_ctx);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
