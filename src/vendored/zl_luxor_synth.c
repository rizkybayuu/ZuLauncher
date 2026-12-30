/*
 * zl_luxor_synth.c - Pure-C MJZ0 Archive Reader & Luxor-Themed Asset Synthesizer
 *
 * Strictly reads <luxor_dir>/data/data.mjz (zero dependency on extracted
 * data/data/ folder) and synthesizes all ZuLuxer assets directly into
 * <zuma_dir> using only portable C99 + single-header stb codecs:
 *   - third_party/stb/stb_image.h       (JPG/TGA/PNG/GIF decode)
 *   - third_party/stb/stb_image_write.h (PNG/JPG encode)
 *   - third_party/stb/stb_vorbis.c      (OGG Vorbis decode -> IT 2.14 IMPM)
 *
 * Generated outputs:
 *   - HUD & sprites: menubar.png, menubutton.png, gauge.png, gaugegreen.png,
 *     toadlives.png, baBallBlue/Yellow/Red/Green/Purple/White/Black.png, coin.png
 *   - 12-frame Luxor Pyramid danger indicator:
 *     hole.gif + _hole.gif (88x88 cast shadow)
 *     pitcover.gif + _pitcover.gif (88x1056, Green -> Yellow -> Orange -> Red
 *     with authentic warning2.jpg red diamond + warning.jpg flare!)
 *   - Help screens: helpfront.png + helpback.png (NO double-baked pyramid over
 *     P3 (65,20), because Zuma HelpScreen draws real IMAGE_HOLE/COVER there!)
 *   - Cursors: cursor_pointer.gif (gold body lum>55, shadow preserved)
 *   - Clears stale cached/perm thumbnails for spiralbgv23..47 so Zuma renders
 *     crisp native 320x240 PNG thumbnails with the live Luxor pyramid & shadow
 *   - 38 SFX *.ogg copied directly from data.mjz (100% SHA-256 verified map)
 *   - music/zuma.mo3 (uncompressed IT 2.14 IMPM from Giza-Music-*.ogg + win/over)
 *   - Non-destructive backup into bak/ + bak/.zl_deployed_manifest.txt
 */

#include "zl_luxor_synth.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#  include <direct.h>
#  include <windows.h>
#  define ZL_MKDIR(p) _mkdir(p)
#else
#  include <dirent.h>
#  include <strings.h>
#  include <unistd.h>
#  define ZL_MKDIR(p) mkdir(p, 0755)
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_THREAD_LOCALS
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_TGA
#define STBI_ONLY_GIF
#include "../../third_party/stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_write.h"

/* stb_vorbis full decode (used for OGG -> IT 2.14 IMPM music/zuma.mo3) */
#define STB_VORBIS_NO_STDIO
#include "../../third_party/stb/stb_vorbis.c"

/* ---------------- Path & FS Helpers ---------------- */
static void zl_logf(zl_synth_log_fn logger, const char *fmt, ...) {
    if (!logger) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    logger(buf);
}

static void zl_join_path(char *out, size_t cap, const char *a, const char *b) {
    size_t la = strlen(a);
    while (la > 0 && (a[la - 1] == '/' || a[la - 1] == '\\')) la--;
#ifdef _WIN32
    snprintf(out, cap, "%.*s\\%s", (int)la, a, b);
    for (char *p = out; *p; p++) if (*p == '/') *p = '\\';
#else
    snprintf(out, cap, "%.*s/%s", (int)la, a, b);
    for (char *p = out; *p; p++) if (*p == '\\') *p = '/';
#endif
}

static void zl_mkdir_p(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char c = tmp[i];
            tmp[i] = '\0';
            ZL_MKDIR(tmp);
            tmp[i] = c;
        }
    }
    ZL_MKDIR(tmp);
}

static bool zl_file_exists(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFREG) != 0;
}

static bool zl_copy_file(const char *src, const char *dst) {
    FILE *fi = fopen(src, "rb");
    if (!fi) return false;
    if (strcmp(src, dst) != 0) remove(dst);
    FILE *fo = fopen(dst, "wb");
    if (!fo) { fclose(fi); return false; }
    uint8_t buf[16384];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), fi)) > 0) {
        if (fwrite(buf, 1, n, fo) != n) { ok = false; break; }
    }
    fclose(fi);
    fclose(fo);
    return ok;
}

static bool zl_write_bytes(const char *dst, const void *data, size_t sz) {
    remove(dst);
    FILE *f = fopen(dst, "wb");
    if (!f) return false;
    bool ok = (sz == 0) || (fwrite(data, 1, sz, f) == sz);
    fclose(f);
    return ok;
}

static uint8_t *zl_read_file(const char *path, size_t *out_sz) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = (sz > 0) ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (rd != (size_t)sz) { free(buf); return NULL; }
    buf[sz] = 0;
    if (out_sz) *out_sz = (size_t)sz;
    return buf;
}

/* ---------------- Non-Destructive Backup Tracker ---------------- */
typedef struct {
    char zuma_dir[1024];
    char bak_dir[1024];
    char manifest_path[1024];
    FILE *manifest;
    char **prior_deployed;
    size_t prior_cnt;
    size_t prior_cap;
} ZlBackupCtx;

static void zl_bak_load_prior_manifest(ZlBackupCtx *ctx, const char *filename) {
    char path[1024];
    zl_join_path(path, sizeof(path), ctx->bak_dir, filename);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\r' || line[l - 1] == '\n')) line[--l] = '\0';
        if (l == 0) continue;
        for (size_t i = 0; i < l; i++) {
            if (line[i] == '\\') line[i] = '/';
        }
        bool dup = false;
        for (size_t i = 0; i < ctx->prior_cnt; i++) {
#ifdef _WIN32
            if (_stricmp(ctx->prior_deployed[i], line) == 0) { dup = true; break; }
#else
            if (strcasecmp(ctx->prior_deployed[i], line) == 0) { dup = true; break; }
#endif
        }
        if (dup) continue;
        if (ctx->prior_cnt == ctx->prior_cap) {
            size_t nc = ctx->prior_cap ? ctx->prior_cap * 2 : 64;
            char **ns = (char **)realloc(ctx->prior_deployed, nc * sizeof(char *));
            if (!ns) break;
            ctx->prior_deployed = ns;
            ctx->prior_cap = nc;
        }
        char *copy = strdup(line);
        if (copy) ctx->prior_deployed[ctx->prior_cnt++] = copy;
    }
    fclose(f);
}

static void zl_bak_init(ZlBackupCtx *ctx, const char *zuma_dir) {
    memset(ctx, 0, sizeof(*ctx));
    snprintf(ctx->zuma_dir, sizeof(ctx->zuma_dir), "%s", zuma_dir);
    zl_join_path(ctx->bak_dir, sizeof(ctx->bak_dir), zuma_dir, "bak");
    zl_mkdir_p(ctx->bak_dir);
    zl_bak_load_prior_manifest(ctx, ".zc_deployed_manifest.txt");
    zl_bak_load_prior_manifest(ctx, ".zl_deployed_manifest.txt");
    zl_join_path(ctx->manifest_path, sizeof(ctx->manifest_path), ctx->bak_dir, ".zl_deployed_manifest.txt");
    ctx->manifest = fopen(ctx->manifest_path, "a");
}

static void zl_bak_close(ZlBackupCtx *ctx) {
    if (ctx->manifest) { fclose(ctx->manifest); ctx->manifest = NULL; }
    for (size_t i = 0; i < ctx->prior_cnt; i++) {
        free(ctx->prior_deployed[i]);
    }
    free(ctx->prior_deployed);
    ctx->prior_deployed = NULL;
    ctx->prior_cnt = 0;
    ctx->prior_cap = 0;
}

static void zl_bak_ensure_parent(const char *full_path) {
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", full_path);
    char *s1 = strrchr(tmp, '/');
    char *s2 = strrchr(tmp, '\\');
    char *sl = s1 > s2 ? s1 : s2;
    if (sl) { *sl = '\0'; zl_mkdir_p(tmp); }
}

static bool zl_ends_with_ci(const char *s, const char *suffix) {
    size_t sl = strlen(s), xl = strlen(suffix);
    if (sl < xl) return false;
#ifdef _WIN32
    return _stricmp(s + sl - xl, suffix) == 0;
#else
    return strcasecmp(s + sl - xl, suffix) == 0;
#endif
}

static bool zl_starts_with_ci(const char *s, const char *prefix) {
    size_t pl = strlen(prefix);
#ifdef _WIN32
    return _strnicmp(s, prefix, pl) == 0;
#else
    return strncasecmp(s, prefix, pl) == 0;
#endif
}

/* Case-insensitive relative file lookup (e.g. "images/hole.gif" -> "images/Hole.gif").
 * Returns true if an existing file matching case-insensitively was found. */
static bool zl_find_ci_rel(const char *root, const char *rel_path, char *out_rel, size_t cap) {
#ifdef _WIN32
    char abs_p[1024];
    zl_join_path(abs_p, sizeof(abs_p), root, rel_path);
    if (zl_file_exists(abs_p)) {
        snprintf(out_rel, cap, "%s", rel_path);
        return true;
    }
    return false;
#else
    char norm[1024];
    snprintf(norm, sizeof(norm), "%s", rel_path);
    for (char *p = norm; *p; p++) if (*p == '\\') *p = '/';

    char dir_part[1024];
    const char *base = norm;
    char *slash = strrchr(norm, '/');
    if (slash) {
        *slash = '\0';
        snprintf(dir_part, sizeof(dir_part), "%s", norm);
        base = slash + 1;
    } else {
        dir_part[0] = '\0';
    }

    char abs_dir[1024];
    if (dir_part[0]) zl_join_path(abs_dir, sizeof(abs_dir), root, dir_part);
    else snprintf(abs_dir, sizeof(abs_dir), "%s", root);

    DIR *d = opendir(abs_dir);
    if (!d) return false;
    bool found = false;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.' && (de->d_name[1] == '\0' || (de->d_name[1] == '.' && de->d_name[2] == '\0')))
            continue;
        if (strcasecmp(de->d_name, base) == 0) {
            if (dir_part[0]) snprintf(out_rel, cap, "%s/%s", dir_part, de->d_name);
            else snprintf(out_rel, cap, "%s", de->d_name);
            found = true;
            break;
        }
    }
    closedir(d);
    return found;
#endif
}

/* Prepares destination path for writing a Luxor-synthesized file.
 * On case-sensitive filesystems (Linux), resolves any existing case-variant
 * filename (e.g. Hole.gif vs hole.gif) so vanilla files are backed up & replaced
 * in-place with zero duplicate shadows. */
static bool zl_bak_should_skip_backup(const ZlBackupCtx *ctx, const char *rel_path) {
    if (!ctx || !rel_path || !rel_path[0]) return true;
    char norm[1024];
    snprintf(norm, sizeof(norm), "%s", rel_path);
    for (char *p = norm; *p; p++) if (*p == '\\') *p = '/';

    char tmp[1024];
    if (zl_find_ci_rel(ctx->bak_dir, norm, tmp, sizeof(tmp))) return true;

    for (size_t i = 0; i < ctx->prior_cnt; i++) {
#ifdef _WIN32
        if (_stricmp(ctx->prior_deployed[i], norm) == 0) return true;
#else
        if (strcasecmp(ctx->prior_deployed[i], norm) == 0) return true;
#endif
    }

    if (zl_starts_with_ci(norm, "fonts/") &&
        (zl_ends_with_ci(norm, ".png") || zl_ends_with_ci(norm, ".webp"))) {
        return true;
    }

    static const char *const k_never_vanilla[] = {
        "images/baDotz_extra.gif",
        "images/DialogButtonLocked.jpg",
        "images/_Dialogbuttonlocked.gif",
        "images/DialogButtonLocked.png",
        "images/baBallBlack.gif",
        "images/baBallBlack.png",
        "images/baAccuracyBlack.gif",
        "images/baBackwardsBlack.gif",
        "images/baBombBlack.gif",
        "images/baLightBlack.gif",
        "images/baSlowBlack.gif",
        "images/bonus_scarab.png",
        "images/zumaluxorlogo.png"
    };
    for (size_t i = 0; i < sizeof(k_never_vanilla) / sizeof(k_never_vanilla[0]); i++) {
#ifdef _WIN32
        if (_stricmp(norm, k_never_vanilla[i]) == 0) return true;
#else
        if (strcasecmp(norm, k_never_vanilla[i]) == 0) return true;
#endif
    }
    return false;
}

static void zl_bak_prepare(ZlBackupCtx *ctx, const char *rel_path, char *out_abs, size_t cap) {
    char effective_rel[1024];
    if (!zl_find_ci_rel(ctx->zuma_dir, rel_path, effective_rel, sizeof(effective_rel))) {
        snprintf(effective_rel, sizeof(effective_rel), "%s", rel_path);
    }
    zl_join_path(out_abs, cap, ctx->zuma_dir, effective_rel);
    zl_bak_ensure_parent(out_abs);
    char bak_abs[1024];
    zl_join_path(bak_abs, sizeof(bak_abs), ctx->bak_dir, effective_rel);
    if (zl_file_exists(out_abs) && !zl_bak_should_skip_backup(ctx, effective_rel)) {
        zl_bak_ensure_parent(bak_abs);
        zl_copy_file(out_abs, bak_abs);
    }
    if (ctx->manifest) {
        fprintf(ctx->manifest, "%s\n", effective_rel);
    }
}

/* Backs up and removes conflicting legacy .jpg/.gif/_<stem>.gif counterparts
 * before writing an RGBA .png sprite so SexyAppFramework never applies a stale
 * vanilla alpha mask or loads an older image extension over our Luxor PNG. */
static void zl_bak_hide_legacy_image(ZlBackupCtx *ctx, const char *stem) {
    static const char *const k_pats[4] = {
        "images/%s.jpg",
        "images/%s.gif",
        "images/_%s.gif",
        "images/_%s.jpg"
    };
    for (int i = 0; i < 4; i++) {
        char cand[256], actual_rel[1024];
        snprintf(cand, sizeof(cand), k_pats[i], stem);
        if (!zl_find_ci_rel(ctx->zuma_dir, cand, actual_rel, sizeof(actual_rel))) continue;
        char live_abs[1024], bak_abs[1024];
        zl_join_path(live_abs, sizeof(live_abs), ctx->zuma_dir, actual_rel);
        zl_join_path(bak_abs, sizeof(bak_abs), ctx->bak_dir, actual_rel);
        if (zl_file_exists(live_abs) && !zl_bak_should_skip_backup(ctx, actual_rel)) {
            zl_bak_ensure_parent(bak_abs);
            zl_copy_file(live_abs, bak_abs);
        }
        if (ctx->manifest) {
            fprintf(ctx->manifest, "%s\n", actual_rel);
        }
        remove(live_abs);
    }
}

