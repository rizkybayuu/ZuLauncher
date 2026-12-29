#define _POSIX_C_SOURCE 200809L
#include "zl_mod_installer.h"
#include "zl_archive.h"
#include "zl_mo3_compress.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zip.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif

static bool is_known_domain(const char *name) {
    static const char *const kDoms[] = {
        "levels", "images", "imagescustomres", "fonts", "sounds", "music", "properties", "modules"
    };
    for (size_t i = 0; i < sizeof(kDoms) / sizeof(kDoms[0]); ++i) {
        if (zl_stricmp(name, kDoms[i]) == 0) return true;
    }
    return false;
}

static bool has_ci_ext(const char *name, const char *ext) {
    size_t nl = strlen(name), el = strlen(ext);
    return nl >= el && zl_stricmp(name + nl - el, ext) == 0;
}

typedef struct {
    bool has_mod_domain;
    bool has_patch_signals;
    int  file_count;
} ZlScanSig;

static int scan_folder_sig_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlScanSig *s = (ZlScanSig *)ctx;
    if (!ent->is_dir) s->file_count++;
    const char *slash = strchr(ent->rel_path, '/');
    if (slash) {
        char top[128];
        size_t tl = (size_t)(slash - ent->rel_path);
        if (tl < sizeof(top)) {
            memcpy(top, ent->rel_path, tl);
            top[tl] = '\0';
            if (zl_stricmp(top, "modules") == 0 && !ent->is_dir && has_ci_ext(ent->rel_path, ".dll")) {
                s->has_patch_signals = true;
            }
            if (zl_stricmp(top, "imagescustomres") == 0) {
                s->has_patch_signals = true;
            }
            if (is_known_domain(top)) s->has_mod_domain = true;
        }
    } else if (ent->is_dir && is_known_domain(ent->rel_path)) {
        if (zl_stricmp(ent->rel_path, "modules") == 0 || zl_stricmp(ent->rel_path, "imagescustomres") == 0) {
            s->has_patch_signals = true;
        }
        s->has_mod_domain = true;
    }
    return 0;
}

static bool check_folder_validity(const char *dir, ZlModCandidate *out_c) {
    if (!zl_dir_exists(dir)) return false;
    memset(out_c, 0, sizeof(*out_c));
    snprintf(out_c->resolved_path, sizeof(out_c->resolved_path), "%s", dir);
    snprintf(out_c->display_name, sizeof(out_c->display_name), "%s", zl_path_basename(dir));

    /* Check top-level Zuma domain directories or patched EXE */
    bool has_domain = false;
    bool has_patch = false;
    static const char *const kDoms[] = {
        "levels", "images", "fonts", "sounds", "music", "properties", "modules", "imagescustomres"
    };
    char tmp[ZL_PATH_MAX];
    for (size_t i = 0; i < sizeof(kDoms) / sizeof(kDoms[0]); ++i) {
        if (zl_resolve_ci_dir(dir, kDoms[i], tmp, sizeof(tmp))) {
            has_domain = true;
            if (zl_stricmp(kDoms[i], "modules") == 0 || zl_stricmp(kDoms[i], "imagescustomres") == 0) {
                has_patch = true;
            }
        }
    }

    static const char *const kExes[] = { "Zuma.exe", "popcapgame1.exe", "Zuma Deluxe.exe" };
    for (size_t i = 0; i < sizeof(kExes) / sizeof(kExes[0]); ++i) {
        if (zl_resolve_ci_file(dir, kExes[i], tmp, sizeof(tmp))) {
            bool is_p = false, is_s = false, is_u = false;
            int lnk = 0;
            if (zl_pe_inspect_exe(tmp, &is_p, &is_s, &is_u, &lnk) && is_p) {
                has_domain = true;
                has_patch = true;
                break;
            }
        }
    }

    if (!has_domain) return false;
    ZlScanSig sig = { 0 };
    zl_walk_dir(dir, scan_folder_sig_cb, &sig);
    out_c->file_count = sig.file_count;
    out_c->detected_kind = (has_patch || sig.has_patch_signals) ? ZL_PKG_PATCH : ZL_PKG_MOD;
    return sig.file_count > 0;
}

