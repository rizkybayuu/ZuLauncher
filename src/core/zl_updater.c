#define _POSIX_C_SOURCE 200809L
#include "zl_updater.h"
#include "zl_archive.h"
#include "zl_extras.h"
#include "zl_version.h"
#include "zl_zip.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

static bool ci_contains_u(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < nl && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nl) return true;
    }
    return false;
}

static bool ci_ends_u(const char *s, const char *suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    if (sl < fl) return false;
    return zl_stricmp(s + sl - fl, suf) == 0;
}

ZlTargetOs zl_current_target_os(void) {
#ifdef _WIN32
    return ZL_TARGET_OS_WINDOWS;
#elif defined(__ANDROID__)
    return ZL_TARGET_OS_ANDROID;
#elif defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS
    return ZL_TARGET_OS_IOS;
#elif defined(__APPLE__)
    return ZL_TARGET_OS_MACOS;
#else
    return ZL_TARGET_OS_LINUX;
#endif
}

int zl_compare_semver(const char *a, const char *b) {
    int va[8] = { 0 }, vb[8] = { 0 };
    const char *pa = a ? a : "";
    const char *pb = b ? b : "";
    if (*pa == 'v' || *pa == 'V') pa++;
    if (*pb == 'v' || *pb == 'V') pb++;

    int na = 0, nb = 0;
    while (*pa && na < 8) {
        if (isdigit((unsigned char)*pa)) {
            int val = 0;
            while (isdigit((unsigned char)*pa)) {
                val = val * 10 + (*pa - '0');
                pa++;
            }
            va[na++] = val;
        } else if (*pa == '.') {
            pa++;
        } else {
            break;
        }
    }
    while (*pb && nb < 8) {
        if (isdigit((unsigned char)*pb)) {
            int val = 0;
            while (isdigit((unsigned char)*pb)) {
                val = val * 10 + (*pb - '0');
                pb++;
            }
            vb[nb++] = val;
        } else if (*pb == '.') {
            pb++;
        } else {
            break;
        }
    }
    int n = na > nb ? na : nb;
    for (int i = 0; i < n; ++i) {
        if (va[i] < vb[i]) return -1;
        if (va[i] > vb[i]) return 1;
    }
    return 0;
}

static int score_asset_name(
    const char *name,
    ZlTargetApp app,
    bool want_lite,
    ZlTargetOs os_kind,
    bool for_zc_assets_unpack
) {
    if (!name || !name[0]) return -1;
    if (ci_ends_u(name, ".asc") || ci_ends_u(name, ".sig") ||
        ci_contains_u(name, "sha256") || ci_contains_u(name, "keys.asc")) {
        return -1;
    }

    if (app == ZL_APP_ZUCOMPLELUXE || app == ZL_APP_ZULUXER) {
        if (app == ZL_APP_ZUCOMPLELUXE) {
            bool has_lite = ci_contains_u(name, "-lite");
            if (has_lite != want_lite) return -1;
        }
        if (for_zc_assets_unpack) {
            if (os_kind == ZL_TARGET_OS_WINDOWS) {
                if (ci_contains_u(name, "windows") && ci_ends_u(name, ".zip")) return 130;
                if (ci_ends_u(name, ".exe")) return 125;
            } else if (os_kind == ZL_TARGET_OS_ANDROID) {
                if (ci_ends_u(name, ".apk")) return 130;
                if (ci_contains_u(name, "android") && ci_ends_u(name, ".zip")) return 125;
            } else if (os_kind == ZL_TARGET_OS_IOS) {
                if (ci_ends_u(name, ".ipa")) return 130;
                if (ci_contains_u(name, "ios") && ci_ends_u(name, ".zip")) return 125;
            } else if (os_kind == ZL_TARGET_OS_MACOS) {
                if (ci_contains_u(name, "macos") && (ci_ends_u(name, ".tar.gz") || ci_ends_u(name, ".zip"))) return 130;
            } else {
                if (ci_contains_u(name, "linux") && ci_ends_u(name, ".tar.gz")) return 130;
                if (ci_ends_u(name, ".appimage")) return 125;
                if (ci_contains_u(name, "linux") && ci_ends_u(name, ".zip")) return 120;
            }
            if (ci_ends_u(name, ".apk")) return 95;
            if (ci_contains_u(name, "android") && ci_ends_u(name, ".zip")) return 90;
            if (ci_contains_u(name, "windows") && ci_ends_u(name, ".zip")) return 85;
            if (ci_ends_u(name, ".exe")) return 80;
            if (ci_contains_u(name, "linux") && (ci_ends_u(name, ".tar.gz") || ci_ends_u(name, ".appimage"))) return 75;
            if (ci_contains_u(name, "macos") && (ci_ends_u(name, ".tar.gz") || ci_ends_u(name, ".zip"))) return 75;
            if (ci_ends_u(name, ".ipa")) return 70;
            return -1;
        }
    }

    if (os_kind == ZL_TARGET_OS_WINDOWS) {
        if (ci_contains_u(name, "windows") && ci_ends_u(name, ".zip")) return 120;
        if (ci_ends_u(name, ".zip") && !ci_contains_u(name, "android") && !ci_contains_u(name, "linux") && !ci_contains_u(name, "mac")) return 100;
        if (ci_ends_u(name, ".exe")) return 90;
    } else if (os_kind == ZL_TARGET_OS_ANDROID) {
        if (ci_ends_u(name, ".apk")) return 120;
        if (ci_contains_u(name, "android") && ci_ends_u(name, ".zip")) return 110;
    } else if (os_kind == ZL_TARGET_OS_IOS) {
        if (ci_ends_u(name, ".ipa")) return 125;
        if (ci_contains_u(name, "ios") && ci_ends_u(name, ".zip")) return 105;
    } else if (os_kind == ZL_TARGET_OS_MACOS) {
        if (ci_contains_u(name, "macos") && (ci_ends_u(name, ".tar.gz") || ci_ends_u(name, ".zip"))) {
            int sc = ci_ends_u(name, ".tar.gz") ? 120 : 110;
            if (ci_contains_u(name, "universal")) sc += 4;
#if defined(__aarch64__)
            else if (ci_contains_u(name, "arm64")) sc += 6;
#elif defined(__x86_64__)
            else if (ci_contains_u(name, "x86_64")) sc += 6;
#endif
            return sc;
        }
    } else {
        if (ci_contains_u(name, "linux") && ci_ends_u(name, ".tar.gz")) return 120;
        if (ci_ends_u(name, ".appimage")) return 110;
        if (ci_contains_u(name, "linux") && ci_ends_u(name, ".zip")) return 95;
    }
    return -1;
}

