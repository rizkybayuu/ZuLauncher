#define _POSIX_C_SOURCE 200809L
#include "zl_fs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

void zl_path_normalize_slashes(char *path) {
    if (!path) return;
#ifdef _WIN32
    const char sep = '\\';
    const char other = '/';
#else
    const char sep = '/';
    const char other = '\\';
#endif
    for (char *p = path; *p; ++p) {
        if (*p == other) *p = sep;
    }
    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == sep) {
        if (len == 3 && path[1] == ':' && path[2] == '\\') break;
        path[--len] = '\0';
    }
}

void zl_path_join(char *dst, size_t cap, const char *base, const char *rel) {
    if (!dst || cap == 0) return;
    char base_buf[ZL_PATH_MAX] = { 0 };
    char rel_buf[ZL_PATH_MAX] = { 0 };
    if (base && base[0]) snprintf(base_buf, sizeof(base_buf), "%s", base);
    if (rel && rel[0])   snprintf(rel_buf, sizeof(rel_buf), "%s", rel);

    dst[0] = '\0';
    if (!base_buf[0]) {
        snprintf(dst, cap, "%s", rel_buf);
        zl_path_normalize_slashes(dst);
        return;
    }
    if (!rel_buf[0]) {
        snprintf(dst, cap, "%s", base_buf);
        zl_path_normalize_slashes(dst);
        return;
    }
    size_t blen = strlen(base_buf);
    bool bslash = (blen > 0 && (base_buf[blen - 1] == '/' || base_buf[blen - 1] == '\\'));
    const char *r = rel_buf;
    while (*r == '/' || *r == '\\') r++;
#ifdef _WIN32
    snprintf(dst, cap, bslash ? "%s%s" : "%s\\%s", base_buf, r);
#else
    snprintf(dst, cap, bslash ? "%s%s" : "%s/%s", base_buf, r);
#endif
    zl_path_normalize_slashes(dst);
}

void zl_path_dirname(const char *path, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!path || !path[0]) return;
    snprintf(out, cap, "%s", path);
    zl_path_normalize_slashes(out);
    size_t len = strlen(out);
    while (len > 0 && out[len - 1] != '/' && out[len - 1] != '\\') {
        len--;
    }
    if (len == 0) {
        snprintf(out, cap, ".");
        return;
    }
    if (len == 1 && (out[0] == '/' || out[0] == '\\')) {
        out[1] = '\0';
        return;
    }
    if (len == 3 && out[1] == ':' && (out[2] == '\\' || out[2] == '/')) {
        out[3] = '\0';
        return;
    }
    out[len - 1] = '\0';
}

const char *zl_path_basename(const char *path) {
    if (!path) return "";
    const char *s1 = strrchr(path, '/');
    const char *s2 = strrchr(path, '\\');
    const char *s = s1 > s2 ? s1 : s2;
    return s ? (s + 1) : path;
}