/* Removes PopCap pre-cached sounds/cached_*.wav so the game decodes current *.ogg. */
static int zl_clear_cached_wavs(const char *zuma_dir) {
    char snd_dir[1024];
    zl_join_path(snd_dir, sizeof(snd_dir), zuma_dir, "sounds");
    int removed = 0;
#ifdef _WIN32
    char pattern[1056];
    snprintf(pattern, sizeof(pattern), "%s\\*", snd_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (zl_starts_with_ci(fd.cFileName, "cached_") && zl_ends_with_ci(fd.cFileName, ".wav")) {
                char p[1024];
                zl_join_path(p, sizeof(p), snd_dir, fd.cFileName);
                if (remove(p) == 0) removed++;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(snd_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (zl_starts_with_ci(de->d_name, "cached_") && zl_ends_with_ci(de->d_name, ".wav")) {
                char p[1024];
                zl_join_path(p, sizeof(p), snd_dir, de->d_name);
                if (remove(p) == 0) removed++;
            }
        }
        closedir(d);
    }
#endif
    return removed;
}

/* ---------------- Strict MJZ0 Reader ---------------- */
typedef struct {
    char path[128];
    uint32_t offset;
    uint32_t comp_size;
    uint32_t uncomp_size;
} ZlMjzEntry;

typedef struct {
    FILE *fp;
    ZlMjzEntry *entries;
    uint32_t count;
} ZlMjz;

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int zl_icmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower((unsigned char)(*a == '\\' ? '/' : *a));
        int cb = tolower((unsigned char)(*b == '\\' ? '/' : *b));
        if (ca != cb) return ca - cb;
        a++; b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static void zl_mjz_close(ZlMjz *m) {
    if (!m) return;
    if (m->fp) fclose(m->fp);
    free(m->entries);
    memset(m, 0, sizeof(*m));
}

static bool zl_mjz_open(const char *luxor_dir, ZlMjz *out, char *out_err, size_t err_sz) {
    memset(out, 0, sizeof(*out));
    if (!luxor_dir || !luxor_dir[0]) {
        if (out_err) snprintf(out_err, err_sz, "Luxor folder path is empty.");
        return false;
    }
    char data_dir[1024], mjz_path[1024];
    if (zl_file_exists(luxor_dir)) {
        snprintf(mjz_path, sizeof(mjz_path), "%s", luxor_dir);
    } else {
        zl_join_path(data_dir, sizeof(data_dir), luxor_dir, "data");
        zl_join_path(mjz_path, sizeof(mjz_path), data_dir, "data.mjz");
        if (!zl_file_exists(mjz_path)) {
            zl_join_path(mjz_path, sizeof(mjz_path), luxor_dir, "data.mjz");
        }
    }
    if (!zl_file_exists(mjz_path)) {
        if (out_err) snprintf(out_err, err_sz, "Missing data/data.mjz in selected Luxor path.");
        return false;
    }
    FILE *fp = fopen(mjz_path, "rb");
    if (!fp) {
        if (out_err) snprintf(out_err, err_sz, "Cannot open data/data.mjz.");
        return false;
    }
    uint8_t hdr[16];
    if (fread(hdr, 1, 16, fp) != 16 || memcmp(hdr, "MJZ0", 4) != 0) {
        fclose(fp);
        if (out_err) snprintf(out_err, err_sz, "Invalid MJZ0 archive header.");
        return false;
    }
    uint32_t total = rd_u32_le(hdr + 8);
    if (total == 0 || total > 65536u) {
        fclose(fp);
        if (out_err) snprintf(out_err, err_sz, "Invalid MJZ0 entry count (%u).", total);
        return false;
    }
    ZlMjzEntry *arr = (ZlMjzEntry *)calloc(total, sizeof(ZlMjzEntry));
    if (!arr) { fclose(fp); return false; }

    uint32_t kept = 0;
    for (uint32_t i = 0; i < total; i++) {
        uint8_t ent[144];
        if (fread(ent, 1, 144, fp) != 144) break;
        uint32_t is_dir = rd_u32_le(ent + 128);
        if (is_dir != 0) continue;
        memcpy(arr[kept].path, ent, 127);
        arr[kept].path[127] = '\0';
        for (char *p = arr[kept].path; *p; p++) if (*p == '\\') *p = '/';
        arr[kept].offset = rd_u32_le(ent + 132);
        arr[kept].comp_size = rd_u32_le(ent + 136);
        arr[kept].uncomp_size = rd_u32_le(ent + 140);
        kept++;
    }
    out->fp = fp;
    out->entries = arr;
    out->count = kept;
    return true;
}

static uint8_t *zl_mjz_read(const ZlMjz *m, const char *rel_path, size_t *out_sz) {
    if (out_sz) *out_sz = 0;
    for (uint32_t i = 0; i < m->count; i++) {
        if (zl_icmp(m->entries[i].path, rel_path) == 0) {
            uint32_t sz = m->entries[i].comp_size;
            if (sz == 0 || sz != m->entries[i].uncomp_size) return NULL;
            uint8_t *buf = (uint8_t *)malloc(sz);
            if (!buf) return NULL;
            if (fseek(m->fp, (long)m->entries[i].offset, SEEK_SET) != 0) { free(buf); return NULL; }
            if (fread(buf, 1, sz, m->fp) != sz) { free(buf); return NULL; }
            if (out_sz) *out_sz = sz;
            return buf;
        }
    }
    return NULL;
}

static bool zl_mjz_has(const ZlMjz *m, const char *rel_path) {
    for (uint32_t i = 0; i < m->count; i++) {
        if (zl_icmp(m->entries[i].path, rel_path) == 0) return true;
    }
    return false;
}

bool zl_mjz_validate(const char *luxor_dir, char *out_err, size_t err_sz) {
    ZlMjz m;
    if (!zl_mjz_open(luxor_dir, &m, out_err, err_sz)) return false;
    static const char *const k_req[] = {
        "data/bitmaps/game/pyramid_bottom.jpg",
        "data/bitmaps/game/hud.jpg",
        "data/bitmaps/dialogs/instructions.jpg",
        "data/music/Giza-Music-Level.ogg",
        "data/sound/launch_sphere.ogg"
    };
    for (size_t i = 0; i < sizeof(k_req) / sizeof(k_req[0]); i++) {
        if (!zl_mjz_has(&m, k_req[i])) {
            if (out_err) snprintf(out_err, err_sz, "Incomplete data.mjz (missing %s).", k_req[i]);
            zl_mjz_close(&m);
            return false;
        }
    }
    zl_mjz_close(&m);
    if (out_err) snprintf(out_err, err_sz, "OK: data.mjz verified.");
    return true;
}

/* ---------------- Lightweight RGBA Image Buffer ---------------- */
typedef struct {
    int w, h;
    uint8_t *px; /* RGBA 4 bytes/pixel */
} ZlImg;

static ZlImg zl_img_new(int w, int h) {
    ZlImg im;
    im.w = w;
    im.h = h;
    im.px = (uint8_t *)calloc((size_t)w * (size_t)h * 4, 1);
    return im;
}

static void zl_img_free(ZlImg *im) {
    if (im && im->px) { free(im->px); im->px = NULL; }
    if (im) im->w = im->h = 0;
}

static ZlImg zl_img_decode_mem(const uint8_t *data, size_t sz) {
    ZlImg im = {0, 0, NULL};
    if (!data || sz == 0) return im;
    int w = 0, h = 0, c = 0;
    uint8_t *px = stbi_load_from_memory(data, (int)sz, &w, &h, &c, 4);
    if (px) { im.w = w; im.h = h; im.px = px; }
    return im;
}

static ZlImg zl_mjz_load_img(const ZlMjz *m, const char *rgb_path, const char *alpha_path) {
    ZlImg out = {0, 0, NULL};
    size_t rsz = 0;
    uint8_t *rb = zl_mjz_read(m, rgb_path, &rsz);
    if (!rb) return out;
    out = zl_img_decode_mem(rb, rsz);
    free(rb);
    if (!out.px || !alpha_path) return out;

    size_t asz = 0;
    uint8_t *ab = zl_mjz_read(m, alpha_path, &asz);
    if (!ab) return out;
    ZlImg ai = zl_img_decode_mem(ab, asz);
    free(ab);
    if (ai.px) {
        for (int y = 0; y < out.h; y++) {
            int sy = (y * ai.h) / out.h;
            for (int x = 0; x < out.w; x++) {
                int sx = (x * ai.w) / out.w;
                const uint8_t *ap = ai.px + ((size_t)sy * (size_t)ai.w + (size_t)sx) * 4;
                uint8_t g = (uint8_t)((ap[0] * 77 + ap[1] * 150 + ap[2] * 29) >> 8);
                out.px[((size_t)y * (size_t)out.w + (size_t)x) * 4 + 3] = g;
            }
        }
        zl_img_free(&ai);
    }
    return out;
}

static ZlImg zl_img_crop(const ZlImg *src, int x0, int y0, int cw, int ch) {
    ZlImg out = zl_img_new(cw, ch);
    for (int y = 0; y < ch; y++) {
        int sy = y0 + y;
        if (sy < 0 || sy >= src->h) continue;
        for (int x = 0; x < cw; x++) {
            int sx = x0 + x;
            if (sx < 0 || sx >= src->w) continue;
            memcpy(out.px + ((size_t)y * (size_t)cw + (size_t)x) * 4,
                   src->px + ((size_t)sy * (size_t)src->w + (size_t)sx) * 4, 4);
        }
    }
    return out;
}

static ZlImg zl_img_resize(const ZlImg *src, int nw, int nh) {
    ZlImg out = zl_img_new(nw, nh);
    if (!src->px || nw <= 0 || nh <= 0) return out;
    for (int y = 0; y < nh; y++) {
        float fy = ((float)y + 0.5f) * ((float)src->h / (float)nh) - 0.5f;
        int y0 = (int)floorf(fy);
        float wy = fy - (float)y0;
        if (y0 < 0) { y0 = 0; wy = 0.0f; }
        int y1 = y0 + 1 < src->h ? y0 + 1 : src->h - 1;
        for (int x = 0; x < nw; x++) {
            float fx = ((float)x + 0.5f) * ((float)src->w / (float)nw) - 0.5f;
            int x0 = (int)floorf(fx);
            float wx = fx - (float)x0;
            if (x0 < 0) { x0 = 0; wx = 0.0f; }
            int x1 = x0 + 1 < src->w ? x0 + 1 : src->w - 1;
            const uint8_t *p00 = src->px + ((size_t)y0 * (size_t)src->w + (size_t)x0) * 4;
            const uint8_t *p10 = src->px + ((size_t)y0 * (size_t)src->w + (size_t)x1) * 4;
            const uint8_t *p01 = src->px + ((size_t)y1 * (size_t)src->w + (size_t)x0) * 4;
            const uint8_t *p11 = src->px + ((size_t)y1 * (size_t)src->w + (size_t)x1) * 4;
            uint8_t *dp = out.px + ((size_t)y * (size_t)nw + (size_t)x) * 4;
            for (int c = 0; c < 4; c++) {
                float top = (float)p00[c] * (1.0f - wx) + (float)p10[c] * wx;
                float bot = (float)p01[c] * (1.0f - wx) + (float)p11[c] * wx;
                int v = (int)(top * (1.0f - wy) + bot * wy + 0.5f);
                dp[c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
            }
        }
    }
    return out;
}

static void zl_img_blit_opaque(ZlImg *dst, const ZlImg *src, int dx, int dy) {
    for (int y = 0; y < src->h; y++) {
        int ty = dy + y;
        if (ty < 0 || ty >= dst->h) continue;
        for (int x = 0; x < src->w; x++) {
            int tx = dx + x;
            if (tx < 0 || tx >= dst->w) continue;
            memcpy(dst->px + ((size_t)ty * (size_t)dst->w + (size_t)tx) * 4,
                   src->px + ((size_t)y * (size_t)src->w + (size_t)x) * 4, 4);
        }
    }
}

static void zl_img_composite_over(ZlImg *dst, const ZlImg *src, int dx, int dy) {
    for (int y = 0; y < src->h; y++) {
        int ty = dy + y;
        if (ty < 0 || ty >= dst->h) continue;
        for (int x = 0; x < src->w; x++) {
            int tx = dx + x;
            if (tx < 0 || tx >= dst->w) continue;
            const uint8_t *sp = src->px + ((size_t)y * (size_t)src->w + (size_t)x) * 4;
            uint8_t *dp = dst->px + ((size_t)ty * (size_t)dst->w + (size_t)tx) * 4;
            float sa = (float)sp[3] / 255.0f;
            float da = (float)dp[3] / 255.0f;
            float oa = sa + da * (1.0f - sa);
            if (oa > 1e-4f) {
                for (int c = 0; c < 3; c++) {
                    float v = ((float)sp[c] * sa + (float)dp[c] * da * (1.0f - sa)) / oa;
                    dp[c] = (uint8_t)(v < 0.0f ? 0 : (v > 255.0f ? 255 : (int)(v + 0.5f)));
                }
            }
            dp[3] = (uint8_t)(oa * 255.0f + 0.5f);
        }
    }
}

static bool zl_save_png(const ZlImg *im, const char *path) {
    remove(path);
    return stbi_write_png(path, im->w, im->h, 4, im->px, im->w * 4) != 0;
}

static bool zl_save_jpg_rgb(const ZlImg *im, const char *path, int quality) {
    size_t n = (size_t)im->w * (size_t)im->h;
    uint8_t *rgb = (uint8_t *)malloc(n * 3);
    if (!rgb) return false;
    for (size_t i = 0; i < n; i++) {
        rgb[i * 3 + 0] = im->px[i * 4 + 0];
        rgb[i * 3 + 1] = im->px[i * 4 + 1];
        rgb[i * 3 + 2] = im->px[i * 4 + 2];
    }
    remove(path);
    int ok = stbi_write_jpg(path, im->w, im->h, 3, rgb, quality);
    free(rgb);
    return ok != 0;
}

/* Minimal pure-C GIF89a writer using simple 12-bit uncompressed/clear-code LZW
 * (valid standard GIF89a decoded by SexyApp/ImageLib, PIL, and browsers alike). */
typedef struct {
    FILE *fp;
    uint8_t block[255];
    int bcnt;
    uint32_t acc;
    int abits;
} ZlGifBitWriter;

static void gbw_flush(ZlGifBitWriter *bw) {
    if (bw->bcnt > 0) {
        fputc(bw->bcnt, bw->fp);
        fwrite(bw->block, 1, (size_t)bw->bcnt, bw->fp);
        bw->bcnt = 0;
    }
}

static void gbw_put_byte(ZlGifBitWriter *bw, uint8_t b) {
    bw->block[bw->bcnt++] = b;
    if (bw->bcnt == 255) gbw_flush(bw);
}

static void gbw_put_code(ZlGifBitWriter *bw, uint32_t code, int bits) {
    bw->acc |= (code << bw->abits);
    bw->abits += bits;
    while (bw->abits >= 8) {
        gbw_put_byte(bw, (uint8_t)(bw->acc & 0xFFu));
        bw->acc >>= 8;
        bw->abits -= 8;
    }
}

static void gbw_finish(ZlGifBitWriter *bw) {
    if (bw->abits > 0) {
        gbw_put_byte(bw, (uint8_t)(bw->acc & 0xFFu));
        bw->acc = 0;
        bw->abits = 0;
    }
    gbw_flush(bw);
    fputc(0, bw->fp); /* block terminator */
}

/* Writes an 8-bit indexed GIF89a from palette (256*3) + indices (w*h).
 * Uses clear code after every 126 literal pixels (9-bit codes) for 100%
 * spec-compliant, bug-free, zero-dependency encoding across all platforms. */
static bool zl_write_gif_indexed(const char *path, int w, int h,
                                 const uint8_t pal[768], const uint8_t *idx,
                                 int transp_idx) {
    remove(path);
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    fwrite("GIF89a", 1, 6, fp);
    uint8_t lsd[7];
    lsd[0] = (uint8_t)(w & 0xFF); lsd[1] = (uint8_t)((w >> 8) & 0xFF);
    lsd[2] = (uint8_t)(h & 0xFF); lsd[3] = (uint8_t)((h >> 8) & 0xFF);
    lsd[4] = 0xF7; /* GCT flag=1, color res=8bit, size=256 */
    lsd[5] = 0; lsd[6] = 0;
    fwrite(lsd, 1, 7, fp);
    fwrite(pal, 1, 768, fp);

    if (transp_idx >= 0 && transp_idx < 256) {
        uint8_t gce[8] = {0x21, 0xF9, 0x04, 0x01, 0x00, 0x00, (uint8_t)transp_idx, 0x00};
        fwrite(gce, 1, 8, fp);
    }

    uint8_t img_desc[10] = {
        0x2C, 0, 0, 0, 0,
        (uint8_t)(w & 0xFF), (uint8_t)((w >> 8) & 0xFF),
        (uint8_t)(h & 0xFF), (uint8_t)((h >> 8) & 0xFF),
        0x00
    };
    fwrite(img_desc, 1, 10, fp);
    fputc(8, fp); /* LZW min code size = 8 */

    ZlGifBitWriter bw;
    memset(&bw, 0, sizeof(bw));
    bw.fp = fp;
    gbw_put_code(&bw, 256, 9); /* Clear */
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) {
        gbw_put_code(&bw, idx[i], 9);
        if (((i + 1) % 240) == 0) gbw_put_code(&bw, 256, 9);
    }
    gbw_put_code(&bw, 257, 9); /* EOI */
    gbw_finish(&bw);
    fputc(0x3B, fp); /* GIF trailer */
    fclose(fp);
    return true;
}

static bool zl_save_gif_gray_alpha(const ZlImg *im, const char *path) {
    uint8_t pal[768];
    for (int i = 0; i < 256; i++) {
        pal[i * 3 + 0] = (uint8_t)i;
        pal[i * 3 + 1] = (uint8_t)i;
        pal[i * 3 + 2] = (uint8_t)i;
    }
    size_t n = (size_t)im->w * (size_t)im->h;
    uint8_t *idx = (uint8_t *)malloc(n);
    if (!idx) return false;
    for (size_t i = 0; i < n; i++) idx[i] = im->px[i * 4 + 3];
    bool ok = zl_write_gif_indexed(path, im->w, im->h, pal, idx, -1);
    free(idx);
    return ok;
}

/* Uniform 255-color Median-Cut quantizer (reserves index 0 for fixed bg color) */
typedef struct {
    uint8_t r, g, b;
    uint32_t count;
} ZlHistEntry;

typedef struct {
    int start, end;
    uint8_t rmin, rmax, gmin, gmax, bmin, bmax;
    int range;
    int axis; /* 0=R, 1=G, 2=B */
} ZlMcBox;

static int g_zl_mc_axis = 0;
static int zl_mc_cmp(const void *a, const void *b) {
    const ZlHistEntry *ea = (const ZlHistEntry *)a;
    const ZlHistEntry *eb = (const ZlHistEntry *)b;
    if (g_zl_mc_axis == 0) return (int)ea->r - (int)eb->r;
    if (g_zl_mc_axis == 1) return (int)ea->g - (int)eb->g;
    return (int)ea->b - (int)eb->b;
}

static void zl_mc_compute_bounds(const ZlHistEntry *h, ZlMcBox *box) {
    uint8_t r0 = 255, r1 = 0, g0 = 255, g1 = 0, b0 = 255, b1 = 0;
    for (int i = box->start; i < box->end; i++) {
        if (h[i].r < r0) r0 = h[i].r;
        if (h[i].r > r1) r1 = h[i].r;
        if (h[i].g < g0) g0 = h[i].g;
        if (h[i].g > g1) g1 = h[i].g;
        if (h[i].b < b0) b0 = h[i].b;
        if (h[i].b > b1) b1 = h[i].b;
    }
    box->rmin = r0; box->rmax = r1;
    box->gmin = g0; box->gmax = g1;
    box->bmin = b0; box->bmax = b1;
    int dr = r1 - r0, dg = g1 - g0, db = b1 - b0;
    if (dr >= dg && dr >= db) { box->range = dr; box->axis = 0; }
    else if (dg >= dr && dg >= db) { box->range = dg; box->axis = 1; }
    else { box->range = db; box->axis = 2; }
}

/* Builds up to 255 adaptive colors in pal[1*3..255*3], leaving pal[0..2] = (bg_r, bg_g, bg_b).
 * Caller supplies visible RGB samples (3 bytes each) of count n_vis. */
static int zl_median_cut_build(const uint8_t *vis_rgb, size_t n_vis,
                               uint8_t bg_r, uint8_t bg_g, uint8_t bg_b,
                               uint8_t pal[768]) {
    memset(pal, 0, 768);
    pal[0] = bg_r; pal[1] = bg_g; pal[2] = bg_b;
    if (n_vis == 0) return 0;

    /* Quantize slightly into 6-bit/channel hash? Exact 15-bit (5-5-5) histogram keeps
     * memory tiny (32768 buckets) while averaging exact 8-bit colors inside each bucket! */
    enum { HSIZE = 32768 };
    uint32_t *hcnt = (uint32_t *)calloc(HSIZE, sizeof(uint32_t));
    uint64_t *hsum_r = (uint64_t *)calloc(HSIZE, sizeof(uint64_t));
    uint64_t *hsum_g = (uint64_t *)calloc(HSIZE, sizeof(uint64_t));
    uint64_t *hsum_b = (uint64_t *)calloc(HSIZE, sizeof(uint64_t));
    if (!hcnt || !hsum_r || !hsum_g || !hsum_b) {
        free(hcnt); free(hsum_r); free(hsum_g); free(hsum_b);
        return 0;
    }
    for (size_t i = 0; i < n_vis; i++) {
        uint8_t r = vis_rgb[i * 3 + 0];
        uint8_t g = vis_rgb[i * 3 + 1];
        uint8_t b = vis_rgb[i * 3 + 2];
        int key = ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
        hcnt[key]++;
        hsum_r[key] += r;
        hsum_g[key] += g;
        hsum_b[key] += b;
    }

    int uniq = 0;
    for (int k = 0; k < HSIZE; k++) if (hcnt[k]) uniq++;
    ZlHistEntry *hist = (ZlHistEntry *)malloc((size_t)uniq * sizeof(ZlHistEntry));
    if (!hist) {
        free(hcnt); free(hsum_r); free(hsum_g); free(hsum_b);
        return 0;
    }
    int wi = 0;
    for (int k = 0; k < HSIZE; k++) {
        if (!hcnt[k]) continue;
        hist[wi].r = (uint8_t)((hsum_r[k] + hcnt[k] / 2) / hcnt[k]);
        hist[wi].g = (uint8_t)((hsum_g[k] + hcnt[k] / 2) / hcnt[k]);
        hist[wi].b = (uint8_t)((hsum_b[k] + hcnt[k] / 2) / hcnt[k]);
        hist[wi].count = hcnt[k];
        wi++;
    }
    free(hcnt); free(hsum_r); free(hsum_g); free(hsum_b);

    if (uniq <= 255) {
        for (int i = 0; i < uniq; i++) {
            pal[(i + 1) * 3 + 0] = hist[i].r;
            pal[(i + 1) * 3 + 1] = hist[i].g;
            pal[(i + 1) * 3 + 2] = hist[i].b;
        }
        free(hist);
        return uniq;
    }

    ZlMcBox boxes[255];
    int nbox = 1;
    boxes[0].start = 0;
    boxes[0].end = uniq;
    zl_mc_compute_bounds(hist, &boxes[0]);

    while (nbox < 255) {
        int best = -1, best_score = 0;
        for (int i = 0; i < nbox; i++) {
            if (boxes[i].end - boxes[i].start < 2) continue;
            if (boxes[i].range > best_score) {
                best_score = boxes[i].range;
                best = i;
            }
        }
        if (best < 0 || best_score == 0) break;

        g_zl_mc_axis = boxes[best].axis;
        qsort(hist + boxes[best].start,
              (size_t)(boxes[best].end - boxes[best].start),
              sizeof(ZlHistEntry), zl_mc_cmp);

        uint64_t total_w = 0;
        for (int i = boxes[best].start; i < boxes[best].end; i++) total_w += hist[i].count;
        uint64_t half_w = total_w / 2, acc = 0;
        int mid = boxes[best].start + 1;
        for (int i = boxes[best].start; i < boxes[best].end - 1; i++) {
            acc += hist[i].count;
            mid = i + 1;
            if (acc >= half_w) break;
        }

        ZlMcBox b2;
        b2.start = mid;
        b2.end = boxes[best].end;
        boxes[best].end = mid;
        zl_mc_compute_bounds(hist, &boxes[best]);
        zl_mc_compute_bounds(hist, &b2);
        boxes[nbox++] = b2;
    }

    for (int i = 0; i < nbox; i++) {
        uint64_t sr = 0, sg = 0, sb = 0, sw = 0;
        for (int j = boxes[i].start; j < boxes[i].end; j++) {
            uint64_t w = hist[j].count;
            sr += (uint64_t)hist[j].r * w;
            sg += (uint64_t)hist[j].g * w;
            sb += (uint64_t)hist[j].b * w;
            sw += w;
        }
        if (sw == 0) sw = 1;
        pal[(i + 1) * 3 + 0] = (uint8_t)((sr + sw / 2) / sw);
        pal[(i + 1) * 3 + 1] = (uint8_t)((sg + sw / 2) / sw);
        pal[(i + 1) * 3 + 2] = (uint8_t)((sb + sw / 2) / sw);
    }
    free(hist);
    return nbox;
}

static uint8_t zl_mc_nearest(uint8_t r, uint8_t g, uint8_t b, const uint8_t pal[768], int ncolors) {
    int best = 1;
    int best_d = 0x7FFFFFFF;
    for (int i = 1; i <= ncolors; i++) {
        int dr = (int)r - (int)pal[i * 3 + 0];
        int dg = (int)g - (int)pal[i * 3 + 1];
        int db = (int)b - (int)pal[i * 3 + 2];
        int d = dr * dr + dg * dg + db * db;
        if (d < best_d) {
            best_d = d;
            best = i;
            if (d == 0) break;
        }
    }
    return (uint8_t)best;
}

static bool zl_save_gif_rgb_pair(const ZlImg *im, const char *rgb_path, const char *alpha_path) {
    size_t n = (size_t)im->w * (size_t)im->h;
    uint8_t *vis = (uint8_t *)malloc(n * 3);
    if (!vis) return false;
    size_t n_vis = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t r = im->px[i * 4 + 0];
        uint8_t g = im->px[i * 4 + 1];
        uint8_t b = im->px[i * 4 + 2];
        uint8_t a = im->px[i * 4 + 3];
        if (a == 0 || (r <= 2 && g <= 2 && b <= 2)) continue;
        vis[n_vis * 3 + 0] = r;
        vis[n_vis * 3 + 1] = g;
        vis[n_vis * 3 + 2] = b;
        n_vis++;
    }
    uint8_t pal[768];
    int ncolors = zl_median_cut_build(vis, n_vis, 0, 0, 0, pal);
    free(vis);

    uint8_t *idx = (uint8_t *)malloc(n);
    if (!idx) return false;
    for (size_t i = 0; i < n; i++) {
        uint8_t r = im->px[i * 4 + 0];
        uint8_t g = im->px[i * 4 + 1];
        uint8_t b = im->px[i * 4 + 2];
        uint8_t a = im->px[i * 4 + 3];
        if (a == 0 || (r <= 2 && g <= 2 && b <= 2) || ncolors == 0) {
            idx[i] = 0;
        } else {
            idx[i] = zl_mc_nearest(r, g, b, pal, ncolors);
        }
    }
    bool ok = zl_write_gif_indexed(rgb_path, im->w, im->h, pal, idx, -1);
    free(idx);
    if (ok && alpha_path) ok = zl_save_gif_gray_alpha(im, alpha_path);
    return ok;
}

/* ---------------- Additional Image Helpers ---------------- */
static ZlImg zl_img_mirror_x(const ZlImg *src) {
    ZlImg out = zl_img_new(src->w, src->h);
    if (!src->px || !out.px) return out;
    for (int y = 0; y < src->h; y++) {
        for (int x = 0; x < src->w; x++) {
            memcpy(out.px + ((size_t)y * (size_t)src->w + (size_t)(src->w - 1 - x)) * 4,
                   src->px + ((size_t)y * (size_t)src->w + (size_t)x) * 4, 4);
        }
    }
    return out;
}

static void zl_blur_u8_1d(const uint8_t *src, uint8_t *dst, int len, int stride, int radius) {
    if (radius <= 0) {
        for (int i = 0; i < len; i++) dst[i * stride] = src[i * stride];
        return;
    }
    int win = radius * 2 + 1;
    for (int i = 0; i < len; i++) {
        int s = 0;
        for (int k = -radius; k <= radius; k++) {
            int j = i + k;
            if (j < 0) j = 0;
            else if (j >= len) j = len - 1;
            s += src[j * stride];
        }
        dst[i * stride] = (uint8_t)((s + win / 2) / win);
    }
}

static void zl_blur_alpha(uint8_t *a, int w, int h, int radius) {
    if (radius <= 0 || !a) return;
    size_t n = (size_t)w * (size_t)h;
    uint8_t *tmp = (uint8_t *)malloc(n);
    if (!tmp) return;
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < h; y++) {
            zl_blur_u8_1d(a + (size_t)y * (size_t)w, tmp + (size_t)y * (size_t)w, w, 1, radius);
        }
        for (int x = 0; x < w; x++) {
            zl_blur_u8_1d(tmp + x, a + x, h, w, radius);
        }
    }
    free(tmp);
}

static void zl_dilate3_alpha(const uint8_t *src, uint8_t *dst, int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t mx = 0;
            for (int dy = -1; dy <= 1; dy++) {
                int sy = y + dy;
                if (sy < 0 || sy >= h) continue;
                for (int dx = -1; dx <= 1; dx++) {
                    int sx = x + dx;
                    if (sx < 0 || sx >= w) continue;
                    uint8_t v = src[(size_t)sy * (size_t)w + (size_t)sx];
                    if (v > mx) mx = v;
                }
            }
            dst[(size_t)y * (size_t)w + (size_t)x] = mx;
        }
    }
}

static void zl_draw_rounded_rect_outline(ZlImg *im, int x0, int y0, int x1, int y1, int rad,
                                         uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= im->h) continue;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= im->w) continue;
            bool inside = false;
            bool border = false;
            int dx = 0, dy = 0;
            if (x < x0 + rad) dx = (x0 + rad) - x;
            else if (x > x1 - rad) dx = x - (x1 - rad);
            if (y < y0 + rad) dy = (y0 + rad) - y;
            else if (y > y1 - rad) dy = y - (y1 - rad);
            if (dx == 0 && dy == 0) {
                inside = true;
                border = (x == x0 || x == x1 || y == y0 || y == y1);
            } else {
                float d = sqrtf((float)(dx * dx + dy * dy));
                if (d <= (float)rad + 0.35f) {
                    inside = true;
                    if (d >= (float)rad - 0.85f) border = true;
                }
            }
            if (inside && border) {
                uint8_t *dp = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 4;
                dp[0] = r; dp[1] = g; dp[2] = b; dp[3] = a;
            }
        }
    }
}

/* ---------------- Asset Generators ---------------- */
static void zl_rgb_to_hsv(float r, float g, float b, float *h, float *s, float *v) {
    float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    float d = mx - mn;
    *v = mx;
    *s = mx > 1e-5f ? d / mx : 0.0f;
    if (d < 1e-5f) { *h = 0.0f; return; }
    if (mx == r) *h = fmodf((g - b) / d + 6.0f, 6.0f) / 6.0f;
    else if (mx == g) *h = ((b - r) / d + 2.0f) / 6.0f;
    else *h = ((r - g) / d + 4.0f) / 6.0f;
}

static void zl_hsv_to_rgb(float h, float s, float v, float *r, float *g, float *b) {
    float i = floorf(h * 6.0f);
    float f = h * 6.0f - i;
    float p = v * (1.0f - s);
    float q = v * (1.0f - f * s);
    float t = v * (1.0f - (1.0f - f) * s);
    switch (((int)i) % 6) {
        case 0: *r = v; *g = t; *b = p; break;
        case 1: *r = q; *g = v; *b = p; break;
        case 2: *r = p; *g = v; *b = t; break;
        case 3: *r = p; *g = q; *b = v; break;
        case 4: *r = t; *g = p; *b = v; break;
        default:*r = v; *g = p; *b = q; break;
    }
}

/* 1. HUD menubar.png (640x480) */
static bool zl_gen_menubar(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg hud = zl_mjz_load_img(m, "data/bitmaps/game/hud.jpg", NULL);
    if (!hud.px) return false;
    ZlImg out = zl_img_new(640, 480);
    ZlImg tile = zl_img_crop(&hud, 487, 0, 308, 36);
    for (int x0 = 0; x0 < 640; x0 += tile.w) {
        int cw = (640 - x0 < tile.w) ? (640 - x0) : tile.w;
        ZlImg sub = zl_img_crop(&tile, 0, 0, cw, 36);
        zl_img_blit_opaque(&out, &sub, x0, 0);
        zl_img_free(&sub);
    }
    ZlImg left_b = zl_img_crop(&hud, 0, 0, 4, 36);
    ZlImg right_b = zl_img_crop(&hud, 796, 0, 4, 36);
    zl_img_blit_opaque(&out, &left_b, 0, 0);
    zl_img_blit_opaque(&out, &right_b, 636, 0);
    ZlImg tl = zl_img_crop(&hud, 254, 0, 16, 36);
    ZlImg tm = zl_img_crop(&hud, 270, 0, 52, 36);
    ZlImg tr = zl_img_crop(&hud, 479, 0, 8, 36);
    zl_img_blit_opaque(&out, &tl, 400, 0);
    zl_img_blit_opaque(&out, &tm, 416, 0);
    zl_img_blit_opaque(&out, &tr, 468, 0);
    static const uint8_t sh[9] = {228, 192, 152, 113, 77, 47, 24, 10, 1};
    for (int i = 0; i < 9; i++) {
        for (int x = 0; x < 640; x++) {
            uint8_t *p = out.px + ((size_t)(36 + i) * 640 + (size_t)x) * 4;
            p[0] = p[1] = p[2] = 0;
            p[3] = sh[i];
        }
    }
    char dst[1024];
    zl_bak_hide_legacy_image(bak, "menubar");
    zl_bak_prepare(bak, "images/menubar.png", dst, sizeof(dst));
    bool ok = zl_save_png(&out, dst);
    zl_img_free(&hud); zl_img_free(&tile); zl_img_free(&left_b); zl_img_free(&right_b);
    zl_img_free(&tl); zl_img_free(&tm); zl_img_free(&tr); zl_img_free(&out);
    return ok;
}

/* 2. menubutton.png (297x28: 3x 99x28 cells, 1:1 native 27px height, zero resampling) */
static bool zl_gen_menubutton(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg sheet = zl_mjz_load_img(m, "data/bitmaps/game/button_menu.jpg", "data/bitmaps/game/button_menu_alpha.tga");
    if (!sheet.px) return false;
    ZlImg out = zl_img_new(297, 28);
    for (int i = 0; i < 3; i++) {
        ZlImg st = zl_img_crop(&sheet, 0, i * 27, 100, 27);
        ZlImg cr = zl_img_new(99, 27);
        /* Drop 1 flat middle column (x=50) to fit 100->99 width at crisp 1:1 native pixels */
        for (int y = 0; y < 27; y++) {
            const uint8_t *sr = st.px + (size_t)y * 100 * 4;
            uint8_t *dr = cr.px + (size_t)y * 99 * 4;
            memcpy(dr, sr, 50 * 4);
            memcpy(dr + 50 * 4, sr + 51 * 4, 49 * 4);
        }
        zl_img_composite_over(&out, &cr, i * 99, 0);
        zl_img_free(&st); zl_img_free(&cr);
    }
    char dst[1024];
    zl_bak_hide_legacy_image(bak, "menubutton");
    zl_bak_prepare(bak, "images/menubutton.png", dst, sizeof(dst));
    bool ok = zl_save_png(&out, dst);
    zl_img_free(&sheet); zl_img_free(&out);
    return ok;
}

/* 3. gauge.png + gaugegreen.png (62x23) */
static bool zl_gen_gauges(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg prog = zl_mjz_load_img(m, "data/bitmaps/game/progress.jpg", NULL);
    if (!prog.px) return false;
    ZlImg bar = zl_img_resize(&prog, 62, 13);
    ZlImg gr = zl_img_new(62, 23);
    ZlImg gy = zl_img_new(62, 23);
    for (int y = 0; y < 13; y++) {
        for (int x = 0; x < 62; x++) {
            const uint8_t *sp = bar.px + ((size_t)y * 62 + (size_t)x) * 4;
            uint8_t a = 255;
            if ((y == 0 || y == 12) && (x == 0 || x == 61)) a = 0;
            else if ((y == 0 || y == 12) && (x == 1 || x == 60)) a = 160;
            uint8_t *dr = gr.px + ((size_t)(10 + y) * 62 + (size_t)x) * 4;
            dr[0] = sp[0]; dr[1] = sp[1]; dr[2] = sp[2]; dr[3] = a;
            float h, s, v, r, g, b;
            zl_rgb_to_hsv(sp[0] / 255.0f, sp[1] / 255.0f, sp[2] / 255.0f, &h, &s, &v);
            s = s * 0.95f; if (s > 1.0f) s = 1.0f;
            v = v * 1.03f; if (v > 1.0f) v = 1.0f;
            zl_hsv_to_rgb(0.165f, s, v, &r, &g, &b);
            uint8_t *dy = gy.px + ((size_t)(10 + y) * 62 + (size_t)x) * 4;
            dy[0] = (uint8_t)(r * 255.0f); dy[1] = (uint8_t)(g * 255.0f); dy[2] = (uint8_t)(b * 255.0f); dy[3] = a;
        }
    }
    char p1[1024], p2[1024];
    zl_bak_hide_legacy_image(bak, "gauge");
    zl_bak_hide_legacy_image(bak, "gaugegreen");
    zl_bak_prepare(bak, "images/gauge.png", p1, sizeof(p1));
    zl_bak_prepare(bak, "images/gaugegreen.png", p2, sizeof(p2));
    bool ok = zl_save_png(&gr, p1) && zl_save_png(&gy, p2);
    zl_img_free(&prog); zl_img_free(&bar); zl_img_free(&gr); zl_img_free(&gy);
    return ok;
}

