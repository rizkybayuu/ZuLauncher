#define _POSIX_C_SOURCE 200809L
#include "zl_archive.h"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include "zl_zip.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static bool ends_ci(const char *s, const char *ext) {
    size_t sl = strlen(s), el = strlen(ext);
    return sl >= el && zl_stricmp(s + sl - el, ext) == 0;
}

static const char *const kArchiveExts[] = {
    ".tar.gz", ".tar.bz2", ".tar.xz", ".tar.zst",
    ".tgz", ".tbz2", ".txz", ".tzst",
    ".zip", ".rar", ".7z", ".tar"
};

bool zl_archive_is_zip(const char *path) {
    return path && path[0] && ends_ci(path, ".zip");
}

bool zl_archive_is_supported(const char *path) {
    if (!path || !path[0]) return false;
    for (size_t i = 0; i < sizeof(kArchiveExts) / sizeof(kArchiveExts[0]); ++i) {
        if (ends_ci(path, kArchiveExts[i])) return true;
    }
    return false;
}

void zl_archive_strip_ext(const char *filename, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!filename) return;
    snprintf(out, cap, "%s", filename);
    for (size_t i = 0; i < sizeof(kArchiveExts) / sizeof(kArchiveExts[0]); ++i) {
        size_t sl = strlen(out), el = strlen(kArchiveExts[i]);
        if (sl > el && zl_stricmp(out + sl - el, kArchiveExts[i]) == 0) {
            out[sl - el] = '\0';
            return;
        }
    }
}

static bool is_tar_gz_ext(const char *path) {
    return ends_ci(path, ".tar.gz") || ends_ci(path, ".tgz");
}

static bool is_plain_tar_ext(const char *path) {
    return ends_ci(path, ".tar");
}

/* ---------- Pure-C TAR / TAR.GZ Stream Extractor ---------- */

static uint64_t parse_tar_octal(const uint8_t *p, size_t len) {
    if (len > 0 && (p[0] & 0x80u)) {
        /* GNU base-256 big-endian integer */
        uint64_t v = 0;
        for (size_t i = 1; i < len; ++i) v = (v << 8) | p[i];
        return v;
    }
    uint64_t v = 0;
    size_t i = 0;
    while (i < len && (p[i] == ' ' || p[i] == '\0')) ++i;
    while (i < len && p[i] >= '0' && p[i] <= '7') {
        v = (v << 3) + (uint64_t)(p[i] - '0');
        ++i;
    }
    return v;
}

typedef enum {
    TAR_HDR = 0,
    TAR_DATA,
    TAR_PAD,
    TAR_DONE
} TarPhase;

typedef struct {
    const char *dst_dir;
    TarPhase    phase;
    uint8_t     hdr[512];
    size_t      hdr_pos;
    uint64_t    rem_data;
    uint64_t    rem_pad;
    char        cur_type;
    char        long_name[ZL_PATH_MAX];
    char        pax_path[ZL_PATH_MAX];
    char       *meta_buf;
    size_t      meta_len;
    size_t      meta_cap;
    FILE       *out_fp;
    int         zero_blocks;
    int         files_written;
    bool        failed;
    char        err[256];
} TarStream;

static void tar_stream_init(TarStream *ts, const char *dst_dir) {
    memset(ts, 0, sizeof(*ts));
    ts->dst_dir = dst_dir;
    ts->phase = TAR_HDR;
}

static void tar_stream_close(TarStream *ts) {
    if (ts->out_fp) { fclose(ts->out_fp); ts->out_fp = NULL; }
    free(ts->meta_buf);
    ts->meta_buf = NULL;
}

static void parse_pax_path_records(const char *buf, size_t len, char *out_path, size_t cap) {
    size_t i = 0;
    while (i < len) {
        size_t sp = i;
        while (sp < len && buf[sp] >= '0' && buf[sp] <= '9') sp++;
        if (sp == i || sp >= len || buf[sp] != ' ') break;
        size_t rec_len = (size_t)strtoul(buf + i, NULL, 10);
        if (rec_len == 0 || i + rec_len > len) break;
        const char *kv = buf + sp + 1;
        size_t kv_len = (i + rec_len) - (sp + 1);
        if (kv_len > 5 && strncmp(kv, "path=", 5) == 0) {
            size_t plen = kv_len - 5;
            if (plen > 0 && kv[5 + plen - 1] == '\n') plen--;
            if (plen >= cap) plen = cap - 1;
            memcpy(out_path, kv + 5, plen);
            out_path[plen] = '\0';
        }
        i += rec_len;
    }
}

