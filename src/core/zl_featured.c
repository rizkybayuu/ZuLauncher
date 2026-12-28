#include "zl_featured.h"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include "zl_mod_installer.h"
#include "zl_version.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool ci_starts_with(const char *s, const char *prefix) {
    if (!s || !prefix) return false;
    while (*prefix) {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
        s++;
        prefix++;
    }
    return true;
}

static bool ci_ends_with(const char *s, const char *suffix) {
    if (!s || !suffix) return false;
    size_t sl = strlen(s), xl = strlen(suffix);
    if (sl < xl) return false;
    return zl_stricmp(s + sl - xl, suffix) == 0;
}

static bool json_get_bool_field(const char *obj, const char *key, bool default_val) {
    if (!obj || !key || !key[0]) return default_val;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = obj;
    size_t plen = strlen(pat);
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + plen;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q == ':') {
            q++;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            if (strncmp(q, "true", 4) == 0) return true;
            if (strncmp(q, "false", 5) == 0) return false;
            return default_val;
        }
        p += plen;
    }
    return default_val;
}

static void url_encode_slash(const char *repo, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; repo && repo[i] && j + 1 < cap; ++i) {
        if (repo[i] == '/') {
            if (j + 4 >= cap) break;
            out[j++] = '%';
            out[j++] = '2';
            out[j++] = 'F';
        } else {
            out[j++] = repo[i];
        }
    }
    out[j] = '\0';
}

static void parse_json_str_val(const char **cursor, char *out, size_t cap) {
    const char *p = *cursor;
    size_t j = 0;
    if (*p != '"') {
        if (out && cap > 0) out[0] = '\0';
        return;
    }
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            char c = *p;
            if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            if (out && j + 1 < cap) out[j++] = c;
            p++;
        } else {
            if (out && j + 1 < cap) out[j++] = *p;
            p++;
        }
    }
    if (*p == '"') p++;
    if (out && cap > 0) out[j] = '\0';
    *cursor = p;
}

static bool is_archive_url(const char *url) {
    return ci_ends_with(url, ".zip") || ci_ends_with(url, ".tar.gz") ||
           ci_ends_with(url, ".tgz") || ci_ends_with(url, ".7z") ||
           ci_ends_with(url, ".rar");
}

static int score_asset_url(const char *url) {
    if (!url || !is_archive_url(url)) return -1;
    const char *bn = strrchr(url, '/');
    bn = bn ? (bn + 1) : url;
    char low[256];
    size_t i = 0;
    for (; bn[i] && i + 1 < sizeof(low); ++i) low[i] = (char)tolower((unsigned char)bn[i]);
    low[i] = '\0';

    int score = 10;
    if (strstr(low, "source") || strstr(low, "sha256") || strstr(low, ".asc")) return -1;
#ifdef _WIN32
    if (strstr(low, "windows") || strstr(low, "win32") || strstr(low, "x86")) score += 30;
    else if (strstr(low, "linux") || strstr(low, "android") || strstr(low, "macos")) score -= 20;
#elif defined(__ANDROID__)
    if (strstr(low, "android") || strstr(low, "apk")) score += 30;
    else if (strstr(low, "windows") || strstr(low, "linux") || strstr(low, "macos") || strstr(low, "ios")) score -= 20;
#elif defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS
    if (strstr(low, "ios") || strstr(low, "ipa")) score += 30;
    else if (strstr(low, "windows") || strstr(low, "linux") || strstr(low, "android") || strstr(low, "macos")) score -= 20;
#elif defined(__APPLE__)
    if (strstr(low, "macos") || strstr(low, "darwin") || strstr(low, "osx")) score += 30;
    else if (strstr(low, "windows") || strstr(low, "linux") || strstr(low, "android") || strstr(low, "ios")) score -= 20;
#else
    if (strstr(low, "linux") || strstr(low, "x86_64")) score += 30;
    else if (strstr(low, "windows") || strstr(low, "android") || strstr(low, "macos")) score -= 20;
#endif
    if (ci_ends_with(low, ".zip")) score += 5;
    return score;
}