static bool check_zip_prefix_validity(const ZlZipArchive *z, const char *prefix, ZlModCandidate *out_c) {
    size_t plen = prefix ? strlen(prefix) : 0;
    bool has_domain = false;
    bool has_patch = false;
    int files = 0;

    for (size_t i = 0; i < z->count; ++i) {
        const char *rel = z->entries[i].name;
        if (plen > 0) {
            if (strncmp(rel, prefix, plen) != 0) continue;
            rel += plen;
        }
        while (*rel == '/') rel++;
        if (!rel[0]) continue;
        if (!zl_path_is_safe_rel(rel)) return false;
        if (!z->entries[i].is_dir) files++;

        const char *sl = strchr(rel, '/');
        if (sl) {
            char top[128];
            size_t tl = (size_t)(sl - rel);
            if (tl < sizeof(top)) {
                memcpy(top, rel, tl);
                top[tl] = '\0';
                if (is_known_domain(top)) has_domain = true;
                if (zl_stricmp(top, "modules") == 0 || zl_stricmp(top, "imagescustomres") == 0) has_patch = true;
            }
        } else if (zl_stricmp(rel, "Zuma.exe") == 0 || zl_stricmp(rel, "popcapgame1.exe") == 0) {
            has_domain = true;
            has_patch = true;
        }
    }

    if (!has_domain || files <= 0) return false;
    memset(out_c, 0, sizeof(*out_c));
    out_c->is_zip = true;
    snprintf(out_c->resolved_path, sizeof(out_c->resolved_path), "%s", prefix ? prefix : "");
    if (prefix && prefix[0]) {
        snprintf(out_c->display_name, sizeof(out_c->display_name), "%s", prefix);
        size_t dl = strlen(out_c->display_name);
        while (dl > 0 && out_c->display_name[dl - 1] == '/') out_c->display_name[--dl] = '\0';
    } else {
        snprintf(out_c->display_name, sizeof(out_c->display_name), "ZIP Root");
    }
    out_c->detected_kind = has_patch ? ZL_PKG_PATCH : ZL_PKG_MOD;
    out_c->file_count = files;
    return true;
}

static void derive_clean_name(const char *src_path, char *out, size_t cap) {
    const char *base = zl_path_basename(src_path);
    char raw[128];
    zl_archive_strip_ext(base, raw, sizeof(raw));
    zl_sanitize_slot_name(raw, out, cap);
}

static void make_temp_extract_dir(const char *source_path, char *out, size_t cap) {
    static unsigned s_seq = 0;
    unsigned id = ++s_seq;
#ifdef _WIN32
    char tdir[ZL_PATH_MAX] = {0};
    DWORD n = GetTempPathA((DWORD)sizeof(tdir), tdir);
    if (n == 0 || n >= sizeof(tdir)) snprintf(tdir, sizeof(tdir), ".");
    snprintf(out, cap, "%szl_mod_%lu_%u", tdir, (unsigned long)GetCurrentProcessId(), id);
#elif defined(__ANDROID__)
    char parent[ZL_PATH_MAX];
    zl_path_dirname(source_path, parent, sizeof(parent));
    const char *base = (parent[0] && zl_dir_exists(parent)) ? parent : ".";
    snprintf(out, cap, "%s/.zl_mod_tmp_%u_%u", base, (unsigned)getpid(), id);
#else
    (void)source_path;
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !tmp[0]) tmp = "/tmp";
    snprintf(out, cap, "%s/zl_mod_%u_%u", tmp, (unsigned)getpid(), id);
#endif
    zl_path_normalize_slashes(out);
}

static void probe_immediate_subdirs(const char *dir, ZlModProbeResult *out) {
#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), dir, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (fd.cFileName[0] == '.') continue;
            if (out->cand_count >= ZL_MAX_PKG_CANDS) break;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), dir, fd.cFileName);
            ZlModCandidate c;
            if (check_folder_validity(sub, &c)) {
                out->cands[out->cand_count++] = c;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && out->cand_count < ZL_MAX_PKG_CANDS) {
            if (de->d_name[0] == '.') continue;
            char sub[ZL_PATH_MAX];
            zl_path_join(sub, sizeof(sub), dir, de->d_name);
            ZlModCandidate c;
            if (check_folder_validity(sub, &c)) {
                out->cands[out->cand_count++] = c;
            }
        }
        closedir(d);
    }
#endif
}

