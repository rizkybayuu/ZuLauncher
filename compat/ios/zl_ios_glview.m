#import "zl_ios_glview.h"
#import <AVFoundation/AVFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <OpenGLES/ES2/gl.h>
#import <OpenGLES/ES2/glext.h>
#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "../common/zc_android_pe_patcher.h"
#include "../common/zc_clay_gles.h"
#include "../common/zc_edition_caps.h"
#include "../common/zc_platform.h"
#include "../common/zc_vfs.h"
#include "../linux/zc_font_atlas_ft.h"
#include "../native_runtime/zc_aot_loader.h"
#include "../native_runtime/zc_native_blitter_inject.h"
#include "../native_runtime/zc_native_runner.h"
#include "zc_ios_audio.h"

#include "zl_extras.h"
#include "zl_featured.h"
#include "zl_fs.h"
#include "zl_luxor_synth.h"
#include "zl_migrator.h"
#include "zl_mo3_compress.h"
#include "zl_mod_installer.h"
#include "zl_repo_auth.h"
#include "zl_ui_state.h"
#include "zl_updater.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zc_installer.h"

#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static volatile int g_ios_app_background = 0;

#define ZL_IOS_BOOKMARK_KEY @"ZlSavedZumaFolderBookmark"
#define ZL_IOS_MAX_FRAME_PIXELS (1920u * 1080u)

typedef NS_ENUM(NSInteger, ZlIosPickerMode) {
    ZL_PICK_NONE = 0,
    ZL_PICK_ZUMA_DIR = 1,
    ZL_PICK_MOD_UNIFIED = 2,
    ZL_PICK_ZC_FILE = 3,
    ZL_PICK_LUXOR_DIR = 4,
    ZL_PICK_LUXOR_MJZ = 5,
    ZL_PICK_ZULUXER_FILE = 6
};

@interface ZlRedirectDelegate : NSObject <NSURLSessionTaskDelegate>
@property (nonatomic, copy) NSString *origHost;
@end

@implementation ZlRedirectDelegate
- (void)URLSession:(NSURLSession *)session
              task:(NSURLSessionTask *)task
willPerformHTTPRedirection:(NSHTTPURLResponse *)response
        newRequest:(NSURLRequest *)request
 completionHandler:(void (^)(NSURLRequest * _Nullable))completionHandler {
    (void)session; (void)task; (void)response;
    if (request.URL.host && self.origHost &&
        [request.URL.host caseInsensitiveCompare:self.origHost] != NSOrderedSame) {
        NSMutableURLRequest *sanitized = [request mutableCopy];
        [sanitized setValue:nil forHTTPHeaderField:@"Authorization"];
        [sanitized setValue:nil forHTTPHeaderField:@"PRIVATE-TOKEN"];
        completionHandler(sanitized);
        return;
    }
    completionHandler(request);
}
@end

static __weak ZlIosGLView *g_active_view = nil;
static ZlIosPickerMode g_picker_mode = ZL_PICK_NONE;
static NSURL *g_scoped_url = nil;
static NSMutableArray<NSURL *> *g_extra_scoped_urls = nil;

static ZlUiState       s_ui;
static pthread_mutex_t s_ui_mtx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool   s_dirty = true;
static volatile bool   s_worker_active = false;

static float           s_ptr_x = 0.0f;
static float           s_ptr_y = 0.0f;
static bool            s_ptr_down = false;
static bool            s_clicked_pending = false;
static float           s_wheel_dy = 0.0f;

static volatile int    g_in_game_mode = 0;
static volatile int    g_emu_stop = 0;
static volatile int    g_emu_running = 0;
static ZcNativeRunner  g_runner;
static pthread_t       g_emu_thread;
static pthread_mutex_t g_runner_mtx = PTHREAD_MUTEX_INITIALIZER;
static uint32_t       *g_frame_rgba = NULL;
static uint32_t        g_frame_w = 0, g_frame_h = 0;
static uint64_t        g_frame_id = 0;

typedef enum {
    WORK_NONE = 0,
    WORK_SETUP_SEPARATE,
    WORK_INSTALL_ZC,
    WORK_INSTALL_ZULUXER,
    WORK_UPD_ZC,
    WORK_INSTALL_FEATURED,
    WORK_COMPRESS_MO3
} ZlIosWorkKind;

typedef struct {
    ZlIosWorkKind kind;
    char game_root[ZL_PATH_MAX];
    ZlZcInstallOpts zc_opts;
    ZlRepoAuth auth_copy;
    ZlUpdateCheckResult upd_copy;
    ZlFeaturedEntry feat_entry;
    char compress_mod_name[256];
} ZlIosWorkerArgs;

typedef struct {
    int  kind; /* 1=verify auth, 2=check updates, 3=check zupather, 4=refresh catalog */
    int  prov;
    char game_root[ZL_PATH_MAX];
    char token_input[512];
    ZlRepoAuth auth_copy;
} ZlIosAsyncArgs;

typedef struct {
    char game_root[ZL_PATH_MAX];
    char mod_dir[ZL_PATH_MAX];
    char patch_dir[ZL_PATH_MAX];
    char userdata_dir[ZL_PATH_MAX];
    int  no_ztl;
} ZlIosEmuArgs;

static uint32_t ios_music_load_file(const char *p, int loop, void *ud) { (void)ud; return zc_audio_music_load_file(p, loop, NULL); }
static uint32_t ios_music_load_mem(const void *d, size_t s, int loop, void *ud) { (void)ud; return zc_audio_music_load_mem(d, s, loop, NULL); }
static void ios_music_play_ex(uint32_t h, int o, int r, int l, int u, int rst, void *ud) { (void)ud; zc_audio_music_play_ex(h, o, r, l, u, rst); }
static void ios_music_set_pos(uint32_t h, int o, int r, void *ud) { (void)ud; zc_audio_music_set_pos(h, o, r); }
static void ios_music_stop(uint32_t h, void *ud) { (void)ud; zc_audio_music_stop(h); }
static void ios_music_pause(uint32_t h, void *ud) { (void)ud; zc_audio_music_pause(h); }
static void ios_music_resume(uint32_t h, void *ud) { (void)ud; zc_audio_music_resume(h); }
static void ios_music_free(uint32_t h, void *ud) { (void)ud; zc_audio_music_free(h); }
static void ios_music_set_attrs(uint32_t h, float v, int sv, float p, int sp, void *ud) { (void)ud; zc_audio_music_set_attrs(h, v, sv, p, sp); }
static int  ios_music_is_active(uint32_t h, void *ud) { (void)ud; return zc_audio_music_is_active(h); }
static void ios_music_global_vol(float v, void *ud) { (void)ud; zc_audio_music_set_global_volume(v); }
static void ios_music_global_pause(int p, void *ud) { (void)ud; zc_audio_music_set_global_pause(p); }
static int  ios_sfx_alloc_buf(void *ud) { (void)ud; return zc_audio_sfx_alloc_buf(); }
static void ios_sfx_upload(int b, const void *pcm, size_t sz, int rt, int ch, int bps, void *ud) { (void)ud; zc_audio_sfx_upload(b, pcm, sz, rt, ch, bps); }
static int  ios_sfx_alloc_voice(int b, int rt, void *ud) { (void)ud; return zc_audio_sfx_alloc_voice(b, rt); }
static void ios_sfx_play(int v, int l, void *ud) { (void)ud; zc_audio_sfx_play(v, l); }
static void ios_sfx_stop(int v, void *ud) { (void)ud; zc_audio_sfx_stop(v); }
static void ios_sfx_set_pos(int v, uint32_t fp, void *ud) { (void)ud; zc_audio_sfx_set_pos(v, fp); }
static void ios_sfx_set_vol(int v, float vol, void *ud) { (void)ud; zc_audio_sfx_set_vol(v, vol); }
static void ios_sfx_set_pan(int v, float pan, void *ud) { (void)ud; zc_audio_sfx_set_pan(v, pan); }
static void ios_sfx_set_freq(int v, int hz, void *ud) { (void)ud; zc_audio_sfx_set_freq(v, hz); }
static void ios_sfx_release(int v, void *ud) { (void)ud; zc_audio_sfx_release_voice(v); }
static int  ios_sfx_is_playing(int v, void *ud) { (void)ud; return zc_audio_sfx_is_playing(v); }

static int ios_save_file_dialog(const char *suggested_name, const char *title,
                                const char *def_ext, char *out_path, size_t out_cap, void *ud) {
    (void)title; (void)ud;
    if (!out_path || out_cap == 0) return 0;
    @autoreleasepool {
        NSString *raw = (suggested_name && suggested_name[0]) ? [NSString stringWithUTF8String:suggested_name] : @"trophy_card.jpg";
        NSString *base = [raw lastPathComponent];
        if (!base || base.length == 0) base = @"trophy_card.jpg";
        NSString *ext = (def_ext && def_ext[0]) ? [NSString stringWithUTF8String:def_ext] : @"";
        if (([ext caseInsensitiveCompare:@"jpg"] == NSOrderedSame || [ext caseInsensitiveCompare:@"jpeg"] == NSOrderedSame) &&
            ![[base lowercaseString] hasSuffix:@".jpg"] && ![[base lowercaseString] hasSuffix:@".jpeg"]) {
            base = [base stringByAppendingString:@".jpg"];
        }
        NSString *expDir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"zc_export"];
        [[NSFileManager defaultManager] createDirectoryAtPath:expDir withIntermediateDirectories:YES attributes:nil error:nil];
        NSString *dst = [expDir stringByAppendingPathComponent:base];
        const char *u = [dst UTF8String];
        if (!u || !u[0]) return 0;
        snprintf(out_path, out_cap, "%s", u);
        return 1;
    }
}

static void ios_save_file_committed(const char *staged_path, void *ud) {
    (void)ud;
    if (!staged_path || !staged_path[0]) return;
    NSString *pathStr = [NSString stringWithUTF8String:staged_path];
    if (!pathStr.length) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *vc = g_active_view ? [g_active_view valueForKey:@"hostVC"] : nil;
        if (!vc) return;
        NSURL *fileURL = [NSURL fileURLWithPath:pathStr];
        if (@available(iOS 14.0, *)) {
            UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc] initForExportingURLs:@[fileURL] asCopy:YES];
            [vc presentViewController:picker animated:YES completion:nil];
        } else {
            UIActivityViewController *avc = [[UIActivityViewController alloc] initWithActivityItems:@[fileURL] applicationActivities:nil];
            [vc presentViewController:avc animated:YES completion:nil];
        }
    });
}

static void ios_present_cb(void *ud) {
    (void)ud;
    /* Handled at end of renderTick via presentRenderbuffer:GL_RENDERBUFFER */
}