/* 4. toadlives.png (24x26 Ankh) */
static bool zl_gen_toadlives(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg ankh = zl_mjz_load_img(m, "data/bitmaps/particles/ankh.jpg", "data/bitmaps/particles/ankh_alpha.tga");
    if (!ankh.px) return false;
    int x0 = ankh.w, y0 = ankh.h, x1 = 0, y1 = 0;
    for (int y = 0; y < ankh.h; y++) {
        for (int x = 0; x < ankh.w; x++) {
            if (ankh.px[((size_t)y * (size_t)ankh.w + (size_t)x) * 4 + 3] > 20) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 < x0 || y1 < y0) { zl_img_free(&ankh); return false; }
    ZlImg crop = zl_img_crop(&ankh, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    int tw = 15, th = 24;
    ZlImg sc = zl_img_resize(&crop, tw, th);
    ZlImg out = zl_img_new(24, 26);
    int px = 4, py = 1;
    uint8_t *bin_a = (uint8_t *)calloc((size_t)tw * (size_t)th, 1);
    uint8_t *dil_a = (uint8_t *)calloc((size_t)tw * (size_t)th, 1);
    if (bin_a && dil_a) {
        for (int i = 0; i < tw * th; i++) {
            bin_a[i] = (sc.px[i * 4 + 3] > 48) ? 255 : 0;
        }
        zl_dilate3_alpha(bin_a, dil_a, tw, th);
        for (int y = 0; y < th; y++) {
            for (int x = 0; x < tw; x++) {
                uint8_t da = (uint8_t)(dil_a[y * tw + x] * 0.85f);
                if (da > 0) {
                    uint8_t *dp = out.px + ((size_t)(py + y) * 24 + (size_t)(px + x)) * 4;
                    dp[0] = 12; dp[1] = 18; dp[2] = 36; dp[3] = da;
                }
            }
        }
    }
    free(bin_a); free(dil_a);
    zl_img_composite_over(&out, &sc, px, py);
    char dst[1024];
    zl_bak_hide_legacy_image(bak, "toadlives");
    zl_bak_prepare(bak, "images/toadlives.png", dst, sizeof(dst));
    bool ok = zl_save_png(&out, dst);
    zl_img_free(&ankh); zl_img_free(&crop); zl_img_free(&sc); zl_img_free(&out);
    return ok;
}

/* 5. baBall*.png (32x1024 vertical strips) + coin.png (36x1028) */
static bool zl_gen_balls_and_coin(const ZlMjz *m, ZlBackupCtx *bak) {
    static const struct { const char *out_name; const char *stem; const char *mjz_rgb; } k_balls[7] = {
        { "images/baBallBlue.png",   "baBallBlue",   "data/bitmaps/game/ball_1.jpg" },
        { "images/baBallYellow.png", "baBallYellow", "data/bitmaps/game/ball_2.jpg" },
        { "images/baBallRed.png",    "baBallRed",    "data/bitmaps/game/ball_3.jpg" },
        { "images/baBallGreen.png",  "baBallGreen",  "data/bitmaps/game/ball_4.jpg" },
        { "images/baBallPurple.png", "baBallPurple", "data/bitmaps/game/ball_5.jpg" },
        { "images/baBallWhite.png",  "baBallWhite",  "data/bitmaps/game/ball_6.jpg" },
        { "images/baBallBlack.png",  "baBallBlack",  "data/bitmaps/game/ball_7.jpg" },
    };
    bool ok = true;
    for (int b = 0; b < 7; b++) {
        ZlImg sheet = zl_mjz_load_img(m, k_balls[b].mjz_rgb, "data/bitmaps/game/ball_alpha.tga");
        if (!sheet.px) { ok = false; continue; }
        ZlImg strip = zl_img_new(32, 1024);
        for (int i = 0; i < 32; i++) {
            ZlImg fr = zl_img_crop(&sheet, i * 32, 0, 32, 32);
            zl_img_blit_opaque(&strip, &fr, 0, i * 32);
            zl_img_free(&fr);
        }
        char dst[1024];
        zl_bak_hide_legacy_image(bak, k_balls[b].stem);
        zl_bak_prepare(bak, k_balls[b].out_name, dst, sizeof(dst));
        if (!zl_save_png(&strip, dst)) ok = false;
        zl_img_free(&sheet); zl_img_free(&strip);
    }

    ZlImg coin_s = zl_mjz_load_img(m, "data/bitmaps/game/coin.jpg", "data/bitmaps/game/coin_alpha.tga");
    if (coin_s.px) {
        ZlImg strip = zl_img_new(36, 1028);
        for (int i = 0; i < 32; i++) {
            ZlImg fr = zl_img_crop(&coin_s, (i % 16) * 32, 0, 32, 32);
            ZlImg fw = zl_img_resize(&fr, 34, 32);
            zl_img_blit_opaque(&strip, &fw, 1, i * 32);
            zl_img_free(&fr); zl_img_free(&fw);
        }
        char dst[1024];
        zl_bak_hide_legacy_image(bak, "coin");
        zl_bak_prepare(bak, "images/coin.png", dst, sizeof(dst));
        if (!zl_save_png(&strip, dst)) ok = false;
        zl_img_free(&coin_s); zl_img_free(&strip);
    } else {
        ok = false;
    }
    return ok;
}

/* 6. 12-frame Luxor Pyramid pitcover*.gif + _pitcover*.gif (88x1056) for all 15 directional masks
 *    (B=1, L=2, R=4, T=8) & hole.gif + _hole.gif (88x88) */
static ZlImg zl_pyr_align75(const ZlImg *src, int ox, int oy) {
    ZlImg out = zl_img_new(75, 75);
    for (int y = 0; y < 75; y++) {
        int sy = oy + y;
        if (sy < 0 || sy >= src->h) continue;
        for (int x = 0; x < 75; x++) {
            int sx = ox + x;
            if (sx < 0 || sx >= src->w) continue;
            const uint8_t *sp = src->px + ((size_t)sy * (size_t)src->w + (size_t)sx) * 4;
            uint8_t *dp = out.px + ((size_t)y * 75 + (size_t)x) * 4;
            dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
        }
    }
    return out;
}

static bool zl_pyr_write_strip(const ZlImg *base, const ZlImg *w2, const ZlImg *w1,
                               ZlBackupCtx *bak, const char *stem) {
    const int CW = 88, CH = 88;

    /* Detect green emerald diamond mask */
    float gem_mask[88 * 88];
    float sum_x = 0.0f, sum_y = 0.0f, sum_w = 0.0f;
    int gx0 = CW, gx1 = 0, gy0 = CH, gy1 = 0;
    for (int y = 0; y < CH; y++) {
        for (int x = 0; x < CW; x++) {
            const uint8_t *p = base->px + ((size_t)y * CW + (size_t)x) * 4;
            int mx_rb = p[0] > p[2] ? p[0] : p[2];
            int gs = (int)p[1] - mx_rb;
            float gm = (gs > 22 && p[3] > 200) ? 1.0f : 0.0f;
            gem_mask[y * CW + x] = gm;
            if (gm > 0.5f) {
                sum_x += (float)x; sum_y += (float)y; sum_w += 1.0f;
                if (x < gx0) gx0 = x;
                if (x > gx1) gx1 = x;
                if (y < gy0) gy0 = y;
                if (y > gy1) gy1 = y;
            }
        }
    }
    int gcx = sum_w > 0 ? (int)(sum_x / sum_w + 0.5f) : 43;
    int gcy = sum_w > 0 ? (int)(sum_y / sum_w + 0.5f) : 44;
    int gw = (gx1 >= gx0) ? (gx1 - gx0 + 1) : 17;
    int gh = (gy1 >= gy0) ? (gy1 - gy0 + 1) : 17;

    /* Soften gem mask slightly (3x3 box) */
    float gm_blur[88 * 88];
    for (int y = 0; y < CH; y++) {
        for (int x = 0; x < CW; x++) {
            float s = 0.0f; int c = 0;
            for (int dy = -1; dy <= 1; dy++) {
                int sy = y + dy; if (sy < 0 || sy >= CH) continue;
                for (int dx = -1; dx <= 1; dx++) {
                    int sx = x + dx; if (sx < 0 || sx >= CW) continue;
                    s += gem_mask[sy * CW + sx]; c++;
                }
            }
            gm_blur[y * CW + x] = s / (float)c;
        }
    }

    ZlImg strip = zl_img_new(CW, CH * 12);
    for (int f = 0; f < 12; f++) {
        ZlImg fr = zl_img_new(CW, CH);
        memcpy(fr.px, base->px, (size_t)CW * (size_t)CH * 4);
        float t = (float)f / 11.0f;

        if (f > 0) {
            for (int i = 0; i < CW * CH; i++) {
                float gm = gm_blur[i];
                if (gm <= 0.01f) continue;
                uint8_t *p = fr.px + (size_t)i * 4;
                float lum = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
                float v = (lum - 0.12f) * 1.25f;
                if (v < 0.0f) v = 0.0f;
                if (v > 1.0f) v = 1.0f;
                float yr = v * 255.0f * 1.15f, yg = v * 255.0f * 0.92f, yb = powf(v, 2.2f) * 140.0f;
                float or_ = v * 255.0f * 1.25f, og = v * 255.0f * 0.45f, ob = powf(v, 2.6f) * 95.0f;
                float rr = v * 255.0f * 1.38f + 24.0f, rg = powf(v, 1.8f) * 60.0f, rb = powf(v, 2.4f) * 70.0f;
                float tr, tg, tb;
                if (t <= 0.32f) {
                    float u = t / 0.32f;
                    tr = p[0] * (1.0f - u) + yr * u;
                    tg = p[1] * (1.0f - u) + yg * u;
                    tb = p[2] * (1.0f - u) + yb * u;
                } else if (t <= 0.60f) {
                    float u = (t - 0.32f) / 0.28f;
                    tr = yr * (1.0f - u) + or_ * u;
                    tg = yg * (1.0f - u) + og * u;
                    tb = yb * (1.0f - u) + ob * u;
                } else {
                    float u = (t - 0.60f) / 0.40f;
                    tr = or_ * (1.0f - u) + rr * u;
                    tg = og * (1.0f - u) + rg * u;
                    tb = ob * (1.0f - u) + rb * u;
                }
                float r0 = p[0] * (1.0f - gm) + tr * gm;
                float g0 = p[1] * (1.0f - gm) + tg * gm;
                float b0 = p[2] * (1.0f - gm) + tb * gm;
                p[0] = (uint8_t)(r0 < 0 ? 0 : (r0 > 255 ? 255 : r0));
                p[1] = (uint8_t)(g0 < 0 ? 0 : (g0 > 255 ? 255 : g0));
                p[2] = (uint8_t)(b0 < 0 ? 0 : (b0 > 255 ? 255 : b0));
            }
        }

        if (f >= 6) {
            int w2_idx = (f - 6) * 5 + 8; if (w2_idx > 31) w2_idx = 31;
            ZlImg wc = zl_img_crop(w2, w2_idx * 18, 0, 18, 18);
            int tw = gw + 2, th = gh + 2;
            ZlImg ws = zl_img_resize(&wc, tw, th);
            float str = 0.30f + 0.60f * ((float)(f - 6) / 5.0f);
            int ox = gcx - tw / 2, oy = gcy - th / 2;
            for (int y = 0; y < th; y++) {
                int ty = oy + y; if (ty < 0 || ty >= CH) continue;
                for (int x = 0; x < tw; x++) {
                    int tx = ox + x; if (tx < 0 || tx >= CW) continue;
                    const uint8_t *sp = ws.px + ((size_t)y * (size_t)tw + (size_t)x) * 4;
                    uint8_t *dp = fr.px + ((size_t)ty * CW + (size_t)tx) * 4;
                    for (int c = 0; c < 3; c++) {
                        int nv = (int)((float)dp[c] + (float)sp[c] * str);
                        dp[c] = (uint8_t)(nv > 255 ? 255 : nv);
                    }
                    int mx = sp[0] > sp[1] ? (sp[0] > sp[2] ? sp[0] : sp[2]) : (sp[1] > sp[2] ? sp[1] : sp[2]);
                    int na = (int)((float)mx * str * 1.4f);
                    if (na > 255) na = 255;
                    if (na > dp[3]) dp[3] = (uint8_t)na;
                }
            }
            zl_img_free(&wc); zl_img_free(&ws);
        }

        if (f >= 8) {
            static const int k_w1[4] = {1, 3, 5, 7};
            ZlImg fc = zl_img_crop(w1, k_w1[f - 8] * 45, 0, 45, 45);
            float fsc = 0.40f + 0.72f * ((float)(f - 8) / 3.0f);
            int ox = gcx - 22, oy = gcy - 22;
            for (int y = 0; y < 45; y++) {
                int ty = oy + y; if (ty < 0 || ty >= CH) continue;
                for (int x = 0; x < 45; x++) {
                    int tx = ox + x; if (tx < 0 || tx >= CW) continue;
                    const uint8_t *sp = fc.px + ((size_t)y * 45 + (size_t)x) * 4;
                    uint8_t *dp = fr.px + ((size_t)ty * CW + (size_t)tx) * 4;
                    float fa = ((float)sp[3] / 255.0f) * fsc;
                    if (fa > 1.0f) fa = 1.0f;
                    int nr = (int)(dp[0] + sp[0] * 1.18f * fa);
                    int ng = (int)(dp[1] + sp[1] * 0.64f * fa);
                    int nb = (int)(dp[2] + sp[2] * 0.34f * fa);
                    dp[0] = (uint8_t)(nr > 255 ? 255 : nr);
                    dp[1] = (uint8_t)(ng > 255 ? 255 : ng);
                    dp[2] = (uint8_t)(nb > 255 ? 255 : nb);
                    int na = (int)(fa * 225.0f);
                    if (na > dp[3]) dp[3] = (uint8_t)(na > 255 ? 255 : na);
                }
            }
            zl_img_free(&fc);
        }

        /* Clear RGB where alpha == 0 */
        for (int i = 0; i < CW * CH; i++) {
            if (fr.px[i * 4 + 3] == 0) fr.px[i * 4 + 0] = fr.px[i * 4 + 1] = fr.px[i * 4 + 2] = 0;
        }
        zl_img_blit_opaque(&strip, &fr, 0, f * CH);
        zl_img_free(&fr);
    }

    char rel_png[128], p_png[1024];
    snprintf(rel_png, sizeof(rel_png), "images/%s.png", stem);
    zl_bak_hide_legacy_image(bak, stem);
    zl_bak_prepare(bak, rel_png, p_png, sizeof(p_png));
    bool ok = zl_save_png(&strip, p_png);
    zl_img_free(&strip);
    return ok;
}

static bool zl_gen_pyramid_pit(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg pyr_b_raw = zl_mjz_load_img(m, "data/bitmaps/game/pyramid_bottom.jpg", "data/bitmaps/game/pyramid_bottom_alpha.tga");
    ZlImg pyr_l_raw = zl_mjz_load_img(m, "data/bitmaps/game/pyramid_left.jpg",   "data/bitmaps/game/pyramid_left_alpha.tga");
    ZlImg pyr_r_raw = zl_mjz_load_img(m, "data/bitmaps/game/pyramid_right.jpg",  "data/bitmaps/game/pyramid_right_alpha.tga");
    ZlImg pyr_d_raw = zl_mjz_load_img(m, "data/bitmaps/game/pyramid_dual.jpg",   "data/bitmaps/game/pyramid_dual_alpha.tga");
    ZlImg shd = zl_mjz_load_img(m, "data/bitmaps/game/pyramid_shadow.jpg", "data/bitmaps/game/pyramid_shadow_alpha.tga");
    ZlImg w2  = zl_mjz_load_img(m, "data/bitmaps/particles/warning2.jpg", NULL);
    ZlImg w1  = zl_mjz_load_img(m, "data/bitmaps/particles/warning.jpg", "data/bitmaps/particles/warning_alpha.tga");
    if (!pyr_b_raw.px || !pyr_l_raw.px || !pyr_r_raw.px || !pyr_d_raw.px || !shd.px || !w2.px || !w1.px) {
        zl_img_free(&pyr_b_raw); zl_img_free(&pyr_l_raw); zl_img_free(&pyr_r_raw); zl_img_free(&pyr_d_raw);
        zl_img_free(&shd); zl_img_free(&w2); zl_img_free(&w1);
        return false;
    }

    const int CW = 88, CH = 88, DX = 6, DY = 7;

    /* hole.png: cast shadow base (single 32-bit RGBA PNG, exact Luxor map.ui 0,0 offset & native alpha) */
    ZlImg hole = zl_img_new(CW, CH);
    for (int y = 0; y < CH; y++) {
        int sy = y - (DY - 2);
        for (int x = 0; x < CW; x++) {
            int sx = x - DX;
            float a = 0.0f;
            if (sy >= 0 && sy < shd.h && sx >= 0 && sx < shd.w) {
                a = (float)shd.px[((size_t)sy * (size_t)shd.w + (size_t)sx) * 4 + 3];
            }
            int ed = x;
            if (CW - 1 - x < ed) ed = CW - 1 - x;
            if (y < ed) ed = y;
            if (CH - 1 - y < ed) ed = CH - 1 - y;
            float fade = ed < 5 ? (float)ed / 5.0f : 1.0f;
            uint8_t *dp = hole.px + ((size_t)y * CW + (size_t)x) * 4;
            dp[0] = dp[1] = dp[2] = 0;
            dp[3] = (uint8_t)(a * fade);
        }
    }

    char h_png[1024];
    zl_bak_hide_legacy_image(bak, "hole");
    zl_bak_prepare(bak, "images/hole.png", h_png, sizeof(h_png));
    bool ok = zl_save_png(&hole, h_png);
    zl_img_free(&hole);

    /* hole_rot.png (136x2584 = 19 frames of 136x136, delta = -45..+45 deg step 5):
     * Single 32-bit RGBA PNG fixed top-left sunlight cast shadow matched to SexyAppFramework CCW residual rotation. */
    {
        const int RW = 136, RH = 136, RF = 19;
        const float RCX = 67.5f, RCY = 68.5f;
        const float SUN_DX = 9.0f, SUN_DY = 17.5f;
        ZlImg rstrip = zl_img_new(RW, RH * RF);
        uint8_t *tmp_a = (uint8_t *)malloc((size_t)RW * (size_t)RH);
        uint8_t *tmp_b = (uint8_t *)malloc((size_t)RW * (size_t)RH);
        if (tmp_a && tmp_b) {
            for (int f = 0; f < RF; f++) {
                ZlImg fr = zl_img_new(RW, RH);
                if (f == 9) {
                    /* Frame 9 (0 deg): exact native Luxor pyramid_shadow (0,0 drift, native alpha_max=152) */
                    for (int y = 0; y < RH; y++) {
                        int sy = y - (DY + 24 - 2);
                        for (int x = 0; x < RW; x++) {
                            int sx = x - (DX + 24);
                            float a = 0.0f;
                            if (sy >= 0 && sy < shd.h && sx >= 0 && sx < shd.w) {
                                a = (float)shd.px[((size_t)sy * (size_t)shd.w + (size_t)sx) * 4 + 3];
                            }
                            int ed = x;
                            if (RW - 1 - x < ed) ed = RW - 1 - x;
                            if (y < ed) ed = y;
                            if (RH - 1 - y < ed) ed = RH - 1 - y;
                            float fade = ed < 4 ? (float)ed / 4.0f : 1.0f;
                            uint8_t *dp = fr.px + ((size_t)y * RW + (size_t)x) * 4;
                            dp[0] = dp[1] = dp[2] = 0;
                            dp[3] = (uint8_t)(a * fade);
                        }
                    }
                } else {
                    float deg = (float)(f * 5 - 45);
                    float rad = deg * (3.14159265358979323846f / 180.0f);
                    float cs = cosf(rad), sn = sinf(rad);
                    /* 8 points: 4 rotated base corners (+-35) + 4 sun-projected corners (+-30 + sun) */
                    float pts[8][2];
                    static const float k_sgn[4][2] = { {-1,-1}, {1,-1}, {1,1}, {-1,1} };
                    for (int i = 0; i < 4; i++) {
                        float bx = k_sgn[i][0] * 35.0f, by = k_sgn[i][1] * 35.0f;
                        pts[i][0] = RCX + bx * cs + by * sn;
                        pts[i][1] = RCY - bx * sn + by * cs;
                        float tx = k_sgn[i][0] * 30.0f, ty = k_sgn[i][1] * 30.0f;
                        pts[4 + i][0] = RCX + tx * cs + ty * sn + SUN_DX;
                        pts[4 + i][1] = RCY - tx * sn + ty * cs + SUN_DY;
                    }
                    /* Sort points by (x, y) and compute Andrew's monotone chain convex hull */
                    for (int i = 0; i < 8; i++) {
                        for (int j = i + 1; j < 8; j++) {
                            if (pts[j][0] < pts[i][0] || (pts[j][0] == pts[i][0] && pts[j][1] < pts[i][1])) {
                                float tx = pts[i][0], ty = pts[i][1];
                                pts[i][0] = pts[j][0]; pts[i][1] = pts[j][1];
                                pts[j][0] = tx; pts[j][1] = ty;
                            }
                        }
                    }
                    float hull[16][2];
                    int hn = 0;
                    for (int i = 0; i < 8; i++) {
                        while (hn >= 2) {
                            float cx = (hull[hn-1][0] - hull[hn-2][0]) * (pts[i][1] - hull[hn-2][1]) -
                                       (hull[hn-1][1] - hull[hn-2][1]) * (pts[i][0] - hull[hn-2][0]);
                            if (cx <= 0.0f) hn--; else break;
                        }
                        hull[hn][0] = pts[i][0]; hull[hn][1] = pts[i][1]; hn++;
                    }
                    int t_low = hn + 1;
                    for (int i = 7; i >= 0; i--) {
                        while (hn >= t_low) {
                            float cx = (hull[hn-1][0] - hull[hn-2][0]) * (pts[i][1] - hull[hn-2][1]) -
                                       (hull[hn-1][1] - hull[hn-2][1]) * (pts[i][0] - hull[hn-2][0]);
                            if (cx <= 0.0f) hn--; else break;
                        }
                        hull[hn][0] = pts[i][0]; hull[hn][1] = pts[i][1]; hn++;
                    }
                    if (hn > 1) hn--; /* drop duplicate start point */

                    /* Rasterize convex hull */
                    memset(tmp_a, 0, (size_t)RW * (size_t)RH);
                    for (int y = 0; y < RH; y++) {
                        float py = (float)y + 0.5f;
                        for (int x = 0; x < RW; x++) {
                            float px = (float)x + 0.5f;
                            int inside = 1;
                            for (int i = 0; i < hn; i++) {
                                int j = (i + 1) % hn;
                                float cx = (hull[j][0] - hull[i][0]) * (py - hull[i][1]) -
                                           (hull[j][1] - hull[i][1]) * (px - hull[i][0]);
                                if (cx < 0.0f) { inside = 0; break; }
                            }
                            if (inside) tmp_a[(size_t)y * RW + (size_t)x] = 152;
                        }
                    }
                    /* 2-pass separable box blur (radius=4) for soft Gaussian-like penumbra */
                    for (int pass = 0; pass < 2; pass++) {
                        for (int y = 0; y < RH; y++) {
                            for (int x = 0; x < RW; x++) {
                                int s = 0, c = 0;
                                for (int dx = -4; dx <= 4; dx++) {
                                    int sx = x + dx;
                                    if (sx >= 0 && sx < RW) { s += tmp_a[(size_t)y * RW + (size_t)sx]; c++; }
                                }
                                tmp_b[(size_t)y * RW + (size_t)x] = (uint8_t)(s / c);
                            }
                        }
                        for (int y = 0; y < RH; y++) {
                            for (int x = 0; x < RW; x++) {
                                int s = 0, c = 0;
                                for (int dy = -4; dy <= 4; dy++) {
                                    int sy = y + dy;
                                    if (sy >= 0 && sy < RH) { s += tmp_b[(size_t)sy * RW + (size_t)x]; c++; }
                                }
                                tmp_a[(size_t)y * RW + (size_t)x] = (uint8_t)(s / c);
                            }
                        }
                    }
                    for (int y = 0; y < RH; y++) {
                        for (int x = 0; x < RW; x++) {
                            int ed = x;
                            if (RW - 1 - x < ed) ed = RW - 1 - x;
                            if (y < ed) ed = y;
                            if (RH - 1 - y < ed) ed = RH - 1 - y;
                            float fade = ed < 4 ? (float)ed / 4.0f : 1.0f;
                            uint8_t *dp = fr.px + ((size_t)y * RW + (size_t)x) * 4;
                            dp[0] = dp[1] = dp[2] = 0;
                            dp[3] = (uint8_t)((float)tmp_a[(size_t)y * RW + (size_t)x] * fade * 0.59f);
                        }
                    }
                }
                zl_img_blit_opaque(&rstrip, &fr, 0, f * RH);
                zl_img_free(&fr);
            }
            char hr_png[1024];
            zl_bak_hide_legacy_image(bak, "hole_rot");
            zl_bak_prepare(bak, "images/hole_rot.png", hr_png, sizeof(hr_png));
            ok &= zl_save_png(&rstrip, hr_png);
        }
        free(tmp_a);
        free(tmp_b);
        zl_img_free(&rstrip);
    }

    /* Align all 4 native Luxor pyramids to canonical 75x75 (gem centered at ~37,37) */
    ZlImg pb = zl_pyr_align75(&pyr_b_raw, 0, 2);
    ZlImg pl = zl_pyr_align75(&pyr_l_raw, 3, 3);
    ZlImg pr = zl_pyr_align75(&pyr_r_raw, 0, 2);
    ZlImg pd = zl_pyr_align75(&pyr_d_raw, 3, 3);
    zl_img_free(&pyr_b_raw); zl_img_free(&pyr_l_raw); zl_img_free(&pyr_r_raw); zl_img_free(&pyr_d_raw);

    /* Synthesize Top-arch face by rotating pyramid_left 90 deg CW: (sx = y, sy = 74 - x) */
    ZlImg pt = zl_img_new(75, 75);
    double ref_sum[3] = {0, 0, 0}, src_sum[3] = {0, 0, 0};
    double ref_sq[3]  = {0, 0, 0}, src_sq[3]  = {0, 0, 0};
    int stat_n = 0;
    for (int y = 0; y < 75; y++) {
        for (int x = 0; x < 75; x++) {
            int sx = y, sy = 74 - x;
            const uint8_t *sp = pl.px + ((size_t)sy * 75 + (size_t)sx) * 4;
            uint8_t *dp = pt.px + ((size_t)y * 75 + (size_t)x) * 4;
            dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
            /* Match luminance statistics on top quadrant brick area outside the arch cutout & gem */
            if (y < x && y < 74 - x && (abs(x - 37) > 10 || abs(y - 37) > 10) &&
                sp[3] > 220 && (x < 18 || x > 56)) {
                const uint8_t *rp = pb.px + ((size_t)y * 75 + (size_t)x) * 4;
                if (rp[3] > 220) {
                    for (int c = 0; c < 3; c++) {
                        double rv = rp[c], sv = sp[c];
                        ref_sum[c] += rv; ref_sq[c] += rv * rv;
                        src_sum[c] += sv; src_sq[c] += sv * sv;
                    }
                    stat_n++;
                }
            }
        }
    }
    if (stat_n > 20) {
        float gain[3], bias[3];
        for (int c = 0; c < 3; c++) {
            double rm = ref_sum[c] / stat_n, sm = src_sum[c] / stat_n;
            double rvar = ref_sq[c] / stat_n - rm * rm;
            double svar = src_sq[c] / stat_n - sm * sm;
            double rsd = rvar > 1.0 ? sqrt(rvar) : 1.0;
            double ssd = svar > 1.0 ? sqrt(svar) : 1.0;
            double g = rsd / ssd;
            if (g < 0.80) g = 0.80;
            if (g > 1.25) g = 1.25;
            gain[c] = (float)g;
            bias[c] = (float)(rm - sm * g);
        }
        for (int y = 0; y < 75; y++) {
            for (int x = 0; x < 75; x++) {
                if (!(y < x && y < 74 - x)) continue;
                uint8_t *dp = pt.px + ((size_t)y * 75 + (size_t)x) * 4;
                if (dp[3] < 8) continue;
                for (int c = 0; c < 3; c++) {
                    float nv = (float)dp[c] * gain[c] + bias[c];
                    dp[c] = (uint8_t)(nv < 0.0f ? 0 : (nv > 255.0f ? 255 : nv));
                }
            }
        }
    }

    /* Bitmask tags: B=1, L=2, R=4, T=8 */
    static const char *const k_tags[16] = {
        NULL, "b", "l", "bl", "r", "br", "lr", "blr",
        "t", "tb", "tl", "tbl", "tr", "tbr", "tlr", "tblr"
    };

    for (int mask = 1; mask <= 15 && ok; mask++) {
        ZlImg comp = zl_img_new(75, 75);
        if (mask == 1) {
            memcpy(comp.px, pb.px, 75 * 75 * 4);
        } else if (mask == 2) {
            memcpy(comp.px, pl.px, 75 * 75 * 4);
        } else if (mask == 4) {
            memcpy(comp.px, pr.px, 75 * 75 * 4);
        } else if (mask == 6) {
            memcpy(comp.px, pd.px, 75 * 75 * 4);
        } else {
            const ZlImg *q_top   = (mask & 8) ? &pt : &pb;
            const ZlImg *q_bot   = (mask & 1) ? &pb : &pd;
            const ZlImg *q_left  = (mask & 2) ? &pl : &pb;
            const ZlImg *q_right = (mask & 4) ? &pr : &pb;
            for (int y = 0; y < 75; y++) {
                for (int x = 0; x < 75; x++) {
                    size_t idx = ((size_t)y * 75 + (size_t)x) * 4;
                    uint8_t *dp = comp.px + idx;
                    if (abs(x - 37) <= 9 && abs(y - 37) <= 9) {
                        const uint8_t *sp = pb.px + idx;
                        dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                        continue;
                    }
                    int d1 = x - y;       /* >0: top/right, <0: bottom/left */
                    int d2 = x + y - 74;  /* <0: top/left,  >0: bottom/right */
                    const ZlImg *src = NULL;
                    if (d1 >= 0 && d2 <= 0) src = q_top;
                    else if (d1 <= 0 && d2 >= 0) src = q_bot;
                    else if (d1 < 0 && d2 < 0) src = q_left;
                    else src = q_right;

                    /* Smooth 1px miter blend along diagonal seams */
                    const ZlImg *nb = NULL;
                    if (abs(d1) <= 1 && abs(d2) > 2) {
                        nb = (d2 < 0) ? ((src == q_top) ? q_left : q_top)
                                      : ((src == q_right) ? q_bot : q_right);
                    } else if (abs(d2) <= 1 && abs(d1) > 2) {
                        nb = (d1 > 0) ? ((src == q_top) ? q_right : q_top)
                                      : ((src == q_left) ? q_bot : q_left);
                    }
                    const uint8_t *sp = src->px + idx;
                    if (nb && nb != src) {
                        const uint8_t *np = nb->px + idx;
                        float w_s = 0.65f, w_n = 0.35f;
                        for (int c = 0; c < 4; c++) {
                            dp[c] = (uint8_t)(sp[c] * w_s + np[c] * w_n + 0.5f);
                        }
                    } else {
                        dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                    }
                }
            }
        }

        ZlImg base = zl_img_new(CW, CH);
        zl_img_blit_opaque(&base, &comp, DX, DY);
        zl_img_free(&comp);

        char stem[64];
        if (mask == 1) {
            snprintf(stem, sizeof(stem), "pitcover");
        } else {
            snprintf(stem, sizeof(stem), "pitcover_%s", k_tags[mask]);
        }
        ok &= zl_pyr_write_strip(&base, &w2, &w1, bak, stem);
        zl_img_free(&base);
    }

    zl_img_free(&pb); zl_img_free(&pl); zl_img_free(&pr); zl_img_free(&pd); zl_img_free(&pt);
    zl_img_free(&shd); zl_img_free(&w2); zl_img_free(&w1);
    return ok;
}

/* 7. dialogbutton.jpg + _dialogbutton.gif (360x48 = 3x 120x48, exact LINE 916 parity) */
static uint8_t zl_median_u8_16(uint8_t vals[16]) {
    for (int i = 1; i < 16; i++) {
        uint8_t v = vals[i];
        int j = i - 1;
        while (j >= 0 && vals[j] > v) { vals[j + 1] = vals[j]; j--; }
        vals[j + 1] = v;
    }
    return (uint8_t)((vals[7] + vals[8]) / 2);
}

static bool zl_gen_dialogbutton(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg src = zl_mjz_load_img(m, "data/bitmaps/dialogs/button_options.jpg", "data/bitmaps/dialogs/button_wide_alpha.tga");
    if (!src.px) return false;
    const int ST_H = src.h / 4;
    if (ST_H < 20 || src.w < 270) { zl_img_free(&src); return false; }
    ZlImg out = zl_img_new(360, 48);

    for (int s = 0; s < 3; s++) {
        int sy0 = s * ST_H;
        /* Build 107x27 button: left cap 0..15 (16px) + median(16..31) repeated 71px + right cap 250..269 (20px) */
        ZlImg btn = zl_img_new(107, ST_H);
        for (int y = 0; y < ST_H; y++) {
            const uint8_t *srow = src.px + (size_t)(sy0 + y) * (size_t)src.w * 4;
            uint8_t *drow = btn.px + (size_t)y * 107 * 4;
            /* Left cap (16px) */
            memcpy(drow, srow, 16 * 4);
            /* Median across x=16..31 (16 samples) */
            uint8_t mr[16], mg[16], mb[16], ma[16];
            for (int k = 0; k < 16; k++) {
                const uint8_t *p = srow + (16 + k) * 4;
                mr[k] = p[0]; mg[k] = p[1]; mb[k] = p[2]; ma[k] = p[3];
            }
            uint8_t med_r = zl_median_u8_16(mr);
            uint8_t med_g = zl_median_u8_16(mg);
            uint8_t med_b = zl_median_u8_16(mb);
            uint8_t med_a = zl_median_u8_16(ma);
            for (int x = 16; x < 87; x++) {
                drow[x * 4 + 0] = med_r;
                drow[x * 4 + 1] = med_g;
                drow[x * 4 + 2] = med_b;
                drow[x * 4 + 3] = med_a;
            }
            /* Right cap (250..269, 20px) */
            memcpy(drow + 87 * 4, srow + 250 * 4, 20 * 4);
            /* Zero RGB where alpha == 0 */
            for (int x = 0; x < 107; x++) {
                if (drow[x * 4 + 3] == 0) {
                    drow[x * 4 + 0] = drow[x * 4 + 1] = drow[x * 4 + 2] = 0;
                }
            }
        }

        int dx = (s == 2) ? 11 : 12;
        int dy = (s == 2) ? 3 : 2;
        int tx0 = s * 120 + dx;

        /* True 2D alpha-map drop shadow matching the rounded pill silhouette and right clasp */
        uint8_t *sh = (uint8_t *)calloc(120 * 48, 1);
        if (sh) {
            for (int y = 0; y < ST_H; y++) {
                int sy = dy + 3 + y;
                if (sy < 0 || sy >= 48) continue;
                for (int x = 0; x < 107; x++) {
                    int sx = dx + x;
                    if (sx < 0 || sx >= 120) continue;
                    sh[sy * 120 + sx] = btn.px[((size_t)y * 107 + (size_t)x) * 4 + 3];
                }
            }
            zl_blur_alpha(sh, 120, 48, 2);
            for (int y = 0; y < 48; y++) {
                for (int x = 0; x < 120; x++) {
                    int av = (int)((float)sh[y * 120 + x] * 0.55f + 0.5f);
                    if (av > 255) av = 255;
                    uint8_t *dp = out.px + ((size_t)y * 360 + (size_t)(s * 120 + x)) * 4;
                    dp[0] = dp[1] = dp[2] = 0;
                    dp[3] = (uint8_t)av;
                }
            }
            free(sh);
        }

        zl_img_composite_over(&out, &btn, tx0, dy);
        zl_img_free(&btn);
    }

    char p_png[1024];
    zl_bak_hide_legacy_image(bak, "dialogbutton");
    zl_bak_prepare(bak, "images/dialogbutton.png", p_png, sizeof(p_png));
    bool ok = zl_save_png(&out, p_png);

    /* Also generate matching locked button (desaturated darkened 0.55x copy) */
    ZlImg locked = zl_img_new(out.w, out.h);
    size_t ln = (size_t)out.w * (size_t)out.h;
    for (size_t i = 0; i < ln; i++) {
        uint8_t r = out.px[i * 4 + 0], g = out.px[i * 4 + 1], b = out.px[i * 4 + 2], a = out.px[i * 4 + 3];
        float lum = 0.299f * r + 0.587f * g + 0.114f * b;
        locked.px[i * 4 + 0] = (uint8_t)((r * 0.35f + lum * 0.65f) * 0.55f);
        locked.px[i * 4 + 1] = (uint8_t)((g * 0.35f + lum * 0.65f) * 0.55f);
        locked.px[i * 4 + 2] = (uint8_t)((b * 0.35f + lum * 0.65f) * 0.55f);
        locked.px[i * 4 + 3] = a;
    }
    char lp_png[1024];
    zl_bak_hide_legacy_image(bak, "DialogButtonLocked");
    zl_bak_prepare(bak, "images/DialogButtonLocked.png", lp_png, sizeof(lp_png));
    ok &= zl_save_png(&locked, lp_png);
    zl_img_free(&locked);

    zl_img_free(&src); zl_img_free(&out);
    return ok;
}

/* 8. dialogbox.jpg + _dialogbox.gif (243x242 exact ZLE_Base 9-slice parity) */
static ZlImg zl_make_toroidal_seamless(const ZlImg *tile, int blend_px) {
    int w = tile->w, h = tile->h;
    ZlImg out = zl_img_new(w, h);
    memcpy(out.px, tile->px, (size_t)w * (size_t)h * 4);
    for (int x = 0; x < blend_px; x++) {
        float t = (float)x / (float)blend_px;
        float w1 = 0.5f + 0.5f * t;
        for (int y = 0; y < h; y++) {
            const uint8_t *cl = tile->px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            const uint8_t *cr = tile->px + ((size_t)y * (size_t)w + (size_t)(w - 1 - x)) * 4;
            uint8_t *dl = out.px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            uint8_t *dr = out.px + ((size_t)y * (size_t)w + (size_t)(w - 1 - x)) * 4;
            for (int c = 0; c < 3; c++) {
                dl[c] = (uint8_t)((float)cl[c] * w1 + (float)cr[c] * (1.0f - w1));
                dr[c] = (uint8_t)((float)cr[c] * w1 + (float)cl[c] * (1.0f - w1));
            }
        }
    }
    ZlImg out2 = zl_img_new(w, h);
    memcpy(out2.px, out.px, (size_t)w * (size_t)h * 4);
    for (int y = 0; y < blend_px; y++) {
        float t = (float)y / (float)blend_px;
        float w1 = 0.5f + 0.5f * t;
        for (int x = 0; x < w; x++) {
            const uint8_t *ct = out.px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            const uint8_t *cb = out.px + ((size_t)(h - 1 - y) * (size_t)w + (size_t)x) * 4;
            uint8_t *dt = out2.px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            uint8_t *db = out2.px + ((size_t)(h - 1 - y) * (size_t)w + (size_t)x) * 4;
            for (int c = 0; c < 3; c++) {
                dt[c] = (uint8_t)((float)ct[c] * w1 + (float)cb[c] * (1.0f - w1));
                db[c] = (uint8_t)((float)cb[c] * w1 + (float)ct[c] * (1.0f - w1));
            }
        }
    }
    zl_img_free(&out);
    return out2;
}

static bool zl_gen_dialogbox(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg d1 = zl_mjz_load_img(m, "data/bitmaps/dialogs/dialog_1.jpg", "data/bitmaps/dialogs/dialog_1_alpha.tga");
    if (!d1.px) return false;
    const int W = 243, H = 242;
    ZlImg out = zl_img_new(W, H);

    /* A. Seamless 81x80 lapis lazuli mosaic tile */
    ZlImg src_blue = zl_img_crop(&d1, 56, 80, 81, 80);
    for (int i = 0; i < 81 * 80; i++) {
        for (int c = 0; c < 3; c++) {
            int v = (int)((float)src_blue.px[i * 4 + c] * 0.95f);
            src_blue.px[i * 4 + c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
        src_blue.px[i * 4 + 3] = 255;
    }
    ZlImg blue_tile = zl_make_toroidal_seamless(&src_blue, 12);
    zl_img_free(&src_blue);
    double mean_c[3] = {0, 0, 0};
    for (int i = 0; i < 81 * 80; i++) {
        for (int c = 0; c < 3; c++) mean_c[c] += blue_tile.px[i * 4 + c];
    }
    for (int c = 0; c < 3; c++) mean_c[c] /= (81.0 * 80.0);
    for (int i = 0; i < 81 * 80; i++) {
        for (int c = 0; c < 3; c++) {
            int v = (int)(mean_c[c] + ((double)blue_tile.px[i * 4 + c] - mean_c[c]) * 0.82);
            blue_tile.px[i * 4 + c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
    }
    for (int ri = 0; ri < 3; ri++) {
        for (int ci = 0; ci < 3; ci++) {
            zl_img_blit_opaque(&out, &blue_tile, ci * 81, ri * 80 + 1);
        }
    }
    zl_img_free(&blue_tile);
    /* Mask interior strictly to (21..221, 24..217) */
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t *dp = out.px + ((size_t)y * W + (size_t)x) * 4;
            if (x >= 21 && x <= 221 && y >= 24 && y <= 217) {
                dp[3] = 255;
            } else {
                dp[0] = dp[1] = dp[2] = dp[3] = 0;
            }
        }
    }

    /* B. Top golden Egyptian cornice (y=0..25, 26px) */
    ZlImg flute_src = zl_img_crop(&d1, 120, 6, 32, 58);
    ZlImg flute_u = zl_img_resize(&flute_src, 9, 26);
    zl_img_free(&flute_src);
    for (int y = 0; y < 26; y++) {
        uint8_t *c0 = flute_u.px + (size_t)y * 9 * 4;
        uint8_t *c8 = flute_u.px + ((size_t)y * 9 + 8) * 4;
        for (int c = 0; c < 3; c++) {
            uint8_t avg = (uint8_t)(((int)c0[c] + (int)c8[c]) / 2);
            c0[c] = avg; c8[c] = avg;
        }
    }
    ZlImg top_bar = zl_img_new(W, 26);
    for (int k = -9; k < 24; k++) {
        int tx = 81 + k * 9;
        if (tx + 9 > 0 && tx < W) {
            zl_img_blit_opaque(&top_bar, &flute_u, tx, 0);
        }
    }
    for (int i = 0; i < W * 26; i++) top_bar.px[i * 4 + 3] = 255;
    zl_img_free(&flute_u);

    ZlImg crown_l_s = zl_img_crop(&d1, 0, 6, 76, 58);
    ZlImg crown_l = zl_img_resize(&crown_l_s, 44, 26);
    zl_img_free(&crown_l_s);
    ZlImg crown_r = zl_img_mirror_x(&crown_l);
    for (int x = 0; x < 34; x++) {
        for (int y = 0; y < 26; y++) {
            const uint8_t *cl = crown_l.px + ((size_t)y * 44 + (size_t)x) * 4;
            uint8_t *tb = top_bar.px + ((size_t)y * W + (size_t)x) * 4;
            if (x < 26) {
                memcpy(tb, cl, 4);
            } else {
                float u = (float)(x - 26) / 8.0f;
                for (int c = 0; c < 3; c++) tb[c] = (uint8_t)((float)cl[c] * (1.0f - u) + (float)tb[c] * u);
                tb[3] = (uint8_t)((float)cl[3] * (1.0f - u) + 255.0f * u);
            }
        }
    }
    for (int x = 0; x < 34; x++) {
        int rx = W - 34 + x;
        int src_x = 10 + x;
        for (int y = 0; y < 26; y++) {
            const uint8_t *cr = crown_r.px + ((size_t)y * 44 + (size_t)src_x) * 4;
            uint8_t *tb = top_bar.px + ((size_t)y * W + (size_t)rx) * 4;
            if (x >= 8) {
                memcpy(tb, cr, 4);
            } else {
                float u = (float)x / 8.0f;
                for (int c = 0; c < 3; c++) tb[c] = (uint8_t)((float)tb[c] * (1.0f - u) + (float)cr[c] * u);
                tb[3] = (uint8_t)(255.0f * (1.0f - u) + (float)cr[3] * u);
            }
        }
    }
    zl_img_free(&crown_l); zl_img_free(&crown_r);
    for (int y = 0; y < 26; y++) {
        for (int x = 34; x <= 208; x++) top_bar.px[((size_t)y * W + (size_t)x) * 4 + 3] = 255;
    }
    zl_img_composite_over(&out, &top_bar, 0, 0);
    zl_img_free(&top_bar);

    /* C. Top column capitals (y=26..73) & bottom column bases (y=184..215) */
    ZlImg cap_l_s = zl_img_crop(&d1, 6, 62, 52, 84);
    ZlImg cap_l = zl_img_resize(&cap_l_s, 28, 48);
    ZlImg cap_r = zl_img_mirror_x(&cap_l);
    zl_img_free(&cap_l_s);
    zl_img_composite_over(&out, &cap_l, 2, 26);
    zl_img_composite_over(&out, &cap_r, W - 30, 26);
    zl_img_free(&cap_l); zl_img_free(&cap_r);

    ZlImg base_l_s = zl_img_crop(&d1, 6, 260, 52, 60);
    ZlImg base_l = zl_img_resize(&base_l_s, 28, 32);
    ZlImg base_r = zl_img_mirror_x(&base_l);
    zl_img_free(&base_l_s);
    zl_img_composite_over(&out, &base_l, 2, 184);
    zl_img_composite_over(&out, &base_r, W - 30, 184);
    zl_img_free(&base_l); zl_img_free(&base_r);

    /* Exact linear interpolation of pillar shafts + inner bevel shadow from y=71 -> y=186 */
    uint8_t l_top[26 * 4], l_bot[26 * 4], r_top[26 * 4], r_bot[26 * 4];
    memcpy(l_top, out.px + (size_t)71 * W * 4, 26 * 4);
    memcpy(l_bot, out.px + (size_t)186 * W * 4, 26 * 4);
    memcpy(r_top, out.px + ((size_t)71 * W + 217) * 4, 26 * 4);
    memcpy(r_bot, out.px + ((size_t)186 * W + 217) * 4, 26 * 4);
    for (int y = 72; y < 186; y++) {
        float t = (float)(y - 71) / (float)(186 - 71);
        for (int x = 0; x < 26; x++) {
            uint8_t *dl = out.px + ((size_t)y * W + (size_t)x) * 4;
            if (x < 10) {
                dl[0] = dl[1] = dl[2] = dl[3] = 0;
            } else {
                for (int c = 0; c < 4; c++) {
                    dl[c] = (uint8_t)((float)l_top[x * 4 + c] * (1.0f - t) + (float)l_bot[x * 4 + c] * t + 0.5f);
                }
            }
            uint8_t *dr = out.px + ((size_t)y * W + (size_t)(217 + x)) * 4;
            if (217 + x >= 233) {
                dr[0] = dr[1] = dr[2] = dr[3] = 0;
            } else {
                for (int c = 0; c < 4; c++) {
                    dr[c] = (uint8_t)((float)r_top[x * 4 + c] * (1.0f - t) + (float)r_bot[x * 4 + c] * t + 0.5f);
                }
            }
        }
    }

    /* D. Bottom golden shelf (y=216..223, 8px, x=2..240) */
    ZlImg shelf_s = zl_img_crop(&d1, 100, 315, 60, 15);
    ZlImg shelf_u = zl_img_resize(&shelf_s, 9, 8);
    zl_img_free(&shelf_s);
    for (int x = 2; x <= 240; x++) {
        int sx = (x - 2) % 9;
        for (int y = 0; y < 8; y++) {
            const uint8_t *sp = shelf_u.px + ((size_t)y * 9 + (size_t)sx) * 4;
            uint8_t *dp = out.px + ((size_t)(216 + y) * W + (size_t)x) * 4;
            dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = 255;
        }
    }
    zl_img_free(&shelf_u);
    for (int y = 216; y <= 223; y++) {
        uint8_t *dl = out.px + ((size_t)y * W + 2) * 4;
        uint8_t *dr = out.px + ((size_t)y * W + 240) * 4;
        dl[0] = 120; dl[1] = 70; dl[2] = 12; dl[3] = 255;
        dr[0] = 120; dr[1] = 70; dr[2] = 12; dr[3] = 255;
    }
    for (int x = 2; x <= 240; x++) {
        uint8_t *dt = out.px + ((size_t)216 * W + (size_t)x) * 4;
        dt[0] = 255; dt[1] = 232; dt[2] = 140; dt[3] = 255;
    }

    /* Ribbed dentil frieze (y=224..239, 16px, x=12..230) */
    ZlImg dent_s = zl_img_crop(&d1, 95, 329, 27, 22);
    ZlImg dent_u = zl_img_resize(&dent_s, 9, 16);
    zl_img_free(&dent_s);
    for (int y = 0; y < 16; y++) {
        uint8_t *c0 = dent_u.px + (size_t)y * 9 * 4;
        uint8_t *c8 = dent_u.px + ((size_t)y * 9 + 8) * 4;
        for (int c = 0; c < 3; c++) {
            uint8_t avg = (uint8_t)(((int)c0[c] + (int)c8[c]) / 2);
            c0[c] = avg; c8[c] = avg;
        }
    }
    ZlImg dent_bar = zl_img_new(W, 16);
    for (int k = -9; k < 24; k++) {
        int tx = 81 + k * 9;
        if (tx + 9 > 0 && tx < W) {
            zl_img_blit_opaque(&dent_bar, &dent_u, tx, 0);
        }
    }
    zl_img_free(&dent_u);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t *dp = dent_bar.px + ((size_t)y * W + (size_t)x) * 4;
            if (x < 12 || x > 230) {
                dp[0] = dp[1] = dp[2] = dp[3] = 0;
                continue;
            }
            dp[3] = 255;
            if (x == 12 || x == 230) { dp[0] = 130; dp[1] = 78; dp[2] = 12; }
            else if (x == 13 || x == 229) { dp[0] = 235; dp[1] = 180; dp[2] = 62; }
            else if (y == 15) { dp[0] = 95; dp[1] = 52; dp[2] = 8; }
        }
    }
    zl_img_composite_over(&out, &dent_bar, 0, 224);
    zl_img_free(&dent_bar);

    /* Crisp dark inner shadow lines */
    for (int x = 25; x <= 217; x++) {
        for (int y = 26; y <= 27; y++) {
            uint8_t *dp = out.px + ((size_t)y * W + (size_t)x) * 4;
            dp[0] = 14; dp[1] = 28; dp[2] = 52; dp[3] = 255;
        }
    }
    for (int x = 27; x <= 215; x++) {
        uint8_t *dp = out.px + ((size_t)215 * W + (size_t)x) * 4;
        dp[0] = 22; dp[1] = 52; dp[2] = 88; dp[3] = 255;
    }
    /* Soft 2px shadow beneath bottom dentils */
    for (int y = 240; y < 242; y++) {
        for (int x = 12; x <= 230; x++) {
            uint8_t *dp = out.px + ((size_t)y * W + (size_t)x) * 4;
            dp[0] = dp[1] = dp[2] = 0; dp[3] = 90;
        }
    }

    char p1[1024], p2[1024];
    zl_bak_prepare(bak, "images/dialogbox.jpg", p1, sizeof(p1));
    zl_bak_prepare(bak, "images/_dialogbox.gif", p2, sizeof(p2));
    bool ok = zl_save_jpg_rgb(&out, p1, 95) && zl_save_gif_gray_alpha(&out, p2);
    zl_img_free(&d1); zl_img_free(&out);
    return ok;
}

/* 9. slidertrack.png (205x33, 1:1 native 30px Luxor track) + sliderthumb.png (41x33, 1:1 native 28x28 orb + 2D shadow) */
static bool zl_gen_sliders(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg slot = zl_mjz_load_img(m, "data/bitmaps/dialogs/slider_slot.jpg", "data/bitmaps/dialogs/slider_slot_alpha.tga");
    ZlImg thumb = zl_mjz_load_img(m, "data/bitmaps/dialogs/slider.jpg", "data/bitmaps/dialogs/slider_alpha.tga");
    bool ok = true;
    if (slot.px) {
        /* Keep 1:1 native 30px height and native beveled borders (zero resampling) */
        ZlImg lcap = zl_img_crop(&slot, 0,   0, 22,  30);
        ZlImg mid  = zl_img_crop(&slot, 22,  0, 161, 30);
        ZlImg rcap = zl_img_crop(&slot, 374, 0, 22,  30);
        ZlImg track = zl_img_new(205, 30);
        zl_img_blit_opaque(&track, &lcap, 0,   0);
        zl_img_blit_opaque(&track, &mid,  22,  0);
        zl_img_blit_opaque(&track, &rcap, 183, 0);
        zl_img_free(&lcap); zl_img_free(&mid); zl_img_free(&rcap);
        ZlImg out = zl_img_new(205, 33);
        zl_img_composite_over(&out, &track, 0, 1);
        zl_img_free(&track);

        char p_png[1024];
        zl_bak_hide_legacy_image(bak, "slidertrack");
        zl_bak_prepare(bak, "images/slidertrack.png", p_png, sizeof(p_png));
        if (!zl_save_png(&out, p_png)) ok = false;
        zl_img_free(&out);
    }
    if (thumb.px) {
        /* Keep 1:1 native 28x28 orb centered at (20, 16) matching the 30px track */
        ZlImg orb = zl_img_crop(&thumb, 0, 0, 28, 28);
        ZlImg out = zl_img_new(41, 33);
        uint8_t *sh = (uint8_t *)calloc(41 * 33, 1);
        if (sh) {
            for (int y = 0; y < 28; y++) {
                int sy = 4 + y;
                if (sy >= 33) continue;
                for (int x = 0; x < 28; x++) {
                    sh[sy * 41 + (6 + x)] = orb.px[(y * 28 + x) * 4 + 3];
                }
            }
            zl_blur_alpha(sh, 41, 33, 1);
            for (int i = 0; i < 41 * 33; i++) {
                out.px[i * 4 + 3] = (uint8_t)(sh[i] * 0.50f);
            }
            free(sh);
        }
        zl_img_composite_over(&out, &orb, 6, 2);
        zl_img_free(&orb);
        char p_png[1024];
        zl_bak_hide_legacy_image(bak, "sliderthumb");
        zl_bak_prepare(bak, "images/sliderthumb.png", p_png, sizeof(p_png));
        if (!zl_save_png(&out, p_png)) ok = false;
        zl_img_free(&out);
    }
    zl_img_free(&slot); zl_img_free(&thumb);
    return ok;
}

/* 9b. checkbutton.png (100x46: 1:1 native 28x28 orbs + 2D shadow) + hidden checkboxcap/sliver */
static bool zl_gen_checkboxes(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg on_s  = zl_mjz_load_img(m, "data/bitmaps/dialogs/checkbox_mute_on.jpg",  "data/bitmaps/dialogs/checkbox_mute_alpha.tga");
    ZlImg off_s = zl_mjz_load_img(m, "data/bitmaps/dialogs/checkbox_mute_off.jpg", "data/bitmaps/dialogs/checkbox_mute_alpha.tga");
    bool ok = true;
    if (on_s.px && off_s.px) {
        /* Row 1 of checkbox_mute_on = green orb with gold X; row 0 of checkbox_mute_off = red orb (1:1 28x28) */
        ZlImg on_orb  = zl_img_crop(&on_s,  0, 28, 28, 28);
        ZlImg off_orb = zl_img_crop(&off_s, 0, 0,  28, 28);

        ZlImg out = zl_img_new(100, 46);
        uint8_t *sh = (uint8_t *)calloc(100 * 46, 1);
        if (sh) {
            for (int y = 0; y < 28; y++) {
                int sy = 5 + y;
                if (sy >= 46) continue;
                for (int x = 0; x < 28; x++) {
                    sh[sy * 100 + (18 + x)] = on_orb.px[(y * 28 + x) * 4 + 3];
                    sh[sy * 100 + (68 + x)] = off_orb.px[(y * 28 + x) * 4 + 3];
                }
            }
            zl_blur_alpha(sh, 100, 46, 1);
            for (int i = 0; i < 100 * 46; i++) {
                out.px[i * 4 + 3] = (uint8_t)(sh[i] * 0.50f);
            }
            free(sh);
        }
        zl_img_composite_over(&out, &on_orb,  18, 3);
        zl_img_composite_over(&out, &off_orb, 68, 3);
        zl_img_free(&on_orb); zl_img_free(&off_orb);

        char p_png[1024];
        zl_bak_hide_legacy_image(bak, "checkbutton");
        zl_bak_prepare(bak, "images/checkbutton.png", p_png, sizeof(p_png));
        if (!zl_save_png(&out, p_png)) ok = false;
        zl_img_free(&out);
    } else {
        ok = false;
    }
    zl_img_free(&on_s); zl_img_free(&off_s);

    /* Transparent checkboxcap (5x17) & checkboxsliver (1x14) hide vanilla gray underline bar */
    ZlImg cap = zl_img_new(5, 17);
    ZlImg slv = zl_img_new(1, 14);
    char cp1[1024], cp2[1024], sp1[1024], sp2[1024];
    zl_bak_prepare(bak, "images/checkboxcap.gif", cp1, sizeof(cp1));
    zl_bak_prepare(bak, "images/_checkboxcap.gif", cp2, sizeof(cp2));
    zl_bak_prepare(bak, "images/checkboxsliver.gif", sp1, sizeof(sp1));
    zl_bak_prepare(bak, "images/_checkboxsliver.gif", sp2, sizeof(sp2));
    ok &= zl_save_gif_rgb_pair(&cap, cp1, cp2);
    ok &= zl_save_gif_rgb_pair(&slv, sp1, sp2);
    zl_img_free(&cap); zl_img_free(&slv);
    return ok;
}

/* 10. helpfront.png (640x480) + helpback.png (618x364) — NO double-baked pyramid over P3 (65,20)! */
static void zl_fill_rounded_rect_alpha(ZlImg *im, int x0, int y0, int x1, int y1, int rad, uint8_t val) {
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= im->h) continue;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= im->w) continue;
            int dx = 0, dy = 0;
            if (x < x0 + rad) dx = (x0 + rad) - x;
            else if (x > x1 - rad) dx = x - (x1 - rad);
            if (y < y0 + rad) dy = (y0 + rad) - y;
            else if (y > y1 - rad) dy = y - (y1 - rad);
            if (dx * dx + dy * dy <= rad * rad) {
                im->px[((size_t)y * (size_t)im->w + (size_t)x) * 4 + 3] = val;
            }
        }
    }
}

