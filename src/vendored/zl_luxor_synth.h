#ifndef ZL_LUXOR_SYNTH_H
#define ZL_LUXOR_SYNTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*zl_synth_log_fn)(const char *msg);

/* Strictly validates <luxor_dir>/data/data.mjz (magic "MJZ0" + core entries).
 * Does NOT read or require <luxor_dir>/data/data/ extracted folder. */
bool zl_mjz_validate(const char *luxor_dir, char *out_err, size_t err_sz);

/* Synthesizes all Luxor-themed images, 12-frame Green->Red pitcover & hole,
 * dialog controls, cursors, Help screen (no double-baked pyramid over P3),
 * 25 perm_thumbnails, 38 SFX *.ogg, and music/zuma.mo3 (IT 2.14 IMPM) into
 * <zuma_dir>, reading strictly from <luxor_dir>/data/data.mjz.
 *
 * Every overwritten vanilla file is backed up to <zuma_dir>/bak/<rel_path>
 * and recorded in <zuma_dir>/bak/.zl_deployed_manifest.txt so Restore Original
 * returns <zuma_dir> cleanly to vanilla Zuma Deluxe. */
bool zl_luxor_synth_apply(const char *zuma_dir, const char *luxor_dir, zl_synth_log_fn logger);

/* Restores all backed-up Luxor-synthesized files and deletes newly created ones. */
bool zl_luxor_synth_restore(const char *zuma_dir, zl_synth_log_fn logger);

#ifdef __cplusplus
}
#endif

#endif /* ZL_LUXOR_SYNTH_H */