static void ios_log_cb(const char *msg, void *ctx) {
    (void)ctx;
    if (!msg) return;
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_push_log(&s_ui, msg);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

static void ios_patcher_log_bridge(const char *msg) {
    ios_log_cb(msg, NULL);
}

static void apply_header_line(NSMutableURLRequest *req, const char *line, NSString *fallbackName) {
    if (!line || !line[0]) return;
    NSString *s = [NSString stringWithUTF8String:line];
    NSRange colon = [s rangeOfString:@":"];
    if (colon.location != NSNotFound) {
        NSString *name = [[s substringToIndex:colon.location] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        NSString *val = [[s substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if (name.length > 0) {
            [req setValue:val forHTTPHeaderField:name];
        }
    } else if (fallbackName.length > 0) {
        [req setValue:[s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] forHTTPHeaderField:fallbackName];
    }
}

static bool ios_req_mem(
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
    if (!url || !out_body || !out_len) return false;

    @autoreleasepool {
        NSURL *nsurl = [NSURL URLWithString:[NSString stringWithUTF8String:url]];
        if (!nsurl) return false;
        NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:nsurl
                                                           cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                       timeoutInterval:20.0];
        [req setValue:@"ZuLauncher/0.2.3" forHTTPHeaderField:@"User-Agent"];
        if (accept_hdr && accept_hdr[0]) {
            apply_header_line(req, accept_hdr, @"Accept");
        } else {
            [req setValue:@"application/vnd.github+json" forHTTPHeaderField:@"Accept"];
        }
        apply_header_line(req, auth_hdr, @"Authorization");

        NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.timeoutIntervalForRequest = 20.0;
        cfg.timeoutIntervalForResource = 30.0;
        ZlRedirectDelegate *del = [[ZlRedirectDelegate alloc] init];
        del.origHost = nsurl.host;
        NSURLSession *session = [NSURLSession sessionWithConfiguration:cfg delegate:del delegateQueue:nil];

        __block NSData *respData = nil;
        __block NSHTTPURLResponse *httpResp = nil;
        __block NSError *respErr = nil;
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        NSURLSessionDataTask *task = [session dataTaskWithRequest:req completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            respData = data;
            if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
                httpResp = (NSHTTPURLResponse *)response;
            }
            respErr = error;
            dispatch_semaphore_signal(sem);
        }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(32 * NSEC_PER_SEC)));
        [session finishTasksAndInvalidate];

        long code = httpResp ? (long)httpResp.statusCode : 0;
        if (out_http_code) *out_http_code = code;
        if (respErr || !httpResp) return false;

        if (code >= 200 && code < 300 && respData) {
            size_t n = (size_t)respData.length;
            char *buf = (char *)malloc(n + 1u);
            if (!buf) return false;
            if (n > 0) memcpy(buf, respData.bytes, n);
            buf[n] = '\0';
            *out_body = buf;
            *out_len = n;
            return true;
        }
        if (code >= 400 && code < 600) {
            *out_body = strdup("");
            *out_len = 0;
            return true;
        }
        return false;
    }
}

static bool ios_dl_file(
    const char *url,
    const char *auth_hdr,
    const char *accept_hdr,
    const char *dst_path,
    long *out_http_code,
    void *ctx
) {
    (void)ctx;
    if (out_http_code) *out_http_code = 0;
    if (!url || !dst_path) return false;

    @autoreleasepool {
        NSURL *nsurl = [NSURL URLWithString:[NSString stringWithUTF8String:url]];
        if (!nsurl) return false;
        NSMutableURLRequest *req = [NSMutableURLRequest requestWithURL:nsurl
                                                           cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                       timeoutInterval:20.0];
        [req setValue:@"ZuLauncher/0.2.3" forHTTPHeaderField:@"User-Agent"];
        apply_header_line(req, accept_hdr, @"Accept");
        apply_header_line(req, auth_hdr, @"Authorization");

        NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.timeoutIntervalForRequest = 20.0;
        cfg.timeoutIntervalForResource = 120.0;
        ZlRedirectDelegate *del = [[ZlRedirectDelegate alloc] init];
        del.origHost = nsurl.host;
        NSURLSession *session = [NSURLSession sessionWithConfiguration:cfg delegate:del delegateQueue:nil];

        __block NSHTTPURLResponse *httpResp = nil;
        __block NSError *respErr = nil;
        __block BOOL movedOk = NO;
        NSString *dstStr = [NSString stringWithUTF8String:dst_path];
        NSURL *dstURL = [NSURL fileURLWithPath:dstStr];
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        NSURLSessionDownloadTask *task = [session downloadTaskWithRequest:req completionHandler:^(NSURL *location, NSURLResponse *response, NSError *error) {
            if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
                httpResp = (NSHTTPURLResponse *)response;
            }
            respErr = error;
            if (!error && location && httpResp && httpResp.statusCode >= 200 && httpResp.statusCode < 300) {
                NSFileManager *fm = [NSFileManager defaultManager];
                [fm createDirectoryAtURL:[dstURL URLByDeletingLastPathComponent] withIntermediateDirectories:YES attributes:nil error:nil];
                [fm removeItemAtURL:dstURL error:nil];
                movedOk = [fm moveItemAtURL:location toURL:dstURL error:nil];
            }
            dispatch_semaphore_signal(sem);
        }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(125 * NSEC_PER_SEC)));
        [session finishTasksAndInvalidate];

        if (out_http_code && httpResp) *out_http_code = (long)httpResp.statusCode;
        return (!respErr && movedOk && zl_file_exists(dst_path));
    }
}

static const ZlHttpTransport s_ios_http = {
    .request_mem = ios_req_mem,
    .download_file = ios_dl_file,
    .ctx = NULL
};

static bool ios_http_get(const char *url, char **out_body, size_t *out_len, void *ctx) {
    long code = 0;
    bool ok = ios_req_mem(url, NULL, "Accept: application/vnd.github+json", &code, out_body, out_len, ctx);
    return ok && code >= 200 && code < 300;
}

static bool ios_http_download(const char *url, const char *dst_path, void *ctx) {
    long code = 0;
    bool ok = ios_dl_file(url, NULL, NULL, dst_path, &code, ctx);
    return ok && code >= 200 && code < 300;
}

static bool ios_run_zc_patcher(const char *pkg_or_exe_path, const char *assets_dir, const char *stage_dir,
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
    p.logger = ios_patcher_log_bridge;

    zc_android_patch_result_t res;
    memset(&res, 0, sizeof(res));
    bool ok = zc_android_patch_game(&p, &res);
    if (!ok && res.message[0]) {
        ios_log_cb(res.message, NULL);
    }
    if (ok && opts->is_zuluxer) {
        ok = zl_luxor_synth_apply(stage_dir, opts->luxor_path, ios_patcher_log_bridge);
        if (!ok) ios_log_cb("[ERROR] Luxor asset synthesis failed (data.mjz).", NULL);
    }
    return ok;
}