static bool tar_process_header(TarStream *ts) {
    bool all_zero = true;
    for (size_t i = 0; i < 512; ++i) {
        if (ts->hdr[i] != 0) { all_zero = false; break; }
    }
    if (all_zero) {
        ts->zero_blocks++;
        if (ts->zero_blocks >= 2) ts->phase = TAR_DONE;
        return true;
    }
    ts->zero_blocks = 0;

    uint64_t sz = parse_tar_octal(ts->hdr + 124, 12);
    char tflag = (char)ts->hdr[156];
    if (tflag == '\0') tflag = '0';
    uint64_t pad = (512u - (sz % 512u)) % 512u;

    if (tflag == 'L' || tflag == 'x' || tflag == 'g') {
        free(ts->meta_buf);
        ts->meta_len = 0;
        ts->meta_cap = (size_t)(sz < (1024u * 1024u) ? sz + 1u : 0);
        ts->meta_buf = ts->meta_cap ? (char *)calloc(1, ts->meta_cap) : NULL;
        ts->cur_type = tflag;
        ts->rem_data = sz;
        ts->rem_pad = pad;
        ts->phase = (sz > 0) ? TAR_DATA : (pad > 0 ? TAR_PAD : TAR_HDR);
        return true;
    }

    char raw_name[ZL_PATH_MAX] = {0};
    if (ts->pax_path[0]) {
        snprintf(raw_name, sizeof(raw_name), "%s", ts->pax_path);
        ts->pax_path[0] = '\0';
        ts->long_name[0] = '\0';
    } else if (ts->long_name[0]) {
        snprintf(raw_name, sizeof(raw_name), "%s", ts->long_name);
        ts->long_name[0] = '\0';
    } else {
        char prefix[156], name[101];
        memcpy(name, ts->hdr, 100); name[100] = '\0';
        memcpy(prefix, ts->hdr + 345, 155); prefix[155] = '\0';
        if (prefix[0] && memcmp(ts->hdr + 257, "ustar", 5) == 0) {
            snprintf(raw_name, sizeof(raw_name), "%s/%s", prefix, name);
        } else {
            snprintf(raw_name, sizeof(raw_name), "%s", name);
        }
    }

    for (char *p = raw_name; *p; ++p) if (*p == '\\') *p = '/';
    char *rel = raw_name;
    while (rel[0] == '.' && rel[1] == '/') rel += 2;
    size_t rl = strlen(rel);
    while (rl > 0 && rel[rl - 1] == '/') rel[--rl] = '\0';

    if (tflag == '0' || tflag == '7') {
        if (rel[0] && zl_path_is_safe_rel(rel)) {
            char dst[ZL_PATH_MAX], parent[ZL_PATH_MAX];
            zl_path_join(dst, sizeof(dst), ts->dst_dir, rel);
            zl_path_dirname(dst, parent, sizeof(parent));
            if (zl_mkdir_p(parent)) {
                ts->out_fp = fopen(dst, "wb");
                if (!ts->out_fp) {
                    ts->failed = true;
                    snprintf(ts->err, sizeof(ts->err), "Failed writing extracted file: %s", rel);
                    return false;
                }
                ts->files_written++;
            }
        }
    } else if (tflag == '5') {
        if (rel[0] && zl_path_is_safe_rel(rel)) {
            char dst[ZL_PATH_MAX];
            zl_path_join(dst, sizeof(dst), ts->dst_dir, rel);
            zl_mkdir_p(dst);
        }
    }

    ts->cur_type = tflag;
    ts->rem_data = sz;
    ts->rem_pad = pad;
    if (sz > 0) {
        ts->phase = TAR_DATA;
    } else {
        if (ts->out_fp) { fclose(ts->out_fp); ts->out_fp = NULL; }
        ts->phase = (pad > 0) ? TAR_PAD : TAR_HDR;
    }
    return true;
}