static bool pick_best_release_archive(const char *json, const char *url_key, char *out_url, size_t cap) {
    if (!json || !url_key || !out_url || cap == 0) return false;
    out_url[0] = '\0';
    int best_score = -1;
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", url_key);
    size_t plen = strlen(pat);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        p += plen;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != ':') continue;
        p++;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != '"') continue;
        char url[1024];
        parse_json_str_val(&p, url, sizeof(url));
        int sc = score_asset_url(url);
        if (sc > best_score) {
            best_score = sc;
            snprintf(out_url, cap, "%s", url);
        }
    }
    return best_score >= 0 && out_url[0] != '\0';
}

void zl_featured_init_defaults(ZlFeaturedCatalog *cat) {
    if (!cat) return;
    memset(cat, 0, sizeof(*cat));

    ZlFeaturedEntry *e0 = &cat->items[0];
    snprintf(e0->id, sizeof(e0->id), "zucompleluxe");
    snprintf(e0->title, sizeof(e0->title), "ZuCompleluxe / Zuma Compleluxe");
    snprintf(e0->description, sizeof(e0->description),
             "16:9 HD widescreen, 12-color engine, custom curves & 100+ levels (Online Latest or Local File).");
    e0->tier = ZL_TIER_OFFICIAL;
    e0->kind = ZL_FEAT_ZUCOMPLELUXE;
    snprintf(e0->slot_name, sizeof(e0->slot_name), "ZuCompleluxe");
    snprintf(e0->mod_slot_name, sizeof(e0->mod_slot_name), "Zuma Compleluxe");
    snprintf(e0->github_repo, sizeof(e0->github_repo), "rizkybayuu/ZuCompleluxe");
    snprintf(e0->gitlab_repo, sizeof(e0->gitlab_repo), "rizkybayuu/ZuCompleluxe");
    snprintf(e0->homepage_url, sizeof(e0->homepage_url), "%s", ZL_WEB_ZC);
    e0->coming_soon = false;
    e0->enabled = true;

    ZlFeaturedEntry *e1 = &cat->items[1];
    snprintf(e1->id, sizeof(e1->id), "zuluxer");
    snprintf(e1->title, sizeof(e1->title), "ZuLuxer / Zuma Luxor Enhanced");
    snprintf(e1->description, sizeof(e1->description),
             "Zuma Luxor Enhanced - Luxor total conversion & engine patcher (requires Luxor folder or data.mjz).");
    e1->tier = ZL_TIER_PARTNERED;
    e1->kind = ZL_FEAT_PATCHER;
    snprintf(e1->slot_name, sizeof(e1->slot_name), "ZuLuxer");
    snprintf(e1->mod_slot_name, sizeof(e1->mod_slot_name), "Zuma Luxor Enhanced");
    snprintf(e1->github_repo, sizeof(e1->github_repo), "%s", ZL_ZULUXER_REPO);
    snprintf(e1->gitlab_repo, sizeof(e1->gitlab_repo), "%s", ZL_ZULUXER_REPO);
    e1->coming_soon = false;
    e1->enabled = true;

    cat->count = 2;
}