static void *async_task_main(void *arg) {
    ZlIosAsyncArgs *aa = (ZlIosAsyncArgs *)arg;
    if (aa->kind == 1) {
        char st[160] = { 0 }, dt[256] = { 0 };
        bool ok = zl_repo_auth_verify(&aa->auth_copy, aa->prov,
                                      aa->token_input[0] ? aa->token_input : NULL,
                                      &s_ios_http, st, sizeof(st), dt, sizeof(dt));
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
        zl_check_all_updates(aa->game_root, &aa->auth_copy, &s_ios_http, &res);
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
        zl_check_zupather(aa->game_root, &aa->auth_copy, &s_ios_http, &zp);
        pthread_mutex_lock(&s_ui_mtx);
        s_ui.zupather = zp;
        s_ui.zupather.checking = false;
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    } else if (aa->kind == 4) {
        ZlFeaturedCatalog cat;
        zl_featured_fetch_online(aa->game_root, &s_ios_http, &cat);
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

static void spawn_ios_async_locked(int kind, int prov) {
    ZlIosAsyncArgs *aa = (ZlIosAsyncArgs *)calloc(1, sizeof(ZlIosAsyncArgs));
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
    ZlIosWorkerArgs *wa = (ZlIosWorkerArgs *)arg;
    bool ok = false;
    ZlZcPlatformHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.http_get = ios_http_get;
    hooks.http_download = ios_http_download;
    hooks.run_patcher = ios_run_zc_patcher;
    hooks.http = &s_ios_http;
    hooks.auth = &wa->auth_copy;

    if (wa->kind == WORK_SETUP_SEPARATE) {
        ok = zl_migrate_root_to_extras(wa->game_root, NULL, NULL, ios_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZC) {
        ok = zl_install_zucompleluxe(wa->game_root, &wa->zc_opts, &hooks, ios_log_cb, NULL);
    } else if (wa->kind == WORK_UPD_ZC) {
        ok = zl_apply_zucompleluxe_update(wa->game_root, &wa->upd_copy, &wa->auth_copy, &hooks, ios_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_ZULUXER) {
        ok = zl_install_zuluxer(wa->game_root, &wa->zc_opts, &hooks, ios_log_cb, NULL);
    } else if (wa->kind == WORK_INSTALL_FEATURED) {
        ok = zl_featured_install_entry(wa->game_root, &wa->feat_entry, &wa->auth_copy, &s_ios_http, &hooks, ios_log_cb, NULL);
    } else if (wa->kind == WORK_COMPRESS_MO3) {
        char mod_dir[ZL_PATH_MAX], mo3_p[ZL_PATH_MAX];
        snprintf(mod_dir, sizeof(mod_dir), "%s/%s/%s", wa->game_root, ZL_MODS_REL, wa->compress_mod_name);
        if (!zl_resolve_ci_file(mod_dir, "music/zuma.mo3", mo3_p, sizeof(mo3_p))) {
            ios_log_cb("[INFO] No music/zuma.mo3 found in this mod.", NULL);
            ok = false;
        } else {
            ZlMo3CompressStats cs;
            memset(&cs, 0, sizeof(cs));
            ok = zl_mo3_compress_file_in_place(mo3_p, &cs, ios_log_cb, NULL);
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

static void start_worker_locked(ZlIosWorkKind kind, const char *title) {
    if (s_worker_active) return;
    ZlIosWorkerArgs *wa = (ZlIosWorkerArgs *)calloc(1, sizeof(ZlIosWorkerArgs));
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

/* Pure-POSIX synchronous fault capture (no private Darwin register structs) */
static _Thread_local sigjmp_buf g_ios_emu_fault_jmp;
static _Thread_local volatile sig_atomic_t g_ios_emu_fault_armed = 0;
static _Thread_local volatile sig_atomic_t g_ios_emu_fault_sig = 0;
static _Thread_local volatile uintptr_t g_ios_emu_fault_addr = 0;
static _Thread_local volatile int g_ios_emu_fault_si_code = 0;
static struct sigaction g_ios_prev_sa[4];
static const int g_ios_fault_sigs[4] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL };
static pthread_once_t g_ios_sig_once = PTHREAD_ONCE_INIT;

static void ios_emu_fault_sigaction(int sig, siginfo_t *si, void *ucontext) {
    uintptr_t faddr = si ? (uintptr_t)si->si_addr : 0u;
    int fcode = si ? si->si_code : 0;
    if (g_ios_emu_fault_armed) {
        g_ios_emu_fault_armed = 0;
        g_ios_emu_fault_sig = sig;
        g_ios_emu_fault_addr = faddr;
        g_ios_emu_fault_si_code = fcode;
        siglongjmp(g_ios_emu_fault_jmp, 1);
    }
    for (int i = 0; i < 4; ++i) {
        if (g_ios_fault_sigs[i] == sig) {
            if ((g_ios_prev_sa[i].sa_flags & SA_SIGINFO) && g_ios_prev_sa[i].sa_sigaction) {
                g_ios_prev_sa[i].sa_sigaction(sig, si, ucontext);
                return;
            }
            if (g_ios_prev_sa[i].sa_handler != SIG_DFL && g_ios_prev_sa[i].sa_handler != SIG_IGN) {
                g_ios_prev_sa[i].sa_handler(sig);
                return;
            }
            break;
        }
    }
    struct sigaction dfl;
    memset(&dfl, 0, sizeof(dfl));
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(sig, &dfl, NULL);
    raise(sig);
}

static void ios_install_emu_fault_handlers_once(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = ios_emu_fault_sigaction;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    for (int i = 0; i < 4; ++i) {
        sigaction(g_ios_fault_sigs[i], &sa, &g_ios_prev_sa[i]);
    }
}

static void ios_present_crash_alert(NSString *title, NSString *body) {
    NSString *safeTitle = (title && title.length > 0) ? title : @"Zuma Deluxe - Fatal Error";
    NSString *safeBody = (body && body.length > 0) ? body : @"An unexpected fatal error occurred.";
    dispatch_async(dispatch_get_main_queue(), ^{
        UIView *v = g_active_view;
        UIViewController *root = v.window.rootViewController;
        while (root.presentedViewController) {
            root = root.presentedViewController;
        }
        if (!root) return;
        UIAlertController *alert = [UIAlertController alertControllerWithTitle:safeTitle
                                                                       message:safeBody
                                                                preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction actionWithTitle:@"Copy Crash Log"
                                                  style:UIAlertActionStyleDefault
                                                handler:^(__unused UIAlertAction *action) {
            UIPasteboard.generalPasteboard.string = safeBody;
        }]];
        [alert addAction:[UIAlertAction actionWithTitle:@"Close"
                                                  style:UIAlertActionStyleCancel
                                                handler:nil]];
        [root presentViewController:alert animated:YES completion:nil];
    });
}

static void *ios_emu_main(void *arg) {
    ZlIosEmuArgs *ea = (ZlIosEmuArgs *)arg;

    zc_vfs_set_suppress_zumatest_log(ea->no_ztl ? 1 : 0);
    zc_vfs_set_overlay_layers(ea->mod_dir, ea->patch_dir, ea->userdata_dir);
    zc_vfs_invalidate_cache();

    char exe_path[ZL_PATH_MAX] = {0};
    if (!zc_vfs_resolve_file(ea->game_root, "Zuma.exe", exe_path, sizeof(exe_path)) &&
        !zc_vfs_resolve_file(ea->game_root, "popcapgame1.exe", exe_path, sizeof(exe_path))) {
        snprintf(exe_path, sizeof(exe_path), "%s/Zuma.exe", ea->game_root);
    }

    NSString *caches = [NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES) firstObject];
    NSString *aotDir = [caches stringByAppendingPathComponent:@"ZuLauncher/aot"];
    [[NSFileManager defaultManager] createDirectoryAtPath:aotDir withIntermediateDirectories:YES attributes:nil error:nil];
    zc_aot_loader_set_cache_dir([aotDir UTF8String]);

    zc_audio_engine_init(NULL);
    pthread_mutex_lock(&g_runner_mtx);
    int rc = zc_native_runner_init(&g_runner, exe_path, ea->game_root, 0);
    if (rc == 0) {
        ZcNativeAudioCallbacks acb;
        memset(&acb, 0, sizeof(acb));
        acb.on_music_load_file = ios_music_load_file;
        acb.on_music_load_mem = ios_music_load_mem;
        acb.on_music_play_ex = ios_music_play_ex;
        acb.on_music_set_pos = ios_music_set_pos;
        acb.on_music_stop = ios_music_stop;
        acb.on_music_pause = ios_music_pause;
        acb.on_music_resume = ios_music_resume;
        acb.on_music_free = ios_music_free;
        acb.on_music_set_attrs = ios_music_set_attrs;
        acb.on_music_is_active = ios_music_is_active;
        acb.on_music_set_global_volume = ios_music_global_vol;
        acb.on_music_set_global_pause = ios_music_global_pause;
        acb.on_sfx_alloc_buf = ios_sfx_alloc_buf;
        acb.on_sfx_upload = ios_sfx_upload;
        acb.on_sfx_alloc_voice = ios_sfx_alloc_voice;
        acb.on_sfx_play = ios_sfx_play;
        acb.on_sfx_stop = ios_sfx_stop;
        acb.on_sfx_set_pos = ios_sfx_set_pos;
        acb.on_sfx_set_vol = ios_sfx_set_vol;
        acb.on_sfx_set_pan = ios_sfx_set_pan;
        acb.on_sfx_set_freq = ios_sfx_set_freq;
        acb.on_sfx_release = ios_sfx_release;
        acb.on_sfx_is_playing = ios_sfx_is_playing;
        zc_native_runner_set_audio_callbacks(&g_runner, &acb);
        ZcNativeSaveDialogCallbacks scb = { ios_save_file_dialog, ios_save_file_committed, NULL };
        zc_native_runner_set_save_dialog_callbacks(&g_runner, &scb);
    }
    pthread_mutex_unlock(&g_runner_mtx);

    if (rc != 0) {
        ZC_LOGE("ZuLauncherIOS", "zc_native_runner_init failed (rc=%d)", rc);
        ios_log_cb("[FAIL] Failed to launch Zuma.exe on iOS.", NULL);
        zc_vfs_set_overlay_layers("", "", "");
        zc_vfs_set_suppress_zumatest_log(0);
        g_in_game_mode = 0;
        g_emu_running = 0;
        free(ea);
        return NULL;
    }

    pthread_once(&g_ios_sig_once, ios_install_emu_fault_handlers_once);
    stack_t ios_ss, ios_oss;
    memset(&ios_ss, 0, sizeof(ios_ss));
    memset(&ios_oss, 0, sizeof(ios_oss));
    void *ios_alt_mem = calloc(1, 65536u);
    int ios_alt_ok = 0;
    if (ios_alt_mem) {
        ios_ss.ss_sp = ios_alt_mem;
        ios_ss.ss_size = 65536u;
        ios_ss.ss_flags = 0;
        if (sigaltstack(&ios_ss, &ios_oss) == 0) {
            ios_alt_ok = 1;
        }
    }

    while (!g_emu_stop) {
        if (__atomic_load_n(&g_ios_app_background, __ATOMIC_ACQUIRE) && g_runner.shim.frames_presented > 0ULL) {
            usleep(30000u);
            continue;
        }
        int sr = 0;
        if (sigsetjmp(g_ios_emu_fault_jmp, 1) == 0) {
            g_ios_emu_fault_armed = 1;
            sr = zc_native_runner_step(&g_runner, 250000ULL);
            g_ios_emu_fault_armed = 0;
        } else {
            g_ios_emu_fault_armed = 0;
            int fsig = (int)g_ios_emu_fault_sig;
            uintptr_t faddr = g_ios_emu_fault_addr;
            int fcode = (int)g_ios_emu_fault_si_code;
            const char *ftitle = "Fatal Native Fault";
            if (fsig == SIGSEGV)      ftitle = "Access Violation (SIGSEGV) (0xC0000005)";
            else if (fsig == SIGBUS)  ftitle = "Bus Error (SIGBUS)";
            else if (fsig == SIGFPE)  ftitle = "Arithmetic Exception (SIGFPE)";
            else if (fsig == SIGILL)  ftitle = "Illegal Instruction (SIGILL)";
            char fsummary[256];
            char fdetails[512];
            uintptr_t arena_base = (uintptr_t)g_runner.shim.arena.base;
            if (arena_base && faddr >= arena_base && faddr < arena_base + (uintptr_t)ZC_ARENA_SIZE) {
                uint32_t guest_va = (uint32_t)(faddr - arena_base);
                snprintf(fsummary, sizeof(fsummary),
                         "%s accessing unmapped/protected guest VA 0x%08X (EIP=0x%08X).",
                         ftitle, guest_va, g_runner.shim.main_cpu.eip);
                snprintf(fdetails, sizeof(fdetails),
                         "iOS signal=%d (si_code=%d) host_addr=0x%llX -> guest VA 0x%08X (last guest EIP=0x%08X).",
                         fsig, fcode, (unsigned long long)faddr, guest_va, g_runner.shim.main_cpu.eip);
            } else {
                snprintf(fsummary, sizeof(fsummary),
                         "%s at host address 0x%llX (last guest EIP=0x%08X).",
                         ftitle, (unsigned long long)faddr, g_runner.shim.main_cpu.eip);
                snprintf(fdetails, sizeof(fdetails),
                         "iOS signal=%d (si_code=%d) host_addr=0x%llX (last guest EIP=0x%08X).",
                         fsig, fcode, (unsigned long long)faddr, g_runner.shim.main_cpu.eip);
            }
            snprintf(g_runner.shim.stats.last_halt_reason,
                     sizeof(g_runner.shim.stats.last_halt_reason),
                     "%s", fsummary);
            g_runner.shim.stats.exit_code = (fsig == SIGSEGV) ? 0xC0000005u : (uint32_t)(128 + fsig);
            zc_win32_native_record_crash(&g_runner.shim, &g_runner.shim.main_cpu, ftitle, fsummary, fdetails);
            break;
        }
        if (sr != 0) break;
    }

    NSString *crashTitle = nil;
    NSString *crashBody = nil;
    if (g_runner.shim.crash_pending) {
        crashTitle = [NSString stringWithUTF8String:(g_runner.shim.crash_title[0] ? g_runner.shim.crash_title : "Fatal Error")];
        crashBody = [NSString stringWithUTF8String:(g_runner.shim.crash_text[0] ? g_runner.shim.crash_text : "An unexpected error occurred.")];
    }

    if (ios_alt_ok) {
        stack_t dis;
        memset(&dis, 0, sizeof(dis));
        dis.ss_flags = SS_DISABLE;
        sigaltstack(&dis, NULL);
    }
    free(ios_alt_mem);

    if (crashBody) {
        ios_present_crash_alert(crashTitle, crashBody);
    }

    pthread_mutex_lock(&g_runner_mtx);
    zc_native_runner_destroy(&g_runner);
    pthread_mutex_unlock(&g_runner_mtx);
    zc_audio_engine_shutdown();
    zc_vfs_set_overlay_layers("", "", "");
    zc_vfs_set_suppress_zumatest_log(0);
    g_in_game_mode = 0;
    g_emu_running = 0;
    s_dirty = true;
    free(ea);
    return NULL;
}

static void ios_open_url(const char *url) {
    if (!url || !url[0]) return;
    NSString *s = [NSString stringWithUTF8String:url];
    dispatch_async(dispatch_get_main_queue(), ^{
        NSURL *u = [NSURL URLWithString:s];
        if (u) [[UIApplication sharedApplication] openURL:u options:@{} completionHandler:nil];
    });
}

static void ios_present_picker(ZlIosPickerMode mode) {
    g_picker_mode = mode;
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *vc = g_active_view ? [g_active_view valueForKey:@"hostVC"] : nil;
        if (!vc) return;
        UIDocumentPickerViewController *picker = nil;
        if (mode == ZL_PICK_ZUMA_DIR || mode == ZL_PICK_LUXOR_DIR) {
            if (@available(iOS 14.0, *)) {
                picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeFolder] asCopy:NO];
            } else {
                picker = [[UIDocumentPickerViewController alloc] initWithDocumentTypes:@[@"public.folder"] inMode:UIDocumentPickerModeOpen];
            }
        } else if (mode == ZL_PICK_MOD_UNIFIED) {
            if (@available(iOS 14.0, *)) {
                picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeFolder, UTTypeArchive, UTTypeItem] asCopy:NO];
            } else {
                picker = [[UIDocumentPickerViewController alloc] initWithDocumentTypes:@[@"public.folder", @"public.item"] inMode:UIDocumentPickerModeOpen];
            }
        } else {
            if (@available(iOS 14.0, *)) {
                picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeItem] asCopy:NO];
            } else {
                picker = [[UIDocumentPickerViewController alloc] initWithDocumentTypes:@[@"public.item"] inMode:UIDocumentPickerModeOpen];
            }
        }
        picker.delegate = (id<UIDocumentPickerDelegate>)vc;
        [vc presentViewController:picker animated:YES completion:nil];
    });
}