static bool extract_json_str_at(const char *pos, char *out, size_t cap) {
    if (!pos || *pos != '"') return false;
    pos++;
    size_t o = 0;
    while (*pos && *pos != '"') {
        if (*pos == '\\' && pos[1]) {
            pos++;
            char c = *pos;
            if (c == 'n') c = ' ';
            else if (c == 'r' || c == 't') c = ' ';
            if (o + 1 < cap) out[o++] = c;
            pos++;
        } else {
            if (o + 1 < cap) out[o++] = *pos;
            pos++;
        }
    }
    out[o] = '\0';
    return o > 0;
}

/* Scan backward briefly inside the enclosing JSON asset object (before "uploader":{...}) for its "url" key. */
static void find_preceding_asset_api_url(const char *base, const char *match, char *out_url, size_t cap) {
    if (!out_url || cap == 0) return;
    out_url[0] = '\0';
    size_t back = (size_t)(match - base);
    if (back > 1400) back = 1400;
    const char *win_start = match - back;
    /* Find the latest "\"url\":" containing "/releases/assets/" before browser_download_url */
    const char *best = NULL;
    const char *p = win_start;
    while (p < match && (p = strstr(p, "\"url\"")) != NULL && p < match) {
        const char *q = p + 5;
        while (*q == ' ' || *q == '\t' || *q == ':') q++;
        char val[1024];
        if (extract_json_str_at(q, val, sizeof(val)) && strstr(val, "/releases/assets/") != NULL) {
            best = q;
        }
        p += 5;
    }
    if (best) {
        extract_json_str_at(best, out_url, cap);
    }
}

bool zl_parse_release_json(
    const char *json,
    int provider,
    ZlTargetApp app,
    bool want_lite,
    ZlTargetOs os_kind,
    bool for_zc_assets_unpack,
    ZlReleaseInfo *out
) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->provider = provider;
    if (!json || !json[0]) return false;

    if (!zl_json_get_str(json, "tag_name", out->tag, sizeof(out->tag)) || !out->tag[0]) {
        return false;
    }
    out->has_release = true;
    out->network_ok = true;

    zl_json_get_str(json, "name", out->title, sizeof(out->title));
    if (!zl_json_get_str(json, "html_url", out->html_url, sizeof(out->html_url))) {
        /* GitLab puts web url inside _links.self or releases URL */
        zl_json_get_str(json, "self", out->html_url, sizeof(out->html_url));
    }

    char raw_body[1024] = { 0 };
    const char *body_key = (provider == ZL_PROV_GITLAB) ? "description" : "body";
    if (zl_json_get_str(json, body_key, raw_body, sizeof(raw_body))) {
        size_t o = 0;
        for (size_t i = 0; raw_body[i] && o + 4 < sizeof(out->notes); ++i) {
            char c = raw_body[i];
            if (c == '\n' || c == '\r') c = ' ';
            if (c == '#' || c == '*') continue;
            if (c == ' ' && o > 0 && out->notes[o - 1] == ' ') continue;
            out->notes[o++] = c;
        }
        out->notes[o] = '\0';
        if (strlen(raw_body) > sizeof(out->notes) - 10 && o + 4 < sizeof(out->notes)) {
            strcpy(out->notes + o, "...");
        }
    }

    int best_score = -1;
    if (provider == ZL_PROV_GITHUB) {
        const char *p = json;
        while ((p = strstr(p, "\"browser_download_url\"")) != NULL) {
            const char *q = strchr(p + 22, '"');
            if (!q) break;
            char url[1024];
            if (extract_json_str_at(q, url, sizeof(url))) {
                const char *bn = zl_path_basename(url);
                int sc = score_asset_name(bn, app, want_lite, os_kind, for_zc_assets_unpack);
                if (sc > best_score) {
                    best_score = sc;
                    snprintf(out->browser_url, sizeof(out->browser_url), "%s", url);
                    snprintf(out->asset_name, sizeof(out->asset_name), "%s", bn);
                    find_preceding_asset_api_url(json, p, out->api_asset_url, sizeof(out->api_asset_url));
                }
            }
            p = q + 1;
        }
    } else {
        /* GitLab release links: prefer direct_asset_url / url under "links" */
        const char *links = strstr(json, "\"links\"");
        const char *scan = links ? links : json;
        const char *keys[2] = { "\"direct_asset_url\"", "\"url\"" };
        for (int ki = 0; ki < 2; ++ki) {
            const char *p = scan;
            while ((p = strstr(p, keys[ki])) != NULL) {
                const char *q = p + strlen(keys[ki]);
                while (*q == ' ' || *q == '\t' || *q == ':') q++;
                char url[1024];
                if (extract_json_str_at(q, url, sizeof(url))) {
                    const char *bn = zl_path_basename(url);
                    int sc = score_asset_name(bn, app, want_lite, os_kind, for_zc_assets_unpack);
                    if (sc > best_score) {
                        best_score = sc;
                        snprintf(out->browser_url, sizeof(out->browser_url), "%s", url);
                        snprintf(out->asset_name, sizeof(out->asset_name), "%s", bn);
                    }
                }
                p = q + 1;
            }
        }
    }

    return best_score >= 0 && out->browser_url[0] != '\0';
}

