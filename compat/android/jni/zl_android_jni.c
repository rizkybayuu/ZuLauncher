#include "zc_clay_gles.h"
#include "zc_android_pe_patcher.h"

#include "zl_extras.h"
#include "zl_fs.h"
#include "zl_migrator.h"
#include "zl_luxor_synth.h"
#include "zl_mo3_compress.h"
#include "zl_mod_installer.h"
#include "zl_repo_auth.h"
#include "zl_ui_state.h"
#include "zl_updater.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zc_installer.h"

#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "ZuLauncherJNI", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "ZuLauncherJNI", __VA_ARGS__)

static JavaVM         *s_jvm = NULL;
static jclass          s_activity_cls = NULL;
static ANativeWindow  *s_window = NULL;

static ZlUiState       s_ui;
static pthread_mutex_t s_ui_mtx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool   s_dirty = true;
static volatile bool   s_worker_active = false;

static float           s_ptr_x = 0.0f;
static float           s_ptr_y = 0.0f;
static bool            s_ptr_down = false;
static bool            s_clicked_pending = false;
static float           s_wheel_dy = 0.0f;

static char            s_queued_action[2048] = {0};

typedef enum {
    WORK_NONE = 0,
    WORK_SETUP_SEPARATE,
    WORK_INSTALL_ZC,
    WORK_INSTALL_ZULUXER,
    WORK_UPD_ZC,
    WORK_INSTALL_FEATURED,
    WORK_COMPRESS_MO3
} ZlAndroidWorkKind;

typedef struct {
    ZlAndroidWorkKind kind;
    char game_root[ZL_PATH_MAX];
    ZlZcInstallOpts zc_opts;
    ZlRepoAuth auth_copy;
    ZlUpdateCheckResult upd_copy;
    ZlFeaturedEntry feat_entry;
    char compress_mod_name[256];
} AndroidWorkerArgs;

typedef struct {
    int  kind; /* 1=verify auth, 2=check updates, 3=check zupather, 4=refresh catalog */
    int  prov;
    char game_root[ZL_PATH_MAX];
    char token_input[512];
    ZlRepoAuth auth_copy;
} AndroidAsyncArgs;

static JNIEnv *attach_jni(bool *out_attached) {
    if (out_attached) *out_attached = false;
    if (!s_jvm) return NULL;
    JNIEnv *env = NULL;
    jint rc = (*s_jvm)->GetEnv(s_jvm, (void **)&env, JNI_VERSION_1_6);
    if (rc == JNI_EDETACHED) {
        if ((*s_jvm)->AttachCurrentThread(s_jvm, &env, NULL) == 0) {
            if (out_attached) *out_attached = true;
            return env;
        }
        return NULL;
    }
    return (rc == JNI_OK) ? env : NULL;
}

static void queue_java_action_locked(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    snprintf(s_queued_action, sizeof(s_queued_action), "%s", cmd);
}