static void ios_prompt_token_input(int prov) {
    NSString *title = (prov == ZL_PROV_GITLAB) ? @"GitLab Personal Access Token" : @"GitHub Personal Access Token";
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *vc = g_active_view ? [g_active_view valueForKey:@"hostVC"] : nil;
        if (!vc) return;
        UIAlertController *ac = [UIAlertController alertControllerWithTitle:title message:nil preferredStyle:UIAlertControllerStyleAlert];
        [ac addTextFieldWithConfigurationHandler:^(UITextField *tf) {
            tf.secureTextEntry = YES;
            tf.placeholder = @"Paste token...";
        }];
        [ac addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
        [ac addAction:[UIAlertAction actionWithTitle:@"Apply" style:UIAlertActionStyleDefault handler:^(UIAlertAction *a) {
            (void)a;
            const char *val = [ac.textFields.firstObject.text UTF8String];
            if (val) {
                pthread_mutex_lock(&s_ui_mtx);
                zl_ui_paste_token(&s_ui, val);
                s_dirty = true;
                pthread_mutex_unlock(&s_ui_mtx);
            }
        }]];
        [vc presentViewController:ac animated:YES completion:nil];
    });
}

static void dispatch_pending_action_locked(void) {
    ZlPlatformAction act = s_ui.pending_action;
    s_ui.pending_action = ZL_ACTION_NONE;
    if (act == ZL_ACTION_NONE) return;

    switch (act) {
        case ZL_ACTION_PICK_ZUMA_DIR:
            ios_present_picker(ZL_PICK_ZUMA_DIR);
            break;
        case ZL_ACTION_PICK_MOD_ARCHIVE:
        case ZL_ACTION_PICK_MOD_DIR:
        case ZL_ACTION_PICK_MOD_UNIFIED:
            ios_present_picker(ZL_PICK_MOD_UNIFIED);
            break;
        case ZL_ACTION_PICK_ZC_LOCAL_FILE:
            ios_present_picker(ZL_PICK_ZC_FILE);
            break;
        case ZL_ACTION_PICK_LUXOR_DIR:
            ios_present_picker(ZL_PICK_LUXOR_DIR);
            break;
        case ZL_ACTION_PICK_LUXOR_MJZ:
            ios_present_picker(ZL_PICK_LUXOR_MJZ);
            break;
        case ZL_ACTION_PICK_ZULUXER_LOCAL_FILE:
            ios_present_picker(ZL_PICK_ZULUXER_FILE);
            break;
        case ZL_ACTION_RUN_ZULUXER_INSTALL:
            s_ui.zlx_opts.is_zuluxer = true;
            start_worker_locked(WORK_INSTALL_ZULUXER, "Installing ZuLuxer...");
            break;
        case ZL_ACTION_COMPRESS_MOD_MO3:
            start_worker_locked(WORK_COMPRESS_MO3, "Compressing music (.mo3)...");
            break;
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
                ios_open_url(s_ui.pending_url);
            } else if (s_ui.updates.launcher.html_url[0]) {
                ios_open_url(s_ui.updates.launcher.html_url);
            }
            break;
        case ZL_ACTION_VERIFY_REPO_AUTH:
            spawn_ios_async_locked(1, s_ui.pending_prov);
            break;
        case ZL_ACTION_DISCONNECT_REPO:
            zl_repo_auth_disconnect(&s_ui.auth, s_ui.pending_prov);
            s_ui.repo_token_input[0] = '\0';
            snprintf(s_ui.repo_status[s_ui.pending_prov], 160, "Not Connected");
            snprintf(s_ui.repo_detail[s_ui.pending_prov], 256, "Disconnected. Tap Token box or Paste to reconnect.");
            break;
        case ZL_ACTION_PASTE_TOKEN: {
            NSString *clip = [UIPasteboard generalPasteboard].string;
            if (clip && clip.length > 0) {
                zl_ui_paste_token(&s_ui, [clip UTF8String]);
                s_dirty = true;
            }
            break;
        }
        case ZL_ACTION_PROMPT_TOKEN_INPUT:
            ios_prompt_token_input(s_ui.pending_prov);
            break;
        case ZL_ACTION_CHECK_UPDATES:
            spawn_ios_async_locked(2, 0);
            break;
        case ZL_ACTION_CHECK_ZUPATHER:
            spawn_ios_async_locked(3, 0);
            break;
        case ZL_ACTION_REFRESH_CATALOG:
            spawn_ios_async_locked(4, 0);
            break;
        case ZL_ACTION_INSTALL_FEATURED:
            start_worker_locked(WORK_INSTALL_FEATURED, "Installing partnered package...");
            break;
        case ZL_ACTION_COPY_LOG: {
            char buf[32768];
            buf[0] = '\0';
            zl_ui_format_all_logs(&s_ui, buf, sizeof(buf));
            if (buf[0]) {
                NSString *s = [NSString stringWithUTF8String:buf];
                if (s) [UIPasteboard generalPasteboard].string = s;
            }
            break;
        }
        case ZL_ACTION_LAUNCH_GAME: {
            if (g_emu_running) break;
            ZlIosEmuArgs *ea = (ZlIosEmuArgs *)calloc(1, sizeof(ZlIosEmuArgs));
            if (!ea) break;
            snprintf(ea->game_root, sizeof(ea->game_root), "%s", s_ui.game_root);
            if (s_ui.cfg.selected_mod[0]) {
                snprintf(ea->mod_dir, sizeof(ea->mod_dir), "%s/%s/%s", s_ui.game_root, ZL_MODS_REL, s_ui.cfg.selected_mod);
            }
            if (s_ui.cfg.selected_patch[0]) {
                snprintf(ea->patch_dir, sizeof(ea->patch_dir), "%s/%s/%s", s_ui.game_root, ZL_PATCH_REL, s_ui.cfg.selected_patch);
                zl_prune_patch_non_engine_files(s_ui.game_root, ea->patch_dir, NULL, NULL);
                zl_sanitize_patch_resources_extra(s_ui.game_root, ea->patch_dir);
            }
            zl_resolve_userdata_dir(s_ui.game_root, &s_ui.cfg, ea->userdata_dir, sizeof(ea->userdata_dir));
            zl_mkdir_p(ea->userdata_dir);
            ea->no_ztl = (s_ui.report.has_zumatest_log && !s_ui.cfg.use_zumatest_log) ? 1 : 0;

            g_emu_stop = 0;
            g_emu_running = 1;
            g_in_game_mode = 1;
            if (pthread_create(&g_emu_thread, NULL, ios_emu_main, ea) == 0) {
                pthread_detach(g_emu_thread);
            } else {
                free(ea);
                g_emu_running = 0;
                g_in_game_mode = 0;
            }
            break;
        }
        default:
            break;
    }
}

static void load_bundled_app_icon_rgba(void) {
    NSString *iconPath = [[[NSBundle mainBundle] resourcePath] stringByAppendingPathComponent:@"assets/zulauncher.png"];
    UIImage *img = [UIImage imageWithContentsOfFile:iconPath];
    if (!img || !img.CGImage) return;
    CGImageRef cg = img.CGImage;
    size_t w = CGImageGetWidth(cg);
    size_t h = CGImageGetHeight(cg);
    if (w == 0 || h == 0 || w > 512 || h > 512) return;
    uint8_t *rgba = (uint8_t *)calloc(w * h * 4u, 1);
    if (!rgba) return;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(rgba, w, h, 8, w * 4u, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), cg);
        CGContextRelease(ctx);
        zc_clay_gles_set_app_icon_rgba(rgba, (int)w, (int)h);
    }
    free(rgba);
}

static const char *kQuadVert =
    "attribute vec2 aPos;\nattribute vec2 aUv;\nvarying vec2 vUv;\n"
    "void main(){ vUv = aUv; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