bool zl_zc_write_installed_meta(
    const char *game_root,
    const char *patch_slot,
    bool is_lite,
    const char *tag,
    bool full_game,
    int target_w,
    int target_h,
    bool official_spheres,
    const char *provider_str
) {
    if (!game_root || !game_root[0]) return false;
    const char *slot = (patch_slot && patch_slot[0]) ? patch_slot : (is_lite ? "ZuCompleluxe-lite" : "ZuCompleluxe");
    char pbase[ZL_PATH_MAX], pdir[ZL_PATH_MAX], meta_p[ZL_PATH_MAX];
    zl_path_join(pbase, sizeof(pbase), game_root, ZL_PATCH_REL);
    zl_path_join(pdir, sizeof(pdir), pbase, slot);
    if (!zl_mkdir_p(pdir)) return false;
    zl_path_join(meta_p, sizeof(meta_p), pdir, ".zl_zc_meta.ini");
    FILE *fp = fopen(meta_p, "w");
    if (!fp) return false;
    fprintf(fp,
        "edition=%s\n"
        "tag=%s\n"
        "full_game=%d\n"
        "target_w=%d\n"
        "target_h=%d\n"
        "official_spheres=%d\n"
        "provider=%s\n",
        is_lite ? "lite" : "full",
        (tag && tag[0]) ? tag : "",
        full_game ? 1 : 0,
        target_w > 0 ? target_w : (full_game ? 1200 : 640),
        target_h > 0 ? target_h : (full_game ? 675 : 480),
        official_spheres ? 1 : 0,
        (provider_str && provider_str[0]) ? provider_str : "local");
    fclose(fp);
    return true;
}

static bool read_meta_file(
    const char *meta_p,
    bool *out_is_lite,
    char *out_tag,
    size_t tag_cap,
    bool *out_full_game,
    int *out_w,
    int *out_h,
    bool *out_official_spheres
) {
    FILE *fp = fopen(meta_p, "r");
    if (!fp) return false;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        if (strcmp(k, "edition") == 0 && out_is_lite) {
            *out_is_lite = (zl_stricmp(v, "lite") == 0);
        } else if (strcmp(k, "tag") == 0 && out_tag && tag_cap) {
            snprintf(out_tag, tag_cap, "%s", v);
        } else if (strcmp(k, "full_game") == 0 && out_full_game) {
            *out_full_game = (atoi(v) != 0);
        } else if (strcmp(k, "target_w") == 0 && out_w) {
            *out_w = atoi(v);
        } else if (strcmp(k, "target_h") == 0 && out_h) {
            *out_h = atoi(v);
        } else if (strcmp(k, "official_spheres") == 0 && out_official_spheres) {
            *out_official_spheres = (atoi(v) != 0);
        }
    }
    fclose(fp);
    return true;
}

bool zl_zc_read_installed_meta(
    const char *game_root,
    bool *out_present,
    bool *out_is_lite,
    char *out_tag,
    size_t tag_cap,
    bool *out_full_game,
    int *out_w,
    int *out_h,
    bool *out_official_spheres
) {
    if (out_present) *out_present = false;
    if (out_is_lite) *out_is_lite = false;
    if (out_tag && tag_cap) out_tag[0] = '\0';
    if (out_full_game) *out_full_game = false;
    if (out_w) *out_w = 1200;
    if (out_h) *out_h = 675;
    if (out_official_spheres) *out_official_spheres = true;
    if (!game_root || !game_root[0]) return false;

    const char *slots[2] = { "ZuCompleluxe", "ZuCompleluxe-lite" };
    char pbase[ZL_PATH_MAX], mbase[ZL_PATH_MAX];
    zl_path_join(pbase, sizeof(pbase), game_root, ZL_PATCH_REL);
    zl_path_join(mbase, sizeof(mbase), game_root, ZL_MODS_REL);

    for (int i = 0; i < 2; ++i) {
        char pdir[ZL_PATH_MAX];
        if (!zl_resolve_ci_dir(pbase, slots[i], pdir, sizeof(pdir))) continue;
        if (out_present) *out_present = true;
        if (out_is_lite) *out_is_lite = (i == 1);

        char meta_p[ZL_PATH_MAX];
        zl_path_join(meta_p, sizeof(meta_p), pdir, ".zl_zc_meta.ini");
        if (read_meta_file(meta_p, out_is_lite, out_tag, tag_cap, out_full_game, out_w, out_h, out_official_spheres)) {
            return true;
        }
        /* Infer when separated from an older root install without .zl_zc_meta.ini */
        char probe[ZL_PATH_MAX];
        if (out_is_lite) {
            bool has_webp = zl_resolve_ci_file(pdir, "modules/zumawebploader.dll", probe, sizeof(probe)) ||
                            zl_resolve_ci_file(pdir, "modules/zumaoverlay.dll", probe, sizeof(probe));
            *out_is_lite = !has_webp;
        }
        if (out_full_game) {
            char mdir[ZL_PATH_MAX];
            *out_full_game = zl_resolve_ci_dir(mbase, "Zuma Compleluxe", mdir, sizeof(mdir));
        }
        return true;
    }
    return false;
}