static bool tar_stream_feed(TarStream *ts, const uint8_t *buf, size_t len) {
    size_t pos = 0;
    while (pos < len && !ts->failed && ts->phase != TAR_DONE) {
        if (ts->phase == TAR_HDR) {
            size_t need = 512u - ts->hdr_pos;
            size_t take = (len - pos < need) ? (len - pos) : need;
            memcpy(ts->hdr + ts->hdr_pos, buf + pos, take);
            ts->hdr_pos += take;
            pos += take;
            if (ts->hdr_pos == 512u) {
                ts->hdr_pos = 0;
                if (!tar_process_header(ts)) return false;
            }
        } else if (ts->phase == TAR_DATA) {
            size_t take = (len - pos < ts->rem_data) ? (len - pos) : (size_t)ts->rem_data;
            if (ts->out_fp) {
                if (fwrite(buf + pos, 1, take, ts->out_fp) != take) {
                    ts->failed = true;
                    snprintf(ts->err, sizeof(ts->err), "Disk write failed while extracting TAR archive.");
                    return false;
                }
            } else if (ts->meta_buf && ts->meta_len + take < ts->meta_cap) {
                memcpy(ts->meta_buf + ts->meta_len, buf + pos, take);
                ts->meta_len += take;
            }
            ts->rem_data -= take;
            pos += take;
            if (ts->rem_data == 0) {
                if (ts->out_fp) { fclose(ts->out_fp); ts->out_fp = NULL; }
                if (ts->cur_type == 'L' && ts->meta_buf) {
                    ts->meta_buf[ts->meta_len] = '\0';
                    snprintf(ts->long_name, sizeof(ts->long_name), "%s", ts->meta_buf);
                } else if (ts->cur_type == 'x' && ts->meta_buf) {
                    parse_pax_path_records(ts->meta_buf, ts->meta_len, ts->pax_path, sizeof(ts->pax_path));
                }
                free(ts->meta_buf); ts->meta_buf = NULL; ts->meta_len = 0; ts->meta_cap = 0;
                ts->phase = (ts->rem_pad > 0) ? TAR_PAD : TAR_HDR;
            }
        } else if (ts->phase == TAR_PAD) {
            size_t take = (len - pos < ts->rem_pad) ? (len - pos) : (size_t)ts->rem_pad;
            ts->rem_pad -= take;
            pos += take;
            if (ts->rem_pad == 0) ts->phase = TAR_HDR;
        }
    }
    return !ts->failed;
}

static bool extract_tar_or_tgz_builtin(const char *archive_path, const char *dst_dir, bool gzip,
                                       char *err_buf, size_t err_cap) {
    FILE *fp = fopen(archive_path, "rb");
    if (!fp) {
        if (err_buf) snprintf(err_buf, err_cap, "Cannot open archive file.");
        return false;
    }

    TarStream ts;
    tar_stream_init(&ts, dst_dir);

    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (gzip) {
        if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) {
            fclose(fp);
            tar_stream_close(&ts);
            if (err_buf) snprintf(err_buf, err_cap, "zlib inflateInit2 failed.");
            return false;
        }
    }

    uint8_t in_buf[32768];
    uint8_t out_buf[65536];
    bool ok = true;

    for (;;) {
        size_t nr = fread(in_buf, 1, sizeof(in_buf), fp);
        if (nr == 0) break;

        if (!gzip) {
            if (!tar_stream_feed(&ts, in_buf, nr)) { ok = false; break; }
            if (ts.phase == TAR_DONE) break;
        } else {
            zs.next_in = in_buf;
            zs.avail_in = (uInt)nr;
            while (zs.avail_in > 0 && ok && ts.phase != TAR_DONE) {
                zs.next_out = out_buf;
                zs.avail_out = sizeof(out_buf);
                int zr = inflate(&zs, Z_NO_FLUSH);
                size_t have = sizeof(out_buf) - zs.avail_out;
                if (have > 0 && !tar_stream_feed(&ts, out_buf, have)) {
                    ok = false;
                    break;
                }
                if (zr == Z_STREAM_END) {
                    /* Support concatenated gzip streams if present */
                    if (zs.avail_in > 0) inflateReset(&zs);
                    else break;
                } else if (zr != Z_OK && zr != Z_BUF_ERROR) {
                    snprintf(ts.err, sizeof(ts.err), "Corrupt gzip stream in archive.");
                    ok = false;
                    break;
                }
            }
            if (!ok) break;
        }
    }

    if (gzip) inflateEnd(&zs);
    fclose(fp);
    int written = ts.files_written;
    if (err_buf && !ok && ts.err[0]) snprintf(err_buf, err_cap, "%s", ts.err);
    tar_stream_close(&ts);
    if (ok && written <= 0) {
        if (err_buf) snprintf(err_buf, err_cap, "Archive contained no extractable files.");
        return false;
    }
    return ok && written > 0;
}