void zl_featured_refresh_installed(const char *game_root, const ZlExtrasCatalog *extras, ZlFeaturedCatalog *cat) {
    (void)game_root;
    if (!cat) return;
    for (int i = 0; i < cat->count; ++i) {
        ZlFeaturedEntry *e = &cat->items[i];
        e->installed = false;
        if (!extras) continue;
        if (e->kind == ZL_FEAT_ZUCOMPLELUXE) {
            for (int p = 0; p < extras->patch_count; ++p) {
                if (ci_starts_with(extras->patches[p].name, "ZuCompleluxe")) {
                    e->installed = true;
                    break;
                }
            }
            if (!e->installed) {
                for (int m = 0; m < extras->mod_count; ++m) {
                    if (zl_stricmp(extras->mods[m].name, "Zuma Compleluxe") == 0) {
                        e->installed = true;
                        break;
                    }
                }
            }
        } else if (e->kind == ZL_FEAT_PATCHER) {
            const char *pkey = e->slot_name[0] ? e->slot_name : e->id;
            for (int p = 0; p < extras->patch_count; ++p) {
                if (zl_stricmp(extras->patches[p].name, pkey) == 0 ||
                    zl_stricmp(extras->patches[p].name, e->id) == 0) {
                    e->installed = true;
                    break;
                }
            }
            if (!e->installed && e->mod_slot_name[0]) {
                for (int m = 0; m < extras->mod_count; ++m) {
                    if (zl_stricmp(extras->mods[m].name, e->mod_slot_name) == 0) {
                        e->installed = true;
                        break;
                    }
                }
            }
        } else if (e->kind == ZL_FEAT_PATCH) {
            const char *key = e->slot_name[0] ? e->slot_name : e->id;
            for (int p = 0; p < extras->patch_count; ++p) {
                if (zl_stricmp(extras->patches[p].name, key) == 0 ||
                    zl_stricmp(extras->patches[p].name, e->id) == 0) {
                    e->installed = true;
                    break;
                }
            }
        } else if (e->kind == ZL_FEAT_MOD) {
            const char *key = e->mod_slot_name[0] ? e->mod_slot_name : (e->slot_name[0] ? e->slot_name : e->id);
            for (int m = 0; m < extras->mod_count; ++m) {
                if (zl_stricmp(extras->mods[m].name, key) == 0 ||
                    zl_stricmp(extras->mods[m].name, e->id) == 0) {
                    e->installed = true;
                    break;
                }
            }
        }
    }
}

static const char *skip_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static bool extract_matching_braces(const char *start, const char **out_end) {
    if (!start || *start != '{') return false;
    int depth = 0;
    bool in_str = false;
    for (const char *p = start; *p; ++p) {
        if (in_str) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == '"') in_str = false;
            continue;
        }
        if (*p == '"') in_str = true;
        else if (*p == '{') depth++;
        else if (*p == '}') {
            depth--;
            if (depth == 0) {
                *out_end = p + 1;
                return true;
            }
        }
    }
    return false;
}

static void apply_json_obj_to_entry(const char *obj, ZlFeaturedEntry *e, bool is_new) {
    char tmp[512];
    if (is_new) {
        e->tier = ZL_TIER_PARTNERED;
        e->kind = ZL_FEAT_PATCH;
        e->enabled = true;
    }
    if (zl_json_get_str(obj, "id", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->id, sizeof(e->id), "%s", tmp);
    }
    if (zl_json_get_str(obj, "title", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->title, sizeof(e->title), "%s", tmp);
    }
    if (zl_json_get_str(obj, "description", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->description, sizeof(e->description), "%s", tmp);
    }
    if (zl_json_get_str(obj, "tier", tmp, sizeof(tmp)) && tmp[0]) {
        if (zl_stricmp(tmp, "official") == 0) e->tier = ZL_TIER_OFFICIAL;
        else if (zl_stricmp(tmp, "partnered") == 0) e->tier = ZL_TIER_PARTNERED;
    }
    if (zl_json_get_str(obj, "kind", tmp, sizeof(tmp)) && tmp[0]) {
        if (zl_stricmp(tmp, "zucompleluxe") == 0) e->kind = ZL_FEAT_ZUCOMPLELUXE;
        else if (zl_stricmp(tmp, "patcher") == 0) e->kind = ZL_FEAT_PATCHER;
        else if (zl_stricmp(tmp, "patch") == 0) e->kind = ZL_FEAT_PATCH;
        else if (zl_stricmp(tmp, "mod") == 0) e->kind = ZL_FEAT_MOD;
        else if (zl_stricmp(tmp, "web") == 0) e->kind = ZL_FEAT_WEB;
    }
    if (zl_json_get_str(obj, "slot_name", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->slot_name, sizeof(e->slot_name), "%s", tmp);
    }
    if (zl_json_get_str(obj, "mod_slot_name", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->mod_slot_name, sizeof(e->mod_slot_name), "%s", tmp);
    }
    if (zl_json_get_str(obj, "github_repo", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->github_repo, sizeof(e->github_repo), "%s", tmp);
    }
    if (zl_json_get_str(obj, "gitlab_repo", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->gitlab_repo, sizeof(e->gitlab_repo), "%s", tmp);
    }
    if (zl_json_get_str(obj, "download_url", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->download_url, sizeof(e->download_url), "%s", tmp);
    }
    if (zl_json_get_str(obj, "homepage_url", tmp, sizeof(tmp)) && tmp[0]) {
        snprintf(e->homepage_url, sizeof(e->homepage_url), "%s", tmp);
    }
    e->coming_soon = json_get_bool_field(obj, "coming_soon", e->coming_soon);
    e->enabled = json_get_bool_field(obj, "enabled", e->enabled);
}