void zl_probe_cleanup(ZlModProbeResult *probe) {
    if (!probe) return;
    if (probe->temp_extract_dir[0]) {
        zl_rm_tree(probe->temp_extract_dir);
        probe->temp_extract_dir[0] = '\0';
    }
}

bool zl_probe_mod_source(const char *source_path, ZlModProbeResult *out) {
    if (!out || !source_path || !source_path[0]) return false;
    memset(out, 0, sizeof(*out));
    snprintf(out->source_path, sizeof(out->source_path), "%s", source_path);
    zl_path_normalize_slashes(out->source_path);
    derive_clean_name(out->source_path, out->suggested_name, sizeof(out->suggested_name));

    if (zl_file_exists(out->source_path) && zl_archive_is_zip(out->source_path)) {
        out->is_zip = true;
        ZlZipArchive z;
        if (!zl_zip_open(out->source_path, &z)) {
            out->outcome = ZL_PROBE_INVALID;
            snprintf(out->error_msg, sizeof(out->error_msg), "Failed to open ZIP archive.");
            return false;
        }
        /* Reject any zip containing unsafe paths anywhere */
        for (size_t i = 0; i < z.count; ++i) {
            char tmp[512];
            snprintf(tmp, sizeof(tmp), "%s", z.entries[i].name);
            size_t tl = strlen(tmp);
            while (tl > 0 && tmp[tl - 1] == '/') tmp[--tl] = '\0';
            if (tmp[0] && !zl_path_is_safe_rel(tmp)) {
                zl_zip_close(&z);
                out->outcome = ZL_PROBE_INVALID;
                snprintf(out->error_msg, sizeof(out->error_msg), "Unsafe relative path inside ZIP.");
                return false;
            }
        }

        if (check_zip_prefix_validity(&z, "", &out->direct)) {
            out->outcome = ZL_PROBE_DIRECT_VALID;
            zl_zip_close(&z);
            return true;
        }

        /* Probe 1 level down inside ZIP top-level folders */
        char seen_tops[32][130];
        int seen_n = 0;
        for (size_t i = 0; i < z.count && out->cand_count < ZL_MAX_PKG_CANDS; ++i) {
            const char *sl = strchr(z.entries[i].name, '/');
            if (!sl) continue;
            size_t tl = (size_t)(sl - z.entries[i].name);
            if (tl == 0 || tl >= 127) continue;
            char top[130];
            memcpy(top, z.entries[i].name, tl);
            top[tl] = '/';
            top[tl + 1] = '\0';
            bool dup = false;
            for (int k = 0; k < seen_n; ++k) {
                if (strcmp(seen_tops[k], top) == 0) { dup = true; break; }
            }
            if (dup) continue;
            if (seen_n < 32) snprintf(seen_tops[seen_n++], sizeof(seen_tops[0]), "%s", top);

            ZlModCandidate c;
            if (check_zip_prefix_validity(&z, top, &c)) {
                out->cands[out->cand_count++] = c;
            }
        }
        zl_zip_close(&z);
        out->outcome = (out->cand_count > 0) ? ZL_PROBE_NEEDS_CONFIRM : ZL_PROBE_INVALID;
        if (out->outcome == ZL_PROBE_INVALID) {
            snprintf(out->error_msg, sizeof(out->error_msg), "No valid Zuma mod or patch files found inside ZIP.");
        }
        return out->outcome != ZL_PROBE_INVALID;
    }

    if (zl_file_exists(out->source_path) && zl_archive_is_supported(out->source_path)) {
        make_temp_extract_dir(out->source_path, out->temp_extract_dir, sizeof(out->temp_extract_dir));
        if (!zl_archive_extract_to_dir(out->source_path, out->temp_extract_dir,
                                       out->error_msg, sizeof(out->error_msg))) {
            zl_probe_cleanup(out);
            out->outcome = ZL_PROBE_INVALID;
            return false;
        }
        if (check_folder_validity(out->temp_extract_dir, &out->direct)) {
            out->outcome = ZL_PROBE_DIRECT_VALID;
            return true;
        }
        probe_immediate_subdirs(out->temp_extract_dir, out);
        out->outcome = (out->cand_count > 0) ? ZL_PROBE_NEEDS_CONFIRM : ZL_PROBE_INVALID;
        if (out->outcome == ZL_PROBE_INVALID) {
            snprintf(out->error_msg, sizeof(out->error_msg), "No valid Zuma mod or patch files found inside archive.");
            zl_probe_cleanup(out);
        }
        return out->outcome != ZL_PROBE_INVALID;
    }

    if (!zl_dir_exists(out->source_path)) {
        out->outcome = ZL_PROBE_INVALID;
        snprintf(out->error_msg, sizeof(out->error_msg), "Unsupported source format or folder does not exist.");
        return false;
    }

    if (check_folder_validity(out->source_path, &out->direct)) {
        out->outcome = ZL_PROBE_DIRECT_VALID;
        return true;
    }

    /* Probe 1 level UP (parent) and 1 level DOWN (immediate child dirs) */
    char parent[ZL_PATH_MAX];
    zl_path_dirname(out->source_path, parent, sizeof(parent));
    if (parent[0] && strcmp(parent, out->source_path) != 0) {
        ZlModCandidate c;
        if (check_folder_validity(parent, &c)) {
            c.is_parent = true;
            out->cands[out->cand_count++] = c;
        }
    }

    probe_immediate_subdirs(out->source_path, out);

    out->outcome = (out->cand_count > 0) ? ZL_PROBE_NEEDS_CONFIRM : ZL_PROBE_INVALID;
    if (out->outcome == ZL_PROBE_INVALID) {
        snprintf(out->error_msg, sizeof(out->error_msg), "No valid Zuma mod or patch files found in folder.");
    }
    return out->outcome != ZL_PROBE_INVALID;
}