static bool query_single_release(
    int provider,
    ZlTargetApp app,
    bool want_lite,
    ZlTargetOs os_kind,
    bool for_zc_assets_unpack,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    ZlReleaseInfo *out
) {
    memset(out, 0, sizeof(*out));
    out->provider = provider;
    if (!http || !http->request_mem) {
        snprintf(out->err, sizeof(out->err), "HTTP transport unavailable.");
        return false;
    }

    const char *url = NULL;
    const char *web_url = NULL;
    if (app == ZL_APP_ZULAUNCHER) {
        url = (provider == ZL_PROV_GITLAB) ? ZL_GL_LAUNCHER_LIST : ZL_GH_LAUNCHER_LATEST;
        web_url = (provider == ZL_PROV_GITLAB) ? ZL_GL_LAUNCHER_WEB : ZL_GH_LAUNCHER_WEB;
    } else if (app == ZL_APP_ZUPATHER) {
        url = (provider == ZL_PROV_GITLAB) ? ZL_GL_ZUPATHER_LIST_CASED : ZL_GH_ZUPATHER_LATEST;
        web_url = (provider == ZL_PROV_GITLAB) ? ZL_GL_ZUPATHER_WEB : ZL_GH_ZUPATHER_WEB;
    } else if (app == ZL_APP_ZULUXER) {
        url = (provider == ZL_PROV_GITLAB) ? ZL_GL_ZULUXER_LIST : ZL_GH_ZULUXER_LATEST;
        web_url = (provider == ZL_PROV_GITLAB) ? ZL_GL_ZULUXER_WEB : ZL_GH_ZULUXER_WEB;
    } else {
        if (want_lite) {
            url = (provider == ZL_PROV_GITLAB) ? ZL_GL_LITE_LIST : ZL_GH_LITE_LATEST;
            web_url = (provider == ZL_PROV_GITLAB) ? ZL_GL_LITE_WEB : ZL_GH_LITE_LATEST_WEB;
        } else {
            url = (provider == ZL_PROV_GITLAB) ? ZL_GL_FULL_LIST : ZL_GH_FULL_LATEST;
            web_url = (provider == ZL_PROV_GITLAB) ? ZL_GL_FULL_WEB : ZL_GH_FULL_LATEST_WEB;
        }
    }

    char auth_hdr[600] = { 0 };
    bool have_auth = (auth != NULL) && zl_repo_auth_format_header(auth, provider, false, auth_hdr, sizeof(auth_hdr));
    const char *accept_hdr = (provider == ZL_PROV_GITLAB) ? "Accept: application/json" : "Accept: application/vnd.github+json";

    char *body = NULL;
    size_t blen = 0;
    long code = 0;
    bool ok = http->request_mem(url, have_auth ? auth_hdr : NULL, accept_hdr, &code, &body, &blen, http->ctx);

    if (provider == ZL_PROV_GITLAB && have_auth && (!ok || code == 401)) {
        free(body);
        body = NULL;
        blen = 0;
        zl_repo_auth_format_header(auth, provider, true, auth_hdr, sizeof(auth_hdr));
        ok = http->request_mem(url, auth_hdr, accept_hdr, &code, &body, &blen, http->ctx);
    }

    out->http_code = code;
    if (!ok || !body) {
        snprintf(out->html_url, sizeof(out->html_url), "%s", web_url);
        snprintf(out->err, sizeof(out->err), "Network error querying %s.",
                 provider == ZL_PROV_GITLAB ? "GitLab" : "GitHub");
        free(body);
        return false;
    }

    if (code == 401 || code == 403 || code == 404) {
        out->network_ok = true;
        out->auth_required = false;
        snprintf(out->html_url, sizeof(out->html_url), "%s", web_url);
        snprintf(out->err, sizeof(out->err), "No published release found (HTTP %ld).", code);
        free(body);
        return false;
    }
    if (code < 200 || code >= 300) {
        out->network_ok = true;
        snprintf(out->html_url, sizeof(out->html_url), "%s", web_url);
        snprintf(out->err, sizeof(out->err), "Server returned HTTP %ld.", code);
        free(body);
        return false;
    }

    bool parsed = zl_parse_release_json(body, provider, app, want_lite, os_kind, for_zc_assets_unpack, out);
    free(body);
    out->http_code = code;
    if (!out->html_url[0]) snprintf(out->html_url, sizeof(out->html_url), "%s", web_url);
    out->network_ok = true;
    if (!parsed && !out->has_release) {
        snprintf(out->err, sizeof(out->err), "No release entry returned.");
        return false;
    }
    if (!parsed) {
        snprintf(out->err, sizeof(out->err), "Release %s has no matching binary for this OS.", out->tag);
        return false;
    }
    return true;
}

static void query_with_fallback(
    ZlTargetApp app,
    bool want_lite,
    ZlTargetOs os_kind,
    bool for_zc_assets_unpack,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    ZlReleaseInfo *out
) {
    ZlReleaseInfo gh, gl;
    int first = ZL_PROV_GITHUB, second = ZL_PROV_GITLAB;
    if (auth && app == ZL_APP_ZUCOMPLELUXE && !want_lite) {
        if ((auth->gl_connected && auth->gl_repo_ok) && !(auth->gh_connected && auth->gh_repo_ok)) {
            first = ZL_PROV_GITLAB;
            second = ZL_PROV_GITHUB;
        }
    }

    query_single_release(first, app, want_lite, os_kind, for_zc_assets_unpack, auth, http, &gh);
    if (gh.has_release && gh.browser_url[0]) {
        *out = gh;
        return;
    }
    query_single_release(second, app, want_lite, os_kind, for_zc_assets_unpack, auth, http, &gl);
    if (gl.has_release && gl.browser_url[0]) {
        if (!gh.has_release || zl_compare_semver(gl.tag, gh.tag) > 0) {
            *out = gl;
            return;
        }
    }
    if (gh.has_release) {
        *out = gh;
        return;
    }
    if (gl.has_release || gl.network_ok) {
        *out = gl;
        return;
    }
    *out = gh;
}

static void read_local_zuluxer_meta(const char *game_root, bool *out_present, char *out_tag, size_t tag_cap) {
    if (out_present) *out_present = false;
    if (out_tag && tag_cap > 0) out_tag[0] = '\0';
    if (!game_root || !game_root[0]) return;
    char pbase[ZL_PATH_MAX], pdir[ZL_PATH_MAX];
    zl_path_join(pbase, sizeof(pbase), game_root, ZL_PATCH_REL);
    zl_path_join(pdir, sizeof(pdir), pbase, "ZuLuxer");
    if (!zl_dir_exists(pdir)) return;
    if (out_present) *out_present = true;

    const char *meta_names[2] = { ".zl_zc_meta.ini", ".zl_tag" };
    for (int i = 0; i < 2; ++i) {
        char mp[ZL_PATH_MAX];
        zl_path_join(mp, sizeof(mp), pdir, meta_names[i]);
        FILE *fp = fopen(mp, "r");
        if (!fp) continue;
        char line[160];
        while (fgets(line, sizeof(line), fp)) {
            char *eq = strchr(line, '=');
            char *val = line;
            if (eq && strncmp(line, "tag=", 4) == 0) {
                val = eq + 1;
            } else if (i == 0) {
                continue;
            }
            size_t l = strlen(val);
            while (l > 0 && (val[l - 1] == '\n' || val[l - 1] == '\r' || val[l - 1] == ' ' || val[l - 1] == '\t')) {
                val[--l] = '\0';
            }
            if (val[0] && out_tag && tag_cap > 0) {
                snprintf(out_tag, tag_cap, "%s", val);
                break;
            }
        }
        fclose(fp);
        if (out_tag && out_tag[0]) break;
    }
}

