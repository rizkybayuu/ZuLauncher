#ifndef ZL_REPO_AUTH_H
#define ZL_REPO_AUTH_H

#include "zl_fs.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZL_PROV_GITHUB 0
#define ZL_PROV_GITLAB 1

typedef struct {
    bool (*request_mem)(
        const char *url,
        const char *auth_hdr,
        const char *accept_hdr,
        long *out_http_code,
        char **out_body,
        size_t *out_len,
        void *ctx
    );
    bool (*download_file)(
        const char *url,
        const char *auth_hdr,
        const char *accept_hdr,
        const char *dst_path,
        long *out_http_code,
        void *ctx
    );
    void *ctx;
} ZlHttpTransport;

typedef struct {
    char conf_dir[ZL_PATH_MAX];
    char gh_user[64];
    char gh_token[512];
    bool gh_connected;
    bool gh_repo_ok;
    char gl_user[64];
    char gl_token[512];
    bool gl_connected;
    bool gl_repo_ok;
} ZlRepoAuth;

/* Resolve per-user private app config dir (XDG/HOME/.config/ZuLauncher or %APPDATA%\ZuLauncher). */
void zl_repo_auth_default_conf_dir(char *out_dir, size_t cap);

void zl_repo_auth_init(ZlRepoAuth *auth, const char *conf_dir);
bool zl_repo_auth_load(ZlRepoAuth *auth);
bool zl_repo_auth_save(const ZlRepoAuth *auth);

/* Verify token_or_null (if NULL/empty, verifies stored token) against GitHub or GitLab API
   and checks private access to rizkybayuu/ZuCompleluxe. Never accesses external git stores. */
bool zl_repo_auth_verify(
    ZlRepoAuth *auth,
    int prov,
    const char *token_or_null,
    const ZlHttpTransport *http,
    char *out_status,
    size_t st_cap,
    char *out_detail,
    size_t dt_cap
);

void zl_repo_auth_disconnect(ZlRepoAuth *auth, int prov);

/* Format Authorization header for the provider token; returns false if not connected. */
bool zl_repo_auth_format_header(const ZlRepoAuth *auth, int prov, bool gitlab_private_hdr, char *out_hdr, size_t cap);

/* Helper: simple JSON object string field extractor (handles escaped quotes). */
bool zl_json_get_str(const char *json, const char *key, char *out_val, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* ZL_REPO_AUTH_H */