static const char *kQuadFrag =
    "precision mediump float;\nvarying vec2 vUv;\nuniform sampler2D uTex;\n"
    "void main(){ gl_FragColor = texture2D(uTex, vUv); }\n";

static GLuint compile_gl_shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    return s;
}

static const NSTimeInterval kIosLongPressSec     = 0.42;
static const NSTimeInterval kIosMultiTapMaxSec   = 0.45;
static const NSTimeInterval kIosTapDragWindowSec = 0.32;
static const NSTimeInterval kIosTapMaxDurSec     = 0.28;
static const NSTimeInterval kIosClickHoldSec     = 0.05;
static const CGFloat        kIosSingleSlopPt     = 14.0;
static const CGFloat        kIosMultiSlopPt      = 18.0;
static const CGFloat        kIosTapDragSlopPt    = 36.0;

static void ios_trigger_haptic(BOOL medium) {
    if (@available(iOS 10.0, *)) {
        UIImpactFeedbackGenerator *gen = [[UIImpactFeedbackGenerator alloc]
            initWithStyle:(medium ? UIImpactFeedbackStyleMedium : UIImpactFeedbackStyleLight)];
        [gen impactOccurred];
    }
}

@interface ZlIosGLView () <UIKeyInput>
@property (nonatomic, strong) EAGLContext *glCtx;
@property (nonatomic, strong) CADisplayLink *displayLink;
@property (nonatomic, assign) GLuint fbo;
@property (nonatomic, assign) GLuint rbo;
@property (nonatomic, assign) GLint fbW;
@property (nonatomic, assign) GLint fbH;
@property (nonatomic, assign) GLuint quadProg;
@property (nonatomic, assign) GLuint gameTex;
@property (nonatomic, weak) UIViewController *hostVC;
@property (nonatomic, strong) UIButton *exitBtn;
@property (nonatomic, strong) UIButton *swapBtn;
@property (nonatomic, assign) BOOL gestureActive;
@property (nonatomic, assign) NSInteger maxPointers;
@property (nonatomic, assign) BOOL singleMoved;
@property (nonatomic, assign) BOOL multiDragged;
@property (nonatomic, assign) BOOL longPressFired;
@property (nonatomic, assign) BOOL touchDragging;
@property (nonatomic, assign) BOOL twoFingerActive;
@property (nonatomic, assign) BOOL twoFingerMoved;
@property (nonatomic, assign) NSTimeInterval gestureStartSec;
@property (nonatomic, assign) NSTimeInterval lastSingleTapUpSec;
@property (nonatomic, assign) CGPoint lastSingleTapPt;
@property (nonatomic, assign) CGPoint singleAnchorPt;
@property (nonatomic, assign) CGPoint multiAnchorPt;
@property (nonatomic, assign) float twoFingerStartY;
@property (nonatomic, assign) float twoFingerLastY;
@property (nonatomic, assign) float twoFingerScrollAccum;
@property (nonatomic, assign) float twoFingerMidLx;
@property (nonatomic, assign) float twoFingerMidLy;
@property (nonatomic, assign) int32_t lastGx;
@property (nonatomic, assign) int32_t lastGy;
@property (nonatomic, assign) int32_t multiGx;
@property (nonatomic, assign) int32_t multiGy;
@property (nonatomic, assign) uint32_t pendingClickUpMsg;
@property (nonatomic, assign) int32_t pendingClickUpGx;
@property (nonatomic, assign) int32_t pendingClickUpGy;
@property (nonatomic, assign) uint64_t pendingClickUpGen;
@property (nonatomic, strong) NSTimer *longPressTimer;
@property (nonatomic, strong) NSTimer *multiLongPressTimer;
@property (nonatomic, assign) uint32_t lastLayoutFrameW;
@property (nonatomic, assign) uint32_t lastLayoutFrameH;
@property (nonatomic, assign) BOOL lastTextInputActive;
@end

@implementation ZlIosGLView

+ (Class)layerClass {
    return [CAEAGLLayer class];
}

- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        g_active_view = self;
        self.multipleTouchEnabled = YES;
        if (!g_extra_scoped_urls) g_extra_scoped_urls = [NSMutableArray array];

        CAEAGLLayer *layer = (CAEAGLLayer *)self.layer;
        layer.opaque = YES;
        layer.drawableProperties = @{
            kEAGLDrawablePropertyRetainedBacking: @NO,
            kEAGLDrawablePropertyColorFormat: kEAGLColorFormatRGBA8
        };
        self.contentScaleFactor = [UIScreen mainScreen].scale;
        self.glCtx = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES2];
        [EAGLContext setCurrentContext:self.glCtx];

        glGenFramebuffers(1, &_fbo);
        glGenRenderbuffers(1, &_rbo);
        glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
        glBindRenderbuffer(GL_RENDERBUFFER, _rbo);
        [self.glCtx renderbufferStorage:GL_RENDERBUFFER fromDrawable:layer];
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, _rbo);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &_fbW);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &_fbH);

        GLuint vs = compile_gl_shader(GL_VERTEX_SHADER, kQuadVert);
        GLuint fs = compile_gl_shader(GL_FRAGMENT_SHADER, kQuadFrag);
        _quadProg = glCreateProgram();
        glAttachShader(_quadProg, vs);
        glAttachShader(_quadProg, fs);
        glBindAttribLocation(_quadProg, 0, "aPos");
        glBindAttribLocation(_quadProg, 1, "aUv");
        glLinkProgram(_quadProg);
        glDeleteShader(vs);
        glDeleteShader(fs);
        glGenTextures(1, &_gameTex);

        if (!g_frame_rgba) {
            g_frame_rgba = (uint32_t *)calloc(ZL_IOS_MAX_FRAME_PIXELS, sizeof(uint32_t));
        }

        zc_clay_gles_set_ios_present_cb(ios_present_cb, (__bridge void *)self);
        zc_clay_gles_init_ios(_fbW, _fbH, (float)self.contentScaleFactor);
        NSString *fontDir = [[[NSBundle mainBundle] resourcePath] stringByAppendingPathComponent:@"assets/fonts"];
        zc_font_atlas_init_ft([fontDir UTF8String]);
        load_bundled_app_icon_rgba();

        NSString *docs = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES) firstObject];
        NSString *appSup = [[NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES) firstObject]
                            stringByAppendingPathComponent:@"ZuLauncher"];
        [[NSFileManager defaultManager] createDirectoryAtPath:appSup withIntermediateDirectories:YES attributes:nil error:nil];

        NSString *defDir = docs;
        NSData *bm = [[NSUserDefaults standardUserDefaults] dataForKey:ZL_IOS_BOOKMARK_KEY];
        if (bm) {
            BOOL stale = NO;
            NSURL *restored = [NSURL URLByResolvingBookmarkData:bm options:0 relativeToURL:nil
                                            bookmarkDataIsStale:&stale error:nil];
            if (restored && [restored startAccessingSecurityScopedResource]) {
                g_scoped_url = restored;
                defDir = restored.path;
            }
        }

        pthread_mutex_lock(&s_ui_mtx);
        zl_ui_init(&s_ui, [defDir UTF8String]);
        zl_repo_auth_init(&s_ui.auth, [appSup UTF8String]);
        s_ui.has_storage_perm = true;
        if (@available(iOS 13.0, *)) {
            zl_ui_set_system_dark(&s_ui, self.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark);
        }
        if (s_ui.cfg.auto_update_mode > 0) {
            s_ui.updates.checking = true;
            spawn_ios_async_locked(2, 0);
        }
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);

        _exitBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        [_exitBtn setTitle:@"Menu" forState:UIControlStateNormal];
        [_exitBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        _exitBtn.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.55];
        _exitBtn.layer.cornerRadius = 8.0;
        _exitBtn.frame = CGRectMake(14, 14, 68, 34);
        _exitBtn.hidden = YES;
        [_exitBtn addTarget:self action:@selector(onTapExitGame) forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:_exitBtn];

        _swapBtn = [UIButton buttonWithType:UIButtonTypeSystem];
        [_swapBtn setTitle:@"Swap" forState:UIControlStateNormal];
        [_swapBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
        _swapBtn.backgroundColor = [UIColor colorWithRed:0.15 green:0.45 blue:0.85 alpha:0.75];
        _swapBtn.layer.cornerRadius = 28.0;
        _swapBtn.hidden = YES;
        [_swapBtn addTarget:self action:@selector(onTapSwapBall) forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:_swapBtn];
    }
    return self;
}

- (void)setPresentationController:(UIViewController *)vc {
    self.hostVC = vc;
}

- (void)layoutSubviews {
    [super layoutSubviews];
    if (!self.glCtx) return;
    [EAGLContext setCurrentContext:self.glCtx];
    glBindRenderbuffer(GL_RENDERBUFFER, _rbo);
    [self.glCtx renderbufferStorage:GL_RENDERBUFFER fromDrawable:(CAEAGLLayer *)self.layer];
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &_fbW);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &_fbH);
    zc_clay_gles_resize(_fbW, _fbH, (float)self.contentScaleFactor);
    [self layoutGameOverlayButtons];
    s_dirty = true;
}

- (void)dealloc {
    [self cancelLongPressTimers];
    [self flushPendingClickUp];
}

- (void)cancelLongPressTimers {
    if (_longPressTimer) {
        [_longPressTimer invalidate];
        _longPressTimer = nil;
    }
    if (_multiLongPressTimer) {
        [_multiLongPressTimer invalidate];
        _multiLongPressTimer = nil;
    }
}

- (void)flushPendingClickUp {
    if (_pendingClickUpMsg != 0) {
        uint32_t msg = _pendingClickUpMsg;
        int32_t gx = _pendingClickUpGx;
        int32_t gy = _pendingClickUpGy;
        _pendingClickUpMsg = 0;
        _pendingClickUpGen++;
        zc_native_runner_push_mouse(&g_runner, gx, gy, msg, 0u);
    }
}

- (void)fireGameMouseClickDown:(uint32_t)downMsg downFlags:(uint32_t)downFlags upMsg:(uint32_t)upMsg x:(int32_t)gx y:(int32_t)gy {
    [self flushPendingClickUp];
    zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0200u /* WM_MOUSEMOVE */, 0u);
    zc_native_runner_push_mouse(&g_runner, gx, gy, downMsg, downFlags);
    _pendingClickUpMsg = upMsg;
    _pendingClickUpGx = gx;
    _pendingClickUpGy = gy;
    uint64_t gen = ++_pendingClickUpGen;
    __weak typeof(self) weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(kIosClickHoldSec * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        __strong typeof(weakSelf) ss = weakSelf;
        if (!ss || ss->_pendingClickUpGen != gen || ss->_pendingClickUpMsg == 0) return;
        uint32_t um = ss->_pendingClickUpMsg;
        int32_t ux = ss->_pendingClickUpGx;
        int32_t uy = ss->_pendingClickUpGy;
        ss->_pendingClickUpMsg = 0;
        if (g_in_game_mode) {
            zc_native_runner_push_mouse(&g_runner, ux, uy, um, 0u);
        }
    });
}