void zl_check_all_updates(
    const char *game_root,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    ZlUpdateCheckResult *out
) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->installed_zc_w = 1200;
    out->installed_zc_h = 675;
    out->installed_zc_official_spheres = true;

    ZlTargetOs os_kind = zl_current_target_os();

    /* 1. PRIMARY: Check ZuLauncher self-update */
    query_with_fallback(ZL_APP_ZULAUNCHER, false, os_kind, false, auth, http, &out->launcher);
    if (out->launcher.has_release && zl_compare_semver(out->launcher.tag, ZL_VERSION_STR) > 0) {
        out->launcher.update_available = true;
    } else if (!out->launcher.has_release && out->launcher.http_code == 404) {
        snprintf(out->launcher.err, sizeof(out->launcher.err),
                 "No upstream release published yet (local " ZL_VERSION_STR " build).");
    }

    /* 2. SECONDARY: Check ZuCompleluxe (Full when installed or default, Lite if Lite is installed) */
    bool zc_present = false, is_lite = false, fg = true, off_sph = true;
    int tw = 1200, th = 675;
    char itag[64] = { 0 };
    if (game_root && game_root[0]) {
        zl_zc_read_installed_meta(game_root, &zc_present, &is_lite, itag, sizeof(itag), &fg, &tw, &th, &off_sph);
    }
    out->installed_zc_valid = zc_present;
    out->installed_zc_is_lite = is_lite;
    out->installed_zc_full_game = fg;
    out->installed_zc_w = tw;
    out->installed_zc_h = th;
    out->installed_zc_official_spheres = off_sph;
    snprintf(out->installed_zc_tag, sizeof(out->installed_zc_tag), "%s", itag);

    bool want_lite_query = zc_present ? is_lite : false;

    query_with_fallback(ZL_APP_ZUCOMPLELUXE, want_lite_query, os_kind, true, auth, http, &out->compleluxe);

    if (out->compleluxe.has_release) {
        if (!zc_present) {
            out->compleluxe.update_available = true;
        } else if (!itag[0] || zl_compare_semver(out->compleluxe.tag, itag) > 0) {
            out->compleluxe.update_available = true;
        }
    }

    /* 3. SECONDARY: Check ZuPather (Path Editor) */
    zl_check_zupather(game_root, auth, http, &out->zupather);

    /* 4. SECONDARY: Check ZuLuxer (Zuma Luxor Enhanced - Coming Soon until published) */
    read_local_zuluxer_meta(game_root, &out->installed_zuluxer_valid,
                            out->installed_zuluxer_tag, sizeof(out->installed_zuluxer_tag));
    query_with_fallback(ZL_APP_ZULUXER, false, os_kind, true, auth, http, &out->zuluxer);
    if (out->zuluxer.has_release) {
        out->zuluxer_coming_soon = false;
        if (!out->installed_zuluxer_valid || !out->installed_zuluxer_tag[0] ||
            zl_compare_semver(out->zuluxer.tag, out->installed_zuluxer_tag) > 0) {
            out->zuluxer.update_available = true;
        }
    } else {
        out->zuluxer_coming_soon = true;
        snprintf(out->zuluxer.err, sizeof(out->zuluxer.err),
                 "Coming soon - Zuma Luxor Enhanced (no release published yet).");
    }

    out->checked = true;
}

bool zl_download_release_asset(
    const ZlReleaseInfo *rel,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    const char *dst_path,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!rel || !http || !http->download_file || !dst_path || !dst_path[0]) return false;

    const char *url = rel->browser_url;
    char auth_hdr[600] = { 0 };
    const char *accept_hdr = NULL;

    if (rel->provider == ZL_PROV_GITHUB && auth && auth->gh_connected && rel->api_asset_url[0]) {
        url = rel->api_asset_url;
        zl_repo_auth_format_header(auth, ZL_PROV_GITHUB, false, auth_hdr, sizeof(auth_hdr));
        accept_hdr = "Accept: application/octet-stream";
    } else if (rel->provider == ZL_PROV_GITLAB && auth && auth->gl_connected) {
        zl_repo_auth_format_header(auth, ZL_PROV_GITLAB, false, auth_hdr, sizeof(auth_hdr));
        accept_hdr = "Accept: application/octet-stream";
    }

    if (!url || !url[0]) return false;
    long code = 0;
    if (http->download_file(url, auth_hdr[0] ? auth_hdr : NULL, accept_hdr, dst_path, &code, http->ctx)) {
        return true;
    }
    if (rel->provider == ZL_PROV_GITLAB && auth && auth->gl_connected) {
        zl_repo_auth_format_header(auth, ZL_PROV_GITLAB, true, auth_hdr, sizeof(auth_hdr));
        if (http->download_file(url, auth_hdr, accept_hdr, dst_path, &code, http->ctx)) {
            return true;
        }
    }
    if (url != rel->browser_url && rel->browser_url[0]) {
        if (http->download_file(rel->browser_url, NULL, accept_hdr, dst_path, &code, http->ctx)) {
            return true;
        }
    }
    if (logger) {
        char msg[256];
        snprintf(msg, sizeof(msg), "[ERROR] Failed downloading %s (HTTP %ld).",
                 rel->asset_name[0] ? rel->asset_name : "asset", code);
        logger(msg, log_ctx);
    }
    return false;
}