/* Smooth cosine cross-faded sandstone tiler (zero hard patch seams) */
static ZlImg zl_seam_tile_sandstone(const ZlImg *patch, int out_w, int out_h, int blend) {
    ZlImg out = zl_img_new(out_w, out_h);
    size_t np = (size_t)out_w * (size_t)out_h;
    float *acc = (float *)calloc(np * 3, sizeof(float));
    float *wsum = (float *)calloc(np, sizeof(float));
    if (!acc || !wsum) { free(acc); free(wsum); return out; }

    int step_y = patch->h - blend;
    int step_x = patch->w - blend;
    if (step_y < 32) step_y = 32;
    if (step_x < 32) step_x = 32;

    for (int y = 0; y < out_h; y += step_y) {
        int ch = (out_h - y < patch->h) ? (out_h - y) : patch->h;
        for (int x = 0; x < out_w; x += step_x) {
            int cw = (out_w - x < patch->w) ? (out_w - x) : patch->w;
            int by = blend < ch / 2 ? blend : ch / 2;
            int bx = blend < cw / 2 ? blend : cw / 2;
            for (int py = 0; py < ch; py++) {
                float wy = 1.0f;
                if (y > 0 && by > 0 && py < by)
                    wy = 0.5f - 0.5f * cosf(3.14159265f * (float)py / (float)by);
                else if (y + ch < out_h && by > 0 && py >= ch - by)
                    wy = 0.5f + 0.5f * cosf(3.14159265f * (float)(py - (ch - by)) / (float)by);
                for (int px = 0; px < cw; px++) {
                    float wx = 1.0f;
                    if (x > 0 && bx > 0 && px < bx)
                        wx = 0.5f - 0.5f * cosf(3.14159265f * (float)px / (float)bx);
                    else if (x + cw < out_w && bx > 0 && px >= cw - bx)
                        wx = 0.5f + 0.5f * cosf(3.14159265f * (float)(px - (cw - bx)) / (float)bx);
                    float w = wx * wy;
                    const uint8_t *sp = patch->px + ((size_t)py * (size_t)patch->w + (size_t)px) * 4;
                    size_t di = (size_t)(y + py) * (size_t)out_w + (size_t)(x + px);
                    acc[di * 3 + 0] += (float)sp[0] * w;
                    acc[di * 3 + 1] += (float)sp[1] * w;
                    acc[di * 3 + 2] += (float)sp[2] * w;
                    wsum[di] += w;
                }
            }
        }
    }
    for (size_t i = 0; i < np; i++) {
        float ws = wsum[i] > 1e-4f ? wsum[i] : 1.0f;
        for (int c = 0; c < 3; c++) {
            float v = acc[i * 3 + c] / ws;
            out.px[i * 4 + c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
        out.px[i * 4 + 3] = 255;
    }
    free(acc);
    free(wsum);
    return out;
}

/* Renders title text using Luxor's data/fonts/banner1.font + banner1.jpg/alpha */
static ZlImg zl_render_banner1_title(const ZlMjz *m, const char *text, int target_w, int target_h) {
    ZlImg empty = {0, 0, NULL};
    size_t fsz = 0;
    uint8_t *fb = zl_mjz_read(m, "data/fonts/banner1.font", &fsz);
    if (!fb) return empty;
    ZlImg sheet = zl_mjz_load_img(m, "data/bitmaps/fonts/banner1.jpg", "data/bitmaps/fonts/banner1_alpha.tga");
    if (!sheet.px) { free(fb); return empty; }

    /* Parse simple line-based .font file */
    char *txt = (char *)malloc(fsz + 1);
    if (!txt) { free(fb); zl_img_free(&sheet); return empty; }
    memcpy(txt, fb, fsz);
    txt[fsz] = '\0';
    free(fb);

    typedef struct { int x, y, w; int valid; } Glyph;
    Glyph glyphs[128];
    memset(glyphs, 0, sizeof(glyphs));
    int font_h = 32;
    int line_no = 0;
    char *cur = txt;
    char pending_ch = 0;
    while (*cur) {
        char *eol = cur;
        while (*eol && *eol != '\r' && *eol != '\n') eol++;
        char saved = *eol;
        *eol = '\0';
        if (line_no == 2) {
            int hh = atoi(cur);
            if (hh > 4 && hh < 200) font_h = hh;
        } else if (line_no >= 4) {
            if (!pending_ch) {
                if (cur[0] != '\0') pending_ch = cur[0];
            } else {
                int gx = 0, gy = 0, gw = 0;
                if (sscanf(cur, "%d %d %d", &gx, &gy, &gw) == 3) {
                    unsigned char uc = (unsigned char)pending_ch;
                    if (uc < 128 && gw > 0) {
                        glyphs[uc].x = gx;
                        glyphs[uc].y = gy;
                        glyphs[uc].w = gw;
                        glyphs[uc].valid = 1;
                    }
                    pending_ch = 0;
                }
            }
        }
        line_no++;
        if (saved == '\0') break;
        cur = eol + 1;
        if (saved == '\r' && *cur == '\n') cur++;
    }
    free(txt);

    int space_w = (glyphs[' '].valid ? glyphs[' '].w : 10) + 2;
    int total_w = 0;
    for (const char *p = text; *p; p++) {
        unsigned char uc = (unsigned char)*p;
        if (uc == ' ') total_w += space_w;
        else if (uc < 128 && glyphs[uc].valid) total_w += glyphs[uc].w + 1;
    }
    if (total_w < 1) { zl_img_free(&sheet); return empty; }

    ZlImg strip = zl_img_new(total_w + 8, font_h);
    int cx = 4;
    for (const char *p = text; *p; p++) {
        unsigned char uc = (unsigned char)*p;
        if (uc == ' ') { cx += space_w; continue; }
        if (uc < 128 && glyphs[uc].valid) {
            ZlImg g = zl_img_crop(&sheet, glyphs[uc].x, glyphs[uc].y, glyphs[uc].w, font_h);
            zl_img_composite_over(&strip, &g, cx, 0);
            zl_img_free(&g);
            cx += glyphs[uc].w + 1;
        }
    }
    zl_img_free(&sheet);

    /* Trim & tint blue gradient matching Luxor HOW TO PLAY title */
    int x0 = strip.w, y0 = strip.h, x1 = 0, y1 = 0;
    for (int y = 0; y < strip.h; y++) {
        for (int x = 0; x < strip.w; x++) {
            uint8_t *sp = strip.px + ((size_t)y * (size_t)strip.w + (size_t)x) * 4;
            if (sp[3] > 20) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 <= x0 || y1 <= y0) { zl_img_free(&strip); return empty; }
    ZlImg trim = zl_img_crop(&strip, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    zl_img_free(&strip);
    for (int y = 0; y < trim.h; y++) {
        float t = trim.h > 1 ? (float)y / (float)(trim.h - 1) : 0.0f;
        float ct = 68.0f * (1.0f - t) + 46.0f * t;
        float cg = 95.0f * (1.0f - t) + 70.0f * t;
        float cb = 136.0f * (1.0f - t) + 108.0f * t;
        for (int x = 0; x < trim.w; x++) {
            uint8_t *p = trim.px + ((size_t)y * (size_t)trim.w + (size_t)x) * 4;
            float lum = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
            float sh = 0.72f + 0.45f * lum;
            if (sh < 0.55f) sh = 0.55f;
            if (sh > 1.18f) sh = 1.18f;
            float nr = ct * sh, ng = cg * sh, nb = cb * sh;
            p[0] = (uint8_t)(nr > 255 ? 255 : nr);
            p[1] = (uint8_t)(ng > 255 ? 255 : ng);
            p[2] = (uint8_t)(nb > 255 ? 255 : nb);
        }
    }
    ZlImg out = zl_img_resize(&trim, target_w, target_h);
    zl_img_free(&trim);
    return out;
}

static bool zl_gen_help_screens(const ZlMjz *m, ZlBackupCtx *bak) {
    ZlImg inst = zl_mjz_load_img(m, "data/bitmaps/dialogs/instructions.jpg", NULL);
    ZlImg smap = zl_mjz_load_img(m, "data/bitmaps/dialogs/stage_map.jpg", NULL);
    if (!inst.px || !smap.px) { zl_img_free(&inst); zl_img_free(&smap); return false; }

    static const int k_boxes[5][4] = {
        {11, 52, 310, 249},
        {325, 52, 628, 249},
        {11, 264, 208, 414},
        {224, 264, 413, 414},
        {432, 264, 628, 414},
    };

    /* Smooth cosine cross-faded sandstone wall (zero hard grid seams) */
    ZlImg patch = zl_img_crop(&inst, 34, 262, 212, 132);
    ZlImg hf = zl_seam_tile_sandstone(&patch, 640, 480, 28);
    /* Grade sandstone wall smoothly top -> bottom */
    for (int y = 0; y < 480; y++) {
        float t = (float)y / 479.0f;
        float tr = 196.0f * (1.0f - t) + 189.0f * t;
        float tg = 176.0f * (1.0f - t) + 161.0f * t;
        float tb = 115.0f * (1.0f - t) + 95.0f * t;
        for (int x = 0; x < 640; x++) {
            uint8_t *p = hf.px + ((size_t)y * 640 + (size_t)x) * 4;
            float r = (p[0] - 196.0f) * 0.7f + tr;
            float g = (p[1] - 175.0f) * 0.7f + tg;
            float b = (p[2] - 115.0f) * 0.7f + tb;
            p[0] = (uint8_t)(r < 0 ? 0 : (r > 255 ? 255 : r));
            p[1] = (uint8_t)(g < 0 ? 0 : (g > 255 ? 255 : g));
            p[2] = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : b));
            p[3] = 255;
        }
    }
    /* Top winged banner from instructions.jpg[0:48, 72:726] -> (552x44) at (44,0) */
    ZlImg ban_s = zl_img_crop(&inst, 72, 0, 654, 48);
    ZlImg ban = zl_img_resize(&ban_s, 552, 44);
    for (int y = 0; y < 44; y++) {
        for (int x = 0; x < 552; x++) {
            uint8_t *p = ban.px + ((size_t)y * 552 + (size_t)x) * 4;
            int a = 255;
            if (x < 8) a = x * 255 / 8;
            if (551 - x < 8 && (551 - x) * 255 / 8 < a) a = (551 - x) * 255 / 8;
            if (y >= 40) { int ay = (43 - y) * 255 / 3; if (ay < a) a = ay; }
            p[3] = (uint8_t)a;
        }
    }
    zl_img_composite_over(&hf, &ban, 44, 0);

    /* Render "HOW TO PLAY" title using Luxor banner1.font */
    ZlImg title = zl_render_banner1_title(m, "HOW TO PLAY", 232, 27);
    if (title.px) {
        ZlImg sh = zl_img_new(title.w, title.h);
        for (int i = 0; i < title.w * title.h; i++) {
            sh.px[i * 4 + 0] = 150;
            sh.px[i * 4 + 1] = 88;
            sh.px[i * 4 + 2] = 16;
            sh.px[i * 4 + 3] = (uint8_t)(title.px[i * 4 + 3] * 0.55f);
        }
        zl_img_composite_over(&hf, &sh, 204, 8);
        zl_img_composite_over(&hf, &title, 203, 7);
        zl_img_free(&sh);
        zl_img_free(&title);
    }

    /* Bottom 5 carved hieroglyphs (1:1 from instructions.jpg[270:322, 280:520]) */
    ZlImg hiero = zl_img_crop(&inst, 280, 270, 240, 52);
    for (int y = 0; y < 52; y++) {
        for (int x = 0; x < 240; x++) {
            uint8_t *p = hiero.px + ((size_t)y * 240 + (size_t)x) * 4;
            int a = 255;
            if (x < 14) a = x * 255 / 14;
            if (239 - x < 14 && (239 - x) * 255 / 14 < a) a = (239 - x) * 255 / 14;
            if (y < 5 && y * 255 / 5 < a) a = y * 255 / 5;
            if (51 - y < 5 && (51 - y) * 255 / 5 < a) a = (51 - y) * 255 / 5;
            p[3] = (uint8_t)a;
        }
    }
    zl_img_composite_over(&hf, &hiero, 200, 424);
    /* Subtle carved sandstone bevel rim around the 5 panel cutouts (ref_632.txt:394-400) */
    uint8_t *rim_a = (uint8_t *)malloc(640 * 480);
    if (rim_a) {
        memset(rim_a, 255, 640 * 480);
        ZlImg tmp_m = {640, 480, (uint8_t *)calloc(640 * 480 * 4, 1)};
        if (tmp_m.px) {
            for (int i = 0; i < 640 * 480; i++) tmp_m.px[i * 4 + 3] = 255;
            for (int i = 0; i < 5; i++) {
                zl_fill_rounded_rect_alpha(&tmp_m, k_boxes[i][0] - 2, k_boxes[i][1] - 1,
                                           k_boxes[i][2] + 2, k_boxes[i][3] + 3, 11, 0);
            }
            for (int i = 0; i < 640 * 480; i++) rim_a[i] = (uint8_t)(255 - tmp_m.px[i * 4 + 3]);
            free(tmp_m.px);
            zl_blur_alpha(rim_a, 640, 480, 1);
            ZlImg rim_im = zl_img_new(640, 480);
            for (int i = 0; i < 640 * 480; i++) {
                rim_im.px[i * 4 + 0] = 42;
                rim_im.px[i * 4 + 1] = 28;
                rim_im.px[i * 4 + 2] = 10;
                rim_im.px[i * 4 + 3] = (uint8_t)(rim_a[i] * 0.65f);
            }
            zl_img_composite_over(&hf, &rim_im, 0, 0);
            zl_img_free(&rim_im);
        }
        free(rim_a);
    }
    /* Cut out 5 rounded panels */
    for (int i = 0; i < 5; i++) {
        zl_fill_rounded_rect_alpha(&hf, k_boxes[i][0], k_boxes[i][1], k_boxes[i][2], k_boxes[i][3], 10, 0);
    }

    /* helpback.png (618x364) — seamless cosine-tiled sandstone tablets, EMPTY P3! */
    ZlImg hb_base = zl_seam_tile_sandstone(&patch, 618, 364, 28);
    ZlImg hb = zl_img_new(618, 364);
    for (int i = 0; i < 5; i++) {
        int bx0 = k_boxes[i][0] - 11, by0 = k_boxes[i][1] - 52;
        int bx1 = k_boxes[i][2] - 11, by1 = k_boxes[i][3] - 52;
        int bw = bx1 - bx0 + 1, bh = by1 - by0 + 1;
        ZlImg slab = zl_img_new(bw, bh);
        for (int y = 0; y < bh; y++) {
            for (int x = 0; x < bw; x++) {
                const uint8_t *sp = hb_base.px + ((size_t)(by0 + y) * 618 + (size_t)(bx0 + x)) * 4;
                int dt = y, db = bh - 1 - y, dl = x, dr = bw - 1 - x;
                float hi = (float)(dt < dl ? dt : dl) < 6.0f ? (1.0f - (float)(dt < dl ? dt : dl) / 6.0f) * 0.14f : 0.0f;
                float sh = (float)(db < dr ? db : dr) < 8.0f ? (1.0f - (float)(db < dr ? db : dr) / 8.0f) * 0.36f : 0.0f;
                float fac = 1.0f + hi - sh;
                if (dt == 0 || dl == 0) fac = 0.72f;
                if (db == 0 || dr == 0) fac = 0.34f;
                uint8_t *dp = slab.px + ((size_t)y * (size_t)bw + (size_t)x) * 4;
                float r = ((float)sp[0] + 10.0f) * fac;
                float g = ((float)sp[1] + 10.0f) * fac;
                float b = ((float)sp[2] + 16.0f) * fac;
                dp[0] = (uint8_t)(r < 0 ? 0 : (r > 255 ? 255 : r));
                dp[1] = (uint8_t)(g < 0 ? 0 : (g > 255 ? 255 : g));
                dp[2] = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : b));
                dp[3] = 0;
            }
        }
        zl_fill_rounded_rect_alpha(&slab, 0, 0, bw - 1, bh - 1, 10, 255);
        zl_img_composite_over(&hb, &slab, bx0, by0);
        zl_img_free(&slab);
    }

    char p1[1024], p2[1024];
    zl_bak_hide_legacy_image(bak, "helpfront");
    zl_bak_hide_legacy_image(bak, "helpback");
    zl_bak_prepare(bak, "images/helpfront.png", p1, sizeof(p1));
    zl_bak_prepare(bak, "images/helpback.png", p2, sizeof(p2));
    bool ok = zl_save_png(&hf, p1) && zl_save_png(&hb, p2);
    zl_img_free(&inst); zl_img_free(&smap); zl_img_free(&patch);
    zl_img_free(&ban_s); zl_img_free(&ban); zl_img_free(&hiero);
    zl_img_free(&hf); zl_img_free(&hb); zl_img_free(&hb_base);
    return ok;
}