bool zl_featured_merge_json(ZlFeaturedCatalog *cat, const char *json_text) {
    if (!cat || !json_text || !json_text[0]) return false;
    const char *ek = strstr(json_text, "\"entries\"");
    if (!ek) return false;
    const char *p = skip_ws(ek + 9);
    if (!p || *p != ':') return false;
    p = skip_ws(p + 1);
    if (!p || *p != '[') return false;
    p++;

    int parsed = 0;
    while (*p) {
        p = skip_ws(p);
        if (!p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        const char *end = NULL;
        if (!extract_matching_braces(p, &end)) break;
        size_t olen = (size_t)(end - p);
        char *obj = (char *)malloc(olen + 1u);
        if (!obj) break;
        memcpy(obj, p, olen);
        obj[olen] = '\0';

        char id[64] = {0};
        if (zl_json_get_str(obj, "id", id, sizeof(id)) && id[0]) {
            int found = -1;
            for (int i = 0; i < cat->count; ++i) {
                if (zl_stricmp(cat->items[i].id, id) == 0) {
                    found = i;
                    break;
                }
            }
            if (found >= 0) {
                apply_json_obj_to_entry(obj, &cat->items[found], false);
                parsed++;
            } else if (cat->count < ZL_MAX_FEATURED) {
                ZlFeaturedEntry *dst = &cat->items[cat->count];
                memset(dst, 0, sizeof(*dst));
                apply_json_obj_to_entry(obj, dst, true);
                if (dst->title[0]) {
                    cat->count++;
                    parsed++;
                }
            }
        }
        free(obj);
        p = end;
    }
    return parsed > 0;
}

bool zl_featured_load_local(const char *game_root, ZlFeaturedCatalog *cat) {
    if (!game_root || !game_root[0] || !cat) return false;
    char path[ZL_PATH_MAX];
    if (!zl_resolve_ci_file(game_root, ZL_CATALOG_LOCAL_REL, path, sizeof(path))) return false;
    uint8_t *buf = NULL;
    size_t sz = 0;
    if (!zl_read_file_alloc(path, &buf, &sz, 256u * 1024u) || !buf) return false;
    char *txt = (char *)malloc(sz + 1u);
    if (!txt) { free(buf); return false; }
    memcpy(txt, buf, sz);
    txt[sz] = '\0';
    free(buf);
    bool ok = zl_featured_merge_json(cat, txt);
    free(txt);
    return ok;
}

static bool probe_entry_live_release(const ZlFeaturedEntry *e, const ZlHttpTransport *http, char *out_tag, size_t tag_cap) {
    if (!e || !http || !http->request_mem) return false;
    if (out_tag && tag_cap > 0) out_tag[0] = '\0';
    char url[1024] = {0};

    if (e->github_repo[0]) {
        char api[512];
        snprintf(api, sizeof(api), "https://api.github.com/repos/%s/releases/latest", e->github_repo);
        long code = 0; char *body = NULL; size_t len = 0;
        if (http->request_mem(api, NULL, "application/vnd.github+json", &code, &body, &len, http->ctx)) {
            if (code == 200 && body && pick_best_release_archive(body, "browser_download_url", url, sizeof(url))) {
                if (out_tag && tag_cap > 0) zl_json_get_str(body, "tag_name", out_tag, tag_cap);
                free(body);
                return true;
            }
            free(body);
        }
    }
    if (e->gitlab_repo[0]) {
        char enc[256], api[512];
        url_encode_slash(e->gitlab_repo, enc, sizeof(enc));
        snprintf(api, sizeof(api), "https://gitlab.com/api/v4/projects/%s/releases?per_page=1", enc);
        long code = 0; char *body = NULL; size_t len = 0;
        if (http->request_mem(api, NULL, "application/json", &code, &body, &len, http->ctx)) {
            if (code == 200 && body && pick_best_release_archive(body, "direct_asset_url", url, sizeof(url))) {
                if (out_tag && tag_cap > 0) zl_json_get_str(body, "tag_name", out_tag, tag_cap);
                free(body);
                return true;
            }
            free(body);
        }
    }
    return false;
}

bool zl_featured_fetch_online(const char *game_root, const ZlHttpTransport *http, ZlFeaturedCatalog *out_cat) {
    if (!out_cat) return false;
    zl_featured_init_defaults(out_cat);
    bool remote_ok = false;
    if (http && http->request_mem) {
        long code = 0;
        char *body = NULL;
        size_t len = 0;
        if (http->request_mem(ZL_CATALOG_URL_GH, NULL, "application/json", &code, &body, &len, http->ctx)) {
            if (code == 200 && body && len > 0) {
                if (zl_featured_merge_json(out_cat, body)) {
                    remote_ok = true;
                    out_cat->online_loaded = true;
                }
            }
            free(body);
        }
    }
    zl_featured_load_local(game_root, out_cat);

    /* Auto-probe GitHub/GitLab releases for Coming Soon entries so they unlock automatically once published */
    if (http && http->request_mem) {
        for (int i = 0; i < out_cat->count; ++i) {
            ZlFeaturedEntry *e = &out_cat->items[i];
            if (!e->enabled || !e->coming_soon) continue;
            if (!e->github_repo[0] && !e->gitlab_repo[0]) continue;
            char tag[32] = {0};
            if (probe_entry_live_release(e, http, tag, sizeof(tag))) {
                e->coming_soon = false;
                if (tag[0]) snprintf(e->latest_tag, sizeof(e->latest_tag), "%s", tag);
            }
        }
    }
    return remote_ok;
}

bool zl_featured_install_entry(
    const char *game_root,
    const ZlFeaturedEntry *entry,
    const ZlRepoAuth *auth,
    const ZlHttpTransport *http,
    const ZlZcPlatformHooks *zc_hooks,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !entry || !http || !http->download_file) return false;
    if (entry->coming_soon) {
        if (logger) {
            char msg[256];
            snprintf(msg, sizeof(msg), "[INFO] %s is Coming Soon - no release available yet.", entry->title);
            logger(msg, log_ctx);
        }
        return false;
    }
    if (entry->kind != ZL_FEAT_PATCHER && entry->kind != ZL_FEAT_PATCH && entry->kind != ZL_FEAT_MOD) return false;

    char url[1024] = {0};
    char auth_hdr[600] = {0};
    const char *hdr = NULL;
    if (entry->download_url[0]) {
        snprintf(url, sizeof(url), "%s", entry->download_url);
    } else if (http->request_mem) {
        if (entry->github_repo[0]) {
            char api[512];
            snprintf(api, sizeof(api), "https://api.github.com/repos/%s/releases/latest", entry->github_repo);
            if (auth && zl_repo_auth_format_header(auth, ZL_PROV_GITHUB, false, auth_hdr, sizeof(auth_hdr))) {
                hdr = auth_hdr;
            }
            long code = 0; char *body = NULL; size_t len = 0;
            if (http->request_mem(api, hdr, "application/vnd.github+json", &code, &body, &len, http->ctx)) {
                if (code == 200 && body) {
                    pick_best_release_archive(body, "browser_download_url", url, sizeof(url));
                }
                free(body);
            }
        }
        if (!url[0] && entry->gitlab_repo[0]) {
            char enc[256], api[512];
            url_encode_slash(entry->gitlab_repo, enc, sizeof(enc));
            snprintf(api, sizeof(api), "https://gitlab.com/api/v4/projects/%s/releases?per_page=1", enc);
            hdr = NULL;
            if (auth && zl_repo_auth_format_header(auth, ZL_PROV_GITLAB, true, auth_hdr, sizeof(auth_hdr))) {
                hdr = auth_hdr;
            }
            long code = 0; char *body = NULL; size_t len = 0;
            if (http->request_mem(api, hdr, "application/json", &code, &body, &len, http->ctx)) {
                if (code == 200 && body) {
                    pick_best_release_archive(body, "direct_asset_url", url, sizeof(url));
                }
                free(body);
            }
        }
    }

    if (!url[0]) {
        if (logger) logger("[ERROR] Could not resolve downloadable archive for partnered package.", log_ctx);
        return false;
    }

    char tmp_dir[ZL_PATH_MAX], pkg_path[ZL_PATH_MAX];
    zl_path_join(tmp_dir, sizeof(tmp_dir), game_root, ZL_INSTALL_TMP);
    zl_rm_tree(tmp_dir);
    zl_mkdir_p(tmp_dir);

    const char *bn = zl_path_basename(url);
    if (!bn || !bn[0]) bn = "package.zip";
    zl_path_join(pkg_path, sizeof(pkg_path), tmp_dir, bn);

    if (logger) {
        char msg[512];
        snprintf(msg, sizeof(msg), "[NET] Downloading %s...", bn);
        logger(msg, log_ctx);
    }

    long dl_code = 0;
    if (!http->download_file(url, NULL, "application/octet-stream", pkg_path, &dl_code, http->ctx) || dl_code != 200) {
        if (logger) logger("[ERROR] Failed downloading partnered package.", log_ctx);
        zl_rm_tree(tmp_dir);
        return false;
    }

    char patch_slot[96], mod_slot[96];
    zl_sanitize_slot_name(entry->slot_name[0] ? entry->slot_name : (entry->title[0] ? entry->title : entry->id), patch_slot, sizeof(patch_slot));
    zl_sanitize_slot_name(entry->mod_slot_name[0] ? entry->mod_slot_name : patch_slot, mod_slot, sizeof(mod_slot));

    /* For ZuCompleluxe-style patcher packages, try unpack + isolated staging + split first */
    if (entry->kind == ZL_FEAT_PATCHER && zc_hooks && zc_hooks->run_patcher) {
        if (zl_install_patcher_package_to_slots(game_root, pkg_path, patch_slot, mod_slot, zc_hooks, logger, log_ctx)) {
            zl_rm_tree(tmp_dir);
            return true;
        }
        if (logger) logger("[INFO] Archive is not a standalone patcher payload; falling back to direct mod/patch installer...", log_ctx);
    }

    ZlModProbeResult probe;
    memset(&probe, 0, sizeof(probe));
    if (!zl_probe_mod_source(pkg_path, &probe) || probe.outcome == ZL_PROBE_INVALID) {
        if (logger) logger(probe.error_msg[0] ? probe.error_msg : "[ERROR] Downloaded package structure is invalid.", log_ctx);
        zl_probe_cleanup(&probe);
        zl_rm_tree(tmp_dir);
        return false;
    }

    const ZlModCandidate *chosen = (probe.outcome == ZL_PROBE_DIRECT_VALID) ? &probe.direct : &probe.cands[0];
    ZlPackageKind pkind = (entry->kind == ZL_FEAT_MOD) ? ZL_PKG_MOD : ZL_PKG_PATCH;
    const char *final_slot = (pkind == ZL_PKG_MOD) ? mod_slot : patch_slot;
    bool ok = zl_install_mod_candidate(game_root, &probe, chosen, pkind, final_slot, logger, log_ctx);
    zl_probe_cleanup(&probe);
    zl_rm_tree(tmp_dir);
    return ok;
}