#ifdef _WIN32
static bool has_pe_magic(const char *path, uint64_t min_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    uint8_t hdr[2] = { 0 };
    size_t nr = fread(hdr, 1, 2, fp);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fclose(fp);
    return (nr == 2 && sz >= (long)min_size && hdr[0] == 'M' && hdr[1] == 'Z');
}
#elif defined(__APPLE__) && (!defined(TARGET_OS_IOS) || !TARGET_OS_IOS)
static bool has_macho_magic(const char *path, uint64_t min_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    uint32_t m = 0;
    size_t nr = fread(&m, 1, 4, fp);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fclose(fp);
    return (nr == 4 && sz >= (long)min_size &&
            (m == 0xFEEDFACFu || m == 0xCFFAEDFEu || m == 0xCAFEBABEu || m == 0xBEBAFECAu));
}
#elif !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
static bool has_elf_magic(const char *path, uint64_t min_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    uint8_t hdr[4] = { 0 };
    size_t nr = fread(hdr, 1, 4, fp);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fclose(fp);
    return (nr == 4 && sz >= (long)min_size &&
            hdr[0] == 0x7F && hdr[1] == 'E' && hdr[2] == 'L' && hdr[3] == 'F');
}
#endif

void zl_updater_cleanup_self_residuals(const char *self_path) {
    if (!self_path || !self_path[0]) return;
    char p[ZL_PATH_MAX + 32];
    snprintf(p, sizeof(p), "%s.old", self_path);
    zl_remove_file(p);
    snprintf(p, sizeof(p), "%s.new", self_path);
    zl_remove_file(p);
    snprintf(p, sizeof(p), "%s.dl", self_path);
    zl_remove_file(p);
}

