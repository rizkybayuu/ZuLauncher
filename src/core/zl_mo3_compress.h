#ifndef ZL_MO3_COMPRESS_H
#define ZL_MO3_COMPRESS_H

#include "zl_fs.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t orig_size;
    uint64_t new_size;
    int      samples_compressed;
    bool     already_compressed;
    bool     not_it_format;
} ZlMo3CompressStats;

/* Losslessly compress an uncompressed Impulse Tracker (.it / IMPM-named .mo3)
 * music file in-place using standard IT215 double-delta bitpacking.
 * If the file is already compressed (true MO3 or IT214/IT215), returns true
 * with already_compressed = true and leaves the file untouched.
 * If the compressed result is not smaller, leaves the original file untouched. */
bool zl_mo3_compress_file_in_place(
    const char *mo3_path,
    ZlMo3CompressStats *out_stats,
    zl_log_fn logger,
    void *log_ctx
);

#ifdef __cplusplus
}
#endif

#endif /* ZL_MO3_COMPRESS_H */
