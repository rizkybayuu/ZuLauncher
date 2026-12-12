#ifndef ZL_ARCHIVE_H
#define ZL_ARCHIVE_H

#include "zl_fs.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns true if archive_path has a supported extension:
 * .zip, .rar, .7z, .tar, .tar.gz, .tgz, .tar.bz2, .tbz2, .tar.xz, .txz, .tar.zst, .tzst */
bool zl_archive_is_supported(const char *path);

/* Returns true if path specifically has a .zip extension. */
bool zl_archive_is_zip(const char *path);

/* Strip compound (.tar.gz) or single (.zip, .rar, .7z, ...) archive extension from a filename. */
void zl_archive_strip_ext(const char *filename, char *out, size_t cap);

/* Extract supported archive into dst_dir cleanly.
 * ZIP/TAR/TAR.GZ/TGZ use built-in extractors; RAR/7Z/TAR.XZ/TAR.BZ2/TAR.ZST
 * use platform native tools (bsdtar/unrar/7z/tar on Linux, tar.exe/7z.exe/UnRAR.exe on Windows). */
bool zl_archive_extract_to_dir(const char *archive_path, const char *dst_dir, char *err_buf, size_t err_cap);

#ifdef __cplusplus
}
#endif

#endif /* ZL_ARCHIVE_H */