bool zl_apply_launcher_self_update(
    const ZlReleaseInfo *rel,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    const char *self_path,
    zl_log_fn logger,
    void *log_ctx,
    bool *out_should_exit
) {
    if (out_should_exit) *out_should_exit = false;
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
    (void)rel; (void)auth; (void)http; (void)self_path;
#ifdef __ANDROID__
    if (logger) logger("[INFO] On Android, open the release page to install the latest ZuLauncher.apk.", log_ctx);
#else
    if (logger) logger("[INFO] On iOS, open the release page to sideload the latest ZuLauncher.ipa.", log_ctx);
#endif
    return false;
#else
    if (!rel || !rel->browser_url[0] || !http || !self_path || !self_path[0]) return false;
    char parent[ZL_PATH_MAX], work[ZL_PATH_MAX], dl_path[ZL_PATH_MAX], ext_dir[ZL_PATH_MAX];
    zl_path_dirname(self_path, parent, sizeof(parent));
    if (!parent[0]) return false;
    snprintf(work, sizeof(work), "%s/.zl_self_upd", parent);
    zl_rm_tree(work);
    if (!zl_mkdir_p(work)) return false;

    const char *bn = rel->asset_name[0] ? rel->asset_name : zl_path_basename(rel->browser_url);
    zl_path_join(dl_path, sizeof(dl_path), work, bn);
    if (logger) {
        char m[320];
        snprintf(m, sizeof(m), "[UPDATE] Downloading %s (%s)...", bn, rel->tag);
        logger(m, log_ctx);
    }
    if (!zl_download_release_asset(rel, auth, http, dl_path, logger, log_ctx)) {
        zl_rm_tree(work);
        return false;
    }

    char new_bin[ZL_PATH_MAX] = { 0 };
#ifdef _WIN32
    if (ci_ends_u(dl_path, ".exe")) {
        snprintf(new_bin, sizeof(new_bin), "%s", dl_path);
    } else {
        zl_path_join(ext_dir, sizeof(ext_dir), work, "ext");
        if (!zl_archive_extract_to_dir(dl_path, ext_dir, NULL, 0)) {
            zl_rm_tree(work);
            return false;
        }
        if (!zl_resolve_ci_file(ext_dir, "ZuLauncher.exe", new_bin, sizeof(new_bin))) {
            zl_rm_tree(work);
            return false;
        }
    }
    if (!has_pe_magic(new_bin, 262144u)) {
        if (logger) logger("[ERROR] Downloaded ZuLauncher binary failed PE integrity check.", log_ctx);
        zl_rm_tree(work);
        return false;
    }

    char staged_new[ZL_PATH_MAX + 16], old_bak[ZL_PATH_MAX + 16];
    snprintf(staged_new, sizeof(staged_new), "%s.new", self_path);
    snprintf(old_bak, sizeof(old_bak), "%s.old", self_path);
    if (!zl_copy_file(new_bin, staged_new)) {
        zl_rm_tree(work);
        return false;
    }
    zl_rm_tree(work);

    if (!MoveFileExA(self_path, old_bak, MOVEFILE_REPLACE_EXISTING)) {
        zl_remove_file(staged_new);
        return false;
    }
    if (!MoveFileExA(staged_new, self_path, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExA(old_bak, self_path, MOVEFILE_REPLACE_EXISTING);
        zl_remove_file(staged_new);
        return false;
    }

    char cmd_line[ZL_PATH_MAX + 8];
    snprintf(cmd_line, sizeof(cmd_line), "\"%s\"", self_path);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(self_path, cmd_line, NULL, NULL, FALSE, 0, NULL, parent, &si, &pi)) {
        MoveFileExA(old_bak, self_path, MOVEFILE_REPLACE_EXISTING);
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (out_should_exit) *out_should_exit = true;
    return true;
#elif defined(__APPLE__)
    (void)new_bin;
    zl_path_join(ext_dir, sizeof(ext_dir), work, "ext");
    if (!zl_archive_extract_to_dir(dl_path, ext_dir, NULL, 0)) {
        zl_rm_tree(work);
        return false;
    }
    char new_app[ZL_PATH_MAX] = { 0 };
    snprintf(new_app, sizeof(new_app), "%s/ZuLauncher.app", ext_dir);
    char check_bin[ZL_PATH_MAX];
    snprintf(check_bin, sizeof(check_bin), "%s/Contents/MacOS/zulauncher-gui", new_app);
    if (!has_macho_magic(check_bin, 262144u)) {
        if (logger) logger("[ERROR] Downloaded ZuLauncher.app failed Mach-O integrity check.", log_ctx);
        zl_rm_tree(work);
        return false;
    }
    char target_app[ZL_PATH_MAX];
    snprintf(target_app, sizeof(target_app), "%s", self_path);
    char old_app[ZL_PATH_MAX + 16];
    snprintf(old_app, sizeof(old_app), "%s.old", target_app);
    zl_rm_tree(old_app);
    if (rename(target_app, old_app) != 0 || rename(new_app, target_app) != 0) {
        if (zl_dir_exists(old_app) && !zl_dir_exists(target_app)) rename(old_app, target_app);
        zl_rm_tree(work);
        return false;
    }
    zl_rm_tree(work);
    if (logger) logger("[UPDATE] ZuLauncher.app updated cleanly. Relaunching...", log_ctx);
    if (out_should_exit) *out_should_exit = true;
    return true;
#else
    if (ci_ends_u(dl_path, ".appimage")) {
        snprintf(new_bin, sizeof(new_bin), "%s", dl_path);
    } else {
        zl_path_join(ext_dir, sizeof(ext_dir), work, "ext");
        if (!zl_archive_extract_to_dir(dl_path, ext_dir, NULL, 0)) {
            zl_rm_tree(work);
            return false;
        }
        if (!zl_resolve_ci_file(ext_dir, "ZuLauncher.AppImage", new_bin, sizeof(new_bin))) {
            zl_rm_tree(work);
            return false;
        }
    }
    if (!has_elf_magic(new_bin, 524288u)) {
        if (logger) logger("[ERROR] Downloaded ZuLauncher.AppImage failed ELF integrity check.", log_ctx);
        zl_rm_tree(work);
        return false;
    }
    char staged_new[ZL_PATH_MAX + 16];
    snprintf(staged_new, sizeof(staged_new), "%s.new", self_path);
    if (!zl_copy_file(new_bin, staged_new)) {
        zl_rm_tree(work);
        return false;
    }
    chmod(staged_new, 0755);
    zl_rm_tree(work);
    if (rename(staged_new, self_path) != 0) {
        zl_remove_file(staged_new);
        return false;
    }
    if (logger) logger("[UPDATE] ZuLauncher updated cleanly. Relaunching...", log_ctx);
    if (out_should_exit) *out_should_exit = true;
    return true;
#endif
#endif
}

bool zl_apply_zucompleluxe_update(
    const char *game_root,
    const ZlUpdateCheckResult *chk,
    const ZlRepoAuth *auth,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !chk || !chk->compleluxe.has_release || !hooks || !hooks->run_patcher) return false;
    char tmp_dir[ZL_PATH_MAX], pkg_path[ZL_PATH_MAX];
    zl_path_join(tmp_dir, sizeof(tmp_dir), game_root, "extras/.updater_tmp");
    zl_rm_tree(tmp_dir);
    if (!zl_mkdir_p(tmp_dir)) return false;

    const char *bn = chk->compleluxe.asset_name[0]
        ? chk->compleluxe.asset_name
        : zl_path_basename(chk->compleluxe.browser_url);
    zl_path_join(pkg_path, sizeof(pkg_path), tmp_dir, bn);

    if (logger) {
        char m[320];
        snprintf(m, sizeof(m), "[UPDATE] Downloading %s (%s) and auto-repatching into extras/...", bn, chk->compleluxe.tag);
        logger(m, log_ctx);
    }
    if (!zl_download_release_asset(&chk->compleluxe, auth, hooks->http, pkg_path, logger, log_ctx)) {
        zl_rm_tree(tmp_dir);
        return false;
    }

    ZlZcInstallOpts opts;
    memset(&opts, 0, sizeof(opts));
    opts.is_lite = chk->installed_zc_valid ? chk->installed_zc_is_lite : ci_contains_u(bn, "-lite");
    opts.full_game = chk->installed_zc_valid ? chk->installed_zc_full_game : true;
    opts.target_w = chk->installed_zc_w > 0 ? chk->installed_zc_w : 1200;
    opts.target_h = chk->installed_zc_h > 0 ? chk->installed_zc_h : 675;
    opts.official_spheres = opts.full_game ? true : chk->installed_zc_official_spheres;
    opts.from_local_file = true;
    snprintf(opts.local_pkg_path, sizeof(opts.local_pkg_path), "%s", pkg_path);

    bool ok = zl_install_zucompleluxe(game_root, &opts, hooks, logger, log_ctx);
    if (ok) {
        const char *slot = opts.is_lite ? "ZuCompleluxe-lite" : "ZuCompleluxe";
        zl_zc_write_installed_meta(
            game_root, slot, opts.is_lite, chk->compleluxe.tag,
            opts.full_game, opts.target_w, opts.target_h, opts.official_spheres,
            (chk->compleluxe.provider == ZL_PROV_GITLAB) ? "gitlab" : "github");
        if (logger) {
            char dm[256];
            snprintf(dm, sizeof(dm), "[DONE] ZuCompleluxe %s updated & auto-repatched - ready to play!",
                     chk->compleluxe.tag[0] ? chk->compleluxe.tag : "latest");
            logger(dm, log_ctx);
        }
    }
    zl_rm_tree(tmp_dir);
    return ok;
}

static int find_zupather_bin_cb(const ZlWalkEntry *ent, void *ctx) {
    char *out = (char *)ctx;
    if (ent->is_dir || out[0]) return 0;
    const char *bn = zl_path_basename(ent->rel_path);
#ifdef _WIN32
    if (zl_stricmp(bn, "ZuPather.exe") == 0) {
        snprintf(out, ZL_PATH_MAX, "%s", ent->rel_path);
        return 1;
    }
#elif defined(__APPLE__)
    if (zl_stricmp(bn, "ZuPather") == 0 && ci_contains_u(ent->rel_path, "ZuPather.app/Contents/MacOS/")) {
        snprintf(out, ZL_PATH_MAX, "%s", ent->rel_path);
        return 1;
    }
#else
    if (ci_ends_u(bn, ".appimage") && ci_contains_u(bn, "zupather")) {
        snprintf(out, ZL_PATH_MAX, "%s", ent->rel_path);
        return 1;
    }
#endif
    return 0;
}