static void android_log_cb(const char *msg, void *ctx) {
    (void)ctx;
    if (!msg) return;
    LOGI("%s", msg);
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_push_log(&s_ui, msg);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

static void android_patcher_log_bridge(const char *msg) {
    android_log_cb(msg, NULL);
}

static bool android_req_mem(
    const char *url,
    const char *auth_hdr,
    const char *accept_hdr,
    long *out_http_code,
    char **out_body,
    size_t *out_len,
    void *ctx
) {
    (void)ctx;
    if (out_http_code) *out_http_code = 0;
    if (out_body) *out_body = NULL;
    if (out_len) *out_len = 0;
    if (!url || !out_body || !out_len || !s_activity_cls) return false;

    bool attached = false;
    JNIEnv *env = attach_jni(&attached);
    if (!env) return false;

    jmethodID mid = (*env)->GetStaticMethodID(env, s_activity_cls, "httpRequestBytes",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[I)[B");
    bool ok = false;
    if (mid) {
        jstring ju = (*env)->NewStringUTF(env, url);
        jstring jauth = auth_hdr ? (*env)->NewStringUTF(env, auth_hdr) : NULL;
        jstring jacc = accept_hdr ? (*env)->NewStringUTF(env, accept_hdr) : NULL;
        jintArray jcode = (*env)->NewIntArray(env, 1);
        jbyteArray jarr = (jbyteArray)(*env)->CallStaticObjectMethod(env, s_activity_cls, mid, ju, jauth, jacc, jcode);
        jint code_val = 0;
        if (jcode) {
            (*env)->GetIntArrayRegion(env, jcode, 0, 1, &code_val);
            (*env)->DeleteLocalRef(env, jcode);
        }
        if (out_http_code) *out_http_code = (long)code_val;
        (*env)->DeleteLocalRef(env, ju);
        if (jauth) (*env)->DeleteLocalRef(env, jauth);
        if (jacc) (*env)->DeleteLocalRef(env, jacc);

        if (jarr) {
            jsize n = (*env)->GetArrayLength(env, jarr);
            if (n > 0) {
                char *buf = (char *)malloc((size_t)n + 1u);
                if (buf) {
                    (*env)->GetByteArrayRegion(env, jarr, 0, n, (jbyte *)buf);
                    buf[n] = '\0';
                    *out_body = buf;
                    *out_len = (size_t)n;
                    ok = true;
                }
            }
            (*env)->DeleteLocalRef(env, jarr);
        } else if (code_val >= 400 && code_val < 600) {
            ok = true;
            *out_body = strdup("");
            *out_len = 0;
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (attached) (*s_jvm)->DetachCurrentThread(s_jvm);
    return ok;
}

static bool android_dl_file(
    const char *url,
    const char *auth_hdr,
    const char *accept_hdr,
    const char *dst_path,
    long *out_http_code,
    void *ctx
) {
    (void)ctx;
    if (out_http_code) *out_http_code = 0;
    if (!url || !dst_path || !s_activity_cls) return false;
    bool attached = false;
    JNIEnv *env = attach_jni(&attached);
    if (!env) return false;

    jmethodID mid = (*env)->GetStaticMethodID(env, s_activity_cls, "httpDownloadWithHeaders",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[I)Z");
    bool ok = false;
    if (mid) {
        jstring ju = (*env)->NewStringUTF(env, url);
        jstring jauth = auth_hdr ? (*env)->NewStringUTF(env, auth_hdr) : NULL;
        jstring jacc = accept_hdr ? (*env)->NewStringUTF(env, accept_hdr) : NULL;
        jstring jd = (*env)->NewStringUTF(env, dst_path);
        jintArray jcode = (*env)->NewIntArray(env, 1);
        jboolean res = (*env)->CallStaticBooleanMethod(env, s_activity_cls, mid, ju, jauth, jacc, jd, jcode);
        jint code_val = 0;
        if (jcode) {
            (*env)->GetIntArrayRegion(env, jcode, 0, 1, &code_val);
            (*env)->DeleteLocalRef(env, jcode);
        }
        if (out_http_code) *out_http_code = (long)code_val;
        (*env)->DeleteLocalRef(env, ju);
        if (jauth) (*env)->DeleteLocalRef(env, jauth);
        if (jacc) (*env)->DeleteLocalRef(env, jacc);
        (*env)->DeleteLocalRef(env, jd);
        ok = (res == JNI_TRUE) && zl_file_exists(dst_path);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (attached) (*s_jvm)->DetachCurrentThread(s_jvm);
    return ok;
}

static const ZlHttpTransport s_android_http = {
    .request_mem = android_req_mem,
    .download_file = android_dl_file,
    .ctx = NULL
};

static bool android_http_get(const char *url, char **out_body, size_t *out_len, void *ctx) {
    long code = 0;
    bool ok = android_req_mem(url, NULL, "Accept: application/vnd.github+json", &code, out_body, out_len, ctx);
    return ok && code >= 200 && code < 300;
}

static bool android_http_download(const char *url, const char *dst_path, void *ctx) {
    long code = 0;
    bool ok = android_dl_file(url, NULL, NULL, dst_path, &code, ctx);
    return ok && code >= 200 && code < 300;
}

static bool android_run_zc_patcher(const char *pkg_or_exe_path, const char *assets_dir, const char *stage_dir,
                                   const ZlZcInstallOpts *opts, zl_log_fn logger, void *log_ctx) {
    (void)pkg_or_exe_path;
    (void)logger;
    (void)log_ctx;
    zc_android_patch_opts_t p;
    memset(&p, 0, sizeof(p));
    p.target_dir = stage_dir;
    p.assets_root_dir = assets_dir;
    p.is_zuluxer = opts->is_zuluxer;
    if (opts->is_zuluxer) {
        p.is_lite = false;
        p.full_game_mode = false;
        p.official_spheres = true;
        p.width = 640;
        p.height = 480;
    } else {
        p.is_lite = opts->is_lite;
        p.full_game_mode = opts->full_game;
        p.official_spheres = opts->official_spheres;
        p.width = (opts->target_w > 0) ? opts->target_w : 1200;
        p.height = (opts->target_h > 0) ? opts->target_h : 675;
    }
    p.comp_checked = NULL;
    p.logger = android_patcher_log_bridge;

    zc_android_patch_result_t res;
    memset(&res, 0, sizeof(res));
    bool ok = zc_android_patch_game(&p, &res);
    if (!ok && res.message[0]) {
        android_log_cb(res.message, NULL);
    }
    if (ok && opts->is_zuluxer) {
        ok = zl_luxor_synth_apply(stage_dir, opts->luxor_path, android_patcher_log_bridge);
        if (!ok) {
            android_log_cb("[ERROR] Luxor asset synthesis failed (data.mjz).", NULL);
        }
    }
    return ok;
}

static void *async_task_main(void *arg) {
    AndroidAsyncArgs *aa = (AndroidAsyncArgs *)arg;
    if (aa->kind == 1) {
        char st[160] = { 0 }, dt[256] = { 0 };
        bool ok = zl_repo_auth_verify(&aa->auth_copy, aa->prov,
                                      aa->token_input[0] ? aa->token_input : NULL,
                                      &s_android_http, st, sizeof(st), dt, sizeof(dt));
        pthread_mutex_lock(&s_ui_mtx);
        int p = (aa->prov == ZL_PROV_GITLAB) ? 1 : 0;
        s_ui.repo_busy[p] = false;
        if (ok) {
            s_ui.auth = aa->auth_copy;
            s_ui.repo_token_input[0] = '\0';
            zl_ui_push_log(&s_ui, p == 1 ? "[AUTH] GitLab session verified." : "[AUTH] GitHub session verified.");
        }
        if (st[0]) snprintf(s_ui.repo_status[p], sizeof(s_ui.repo_status[p]), "%s", st);
        if (dt[0]) snprintf(s_ui.repo_detail[p], sizeof(s_ui.repo_detail[p]), "%s", dt);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    } else if (aa->kind == 2) {
        ZlUpdateCheckResult res;
        zl_check_all_updates(aa->game_root, &aa->auth_copy, &s_android_http, &res);
        pthread_mutex_lock(&s_ui_mtx);
        s_ui.updates = res;
        s_ui.updates.checking = false;
        s_ui.zupather = res.zupather;
        s_ui.zupather.checking = false;
        if (s_ui.updates.launcher.update_available) {
            char umsg[256];
            snprintf(umsg, sizeof(umsg), "[UPDATE] ZuLauncher %s is available! Open Help -> Check for Updates...",
                     s_ui.updates.launcher.tag);
            zl_ui_push_log(&s_ui, umsg);
        } else if ((s_ui.updates.installed_zc_valid && s_ui.updates.compleluxe.update_available) ||
                   (s_ui.updates.zupather.installed_locally && s_ui.updates.zupather.release.update_available)) {
            zl_ui_push_log(&s_ui, "[UPDATE] Ecosystem package/tool update available! Open Help -> Check for Updates...");
        }
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    } else if (aa->kind == 3) {
        ZlZuPatherInfo zp;
        zl_check_zupather(aa->game_root, &aa->auth_copy, &s_android_http, &zp);
        pthread_mutex_lock(&s_ui_mtx);
        s_ui.zupather = zp;
        s_ui.zupather.checking = false;
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    } else if (aa->kind == 4) {
        ZlFeaturedCatalog cat;
        zl_featured_fetch_online(aa->game_root, &s_android_http, &cat);
        pthread_mutex_lock(&s_ui_mtx);
        cat.checking = false;
        s_ui.featured = cat;
        zl_featured_refresh_installed(s_ui.game_root, &s_ui.catalog, &s_ui.featured);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    }
    free(aa);
    return NULL;
}

static void spawn_android_async_locked(int kind, int prov) {
    AndroidAsyncArgs *aa = (AndroidAsyncArgs *)calloc(1, sizeof(AndroidAsyncArgs));
    if (!aa) return;
    aa->kind = kind;
    aa->prov = prov;
    snprintf(aa->game_root, sizeof(aa->game_root), "%s", s_ui.game_root);
    snprintf(aa->token_input, sizeof(aa->token_input), "%s", s_ui.repo_token_input);
    aa->auth_copy = s_ui.auth;
    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&tid, &attr, async_task_main, aa) != 0) free(aa);
    pthread_attr_destroy(&attr);
}

static void *worker_thread_main(void *arg) {
    AndroidWorkerArgs *wa = (AndroidWorkerArgs *)arg;
    bool ok = false;
    if (wa->kind == WORK_SETUP_SEPARATE) {
        ok = zl_migrate_root_to_extras(wa->game_root, NULL, NULL, android_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZC) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = android_http_get;
        hooks.http_download = android_http_download;
        hooks.run_patcher = android_run_zc_patcher;
        hooks.http = &s_android_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_install_zucompleluxe(wa->game_root, &wa->zc_opts, &hooks, android_log_cb, NULL);
    } else if (wa->kind == WORK_UPD_ZC) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = android_http_get;
        hooks.http_download = android_http_download;
        hooks.run_patcher = android_run_zc_patcher;
        hooks.http = &s_android_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_apply_zucompleluxe_update(wa->game_root, &wa->upd_copy, &wa->auth_copy, &hooks, android_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZULUXER) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = android_http_get;
        hooks.http_download = android_http_download;
        hooks.run_patcher = android_run_zc_patcher;
        hooks.http = &s_android_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_install_zuluxer(wa->game_root, &wa->zc_opts, &hooks, android_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_FEATURED) {
        ZlZcPlatformHooks hooks;
        memset(&hooks, 0, sizeof(hooks));
        hooks.http_get = android_http_get;
        hooks.http_download = android_http_download;
        hooks.run_patcher = android_run_zc_patcher;
        hooks.http = &s_android_http;
        hooks.auth = &wa->auth_copy;
        ok = zl_featured_install_entry(wa->game_root, &wa->feat_entry, &wa->auth_copy, &s_android_http, &hooks, android_log_cb, NULL);
    } else if (wa->kind == WORK_COMPRESS_MO3) {
        char mod_dir[ZL_PATH_MAX], mo3_p[ZL_PATH_MAX];
        snprintf(mod_dir, sizeof(mod_dir), "%s/%s/%s", wa->game_root, ZL_MODS_REL, wa->compress_mod_name);
        if (!zl_resolve_ci_file(mod_dir, "music/zuma.mo3", mo3_p, sizeof(mo3_p))) {
            android_log_cb("[INFO] No music/zuma.mo3 found in this mod.", NULL);
            ok = false;
        } else {
            ZlMo3CompressStats cs;
            memset(&cs, 0, sizeof(cs));
            ok = zl_mo3_compress_file_in_place(mo3_p, &cs, android_log_cb, NULL);
            if (ok && cs.already_compressed) {
                android_log_cb("[INFO] music/zuma.mo3 is already compressed.", NULL);
            } else if (ok && cs.samples_compressed == 0) {
                android_log_cb("[INFO] music/zuma.mo3 could not be reduced further.", NULL);
            }
        }
    }

    pthread_mutex_lock(&s_ui_mtx);
    s_ui.busy = false;
    zl_ui_refresh(&s_ui);
    if (wa->kind == WORK_SETUP_SEPARATE) {
        zl_ui_push_log(&s_ui, ok ? "[DONE] Separated into extras/ cleanly!" : "[FAIL] Separation failed.");
    } else if (wa->kind == WORK_INSTALL_ZC || wa->kind == WORK_UPD_ZC) {
        zl_ui_push_log(&s_ui, ok ? "[DONE] ZuCompleluxe ready in extras/!" : "[FAIL] ZuCompleluxe operation failed.");
    } else if (wa->kind == WORK_INSTALL_ZULUXER) {
        zl_ui_push_log(&s_ui, ok ? "[DONE] ZuLuxer installed into extras/!" : "[FAIL] ZuLuxer installation failed.");
    } else if (wa->kind == WORK_INSTALL_FEATURED) {
        zl_ui_push_log(&s_ui, ok ? "[DONE] Partnered package installed into extras/." : "[FAIL] Partnered package install failed.");
    } else if (wa->kind == WORK_COMPRESS_MO3) {
        zl_ui_push_log(&s_ui, ok ? "[DONE] Music compression finished." : "[INFO] Music compression skipped.");
    }
    s_worker_active = false;
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);

    free(wa);
    return NULL;
}

static void start_worker_locked(ZlAndroidWorkKind kind, const char *title) {
    if (s_worker_active) return;
    AndroidWorkerArgs *wa = (AndroidWorkerArgs *)calloc(1, sizeof(AndroidWorkerArgs));
    if (!wa) return;
    wa->kind = kind;
    snprintf(wa->game_root, sizeof(wa->game_root), "%s", s_ui.game_root);
    wa->zc_opts = (kind == WORK_INSTALL_ZULUXER) ? s_ui.zlx_opts : s_ui.zc_opts;
    if (kind == WORK_INSTALL_ZULUXER) wa->zc_opts.is_zuluxer = true;
    snprintf(wa->compress_mod_name, sizeof(wa->compress_mod_name), "%s",
             s_ui.compress_mod_name[0] ? s_ui.compress_mod_name : s_ui.cfg.selected_mod);
    wa->auth_copy = s_ui.auth;
    wa->upd_copy = s_ui.updates;
    if (s_ui.selected_featured_idx >= 0 && s_ui.selected_featured_idx < s_ui.featured.count) {
        wa->feat_entry = s_ui.featured.items[s_ui.selected_featured_idx];
    }

    s_ui.busy = true;
    snprintf(s_ui.busy_title, sizeof(s_ui.busy_title), "%s", title);
    s_ui.modal = ZL_MODAL_NONE;
    s_worker_active = true;
    s_dirty = true;

    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&tid, &attr, worker_thread_main, wa) != 0) {
        s_ui.busy = false;
        s_worker_active = false;
        free(wa);
    }
    pthread_attr_destroy(&attr);
}

static void dispatch_pending_action_locked(void) {
    ZlPlatformAction act = s_ui.pending_action;
    s_ui.pending_action = ZL_ACTION_NONE;
    if (act == ZL_ACTION_NONE) return;

    switch (act) {
        case ZL_ACTION_PICK_ZUMA_DIR:         queue_java_action_locked("PICK_ZUMA_DIR"); break;
        case ZL_ACTION_PICK_MOD_ARCHIVE:      queue_java_action_locked("PICK_MOD_FILE"); break;
        case ZL_ACTION_PICK_MOD_DIR:          queue_java_action_locked("PICK_MOD_DIR"); break;
        case ZL_ACTION_PICK_MOD_UNIFIED:      queue_java_action_locked("PICK_MOD_UNIFIED"); break;
        case ZL_ACTION_PICK_ZC_LOCAL_FILE:    queue_java_action_locked("PICK_ZC_FILE"); break;
        case ZL_ACTION_PICK_LUXOR_DIR:        queue_java_action_locked("PICK_LUXOR_DIR"); break;
        case ZL_ACTION_PICK_LUXOR_MJZ:        queue_java_action_locked("PICK_LUXOR_MJZ"); break;
        case ZL_ACTION_PICK_ZULUXER_LOCAL_FILE: queue_java_action_locked("PICK_ZULUXER_FILE"); break;
        case ZL_ACTION_RUN_ZULUXER_INSTALL: {
            char mjz[ZL_PATH_MAX] = {0}, merr[192] = {0};
            if (!zl_validate_luxor_source(s_ui.zlx_opts.luxor_path, mjz, sizeof(mjz), merr, sizeof(merr))) {
                char emsg[256];
                snprintf(emsg, sizeof(emsg), "[ERROR] %s", merr[0] ? merr : "Select valid Luxor folder or data.mjz file.");
                zl_ui_push_log(&s_ui, emsg);
                s_dirty = true;
            } else {
                s_ui.zlx_opts.is_zuluxer = true;
                start_worker_locked(WORK_INSTALL_ZULUXER, "Installing ZuLuxer...");
            }
            break;
        }
        case ZL_ACTION_COMPRESS_MOD_MO3:
            start_worker_locked(WORK_COMPRESS_MO3, "Compressing music (.mo3)...");
            break;
        case ZL_ACTION_GRANT_STORAGE:     queue_java_action_locked("GRANT_STORAGE"); break;
        case ZL_ACTION_EXIT:              queue_java_action_locked("EXIT"); break;
        case ZL_ACTION_SETUP_SEPARATE:
            start_worker_locked(WORK_SETUP_SEPARATE, "Separating into extras/...");
            break;
        case ZL_ACTION_RUN_ZC_INSTALL:
            start_worker_locked(WORK_INSTALL_ZC, "Installing ZuCompleluxe...");
            break;
        case ZL_ACTION_APPLY_ZC_UPDATE:
        case ZL_ACTION_APPLY_ALL_UPDATES:
            start_worker_locked(WORK_UPD_ZC, "Updating ZuCompleluxe...");
            break;
        case ZL_ACTION_DOWNLOAD_ZUPATHER:
        case ZL_ACTION_LAUNCH_ZUPATHER:
            zl_ui_push_log(&s_ui, "[INFO] ZuPather is not available on Android/iOS. Requires Windows, Linux, or macOS.");
            s_ui.modal = ZL_MODAL_ZUPATHER;
            s_dirty = true;
            break;
        case ZL_ACTION_APPLY_LAUNCHER_UPDATE:
        case ZL_ACTION_OPEN_URL:
            if (s_ui.pending_url[0]) {
                snprintf(s_queued_action, sizeof(s_queued_action), "OPEN_URL|%s", s_ui.pending_url);
            } else if (s_ui.updates.launcher.html_url[0]) {
                snprintf(s_queued_action, sizeof(s_queued_action), "OPEN_URL|%s", s_ui.updates.launcher.html_url);
            }
            break;
        case ZL_ACTION_VERIFY_REPO_AUTH:
            spawn_android_async_locked(1, s_ui.pending_prov);
            break;
        case ZL_ACTION_DISCONNECT_REPO:
            zl_repo_auth_disconnect(&s_ui.auth, s_ui.pending_prov);
            s_ui.repo_token_input[0] = '\0';
            snprintf(s_ui.repo_status[s_ui.pending_prov], 160, "Not Connected");
            snprintf(s_ui.repo_detail[s_ui.pending_prov], 256, "Disconnected. Tap Token box or Paste to reconnect.");
            break;
        case ZL_ACTION_PASTE_TOKEN:
            queue_java_action_locked("PASTE_TOKEN");
            break;
        case ZL_ACTION_PROMPT_TOKEN_INPUT:
            snprintf(s_queued_action, sizeof(s_queued_action), "PROMPT_TOKEN|%d", s_ui.pending_prov);
            break;
        case ZL_ACTION_CHECK_UPDATES:
            spawn_android_async_locked(2, 0);
            break;
        case ZL_ACTION_CHECK_ZUPATHER:
            spawn_android_async_locked(3, 0);
            break;
        case ZL_ACTION_REFRESH_CATALOG:
            spawn_android_async_locked(4, 0);
            break;
        case ZL_ACTION_INSTALL_FEATURED:
            start_worker_locked(WORK_INSTALL_FEATURED, "Installing partnered package...");
            break;
        case ZL_ACTION_LAUNCH_GAME: {
            char mod_dir[ZL_PATH_MAX] = {0};
            char patch_dir[ZL_PATH_MAX] = {0};
            char userdata_dir[ZL_PATH_MAX] = {0};
            if (s_ui.cfg.selected_mod[0]) {
                snprintf(mod_dir, sizeof(mod_dir), "%s/%s/%s", s_ui.game_root, ZL_MODS_REL, s_ui.cfg.selected_mod);
            }
            if (s_ui.cfg.selected_patch[0]) {
                snprintf(patch_dir, sizeof(patch_dir), "%s/%s/%s", s_ui.game_root, ZL_PATCH_REL, s_ui.cfg.selected_patch);
                zl_prune_patch_non_engine_files(s_ui.game_root, patch_dir, NULL, NULL);
                zl_sanitize_patch_resources_extra(s_ui.game_root, patch_dir);
            }
            zl_resolve_userdata_dir(s_ui.game_root, &s_ui.cfg, userdata_dir, sizeof(userdata_dir));
            zl_mkdir_p(userdata_dir);
            int no_ztl = (s_ui.report.has_zumatest_log && !s_ui.cfg.use_zumatest_log) ? 1 : 0;
            snprintf(s_queued_action, sizeof(s_queued_action), "LAUNCH_GAME|%s|%s|%s|%s|%d",
                     s_ui.game_root, mod_dir, patch_dir, userdata_dir, no_ztl);
            break;
        }
        case ZL_ACTION_COPY_LOG: {
            snprintf(s_queued_action, sizeof(s_queued_action), "COPY_TEXT|");
            size_t base = strlen(s_queued_action);
            zl_ui_format_all_logs(&s_ui, s_queued_action + base, sizeof(s_queued_action) - base);
            break;
        }
        default:
            break;
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeInit(
    JNIEnv *env, jclass cls, jobject activity, jstring j_init_dir, jstring j_conf_dir, jboolean j_has_perm) {
    (void)activity;
    (*env)->GetJavaVM(env, &s_jvm);
    if (s_activity_cls) {
        (*env)->DeleteGlobalRef(env, s_activity_cls);
        s_activity_cls = NULL;
    }
    if (cls) {
        s_activity_cls = (jclass)(*env)->NewGlobalRef(env, cls);
    }
    if (!s_activity_cls) {
        jclass found = (*env)->FindClass(env, "com/rizkybayuu/zulauncher/ZuLauncherActivity");
        if (found) {
            s_activity_cls = (jclass)(*env)->NewGlobalRef(env, found);
            (*env)->DeleteLocalRef(env, found);
        }
    } else {
        jclass found = (*env)->FindClass(env, "com/rizkybayuu/zulauncher/ZuLauncherActivity");
        if (found) {
            (*env)->DeleteGlobalRef(env, s_activity_cls);
            s_activity_cls = (jclass)(*env)->NewGlobalRef(env, found);
            (*env)->DeleteLocalRef(env, found);
        }
    }

    const char *dir = j_init_dir ? (*env)->GetStringUTFChars(env, j_init_dir, NULL) : NULL;
    const char *cdir = j_conf_dir ? (*env)->GetStringUTFChars(env, j_conf_dir, NULL) : NULL;
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_init(&s_ui, dir ? dir : "/storage/emulated/0/Zuma Deluxe");
    if (cdir && cdir[0]) {
        zl_repo_auth_init(&s_ui.auth, cdir);
    }
    s_ui.has_storage_perm = (j_has_perm == JNI_TRUE);
    if (s_ui.cfg.auto_update_mode > 0) {
        s_ui.updates.checking = true;
        spawn_android_async_locked(2, 0);
    }
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
    if (dir) (*env)->ReleaseStringUTFChars(env, j_init_dir, dir);
    if (cdir) (*env)->ReleaseStringUTFChars(env, j_conf_dir, cdir);
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSetStoragePerm(
    JNIEnv *env, jclass cls, jboolean j_has_perm) {
    (void)env; (void)cls;
    pthread_mutex_lock(&s_ui_mtx);
    s_ui.has_storage_perm = (j_has_perm == JNI_TRUE);
    zl_ui_refresh(&s_ui);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSetTheme(
    JNIEnv *env, jclass cls, jint theme) {
    (void)env; (void)cls;
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_set_system_dark(&s_ui, theme == 0);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeUploadFontAtlas(
    JNIEnv *env, jclass cls,
    jint atlas_w, jint atlas_h, jfloat base_px,
    jfloatArray j_adv, jfloatArray j_u0, jfloatArray j_v0, jfloatArray j_u1, jfloatArray j_v1,
    jfloatArray j_gw, jfloatArray j_gh, jfloatArray j_asc, jfloatArray j_lh,
    jbyteArray j_alpha) {
    (void)cls;
    zc_font_atlas_info_t info;
    memset(&info, 0, sizeof(info));
    info.atlas_w = atlas_w;
    info.atlas_h = atlas_h;
    info.base_px_size = base_px;

    int max_tot = ZC_FONT_COUNT * ZC_ATLAS_CHAR_COUNT;
    jsize adv_len = (*env)->GetArrayLength(env, j_adv);
    int tot = (adv_len < max_tot) ? (int)adv_len : max_tot;
    if (tot > 0) {
        (*env)->GetFloatArrayRegion(env, j_adv, 0, tot, &info.advance[0][0]);
        (*env)->GetFloatArrayRegion(env, j_u0,  0, tot, &info.u0[0][0]);
        (*env)->GetFloatArrayRegion(env, j_v0,  0, tot, &info.v0[0][0]);
        (*env)->GetFloatArrayRegion(env, j_u1,  0, tot, &info.u1[0][0]);
        (*env)->GetFloatArrayRegion(env, j_v1,  0, tot, &info.v1[0][0]);
        (*env)->GetFloatArrayRegion(env, j_gw,  0, tot, &info.gw[0][0]);
        (*env)->GetFloatArrayRegion(env, j_gh,  0, tot, &info.gh[0][0]);
    }
    jsize asc_len = (*env)->GetArrayLength(env, j_asc);
    jsize lh_len  = (*env)->GetArrayLength(env, j_lh);
    int fcnt = ZC_FONT_COUNT;
    if (asc_len < fcnt) fcnt = (int)asc_len;
    if (lh_len  < fcnt) fcnt = (int)lh_len;
    if (fcnt > 0) {
        (*env)->GetFloatArrayRegion(env, j_asc, 0, fcnt, info.ascent);
        (*env)->GetFloatArrayRegion(env, j_lh,  0, fcnt, info.line_h);
    }

    jsize len = (*env)->GetArrayLength(env, j_alpha);
    jbyte *px = (*env)->GetByteArrayElements(env, j_alpha, NULL);
    if (px && len >= atlas_w * atlas_h) {
        zc_clay_gles_upload_atlas(&info, (const uint8_t *)px, false);
    }
    if (px) (*env)->ReleaseByteArrayElements(env, j_alpha, px, JNI_ABORT);
    s_dirty = true;
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeUploadAppIcon(
    JNIEnv *env, jclass cls, jint w, jint h, jbyteArray j_rgba) {
    (void)cls;
    if (!j_rgba || w <= 0 || h <= 0) return;
    jsize len = (*env)->GetArrayLength(env, j_rgba);
    if (len < (jsize)((int64_t)w * (int64_t)h * 4)) return;
    jbyte *px = (*env)->GetByteArrayElements(env, j_rgba, NULL);
    if (px) {
        zc_clay_gles_set_app_icon_rgba((const uint8_t *)px, (int)w, (int)h);
        (*env)->ReleaseByteArrayElements(env, j_rgba, px, JNI_ABORT);
        s_dirty = true;
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSurfaceCreated(
    JNIEnv *env, jclass cls, jobject surface) {
    (void)cls;
    if (s_window) {
        zc_clay_gles_shutdown();
        ANativeWindow_release(s_window);
        s_window = NULL;
    }
    s_window = ANativeWindow_fromSurface(env, surface);
    if (s_window) {
        zc_clay_gles_init(s_window);
    }
    s_dirty = true;
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSurfaceChanged(
    JNIEnv *env, jclass cls, jint width, jint height, jfloat density) {
    (void)env; (void)cls;
    zc_clay_gles_resize(width, height, density);
    s_dirty = true;
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSurfaceDestroyed(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    zc_clay_gles_shutdown();
    if (s_window) {
        ANativeWindow_release(s_window);
        s_window = NULL;
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeRenderFrame(JNIEnv *env, jclass cls, jfloat dt_sec) {
    (void)env; (void)cls;
    if (!s_window) return;

    pthread_mutex_lock(&s_ui_mtx);
    const ZlThemePalette *pal = zl_ui_palette_for(&s_ui);
    float cr = (float)((pal->workspace_bg >> 24) & 0xFFu) / 255.0f;
    float cg = (float)((pal->workspace_bg >> 16) & 0xFFu) / 255.0f;
    float cb = (float)((pal->workspace_bg >>  8) & 0xFFu) / 255.0f;

    if (zc_clay_gles_begin_frame(cr, cg, cb)) {
        float lw = zc_clay_gles_logical_w();
        float lh = zc_clay_gles_logical_h();
        bool clk = s_clicked_pending;
        s_clicked_pending = false;
        float wdy = s_wheel_dy;
        s_wheel_dy = 0.0f;

        Clay_SetLayoutDimensions((Clay_Dimensions){ lw, lh });
        if (clk) {
            Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
            Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
            Clay_SetPointerState((Clay_Vector2){ s_ptr_x, s_ptr_y }, true);
            Clay_SetPointerState((Clay_Vector2){ s_ptr_x, s_ptr_y }, false);
        } else {
            Clay_SetPointerState((Clay_Vector2){ s_ptr_x, s_ptr_y }, false);
        }
        Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, dt_sec > 0.0f ? dt_sec : 0.016f);

        Clay_BeginLayout();
        zl_ui_build_clay_tree(&s_ui, lw, lh, s_ptr_x, s_ptr_y, s_ptr_down || clk, wdy);
        Clay_RenderCommandArray cmds = Clay_EndLayout(dt_sec > 0.0f ? dt_sec : 0.016f);
        if (zl_ui_sync_scroll_metrics(&s_ui)) s_dirty = true;
        zc_clay_gles_render_commands(cmds);
        zc_clay_gles_end_frame();
        dispatch_pending_action_locked();
    }
    pthread_mutex_unlock(&s_ui_mtx);
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeOnTouch(
    JNIEnv *env, jclass cls, jint action, jfloat x, jfloat y) {
    (void)env; (void)cls;
    float sc = zc_clay_gles_ui_scale();
    if (sc < 0.5f) sc = 1.0f;
    float lx = x / sc;
    float ly = y / sc;

    pthread_mutex_lock(&s_ui_mtx);
    static float prev_lx = 0.0f;
    static float prev_ly = 0.0f;
    if (action == 4) {
        s_ptr_x = lx;
        s_ptr_y = ly;
        s_ptr_down = false;
    } else if (action == 5) {
        s_ptr_x = lx;
        s_ptr_y = ly;
        s_ptr_down = false;
        if (s_ui.scroll_drag_kind == 0) {
            s_clicked_pending = true;
        }
        zl_ui_handle_pointer_up(&s_ui);
    } else if (action == 0) {
        s_ptr_x = lx;
        s_ptr_y = ly;
        prev_lx = lx;
        prev_ly = ly;
        s_ptr_down = true;
        zl_ui_handle_pointer_down(&s_ui, lx, ly);
    } else if (action == 2) {
        float dx = -(lx - prev_lx) * 0.04f;
        float dy = (ly - prev_ly) * 0.05f;
        prev_lx = lx;
        prev_ly = ly;
        s_ptr_x = lx;
        s_ptr_y = ly;
        if (s_ui.scroll_drag_kind != 0) {
            zl_ui_handle_pointer_move(&s_ui, lx, ly);
        } else if (dx != 0.0f || dy != 0.0f) {
            zl_ui_handle_scroll_ex(&s_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(), lx, dx, dy, false);
        }
    } else {
        s_ptr_x = lx;
        s_ptr_y = ly;
        s_ptr_down = false;
        if (action == 3) s_clicked_pending = false;
        zl_ui_handle_pointer_up(&s_ui);
    }
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeOnRightClick(
    JNIEnv *env, jclass cls, jfloat x, jfloat y) {
    (void)env; (void)cls;
    float sc = zc_clay_gles_ui_scale();
    if (sc < 0.5f) sc = 1.0f;
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_handle_right_click(&s_ui, x / sc, y / sc);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}


JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeOnScroll(
    JNIEnv *env, jclass cls, jfloat x, jfloat y, jfloat dx, jfloat dy) {
    (void)env; (void)cls; (void)y;
    float sc = zc_clay_gles_ui_scale();
    if (sc < 0.5f) sc = 1.0f;
    pthread_mutex_lock(&s_ui_mtx);
    s_wheel_dy += dy;
    zl_ui_handle_scroll_ex(&s_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(), x / sc, dx, dy, false);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeOnTextInput(
    JNIEnv *env, jclass cls, jstring j_text) {
    (void)cls;
    const char *t = j_text ? (*env)->GetStringUTFChars(env, j_text, NULL) : NULL;
    if (t) {
        pthread_mutex_lock(&s_ui_mtx);
        zl_ui_on_text_input(&s_ui, t);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_text, t);
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeOnKey(
    JNIEnv *env, jclass cls, jint keyCode, jboolean ctrlDown) {
    (void)env; (void)cls;
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_on_key(&s_ui, (int)keyCode, ctrlDown == JNI_TRUE);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

JNIEXPORT jboolean JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeIsTextInputActive(
    JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    pthread_mutex_lock(&s_ui_mtx);
    bool active = (s_ui.modal == ZL_MODAL_RENAME_ITEM ||
                   s_ui.modal == ZL_MODAL_GITHUB ||
                   s_ui.modal == ZL_MODAL_GITLAB);
    pthread_mutex_unlock(&s_ui_mtx);
    return active ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSetGameDir(JNIEnv *env, jclass cls, jstring j_dir) {
    (void)cls;
    const char *d = j_dir ? (*env)->GetStringUTFChars(env, j_dir, NULL) : NULL;
    if (d) {
        pthread_mutex_lock(&s_ui_mtx);
        zl_ui_set_game_dir(&s_ui, d);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_dir, d);
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeBeginModSource(JNIEnv *env, jclass cls, jstring j_path) {
    (void)cls;
    const char *p = j_path ? (*env)->GetStringUTFChars(env, j_path, NULL) : NULL;
    if (p) {
        pthread_mutex_lock(&s_ui_mtx);
        zl_ui_begin_mod_source(&s_ui, p);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_path, p);
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativePasteToken(JNIEnv *env, jclass cls, jstring j_tok) {
    (void)cls;
    const char *t = j_tok ? (*env)->GetStringUTFChars(env, j_tok, NULL) : NULL;
    if (t) {
        pthread_mutex_lock(&s_ui_mtx);
        zl_ui_paste_token(&s_ui, t);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_tok, t);
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSetZcLocalPkg(JNIEnv *env, jclass cls, jstring j_path) {
    (void)cls;
    const char *p = j_path ? (*env)->GetStringUTFChars(env, j_path, NULL) : NULL;
    if (p) {
        pthread_mutex_lock(&s_ui_mtx);
        s_ui.zc_opts.from_local_file = true;
        snprintf(s_ui.zc_opts.local_pkg_path, sizeof(s_ui.zc_opts.local_pkg_path), "%s", p);
        char lmsg[320];
        snprintf(lmsg, sizeof(lmsg), "[ZC] Selected local package: %s", zl_path_basename(p));
        zl_ui_push_log(&s_ui, lmsg);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_path, p);
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSetLuxorPath(JNIEnv *env, jclass cls, jstring j_path) {
    (void)cls;
    const char *p = j_path ? (*env)->GetStringUTFChars(env, j_path, NULL) : NULL;
    if (p) {
        pthread_mutex_lock(&s_ui_mtx);
        snprintf(s_ui.zlx_opts.luxor_path, sizeof(s_ui.zlx_opts.luxor_path), "%s", p);
        char mjz[ZL_PATH_MAX] = {0}, merr[192] = {0}, msg[384];
        if (zl_validate_luxor_source(p, mjz, sizeof(mjz), merr, sizeof(merr))) {
            snprintf(msg, sizeof(msg), "[LUXOR] Valid Luxor source: %s", mjz);
        } else {
            snprintf(msg, sizeof(msg), "[WARN] %s", merr[0] ? merr : "Invalid Luxor path.");
        }
        zl_ui_push_log(&s_ui, msg);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_path, p);
    }
}

JNIEXPORT void JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeSetZuluxerLocalPkg(JNIEnv *env, jclass cls, jstring j_path) {
    (void)cls;
    const char *p = j_path ? (*env)->GetStringUTFChars(env, j_path, NULL) : NULL;
    if (p) {
        pthread_mutex_lock(&s_ui_mtx);
        s_ui.zlx_opts.from_local_file = true;
        snprintf(s_ui.zlx_opts.local_pkg_path, sizeof(s_ui.zlx_opts.local_pkg_path), "%s", p);
        char lmsg[320];
        snprintf(lmsg, sizeof(lmsg), "[ZULUXER] Selected local package: %s", zl_path_basename(p));
        zl_ui_push_log(&s_ui, lmsg);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        (*env)->ReleaseStringUTFChars(env, j_path, p);
    }
}

JNIEXPORT jboolean JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeIsBusy(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return s_worker_active ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeIsDirtyAndClear(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    bool d = s_dirty;
    s_dirty = false;
    return d ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativeGetGameDir(JNIEnv *env, jclass cls) {
    (void)cls;
    pthread_mutex_lock(&s_ui_mtx);
    jstring js = (*env)->NewStringUTF(env, s_ui.game_root);
    pthread_mutex_unlock(&s_ui_mtx);
    return js;
}

JNIEXPORT jstring JNICALL
Java_com_rizkybayuu_zulauncher_LauncherNative_nativePollJavaAction(JNIEnv *env, jclass cls) {
    (void)cls;
    pthread_mutex_lock(&s_ui_mtx);
    jstring js = (*env)->NewStringUTF(env, s_queued_action);
    s_queued_action[0] = '\0';
    pthread_mutex_unlock(&s_ui_mtx);
    return js;
}