/* Recolors only bright body (lum > 55 inside cursor_pointer_.gif mask) of vanilla
 * cursor_pointer.gif to gold, sets exterior to [21,21,21] opaque (no GIF GCE
 * transparency — Zuma applies cursor_pointer_.gif as alpha mask!). */
static bool zl_gen_cursor_pointer(ZlBackupCtx *bak) {
    char rel_cur[1024], src_p[1024];
    if (!zl_find_ci_rel(bak->zuma_dir, "images/cursor_pointer.gif", rel_cur, sizeof(rel_cur))) {
        return true;
    }
    zl_join_path(src_p, sizeof(src_p), bak->zuma_dir, rel_cur);
    size_t sz = 0;
    uint8_t *raw = zl_read_file(src_p, &sz);
    if (!raw) return true;
    ZlImg im = zl_img_decode_mem(raw, sz);
    free(raw);
    if (!im.px) return false;

    ZlImg mask = {0};
    char rel_m[1024], mask_p[1024];
    if (zl_find_ci_rel(bak->zuma_dir, "images/cursor_pointer_.gif", rel_m, sizeof(rel_m))) {
        zl_join_path(mask_p, sizeof(mask_p), bak->zuma_dir, rel_m);
        size_t msz = 0;
        uint8_t *mraw = zl_read_file(mask_p, &msz);
        if (mraw) { mask = zl_img_decode_mem(mraw, msz); free(mraw); }
    }

    size_t n = (size_t)im.w * (size_t)im.h;
    uint8_t *vis = (uint8_t *)malloc(n * 3);
    uint8_t *gold_rgb = (uint8_t *)malloc(n * 3);
    uint8_t *is_vis = (uint8_t *)calloc(n, 1);
    uint8_t *idx = (uint8_t *)malloc(n);
    if (!vis || !gold_rgb || !is_vis || !idx) {
        free(vis); free(gold_rgb); free(is_vis); free(idx);
        zl_img_free(&im); zl_img_free(&mask);
        return false;
    }
    size_t n_vis = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t *p = im.px + i * 4;
        uint8_t mv = (mask.px && mask.w == im.w && mask.h == im.h) ? mask.px[i * 4 + 0] : p[3];
        if (mv < 64) continue;
        float lum = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
        int r = p[0], g = p[1], b = p[2];
        if (lum > 55.0f) {
            float nl = lum / 255.0f;
            r = (int)(nl * 255.0f * 1.15f); if (r > 255) r = 255;
            g = (int)(nl * 218.0f);         if (g > 255) g = 255;
            b = (int)(nl * 72.0f);          if (b > 255) b = 255;
        }
        is_vis[i] = 1;
        gold_rgb[i * 3 + 0] = (uint8_t)r;
        gold_rgb[i * 3 + 1] = (uint8_t)g;
        gold_rgb[i * 3 + 2] = (uint8_t)b;
        vis[n_vis * 3 + 0] = (uint8_t)r;
        vis[n_vis * 3 + 1] = (uint8_t)g;
        vis[n_vis * 3 + 2] = (uint8_t)b;
        n_vis++;
    }
    uint8_t pal[768];
    int ncolors = zl_median_cut_build(vis, n_vis, 21, 21, 21, pal);
    free(vis);
    for (size_t i = 0; i < n; i++) {
        if (!is_vis[i] || ncolors == 0) {
            idx[i] = 0;
        } else {
            idx[i] = zl_mc_nearest(gold_rgb[i * 3 + 0], gold_rgb[i * 3 + 1], gold_rgb[i * 3 + 2], pal, ncolors);
        }
    }
    free(gold_rgb); free(is_vis);
    char dst[1024];
    zl_bak_prepare(bak, "images/cursor_pointer.gif", dst, sizeof(dst));
    bool ok = zl_write_gif_indexed(dst, im.w, im.h, pal, idx, -1);
    free(idx);
    zl_img_free(&mask);
    zl_img_free(&im);
    return ok;
}

/* Helper: delete a file case-insensitively inside zuma_dir (no backup needed for ZuCompleluxe extra colors) */
static void zl_unlink_ci(const char *root, const char *rel_path) {
    char actual[1024];
    if (zl_find_ci_rel(root, rel_path, actual, sizeof(actual))) {
        char p[1024];
        zl_join_path(p, sizeof(p), root, actual);
        remove(p);
    }
}

/* Helper: contrast + saturation boost on RGBA image (keeps alpha intact) */
static void zl_boost_contrast_sat(ZlImg *im, float contrast, float sat) {
    size_t n = (size_t)im->w * (size_t)im->h;
    double mr = 0, mg = 0, mb = 0;
    for (size_t i = 0; i < n; i++) {
        mr += im->px[i * 4 + 0];
        mg += im->px[i * 4 + 1];
        mb += im->px[i * 4 + 2];
    }
    if (n > 0) { mr /= (double)n; mg /= (double)n; mb /= (double)n; }
    for (size_t i = 0; i < n; i++) {
        float r = (float)(mr + ((double)im->px[i * 4 + 0] - mr) * (double)contrast);
        float g = (float)(mg + ((double)im->px[i * 4 + 1] - mg) * (double)contrast);
        float b = (float)(mb + ((double)im->px[i * 4 + 2] - mb) * (double)contrast);
        float lum = 0.299f * r + 0.587f * g + 0.114f * b;
        r = lum + (r - lum) * sat;
        g = lum + (g - lum) * sat;
        b = lum + (b - lum) * sat;
        im->px[i * 4 + 0] = (uint8_t)(r < 0 ? 0 : (r > 255 ? 255 : (int)(r + 0.5f)));
        im->px[i * 4 + 1] = (uint8_t)(g < 0 ? 0 : (g > 255 ? 255 : (int)(g + 0.5f)));
        im->px[i * 4 + 2] = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : (int)(b + 0.5f)));
    }
}

