#ifndef ZL_WIN_HTTP_H
#define ZL_WIN_HTTP_H

#include "../core/zl_repo_auth.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

bool zl_win_http_get(const char *url, char **out_body, size_t *out_len, void *ctx);
bool zl_win_http_download(const char *url, const char *dst_path, void *ctx);
const ZlHttpTransport *zl_win_http_transport(void);

#ifdef __cplusplus
}
#endif

#endif /* ZL_WIN_HTTP_H */
