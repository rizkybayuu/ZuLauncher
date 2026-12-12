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

static void wipe_buf(void *p, size_t n) {
    if (!p || n == 0) return;
    volatile unsigned char *vp = (volatile unsigned char *)p;
    while (n--) *vp++ = 0;
}

static void trim_ws_inplace(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' ||
                       s[len - 1] == ' '  || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    size_t lead = 0;
    while (s[lead] == ' ' || s[lead] == '\t') lead++;
    if (lead > 0) memmove(s, s + lead, strlen(s + lead) + 1);
}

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
    if (!auth || !auth->conf_dir[0]) return false;
    char conf_p[ZL_PATH_MAX];
    zl_path_join(conf_p, sizeof(conf_p), auth->conf_dir, "repo_auth.conf");

    auth->gh_user[0] = '\0';
    wipe_buf(auth->gh_token, sizeof(auth->gh_token));
    auth->gh_connected = false;
    auth->gh_repo_ok = false;

    auth->gl_user[0] = '\0';
    wipe_buf(auth->gl_token, sizeof(auth->gl_token));
    auth->gl_connected = false;
    auth->gl_repo_ok = false;

    FILE *fp = fopen(conf_p, "r");
    if (!fp) return false;
    char line[768];
    while (fgets(line, sizeof(line), fp)) {
        trim_ws_inplace(line);
        if (strncmp(line, "gh_user=", 8) == 0) {
            snprintf(auth->gh_user, sizeof(auth->gh_user), "%.63s", line + 8);
        } else if (strncmp(line, "gh_token=", 9) == 0) {
            snprintf(auth->gh_token, sizeof(auth->gh_token), "%.511s", line + 9);
        } else if (strncmp(line, "gh_repo_ok=", 11) == 0) {
            auth->gh_repo_ok = (atoi(line + 11) != 0);
        } else if (strncmp(line, "gl_user=", 8) == 0) {
            snprintf(auth->gl_user, sizeof(auth->gl_user), "%.63s", line + 8);
        } else if (strncmp(line, "gl_token=", 9) == 0) {
            snprintf(auth->gl_token, sizeof(auth->gl_token), "%.511s", line + 9);
        } else if (strncmp(line, "gl_repo_ok=", 11) == 0) {
            auth->gl_repo_ok = (atoi(line + 11) != 0);
        }
    }
    wipe_buf(line, sizeof(line));
    fclose(fp);
    auth->gh_connected = (auth->gh_token[0] != '\0');
    auth->gl_connected = (auth->gl_token[0] != '\0');
    return true;
}