- (void)releaseTouchDragIfActive {
    if (_touchDragging) {
        _touchDragging = NO;
        zc_native_runner_push_mouse(&g_runner, _lastGx, _lastGy, 0x0202u /* WM_LBUTTONUP */, 0u);
    }
}

- (void)layoutGameOverlayButtons {
    CGFloat bw = self.bounds.size.width;
    CGFloat bh = self.bounds.size.height;
    if (bw <= 0.0 || bh <= 0.0) return;
    CGFloat gw = (CGFloat)(g_frame_w > 0 ? g_frame_w : 640u);
    CGFloat gh = (CGFloat)(g_frame_h > 0 ? g_frame_h : 480u);
    CGFloat ga = gw / gh;
    CGFloat sa = bw / bh;
    CGFloat rw = (sa > ga) ? (bh * ga) : bw;
    CGFloat ox = (bw - rw) * 0.5;
    if (ox >= 72.0) {
        _exitBtn.frame = CGRectMake(8.0, 10.0, 58.0, 28.0);
    } else {
        _exitBtn.frame = CGRectMake(bw - 64.0, bh - 34.0, 56.0, 26.0);
    }
    _swapBtn.frame = CGRectMake(bw - 68.0, bh - 98.0, 54.0, 54.0);
    _lastLayoutFrameW = g_frame_w;
    _lastLayoutFrameH = g_frame_h;
}

- (void)onGameSingleLongPress:(NSTimer *)timer {
    (void)timer;
    _longPressTimer = nil;
    if (!g_in_game_mode || !_gestureActive || _maxPointers != 1 || _singleMoved || _longPressFired || _touchDragging) {
        return;
    }
    _longPressFired = YES;
    _lastSingleTapUpSec = 0.0;
    ios_trigger_haptic(YES);
    [self fireGameMouseClickDown:0x0204u /* WM_RBUTTONDOWN */ downFlags:2u upMsg:0x0205u /* WM_RBUTTONUP */ x:_lastGx y:_lastGy];
}

- (void)onGameMultiLongPress:(NSTimer *)timer {
    (void)timer;
    _multiLongPressTimer = nil;
    if (!g_in_game_mode || !_gestureActive || _maxPointers != 2 || _multiDragged || _longPressFired) {
        return;
    }
    _longPressFired = YES;
    _lastSingleTapUpSec = 0.0;
    ios_trigger_haptic(YES);
    [self fireGameMouseClickDown:0x0207u /* WM_MBUTTONDOWN */ downFlags:0x0010u upMsg:0x0208u /* WM_MBUTTONUP */ x:_multiGx y:_multiGy];
}

- (void)onUiSingleLongPress:(NSTimer *)timer {
    (void)timer;
    _longPressTimer = nil;
    if (g_in_game_mode || !_gestureActive || _singleMoved || _twoFingerActive || _longPressFired) {
        return;
    }
    _longPressFired = YES;
    float sc = zc_clay_gles_ui_scale();
    if (sc < 0.5f) sc = 1.0f;
    float lx = (float)(_singleAnchorPt.x * self.contentScaleFactor) / sc;
    float ly = (float)(_singleAnchorPt.y * self.contentScaleFactor) / sc;
    ios_trigger_haptic(YES);
    pthread_mutex_lock(&s_ui_mtx);
    s_ptr_down = false;
    s_clicked_pending = false;
    zl_ui_handle_pointer_up(&s_ui);
    zl_ui_handle_right_click(&s_ui, lx, ly);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

- (void)onTapExitGame {
    g_emu_stop = 1;
    zc_native_runner_request_stop(&g_runner);
}

- (void)onTapSwapBall {
    if (g_in_game_mode) {
        zc_native_runner_push_mouse(&g_runner, 320, 240, 0x0204u /* WM_RBUTTONDOWN */, 2u);
        zc_native_runner_push_mouse(&g_runner, 320, 240, 0x0205u /* WM_RBUTTONUP */, 0u);
    }
}

- (void)applyPickedURL:(NSURL *)url {
    if (!url) return;
    ZlIosPickerMode mode = g_picker_mode;
    g_picker_mode = ZL_PICK_NONE;

    if (mode == ZL_PICK_ZUMA_DIR) {
        if (g_scoped_url) {
            [g_scoped_url stopAccessingSecurityScopedResource];
            g_scoped_url = nil;
        }
        if ([url startAccessingSecurityScopedResource]) {
            g_scoped_url = url;
            NSData *bm = [url bookmarkDataWithOptions:NSURLBookmarkCreationMinimalBookmark
                       includingResourceValuesForKeys:nil relativeToURL:nil error:nil];
            if (bm) {
                [[NSUserDefaults standardUserDefaults] setObject:bm forKey:ZL_IOS_BOOKMARK_KEY];
            }
        }
        const char *path = [url.path UTF8String];
        if (path && path[0]) {
            pthread_mutex_lock(&s_ui_mtx);
            zl_ui_set_game_dir(&s_ui, path);
            s_dirty = true;
            pthread_mutex_unlock(&s_ui_mtx);
        }
    } else if (mode == ZL_PICK_MOD_UNIFIED) {
        if ([url startAccessingSecurityScopedResource]) {
            [g_extra_scoped_urls addObject:url];
        }
        const char *path = [url.path UTF8String];
        if (path && path[0]) {
            pthread_mutex_lock(&s_ui_mtx);
            zl_ui_begin_mod_source(&s_ui, path);
            s_dirty = true;
            pthread_mutex_unlock(&s_ui_mtx);
        }
    } else if (mode == ZL_PICK_ZC_FILE) {
        if ([url startAccessingSecurityScopedResource]) {
            [g_extra_scoped_urls addObject:url];
        }
        const char *path = [url.path UTF8String];
        if (path && path[0]) {
            pthread_mutex_lock(&s_ui_mtx);
            s_ui.zc_opts.from_local_file = true;
            snprintf(s_ui.zc_opts.local_pkg_path, sizeof(s_ui.zc_opts.local_pkg_path), "%s", path);
            s_dirty = true;
            pthread_mutex_unlock(&s_ui_mtx);
        }
    } else if (mode == ZL_PICK_LUXOR_DIR || mode == ZL_PICK_LUXOR_MJZ) {
        if ([url startAccessingSecurityScopedResource]) {
            [g_extra_scoped_urls addObject:url];
        }
        const char *path = [url.path UTF8String];
        if (path && path[0]) {
            pthread_mutex_lock(&s_ui_mtx);
            snprintf(s_ui.zlx_opts.luxor_path, sizeof(s_ui.zlx_opts.luxor_path), "%s", path);
            s_dirty = true;
            pthread_mutex_unlock(&s_ui_mtx);
        }
    } else if (mode == ZL_PICK_ZULUXER_FILE) {
        if ([url startAccessingSecurityScopedResource]) {
            [g_extra_scoped_urls addObject:url];
        }
        const char *path = [url.path UTF8String];
        if (path && path[0]) {
            pthread_mutex_lock(&s_ui_mtx);
            s_ui.zlx_opts.from_local_file = true;
            snprintf(s_ui.zlx_opts.local_pkg_path, sizeof(s_ui.zlx_opts.local_pkg_path), "%s", path);
            s_dirty = true;
            pthread_mutex_unlock(&s_ui_mtx);
        }
    }
}

- (void)startDisplayLoop {
    if (_displayLink) return;
    _displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(renderTick)];
    [_displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

- (void)stopDisplayLoop {
    [_displayLink invalidate];
    _displayLink = nil;
}

- (void)handleAppDidEnterBackground {
    [self cancelLongPressTimers];
    if (g_in_game_mode) {
        [self releaseTouchDragIfActive];
    }
    __atomic_store_n(&g_ios_app_background, 1, __ATOMIC_RELEASE);
    zc_audio_set_app_paused(1);
    if (g_in_game_mode) zc_native_runner_request_gameplay_pause(&g_runner);
    [self stopDisplayLoop];
    if (self.glCtx) {
        [EAGLContext setCurrentContext:self.glCtx];
        glFinish();
    }
}

- (void)handleAppWillEnterForeground {
    __atomic_store_n(&g_ios_app_background, 0, __ATOMIC_RELEASE);
    zc_audio_set_app_paused(0);
    [self startDisplayLoop];
}

- (void)renderGameFrame {
    uint32_t nw = 0, nh = 0;
    uint64_t nid = g_frame_id;
    if (zc_native_runner_copy_frame(&g_runner, g_frame_rgba, ZL_IOS_MAX_FRAME_PIXELS, &nw, &nh, &nid) == 0 &&
        nw > 0 && nh > 0) {
        g_frame_w = nw;
        g_frame_h = nh;
        g_frame_id = nid;
        if (_lastLayoutFrameW != nw || _lastLayoutFrameH != nh) {
            [self layoutGameOverlayButtons];
        }
        glBindTexture(GL_TEXTURE_2D, _gameTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)nw, (GLsizei)nh, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_frame_rgba);
    }
    glViewport(0, 0, _fbW, _fbH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (g_frame_w > 0 && g_frame_h > 0) {
        float ga = (float)g_frame_w / (float)g_frame_h;
        float sa = (float)_fbW / (float)(_fbH > 0 ? _fbH : 1);
        float sx = (sa > ga) ? (ga / sa) : 1.0f;
        float sy = (sa > ga) ? 1.0f : (sa / ga);
        float verts[] = {
            -sx, -sy, 0.0f, 1.0f,
             sx, -sy, 1.0f, 1.0f,
            -sx,  sy, 0.0f, 0.0f,
             sx,  sy, 1.0f, 0.0f
        };
        glUseProgram(_quadProg);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, _gameTex);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, verts);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, verts + 2);
        glEnableVertexAttribArray(1);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

- (void)renderTick {
    [EAGLContext setCurrentContext:self.glCtx];
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, _rbo);

    BOOL inGame = (g_in_game_mode != 0);
    _exitBtn.hidden = !inGame;
    _swapBtn.hidden = !(inGame && zc_native_runner_is_in_gameplay(&g_runner));

    if (inGame) {
        [self renderGameFrame];
    } else {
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
            Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, 1.0f / 60.0f);

            Clay_BeginLayout();
            zl_ui_build_clay_tree(&s_ui, lw, lh, s_ptr_x, s_ptr_y, s_ptr_down || clk, wdy);
            Clay_RenderCommandArray cmds = Clay_EndLayout(1.0f / 60.0f);
            if (zl_ui_sync_scroll_metrics(&s_ui)) s_dirty = true;
            zc_clay_gles_render_commands(cmds);
            zc_clay_gles_end_frame();
            dispatch_pending_action_locked();
        }
        BOOL textActive = (!g_in_game_mode &&
                           (s_ui.modal == ZL_MODAL_RENAME_ITEM ||
                            s_ui.modal == ZL_MODAL_GITHUB ||
                            s_ui.modal == ZL_MODAL_GITLAB));
        pthread_mutex_unlock(&s_ui_mtx);
        if (textActive && !_lastTextInputActive) {
            [self becomeFirstResponder];
        } else if (!textActive && _lastTextInputActive) {
            [self resignFirstResponder];
        }
        _lastTextInputActive = textActive;
    }
    [self.glCtx presentRenderbuffer:GL_RENDERBUFFER];
}

