#ifndef ZL_MACOS_BRIDGE_H
#define ZL_MACOS_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 1 on OK, 0 on cancel, -1 on error. */
int  zl_macos_pick_folder(const char *start_dir, const char *title, char *out_path, size_t out_sz);
int  zl_macos_pick_file(const char *start_dir, const char *title, char *out_path, size_t out_sz);
int  zl_macos_save_file(const char *start_dir, const char *suggested_name, const char *title, const char *def_ext, char *out_path, size_t out_sz);
void zl_macos_open_url(const char *url);
bool zl_macos_is_dark_mode(void);
bool zl_macos_get_resources_dir(char *out_dir, size_t out_sz);
bool zl_macos_get_app_bundle_path(char *out_dir, size_t out_sz);

#ifdef __cplusplus
}
#endif

#endif /* ZL_MACOS_BRIDGE_H */