/* 10b. Luxor powerup sprites for all 7 colors (Blue..White + Black) + exact icon silhouette masks + 7-col baDotz_extra */
static bool zl_gen_powerups(const ZlMjz *m, ZlBackupCtx *bak, zl_synth_log_fn logger) {
    static const struct { const char *name; const char *ball_rgb; const char *bloom_rgb; float sat; float bright; } k_cols[7] = {
        { "Blue",   "data/bitmaps/game/ball_1.jpg", "data/bitmaps/particles/gem_bloom_blue.jpg",   1.00f, 1.20f },
        { "Yellow", "data/bitmaps/game/ball_2.jpg", "data/bitmaps/particles/gem_bloom_yellow.jpg", 1.00f, 1.20f },
        { "Red",    "data/bitmaps/game/ball_3.jpg", "data/bitmaps/particles/gem_bloom_red.jpg",    1.00f, 1.20f },
        { "Green",  "data/bitmaps/game/ball_4.jpg", "data/bitmaps/particles/gem_bloom_green.jpg",  1.00f, 1.20f },
        { "Purple", "data/bitmaps/game/ball_5.jpg", "data/bitmaps/particles/gem_bloom_purple.jpg", 1.00f, 1.20f },
        { "White",  "data/bitmaps/game/ball_6.jpg", "data/bitmaps/particles/gem_bloom.jpg",        0.25f, 1.35f },
        { "Black",  "data/bitmaps/game/ball_7.jpg", "data/bitmaps/particles/gem_bloom.jpg",        0.15f, 0.85f },
    };
    static const struct { const char *prefix; const char *mjz_rgb; const char *mjz_a; const char *mask_out; bool icon_mask; } k_pus[4] = {
        { "baBomb",      "data/bitmaps/powerups/bomb.jpg",       "data/bitmaps/powerups/bomb_alpha.tga",       "images/_baBomb.gif",           false },
        { "baSlow",      "data/bitmaps/powerups/slow.jpg",       "data/bitmaps/powerups/slow_alpha.tga",       "images/_baslowlight.gif",      true  },
        { "baBackwards", "data/bitmaps/powerups/reverse.jpg",    "data/bitmaps/powerups/reverse_alpha.tga",    "images/_babackwardslight.gif", true  },
        { "baAccuracy",  "data/bitmaps/powerups/speed_shot.jpg", "data/bitmaps/powerups/speed_shot_alpha.tga", "images/_baaccuracylight.gif",  true  },
    };

    /* Load circular ball_alpha (32x32) from Luxor ball_alpha.tga */
    ZlImg ball_alpha_strip = zl_mjz_load_img(m, "data/bitmaps/game/ball_1.jpg", "data/bitmaps/game/ball_alpha.tga");
    ZlImg ball_mask = ball_alpha_strip.px ? zl_img_crop(&ball_alpha_strip, 0, 0, 32, 32) : zl_img_new(32, 32);
    zl_img_free(&ball_alpha_strip);

    /* Write _baBomb.gif as circular ball alpha mask */
    {
        char mp[1024];
        zl_bak_prepare(bak, "images/_baBomb.gif", mp, sizeof(mp));
        zl_save_gif_gray_alpha(&ball_mask, mp);
    }

    /* Build tight-cropped 22x22 aspect-fit powerup icon overlays with 1px dark halo + true silhouette masks */
    ZlImg pu_overlays[4];
    for (int p = 0; p < 4; p++) {
        pu_overlays[p] = zl_img_new(32, 32);
        ZlImg raw = zl_mjz_load_img(m, k_pus[p].mjz_rgb, k_pus[p].mjz_a);
        if (!raw.px) continue;

        /* Tight bbox where alpha > 16 */
        int x0 = raw.w, y0 = raw.h, x1 = -1, y1 = -1;
        for (int y = 0; y < raw.h; y++) {
            for (int x = 0; x < raw.w; x++) {
                if (raw.px[((size_t)y * (size_t)raw.w + (size_t)x) * 4 + 3] > 16) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
            }
        }
        if (x1 < x0 || y1 < y0) { zl_img_free(&raw); continue; }
        ZlImg cropped = zl_img_crop(&raw, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        zl_img_free(&raw);

        int iw = cropped.w, ih = cropped.h;
        float sc = 22.0f / (float)(iw > ih ? iw : ih);
        int nw = (int)(iw * sc + 0.5f); if (nw < 1) nw = 1;
        int nh = (int)(ih * sc + 0.5f); if (nh < 1) nh = 1;
        ZlImg icon_rs = zl_img_resize(&cropped, nw, nh);
        zl_img_free(&cropped);
        zl_boost_contrast_sat(&icon_rs, 1.18f, 1.15f);

        int ox = (32 - nw) / 2;
        int oy = (32 - nh) / 2;

        uint8_t *alpha_canvas = (uint8_t *)calloc(32 * 32, 1);
        uint8_t *halo_a = (uint8_t *)calloc(32 * 32, 1);
        if (alpha_canvas && halo_a) {
            for (int y = 0; y < nh; y++) {
                for (int x = 0; x < nw; x++) {
                    alpha_canvas[(oy + y) * 32 + (ox + x)] = icon_rs.px[((size_t)y * (size_t)nw + (size_t)x) * 4 + 3];
                }
            }
            /* Dark halo (16, 8, 0): dilate 3x3 -> blur -> *0.85 capped at 200 */
            zl_dilate3_alpha(alpha_canvas, halo_a, 32, 32);
            zl_blur_alpha(halo_a, 32, 32, 1);
            ZlImg halo = zl_img_new(32, 32);
            for (int i = 0; i < 32 * 32; i++) {
                int hv = (int)(halo_a[i] * 0.85f);
                if (hv > 200) hv = 200;
                halo.px[i * 4 + 0] = 16;
                halo.px[i * 4 + 1] = 8;
                halo.px[i * 4 + 2] = 0;
                halo.px[i * 4 + 3] = (uint8_t)hv;
            }
            zl_img_composite_over(&pu_overlays[p], &halo, 0, 0);
            zl_img_free(&halo);

            if (k_pus[p].icon_mask) {
                /* Write true icon silhouette mask (blurred slightly * 1.15 clamp 255) */
                uint8_t *pulse = (uint8_t *)malloc(32 * 32);
                if (pulse) {
                    memcpy(pulse, alpha_canvas, 32 * 32);
                    zl_blur_alpha(pulse, 32, 32, 1);
                    ZlImg pm = zl_img_new(32, 32);
                    for (int i = 0; i < 32 * 32; i++) {
                        int pv = (int)(pulse[i] * 1.15f);
                        if (pv > 255) pv = 255;
                        pm.px[i * 4 + 3] = (uint8_t)pv;
                    }
                    char mp[1024];
                    zl_bak_prepare(bak, k_pus[p].mask_out, mp, sizeof(mp));
                    zl_save_gif_gray_alpha(&pm, mp);
                    zl_img_free(&pm);
                    free(pulse);
                }
            }
        }
        free(alpha_canvas);
        free(halo_a);

        zl_img_composite_over(&pu_overlays[p], &icon_rs, ox, oy);
        zl_img_free(&icon_rs);
    }

    bool ok = true;
    for (int c = 0; c < 7; c++) {
        ZlImg bsheet = zl_mjz_load_img(m, k_cols[c].ball_rgb, "data/bitmaps/game/ball_alpha.tga");
        if (!bsheet.px) { ok = false; continue; }
        ZlImg b0 = zl_img_crop(&bsheet, 0, 0, 32, 32);
        zl_img_free(&bsheet);

        for (int p = 0; p < 4; p++) {
            ZlImg comp = zl_img_new(32, 32);
            zl_img_blit_opaque(&comp, &b0, 0, 0);
            zl_img_composite_over(&comp, &pu_overlays[p], 0, 0);
            /* Flatten over black masked by circular ball_alpha */
            for (int i = 0; i < 32 * 32; i++) {
                float ba = (float)ball_mask.px[i * 4 + 3] / 255.0f;
                comp.px[i * 4 + 0] = (uint8_t)(comp.px[i * 4 + 0] * ba);
                comp.px[i * 4 + 1] = (uint8_t)(comp.px[i * 4 + 1] * ba);
                comp.px[i * 4 + 2] = (uint8_t)(comp.px[i * 4 + 2] * ba);
                comp.px[i * 4 + 3] = 255;
            }
            char rel[128], dst[1024];
            snprintf(rel, sizeof(rel), "images/%s%s.gif", k_pus[p].prefix, k_cols[c].name);
            zl_bak_prepare(bak, rel, dst, sizeof(dst));
            if (!zl_save_gif_rgb_pair(&comp, dst, NULL)) ok = false;
            zl_img_free(&comp);
        }
        zl_img_free(&b0);

        /* Glow orb baLight<Color>.gif (16x16) directly from gem_bloom_*.jpg matching ref_302.txt:155-164 */
        ZlImg bl = zl_mjz_load_img(m, k_cols[c].bloom_rgb, NULL);
        if (bl.px) {
            ZlImg rs = zl_img_resize(&bl, 16, 16);
            zl_img_free(&bl);
            for (int i = 0; i < 16 * 16; i++) {
                float r = rs.px[i * 4 + 0];
                float g = rs.px[i * 4 + 1];
                float b = rs.px[i * 4 + 2];
                float lum = 0.299f * r + 0.587f * g + 0.114f * b;
                r = (lum + (r - lum) * k_cols[c].sat) * k_cols[c].bright;
                g = (lum + (g - lum) * k_cols[c].sat) * k_cols[c].bright;
                b = (lum + (b - lum) * k_cols[c].sat) * k_cols[c].bright;
                rs.px[i * 4 + 0] = (uint8_t)(r < 0 ? 0 : (r > 255 ? 255 : (int)(r + 0.5f)));
                rs.px[i * 4 + 1] = (uint8_t)(g < 0 ? 0 : (g > 255 ? 255 : (int)(g + 0.5f)));
                rs.px[i * 4 + 2] = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : (int)(b + 0.5f)));
                rs.px[i * 4 + 3] = 255;
            }
            char rel[128], dst[1024];
            snprintf(rel, sizeof(rel), "images/baLight%s.gif", k_cols[c].name);
            zl_bak_prepare(bak, rel, dst, sizeof(dst));
            if (!zl_save_gif_rgb_pair(&rs, dst, NULL)) ok = false;
            zl_img_free(&rs);
        }
    }

    /* _balight.gif (16x16) directly from data/bitmaps/particles/gem_bloom_alpha.tga */
    {
        ZlImg gba = zl_mjz_load_img(m, "data/bitmaps/particles/gem_bloom.jpg", "data/bitmaps/particles/gem_bloom_alpha.tga");
        if (gba.px) {
            ZlImg lm = zl_img_resize(&gba, 16, 16);
            char lmp[1024];
            zl_bak_prepare(bak, "images/_balight.gif", lmp, sizeof(lmp));
            zl_save_gif_gray_alpha(&lm, lmp);
            zl_img_free(&lm);
            zl_img_free(&gba);
        }
    }

    for (int p = 0; p < 4; p++) zl_img_free(&pu_overlays[p]);
    zl_img_free(&ball_mask);

    /* Generate separated Luxor dots: 6-col baDotz.gif (base colors 0..5) + pure-delta 1-col baDotz_extra.gif (Black col 6) */
    {
        int cw = 15, ch = 15;
        char rel_v[1024];
        if (zl_find_ci_rel(bak->zuma_dir, "images/baDotz.gif", rel_v, sizeof(rel_v))) {
            char vp[1024];
            zl_join_path(vp, sizeof(vp), bak->zuma_dir, rel_v);
            size_t vsz = 0;
            uint8_t *vraw = zl_read_file(vp, &vsz);
            if (vraw) {
                ZlImg vd = zl_img_decode_mem(vraw, vsz);
                free(vraw);
                if (vd.px && vd.w >= 6) {
                    cw = vd.w / 6;
                    ch = vd.h;
                }
                zl_img_free(&vd);
            }
        }
        ZlImg dots_base = zl_img_new(cw * 6, ch);
        ZlImg dots_extra = zl_img_new(cw, ch);
        for (int c = 0; c < 7; c++) {
            ZlImg bs = zl_mjz_load_img(m, k_cols[c].ball_rgb, "data/bitmaps/game/ball_alpha.tga");
            if (!bs.px) continue;
            ZlImg f0 = zl_img_crop(&bs, 0, 0, 32, 32);
            ZlImg dot = zl_img_resize(&f0, cw, ch);
            if (c < 6) {
                zl_img_blit_opaque(&dots_base, &dot, c * cw, 0);
            } else {
                zl_img_blit_opaque(&dots_extra, &dot, 0, 0);
            }
            zl_img_free(&bs); zl_img_free(&f0); zl_img_free(&dot);
        }
        char bp[1024], dp[1024];
        zl_bak_prepare(bak, "images/baDotz.gif", bp, sizeof(bp));
        zl_save_gif_rgb_pair(&dots_base, bp, NULL);
        zl_bak_prepare(bak, "images/baDotz_extra.gif", dp, sizeof(dp));
        zl_save_gif_rgb_pair(&dots_extra, dp, NULL);
        zl_img_free(&dots_base);
        zl_img_free(&dots_extra);
    }

    /* Remove unused ZuCompleluxe extra color sprites (Orange, Navy, Cyan, Cream, Brown) */
    static const char *const k_unused_cols[5] = { "Orange", "Navy", "Cyan", "Cream", "Brown" };
    static const char *const k_unused_pfx[6]  = { "baBall", "baAccuracy", "baBackwards", "baBomb", "baSlow", "baLight" };
    for (int u = 0; u < 5; u++) {
        for (int p = 0; p < 6; p++) {
            char rel[128];
            snprintf(rel, sizeof(rel), "images/%s%s.gif", k_unused_pfx[p], k_unused_cols[u]);
            zl_unlink_ci(bak->zuma_dir, rel);
            snprintf(rel, sizeof(rel), "images/%s%s.png", k_unused_pfx[p], k_unused_cols[u]);
            zl_unlink_ci(bak->zuma_dir, rel);
        }
    }
    zl_logf(logger, "  [OK] Synthesized 7-color Luxor powerups, glow orbs, baDotz.gif (6 base), and baDotz_extra.gif (1 extra, pure delta).");
    return ok;
}

/* 10c. Luxor particle FX: explosion.gif (85x1462), grayplosion.gif (80x1040), sparkle.gif (280x20)
 * Exact port of ref_302.txt:170-294! NOTE: zl_mjz_load_img already gives standard alpha (255=opaque). */
static void zl_add_blit_scaled_alpha(ZlImg *dst, const ZlImg *src, int cx, int cy, int tw, int th, float a_mul, float gain) {
    if (!src->px || tw <= 0 || th <= 0) return;
    ZlImg rs = zl_img_resize(src, tw, th);
    int ox = cx - tw / 2, oy = cy - th / 2;
    for (int y = 0; y < th; y++) {
        int ty = oy + y;
        if (ty < 0 || ty >= dst->h) continue;
        for (int x = 0; x < tw; x++) {
            int tx = ox + x;
            if (tx < 0 || tx >= dst->w) continue;
            const uint8_t *sp = rs.px + ((size_t)y * (size_t)tw + (size_t)x) * 4;
            uint8_t *dp = dst->px + ((size_t)ty * (size_t)dst->w + (size_t)tx) * 4;
            float a = ((float)sp[3] / 255.0f) * a_mul;
            if (a <= 0.0f) continue;
            for (int c = 0; c < 3; c++) {
                int v = (int)((float)dp[c] + (float)sp[c] * a * gain);
                dp[c] = (uint8_t)(v > 255 ? 255 : v);
            }
        }
    }
    zl_img_free(&rs);
}

static bool zl_gen_particles(const ZlMjz *m, ZlBackupCtx *bak) {
    bool ok = true;
    ZlImg flash_fire = zl_mjz_load_img(m, "data/bitmaps/particles/flash_fire.jpg", "data/bitmaps/particles/flash_alpha.tga");
    ZlImg flash_gray = zl_mjz_load_img(m, "data/bitmaps/particles/flash.jpg",      "data/bitmaps/particles/flash_alpha.tga");
    ZlImg flare      = zl_mjz_load_img(m, "data/bitmaps/particles/flare_fireball.jpg", "data/bitmaps/particles/flare_fireball_alpha.tga");
    ZlImg spk_sheet  = zl_mjz_load_img(m, "data/bitmaps/particles/spark.jpg",      "data/bitmaps/particles/spark_alpha.tga");

    ZlImg fire_frames[8], gray_frames[8], spark_frames[16];
    memset(fire_frames, 0, sizeof(fire_frames));
    memset(gray_frames, 0, sizeof(gray_frames));
    memset(spark_frames, 0, sizeof(spark_frames));

    if (flash_fire.px && flash_fire.w >= 720) {
        for (int i = 0; i < 8; i++) {
            ZlImg fr = zl_img_crop(&flash_fire, i * 90, 0, 90, 90);
            for (int k = 0; k < 90 * 90; k++) {
                float a = (float)fr.px[k * 4 + 3] / 255.0f;
                fr.px[k * 4 + 0] = (uint8_t)(fr.px[k * 4 + 0] * a);
                fr.px[k * 4 + 1] = (uint8_t)(fr.px[k * 4 + 1] * a);
                fr.px[k * 4 + 2] = (uint8_t)(fr.px[k * 4 + 2] * a);
                fr.px[k * 4 + 3] = 255;
            }
            fire_frames[i] = fr;
        }
    }
    if (flash_gray.px && flash_gray.w >= 720) {
        for (int i = 0; i < 8; i++) {
            ZlImg fr = zl_img_crop(&flash_gray, i * 90, 0, 90, 90);
            for (int k = 0; k < 90 * 90; k++) {
                float lum = 0.299f * fr.px[k * 4 + 0] + 0.587f * fr.px[k * 4 + 1] + 0.114f * fr.px[k * 4 + 2];
                float a = (float)fr.px[k * 4 + 3] / 255.0f;
                uint8_t g = (uint8_t)(lum * a);
                fr.px[k * 4 + 0] = g;
                fr.px[k * 4 + 1] = g;
                fr.px[k * 4 + 2] = g;
            }
            gray_frames[i] = fr;
        }
    }
    if (spk_sheet.px && spk_sheet.w >= 512) {
        for (int i = 0; i < 16; i++) {
            spark_frames[i] = zl_img_crop(&spk_sheet, i * 32, 0, 32, spk_sheet.h < 32 ? spk_sheet.h : 32);
        }
    }

    /* 1. explosion.gif (85x1462 = 17 rows x 85x86) */
    if (fire_frames[0].px) {
        ZlImg exp_out = zl_img_new(85, 86 * 17);
        for (int i = 0; i < 85 * 86 * 17; i++) exp_out.px[i * 4 + 3] = 255;
        for (int r = 0; r < 17; r++) {
            float t = (float)r / 16.0f;
            ZlImg cell = zl_img_new(85, 86);
            for (int i = 0; i < 85 * 86; i++) cell.px[i * 4 + 3] = 255;

            int fi = (int)(t * 7.99f); if (fi > 7) fi = 7;
            float sc = 0.50f + 0.65f * sinf((t * 1.15f < 1.0f ? t * 1.15f : 1.0f) * 3.14159265f * 0.65f);
            int tw = (int)(85.0f * sc); if (tw < 12) tw = 12;
            int th = (int)(86.0f * sc); if (th < 12) th = 12;
            float fade = (t < 0.55f) ? 1.0f : powf(1.0f - (t - 0.55f) / 0.45f, 1.35f);
            if (fade < 0.0f) fade = 0.0f;
            float gain = fade * (t < 0.25f ? 1.35f : 1.08f);
            zl_add_blit_scaled_alpha(&cell, &fire_frames[fi], 42, 43, tw, th, 1.0f, gain);

            if (flare.px && t >= 0.05f && t <= 0.65f) {
                float ft = (t - 0.05f) / 0.60f;
                float fsc = 0.35f + 0.48f * ft;
                int fw = (int)(flare.w * fsc * 0.38f); if (fw < 8) fw = 8;
                int fh = (int)(flare.h * fsc * 0.38f); if (fh < 8) fh = 8;
                zl_add_blit_scaled_alpha(&cell, &flare, 42, 43, fw, fh, (1.0f - ft) * 0.85f, 1.0f);
            }

            if (spark_frames[0].px && r >= 2 && r <= 14) {
                float st = (float)(r - 2) / 12.0f;
                int si = r < 16 ? r : 15;
                float rad = 10.0f + 28.0f * st;
                float smul = 1.0f - st * 0.85f; if (smul < 0.0f) smul = 0.0f;
                for (int k = 0; k < 8; k++) {
                    float ang = (float)k * (3.14159265f / 4.0f) + 0.35f;
                    int sx = (int)(42.0f + cosf(ang) * rad);
                    int sy = (int)(43.0f + sinf(ang) * rad);
                    zl_add_blit_scaled_alpha(&cell, &spark_frames[si], sx, sy, 20, 20, smul, 1.0f);
                }
            }

            if (r == 16) {
                for (int i = 0; i < 85 * 86; i++) {
                    cell.px[i * 4 + 0] = (uint8_t)(cell.px[i * 4 + 0] * 0.18f);
                    cell.px[i * 4 + 1] = (uint8_t)(cell.px[i * 4 + 1] * 0.18f);
                    cell.px[i * 4 + 2] = (uint8_t)(cell.px[i * 4 + 2] * 0.18f);
                }
            }
            zl_img_blit_opaque(&exp_out, &cell, 0, r * 86);
            zl_img_free(&cell);
        }
        char dst[1024];
        zl_bak_prepare(bak, "images/explosion.gif", dst, sizeof(dst));
        if (!zl_save_gif_rgb_pair(&exp_out, dst, NULL)) ok = false;
        zl_img_free(&exp_out);
    }

    /* 2. grayplosion.gif + _grayplosion.gif (80x1040 = 13 rows x 80x80) */
    if (gray_frames[0].px) {
        ZlImg gout = zl_img_new(80, 80 * 13);
        for (int r = 0; r < 13; r++) {
            float t = (float)r / 12.0f;
            int fi = (int)(t * 7.99f); if (fi > 7) fi = 7;
            float sc = 0.42f + 0.60f * sinf((t * 1.1f < 1.0f ? t * 1.1f : 1.0f) * 3.14159265f * 0.60f);
            int tw = (int)(80.0f * sc); if (tw < 10) tw = 10;
            int th = (int)(80.0f * sc); if (th < 10) th = 10;
            float fade = (t < 0.45f) ? 1.0f : powf(1.0f - (t - 0.45f) / 0.55f, 1.25f);
            if (fade < 0.0f) fade = 0.0f;
            ZlImg rs = zl_img_resize(&gray_frames[fi], tw, th);
            ZlImg cell = zl_img_new(80, 80);
            int ox = (80 - tw) / 2, oy = (80 - th) / 2;
            for (int y = 0; y < th; y++) {
                int ty = oy + y; if (ty < 0 || ty >= 80) continue;
                for (int x = 0; x < tw; x++) {
                    int tx = ox + x; if (tx < 0 || tx >= 80) continue;
                    const uint8_t *sp = rs.px + ((size_t)y * (size_t)tw + (size_t)x) * 4;
                    uint8_t *dp = cell.px + ((size_t)ty * 80 + (size_t)tx) * 4;
                    int gv = (int)((float)sp[0] * fade * 1.25f); if (gv > 255) gv = 255;
                    int av = (int)((float)sp[3] * fade * 1.15f); if (av > 255) av = 255;
                    dp[0] = dp[1] = dp[2] = (uint8_t)gv;
                    dp[3] = (uint8_t)av;
                }
            }
            zl_img_blit_opaque(&gout, &cell, 0, r * 80);
            zl_img_free(&rs);
            zl_img_free(&cell);
        }
        char p1[1024], p2[1024];
        zl_bak_prepare(bak, "images/grayplosion.gif", p1, sizeof(p1));
        zl_bak_prepare(bak, "images/_grayplosion.gif", p2, sizeof(p2));
        if (!zl_save_gif_rgb_pair(&gout, p1, p2)) ok = false;
        zl_img_free(&gout);
    }

    /* 3. sparkle.png (448x32 = 14 cols x 32x32, authentic Luxor vise starburst + spark soft glow, pure-white RGB for tinting) */
    {
        ZlImg vise_sheet = zl_mjz_load_img(m, "data/bitmaps/particles/vise.jpg", "data/bitmaps/particles/vise_alpha.tga");
        ZlImg vise_frames[8];
        memset(vise_frames, 0, sizeof(vise_frames));
        if (vise_sheet.px && vise_sheet.w >= 256 && vise_sheet.h >= 32) {
            for (int i = 0; i < 8; i++) vise_frames[i] = zl_img_crop(&vise_sheet, i * 32, 0, 32, 32);
        }
        static const int k_vise_map[14] = { 0, 0, 1, 1, 2, 2, 2, 3, 3, 4, 5, 6, 7, 7 };
        if (vise_frames[0].px || spark_frames[0].px) {
            ZlImg sout = zl_img_new(448, 32);
            for (int c = 0; c < 14; c++) {
                float u = (c < 7) ? ((float)c / 6.0f) : ((float)(13 - c) / 6.0f);
                if (u < 0.0f) u = 0.0f;
                if (u > 1.0f) u = 1.0f;
                float env = 0.25f + 0.75f * sqrtf(u);
                int vi = k_vise_map[c];
                int si = (c * 15) / 13;
                if (si > 15) si = 15;
                for (int y = 0; y < 32; y++) {
                    for (int x = 0; x < 32; x++) {
                        float va = 0.0f, sa = 0.0f;
                        if (vise_frames[vi].px) {
                            const uint8_t *vp = vise_frames[vi].px + (y * 32 + x) * 4;
                            float vlum = (0.299f * vp[0] + 0.587f * vp[1] + 0.114f * vp[2]) / 255.0f;
                            va = (vp[3] / 255.0f) * vlum;
                        }
                        if (spark_frames[si].px) {
                            const uint8_t *sp = spark_frames[si].px + (y * 32 + x) * 4;
                            float slum = (0.299f * sp[0] + 0.587f * sp[1] + 0.114f * sp[2]) / 255.0f;
                            sa = (sp[3] / 255.0f) * slum * 0.85f;
                        }
                        float a = va > sa ? va : sa;
                        /* Soft additive bloom boost keeping edges silky smooth */
                        a = a * env * 1.15f;
                        if (a > 1.0f) a = 1.0f;
                        uint8_t av = (uint8_t)(a * 255.0f + 0.5f);
                        uint8_t *dp = sout.px + (y * 448 + (c * 32 + x)) * 4;
                        dp[0] = 255; dp[1] = 255; dp[2] = 255; dp[3] = av;
                    }
                }
            }
            char dst[1024];
            zl_bak_prepare(bak, "images/sparkle.png", dst, sizeof(dst));
            if (!zl_save_png(&sout, dst)) ok = false;
            zl_img_free(&sout);
            /* Hide legacy images/sparkle.gif so PopCap loads 32-bit RGBA images/sparkle.png */
            char actual[1024];
            if (zl_find_ci_rel(bak->zuma_dir, "images/sparkle.gif", actual, sizeof(actual))) {
                char live_p[1024], bak_p[1024];
                zl_join_path(live_p, sizeof(live_p), bak->zuma_dir, actual);
                zl_join_path(bak_p, sizeof(bak_p), bak->bak_dir, actual);
                if (zl_file_exists(live_p) && !zl_file_exists(bak_p)) {
                    zl_bak_ensure_parent(bak_p);
                    zl_copy_file(live_p, bak_p);
                }
                if (bak->manifest) fprintf(bak->manifest, "%s\n", actual);
                remove(live_p);
            }
        }
        for (int i = 0; i < 8; i++) zl_img_free(&vise_frames[i]);
        zl_img_free(&vise_sheet);
    }

    /* 4. bonus_scarab.png (32x32 RGBA Golden Bonus Scarab for Level Win path sweep) */
    {
        ZlImg scarab = zl_mjz_load_img(m, "data/bitmaps/game/vise.jpg", "data/bitmaps/game/vise_alpha.tga");
        if (scarab.px) {
            char dst[1024];
            zl_bak_prepare(bak, "images/bonus_scarab.png", dst, sizeof(dst));
            if (!zl_save_png(&scarab, dst)) ok = false;
            zl_img_free(&scarab);
        }
    }

    for (int i = 0; i < 8; i++) { zl_img_free(&fire_frames[i]); zl_img_free(&gray_frames[i]); }
    for (int i = 0; i < 16; i++) zl_img_free(&spark_frames[i]);
    zl_img_free(&flash_fire); zl_img_free(&flash_gray);
    zl_img_free(&flare); zl_img_free(&spk_sheet);
    return ok;
}

/* Hide a single relative file (backing it up first so restore brings it back) */
static void zl_hide_rel_file(ZlBackupCtx *bak, const char *rel_path) {
    char actual[1024];
    if (!zl_find_ci_rel(bak->zuma_dir, rel_path, actual, sizeof(actual))) return;
    char live_p[1024], bak_p[1024];
    zl_join_path(live_p, sizeof(live_p), bak->zuma_dir, actual);
    zl_join_path(bak_p, sizeof(bak_p), bak->bak_dir, actual);
    if (zl_file_exists(live_p) && !zl_bak_should_skip_backup(bak, actual)) {
        zl_bak_ensure_parent(bak_p);
        zl_copy_file(live_p, bak_p);
    }
    if (bak->manifest) fprintf(bak->manifest, "%s\n", actual);
    remove(live_p);
}

static ZlImg zl_load_img_file(const char *path);

/* Load font image from bak/ first (exact-case preferred so RGB+alpha pairs always match), falling back to live zuma_dir */
static ZlImg zl_load_font_src(const ZlBackupCtx *bak, const char *rel_path) {
    char actual[1024], p[1024];
    zl_join_path(p, sizeof(p), bak->bak_dir, rel_path);
    if (zl_file_exists(p)) {
        ZlImg im = zl_load_img_file(p);
        if (im.px) return im;
    }
    zl_join_path(p, sizeof(p), bak->zuma_dir, rel_path);
    if (zl_file_exists(p)) {
        ZlImg im = zl_load_img_file(p);
        if (im.px) return im;
    }
    if (zl_find_ci_rel(bak->bak_dir, rel_path, actual, sizeof(actual))) {
        zl_join_path(p, sizeof(p), bak->bak_dir, actual);
        ZlImg im = zl_load_img_file(p);
        if (im.px) return im;
    }
    if (zl_find_ci_rel(bak->zuma_dir, rel_path, actual, sizeof(actual))) {
        zl_join_path(p, sizeof(p), bak->zuma_dir, actual);
        ZlImg im = zl_load_img_file(p);
        if (im.px) return im;
    }
    ZlImg empty; memset(&empty, 0, sizeof(empty));
    return empty;
}

static ZlImg zl_load_deployed_font_src(const ZlBackupCtx *bak, const char *rel_path) {
    char actual[1024], p[1024];
    zl_join_path(p, sizeof(p), bak->zuma_dir, rel_path);
    if (zl_file_exists(p)) {
        ZlImg im = zl_load_img_file(p);
        if (im.px) return im;
    }
    if (zl_find_ci_rel(bak->zuma_dir, rel_path, actual, sizeof(actual))) {
        zl_join_path(p, sizeof(p), bak->zuma_dir, actual);
        ZlImg im = zl_load_img_file(p);
        if (im.px) return im;
    }
    return zl_load_font_src(bak, rel_path);
}