- (void)mapTouchPoint:(CGPoint)pt toGuestX:(int32_t *)gx y:(int32_t *)gy {
    float bw = (float)self.bounds.size.width;
    float bh = (float)self.bounds.size.height;
    float gw = (float)(g_frame_w > 0 ? g_frame_w : 640);
    float gh = (float)(g_frame_h > 0 ? g_frame_h : 480);
    float ga = gw / gh, sa = bw / (bh > 0.0f ? bh : 1.0f);
    float rw = (sa > ga) ? (bh * ga) : bw;
    float rh = (sa > ga) ? bh : (bw / ga);
    float ox = (bw - rw) * 0.5f, oy = (bh - rh) * 0.5f;
    float nx = (float)(pt.x - ox) / (rw > 0.0f ? rw : 1.0f);
    float ny = (float)(pt.y - oy) / (rh > 0.0f ? rh : 1.0f);
    if (nx < 0.0f) nx = 0.0f; if (nx > 1.0f) nx = 1.0f;
    if (ny < 0.0f) ny = 0.0f; if (ny > 1.0f) ny = 1.0f;
    *gx = (int32_t)(nx * gw);
    *gy = (int32_t)(ny * gh);
}

- (BOOL)canBecomeFirstResponder {
    return YES;
}

- (BOOL)hasText {
    return YES;
}

- (UITextAutocorrectionType)autocorrectionType {
    return UITextAutocorrectionTypeNo;
}

- (UITextAutocapitalizationType)autocapitalizationType {
    return UITextAutocapitalizationTypeNone;
}