bool zl_repo_auth_save(const ZlRepoAuth *auth) {
    if (!auth || !auth->conf_dir[0]) return false;
    if (!zl_mkdir_p(auth->conf_dir)) return false;

    char conf_p[ZL_PATH_MAX];
    zl_path_join(conf_p, sizeof(conf_p), auth->conf_dir, "repo_auth.conf");
    FILE *fp = fopen(conf_p, "w");
    if (!fp) return false;
    fprintf(fp,
        "gh_user=%s\n"
        "gh_token=%s\n"
        "gh_repo_ok=%d\n"
        "gl_user=%s\n"
        "gl_token=%s\n"
        "gl_repo_ok=%d\n",
        auth->gh_user,
        auth->gh_token,
        auth->gh_repo_ok ? 1 : 0,
        auth->gl_user,
        auth->gl_token,
        auth->gl_repo_ok ? 1 : 0);
    fclose(fp);
#ifndef _WIN32
    chmod(conf_p, 0600);
#endif
    return true;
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
    if (out_status && st_cap) out_status[0] = '\0';
    if (out_detail && dt_cap) out_detail[0] = '\0';
    if (!auth || !http || !http->request_mem) {
        if (out_status && st_cap) snprintf(out_status, st_cap, "HTTP transport unavailable.");
        return false;
    }

    char tok[512];
    if (token_or_null && token_or_null[0]) {
        snprintf(tok, sizeof(tok), "%s", token_or_null);
    } else {
        snprintf(tok, sizeof(tok), "%s", (prov == ZL_PROV_GITLAB) ? auth->gl_token : auth->gh_token);
    }
    trim_ws_inplace(tok);
    if (!tok[0]) {
        if (out_status && st_cap) snprintf(out_status, st_cap, "Enter a Personal Access Token first.");
        return false;
    }

    char auth_hdr[600];
    snprintf(auth_hdr, sizeof(auth_hdr), "Authorization: Bearer %s", tok);
    const char *user_url = (prov == ZL_PROV_GITLAB)
        ? "https://gitlab.com/api/v4/user"
        : "https://api.github.com/user";
    const char *accept_hdr = (prov == ZL_PROV_GITLAB)
        ? "Accept: application/json"
        : "Accept: application/vnd.github+json";

    long ucode = 0;
    char *ubody = NULL;
    size_t ulen = 0;
    bool ok = http->request_mem(user_url, auth_hdr, accept_hdr, &ucode, &ubody, &ulen, http->ctx);
    bool used_gl_priv = false;
    if (prov == ZL_PROV_GITLAB && (!ok || ucode == 401)) {
        free(ubody);
        ubody = NULL;
        ulen = 0;
        snprintf(auth_hdr, sizeof(auth_hdr), "PRIVATE-TOKEN: %s", tok);
        ok = http->request_mem(user_url, auth_hdr, accept_hdr, &ucode, &ubody, &ulen, http->ctx);
        used_gl_priv = true;
    }

    if (!ok || ucode != 200 || !ubody) {
        free(ubody);
        wipe_buf(auth_hdr, sizeof(auth_hdr));
        wipe_buf(tok, sizeof(tok));
        if (out_status && st_cap) {
            if (ucode == 401 || ucode == 403) {
                snprintf(out_status, st_cap, "%s rejected token (HTTP %ld).",
                         (prov == ZL_PROV_GITLAB) ? "GitLab" : "GitHub", ucode);
            } else {
                snprintf(out_status, st_cap, "Verification failed (HTTP %ld).", ucode);
            }
        }
        if (out_detail && dt_cap) {
            snprintf(out_detail, dt_cap, "Check network connection and %s token scopes (%s).",
                     (prov == ZL_PROV_GITLAB) ? "GitLab" : "GitHub",
                     (prov == ZL_PROV_GITLAB) ? "read_api" : "repo");
        }
        return false;
    }

    char uname[64] = { 0 };
    if (!zl_json_get_str(ubody, (prov == ZL_PROV_GITLAB) ? "username" : "login", uname, sizeof(uname)) || !uname[0]) {
        free(ubody);
        wipe_buf(auth_hdr, sizeof(auth_hdr));
        wipe_buf(tok, sizeof(tok));
        if (out_status && st_cap) snprintf(out_status, st_cap, "Unexpected user JSON response.");
        return false;
    }
    free(ubody);

    /* Verify private repo access for rizkybayuu/ZuCompleluxe */
    const char *repo_url = (prov == ZL_PROV_GITLAB)
        ? "https://gitlab.com/api/v4/projects/rizkybayuu%2FZuCompleluxe"
        : "https://api.github.com/repos/rizkybayuu/ZuCompleluxe";
    if (!used_gl_priv) snprintf(auth_hdr, sizeof(auth_hdr), "Authorization: Bearer %s", tok);
    else snprintf(auth_hdr, sizeof(auth_hdr), "PRIVATE-TOKEN: %s", tok);

    long rcode = 0;
    char *rbody = NULL;
    size_t rlen = 0;
    bool rok_http = http->request_mem(repo_url, auth_hdr, accept_hdr, &rcode, &rbody, &rlen, http->ctx);
    free(rbody);
    bool repo_ok = (rok_http && rcode == 200);

    if (prov == ZL_PROV_GITLAB) {
        snprintf(auth->gl_user, sizeof(auth->gl_user), "%s", uname);
        snprintf(auth->gl_token, sizeof(auth->gl_token), "%s", tok);
        auth->gl_connected = true;
        auth->gl_repo_ok = repo_ok;
    } else {
        snprintf(auth->gh_user, sizeof(auth->gh_user), "%s", uname);
        snprintf(auth->gh_token, sizeof(auth->gh_token), "%s", tok);
        auth->gh_connected = true;
        auth->gh_repo_ok = repo_ok;
    }
    zl_repo_auth_save(auth);
    wipe_buf(auth_hdr, sizeof(auth_hdr));
    wipe_buf(tok, sizeof(tok));

    if (out_status && st_cap) {
        snprintf(out_status, st_cap, "Connected as @%s", uname);
    }
    if (out_detail && dt_cap) {
        if (repo_ok) {
            snprintf(out_detail, dt_cap,
                     "Verified private access to rizkybayuu/ZuCompleluxe. Full Edition downloads & updates unlocked.");
        } else {
            snprintf(out_detail, dt_cap,
                     "Signed in, but rizkybayuu/ZuCompleluxe returned HTTP %ld (tester access required for Full Edition).",
                     rcode);
        }
    }
    return true;
}

void zl_repo_auth_disconnect(ZlRepoAuth *auth, int prov) {
    if (!auth) return;
    if (prov == ZL_PROV_GITLAB) {
        auth->gl_user[0] = '\0';
        wipe_buf(auth->gl_token, sizeof(auth->gl_token));
        auth->gl_connected = false;
        auth->gl_repo_ok = false;
    } else {
        auth->gh_user[0] = '\0';
        wipe_buf(auth->gh_token, sizeof(auth->gh_token));
        auth->gh_connected = false;
        auth->gh_repo_ok = false;
    }
    zl_repo_auth_save(auth);
}

bool zl_repo_auth_format_header(const ZlRepoAuth *auth, int prov, bool gitlab_private_hdr, char *out_hdr, size_t cap) {
    if (!auth || !out_hdr || cap == 0) return false;
    out_hdr[0] = '\0';
    if (prov == ZL_PROV_GITLAB) {
        if (!auth->gl_connected || !auth->gl_token[0]) return false;
        snprintf(out_hdr, cap, "%s%s",
                 gitlab_private_hdr ? "PRIVATE-TOKEN: " : "Authorization: Bearer ",
                 auth->gl_token);
        return true;
    }
    if (!auth->gh_connected || !auth->gh_token[0]) return false;
    snprintf(out_hdr, cap, "Authorization: Bearer %s", auth->gh_token);
    return true;
}