void zl_refresh_local_zupather(const char *game_root, ZlZuPatherInfo *out) {
    if (!out) return;
    out->installed_locally = false;
    out->installed_bin_path[0] = '\0';
    out->installed_tag[0] = '\0';
    if (!game_root || !game_root[0]) return;

    char tools_dir[ZL_PATH_MAX];
    zl_path_join(tools_dir, sizeof(tools_dir), game_root, ZL_TOOLS_ZUPATHER_REL);
    if (!zl_dir_exists(tools_dir)) return;

    char rel[ZL_PATH_MAX] = { 0 };
    zl_walk_dir(tools_dir, find_zupather_bin_cb, rel);
    if (rel[0]) {
        zl_path_join(out->installed_bin_path, sizeof(out->installed_bin_path), tools_dir, rel);
        out->installed_locally = true;
    }

    char meta[ZL_PATH_MAX];
    zl_path_join(meta, sizeof(meta), tools_dir, ".zp_meta.ini");
    FILE *fp = fopen(meta, "r");
    if (fp) {
        char line[128];
        while (fgets(line, sizeof(line), fp)) {
            if (strncmp(line, "tag=", 4) == 0) {
                snprintf(out->installed_tag, sizeof(out->installed_tag), "%s", line + 4);
                size_t l = strlen(out->installed_tag);
                while (l > 0 && (out->installed_tag[l - 1] == '\n' || out->installed_tag[l - 1] == '\r')) {
                    out->installed_tag[--l] = '\0';
                }
            }
        }
        fclose(fp);
    }
}

void zl_check_zupather(
    const char *game_root,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    ZlZuPatherInfo *out
) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    zl_refresh_local_zupather(game_root, out);
    query_with_fallback(ZL_APP_ZUPATHER, false, zl_current_target_os(), false, auth, http, &out->release);
    if (out->release.has_release &&
        (!out->installed_locally || !out->installed_tag[0] ||
         zl_compare_semver(out->release.tag, out->installed_tag) > 0)) {
        out->release.update_available = true;
    }
    out->checked = true;
}

bool zl_download_zupather(
    const char *game_root,
    ZlZuPatherInfo *info,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !info || !info->release.browser_url[0] || !http) return false;
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
    (void)auth;
    if (logger) logger("[INFO] ZuPather is a desktop tool (Windows/Linux/macOS); open Releases URL to view.", log_ctx);
    return false;
#else
    char tools_dir[ZL_PATH_MAX], tmp_dir[ZL_PATH_MAX], dl_path[ZL_PATH_MAX];
    zl_path_join(tools_dir, sizeof(tools_dir), game_root, ZL_TOOLS_ZUPATHER_REL);
    zl_path_join(tmp_dir, sizeof(tmp_dir), game_root, ZL_INSTALL_TMP);
    zl_rm_tree(tmp_dir);
    if (!zl_mkdir_p(tmp_dir)) return false;

    const char *bn = info->release.asset_name[0]
        ? info->release.asset_name
        : zl_path_basename(info->release.browser_url);
    zl_path_join(dl_path, sizeof(dl_path), tmp_dir, bn);
    if (logger) {
        char m[320];
        snprintf(m, sizeof(m), "[ZUPATHER] Downloading %s (%s)...", bn, info->release.tag);
        logger(m, log_ctx);
    }
    if (!zl_download_release_asset(&info->release, auth, http, dl_path, logger, log_ctx)) {
        zl_rm_tree(tmp_dir);
        return false;
    }

    char ext_dir[ZL_PATH_MAX];
    zl_path_join(ext_dir, sizeof(ext_dir), tmp_dir, "zp_ext");
    if (ci_ends_u(dl_path, ".appimage") || ci_ends_u(dl_path, ".exe")) {
        zl_mkdir_p(ext_dir);
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), ext_dir, bn);
        zl_copy_file(dl_path, dst);
    } else {
        char aerr[256] = { 0 };
        if (!zl_archive_extract_to_dir(dl_path, ext_dir, aerr, sizeof(aerr))) {
            if (logger && aerr[0]) logger(aerr, log_ctx);
            zl_rm_tree(tmp_dir);
            return false;
        }
    }

    zl_rm_tree(tools_dir);
    if (!zl_mkdir_p(tools_dir) || !zl_copy_tree(ext_dir, tools_dir, false)) {
        zl_rm_tree(tmp_dir);
        return false;
    }
    zl_rm_tree(tmp_dir);

    zl_refresh_local_zupather(game_root, info);
    if (!info->installed_locally) {
        if (logger) logger("[ERROR] Extracted archive did not contain ZuPather executable.", log_ctx);
        return false;
    }
#ifdef _WIN32
    if (!has_pe_magic(info->installed_bin_path, 65536u)) {
        if (logger) logger("[ERROR] ZuPather.exe failed PE validation.", log_ctx);
        return false;
    }
#elif defined(__APPLE__)
    if (!has_macho_magic(info->installed_bin_path, 65536u)) {
        if (logger) logger("[ERROR] ZuPather.app failed Mach-O validation.", log_ctx);
        return false;
    }
    chmod(info->installed_bin_path, 0755);
#else
    if (!has_elf_magic(info->installed_bin_path, 65536u)) {
        if (logger) logger("[ERROR] ZuPather.AppImage failed ELF validation.", log_ctx);
        return false;
    }
    chmod(info->installed_bin_path, 0755);
#endif

    char meta[ZL_PATH_MAX];
    zl_path_join(meta, sizeof(meta), tools_dir, ".zp_meta.ini");
    FILE *fp = fopen(meta, "w");
    if (fp) {
        fprintf(fp, "tag=%s\n", info->release.tag);
        fclose(fp);
    }
    if (logger) {
        char m[384];
        snprintf(m, sizeof(m), "[ZUPATHER] Installed %s into %s.",
                 info->release.tag[0] ? info->release.tag : "latest", ZL_TOOLS_ZUPATHER_REL);
        logger(m, log_ctx);
    }
    return true;
#endif
}