- (void)insertText:(NSString *)text {
    if (!text || g_in_game_mode) return;
    const char *utf8 = [text UTF8String];
    if (!utf8) return;
    pthread_mutex_lock(&s_ui_mtx);
    if ([text isEqualToString:@"\n"]) {
        zl_ui_on_key(&s_ui, 13, false);
    } else {
        zl_ui_on_text_input(&s_ui, utf8);
    }
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

- (void)deleteBackward {
    if (g_in_game_mode) return;
    pthread_mutex_lock(&s_ui_mtx);
    zl_ui_on_key(&s_ui, 8, false);
    s_dirty = true;
    pthread_mutex_unlock(&s_ui_mtx);
}

- (void)pressesBegan:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event {
    if (@available(iOS 13.4, *)) {
        BOOL handled = NO;
        for (UIPress *p in presses) {
            UIKey *k = p.key;
            if (!k) continue;
            if (!g_in_game_mode) {
                pthread_mutex_lock(&s_ui_mtx);
                if (k.keyCode == UIKeyboardHIDUsageKeyboardDeleteOrBackspace) {
                    zl_ui_on_key(&s_ui, 8, false); handled = YES; s_dirty = true;
                } else if (k.keyCode == UIKeyboardHIDUsageKeyboardReturnOrEnter ||
                           k.keyCode == UIKeyboardHIDUsageKeypadEnter) {
                    zl_ui_on_key(&s_ui, 13, false); handled = YES; s_dirty = true;
                } else if (k.keyCode == UIKeyboardHIDUsageKeyboardEscape) {
                    zl_ui_on_key(&s_ui, 27, false); handled = YES; s_dirty = true;
                } else if (k.keyCode == UIKeyboardHIDUsageKeyboardUpArrow) {
                    zl_ui_handle_scroll_ex(&s_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(),
                                           zc_clay_gles_logical_w() * 0.5f, 0.0f, 1.5f, false);
                    handled = YES; s_dirty = true;
                } else if (k.keyCode == UIKeyboardHIDUsageKeyboardDownArrow) {
                    zl_ui_handle_scroll_ex(&s_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(),
                                           zc_clay_gles_logical_w() * 0.5f, 0.0f, -1.5f, false);
                    handled = YES; s_dirty = true;
                } else if ((k.modifierFlags & UIKeyModifierCommand) &&
                           [[k.charactersIgnoringModifiers lowercaseString] isEqualToString:@"v"]) {
                    zl_ui_on_key(&s_ui, 'V', true); handled = YES; s_dirty = true;
                } else if (!(k.modifierFlags & (UIKeyModifierCommand | UIKeyModifierControl | UIKeyModifierAlternate)) &&
                           (s_ui.modal == ZL_MODAL_RENAME_ITEM || s_ui.modal == ZL_MODAL_GITHUB || s_ui.modal == ZL_MODAL_GITLAB) &&
                           k.characters.length == 1) {
                    unichar ch = [k.characters characterAtIndex:0];
                    if (ch >= 0x20 && ch <= 0x7E) {
                        char buf[2] = { (char)ch, '\0' };
                        zl_ui_on_text_input(&s_ui, buf);
                        handled = YES; s_dirty = true;
                    }
                }
                pthread_mutex_unlock(&s_ui_mtx);
            }
        }
        if (handled) return;
    }
    [super pressesBegan:presses withEvent:event];
}

- (void)computeActiveTouchesMidpoint:(UIEvent *)event outPoint:(CGPoint *)outPt outCount:(NSInteger *)outCount {
    float sx = 0.0f, sy = 0.0f;
    NSInteger n = 0;
    for (UITouch *ut in event.allTouches) {
        if (ut.phase == UITouchPhaseEnded || ut.phase == UITouchPhaseCancelled) continue;
        CGPoint p = [ut locationInView:self];
        sx += (float)p.x;
        sy += (float)p.y;
        n++;
    }
    if (outCount) *outCount = n;
    if (outPt) *outPt = (n > 0) ? CGPointMake(sx / (float)n, sy / (float)n) : CGPointZero;
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    CGPoint mid; NSInteger activeCount = 0;
    [self computeActiveTouchesMidpoint:event outPoint:&mid outCount:&activeCount];
    NSTimeInterval now = CACurrentMediaTime();
    if (g_in_game_mode) {
        if (activeCount == 1) {
            [self cancelLongPressTimers];
            [self releaseTouchDragIfActive];
            UITouch *t = [touches anyObject];
            CGPoint pt = [t locationInView:self];
            int32_t gx = 0, gy = 0;
            [self mapTouchPoint:pt toGuestX:&gx y:&gy];
            _gestureActive = YES;
            _maxPointers = 1;
            _singleMoved = NO;
            _multiDragged = NO;
            _longPressFired = NO;
            _twoFingerActive = NO;
            _twoFingerMoved = NO;
            _gestureStartSec = now;
            _singleAnchorPt = pt;
            _lastGx = gx;
            _lastGy = gy;
            _multiGx = gx;
            _multiGy = gy;

            CGFloat tdx = pt.x - _lastSingleTapPt.x;
            CGFloat tdy = pt.y - _lastSingleTapPt.y;
            if (_lastSingleTapUpSec > 0.0
                && (now - _lastSingleTapUpSec <= kIosTapDragWindowSec)
                && (tdx * tdx + tdy * tdy <= kIosTapDragSlopPt * kIosTapDragSlopPt)) {
                [self flushPendingClickUp];
                _touchDragging = YES;
                _lastSingleTapUpSec = 0.0;
                zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0200u /* WM_MOUSEMOVE */, 0u);
                zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0201u /* WM_LBUTTONDOWN */, 1u);
                return;
            }
            zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0200u /* WM_MOUSEMOVE */, 0u);
            _longPressTimer = [NSTimer scheduledTimerWithTimeInterval:kIosLongPressSec
                                                               target:self
                                                             selector:@selector(onGameSingleLongPress:)
                                                             userInfo:nil
                                                              repeats:NO];
            return;
        }
        if (!_gestureActive) return;
        [self cancelLongPressTimers];
        [self releaseTouchDragIfActive];
        if (activeCount > _maxPointers) _maxPointers = activeCount;
        _lastSingleTapUpSec = 0.0;
        _twoFingerActive = YES;
        _multiAnchorPt = mid;
        _twoFingerStartY = (float)mid.y;
        _twoFingerLastY = (float)mid.y;
        _twoFingerScrollAccum = 0.0f;
        int32_t gx = 0, gy = 0;
        [self mapTouchPoint:mid toGuestX:&gx y:&gy];
        _multiGx = gx;
        _multiGy = gy;
        if (_maxPointers == 2 && !_multiDragged && !_longPressFired) {
            _multiLongPressTimer = [NSTimer scheduledTimerWithTimeInterval:kIosLongPressSec
                                                                    target:self
                                                                  selector:@selector(onGameMultiLongPress:)
                                                                  userInfo:nil
                                                                   repeats:NO];
        }
        return;
    } else {
        float sc = zc_clay_gles_ui_scale();
        if (sc < 0.5f) sc = 1.0f;
        if (activeCount >= 2) {
            [self cancelLongPressTimers];
            float mlx = (float)(mid.x * self.contentScaleFactor) / sc;
            float mly = (float)(mid.y * self.contentScaleFactor) / sc;
            pthread_mutex_lock(&s_ui_mtx);
            s_ptr_down = false;
            s_clicked_pending = false;
            zl_ui_handle_pointer_up(&s_ui);
            pthread_mutex_unlock(&s_ui_mtx);
            _gestureActive = YES;
            _twoFingerActive = YES;
            _twoFingerMoved = NO;
            _twoFingerStartY = (float)mid.y;
            _twoFingerLastY = (float)mid.y;
            _twoFingerMidLx = mlx;
            _twoFingerMidLy = mly;
            _gestureStartSec = now;
            return;
        }
        [self cancelLongPressTimers];
        UITouch *t = [touches anyObject];
        CGPoint pt = [t locationInView:self];
        float lx = (float)(pt.x * self.contentScaleFactor) / sc;
        float ly = (float)(pt.y * self.contentScaleFactor) / sc;
        _gestureActive = YES;
        _twoFingerActive = NO;
        _twoFingerMoved = NO;
        _singleMoved = NO;
        _longPressFired = NO;
        _singleAnchorPt = pt;
        pthread_mutex_lock(&s_ui_mtx);
        s_ptr_x = lx;
        s_ptr_y = ly;
        s_ptr_down = true;
        zl_ui_handle_pointer_down(&s_ui, lx, ly);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        _longPressTimer = [NSTimer scheduledTimerWithTimeInterval:kIosLongPressSec
                                                           target:self
                                                         selector:@selector(onUiSingleLongPress:)
                                                         userInfo:nil
                                                          repeats:NO];
        if (_lastTextInputActive) [self becomeFirstResponder];
    }
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if (g_in_game_mode) {
        if (!_gestureActive) return;
        CGPoint mid; NSInteger activeCount = 0;
        [self computeActiveTouchesMidpoint:event outPoint:&mid outCount:&activeCount];
        if (activeCount > _maxPointers) _maxPointers = activeCount;
        if (_touchDragging && activeCount == 1 && _maxPointers == 1) {
            UITouch *t = [touches anyObject];
            CGPoint pt = [t locationInView:self];
            int32_t gx = 0, gy = 0;
            [self mapTouchPoint:pt toGuestX:&gx y:&gy];
            _lastGx = gx;
            _lastGy = gy;
            zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0200u /* WM_MOUSEMOVE */, 1u);
            return;
        }
        if (_maxPointers == 1) {
            CGFloat dx = mid.x - _singleAnchorPt.x;
            CGFloat dy = mid.y - _singleAnchorPt.y;
            if (dx * dx + dy * dy > kIosSingleSlopPt * kIosSingleSlopPt) {
                _singleMoved = YES;
                [self cancelLongPressTimers];
            }
        } else {
            CGFloat dx = mid.x - _multiAnchorPt.x;
            CGFloat dy = mid.y - _multiAnchorPt.y;
            if (dx * dx + dy * dy > kIosMultiSlopPt * kIosMultiSlopPt) {
                _multiDragged = YES;
                [self cancelLongPressTimers];
            }
        }
        int32_t gx = 0, gy = 0;
        [self mapTouchPoint:mid toGuestX:&gx y:&gy];
        _lastGx = gx;
        _lastGy = gy;
        if (activeCount >= 2) {
            _multiGx = gx;
            _multiGy = gy;
        }
        if (activeCount == 2 && _maxPointers == 2) {
            float dy = (float)mid.y - _twoFingerLastY;
            _twoFingerLastY = (float)mid.y;
            if (_multiDragged && dy != 0.0f) {
                _twoFingerScrollAccum += dy * (120.0f / 24.0f);
                int32_t wheelDelta = (int32_t)_twoFingerScrollAccum;
                if (abs(wheelDelta) >= 8) {
                    _twoFingerScrollAccum -= (float)wheelDelta;
                    if (wheelDelta > 32767) wheelDelta = 32767;
                    if (wheelDelta < -32768) wheelDelta = -32768;
                    uint32_t wp = ((uint32_t)(uint16_t)(int16_t)wheelDelta) << 16;
                    zc_native_runner_push_mouse(&g_runner, _multiGx, _multiGy, 0x020Au /* WM_MOUSEWHEEL */, wp);
                }
                return;
            }
        }
        zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0200u /* WM_MOUSEMOVE */, 0u);
    } else {
        float sc = zc_clay_gles_ui_scale();
        if (sc < 0.5f) sc = 1.0f;
        if (_twoFingerActive) {
            CGPoint mid; NSInteger activeCount = 0;
            [self computeActiveTouchesMidpoint:event outPoint:&mid outCount:&activeCount];
            if (activeCount >= 2) {
                float dy = (float)mid.y - _twoFingerLastY;
                _twoFingerLastY = (float)mid.y;
                if (fabsf((float)mid.y - _twoFingerStartY) > 16.0f) {
                    _twoFingerMoved = YES;
                }
                if (_twoFingerMoved && dy != 0.0f) {
                    float mlx = (float)(mid.x * self.contentScaleFactor) / sc;
                    float dls = (dy * (float)self.contentScaleFactor / sc) * 0.05f;
                    pthread_mutex_lock(&s_ui_mtx);
                    zl_ui_handle_scroll_ex(&s_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(), mlx, 0.0f, dls, false);
                    s_dirty = true;
                    pthread_mutex_unlock(&s_ui_mtx);
                }
            }
            return;
        }
        UITouch *t = [touches anyObject];
        CGPoint pt = [t locationInView:self];
        CGPoint prev = [t previousLocationInView:self];
        CGFloat adx = pt.x - _singleAnchorPt.x;
        CGFloat ady = pt.y - _singleAnchorPt.y;
        if (adx * adx + ady * ady > kIosSingleSlopPt * kIosSingleSlopPt) {
            _singleMoved = YES;
            [self cancelLongPressTimers];
        }
        if (_longPressFired) return;
        float lx = (float)(pt.x * self.contentScaleFactor) / sc;
        float ly = (float)(pt.y * self.contentScaleFactor) / sc;
        float plx = (float)(prev.x * self.contentScaleFactor) / sc;
        float ply = (float)(prev.y * self.contentScaleFactor) / sc;
        float dx = -(lx - plx) * 0.04f;
        float dy = (ly - ply) * 0.05f;
        pthread_mutex_lock(&s_ui_mtx);
        s_ptr_x = lx;
        s_ptr_y = ly;
        if (s_ui.scroll_drag_kind != 0) {
            zl_ui_handle_pointer_move(&s_ui, lx, ly);
        } else if (dx != 0.0f || dy != 0.0f) {
            zl_ui_handle_scroll_ex(&s_ui, zc_clay_gles_logical_w(), zc_clay_gles_logical_h(), lx, dx, dy, false);
        }
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    }
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    CGPoint mid; NSInteger activeCount = 0;
    [self computeActiveTouchesMidpoint:event outPoint:&mid outCount:&activeCount];
    NSTimeInterval now = CACurrentMediaTime();
    if (g_in_game_mode) {
        [self cancelLongPressTimers];
        if (activeCount > 0) return;
        if (!_gestureActive) return;
        if (_touchDragging) {
            UITouch *t = [touches anyObject];
            CGPoint pt = [t locationInView:self];
            int32_t gx = 0, gy = 0;
            [self mapTouchPoint:pt toGuestX:&gx y:&gy];
            zc_native_runner_push_mouse(&g_runner, gx, gy, 0x0202u /* WM_LBUTTONUP */, 0u);
            _touchDragging = NO;
            _lastSingleTapUpSec = 0.0;
        } else if (!_longPressFired) {
            if (_maxPointers == 1) {
                UITouch *t = [touches anyObject];
                CGPoint pt = [t locationInView:self];
                int32_t gx = 0, gy = 0;
                [self mapTouchPoint:pt toGuestX:&gx y:&gy];
                _lastGx = gx;
                _lastGy = gy;
                [self fireGameMouseClickDown:0x0201u /* WM_LBUTTONDOWN */ downFlags:1u upMsg:0x0202u /* WM_LBUTTONUP */ x:gx y:gy];
                if (!_singleMoved && (now - _gestureStartSec <= kIosTapMaxDurSec)) {
                    _lastSingleTapUpSec = now;
                    _lastSingleTapPt = pt;
                } else {
                    _lastSingleTapUpSec = 0.0;
                }
            } else {
                _lastSingleTapUpSec = 0.0;
                if (_maxPointers == 2 && !_multiDragged && (now - _gestureStartSec <= kIosMultiTapMaxSec)) {
                    ios_trigger_haptic(NO);
                    [self fireGameMouseClickDown:0x0204u /* WM_RBUTTONDOWN */ downFlags:2u upMsg:0x0205u /* WM_RBUTTONUP */ x:_multiGx y:_multiGy];
                } else if (_maxPointers >= 3 && !_multiDragged && (now - _gestureStartSec <= kIosMultiTapMaxSec)) {
                    ios_trigger_haptic(YES);
                    [self fireGameMouseClickDown:0x0207u /* WM_MBUTTONDOWN */ downFlags:0x0010u upMsg:0x0208u /* WM_MBUTTONUP */ x:_multiGx y:_multiGy];
                }
            }
        } else {
            _lastSingleTapUpSec = 0.0;
        }
        _gestureActive = NO;
        _maxPointers = 0;
        _singleMoved = NO;
        _multiDragged = NO;
        _longPressFired = NO;
        _twoFingerActive = NO;
        _twoFingerMoved = NO;
    } else {
        if (_twoFingerActive) {
            if (activeCount == 0) {
                if (!_twoFingerMoved && (now - _gestureStartSec <= kIosMultiTapMaxSec)) {
                    ios_trigger_haptic(NO);
                    pthread_mutex_lock(&s_ui_mtx);
                    zl_ui_handle_right_click(&s_ui, _twoFingerMidLx, _twoFingerMidLy);
                    s_dirty = true;
                    pthread_mutex_unlock(&s_ui_mtx);
                }
                _twoFingerActive = NO;
                _twoFingerMoved = NO;
                _gestureActive = NO;
            }
            return;
        }
        [self cancelLongPressTimers];
        UITouch *t = [touches anyObject];
        CGPoint pt = [t locationInView:self];
        float sc = zc_clay_gles_ui_scale();
        if (sc < 0.5f) sc = 1.0f;
        pthread_mutex_lock(&s_ui_mtx);
        s_ptr_x = (float)(pt.x * self.contentScaleFactor) / sc;
        s_ptr_y = (float)(pt.y * self.contentScaleFactor) / sc;
        s_ptr_down = false;
        if (!_longPressFired) {
            if (!_singleMoved && s_ui.scroll_drag_kind == 0) {
                s_clicked_pending = true;
            }
            zl_ui_handle_pointer_up(&s_ui);
        }
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
        _gestureActive = NO;
        _singleMoved = NO;
        _longPressFired = NO;
    }
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    (void)event;
    (void)touches;
    [self cancelLongPressTimers];
    if (g_in_game_mode) {
        [self releaseTouchDragIfActive];
        _lastSingleTapUpSec = 0.0;
    } else {
        pthread_mutex_lock(&s_ui_mtx);
        s_ptr_down = false;
        s_clicked_pending = false;
        zl_ui_handle_pointer_up(&s_ui);
        s_dirty = true;
        pthread_mutex_unlock(&s_ui_mtx);
    }
    _gestureActive = NO;
    _maxPointers = 0;
    _singleMoved = NO;
    _multiDragged = NO;
    _longPressFired = NO;
    _twoFingerActive = NO;
    _twoFingerMoved = NO;
}

@end
