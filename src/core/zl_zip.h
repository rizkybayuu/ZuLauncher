#ifndef ZL_ZIP_H
#define ZL_ZIP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char     name[512];
    uint16_t method;
    uint32_t crc32;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint64_t lfh_offset;
    bool     is_dir;
} ZlZipEntry;

typedef struct {
    FILE       *fp;
    uint64_t    file_size;
    ZlZipEntry *entries;
    size_t      count;
} ZlZipArchive;

/* Opens a regular ZIP or PE executable containing an appended ZIP overlay (before any WIN_CERTIFICATE). */
bool zl_zip_open(const char *path, ZlZipArchive *out);
void zl_zip_close(ZlZipArchive *z);

/* Extract one entry to malloc'd buffer. */
bool zl_zip_extract_entry_mem(ZlZipArchive *z, const ZlZipEntry *e, uint8_t **out_buf, size_t *out_size);

/* Extract all files whose archive paths pass zl_path_is_safe_rel; strips optional strip_prefix if non-NULL. */
bool zl_zip_extract_all(ZlZipArchive *z, const char *dst_dir, const char *strip_prefix, bool overwrite);

#ifdef __cplusplus
}
#endif

#endif /* ZL_ZIP_H */
