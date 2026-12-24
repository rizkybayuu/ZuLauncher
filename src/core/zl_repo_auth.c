#define _POSIX_C_SOURCE 200809L
#include "zl_repo_auth.h"
#include "zl_version.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

void zl_repo_auth_default_conf_dir(char *out_dir, size_t cap) {
    if (!out_dir || cap == 0) return;
    out_dir[0] = '\0';
#ifdef _WIN32
    const char *appdata = getenv("APPDATA");
    if (!appdata || !appdata[0]) appdata = getenv("USERPROFILE");
    if (appdata && appdata[0]) {
        zl_path_join(out_dir, cap, appdata, "ZuLauncher");
    }
#else
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0]) {
        zl_path_join(out_dir, cap, xdg, "ZuLauncher");
    } else {
        const char *home = getenv("HOME");
        if (home && home[0]) {
            char cfg_base[ZL_PATH_MAX];
            zl_path_join(cfg_base, sizeof(cfg_base), home, ".config");
            zl_path_join(out_dir, cap, cfg_base, "ZuLauncher");
        }
    }
#endif
}

bool zl_json_get_str(const char *json, const char *key, char *out_val, size_t cap) {
    if (!out_val || cap == 0) return false;
    out_val[0] = '\0';
    if (!json || !key || !key[0]) return false;

    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        const char *after = p + strlen(pat);
        while (*after == ' ' || *after == '\t' || *after == '\r' || *after == '\n') after++;
        if (*after != ':') {
            p = after;
            continue;
        }
        after++;
        while (*after == ' ' || *after == '\t' || *after == '\r' || *after == '\n') after++;
        if (*after != '"') {
            p = after;
            continue;
        }
        after++;
        size_t o = 0;
        while (*after && *after != '"') {
            if (*after == '\\' && after[1]) {
                after++;
                char c = *after;
                if (c == 'n') c = '\n';
                else if (c == 'r') c = '\r';
                else if (c == 't') c = '\t';
                if (o + 1 < cap) out_val[o++] = c;
                after++;
            } else {
                if (o + 1 < cap) out_val[o++] = *after;
                after++;
            }
        }
        out_val[o] = '\0';
        return true;
    }
    return false;
}

void zl_repo_auth_init(ZlRepoAuth *auth, const char *conf_dir) {
    if (!auth) return;
    memset(auth, 0, sizeof(*auth));
    if (conf_dir && conf_dir[0]) {
        snprintf(auth->conf_dir, sizeof(auth->conf_dir), "%s", conf_dir);
    } else {
        zl_repo_auth_default_conf_dir(auth->conf_dir, sizeof(auth->conf_dir));
    }
    zl_repo_auth_load(auth);
}

bool zl_repo_auth_load(ZlRepoAuth *auth) {
    if (!auth) return false;
    auth->gh_user[0] = '\0';
    auth->gh_token[0] = '\0';
    auth->gh_connected = false;
    auth->gh_repo_ok = false;

    auth->gl_user[0] = '\0';
    auth->gl_token[0] = '\0';
    auth->gl_connected = false;
    auth->gl_repo_ok = false;
    return false;
}

bool zl_repo_auth_save(const ZlRepoAuth *auth) {
    (void)auth;
    return false;
}

bool zl_repo_auth_verify(
    ZlRepoAuth *auth,
    int prov,
    const char *token_or_null,
    const ZlHttpTransport *http,
    char *out_status,
    size_t st_cap,
    char *out_detail,
    size_t dt_cap
) {
    (void)auth;
    (void)prov;
    (void)token_or_null;
    (void)http;
    if (out_status && st_cap) {
        snprintf(out_status, st_cap, "All repositories are public.");
    }
    if (out_detail && dt_cap) {
        snprintf(out_detail, dt_cap, "No account connection is required for downloads or updates.");
    }
    return false;
}

void zl_repo_auth_disconnect(ZlRepoAuth *auth, int prov) {
    (void)prov;
    if (!auth) return;
    auth->gh_user[0] = '\0';
    auth->gh_token[0] = '\0';
    auth->gh_connected = false;
    auth->gh_repo_ok = false;
    auth->gl_user[0] = '\0';
    auth->gl_token[0] = '\0';
    auth->gl_connected = false;
    auth->gl_repo_ok = false;
}

bool zl_repo_auth_format_header(const ZlRepoAuth *auth, int prov, bool gitlab_private_hdr, char *out_hdr, size_t cap) {
    (void)auth;
    (void)prov;
    (void)gitlab_private_hdr;
    if (out_hdr && cap > 0) out_hdr[0] = '\0';
    return false;
}