typedef struct { int x, y, w, h; } ZlRect;

/* Parse Define RectList ( (x, y, w, h), ... ); from a PopCap font descriptor .txt */
static int zl_parse_font_rects(const char *txt_path, ZlRect *out, int max_out) {
    if (!txt_path || !out || max_out <= 0) return 0;
    size_t sz = 0;
    uint8_t *buf = zl_read_file(txt_path, &sz);
    if (!buf) return 0;
    char *s = (char *)malloc(sz + 1);
    if (!s) { free(buf); return 0; }
    memcpy(s, buf, sz); s[sz] = '\0';
    free(buf);
    const char *p = strstr(s, "Define RectList");
    if (!p) p = strstr(s, "RectList");
    int count = 0;
    if (p) {
        const char *end = strchr(p, ';');
        while (p && (!end || p < end) && count < max_out) {
            const char *lp = strchr(p, '(');
            if (!lp || (end && lp >= end)) break;
            /* Skip outer '(' if followed by another '(' */
            const char *q = lp + 1;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            if (*q == '(') { p = q; continue; }
            int x = 0, y = 0, w = 0, h = 0;
            if (sscanf(q, "%d , %d , %d , %d", &x, &y, &w, &h) == 4 && w > 0 && h > 0) {
                out[count].x = x; out[count].y = y; out[count].w = w; out[count].h = h;
                count++;
            }
            const char *rp = strchr(q, ')');
            if (!rp) break;
            p = rp + 1;
        }
    }
    free(s);
    return count;
}

static void zl_eval_ramp5(const float ramp[5][3], float t, float out_rgb[3]) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float pos = t * 4.0f;
    int i0 = (int)pos;
    if (i0 > 3) i0 = 3;
    float f = pos - (float)i0;
    for (int ch = 0; ch < 3; ch++) {
        out_rgb[ch] = ramp[i0][ch] * (1.0f - f) + ramp[i0 + 1][ch] * f;
    }
}

static void zl_sample_banner1_ramp(const ZlMjz *m, float ramp[5][3]) {
    /* Rich Luxor banner1.jpg gold defaults */
    static const float k_def[5][3] = {
        { 255.0f, 244.0f, 120.0f },
        { 255.0f, 216.0f,  40.0f },
        { 242.0f, 174.0f,  20.0f },
        { 216.0f, 134.0f,  10.0f },
        { 168.0f,  86.0f,   6.0f }
    };
    memcpy(ramp, k_def, sizeof(k_def));
    ZlImg b = zl_mjz_load_img(m, "data/bitmaps/fonts/banner1.jpg", "data/bitmaps/fonts/banner1_alpha.tga");
    if (!b.px || b.h < 8) { zl_img_free(&b); return; }
    int y0 = b.h, y1 = -1;
    for (int y = 0; y < b.h; y++) {
        for (int x = 0; x < b.w; x++) {
            if (b.px[(y * b.w + x) * 4 + 3] > 180) {
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
                break;
            }
        }
    }
    if (y1 - y0 >= 8) {
        /* Keep bright top specular highlight at t=0, sample Luxor's authentic mid/low gold stops */
        const float ts[5] = { 0.08f, 0.28f, 0.50f, 0.72f, 0.90f };
        for (int k = 0; k < 5; k++) {
            int y = y0 + (int)(ts[k] * (float)(y1 - y0) + 0.5f);
            if (y < 0) y = 0;
            if (y >= b.h) y = b.h - 1;
            double sr = 0, sg = 0, sb = 0;
            int cnt = 0;
            for (int x = 0; x < b.w; x++) {
                const uint8_t *p = b.px + (y * b.w + x) * 4;
                if (p[3] > 210) {
                    float lum = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
                    if (lum > 110.0f) { sr += p[0]; sg += p[1]; sb += p[2]; cnt++; }
                }
            }
            if (cnt >= 16) {
                ramp[k][0] = (float)(sr / cnt);
                ramp[k][1] = (float)(sg / cnt);
                ramp[k][2] = (float)(sb / cnt);
            }
        }
        /* Slightly lift top highlight so titles pop cleanly against dark stone/sand */
        if (ramp[0][0] < 248.0f) ramp[0][0] = 255.0f;
        if (ramp[0][1] < 232.0f) ramp[0][1] = 242.0f;
        if (ramp[0][2] < 100.0f) ramp[0][2] = 115.0f;
    }
    zl_img_free(&b);
}

static void zl_apply_gold_gradient_glyph(ZlImg *im, int x0, int y0, int w, int h, const float ramp[5][3], bool from_gif_dark_outline) {
    if (!im || !im->px) return;
    int x1 = x0 + w; if (x1 > im->w) x1 = im->w;
    int y1 = y0 + h; if (y1 > im->h) y1 = im->h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    int ymin = y1, ymax = y0 - 1;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            if (im->px[(y * im->w + x) * 4 + 3] > 64) {
                if (y < ymin) ymin = y;
                if (y > ymax) ymax = y;
            }
        }
    }
    if (ymax <= ymin) return;
    float span = (float)(ymax - ymin);
    for (int y = ymin; y <= ymax; y++) {
        float t = (float)(y - ymin) / span;
        float gr[3];
        zl_eval_ramp5(ramp, t, gr);
        for (int x = x0; x < x1; x++) {
            uint8_t *p = im->px + (y * im->w + x) * 4;
            if (p[3] == 0) continue;
            float lum = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.0f;
            if (from_gif_dark_outline && lum < 0.30f) {
                /* Preserve dark outline/bevel shadow */
                p[0] = (uint8_t)(p[0] * 0.85f);
                p[1] = (uint8_t)(p[1] * 0.72f);
                p[2] = (uint8_t)(p[2] * 0.45f);
                continue;
            }
            /* Blend dark bevel pixels gently, re-grade bright interior to rich Luxor gold */
            float w_grad = (lum - 0.18f) / 0.42f;
            if (w_grad < 0.0f) w_grad = 0.0f;
            if (w_grad > 1.0f) w_grad = 1.0f;
            float shade = 0.75f + 0.32f * lum;
            if (shade > 1.08f) shade = 1.08f;
            for (int ch = 0; ch < 3; ch++) {
                float gv = gr[ch] * shade;
                if (gv > 255.0f) gv = 255.0f;
                float nv = p[ch] * (1.0f - w_grad) + gv * w_grad;
                if (nv > 255.0f) nv = 255.0f;
                p[ch] = (uint8_t)(nv + 0.5f);
            }
        }
    }
}

static void zl_sample_silver_ramp(const ZlMjz *m, float ramp[5][3]) {
    /* Luxor dialog_body2.jpg carved silver / ivory-stone defaults (for FONT_TITLE) */
    static const float k_def[5][3] = {
        { 246.0f, 246.0f, 242.0f },
        { 222.0f, 224.0f, 220.0f },
        { 194.0f, 197.0f, 196.0f },
        { 160.0f, 164.0f, 166.0f },
        { 112.0f, 116.0f, 120.0f }
    };
    memcpy(ramp, k_def, sizeof(k_def));
    ZlImg b = zl_mjz_load_img(m, "data/bitmaps/fonts/dialog_body2.jpg", "data/bitmaps/fonts/dialog_body_alpha.tga");
    if (!b.px || b.h < 8) { zl_img_free(&b); return; }
    int y0 = b.h, y1 = -1;
    for (int y = 0; y < b.h; y++) {
        for (int x = 0; x < b.w; x++) {
            if (b.px[(y * b.w + x) * 4 + 3] > 180) {
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
                break;
            }
        }
    }
    if (y1 - y0 >= 8) {
        const float ts[5] = { 0.12f, 0.30f, 0.50f, 0.70f, 0.88f };
        for (int k = 0; k < 5; k++) {
            int y = y0 + (int)(ts[k] * (float)(y1 - y0) + 0.5f);
            if (y < 0) y = 0;
            if (y >= b.h) y = b.h - 1;
            double sr = 0, sg = 0, sb = 0;
            int cnt = 0;
            for (int x = 0; x < b.w; x++) {
                const uint8_t *p = b.px + (y * b.w + x) * 4;
                if (p[3] > 210) {
                    float lum = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
                    if (lum > 70.0f) { sr += p[0]; sg += p[1]; sb += p[2]; cnt++; }
                }
            }
            if (cnt >= 12) {
                float r = (float)(sr / cnt);
                float g = (float)(sg / cnt);
                float bl = (float)(sb / cnt);
                /* Keep clean carved silver contrast across dark nebula & dialog tint */
                float lift = (k == 0) ? 1.28f : (k == 1) ? 1.08f : (k == 2) ? 1.04f : (k == 3) ? 0.96f : 1.02f;
                ramp[k][0] = r * lift > 250.0f ? 250.0f : r * lift;
                ramp[k][1] = g * lift > 250.0f ? 250.0f : g * lift;
                ramp[k][2] = bl * lift > 246.0f ? 246.0f : bl * lift;
            }
        }
        /* Ensure monotonic bright-top -> cool-stone-bottom highlight */
        if (ramp[0][0] < 236.0f) { ramp[0][0] = 246.0f; ramp[0][1] = 246.0f; ramp[0][2] = 242.0f; }
        if (ramp[4][0] > 145.0f) { ramp[4][0] = 122.0f; ramp[4][1] = 126.0f; ramp[4][2] = 130.0f; }
    }
    zl_img_free(&b);
}

/* 10d. Full Luxor Vertical Gradient Fonts (3 distinct title/role/name tiers, hue-safe UI/HUD, neutral floating score) */
static bool zl_synthesize_luxor_fonts(const ZlMjz *m, ZlBackupCtx *bak, zl_synth_log_fn logger) {
    float gold_ramp[5][3];
    zl_sample_banner1_ramp(m, gold_ramp);
    /* Warm sunset amber-orange lower stops on FONT_HUGE (matches Luxor gold + Vanilla NativeAlien48 warmth) */
    gold_ramp[2][0] = gold_ramp[2][0] > 235.0f ? gold_ramp[2][0] : 240.0f;
    gold_ramp[2][1] = gold_ramp[2][1] * 0.88f;
    gold_ramp[2][2] = gold_ramp[2][2] * 0.72f;
    gold_ramp[3][0] = gold_ramp[3][0] > 212.0f ? gold_ramp[3][0] : 218.0f;
    gold_ramp[3][1] = 118.0f;
    gold_ramp[3][2] = 12.0f;
    gold_ramp[4][0] = 170.0f;
    gold_ramp[4][1] = 60.0f;
    gold_ramp[4][2] = 6.0f;

    /* Distinct sandstone bronze / antique copper ramp for FONT_BROWNTITLE (nativealienextended16) */
    float bronze_ramp[5][3];
    for (int k = 0; k < 5; k++) {
        static const float k_b_scale[5][3] = {
            { 0.90f, 0.78f, 0.96f },
            { 0.80f, 0.70f, 1.00f },
            { 0.68f, 0.60f, 0.92f },
            { 0.56f, 0.50f, 0.88f },
            { 0.44f, 0.40f, 0.78f }
        };
        bronze_ramp[k][0] = gold_ramp[k][0] * k_b_scale[k][0];
        bronze_ramp[k][1] = gold_ramp[k][1] * k_b_scale[k][1];
        bronze_ramp[k][2] = gold_ramp[k][2] * k_b_scale[k][2];
    }
    /* Anchor clean bronze tones so mid/bottom stay rich copper-sandstone instead of dark yellow */
    bronze_ramp[0][0] = 232.0f; bronze_ramp[0][1] = 192.0f; bronze_ramp[0][2] = 122.0f;
    bronze_ramp[1][0] = 202.0f; bronze_ramp[1][1] = 152.0f; bronze_ramp[1][2] =  78.0f;
    bronze_ramp[2][0] = 166.0f; bronze_ramp[2][1] = 114.0f; bronze_ramp[2][2] =  46.0f;
    bronze_ramp[3][0] = 128.0f; bronze_ramp[3][1] =  80.0f; bronze_ramp[3][2] =  28.0f;
    bronze_ramp[4][0] =  86.0f; bronze_ramp[4][1] =  50.0f; bronze_ramp[4][2] =  16.0f;

    /* Distinct carved silver / ivory-stone ramp for FONT_TITLE (nativealienextended18), sampled from dialog_body2.jpg */
    float silver_ramp[5][3];
    zl_sample_silver_ramp(m, silver_ramp);

    ZlRect rects[256];
    int built = 0;

    /* A. Three Distinct NativeAlien Display Fonts (never flatten all three to one gold ramp!) */
    {
        /* A1: nativealien48 (FONT_HUGE) -> Rich Luxor Gold / Sunset Amber */
        /* A2: nativealienextended16 (FONT_BROWNTITLE) -> Antique Sandstone Bronze */
        const struct { const char *stem; const float (*ramp)[3]; } k_display[2] = {
            { "nativealien48",          gold_ramp   },
            { "nativealienextended16",  bronze_ramp },
        };
        for (int ti = 0; ti < 2; ti++) {
            char png_rel[128], txt_rel[128], txt_abs[1024], dst[1024];
            snprintf(png_rel, sizeof(png_rel), "fonts/%s.png", k_display[ti].stem);
            snprintf(txt_rel, sizeof(txt_rel), "fonts/%s.txt", k_display[ti].stem);
            ZlImg im = zl_load_deployed_font_src(bak, png_rel);
            if (!im.px) continue;
            if (zl_find_ci_rel(bak->zuma_dir, txt_rel, txt_abs, sizeof(txt_abs))) {
                char full_txt[1024];
                zl_join_path(full_txt, sizeof(full_txt), bak->zuma_dir, txt_abs);
                int n = zl_parse_font_rects(full_txt, rects, 256);
                if (n > 0) {
                    for (int g = 0; g < n; g++)
                        zl_apply_gold_gradient_glyph(&im, rects[g].x, rects[g].y, rects[g].w, rects[g].h, k_display[ti].ramp, true);
                } else {
                    zl_apply_gold_gradient_glyph(&im, 0, 0, im.w, im.h, k_display[ti].ramp, true);
                }
            }
            zl_bak_prepare(bak, png_rel, dst, sizeof(dst));
            if (zl_save_png(&im, dst)) built++;
            zl_img_free(&im);
        }
        /* A3: nativealienextended18 (FONT_TITLE) -> Carved Silver / Ivory-Stone RGBA PNG */
        ZlImg rgb18 = zl_load_deployed_font_src(bak, "fonts/nativealienextended18.gif");
        ZlImg a18   = zl_load_deployed_font_src(bak, "fonts/_nativealienextended18.gif");
        if (rgb18.px) {
            if (a18.px && a18.w == rgb18.w && a18.h == rgb18.h) {
                for (int i = 0; i < rgb18.w * rgb18.h; i++) {
                    rgb18.px[i * 4 + 3] = a18.px[i * 4];
                }
            }
            char txt_rel_found[1024], full_txt[1024];
            if (zl_find_ci_rel(bak->zuma_dir, "fonts/nativealienextended18.txt", txt_rel_found, sizeof(txt_rel_found))) {
                zl_join_path(full_txt, sizeof(full_txt), bak->zuma_dir, txt_rel_found);
                int n = zl_parse_font_rects(full_txt, rects, 256);
                if (n > 0) {
                    for (int g = 0; g < n; g++)
                        zl_apply_gold_gradient_glyph(&rgb18, rects[g].x, rects[g].y, rects[g].w, rects[g].h, silver_ramp, true);
                } else {
                    zl_apply_gold_gradient_glyph(&rgb18, 0, 0, rgb18.w, rgb18.h, silver_ramp, true);
                }
            }
            char dst[1024];
            zl_bak_prepare(bak, "fonts/nativealienextended18.png", dst, sizeof(dst));
            if (zl_save_png(&rgb18, dst)) {
                zl_hide_rel_file(bak, "fonts/nativealienextended18.gif");
                zl_hide_rel_file(bak, "fonts/_nativealienextended18.gif");
                built++;
            }
        }
        zl_img_free(&rgb18); zl_img_free(&a18);
    }

    /* B. Hue-Safe Luxor Gradient UI / HUD / Button / Gauntlet Fonts (Cancun10, Cancun12, Cancun13, Cancun8) */
    {
        static const float k_ui_ramp[5][3] = {
            { 255.0f, 255.0f, 255.0f }, /* t=0.00 */
            { 255.0f, 246.0f, 224.0f }, /* t=0.25 */
            { 253.0f, 228.0f, 180.0f }, /* t=0.50 */
            { 244.0f, 186.0f, 114.0f }, /* t=0.75 */
            { 224.0f, 140.0f,  70.0f }  /* t=1.00 */
        };
        static const char *const k_ui_fonts[4] = { "Cancun10", "Cancun12", "Cancun13", "Cancun8" };
        for (int fi = 0; fi < 4; fi++) {
            char alpha_rel[128], png_rel[128], txt_rel[128], found[1024], full_txt[1024], dst[1024];
            snprintf(alpha_rel, sizeof(alpha_rel), "fonts/_%s.gif", k_ui_fonts[fi]);
            snprintf(png_rel,   sizeof(png_rel),   "fonts/%s.png",  k_ui_fonts[fi]);
            snprintf(txt_rel,   sizeof(txt_rel),   "fonts/%s.txt",  k_ui_fonts[fi]);
            ZlImg am = zl_load_font_src(bak, alpha_rel);
            if (!am.px) continue;
            ZlImg out = zl_img_new(am.w, am.h);
            for (int i = 0; i < am.w * am.h; i++) {
                out.px[i * 4 + 0] = 255;
                out.px[i * 4 + 1] = 255;
                out.px[i * 4 + 2] = 255;
                out.px[i * 4 + 3] = am.px[i * 4];
            }
            int n = 0;
            if (zl_find_ci_rel(bak->zuma_dir, txt_rel, found, sizeof(found))) {
                zl_join_path(full_txt, sizeof(full_txt), bak->zuma_dir, found);
                n = zl_parse_font_rects(full_txt, rects, 256);
            }
            if (n > 0) {
                for (int g = 0; g < n; g++) {
                    int x0 = rects[g].x, y0 = rects[g].y;
                    int x1 = x0 + rects[g].w; if (x1 > out.w) x1 = out.w;
                    int y1 = y0 + rects[g].h; if (y1 > out.h) y1 = out.h;
                    if (x0 < 0) x0 = 0;
                    if (y0 < 0) y0 = 0;
                    int ymin = y1, ymax = y0 - 1;
                    for (int y = y0; y < y1; y++) {
                        for (int x = x0; x < x1; x++) {
                            if (out.px[(y * out.w + x) * 4 + 3] > 64) {
                                if (y < ymin) ymin = y;
                                if (y > ymax) ymax = y;
                            }
                        }
                    }
                    if (ymax <= ymin) continue;
                    float span = (float)(ymax - ymin);
                    for (int y = ymin; y <= ymax; y++) {
                        float gr[3];
                        zl_eval_ramp5(k_ui_ramp, (float)(y - ymin) / span, gr);
                        for (int x = x0; x < x1; x++) {
                            uint8_t *p = out.px + (y * out.w + x) * 4;
                            if (p[3] == 0) continue;
                            p[0] = (uint8_t)(gr[0] + 0.5f);
                            p[1] = (uint8_t)(gr[1] + 0.5f);
                            p[2] = (uint8_t)(gr[2] + 0.5f);
                        }
                    }
                }
            }
            zl_bak_prepare(bak, png_rel, dst, sizeof(dst));
            if (zl_save_png(&out, dst)) {
                zl_hide_rel_file(bak, alpha_rel);
                built++;
            }
            zl_img_free(&out);
            zl_img_free(&am);
        }
    }

    /* C. Floating Score Neutral Vertical Gradient Font (CancunFloat14.png: R=G=B preserves EVERY ball color incl. Blue & Black!) */
    {
        ZlImg rgb = zl_load_font_src(bak, "fonts/CancunFloat14.gif");
        ZlImg am  = zl_load_font_src(bak, "fonts/_CancunFloat14.gif");
        if (rgb.px && am.px && rgb.w == am.w && rgb.h == am.h) {
            ZlImg out = zl_img_new(rgb.w, rgb.h);
            for (int i = 0; i < rgb.w * rgb.h; i++) {
                out.px[i * 4 + 0] = rgb.px[i * 4 + 0];
                out.px[i * 4 + 1] = rgb.px[i * 4 + 1];
                out.px[i * 4 + 2] = rgb.px[i * 4 + 2];
                out.px[i * 4 + 3] = am.px[i * 4];
            }
            char found[1024], full_txt[1024], dst[1024];
            int n = 0;
            if (zl_find_ci_rel(bak->zuma_dir, "fonts/CancunFloat14.txt", found, sizeof(found))) {
                zl_join_path(full_txt, sizeof(full_txt), bak->zuma_dir, found);
                n = zl_parse_font_rects(full_txt, rects, 256);
            }
            for (int g = 0; g < n; g++) {
                int x0 = rects[g].x, y0 = rects[g].y;
                int x1 = x0 + rects[g].w; if (x1 > out.w) x1 = out.w;
                int y1 = y0 + rects[g].h; if (y1 > out.h) y1 = out.h;
                if (x0 < 0) x0 = 0;
                if (y0 < 0) y0 = 0;
                int ymin = y1, ymax = y0 - 1;
                for (int y = y0; y < y1; y++) {
                    for (int x = x0; x < x1; x++) {
                        const uint8_t *p = out.px + (y * out.w + x) * 4;
                        if (p[3] > 64 && (p[0] + p[1] + p[2]) > 288) {
                            if (y < ymin) ymin = y;
                            if (y > ymax) ymax = y;
                        }
                    }
                }
                if (ymax <= ymin) continue;
                float span = (float)(ymax - ymin);
                for (int y = ymin; y <= ymax; y++) {
                    float t = (float)(y - ymin) / span;
                    /* Smooth pure-neutral top-bright -> bottom-deep gradient (R=G=B) */
                    float mul = (t < 0.5f) ? (1.0f - 0.12f * t) : (0.94f - 0.64f * (t - 0.5f));
                    if (mul < 0.58f) mul = 0.58f;
                    for (int x = x0; x < x1; x++) {
                        uint8_t *p = out.px + (y * out.w + x) * 4;
                        if (p[3] == 0) continue;
                        int lum = (int)(0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2] + 0.5f);
                        if (lum < 96) continue; /* preserve crisp black outline */
                        uint8_t v = (uint8_t)(lum * mul + 0.5f);
                        p[0] = v; p[1] = v; p[2] = v;
                    }
                }
            }
            zl_bak_prepare(bak, "fonts/CancunFloat14.png", dst, sizeof(dst));
            if (zl_save_png(&out, dst)) {
                zl_hide_rel_file(bak, "fonts/CancunFloat14.gif");
                zl_hide_rel_file(bak, "fonts/_CancunFloat14.gif");
                built++;
            }
            zl_img_free(&out);
        }
        zl_img_free(&rgb); zl_img_free(&am);
    }

    zl_logf(logger, "  [OK] Synthesized %d/8 Luxor vertical gradient RGBA PNG font sheets.", built);
    return true;
}

/* Hide legacy vanilla font GIFs/masks so deployed nativealien48.png & nativealienextended16.png load cleanly */
static void zl_hide_legacy_fonts(ZlBackupCtx *bak) {
    static const char *const k_legacy_fonts[4] = {
        "fonts/NativeAlien48.gif",
        "fonts/_NativeAlien48.gif",
        "fonts/NativeAlienExtended16.gif",
        "fonts/_NativeAlienExtended16.gif"
    };
    for (int i = 0; i < 4; i++) {
        char actual[1024];
        if (!zl_find_ci_rel(bak->zuma_dir, k_legacy_fonts[i], actual, sizeof(actual))) continue;
        char live_p[1024], bak_p[1024];
        zl_join_path(live_p, sizeof(live_p), bak->zuma_dir, actual);
        zl_join_path(bak_p, sizeof(bak_p), bak->bak_dir, actual);
        if (zl_file_exists(live_p) && !zl_bak_should_skip_backup(bak, actual)) {
            zl_bak_ensure_parent(bak_p);
            zl_copy_file(live_p, bak_p);
        }
        if (bak->manifest) fprintf(bak->manifest, "%s\n", actual);
        remove(live_p);
    }
}

static bool zl_replace_substr(char *buf, size_t cap, const char *from, const char *to) {
    size_t fl = strlen(from), tl = strlen(to);
    bool changed = false;
    char *pos = buf;
    while ((pos = strstr(pos, from)) != NULL) {
        size_t tail = strlen(pos + fl);
        size_t cur = (size_t)(pos - buf);
        if (cur + tl + tail + 1 > cap) break;
        memmove(pos + tl, pos + fl, tail + 1);
        memcpy(pos, to, tl);
        pos += tl;
        changed = true;
    }
    return changed;
}

/* Removes any line containing a substring from XML text (used to strip Orange/Navy/Cyan/Cream/Brown) */
static void zl_remove_lines_matching(char *buf, const char *const *tokens, int ntok) {
    size_t w = 0, len = strlen(buf), r = 0;
    while (r < len) {
        size_t e = r;
        while (e < len && buf[e] != '\n') e++;
        size_t line_len = (e < len) ? (e - r + 1) : (e - r);
        char saved = buf[r + line_len];
        buf[r + line_len] = '\0';
        bool drop = false;
        for (int t = 0; t < ntok; t++) {
            if (strstr(buf + r, tokens[t]) != NULL) { drop = true; break; }
        }
        buf[r + line_len] = saved;
        if (!drop) {
            if (w != r) memmove(buf + w, buf + r, line_len);
            w += line_len;
        }
        r += line_len;
    }
    buf[w] = '\0';
}

/* Write pure-delta properties/resources_extra.xml WITHOUT ever modifying vanilla properties/resources.xml:
 *   - Engine tags: DIALOG_BUTTON_LOCKED, HELP_FRONT_DEV, HELP_BACK_DEV, TUT_MOUSE_M, TUT_TEMPLE5, ADVTEMPLE5, ADVDOOR5
 *   - Contiguous 7-ball sequence 0..6 (BLUE_BALL..WHITE_BALL + BLACK_BALL rows="32")
 *   - Luxor overrides: COIN (rows="32"), ZUMA_BAR (gauge), ZUMA_BAR_DONE (gaugegreen, no alphaimage)
 *   - 7-color extras: NEXT_BALL (cols="7"), BLACK_ACCURACY/BACKWARDS/SLOW/BOMB/LIGHT */