bool zl_install_mod_candidate(
    const char *game_root,
    const ZlModProbeResult *probe,
    const ZlModCandidate *chosen,
    ZlPackageKind kind,
    const char *custom_name,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !probe || !chosen) return false;
    char clean_name[128];
    const char *raw_name = (custom_name && custom_name[0]) ? custom_name :
                           (chosen->is_zip && chosen->resolved_path[0] ? chosen->display_name : probe->suggested_name);
    zl_sanitize_slot_name(raw_name, clean_name, sizeof(clean_name));

    char bucket[ZL_PATH_MAX], dst_dir[ZL_PATH_MAX];
    zl_path_join(bucket, sizeof(bucket), game_root, (kind == ZL_PKG_PATCH) ? ZL_PATCH_REL : ZL_MODS_REL);
    zl_path_join(dst_dir, sizeof(dst_dir), bucket, clean_name);

    zl_rm_tree(dst_dir);
    if (!zl_mkdir_p(dst_dir)) return false;

    bool ok = false;
    if (chosen->is_zip) {
        ZlZipArchive z;
        if (zl_zip_open(probe->source_path, &z)) {
            ok = zl_zip_extract_all(&z, dst_dir, chosen->resolved_path[0] ? chosen->resolved_path : NULL, true);
            zl_zip_close(&z);
        }
    } else {
        ok = zl_copy_tree(chosen->resolved_path, dst_dir, false);
    }

    if (logger) {
        char msg[512];
        if (ok) {
            snprintf(msg, sizeof(msg), "[INSTALL] Installed %s '%s' (%d files) into %s.",
                     (kind == ZL_PKG_PATCH) ? "Patch" : "Mod",
                     clean_name, chosen->file_count,
                     (kind == ZL_PKG_PATCH) ? ZL_PATCH_REL : ZL_MODS_REL);
        } else {
            snprintf(msg, sizeof(msg), "[ERROR] Failed installing %s '%s'.",
                     (kind == ZL_PKG_PATCH) ? "Patch" : "Mod",
                     clean_name);
        }
        logger(msg, log_ctx);
    }
    if (ok && kind == ZL_PKG_MOD) {
        char mo3_p[ZL_PATH_MAX];
        if (zl_resolve_ci_file(dst_dir, "music/zuma.mo3", mo3_p, sizeof(mo3_p))) {
            uint64_t fsz = 0, fmtime = 0;
            if (zl_get_file_info(mo3_p, &fsz, &fmtime) && fsz > 2u * 1024u * 1024u) {
                ZlMo3CompressStats cs;
                zl_mo3_compress_file_in_place(mo3_p, &cs, logger, log_ctx);
            }
        }
    }
    return ok;
}