/* ---------- Platform Native Extractors for RAR / 7Z / TAR.XZ / BZ2 / ZST ---------- */

#ifndef _WIN32
static bool run_cmd_wait(const char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status = 1;
    if (waitpid(pid, &status, 0) < 0) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#else
static bool win_find_tool(const char *exe_name, const char *prog_sub1, const char *prog_sub2, char *out, size_t cap) {
    char path[ZL_PATH_MAX];
    const char *pf = getenv("ProgramFiles");
    const char *pf86 = getenv("ProgramFiles(x86)");
    if (pf && prog_sub1) {
        snprintf(path, sizeof(path), "%s\\%s", pf, prog_sub1);
        if (zl_file_exists(path)) { snprintf(out, cap, "%s", path); return true; }
    }
    if (pf86 && prog_sub2) {
        snprintf(path, sizeof(path), "%s\\%s", pf86, prog_sub2);
        if (zl_file_exists(path)) { snprintf(out, cap, "%s", path); return true; }
    }
    DWORD r = SearchPathA(NULL, exe_name, NULL, (DWORD)cap, out, NULL);
    return (r > 0 && r < cap);
}

static bool win_exec_tool_wait(const char *exe_path, const char *params) {
    char cmd_line[ZL_PATH_MAX * 3 + 96];
    snprintf(cmd_line, sizeof(cmd_line), "\"%s\" %s", exe_path, params ? params : "");
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWMINNOACTIVE;
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(exe_path, cmd_line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}
#endif

static int count_files_cb(const ZlWalkEntry *ent, void *ctx) {
    if (!ent->is_dir) (*(int *)ctx)++;
    return 0;
}

bool zl_archive_extract_to_dir(const char *archive_path, const char *dst_dir, char *err_buf, size_t err_cap) {
    if (err_buf && err_cap > 0) err_buf[0] = '\0';
    if (!archive_path || !archive_path[0] || !dst_dir || !dst_dir[0]) return false;
    zl_rm_tree(dst_dir);
    if (!zl_mkdir_p(dst_dir)) {
        if (err_buf) snprintf(err_buf, err_cap, "Cannot create temporary extraction folder.");
        return false;
    }

    if (zl_archive_is_zip(archive_path)) {
        ZlZipArchive z;
        if (!zl_zip_open(archive_path, &z)) {
            if (err_buf) snprintf(err_buf, err_cap, "Invalid or corrupted ZIP archive.");
            return false;
        }
        bool ok = zl_zip_extract_all(&z, dst_dir, NULL, true);
        zl_zip_close(&z);
        if (!ok && err_buf) snprintf(err_buf, err_cap, "Failed extracting ZIP archive.");
        return ok;
    }

    if (is_plain_tar_ext(archive_path)) {
        return extract_tar_or_tgz_builtin(archive_path, dst_dir, false, err_buf, err_cap);
    }
    if (is_tar_gz_ext(archive_path)) {
        return extract_tar_or_tgz_builtin(archive_path, dst_dir, true, err_buf, err_cap);
    }

#ifdef _WIN32
    char params[ZL_PATH_MAX * 2 + 64];
    char tool[ZL_PATH_MAX];
    bool is_rar = ends_ci(archive_path, ".rar");
    bool extracted = false;

    /* 1. Windows 10/11 built-in bsdtar (Win11 23H2+ supports .rar, .7z, .tar.*) */
    char sysdir[ZL_PATH_MAX] = {0};
    GetSystemDirectoryA(sysdir, sizeof(sysdir));
    char tar_exe[ZL_PATH_MAX];
    snprintf(tar_exe, sizeof(tar_exe), "%s\\tar.exe", sysdir);
    if (zl_file_exists(tar_exe)) {
        snprintf(params, sizeof(params), "-xf \"%s\" -C \"%s\"", archive_path, dst_dir);
        extracted = win_exec_tool_wait(tar_exe, params);
    }
    /* 2. WinRAR / UnRAR.exe for .rar */
    if (!extracted && is_rar &&
        win_find_tool("UnRAR.exe", "WinRAR\\UnRAR.exe", "WinRAR\\UnRAR.exe", tool, sizeof(tool))) {
        snprintf(params, sizeof(params), "x -o+ -inul \"%s\" \"%s\\\"", archive_path, dst_dir);
        extracted = win_exec_tool_wait(tool, params);
    }
    /* 3. 7-Zip (7z.exe) for .7z, .rar, .tar.xz, .tar.bz2, etc. */
    if (!extracted &&
        win_find_tool("7z.exe", "7-Zip\\7z.exe", "7-Zip\\7z.exe", tool, sizeof(tool))) {
        snprintf(params, sizeof(params), "x -y -o\"%s\" \"%s\"", dst_dir, archive_path);
        extracted = win_exec_tool_wait(tool, params);
    }
    if (!extracted) {
        if (err_buf) {
            snprintf(err_buf, err_cap,
                     is_rar ? "RAR extraction requires Windows 11 tar.exe, WinRAR, or 7-Zip (or convert to .zip/.tar.gz)."
                            : "Archive format requires Windows tar.exe or 7-Zip (or use .zip/.tar.gz).");
        }
        return false;
    }
#elif defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
    (void)archive_path;
    if (err_buf) {
        snprintf(err_buf, err_cap,
                 "On mobile platforms, built-in extraction supports .zip, .tar, .tar.gz, and .tgz archives.");
    }
    return false;
#else
    bool is_rar = ends_ci(archive_path, ".rar");
    bool extracted = false;
    if (is_rar) {
        char dst_slash[ZL_PATH_MAX];
        snprintf(dst_slash, sizeof(dst_slash), "%s/", dst_dir);
        const char *av_unrar[]  = { "unrar", "x", "-o+", "-idq", archive_path, dst_slash, NULL };
        const char *av_bsdtar[] = { "bsdtar", "-xf", archive_path, "-C", dst_dir, NULL };
        const char *av_7z[]     = { "7z", "x", "-y", "-bso0", "-bsp0", NULL, archive_path, NULL };
        char o_arg[ZL_PATH_MAX + 8];
        snprintf(o_arg, sizeof(o_arg), "-o%s", dst_dir);
        av_7z[5] = o_arg;
        extracted = run_cmd_wait(av_unrar) || run_cmd_wait(av_bsdtar) || run_cmd_wait(av_7z);
    } else {
        const char *av_bsdtar[] = { "bsdtar", "-xf", archive_path, "-C", dst_dir, NULL };
        const char *av_tar[]    = { "tar", "-xf", archive_path, "-C", dst_dir, NULL };
        const char *av_7z[]     = { "7z", "x", "-y", "-bso0", "-bsp0", NULL, archive_path, NULL };
        char o_arg[ZL_PATH_MAX + 8];
        snprintf(o_arg, sizeof(o_arg), "-o%s", dst_dir);
        av_7z[5] = o_arg;
        extracted = run_cmd_wait(av_bsdtar) || run_cmd_wait(av_tar) || run_cmd_wait(av_7z);
    }
    if (!extracted) {
        if (err_buf) {
            snprintf(err_buf, err_cap,
                     is_rar ? "RAR extraction requires unrar, bsdtar, or 7z on Linux."
                            : "Format requires bsdtar, tar, or 7z on Linux.");
        }
        return false;
    }
#endif

    int cnt = 0;
    zl_walk_dir(dst_dir, count_files_cb, &cnt);
    if (cnt <= 0) {
        if (err_buf) snprintf(err_buf, err_cap, "Archive extracted 0 files.");
        return false;
    }
    return true;
}