static bool zl_patch_resources_xml(ZlBackupCtx *bak, zl_synth_log_fn logger) {
    char prop_dir[1024], extra_p[1024];
    zl_join_path(prop_dir, sizeof(prop_dir), bak->zuma_dir, "properties");
    zl_join_path(extra_p, sizeof(extra_p), prop_dir, "resources_extra.xml");
    zl_bak_ensure_parent(extra_p);

    static const char k_delta_xml[] =
        "<?xml version=\"1.0\"?>\r\n"
        "<!-- ZuLuxer delta-only extra manifest (merged atop vanilla properties/resources.xml at runtime) -->\r\n"
        "<ResourceManifest>\r\n"
        "\r\n<Resources id=\"Register\">\r\n"
        "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
        "<Image id=\"DIALOG_BUTTON_LOCKED\"\t\tpath=\"DialogButtonLocked\" requires=\"zumatestingkit.dll\" />\r\n"
        "</Resources>\r\n"
        "\r\n<Resources id=\"HelpScreen\">\r\n"
        "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
        "<Image id=\"HELP_FRONT_DEV\"\t\t\t\tpath=\"helpfront_dev\" requires=\"zumatestingkit.dll\" />\r\n"
        "<Image id=\"HELP_BACK_DEV\"\t\t\t\tpath=\"helpback_dev\" requires=\"zumatestingkit.dll\" />\r\n"
        "<Image id=\"TUT_MOUSE_M\"\t\t\t\t\tpath=\"tut_mouse_m\" cols=\"2\" requires=\"zumatestingkit.dll\" />\r\n"
        "<Image id=\"TUT_TEMPLE5\"\t\t\t\t\tpath=\"advtemple5_tut\" requires=\"zumatestingkit.dll\" />\r\n"
        "</Resources>\r\n"
        "\r\n<Resources id=\"AdventureScreen\">\r\n"
        "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
        "<Image id=\"ADVTEMPLE5\"\t\t\t\t\tpath=\"advtemple5\" alphaimage=\"_advtemple5\" requires=\"zumatestingkit.dll\" />\r\n"
        "<Image id=\"ADVDOOR5\"\t\t\t\t\tpath=\"advdoor5\" cols=\"3\" requires=\"zumatestingkit.dll\" />\r\n"
        "</Resources>\r\n"
        "\r\n<Resources id=\"LoadingThread\">\r\n"
        "<SetDefaults path=\"images\" idprefix=\"IMAGE_\" />\r\n"
        "<Image id=\"BLUE_BALL\"\t\t\t\t\tpath=\"baBallBlue\" alphagrid=\"_ballalpha\" rows=\"32\" alias=\"BALL_START\" />\r\n"
        "<Image id=\"YELLOW_BALL\"\t\t\t\t\tpath=\"baBallYellow\" alphagrid=\"_ballalpha\" rows=\"32\" />\r\n"
        "<Image id=\"RED_BALL\"\t\t\t\t\tpath=\"baBallRed\" alphagrid=\"_ballalpha\" rows=\"32\" />\r\n"
        "<Image id=\"GREEN_BALL\"\t\t\t\t\tpath=\"baBallGreen\" alphagrid=\"_ballalpha\" rows=\"32\" />\r\n"
        "<Image id=\"PURPLE_BALL\"\t\t\t\t\tpath=\"baBallPurple\" alphagrid=\"_ballalpha\" rows=\"32\" />\r\n"
        "<Image id=\"WHITE_BALL\"\t\t\t\t\tpath=\"baBallWhite\" alphagrid=\"_ballalpha\" rows=\"32\" />\r\n"
        "<Image id=\"BLACK_BALL\"\t\t\t\t\tpath=\"baBallBlack\" alphagrid=\"_ballalpha\" rows=\"32\" alias=\"BALL_END\" requires=\"zumaextracolor.dll\" />\r\n"
        "<Image id=\"COIN\"\t\t\t\t\t\tpath=\"coin\" rows=\"32\" />\r\n"
        "<Image id=\"ZUMA_BAR\"\t\t\t\t\tpath=\"gauge\" />\r\n"
        "<Image id=\"ZUMA_BAR_DONE\"\t\t\t\tpath=\"gaugegreen\" />\r\n"
        "<Image id=\"NEXT_BALL\"\t\t\t\t\tpath=\"baDotz_extra\" cols=\"7\" requires=\"zumaextracolor.dll\" />\r\n"
        "<Image id=\"BLACK_ACCURACY\"\t\t\t\tpath=\"baAccuracyBlack\" alphaimage=\"_ballalpha\" requires=\"zumaextracolor.dll\" />\r\n"
        "<Image id=\"BLACK_BACKWARDS\"\t\t\t\tpath=\"baBackwardsBlack\" alphaimage=\"_ballalpha\" requires=\"zumaextracolor.dll\" />\r\n"
        "<Image id=\"BLACK_SLOW\"\t\t\t\t\tpath=\"baSlowBlack\" alphaimage=\"_ballalpha\" requires=\"zumaextracolor.dll\" />\r\n"
        "<Image id=\"BLACK_BOMB\"\t\t\t\t\tpath=\"baBombBlack\" alphaimage=\"_baBomb\" requires=\"zumaextracolor.dll\" />\r\n"
        "<Image id=\"BLACK_LIGHT\"\t\t\t\t\tpath=\"baLightBlack\" alphaimage=\"_baLight\" requires=\"zumaextracolor.dll\" />\r\n"
        "</Resources>\r\n"
        "\r\n</ResourceManifest>\r\n";

    bool ok = zl_write_bytes(extra_p, k_delta_xml, sizeof(k_delta_xml) - 1u);
    zl_logf(logger, ok
        ? "  [OK] Wrote pure-delta properties/resources_extra.xml (vanilla resources.xml untouched)."
        : "  [ERR] Failed to write properties/resources_extra.xml.");
    return ok;
}

static ZlImg zl_load_img_file(const char *path) {
    ZlImg out = {0};
    int w = 0, h = 0, comp = 0;
    unsigned char *px = stbi_load(path, &w, &h, &comp, 4);
    if (!px || w <= 0 || h <= 0) {
        if (px) stbi_image_free(px);
        return out;
    }
    out.w = w;
    out.h = h;
    out.px = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    if (out.px) {
        memcpy(out.px, px, (size_t)w * (size_t)h * 4u);
    } else {
        out.w = out.h = 0;
    }
    stbi_image_free(px);
    return out;
}

/* 11. Clear stale thumbnails and synthesize crisp 320x240 perm_thumbnails/spiral_<var>.jpg
 *     for all 25 unified ExtraVar Spiral skins so Gauntlet SKIN switcher previews are sharp. */
static void zl_clear_stale_thumbnails(const char *zuma_dir, zl_synth_log_fn logger) {
    char rel[160], abs[1024];
    for (int v = 23; v <= 47; v++) {
        snprintf(rel, sizeof(rel), "levels/perm_thumbnails/spiralbgv%d.jpg", v);
        zl_join_path(abs, sizeof(abs), zuma_dir, rel);
        remove(abs);
        snprintf(rel, sizeof(rel), "levels/cached_thumbnails/spiralbgv%d.png", v);
        zl_join_path(abs, sizeof(abs), zuma_dir, rel);
        remove(abs);
    }
    /* Clear stale cached thumbnails so hk_GetLevelThumbnail uses crisp 320x240 perm_thumbnails/ */
    static const char *const k_all_maps[22] = {
        "spiral", "claw", "riverbed", "targetglyph", "blackswirley", "turnaround", "longrange",
        "tiltspiral", "underover", "warshak", "loopy", "snakepit", "groovefest", "spaceinvaders",
        "triangle", "coaster", "squaresville", "tunnellevel", "serpents", "overunder",
        "inversespiral", "space"
    };
    for (int i = 0; i < 22; i++) {
        snprintf(rel, sizeof(rel), "levels/cached_thumbnails/%s.png", k_all_maps[i]);
        zl_join_path(abs, sizeof(abs), zuma_dir, rel);
        remove(abs);
    }

    zl_logf(logger, "  [OK] Cleared stale cached thumbnails (using bundled 40 engine-rendered perm_thumbnails).");
}

/* Remove stale lowercase gold cancunfloat14 override when vanilla CancunFloat14.{gif,png} exists.
 * Match exact directory-entry case via readdir() so case-insensitive filesystems (macOS APFS / Windows NTFS)
 * never delete the legitimate CancunFloat14.txt! */
static void zl_clear_stale_float_font(const char *zuma_dir) {
#ifdef _WIN32
    (void)zuma_dir;
#else
    char van_gif[1024], van_png[1024], fonts_dir[1024];
    zl_join_path(van_gif, sizeof(van_gif), zuma_dir, "fonts/CancunFloat14.gif");
    zl_join_path(van_png, sizeof(van_png), zuma_dir, "fonts/CancunFloat14.png");
    if (!zl_file_exists(van_gif) && !zl_file_exists(van_png)) return;
    zl_join_path(fonts_dir, sizeof(fonts_dir), zuma_dir, "fonts");
    DIR *dp = opendir(fonts_dir);
    if (!dp) return;
    static const char *const k_stale[3] = {
        "cancunfloat14.gif",
        "_cancunfloat14.gif",
        "cancunfloat14.txt"
    };
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        for (int i = 0; i < 3; i++) {
            if (strcmp(de->d_name, k_stale[i]) == 0) {
                char p[1280];
                snprintf(p, sizeof(p), "%s/%s", fonts_dir, de->d_name);
                remove(p);
                break;
            }
        }
    }
    closedir(dp);
#endif
}

/* 12. 38 SHA-256 verified SFX *.ogg extracted directly from data.mjz */
static bool zl_extract_sfx(const ZlMjz *m, ZlBackupCtx *bak, zl_synth_log_fn logger) {
    static const struct { const char *dst; const char *src; } k_sfx[] = {
        { "sounds/accuracy3.ogg",       "data/sound/catch_powerup_shot_speed.ogg" },
        { "sounds/ballclick1.ogg",      "data/sound/collide_spheres_path.ogg" },
        { "sounds/ballclick2.ogg",      "data/sound/collide_spheres_shot.ogg" },
        { "sounds/ballsdestroyed1.ogg", "data/sound/collapse_1.ogg" },
        { "sounds/ballsdestroyed2.ogg", "data/sound/collapse_2.ogg" },
        { "sounds/ballsdestroyed3.ogg", "data/sound/collapse_3.ogg" },
        { "sounds/ballsdestroyed4.ogg", "data/sound/collapse_4.ogg" },
        { "sounds/ballsdestroyed5.ogg", "data/sound/collapse_5.ogg" },
        { "sounds/bombexplode.ogg",     "data/sound/collapse_fireball.ogg" },
        { "sounds/button1.ogg",         "data/sound/button_click.ogg" },
        { "sounds/button2.ogg",         "data/sound/bullet_swap.ogg" },
        { "sounds/chain1.ogg",          "data/sound/catch_gem.ogg" },
        { "sounds/chant1.ogg",          "data/sound/level_intro.ogg" },
        { "sounds/chant14.ogg",         "data/sound/foul.ogg" },
        { "sounds/chant2.ogg",          "data/sound/level_complete.ogg" },
        { "sounds/chant3.ogg",          "data/sound/spawn_new_group.ogg" },
        { "sounds/chant4.ogg",          "data/sound/progress_complete.ogg" },
        { "sounds/chant5.ogg",          "data/sound/stage_complete.ogg" },
        { "sounds/chant6.ogg",          "data/sound/game_win.ogg" },
        { "sounds/chant8.ogg",          "data/sound/game_over.ogg" },
        { "sounds/chime1.ogg",          "data/sound/collapse_scarab.ogg" },
        { "sounds/choral1.ogg",         "data/sound/button_highlight.ogg" },
        { "sounds/coingrab.ogg",        "data/sound/catch_coin.ogg" },
        { "sounds/earthquake.ogg",      "data/sound/launch_lightning.ogg" },
        { "sounds/endoflevelpop1.ogg",  "data/sound/bonus_scarab_collapse.ogg" },
        { "sounds/extralife.ogg",       "data/sound/extra_life.ogg" },
        { "sounds/fireball1.ogg",       "data/sound/launch_sphere.ogg" },
        { "sounds/frogland2.ogg",       "data/sound/dialog_intro.ogg" },
        { "sounds/gapbonus1.ogg",       "data/sound/spawn_gem.ogg" },
        { "sounds/gemvanishes.ogg",     "data/sound/dialog_extro.ogg" },
        { "sounds/jewelappear.ogg",     "data/sound/spawn_coin.ogg" },
        { "sounds/lighttrail2.ogg",     "data/sound/bonus_scarab_move.ogg" },
        { "sounds/pop.ogg",             "data/sound/bullet_reload.ogg" },
        { "sounds/reverse1.ogg",        "data/sound/catch_powerup_reverse.ogg" },
        { "sounds/rolling.ogg",         "data/sound/spheres_roll.ogg" },
        { "sounds/slowdown1.ogg",       "data/sound/catch_powerup_slow.ogg" },
        { "sounds/ufo1.ogg",            "data/sound/launch_wild.ogg" },
        { "sounds/warning1.ogg",        "data/sound/warning.ogg" },
    };
    int extracted = 0;
    for (size_t i = 0; i < sizeof(k_sfx) / sizeof(k_sfx[0]); i++) {
        size_t sz = 0;
        uint8_t *raw = zl_mjz_read(m, k_sfx[i].src, &sz);
        if (!raw) continue;
        char dst[1024];
        zl_bak_prepare(bak, k_sfx[i].dst, dst, sizeof(dst));
        if (zl_write_bytes(dst, raw, sz)) extracted++;
        free(raw);
    }
    int cleared_wavs = zl_clear_cached_wavs(bak->zuma_dir);
    zl_logf(logger, "  [OK] Extracted %d/38 Luxor SFX *.ogg from data.mjz (cleared %d cached_*.wav).",
            extracted, cleared_wavs);
    return extracted == 38;
}

/* 13. music/zuma.mo3 (exact uncompressed IT 2.14 IMPM matching ZLE_Base/music/zuma.mo3) */
static void wr_u16_le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8); }
static void wr_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static bool zl_gen_zuma_mo3(const ZlMjz *m, ZlBackupCtx *bak, zl_synth_log_fn logger) {
    static const struct { const char *src; const char *fn; uint8_t loop; } k_trks[5] = {
        { "data/music/Giza-Music-Level.ogg",  "level.pcm",    1 },
        { "data/music/Giza-Music-Menu.ogg",   "menu.pcm",     1 },
        { "data/music/Giza-Music-Danger.ogg", "danger.pcm",   1 },
        { "data/sound/game_win.ogg",          "win.pcm",      0 },
        { "data/sound/game_over.ogg",         "gameover.pcm", 0 },
    };

    int16_t *pcm[5] = {0};
    uint32_t frames[5] = {0};
    uint32_t rates[5] = {44100, 44100, 44100, 44100, 44100};

    for (int i = 0; i < 5; i++) {
        size_t osz = 0;
        uint8_t *ogg = zl_mjz_read(m, k_trks[i].src, &osz);
        if (!ogg) {
            zl_logf(logger, "  [ERR] Missing %s in data.mjz", k_trks[i].src);
            for (int j = 0; j < i; j++) free(pcm[j]);
            return false;
        }
        int ch = 0, sr = 0;
        short *inter = NULL;
        int ns = stb_vorbis_decode_memory(ogg, (int)osz, &ch, &sr, &inter);
        free(ogg);
        if (ns <= 0 || !inter) {
            zl_logf(logger, "  [ERR] Failed to decode %s", k_trks[i].src);
            for (int j = 0; j < i; j++) free(pcm[j]);
            return false;
        }
        /* Downmix stereo -> mono 16-bit signed PCM (compact & matches ZLE_Base IMPM flags=0x13/0x03) */
        int16_t *mono = (int16_t *)malloc((size_t)ns * sizeof(int16_t));
        if (!mono) { free(inter); for (int j = 0; j < i; j++) free(pcm[j]); return false; }
        for (int k = 0; k < ns; k++) {
            int acc = 0;
            for (int c = 0; c < ch; c++) acc += inter[k * ch + c];
            mono[k] = (int16_t)(acc / ch);
        }
        free(inter);
        pcm[i] = mono;
        frames[i] = (uint32_t)ns;
        rates[i] = (uint32_t)(sr > 0 ? sr : 44100);
    }

    /* Exact 8-subsong order table matching vanilla Zuma (43 orders, 5 samples, 16 patterns):
     *   0x00 (0):  Level (smp 1, looped)   -> hold ord 1  (pat 8,  B01)
     *   0x18 (24): Menu  (smp 2, looped)   -> hold ord 25 (pat 9,  B19)
     *   0x1C (28): Menu  (smp 2, looped)   -> hold ord 29 (pat 10, B1D)
     *   0x20 (32): Menu  (smp 2, looped)   -> hold ord 33 (pat 11, B21)
     *   0x22 (34): Menu  (smp 2, looped)   -> hold ord 35 (pat 12, B23)
     *   0x24 (36): Danger (smp 3, looped)  -> hold ord 37 (pat 13, B25)
     *   0x26 (38): Level Win (smp 4, 1x)   -> row 1 B28 -> silent hold ord 40 (pat 14, B28)
     *   0x27 (39): Game Over (smp 5, 1x)   -> row 1 B29 -> silent hold ord 41 (pat 15, B29)
     */
    static const uint8_t k_orders[43] = {
        0, 8, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254,
        254, 254, 254, 254, 254, 254, 254, 254,
        1, 9, 254, 254,
        2, 10, 254, 254,
        3, 11, 4, 12, 5, 13, 6, 7, 14, 15, 255
    };
    const uint16_t ord_num = 43, ins_num = 0, smp_num = 5, pat_num = 16;

    /* Build all 16 IT 2.14 patterns dynamically so variable packed sizes are exact */
    static const uint8_t k_pat_smp[8]   = { 1, 2, 2, 2, 2, 3, 4, 5 };
    static const uint8_t k_pat_jmp[8]   = { 0, 0, 0, 0, 0, 0, 0x28, 0x29 }; /* pat 6 -> ord 40, pat 7 -> ord 41 */
    static const uint8_t k_hold_jmp[8]  = { 0x01, 0x19, 0x1D, 0x21, 0x23, 0x25, 0x28, 0x29 };

    uint8_t pat_buf[16][96];
    uint16_t pat_len[16];
    uint16_t pat_total[16];

    for (int p = 0; p < 8; p++) {
        uint8_t *body = pat_buf[p] + 8;
        uint16_t pos = 0;
        /* Row 0: Ch 1 trigger note C-5 (0x3C), sample k_pat_smp[p], vol 64 */
        body[pos++] = 0x81;
        body[pos++] = 0x07;
        body[pos++] = 0x3C;
        body[pos++] = k_pat_smp[p];
        body[pos++] = 64;
        body[pos++] = 0x00;
        /* Row 1: for one-shots (Win/Game Over), jump over next subsong into silent hold */
        if (k_pat_jmp[p] != 0) {
            body[pos++] = 0x81;
            body[pos++] = 0x08;
            body[pos++] = 0x02; /* IT command B = Position Jump */
            body[pos++] = k_pat_jmp[p];
            body[pos++] = 0x00;
        } else {
            body[pos++] = 0x00;
        }
        wr_u16_le(pat_buf[p], pos);
        wr_u16_le(pat_buf[p] + 2, 2); /* 2 rows */
        wr_u32_le(pat_buf[p] + 4, 0);
        pat_len[p] = pos;
        pat_total[p] = (uint16_t)(8 + pos);
    }
    for (int h = 0; h < 8; h++) {
        int p = 8 + h;
        uint8_t *body = pat_buf[p] + 8;
        uint16_t pos = 0;
        /* 63 empty rows (64-row hold = 7.68s at speed=6, tempo=125) */
        for (int r = 0; r < 63; r++) body[pos++] = 0x00;
        /* Row 63: Ch 1 command Bxx jumping back to start of this hold order */
        body[pos++] = 0x81;
        body[pos++] = 0x08;
        body[pos++] = 0x02;
        body[pos++] = k_hold_jmp[h];
        body[pos++] = 0x00;
        wr_u16_le(pat_buf[p], pos);
        wr_u16_le(pat_buf[p] + 2, 64); /* 64 rows */
        wr_u32_le(pat_buf[p] + 4, 0);
        pat_len[p] = pos;
        pat_total[p] = (uint16_t)(8 + pos);
    }

    /* Compute exact header offsets */
    uint32_t smp_tbl_off = 192 + ord_num;
    uint32_t pat_tbl_off = smp_tbl_off + smp_num * 4;
    uint32_t smp_hdr_start = pat_tbl_off + pat_num * 4;
    uint32_t pat_start = smp_hdr_start + smp_num * 80;
    uint32_t pat_offsets[16];
    uint32_t cur_pat = pat_start;
    for (int p = 0; p < pat_num; p++) {
        pat_offsets[p] = cur_pat;
        cur_pat += pat_total[p];
    }
    uint32_t pcm_start = cur_pat;
    (void)pat_len;

    char dst[1024];
    zl_bak_prepare(bak, "music/zuma.mo3", dst, sizeof(dst));
    remove(dst);
    FILE *fo = fopen(dst, "wb");
    if (!fo) { for (int i = 0; i < 5; i++) free(pcm[i]); return false; }

    uint8_t hdr[192];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "IMPM", 4);
    memcpy(hdr + 4, "Zuma Luxor Spiral Edition", 25);
    wr_u16_le(hdr + 32, ord_num);
    wr_u16_le(hdr + 34, ins_num);
    wr_u16_le(hdr + 36, smp_num);
    wr_u16_le(hdr + 38, pat_num);
    wr_u16_le(hdr + 40, 0x0214);
    wr_u16_le(hdr + 42, 0x0214);
    wr_u16_le(hdr + 44, 0x0009); /* stereo + linear slides, sample mode */
    wr_u16_le(hdr + 46, 0x0001); /* special */
    hdr[48] = 128; /* global vol */
    hdr[49] = 128; /* mix vol */
    hdr[50] = 6;   /* initial speed */
    hdr[51] = 125; /* initial tempo (64 rows = 7.68s) */
    hdr[52] = 128; /* panning separation */
    hdr[64] = 0x20; /* channel 1: exact center (32) */
    for (int i = 1; i < 64; i++) hdr[64 + i] = 0xA0; /* mute channels 2..64 */
    memset(hdr + 128, 64, 64); /* channel vol */
    fwrite(hdr, 1, 192, fo);
    fwrite(k_orders, 1, ord_num, fo);

    for (int i = 0; i < smp_num; i++) {
        uint8_t b[4]; wr_u32_le(b, smp_hdr_start + (uint32_t)i * 80); fwrite(b, 1, 4, fo);
    }
    for (int i = 0; i < pat_num; i++) {
        uint8_t b[4]; wr_u32_le(b, pat_offsets[i]); fwrite(b, 1, 4, fo);
    }

    /* Sample headers (80 bytes each) */
    uint32_t cur_pcm = pcm_start;
    for (int i = 0; i < 5; i++) {
        uint8_t sh[80];
        memset(sh, 0, sizeof(sh));
        memcpy(sh, "IMPS", 4);
        strncpy((char *)(sh + 4), k_trks[i].fn, 12);
        sh[17] = 64; /* global vol */
        sh[18] = k_trks[i].loop ? 0x13 : 0x03; /* has data | 16-bit | (loop) */
        sh[19] = 64; /* default vol */
        sh[46] = 0x01; /* signed PCM */
        sh[47] = 0x00;
        wr_u32_le(sh + 48, frames[i]);
        wr_u32_le(sh + 52, 0);
        wr_u32_le(sh + 56, k_trks[i].loop ? frames[i] : 0);
        wr_u32_le(sh + 60, rates[i]);
        wr_u32_le(sh + 72, cur_pcm);
        fwrite(sh, 1, 80, fo);
        cur_pcm += frames[i] * 2;
    }

    /* Write all 16 variable-length IT 2.14 patterns */
    for (int p = 0; p < pat_num; p++) {
        fwrite(pat_buf[p], 1, pat_total[p], fo);
    }

    /* Write 16-bit mono PCM payloads */
    for (int i = 0; i < 5; i++) {
        fwrite(pcm[i], 2, frames[i], fo);
        free(pcm[i]);
    }
    fclose(fo);
    zl_logf(logger, "  [OK] Synthesized music/zuma.mo3 (IT 2.14 IMPM, 8 subsongs, center pan) from data.mjz.");
    return true;
}

/* ---------------- Public Entry Points ---------------- */
bool zl_luxor_synth_apply(const char *zuma_dir, const char *luxor_dir, zl_synth_log_fn logger) {
    char err[256] = {0};
    ZlMjz m;
    if (!zl_mjz_open(luxor_dir, &m, err, sizeof(err))) {
        zl_logf(logger, "[ERROR] %s", err);
        return false;
    }

    ZlBackupCtx bak;
    zl_bak_init(&bak, zuma_dir);

    zl_logf(logger, "Synthesizing Luxor assets strictly from data/data.mjz (%u entries)...", m.count);
    bool ok = true;
    ok &= zl_gen_menubar(&m, &bak);
    ok &= zl_gen_menubutton(&m, &bak);
    ok &= zl_gen_gauges(&m, &bak);
    ok &= zl_gen_toadlives(&m, &bak);
    ok &= zl_gen_balls_and_coin(&m, &bak);
    ok &= zl_gen_pyramid_pit(&m, &bak);
    ok &= zl_gen_dialogbutton(&m, &bak);
    ok &= zl_gen_dialogbox(&m, &bak);
    ok &= zl_gen_sliders(&m, &bak);
    ok &= zl_gen_checkboxes(&m, &bak);
    ok &= zl_gen_help_screens(&m, &bak);
    ok &= zl_gen_cursor_pointer(&bak);
    ok &= zl_gen_powerups(&m, &bak, logger);
    ok &= zl_gen_particles(&m, &bak);
    zl_hide_legacy_fonts(&bak);
    ok &= zl_synthesize_luxor_fonts(&m, &bak, logger);
    ok &= zl_patch_resources_xml(&bak, logger);
    zl_clear_stale_thumbnails(zuma_dir, logger);
    zl_clear_stale_float_font(zuma_dir);
    ok &= zl_extract_sfx(&m, &bak, logger);
    ok &= zl_gen_zuma_mo3(&m, &bak, logger);

    zl_bak_close(&bak);
    zl_mjz_close(&m);
    zl_logf(logger, ok ? "  [OK] Luxor asset synthesis complete." : "  [WARN] Some Luxor assets failed to synthesize.");
    return ok;
}

bool zl_luxor_synth_restore(const char *zuma_dir, zl_synth_log_fn logger) {
    char bak_dir[1024], manifest_path[1024];
    zl_join_path(bak_dir, sizeof(bak_dir), zuma_dir, "bak");
    zl_join_path(manifest_path, sizeof(manifest_path), bak_dir, ".zl_deployed_manifest.txt");
    FILE *mf = fopen(manifest_path, "r");
    if (!mf) return true;

    int restored = 0, removed = 0;
    char **seen = NULL;
    size_t seen_cnt = 0, seen_cap = 0;
    char line[1024];
    while (fgets(line, sizeof(line), mf)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\r' || line[l - 1] == '\n')) line[--l] = '\0';
        if (l == 0) continue;
        bool dup = false;
        for (size_t si = 0; si < seen_cnt; si++) {
            if (strcmp(seen[si], line) == 0) { dup = true; break; }
        }
        if (dup) continue;
        if (seen_cnt == seen_cap) {
            size_t nc = seen_cap ? seen_cap * 2 : 64;
            char **ns = (char **)realloc(seen, nc * sizeof(char *));
            if (ns) { seen = ns; seen_cap = nc; }
        }
        if (seen_cnt < seen_cap) {
            seen[seen_cnt++] = strdup(line);
        }
        char live_p[1024], bak_p[1024];
        zl_join_path(live_p, sizeof(live_p), zuma_dir, line);
        zl_join_path(bak_p, sizeof(bak_p), bak_dir, line);
        if (zl_file_exists(bak_p)) {
            zl_bak_ensure_parent(live_p);
            if (zl_copy_file(bak_p, live_p)) {
                remove(bak_p);
                restored++;
            }
        } else if (zl_file_exists(live_p)) {
            remove(live_p);
            removed++;
        }
    }
    for (size_t si = 0; si < seen_cnt; si++) free(seen[si]);
    free(seen);
    fclose(mf);
    remove(manifest_path);
    int cleared_wavs = zl_clear_cached_wavs(zuma_dir);
    zl_logf(logger, "  [OK] Restored %d original files, removed %d Luxor-synthesized files (cleared %d cached_*.wav).",
            restored, removed, cleared_wavs);
    return true;
}
