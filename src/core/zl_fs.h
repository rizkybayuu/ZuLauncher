#ifndef ZL_FS_H
#define ZL_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZL_PATH_MAX 1024

typedef void (*zl_log_fn)(const char *msg, void *ctx);

typedef struct {
    char     rel_path[ZL_PATH_MAX];
    bool     is_dir;
    uint64_t size;
    uint64_t mtime;
} ZlWalkEntry;

typedef int (*zl_walk_cb)(const ZlWalkEntry *entry, void *ctx);

void zl_path_normalize_slashes(char *path);
void zl_path_join(char *dst, size_t cap, const char *base, const char *rel);
void zl_path_dirname(const char *path, char *out, size_t cap);
const char *zl_path_basename(const char *path);
int  zl_stricmp(const char *a, const char *b);
bool zl_path_is_safe_rel(const char *rel);

bool zl_dir_exists(const char *path);
bool zl_file_exists(const char *path);
bool zl_get_file_info(const char *path, uint64_t *out_size, uint64_t *out_mtime);
bool zl_resolve_ci_file(const char *root, const char *rel, char *out_abs, size_t cap);
bool zl_resolve_ci_dir(const char *root, const char *rel, char *out_abs, size_t cap);

bool zl_mkdir_p(const char *dir);
bool zl_copy_file(const char *src, const char *dst);
bool zl_hardlink_or_copy(const char *src, const char *dst);
bool zl_write_bytes(const char *dst, const void *data, size_t size);
bool zl_read_file_alloc(const char *src, uint8_t **out_buf, size_t *out_size, size_t max_bytes);
bool zl_copy_tree(const char *src_dir, const char *dst_dir, bool use_hardlink);
bool zl_rm_tree(const char *path);
bool zl_remove_file(const char *path);
bool zl_rename_path(const char *old_path, const char *new_path);

int  zl_walk_dir(const char *root_dir, zl_walk_cb cb, void *ctx);
bool zl_files_equal(const char *path_a, const char *path_b);
void zl_sanitize_slot_name(const char *in, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* ZL_FS_H */