int zl_stricmp(const char *a, const char *b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        ++a;
        ++b;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

bool zl_path_is_safe_rel(const char *rel) {
    if (!rel || !rel[0]) return false;
    if (rel[0] == '/' || rel[0] == '\\') return false;
    if (isalpha((unsigned char)rel[0]) && rel[1] == ':') return false;

    const char *p = rel;
    while (*p) {
        while (*p == '/' || *p == '\\') p++;
        if (!*p) break;
        const char *seg = p;
        size_t len = 0;
        while (*p && *p != '/' && *p != '\\') {
            if ((unsigned char)*p < 0x20 || *p == '<' || *p == '>' || *p == '|' ||
                *p == '?' || *p == '*' || *p == '"') {
                return false;
            }
            p++;
            len++;
        }
        if ((len == 1 && seg[0] == '.') ||
            (len == 2 && seg[0] == '.' && seg[1] == '.')) {
            return false;
        }
    }
    return true;
}

bool zl_dir_exists(const char *path) {
    if (!path || !path[0]) return false;
#ifdef _WIN32
    struct _stat64 st;
    return _stat64(path, &st) == 0 && (st.st_mode & _S_IFDIR) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

bool zl_file_exists(const char *path) {
    if (!path || !path[0]) return false;
#ifdef _WIN32
    struct _stat64 st;
    return _stat64(path, &st) == 0 && (st.st_mode & _S_IFREG) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
#endif
}

bool zl_get_file_info(const char *path, uint64_t *out_size, uint64_t *out_mtime) {
    if (!path || !path[0]) return false;
#ifdef _WIN32
    struct _stat64 st;
    if (_stat64(path, &st) != 0 || (st.st_mode & _S_IFREG) == 0) return false;
    if (out_size) *out_size = (uint64_t)st.st_size;
    if (out_mtime) *out_mtime = (uint64_t)st.st_mtime;
    return true;
#else
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    if (out_size) *out_size = (uint64_t)st.st_size;
    if (out_mtime) *out_mtime = (uint64_t)st.st_mtime;
    return true;
#endif
}

static bool resolve_ci_internal(const char *root, const char *rel, bool want_dir, char *out_abs, size_t cap) {
    if (!root || !root[0] || !rel || !rel[0] || !out_abs || cap == 0) return false;
    char cur[ZL_PATH_MAX];
    snprintf(cur, sizeof(cur), "%s", root);
    zl_path_normalize_slashes(cur);
    if (!zl_dir_exists(cur)) return false;

    char rel_buf[ZL_PATH_MAX];
    snprintf(rel_buf, sizeof(rel_buf), "%s", rel);
    for (char *q = rel_buf; *q; ++q) {
        if (*q == '\\') *q = '/';
    }

    char *p = rel_buf;
    while (*p == '/') p++;
    while (*p) {
        char *slash = strchr(p, '/');
        if (slash) *slash = '\0';
        bool is_last = (slash == NULL) || (slash[1] == '\0');
        if (p[0]) {
            char direct[ZL_PATH_MAX];
            zl_path_join(direct, sizeof(direct), cur, p);
            bool direct_ok = is_last ? (want_dir ? zl_dir_exists(direct) : zl_file_exists(direct))
                                     : zl_dir_exists(direct);
            if (direct_ok) {
                snprintf(cur, sizeof(cur), "%s", direct);
            } else {
                bool matched = false;
#ifdef _WIN32
                /* Windows filesystems are case-insensitive; direct lookup already suffices */
                (void)matched;
#else
                DIR *d = opendir(cur);
                if (d) {
                    struct dirent *ent;
                    while ((ent = readdir(d)) != NULL) {
                        if (zl_stricmp(ent->d_name, p) == 0) {
                            char cand[ZL_PATH_MAX];
                            zl_path_join(cand, sizeof(cand), cur, ent->d_name);
                            bool ok = is_last ? (want_dir ? zl_dir_exists(cand) : zl_file_exists(cand))
                                              : zl_dir_exists(cand);
                            if (ok) {
                                snprintf(cur, sizeof(cur), "%s", cand);
                                matched = true;
                                break;
                            }
                        }
                    }
                    closedir(d);
                }
#endif
                if (!matched) return false;
            }
        }
        if (!slash) break;
        p = slash + 1;
        while (*p == '/') p++;
    }
    snprintf(out_abs, cap, "%s", cur);
    return true;
}

bool zl_resolve_ci_file(const char *root, const char *rel, char *out_abs, size_t cap) {
    return resolve_ci_internal(root, rel, false, out_abs, cap);
}

bool zl_resolve_ci_dir(const char *root, const char *rel, char *out_abs, size_t cap) {
    return resolve_ci_internal(root, rel, true, out_abs, cap);
}

bool zl_mkdir_p(const char *dir) {
    if (!dir || !dir[0]) return false;
    char tmp[ZL_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    zl_path_normalize_slashes(tmp);
    if (zl_dir_exists(tmp)) return true;

    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            if (p == tmp + 2 && tmp[1] == ':') continue;
            char c = *p;
            *p = '\0';
#ifdef _WIN32
            _mkdir(tmp);
#else
            mkdir(tmp, 0755);
#endif
            *p = c;
        }
    }
#ifdef _WIN32
    _mkdir(tmp);
#else
    mkdir(tmp, 0755);
#endif
    return zl_dir_exists(tmp);
}

bool zl_remove_file(const char *path) {
    if (!path || !path[0]) return false;
    if (!zl_file_exists(path)) return true;
#ifdef _WIN32
    _chmod(path, _S_IREAD | _S_IWRITE);
    return _unlink(path) == 0;
#else
    return unlink(path) == 0;
#endif
}

bool zl_copy_file(const char *src, const char *dst) {
    if (!src || !dst || !src[0] || !dst[0]) return false;
    char parent[ZL_PATH_MAX];
    zl_path_dirname(dst, parent, sizeof(parent));
    if (parent[0] && !zl_dir_exists(parent)) {
        if (!zl_mkdir_p(parent)) return false;
    }
    zl_remove_file(dst);

    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    uint8_t buf[65536];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

bool zl_hardlink_or_copy(const char *src, const char *dst) {
    if (!src || !dst || !src[0] || !dst[0]) return false;
    char parent[ZL_PATH_MAX];
    zl_path_dirname(dst, parent, sizeof(parent));
    if (parent[0] && !zl_dir_exists(parent)) {
        if (!zl_mkdir_p(parent)) return false;
    }
    zl_remove_file(dst);
#ifndef _WIN32
    if (link(src, dst) == 0) {
        return true;
    }
#endif
    return zl_copy_file(src, dst);
}

bool zl_write_bytes(const char *dst, const void *data, size_t size) {
    if (!dst || !dst[0]) return false;
    char parent[ZL_PATH_MAX];
    zl_path_dirname(dst, parent, sizeof(parent));
    if (parent[0] && !zl_dir_exists(parent)) {
        if (!zl_mkdir_p(parent)) return false;
    }
    FILE *f = fopen(dst, "wb");
    if (!f) return false;
    bool ok = true;
    if (size > 0 && fwrite(data, 1, size, f) != size) ok = false;
    if (fclose(f) != 0) ok = false;
    return ok;
}

bool zl_read_file_alloc(const char *src, uint8_t **out_buf, size_t *out_size, size_t max_bytes) {
    if (!src || !out_buf || !out_size) return false;
    *out_buf = NULL;
    *out_size = 0;
    uint64_t fsz = 0;
    if (!zl_get_file_info(src, &fsz, NULL)) return false;
    if (max_bytes > 0 && fsz > max_bytes) return false;
    FILE *f = fopen(src, "rb");
    if (!f) return false;
    size_t cap = (size_t)fsz;
    uint8_t *buf = (uint8_t *)malloc(cap ? cap : 1);
    if (!buf) {
        fclose(f);
        return false;
    }
    size_t got = (cap > 0) ? fread(buf, 1, cap, f) : 0;
    fclose(f);
    if (got != cap) {
        free(buf);
        return false;
    }
    *out_buf = buf;
    *out_size = got;
    return true;
}

typedef struct {
    const char *src_root;
    const char *dst_root;
    bool        use_hardlink;
    bool        ok;
} ZlCopyTreeCtx;

static int copy_tree_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlCopyTreeCtx *c = (ZlCopyTreeCtx *)ctx;
    char src[ZL_PATH_MAX], dst[ZL_PATH_MAX];
    zl_path_join(src, sizeof(src), c->src_root, ent->rel_path);
    zl_path_join(dst, sizeof(dst), c->dst_root, ent->rel_path);
    if (ent->is_dir) {
        if (!zl_mkdir_p(dst)) {
            c->ok = false;
            return -1;
        }
        return 0;
    }
    bool copied = c->use_hardlink ? zl_hardlink_or_copy(src, dst) : zl_copy_file(src, dst);
    if (!copied) {
        c->ok = false;
        return -1;
    }
    return 0;
}

bool zl_copy_tree(const char *src_dir, const char *dst_dir, bool use_hardlink) {
    if (!zl_dir_exists(src_dir)) return false;
    if (!zl_mkdir_p(dst_dir)) return false;
    ZlCopyTreeCtx ctx = { src_dir, dst_dir, use_hardlink, true };
    if (zl_walk_dir(src_dir, copy_tree_cb, &ctx) != 0) return false;
    return ctx.ok;
}

bool zl_rm_tree(const char *path) {
    if (!path || !path[0]) return false;
    if (zl_file_exists(path)) return zl_remove_file(path);
    if (!zl_dir_exists(path)) return true;

#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), path, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), path, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                zl_rm_tree(sub);
            } else {
                _chmod(sub, _S_IREAD | _S_IWRITE);
                _unlink(sub);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    _chmod(path, _S_IREAD | _S_IWRITE);
    return _rmdir(path) == 0;
#else
    DIR *d = opendir(path);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), path, ent->d_name);
            struct stat st;
            if (lstat(sub, &st) == 0 && S_ISDIR(st.st_mode)) {
                zl_rm_tree(sub);
            } else {
                unlink(sub);
            }
        }
        closedir(d);
    }
    return rmdir(path) == 0;
#endif
}

bool zl_rename_path(const char *old_path, const char *new_path) {
    if (!old_path || !old_path[0] || !new_path || !new_path[0]) return false;
#ifdef _WIN32
    wchar_t wold[ZL_PATH_MAX];
    wchar_t wnew[ZL_PATH_MAX];
    if (MultiByteToWideChar(CP_UTF8, 0, old_path, -1, wold, ZL_PATH_MAX) <= 0) return false;
    if (MultiByteToWideChar(CP_UTF8, 0, new_path, -1, wnew, ZL_PATH_MAX) <= 0) return false;
    return MoveFileW(wold, wnew) != 0;
#else
    return rename(old_path, new_path) == 0;
#endif
}

static int walk_rec(const char *root_dir, const char *rel_prefix, zl_walk_cb cb, void *ctx) {
    char cur_dir[ZL_PATH_MAX];
    if (rel_prefix[0]) {
        zl_path_join(cur_dir, sizeof(cur_dir), root_dir, rel_prefix);
    } else {
        snprintf(cur_dir, sizeof(cur_dir), "%s", root_dir);
    }

#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), cur_dir, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        ZlWalkEntry ent;
        memset(&ent, 0, sizeof(ent));
        if (rel_prefix[0]) {
            snprintf(ent.rel_path, sizeof(ent.rel_path), "%s/%s", rel_prefix, fd.cFileName);
        } else {
            snprintf(ent.rel_path, sizeof(ent.rel_path), "%s", fd.cFileName);
        }
        ent.is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        ent.size = ((uint64_t)fd.nFileSizeHigh << 32) | (uint64_t)fd.nFileSizeLow;
        ent.mtime = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) |
                    (uint64_t)fd.ftLastWriteTime.dwLowDateTime;
        int rc = cb(&ent, ctx);
        if (rc != 0) {
            FindClose(h);
            return rc;
        }
        if (ent.is_dir) {
            rc = walk_rec(root_dir, ent.rel_path, cb, ctx);
            if (rc != 0) {
                FindClose(h);
                return rc;
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 0;
#else
    DIR *d = opendir(cur_dir);
    if (!d) return -1;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char full[ZL_PATH_MAX];
        zl_path_join(full, sizeof(full), cur_dir, de->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        ZlWalkEntry ent;
        memset(&ent, 0, sizeof(ent));
        if (rel_prefix[0]) {
            snprintf(ent.rel_path, sizeof(ent.rel_path), "%s/%s", rel_prefix, de->d_name);
        } else {
            snprintf(ent.rel_path, sizeof(ent.rel_path), "%s", de->d_name);
        }
        ent.is_dir = S_ISDIR(st.st_mode);
        ent.size = (uint64_t)st.st_size;
        ent.mtime = (uint64_t)st.st_mtime;
        int rc = cb(&ent, ctx);
        if (rc != 0) {
            closedir(d);
            return rc;
        }
        if (ent.is_dir) {
            rc = walk_rec(root_dir, ent.rel_path, cb, ctx);
            if (rc != 0) {
                closedir(d);
                return rc;
            }
        }
    }
    closedir(d);
    return 0;
#endif
}

int zl_walk_dir(const char *root_dir, zl_walk_cb cb, void *ctx) {
    if (!root_dir || !cb || !zl_dir_exists(root_dir)) return -1;
    return walk_rec(root_dir, "", cb, ctx);
}

bool zl_files_equal(const char *path_a, const char *path_b) {
    if (!path_a || !path_b) return false;
    uint64_t sa = 0, sb = 0;
    if (!zl_get_file_info(path_a, &sa, NULL) || !zl_get_file_info(path_b, &sb, NULL)) return false;
    if (sa != sb) return false;
    if (sa == 0) return true;

    FILE *fa = fopen(path_a, "rb");
    FILE *fb = fopen(path_b, "rb");
    if (!fa || !fb) {
        if (fa) fclose(fa);
        if (fb) fclose(fb);
        return false;
    }

    uint8_t ba[16384], bb[16384];
    bool eq = true;
    for (;;) {
        size_t na = fread(ba, 1, sizeof(ba), fa);
        size_t nb = fread(bb, 1, sizeof(bb), fb);
        if (na != nb || (na > 0 && memcmp(ba, bb, na) != 0)) {
            eq = false;
            break;
        }
        if (na == 0) {
            if (ferror(fa) || ferror(fb)) eq = false;
            break;
        }
    }
    fclose(fa);
    fclose(fb);
    return eq;
}

void zl_sanitize_slot_name(const char *in, char *out, size_t cap) {
    if (!out || cap == 0) return;
    if (!in || !in[0]) {
        snprintf(out, cap, "default");
        return;
    }
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < cap; ++i) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '.') {
            out[j++] = (char)c;
        } else {
            out[j++] = '_';
        }
    }
    while (j > 0 && (out[j - 1] == ' ' || out[j - 1] == '.')) j--;
    out[j] = '\0';
    if (!out[0] || !zl_path_is_safe_rel(out)) {
        snprintf(out, cap, "custom");
    }
}
