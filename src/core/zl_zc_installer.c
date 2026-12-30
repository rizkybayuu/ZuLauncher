#define _POSIX_C_SOURCE 200809L
#include "zl_zc_installer.h"
#include "zl_archive.h"
#include "zl_migrator.h"
#include "zl_updater.h"
#include "zl_validator.h"
#include "zl_version.h"
#include "zl_zip.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static uint16_t zc_rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t zc_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t hl = strlen(hay), nl = strlen(needle);
    if (nl > hl) return false;
    for (size_t i = 0; i + nl <= hl; ++i) {
        size_t j = 0;
        while (j < nl && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nl) return true;
    }
    return false;
}

static bool ci_ends_with(const char *s, const char *ext) {
    if (!s || !ext) return false;
    size_t sl = strlen(s), el = strlen(ext);
    return sl >= el && zl_stricmp(s + sl - el, ext) == 0;
}

static bool ci_starts_with(const char *s, const char *p) {
    if (!s || !p) return false;
    size_t pl = strlen(p);
    if (strlen(s) < pl) return false;
    for (size_t i = 0; i < pl; ++i) {
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)p[i])) return false;
    }
    return true;
}

static const char *extract_json_str_after(const char *p, const char *key, char *out, size_t cap, const char **out_next) {
    const char *k = strstr(p, key);
    if (!k) return NULL;
    const char *q = k + strlen(key);
    while (*q && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n' || *q == ':')) q++;
    if (*q != '"') return NULL;
    q++;
    size_t j = 0;
    while (*q && *q != '"') {
        if (*q == '\\' && q[1]) q++;
        if (j + 1 < cap) out[j++] = *q;
        q++;
    }
    out[j] = '\0';
    if (out_next) *out_next = (*q == '"') ? q + 1 : q;
    return out;
}

bool zl_pick_release_asset_url(
    const char *release_json,
    bool want_lite,
    bool prefer_windows_zip,
    char *out_url,
    size_t out_cap,
    char *out_tag,
    size_t tag_cap
) {
    if (!release_json || !out_url || out_cap == 0) return false;
    out_url[0] = '\0';
    if (out_tag && tag_cap > 0) {
        out_tag[0] = '\0';
        extract_json_str_after(release_json, "\"tag_name\"", out_tag, tag_cap, NULL);
    }

    int best_score = -1;
    char best_url[1024] = { 0 };
    const char *keys[] = { "\"browser_download_url\"", "\"direct_asset_url\"", "\"url\"" };

    for (size_t ki = 0; ki < sizeof(keys) / sizeof(keys[0]); ++ki) {
        const char *cur = release_json;
        char url[1024];
        const char *next = NULL;
        while (extract_json_str_after(cur, keys[ki], url, sizeof(url), &next) != NULL) {
            cur = next;
            if (strncmp(url, "http", 4) != 0) continue;
            const char *slash = strrchr(url, '/');
            const char *fname = slash ? (slash + 1) : url;
            if (ci_ends_with(fname, ".asc") || ci_contains(fname, "SHA256SUMS") || ci_contains(fname, "KEYS")) {
                continue;
            }
            if (!ci_ends_with(fname, ".zip") && !ci_ends_with(fname, ".tar.gz") && !ci_ends_with(fname, ".ipa")) {
                continue;
            }
            int score = 0;
            bool is_lite_name = ci_contains(fname, "-lite");
            if (want_lite && !is_lite_name) continue;
            if (!want_lite && is_lite_name) continue;

            if (prefer_windows_zip && ci_contains(fname, "windows") && ci_ends_with(fname, ".zip")) {
                score += 130;
#ifdef _WIN32
            } else if (ci_contains(fname, "windows") && ci_ends_with(fname, ".zip")) {
                score += 130;
#elif defined(__ANDROID__)
            } else if (ci_contains(fname, "android") && ci_ends_with(fname, ".zip")) {
                score += 130;
#elif defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS
            } else if (ci_ends_with(fname, ".ipa") || (ci_contains(fname, "ios") && ci_ends_with(fname, ".zip"))) {
                score += 130;
#elif defined(__APPLE__)
            } else if (ci_contains(fname, "macos") && (ci_ends_with(fname, ".tar.gz") || ci_ends_with(fname, ".zip"))) {
                score += 130;
#else
            } else if (ci_contains(fname, "linux") && ci_ends_with(fname, ".tar.gz")) {
                score += 130;
#endif
            } else if (ci_contains(fname, "android") && ci_ends_with(fname, ".zip")) {
                score += 90;
            } else if (ci_contains(fname, "windows") && ci_ends_with(fname, ".zip")) {
                score += 80;
            } else if (ci_contains(fname, "linux") && ci_ends_with(fname, ".tar.gz")) {
                score += 70;
            } else if (ci_contains(fname, "macos") && ci_ends_with(fname, ".tar.gz")) {
                score += 65;
            } else if (ci_ends_with(fname, ".ipa")) {
                score += 60;
            }
            if (ki == 2) score -= 5;
            if (score > best_score) {
                best_score = score;
                snprintf(best_url, sizeof(best_url), "%s", url);
            }
        }
    }

    if (best_score <= 0 || !best_url[0]) return false;
    snprintf(out_url, out_cap, "%s", best_url);
    return true;
}

static bool extract_tag_from_github_web(const char *html, char *out_tag, size_t cap) {
    if (!html || !out_tag || cap == 0) return false;
    out_tag[0] = '\0';
    const char *p = strstr(html, "/releases/tag/");
    if (!p) return false;
    p += 14;
    size_t i = 0;
    while (p[i] && p[i] != '"' && p[i] != '?' && p[i] != '#' && p[i] != '/' && p[i] != '<' && i + 1 < cap) {
        out_tag[i] = p[i];
        i++;
    }
    out_tag[i] = '\0';
    return i > 1 && out_tag[0] == 'v';
}

/* ---------- Pure-C PE .rsrc RT_RCDATA & ZCZL Decompressor ---------- */

static const char *rcdata_id_to_relpath(uint16_t id) {
    switch (id) {
        case 2001: return "modules/zumadllchecker.dll";
        case 2004: return "modules/zumaextracurve.dll";
        case 2005: return "modules/zumaextracolor.dll";
        case 2006: return "modules/zumacustommap.dll";
        case 2007: return "modules/zumacplxcredit.dll";
        case 2008: return "modules/zumatestingkit.dll";
        case 2009: return "modules/zumadisplay.dll";
        case 2010: return "modules/zumareshandler.dll";
        case 2011: return "modules/zumapriority.dll";
        case 2012: return "modules/zumapathattr.dll";
        case 2014: return "modules/zumablends.dll";
        case 2016: return "modules/zumaextraoption.dll";
        case 2017: return "modules/zumacolorblind.dll";
        case 2018: return "modules/zumaerrorreport.dll";
        case 2019: return "modules/zumaextraskin.dll";
        case 2020: return "modules/zumacustompath.dll";
        case 2021: return "modules/zumacolorramp.dll";
        case 2022: return "modules/zumaachievement.dll";
        case 2023: return "modules/zumaextraadv.dll";
        case 2024: return "modules/zumapopup.dll";

        case 2100: return "patch-only/properties/layout.xml";
        case 2101: return "patch-only/properties/overlay.xml";
        case 2102: return "patch-only/properties/transitions.xml";

        case 2201: return "patch-only/images/baBallBlack.gif";
        case 2202: return "patch-only/images/baBallCream.gif";
        case 2203: return "patch-only/images/baBallCyan.gif";
        case 2204: return "patch-only/images/baBallNavy.gif";
        case 2205: return "patch-only/images/baBallOrange.gif";
        case 2215: return "patch-only/images/baBallBrown.gif";
        case 2216: return "patch-only/images/_baSymbol.jpg";
        case 2217: return "patch-only/images/_baDotSymbol.jpg";
        case 2218: return "patch-only/images/zumacompleluxelogo.png";
        case 2220: return "patch-only/images/ach_card_trophies_6x1_sheet.jpg";
        case 2221: return "patch-only/images/_ach_card_trophies_6x1_sheet.jpg";
        case 2222: return "patch-only/images/ach_reward_icons_40.jpg";
        case 2223: return "patch-only/images/_ach_reward_icons_40.jpg";
        case 2224: return "patch-only/images/ach_reward_icons_locked_40.jpg";
        case 2225: return "patch-only/images/_ach_reward_icons_locked_40.jpg";
        case 2226: return "patch-only/images/ach_frog_emerald.jpg";
        case 2227: return "patch-only/images/_ach_frog_emerald.jpg";
        case 2228: return "patch-only/images/ach_frog_emerald_top.jpg";
        case 2229: return "patch-only/images/_ach_frog_emerald_top.jpg";
        case 2230: return "patch-only/images/ach_frog_emerald_tongue.jpg";
        case 2231: return "patch-only/images/_ach_frog_emerald_tongue.jpg";
        case 2232: return "patch-only/images/ach_frog_emerald_eyeblink.jpg";
        case 2233: return "patch-only/images/_ach_frog_emerald_eyeblink.jpg";
        case 2234: return "patch-only/images/ach_frog_obsidian.jpg";
        case 2235: return "patch-only/images/_ach_frog_obsidian.jpg";
        case 2236: return "patch-only/images/ach_frog_obsidian_top.jpg";
        case 2237: return "patch-only/images/_ach_frog_obsidian_top.jpg";
        case 2238: return "patch-only/images/ach_frog_obsidian_tongue.jpg";
        case 2239: return "patch-only/images/_ach_frog_obsidian_tongue.jpg";
        case 2240: return "patch-only/images/ach_frog_obsidian_eyeblink.jpg";
        case 2241: return "patch-only/images/_ach_frog_obsidian_eyeblink.jpg";
        case 2242: return "patch-only/images/ach_frog_sungod.jpg";
        case 2243: return "patch-only/images/_ach_frog_sungod.jpg";
        case 2244: return "patch-only/images/ach_frog_sungod_top.jpg";
        case 2245: return "patch-only/images/_ach_frog_sungod_top.jpg";
        case 2246: return "patch-only/images/ach_frog_sungod_tongue.jpg";
        case 2247: return "patch-only/images/_ach_frog_sungod_tongue.jpg";
        case 2248: return "patch-only/images/ach_frog_sungod_eyeblink.jpg";
        case 2249: return "patch-only/images/_ach_frog_sungod_eyeblink.jpg";
        case 2250: return "patch-only/images/ach_frog_cosmic.jpg";
        case 2251: return "patch-only/images/_ach_frog_cosmic.jpg";
        case 2252: return "patch-only/images/ach_frog_cosmic_top.jpg";
        case 2253: return "patch-only/images/_ach_frog_cosmic_top.jpg";
        case 2254: return "patch-only/images/ach_frog_cosmic_tongue.jpg";
        case 2255: return "patch-only/images/_ach_frog_cosmic_tongue.jpg";
        case 2256: return "patch-only/images/ach_frog_cosmic_eyeblink.jpg";
        case 2257: return "patch-only/images/_ach_frog_cosmic_eyeblink.jpg";
        case 2258: return "patch-only/images/ach_frog_prismatic.jpg";
        case 2259: return "patch-only/images/_ach_frog_prismatic.jpg";
        case 2260: return "patch-only/images/ach_frog_prismatic_top.jpg";
        case 2261: return "patch-only/images/_ach_frog_prismatic_top.jpg";
        case 2262: return "patch-only/images/ach_frog_prismatic_tongue.jpg";
        case 2263: return "patch-only/images/_ach_frog_prismatic_tongue.jpg";
        case 2264: return "patch-only/images/ach_frog_prismatic_eyeblink.jpg";
        case 2265: return "patch-only/images/_ach_frog_prismatic_eyeblink.jpg";
        default:   return NULL;
    }
}

typedef struct {
    uint32_t va;
    uint32_t vsize;
    uint32_t raw_off;
    uint32_t raw_sz;
} PeSecSpan;

static bool pe_rva_to_off(const PeSecSpan *secs, int nsec, uint32_t rva, uint32_t *out_off) {
    for (int i = 0; i < nsec; ++i) {
        uint32_t span = secs[i].vsize > secs[i].raw_sz ? secs[i].vsize : secs[i].raw_sz;
        if (rva >= secs[i].va && rva < secs[i].va + span) {
            uint32_t delta = rva - secs[i].va;
            if (delta < secs[i].raw_sz) {
                *out_off = secs[i].raw_off + delta;
                return true;
            }
        }
    }
    return false;
}

static bool extract_pe_rcdata_assets(const char *exe_path, const char *assets_dst, zl_log_fn logger, void *log_ctx) {
    FILE *fp = fopen(exe_path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long fsz_l = ftell(fp);
    if (fsz_l < 0x100) { fclose(fp); return false; }
    uint64_t file_sz = (uint64_t)fsz_l;
    rewind(fp);

    size_t hdr_read = (file_sz < 65536u) ? (size_t)file_sz : 65536u;
    uint8_t *hdr = (uint8_t *)malloc(hdr_read);
    if (!hdr || fread(hdr, 1, hdr_read, fp) != hdr_read) {
        free(hdr); fclose(fp); return false;
    }
    if (hdr[0] != 'M' || hdr[1] != 'Z') { free(hdr); fclose(fp); return false; }

    uint32_t pe_off = zc_rd32(hdr + 0x3C);
    if ((uint64_t)pe_off + 24u > hdr_read || memcmp(hdr + pe_off, "PE\0\0", 4) != 0) {
        free(hdr); fclose(fp); return false;
    }

    uint16_t nsec = zc_rd16(hdr + pe_off + 6);
    uint16_t opt_sz = zc_rd16(hdr + pe_off + 20);
    size_t opt_off = pe_off + 24u;
    if (opt_off + opt_sz > hdr_read || opt_sz < 120u) {
        free(hdr); fclose(fp); return false;
    }

    uint16_t magic = zc_rd16(hdr + opt_off);
    size_t dd_off = (magic == 0x020Bu) ? (opt_off + 112u) : (opt_off + 96u);
    if (dd_off + 3u * 8u > opt_off + opt_sz) { free(hdr); fclose(fp); return false; }

    uint32_t rsrc_rva = zc_rd32(hdr + dd_off + 2u * 8u);
    uint32_t rsrc_dd_sz = zc_rd32(hdr + dd_off + 2u * 8u + 4u);
    if (rsrc_rva == 0 || rsrc_dd_sz < 16u) { free(hdr); fclose(fp); return false; }

    PeSecSpan secs[64];
    int sec_cnt = (nsec < 64) ? nsec : 64;
    size_t sec_tbl = opt_off + opt_sz;
    if (sec_tbl + (size_t)sec_cnt * 40u > hdr_read) { free(hdr); fclose(fp); return false; }
    for (int i = 0; i < sec_cnt; ++i) {
        const uint8_t *s = hdr + sec_tbl + (size_t)i * 40u;
        secs[i].va = zc_rd32(s + 12);
        secs[i].vsize = zc_rd32(s + 8);
        secs[i].raw_sz = zc_rd32(s + 16);
        secs[i].raw_off = zc_rd32(s + 20);
    }
    free(hdr);

    /* Find the section holding rsrc_rva and read ONLY that section into RAM */
    int rsec = -1;
    for (int i = 0; i < sec_cnt; ++i) {
        uint32_t span = secs[i].vsize > secs[i].raw_sz ? secs[i].vsize : secs[i].raw_sz;
        if (rsrc_rva >= secs[i].va && rsrc_rva < secs[i].va + span) {
            rsec = i;
            break;
        }
    }
    if (rsec < 0 || secs[rsec].raw_sz < 16u ||
        (uint64_t)secs[rsec].raw_off + (uint64_t)secs[rsec].raw_sz > file_sz ||
        secs[rsec].raw_sz > 64u * 1024u * 1024u) {
        fclose(fp);
        return false;
    }

    size_t sec_sz = (size_t)secs[rsec].raw_sz;
    uint8_t *rbuf = (uint8_t *)malloc(sec_sz);
    if (!rbuf || fseek(fp, (long)secs[rsec].raw_off, SEEK_SET) != 0 ||
        fread(rbuf, 1, sec_sz, fp) != sec_sz) {
        free(rbuf); fclose(fp); return false;
    }
    fclose(fp);

    uint32_t rsrc_in_sec = rsrc_rva - secs[rsec].va;
    if ((size_t)rsrc_in_sec + 16u > sec_sz) { free(rbuf); return false; }

    /* Level 1: Find RT_RCDATA (Type ID = 10) */
    uint16_t l1_named = zc_rd16(rbuf + rsrc_in_sec + 12);
    uint16_t l1_ids   = zc_rd16(rbuf + rsrc_in_sec + 14);
    size_t l1_ent_off = (size_t)rsrc_in_sec + 16u + (size_t)l1_named * 8u;
    uint32_t rcdata_sub_off = 0;
    bool found_rcdata = false;
    for (uint16_t i = 0; i < l1_ids; ++i) {
        size_t eo = l1_ent_off + (size_t)i * 8u;
        if (eo + 8u > sec_sz) break;
        uint32_t name = zc_rd32(rbuf + eo);
        uint32_t off  = zc_rd32(rbuf + eo + 4);
        if ((name & 0x80000000u) == 0 && (name & 0xFFFFu) == 10u && (off & 0x80000000u) != 0) {
            rcdata_sub_off = rsrc_in_sec + (off & 0x7FFFFFFFu);
            found_rcdata = true;
            break;
        }
    }
    if (!found_rcdata || (size_t)rcdata_sub_off + 16u > sec_sz) { free(rbuf); return false; }

    /* Level 2: Enumerate integer RCDATA IDs */
    uint16_t l2_named = zc_rd16(rbuf + rcdata_sub_off + 12);
    uint16_t l2_ids   = zc_rd16(rbuf + rcdata_sub_off + 14);
    size_t l2_ent_off = (size_t)rcdata_sub_off + 16u + (size_t)l2_named * 8u;
    int extracted = 0;

    for (uint16_t i = 0; i < l2_ids; ++i) {
        size_t eo = l2_ent_off + (size_t)i * 8u;
        if (eo + 8u > sec_sz) break;
        uint32_t name = zc_rd32(rbuf + eo);
        uint32_t off  = zc_rd32(rbuf + eo + 4);
        if ((name & 0x80000000u) != 0) continue;
        uint16_t res_id = (uint16_t)(name & 0xFFFFu);
        const char *rel = rcdata_id_to_relpath(res_id);
        if (!rel) continue;

        uint32_t data_entry_off = 0;
        if ((off & 0x80000000u) != 0) {
            uint32_t l3_off = rsrc_in_sec + (off & 0x7FFFFFFFu);
            if ((size_t)l3_off + 24u > sec_sz) continue;
            uint16_t l3_cnt = (uint16_t)(zc_rd16(rbuf + l3_off + 12) + zc_rd16(rbuf + l3_off + 14));
            if (l3_cnt == 0) continue;
            uint32_t d_off = zc_rd32(rbuf + l3_off + 16u + 4u);
            if (d_off & 0x80000000u) continue;
            data_entry_off = rsrc_in_sec + d_off;
        } else {
            data_entry_off = rsrc_in_sec + off;
        }
        if ((size_t)data_entry_off + 16u > sec_sz) continue;

        uint32_t data_rva = zc_rd32(rbuf + data_entry_off);
        uint32_t data_sz  = zc_rd32(rbuf + data_entry_off + 4);
        uint32_t data_off = 0;
        if (data_sz == 0 || !pe_rva_to_off(secs, sec_cnt, data_rva, &data_off) ||
            data_off < secs[rsec].raw_off ||
            (uint64_t)(data_off - secs[rsec].raw_off) + (uint64_t)data_sz > sec_sz) {
            continue;
        }

        const uint8_t *payload = rbuf + (data_off - secs[rsec].raw_off);
        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), assets_dst, rel);

        if (data_sz > 8u && memcmp(payload, "ZCZL", 4) == 0) {
            uint32_t raw_sz = zc_rd32(payload + 4);
            if (raw_sz > 0 && raw_sz < 64u * 1024u * 1024u) {
                uint8_t *raw = (uint8_t *)malloc(raw_sz);
                if (raw) {
                    uLongf dest_len = (uLongf)raw_sz;
                    if (uncompress(raw, &dest_len, payload + 8, (uLong)(data_sz - 8u)) == Z_OK &&
                        zl_write_bytes(dst, raw, (size_t)dest_len)) {
                        extracted++;
                    }
                    free(raw);
                }
            }
        } else {
            if (zl_write_bytes(dst, payload, data_sz)) {
                extracted++;
            }
        }
    }

    free(rbuf);
    if (extracted > 0 && logger) {
        char msg[160];
        snprintf(msg, sizeof(msg), "[UNPACK] Extracted %d embedded resource asset(s) from PE .rsrc.", extracted);
        logger(msg, log_ctx);
    }
    return extracted > 0;
}

static bool extract_assets_from_apk_or_exe(const char *bin_path, const char *assets_dst, zl_log_fn logger, void *log_ctx) {
    bool got_any = false;
    if (ci_ends_with(bin_path, ".exe")) {
        if (extract_pe_rcdata_assets(bin_path, assets_dst, logger, log_ctx)) {
            got_any = true;
        }
    }

    ZlZipArchive z;
    if (zl_zip_open(bin_path, &z)) {
        int zip_cnt = 0;
        for (size_t i = 0; i < z.count; ++i) {
            const ZlZipEntry *e = &z.entries[i];
            if (e->is_dir) continue;
            const char *rel = e->name;
            if (!zl_path_is_safe_rel(rel)) continue;

            const char *dst_rel = NULL;
            if (strncmp(rel, "assets/", 7) == 0) {
                dst_rel = rel + 7;
            } else if (strncmp(rel, "Payload/", 8) == 0) {
                const char *ap = strstr(rel, ".app/assets/");
                if (ap) dst_rel = ap + 12;
            } else if (strncmp(rel, "modules/", 8) == 0 ||
                       strncmp(rel, "patch-only/", 11) == 0 ||
                       strncmp(rel, "full-game/", 10) == 0 ||
                       strncmp(rel, "fonts/", 6) == 0 ||
                       strncmp(rel, "images/", 7) == 0 ||
                       strncmp(rel, "levels/", 7) == 0 ||
                       strncmp(rel, "properties/", 11) == 0) {
                dst_rel = rel;
            }
            if (!dst_rel || !dst_rel[0]) continue;

            uint8_t *buf = NULL;
            size_t sz = 0;
            if (zl_zip_extract_entry_mem(&z, e, &buf, &sz)) {
                char dst[ZL_PATH_MAX];
                zl_path_join(dst, sizeof(dst), assets_dst, dst_rel);
                if (zl_write_bytes(dst, buf, sz)) {
                    zip_cnt++;
                    got_any = true;
                }
                free(buf);
            }
        }
        zl_zip_close(&z);
        if (zip_cnt > 0 && logger) {
            char msg[160];
            snprintf(msg, sizeof(msg), "[UNPACK] Extracted %d ZIP payload asset(s) from %s.", zip_cnt, zl_path_basename(bin_path));
            logger(msg, log_ctx);
        }
    }
    return got_any;
}

static bool assets_dir_is_valid(const char *assets_dir) {
    char probe[ZL_PATH_MAX];
    if (!assets_dir || !assets_dir[0]) return false;
    if (zl_resolve_ci_file(assets_dir, "modules/zumadllchecker.dll", probe, sizeof(probe))) {
        return true;
    }
    if (zl_resolve_ci_file(assets_dir, "patch-only/properties/layout.xml", probe, sizeof(probe))) {
        return true;
    }
    return false;
}

#ifndef _WIN32
static bool extract_appimage_assets(const char *appimage_path, const char *work_dir, const char *assets_dst, zl_log_fn logger, void *log_ctx) {
    char app_ext[ZL_PATH_MAX];
    zl_path_join(app_ext, sizeof(app_ext), work_dir, "appimage_ext");
    zl_rm_tree(app_ext);
    if (!zl_mkdir_p(app_ext)) return false;

    /* 1. Prefer unsquashfs -d if available, else run AppImage --appimage-extract in temp cwd */
    bool unpacked = false;
    pid_t pid = fork();
    if (pid == 0) {
        if (chdir(app_ext) == 0) {
            chmod(appimage_path, 0755);
            const char *av[] = { appimage_path, "--appimage-extract", NULL };
            freopen("/dev/null", "w", stdout);
            freopen("/dev/null", "w", stderr);
            execv(appimage_path, (char *const *)av);
        }
        _exit(127);
    } else if (pid > 0) {
        int st = 1;
        waitpid(pid, &st, 0);
        unpacked = WIFEXITED(st) && WEXITSTATUS(st) == 0;
    }

    char cand[ZL_PATH_MAX];
    zl_path_join(cand, sizeof(cand), app_ext, "squashfs-root/usr/share/zucompleluxe/assets");
    if (!unpacked || !zl_dir_exists(cand)) {
        zl_path_join(cand, sizeof(cand), app_ext, "squashfs-root/usr/share/zucompleluxe-lite/assets");
    }
    if (zl_dir_exists(cand)) {
        bool ok = zl_copy_tree(cand, assets_dst, false);
        if (ok && logger) logger("[UNPACK] Extracted assets payload from ZuCompleluxe AppImage.", log_ctx);
        zl_rm_tree(app_ext);
        return ok;
    }
    zl_rm_tree(app_ext);
    return false;
}
#endif

typedef struct {
    const char *ext_dir;
    char apk_path[ZL_PATH_MAX];
    char ipa_path[ZL_PATH_MAX];
    char exe_path[ZL_PATH_MAX];
    char appimg_path[ZL_PATH_MAX];
    char direct_assets_dir[ZL_PATH_MAX];
} PkgFindCtx;

static int find_inner_pkg_cb(const ZlWalkEntry *ent, void *ctx) {
    PkgFindCtx *f = (PkgFindCtx *)ctx;
    char full_p[ZL_PATH_MAX];
    zl_path_join(full_p, sizeof(full_p), f->ext_dir, ent->rel_path);
    if (ent->is_dir) {
        const char *bn = zl_path_basename(ent->rel_path);
        if (!f->direct_assets_dir[0] && zl_stricmp(bn, "assets") == 0) {
            char probe[ZL_PATH_MAX];
            if (zl_resolve_ci_file(full_p, "modules/zumadllchecker.dll", probe, sizeof(probe))) {
                snprintf(f->direct_assets_dir, sizeof(f->direct_assets_dir), "%s", full_p);
            }
        }
        return 0;
    }
    const char *bn = zl_path_basename(ent->rel_path);
    bool is_known = (ci_contains(bn, "zucompleluxe") || ci_contains(bn, "zuluxer"));
    if (!f->apk_path[0] && ci_ends_with(bn, ".apk") && is_known) {
        snprintf(f->apk_path, sizeof(f->apk_path), "%s", full_p);
    } else if (!f->ipa_path[0] && ci_ends_with(bn, ".ipa") && is_known) {
        snprintf(f->ipa_path, sizeof(f->ipa_path), "%s", full_p);
    } else if (!f->exe_path[0] && ci_ends_with(bn, ".exe") && is_known) {
        snprintf(f->exe_path, sizeof(f->exe_path), "%s", full_p);
    } else if (!f->appimg_path[0] && ci_ends_with(bn, ".appimage") && is_known) {
        snprintf(f->appimg_path, sizeof(f->appimg_path), "%s", full_p);
    }
    return 0;
}

bool zl_unpack_zucompleluxe_package(
    const char *pkg_path,
    const char *work_dir,
    char *out_exe_path,
    size_t exe_cap,
    char *out_assets_dir,
    size_t assets_cap,
    zl_log_fn logger,
    void *log_ctx
) {
    if (out_exe_path && exe_cap > 0) out_exe_path[0] = '\0';
    if (out_assets_dir && assets_cap > 0) out_assets_dir[0] = '\0';
    if (!pkg_path || !work_dir || !zl_file_exists(pkg_path)) return false;

    char assets_dir[ZL_PATH_MAX];
    zl_path_join(assets_dir, sizeof(assets_dir), work_dir, "zc_assets");
    zl_mkdir_p(assets_dir);

    if (ci_ends_with(pkg_path, ".exe") || ci_ends_with(pkg_path, ".apk") || ci_ends_with(pkg_path, ".ipa")) {
        if (ci_ends_with(pkg_path, ".exe") && out_exe_path && exe_cap > 0) {
            snprintf(out_exe_path, exe_cap, "%s", pkg_path);
        }
        extract_assets_from_apk_or_exe(pkg_path, assets_dir, logger, log_ctx);
        if (out_assets_dir && assets_cap > 0) snprintf(out_assets_dir, assets_cap, "%s", assets_dir);
        if (!assets_dir_is_valid(assets_dir)) {
            if (logger) logger("[ERROR] Package did not contain valid ZuCompleluxe modules/assets.", log_ctx);
            return false;
        }
        return true;
    }

#ifndef _WIN32
    if (ci_ends_with(pkg_path, ".appimage")) {
        bool ok = extract_appimage_assets(pkg_path, work_dir, assets_dir, logger, log_ctx);
        if (ok && assets_dir_is_valid(assets_dir)) {
            if (out_assets_dir && assets_cap > 0) snprintf(out_assets_dir, assets_cap, "%s", assets_dir);
            return true;
        }
        if (logger) logger("[ERROR] AppImage did not contain ZuCompleluxe runtime assets.", log_ctx);
        return false;
    }
#endif

    /* Archives: .zip, .tar.gz, .tgz, .7z, .rar, etc. */
    char ext_dir[ZL_PATH_MAX];
    zl_path_join(ext_dir, sizeof(ext_dir), work_dir, "pkg_unzip");
    zl_rm_tree(ext_dir);
    char arc_err[256] = { 0 };
    if (!zl_archive_extract_to_dir(pkg_path, ext_dir, arc_err, sizeof(arc_err))) {
        if (arc_err[0] && logger) logger(arc_err, log_ctx);
        return false;
    }

    PkgFindCtx pf;
    memset(&pf, 0, sizeof(pf));
    pf.ext_dir = ext_dir;
    zl_walk_dir(ext_dir, find_inner_pkg_cb, &pf);

    /* Priority: APK (contains full cross-platform assets+modules) -> EXE -> AppImage -> loose assets/ dir */
    if (pf.apk_path[0]) {
        extract_assets_from_apk_or_exe(pf.apk_path, assets_dir, logger, log_ctx);
    } else if (pf.ipa_path[0]) {
        extract_assets_from_apk_or_exe(pf.ipa_path, assets_dir, logger, log_ctx);
    } else if (pf.exe_path[0]) {
        if (out_exe_path && exe_cap > 0) snprintf(out_exe_path, exe_cap, "%s", pf.exe_path);
        extract_assets_from_apk_or_exe(pf.exe_path, assets_dir, logger, log_ctx);
#ifndef _WIN32
    } else if (pf.appimg_path[0]) {
        extract_appimage_assets(pf.appimg_path, work_dir, assets_dir, logger, log_ctx);
#endif
    } else if (pf.direct_assets_dir[0]) {
        zl_copy_tree(pf.direct_assets_dir, assets_dir, false);
    } else {
        /* Fallback: archive itself contains modules/ + patch-only/ at root */
        char probe[ZL_PATH_MAX];
        if (zl_resolve_ci_file(ext_dir, "modules/zumadllchecker.dll", probe, sizeof(probe))) {
            zl_copy_tree(ext_dir, assets_dir, false);
        }
    }

    if (out_assets_dir && assets_cap > 0) snprintf(out_assets_dir, assets_cap, "%s", assets_dir);
    if (!assets_dir_is_valid(assets_dir)) {
        if (logger) logger("[ERROR] Archive did not contain ZuCompleluxe .apk, .exe, .AppImage, or assets/ payload.", log_ctx);
        return false;
    }
    return true;
}

typedef struct {
    const char *vanilla_dir;
    const char *stage_dir;
    bool        ok;
} ZlStageVanillaCtx;

static int stage_vanilla_cb(const ZlWalkEntry *ent, void *ctx) {
    ZlStageVanillaCtx *c = (ZlStageVanillaCtx *)ctx;
    const char *rel = ent->rel_path;
    if (zl_stricmp(rel, "extras") == 0 || ci_starts_with(rel, "extras/") ||
        zl_stricmp(rel, "userdata") == 0 || ci_starts_with(rel, "userdata/") ||
        zl_stricmp(rel, "ZuLauncher.exe") == 0 || zl_stricmp(rel, "ZuLauncher") == 0 ||
        zl_stricmp(rel, "ZuLauncher.AppImage") == 0) {
        return 0;
    }
    char src[ZL_PATH_MAX], dst[ZL_PATH_MAX];
    zl_path_join(src, sizeof(src), c->vanilla_dir, rel);
    zl_path_join(dst, sizeof(dst), c->stage_dir, rel);
    if (ent->is_dir) {
        if (!zl_mkdir_p(dst)) { c->ok = false; return -1; }
        return 0;
    }
    /* Always copy Vanilla files into isolated staging so patching never mutates Vanilla root via hardlink! */
    bool ok = zl_copy_file(src, dst);
    if (!ok) { c->ok = false; return -1; }
    return 0;
}

static bool score_local_zc_candidate(const char *dir, bool want_lite, char *out_path, size_t cap, int *best_score) {
    if (!dir || !zl_dir_exists(dir)) return false;
#ifdef _WIN32
    char search[ZL_PATH_MAX];
    zl_path_join(search, sizeof(search), dir, "*");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const char *fn = fd.cFileName;
        if (!ci_contains(fn, "zucompleluxe")) continue;
        bool is_lite = ci_contains(fn, "-lite");
        if (is_lite != want_lite) continue;
        int sc = 0;
        if (ci_ends_with(fn, ".apk")) sc = 100;
        else if (ci_contains(fn, "android") && ci_ends_with(fn, ".zip")) sc = 95;
        else if (ci_contains(fn, "windows") && ci_ends_with(fn, ".zip")) sc = 85;
        else if (ci_ends_with(fn, ".exe")) sc = 80;
        if (sc > *best_score) {
            *best_score = sc;
            zl_path_join(out_path, cap, dir, fn);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    if (!d) return false;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        const char *fn = de->d_name;
        if (fn[0] == '.') continue;
        if (!ci_contains(fn, "zucompleluxe")) continue;
        bool is_lite = ci_contains(fn, "-lite");
        if (is_lite != want_lite) continue;
        int sc = 0;
        if (ci_ends_with(fn, ".apk")) sc = 100;
        else if (ci_contains(fn, "android") && ci_ends_with(fn, ".zip")) sc = 95;
        else if (ci_ends_with(fn, ".appimage")) sc = 90;
        else if (ci_contains(fn, "windows") && ci_ends_with(fn, ".zip")) sc = 85;
        else if (ci_ends_with(fn, ".exe")) sc = 80;
        else if (ci_contains(fn, "linux") && ci_ends_with(fn, ".tar.gz")) sc = 75;
        if (sc > *best_score) {
            char cand[ZL_PATH_MAX];
            zl_path_join(cand, sizeof(cand), dir, fn);
            if (zl_file_exists(cand)) {
                *best_score = sc;
                snprintf(out_path, cap, "%s", cand);
            }
        }
    }
    closedir(d);
#endif
    return *best_score > 0;
}

bool zl_find_local_zc_package(const char *game_root, const char *self_dir, bool want_lite, char *out_path, size_t cap) {
    if (!out_path || cap == 0) return false;
    out_path[0] = '\0';
    int best = -1;
    if (game_root && game_root[0]) {
        score_local_zc_candidate(game_root, want_lite, out_path, cap, &best);
        char parent[ZL_PATH_MAX];
        zl_path_dirname(game_root, parent, sizeof(parent));
        if (parent[0]) {
            score_local_zc_candidate(parent, want_lite, out_path, cap, &best);
            char grand[ZL_PATH_MAX];
            zl_path_dirname(parent, grand, sizeof(grand));
            if (grand[0]) score_local_zc_candidate(grand, want_lite, out_path, cap, &best);
        }
    }
    if (self_dir && self_dir[0]) {
        score_local_zc_candidate(self_dir, want_lite, out_path, cap, &best);
    }
    return best > 0 && out_path[0] != '\0';
}

bool zl_install_zucompleluxe(
    const char *game_root,
    const ZlZcInstallOpts *opts,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !opts || !hooks || !hooks->run_patcher) return false;

    /* Enforce real ZuCompleluxe rules cleanly (BOTH Full and Lite support Full-Game & Patch-Only) */
    ZlZcInstallOpts eff = *opts;
    if (eff.full_game) {
        eff.target_w = 1200;
        eff.target_h = 675;
        eff.official_spheres = true;
    } else {
        if (eff.target_w < 480) eff.target_w = 640;
        if (eff.target_h < 320) eff.target_h = 480;
    }

    ZlValidationReport rep;
    zl_validate_zuma_dir(game_root, &rep);
    if (rep.state != ZL_STATE_VANILLA) {
        if (logger) {
            logger("[ERROR] Root directory must be clean Vanilla before installing ZuCompleluxe into extras/.", log_ctx);
        }
        return false;
    }

    char tmp_root[ZL_PATH_MAX], stage_dir[ZL_PATH_MAX];
    zl_path_join(tmp_root, sizeof(tmp_root), game_root, ZL_INSTALL_TMP);
    if (eff.from_local_file && eff.local_pkg_path[0]) {
        size_t tlen = strlen(tmp_root);
        if (strncmp(eff.local_pkg_path, tmp_root, tlen) == 0 &&
            (eff.local_pkg_path[tlen] == '/' || eff.local_pkg_path[tlen] == '\\')) {
            zl_path_join(tmp_root, sizeof(tmp_root), game_root, "extras/.installer_tmp_zc");
        }
    }
    zl_path_join(stage_dir, sizeof(stage_dir), tmp_root, "stage");
    zl_rm_tree(tmp_root);
    if (!zl_mkdir_p(stage_dir)) return false;

    char installed_tag[64] = { 0 };
    char installed_prov[32] = "local";
    char pkg_path[ZL_PATH_MAX] = { 0 };
    if (eff.from_local_file) {
        if (!eff.local_pkg_path[0] || !zl_file_exists(eff.local_pkg_path)) {
            if (logger) logger("[ERROR] Local ZuCompleluxe package path not selected or missing.", log_ctx);
            zl_rm_tree(tmp_root);
            return false;
        }
        snprintf(pkg_path, sizeof(pkg_path), "%s", eff.local_pkg_path);
    } else {
        /* Try direct GitHub/GitLab API release download first when ZlHttpTransport is supplied */
        bool handled_via_auth_dl = false;
        if (hooks->http && hooks->http->request_mem && hooks->http->download_file) {
            const char *provs[2];
            int p_ids[2];
            if (hooks->auth && hooks->auth->gl_connected && hooks->auth->gl_repo_ok &&
                !(hooks->auth->gh_connected && hooks->auth->gh_repo_ok)) {
                provs[0] = eff.is_lite ? ZL_GL_LITE_LIST : ZL_GL_FULL_LIST; p_ids[0] = ZL_PROV_GITLAB;
                provs[1] = eff.is_lite ? ZL_GH_LITE_LATEST : ZL_GH_FULL_LATEST; p_ids[1] = ZL_PROV_GITHUB;
            } else {
                provs[0] = eff.is_lite ? ZL_GH_LITE_LATEST : ZL_GH_FULL_LATEST; p_ids[0] = ZL_PROV_GITHUB;
                provs[1] = eff.is_lite ? ZL_GL_LITE_LIST : ZL_GL_FULL_LIST; p_ids[1] = ZL_PROV_GITLAB;
            }
            for (int pi = 0; pi < 2 && !handled_via_auth_dl; ++pi) {
                char ahdr[600] = { 0 };
                bool ha = hooks->auth && zl_repo_auth_format_header(hooks->auth, p_ids[pi], false, ahdr, sizeof(ahdr));
                const char *acc = (p_ids[pi] == ZL_PROV_GITLAB) ? "Accept: application/json" : "Accept: application/vnd.github+json";
                char *jb = NULL; size_t jl = 0; long hcode = 0;
                if (!hooks->http->request_mem(provs[pi], ha ? ahdr : NULL, acc, &hcode, &jb, &jl, hooks->http->ctx) || !jb || hcode < 200 || hcode >= 300) {
                    if (p_ids[pi] == ZL_PROV_GITLAB && ha && hcode == 401) {
                        free(jb); jb = NULL; jl = 0;
                        zl_repo_auth_format_header(hooks->auth, p_ids[pi], true, ahdr, sizeof(ahdr));
                        hooks->http->request_mem(provs[pi], ahdr, acc, &hcode, &jb, &jl, hooks->http->ctx);
                    }
                }
                if (jb && hcode >= 200 && hcode < 300) {
                    ZlReleaseInfo rinfo;
                    if (zl_parse_release_json(jb, p_ids[pi], ZL_APP_ZUCOMPLELUXE, eff.is_lite, zl_current_target_os(), true, &rinfo)) {
                        const char *bn = rinfo.asset_name[0] ? rinfo.asset_name : zl_path_basename(rinfo.browser_url);
                        zl_path_join(pkg_path, sizeof(pkg_path), tmp_root, bn);
                        if (logger) {
                            char msg[512];
                            snprintf(msg, sizeof(msg), "[NET] Downloading %s (%s) from %s...",
                                     bn, rinfo.tag, (p_ids[pi] == ZL_PROV_GITLAB) ? "GitLab" : "GitHub");
                            logger(msg, log_ctx);
                        }
                        if (zl_download_release_asset(&rinfo, hooks->auth, hooks->http, pkg_path, logger, log_ctx)) {
                            snprintf(installed_tag, sizeof(installed_tag), "%s", rinfo.tag);
                            snprintf(installed_prov, sizeof(installed_prov), "%s",
                                     (p_ids[pi] == ZL_PROV_GITLAB) ? "gitlab" : "github");
                            handled_via_auth_dl = true;
                        }
                    }
                }
                free(jb);
            }
        }
        if (!handled_via_auth_dl) {
            if (!hooks->http_get || !hooks->http_download) {
                if (!eff.is_lite && logger) {
                    logger("[ERROR] Could not locate downloadable ZuCompleluxe archive online. Check connection or use Local File...", log_ctx);
                }
                zl_rm_tree(tmp_root);
                return false;
            }
            const char *gl_url = eff.is_lite ? ZL_GL_LITE_LIST : ZL_GL_FULL_LIST;
            const char *gh_api = eff.is_lite ? ZL_GH_LITE_LATEST : ZL_GH_FULL_LATEST;
            const char *gh_web = eff.is_lite ? ZL_GH_LITE_LATEST_WEB : ZL_GH_FULL_LATEST_WEB;
            if (logger) logger("[NET] Checking latest ZuCompleluxe release metadata...", log_ctx);

            char *body = NULL;
            size_t blen = 0;
            char cands[3][1024];
            char cand_tags[3][64];
            int cand_cnt = 0;
            memset(cands, 0, sizeof(cands));
            memset(cand_tags, 0, sizeof(cand_tags));

            /* 1. Try GitHub /releases/latest web page FIRST (CDN-backed, no API rate limit) */
            body = NULL;
            if (hooks->http_get(gh_web, &body, &blen, hooks->ctx) && body) {
                if (extract_tag_from_github_web(body, cand_tags[cand_cnt], sizeof(cand_tags[cand_cnt]))) {
                    const char *repo = eff.is_lite ? "ZuCompleluxe-lite" : "ZuCompleluxe";
                    snprintf(cands[cand_cnt], sizeof(cands[cand_cnt]),
                             "https://github.com/rizkybayuu/%s/releases/download/%s/%s-%s-android-arm64-v8a_x86_64-64bit.zip",
                             repo, cand_tags[cand_cnt], repo, cand_tags[cand_cnt]);
                    cand_cnt++;
                }
                free(body);
            }

            /* 2. Try GitHub Releases JSON API */
            body = NULL;
            if (cand_cnt < 3 && hooks->http_get(gh_api, &body, &blen, hooks->ctx) && body) {
                if (zl_pick_release_asset_url(body, eff.is_lite, false,
                                              cands[cand_cnt], sizeof(cands[cand_cnt]),
                                              cand_tags[cand_cnt], sizeof(cand_tags[cand_cnt]))) {
                    bool dup = false;
                    for (int i = 0; i < cand_cnt; ++i) {
                        if (strcmp(cands[i], cands[cand_cnt]) == 0) dup = true;
                    }
                    if (!dup) cand_cnt++;
                }
                free(body);
            }

            /* 3. Try GitLab Releases API fallback */
            body = NULL;
            if (cand_cnt < 3 && hooks->http_get(gl_url, &body, &blen, hooks->ctx) && body) {
                if (zl_pick_release_asset_url(body, eff.is_lite, false,
                                              cands[cand_cnt], sizeof(cands[cand_cnt]),
                                              cand_tags[cand_cnt], sizeof(cand_tags[cand_cnt]))) {
                    cand_cnt++;
                }
                free(body);
            }

            if (cand_cnt == 0) {
                if (!eff.is_lite) {
                    if (logger) {
                        logger("[ERROR] Could not locate downloadable ZuCompleluxe archive online. Check connection or use Local File...", log_ctx);
                    }
                } else {
                    if (logger) logger("[ERROR] Could not locate downloadable ZuCompleluxe-lite archive online.", log_ctx);
                }
                zl_rm_tree(tmp_root);
                return false;
            }

            bool dl_ok = false;
            for (int ci = 0; ci < cand_cnt && !dl_ok; ++ci) {
                zl_path_join(pkg_path, sizeof(pkg_path), tmp_root, zl_path_basename(cands[ci]));
                zl_remove_file(pkg_path);
                char msg[512];
                snprintf(msg, sizeof(msg), "[NET] Downloading %s (%s) [mirror %d/%d]...",
                         zl_path_basename(cands[ci]), cand_tags[ci][0] ? cand_tags[ci] : "latest",
                         ci + 1, cand_cnt);
                if (logger) logger(msg, log_ctx);
                if (hooks->http_download(cands[ci], pkg_path, hooks->ctx)) {
                    snprintf(installed_tag, sizeof(installed_tag), "%s", cand_tags[ci]);
                    snprintf(installed_prov, sizeof(installed_prov), "%s",
                             strstr(cands[ci], "gitlab.com") ? "gitlab" : "github");
                    dl_ok = true;
                }
            }
            if (!dl_ok) {
                if (logger) logger("[ERROR] Download failed across all mirrors. Check Local File... option if offline.", log_ctx);
                zl_rm_tree(tmp_root);
                return false;
            }
        }
    }

    char exe_path[ZL_PATH_MAX] = { 0 }, assets_dir[ZL_PATH_MAX] = { 0 };
    if (logger) logger("[UNPACK] Extracting ZuCompleluxe installer payload...", log_ctx);
    if (!zl_unpack_zucompleluxe_package(pkg_path, tmp_root, exe_path, sizeof(exe_path), assets_dir, sizeof(assets_dir), logger, log_ctx)) {
        if (logger) logger("[ERROR] Failed unpacking ZuCompleluxe package.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    if (logger) logger("[STAGE] Preparing isolated copy of Vanilla Zuma...", log_ctx);
    ZlStageVanillaCtx sc = { game_root, stage_dir, true };
    if (zl_walk_dir(game_root, stage_vanilla_cb, &sc) != 0 || !sc.ok) {
        if (logger) logger("[ERROR] Failed preparing isolated staging copy.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    if (logger) logger("[PATCH] Running ZuCompleluxe inside isolated staging...", log_ctx);
    bool patched = hooks->run_patcher(exe_path[0] ? exe_path : pkg_path, assets_dir, stage_dir, &eff, logger, log_ctx);
    if (!patched) {
        if (logger) logger("[ERROR] ZuCompleluxe patcher failed in staging.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    bool full_mode = eff.full_game;
    const char *patch_slot = eff.is_lite ? "ZuCompleluxe-lite" : "ZuCompleluxe";
    bool split_ok = zl_split_staged_zucompleluxe(
        game_root, stage_dir, full_mode, patch_slot, "Zuma Compleluxe", logger, log_ctx
    );

    /* Keep Patch-Only dynamic layout.xml in extras/patch/<slot>/ when Full-Game installed alongside it */
    if (split_ok && full_mode && assets_dir[0]) {
        char po_layout[ZL_PATH_MAX];
        if (zl_resolve_ci_file(assets_dir, "patch-only/properties/layout.xml", po_layout, sizeof(po_layout))) {
            char pbase[ZL_PATH_MAX], pslot[ZL_PATH_MAX], dst_layout[ZL_PATH_MAX];
            zl_path_join(pbase, sizeof(pbase), game_root, ZL_PATCH_REL);
            zl_path_join(pslot, sizeof(pslot), pbase, patch_slot);
            zl_path_join(dst_layout, sizeof(dst_layout), pslot, "properties/layout.xml");
            zl_copy_file(po_layout, dst_layout);
        }
    }

    if (split_ok) {
        zl_zc_write_installed_meta(
            game_root, patch_slot, eff.is_lite, installed_tag,
            full_mode, eff.target_w, eff.target_h, eff.official_spheres, installed_prov);

        /* Invalidate stale AOT cache for this patch slot after fresh repatch */
        char aot_base[ZL_PATH_MAX], aot_slot[ZL_PATH_MAX];
        zl_path_join(aot_base, sizeof(aot_base), game_root, ZL_AOT_CACHE_REL);
        zl_path_join(aot_slot, sizeof(aot_slot), aot_base, patch_slot);
        zl_rm_tree(aot_slot);
        if (logger) {
            char rmsg[256];
            snprintf(rmsg, sizeof(rmsg),
                     "[REPATCH] Auto-repatched Vanilla Zuma -> extras/patch/%s (AOT cache refreshed).",
                     patch_slot);
            logger(rmsg, log_ctx);
        }
    }

    zl_rm_tree(tmp_root);
    return split_ok;
}

bool zl_install_patcher_package_to_slots(
    const char *game_root,
    const char *pkg_path,
    const char *patch_slot,
    const char *mod_slot,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !game_root[0] || !pkg_path || !pkg_path[0] || !hooks || !hooks->run_patcher) {
        return false;
    }
    const char *p_slot = (patch_slot && patch_slot[0]) ? patch_slot : "ZuLuxer";
    const char *m_slot = (mod_slot && mod_slot[0]) ? mod_slot : p_slot;

    char tmp_root[ZL_PATH_MAX], stage_dir[ZL_PATH_MAX];
    zl_path_join(tmp_root, sizeof(tmp_root), game_root, "extras/.installer_tmp_feat");
    zl_path_join(stage_dir, sizeof(stage_dir), tmp_root, "stage");
    zl_rm_tree(tmp_root);
    zl_mkdir_p(stage_dir);

    char exe_path[ZL_PATH_MAX] = { 0 }, assets_dir[ZL_PATH_MAX] = { 0 };
    if (!zl_unpack_zucompleluxe_package(pkg_path, tmp_root, exe_path, sizeof(exe_path),
                                        assets_dir, sizeof(assets_dir), logger, log_ctx)) {
        zl_rm_tree(tmp_root);
        return false;
    }

    if (logger) logger("[STAGE] Preparing isolated copy of Vanilla Zuma...", log_ctx);
    ZlStageVanillaCtx sc = { game_root, stage_dir, true };
    if (zl_walk_dir(game_root, stage_vanilla_cb, &sc) != 0 || !sc.ok) {
        if (logger) logger("[ERROR] Failed preparing isolated staging copy.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    ZlZcInstallOpts eff;
    memset(&eff, 0, sizeof(eff));
    eff.full_game = true;
    eff.is_lite = false;
    eff.target_w = 1200;
    eff.target_h = 675;

    if (logger) logger("[PATCH] Running partnered patcher inside isolated staging...", log_ctx);
    bool patched = hooks->run_patcher(exe_path[0] ? exe_path : pkg_path, assets_dir, stage_dir, &eff, logger, log_ctx);
    if (!patched) {
        if (logger) logger("[ERROR] Partnered patcher failed in staging.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    bool split_ok = zl_split_staged_zucompleluxe(game_root, stage_dir, true, p_slot, m_slot, logger, log_ctx);
    if (split_ok && assets_dir[0]) {
        char po_layout[ZL_PATH_MAX];
        if (zl_resolve_ci_file(assets_dir, "patch-only/properties/layout.xml", po_layout, sizeof(po_layout))) {
            char pbase[ZL_PATH_MAX], pslot[ZL_PATH_MAX], dst_layout[ZL_PATH_MAX];
            zl_path_join(pbase, sizeof(pbase), game_root, ZL_PATCH_REL);
            zl_path_join(pslot, sizeof(pslot), pbase, p_slot);
            zl_path_join(dst_layout, sizeof(dst_layout), pslot, "properties/layout.xml");
            zl_copy_file(po_layout, dst_layout);
        }
    }

    zl_rm_tree(tmp_root);
    return split_ok;
}

bool zl_validate_luxor_source(
    const char *path,
    char *out_mjz_path,
    size_t mjz_cap,
    char *out_err,
    size_t err_cap
) {
    if (out_mjz_path && mjz_cap > 0) out_mjz_path[0] = '\0';
    if (out_err && err_cap > 0) out_err[0] = '\0';
    if (!path || !path[0]) {
        if (out_err && err_cap > 0) snprintf(out_err, err_cap, "Select Luxor folder or data.mjz file.");
        return false;
    }

    char mjz_p[ZL_PATH_MAX] = {0};
    if (zl_file_exists(path)) {
        snprintf(mjz_p, sizeof(mjz_p), "%s", path);
    } else if (zl_dir_exists(path)) {
        if (!zl_resolve_ci_file(path, "data/data.mjz", mjz_p, sizeof(mjz_p))) {
            zl_resolve_ci_file(path, "data.mjz", mjz_p, sizeof(mjz_p));
        }
    }
    if (!mjz_p[0] || !zl_file_exists(mjz_p)) {
        if (out_err && err_cap > 0) snprintf(out_err, err_cap, "Missing data/data.mjz in selected Luxor path.");
        return false;
    }

    FILE *fp = fopen(mjz_p, "rb");
    if (!fp) {
        if (out_err && err_cap > 0) snprintf(out_err, err_cap, "Cannot open data.mjz.");
        return false;
    }
    unsigned char hdr[16];
    size_t got = fread(hdr, 1, 16, fp);
    fclose(fp);
    if (got != 16 || memcmp(hdr, "MJZ0", 4) != 0) {
        if (out_err && err_cap > 0) snprintf(out_err, err_cap, "Invalid MJZ0 header in data.mjz.");
        return false;
    }
    unsigned int total = (unsigned int)hdr[8] | ((unsigned int)hdr[9] << 8) |
                         ((unsigned int)hdr[10] << 16) | ((unsigned int)hdr[11] << 24);
    if (total == 0 || total > 65536u) {
        if (out_err && err_cap > 0) snprintf(out_err, err_cap, "Invalid MJZ0 entry count (%u).", total);
        return false;
    }
    if (out_mjz_path && mjz_cap > 0) snprintf(out_mjz_path, mjz_cap, "%s", mjz_p);
    if (out_err && err_cap > 0) snprintf(out_err, err_cap, "OK: data.mjz verified (%u entries).", total);
    return true;
}

static bool pick_zuluxer_host_asset_url(
    const char *release_json,
    char *out_url,
    size_t out_cap,
    char *out_tag,
    size_t tag_cap
) {
    if (!release_json || !out_url || out_cap == 0) return false;
    out_url[0] = '\0';
    if (out_tag && tag_cap > 0) {
        out_tag[0] = '\0';
        extract_json_str_after(release_json, "\"tag_name\"", out_tag, tag_cap, NULL);
    }

    int best_score = -1;
    char best_url[1024] = { 0 };
    const char *keys[] = { "\"browser_download_url\"", "\"direct_asset_url\"", "\"url\"" };

    for (size_t ki = 0; ki < sizeof(keys) / sizeof(keys[0]); ++ki) {
        const char *cur = release_json;
        char url[1024];
        const char *next = NULL;
        while (extract_json_str_after(cur, keys[ki], url, sizeof(url), &next) != NULL) {
            cur = next;
            if (strncmp(url, "http", 4) != 0) continue;
            const char *slash = strrchr(url, '/');
            const char *fname = slash ? (slash + 1) : url;
            if (ci_ends_with(fname, ".asc") || ci_contains(fname, "SHA256SUMS") || ci_contains(fname, "KEYS")) {
                continue;
            }
            int score = -1;
#if defined(_WIN32)
            if (ci_contains(fname, "windows") && ci_ends_with(fname, ".zip")) score = 120;
            else if (ci_ends_with(fname, ".exe")) score = 110;
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
            if (ci_contains(fname, "ios") && ci_ends_with(fname, ".zip")) score = 120;
            else if (ci_ends_with(fname, ".ipa")) score = 110;
#elif defined(__APPLE__)
            if (ci_contains(fname, "macos") && ci_ends_with(fname, ".tar.gz")) score = 120;
#elif defined(__ANDROID__)
            if (ci_contains(fname, "android") && ci_ends_with(fname, ".zip")) score = 120;
            else if (ci_ends_with(fname, ".apk")) score = 110;
#else
            if (ci_contains(fname, "linux") && (ci_ends_with(fname, ".tar.gz") || ci_ends_with(fname, ".tgz"))) score = 120;
            else if (ci_ends_with(fname, ".AppImage")) score = 110;
#endif
            if (score <= 0) continue;
            if (ki == 2) score -= 5;
            if (score > best_score) {
                best_score = score;
                snprintf(best_url, sizeof(best_url), "%s", url);
            }
        }
    }

    if (best_score <= 0 || !best_url[0]) return false;
    snprintf(out_url, out_cap, "%s", best_url);
    return true;
}

typedef struct {
    const char *root;
    char found[ZL_PATH_MAX];
} ZlxFindExecCtx;

static int find_zuluxer_exec_cb(const ZlWalkEntry *e, void *ctx) {
    ZlxFindExecCtx *fc = (ZlxFindExecCtx *)ctx;
    if (!e || fc->found[0]) return 1;
    const char *bn = zl_path_basename(e->rel_path);
    if (!bn || !bn[0]) return 0;
#if defined(_WIN32)
    if (!e->is_dir && ci_ends_with(bn, ".exe")) {
        zl_path_join(fc->found, sizeof(fc->found), fc->root, e->rel_path);
        return 1;
    }
#elif defined(__APPLE__)
    if (e->is_dir && ci_ends_with(bn, ".app")) {
        zl_path_join(fc->found, sizeof(fc->found), fc->root, e->rel_path);
        return 1;
    }
#else
    if (!e->is_dir && (ci_ends_with(bn, ".AppImage") || zl_stricmp(bn, "ZuLuxer") == 0)) {
        zl_path_join(fc->found, sizeof(fc->found), fc->root, e->rel_path);
        return 1;
    }
#endif
    return 0;
}

bool zl_install_zuluxer(
    const char *game_root,
    const ZlZcInstallOpts *opts,
    const ZlZcPlatformHooks *hooks,
    zl_log_fn logger,
    void *log_ctx
) {
    if (!game_root || !game_root[0] || !opts || !hooks || !hooks->run_patcher) {
        if (logger) logger("[ERROR] ZuLuxer installer missing required arguments.", log_ctx);
        return false;
    }
    char mjz_path[ZL_PATH_MAX] = {0}, mjz_err[192] = {0};
    if (!zl_validate_luxor_source(opts->luxor_path, mjz_path, sizeof(mjz_path), mjz_err, sizeof(mjz_err))) {
        if (logger) {
            char msg[320];
            snprintf(msg, sizeof(msg), "[ERROR] %s", mjz_err[0] ? mjz_err : "Invalid Luxor data.mjz path.");
            logger(msg, log_ctx);
        }
        return false;
    }

    char tmp_root[ZL_PATH_MAX], stage_dir[ZL_PATH_MAX], pkg_path[ZL_PATH_MAX] = {0};
    zl_path_join(tmp_root, sizeof(tmp_root), game_root, "extras/.installer_tmp_zlx");
    zl_path_join(stage_dir, sizeof(stage_dir), tmp_root, "stage");
    zl_rm_tree(tmp_root);
    zl_mkdir_p(stage_dir);

    char installed_tag[64] = {0};
    if (opts->from_local_file && opts->local_pkg_path[0]) {
        if (!zl_file_exists(opts->local_pkg_path)) {
            if (logger) logger("[ERROR] Selected local ZuLuxer package does not exist.", log_ctx);
            zl_rm_tree(tmp_root);
            return false;
        }
        snprintf(pkg_path, sizeof(pkg_path), "%s", opts->local_pkg_path);
    } else if (hooks->http && hooks->http->request_mem && hooks->http->download_file) {
        const char *endpoints[2][3] = {
            { "GitHub", "https://api.github.com/repos/rizkybayuu/ZuLuxer/releases/latest", "application/vnd.github+json" },
            { "GitLab", "https://gitlab.com/api/v4/projects/rizkybayuu%2FZuLuxer/releases/permalink/latest", "application/json" },
        };
        for (int ei = 0; ei < 2 && !pkg_path[0]; ++ei) {
            char *json = NULL;
            size_t jlen = 0;
            long code = 0;
            if (logger) {
                char m[160];
                snprintf(m, sizeof(m), "[NET] Checking latest ZuLuxer release on %s...", endpoints[ei][0]);
                logger(m, log_ctx);
            }
            if (hooks->http->request_mem(endpoints[ei][1], NULL, endpoints[ei][2], &code, &json, &jlen, hooks->http->ctx) &&
                json && code == 200) {
                char dl_url[1024] = {0}, tag[64] = {0};
                if (pick_zuluxer_host_asset_url(json, dl_url, sizeof(dl_url), tag, sizeof(tag)) && dl_url[0]) {
                    const char *bn = zl_path_basename(dl_url);
                    if (!bn || !bn[0]) bn = "ZuLuxer.tar.gz";
                    zl_path_join(pkg_path, sizeof(pkg_path), tmp_root, bn);
                    long dcode = 0;
                    if (logger) {
                        char msg[320];
                        snprintf(msg, sizeof(msg), "[NET] Downloading %s (%s)...", bn, tag[0] ? tag : "latest");
                        logger(msg, log_ctx);
                    }
                    if (!hooks->http->download_file(dl_url, NULL, "application/octet-stream", pkg_path, &dcode, hooks->http->ctx) || dcode != 200) {
                        pkg_path[0] = '\0';
                    } else if (tag[0]) {
                        snprintf(installed_tag, sizeof(installed_tag), "%s", tag);
                    }
                }
            }
            free(json);
        }
    }

    if (!pkg_path[0]) {
        if (logger) logger("[ERROR] No compatible ZuLuxer package found online. Choose 'Local File...' to install a downloaded ZuLuxer package.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    char exec_path[ZL_PATH_MAX];
    char assets_dir[ZL_PATH_MAX] = {0};
    snprintf(exec_path, sizeof(exec_path), "%s", pkg_path);
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    bool use_inproc_assets = true;
#else
    bool use_inproc_assets = (ci_ends_with(pkg_path, ".apk") || ci_ends_with(pkg_path, ".ipa"));
#endif
    if (use_inproc_assets) {
        if (logger) {
            char msg[320];
            snprintf(msg, sizeof(msg), "[UNPACK] Extracting ZuLuxer assets from %s...", zl_path_basename(pkg_path));
            logger(msg, log_ctx);
        }
        if (!zl_unpack_zucompleluxe_package(pkg_path, tmp_root, exec_path, sizeof(exec_path),
                                            assets_dir, sizeof(assets_dir), logger, log_ctx)) {
            if (logger) logger("[ERROR] Failed extracting ZuLuxer assets/modules for in-process patching.", log_ctx);
            zl_rm_tree(tmp_root);
            return false;
        }
    } else if (zl_archive_is_supported(pkg_path)) {
        char unpack_dir[ZL_PATH_MAX], aerr[256] = {0};
        zl_path_join(unpack_dir, sizeof(unpack_dir), tmp_root, "unpacked");
        zl_mkdir_p(unpack_dir);
        if (logger) {
            char msg[320];
            snprintf(msg, sizeof(msg), "[UNPACK] Extracting %s...", zl_path_basename(pkg_path));
            logger(msg, log_ctx);
        }
        if (!zl_archive_extract_to_dir(pkg_path, unpack_dir, aerr, sizeof(aerr))) {
            if (logger) {
                char msg[360];
                snprintf(msg, sizeof(msg), "[ERROR] Failed extracting ZuLuxer archive: %s", aerr[0] ? aerr : "unknown error");
                logger(msg, log_ctx);
            }
            zl_rm_tree(tmp_root);
            return false;
        }
        ZlxFindExecCtx fc;
        memset(&fc, 0, sizeof(fc));
        fc.root = unpack_dir;
        zl_walk_dir(unpack_dir, find_zuluxer_exec_cb, &fc);
        if (!fc.found[0]) {
            if (logger) logger("[ERROR] Extracted ZuLuxer archive does not contain a runnable ZuLuxer binary for this OS.", log_ctx);
            zl_rm_tree(tmp_root);
            return false;
        }
        snprintf(exec_path, sizeof(exec_path), "%s", fc.found);
    }

    if (logger) logger("[STAGE] Preparing isolated copy of Vanilla Zuma for ZuLuxer...", log_ctx);
    ZlStageVanillaCtx sc = { game_root, stage_dir, true };
    if (zl_walk_dir(game_root, stage_vanilla_cb, &sc) != 0 || !sc.ok) {
        if (logger) logger("[ERROR] Failed preparing isolated staging copy.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    ZlZcInstallOpts eff = *opts;
    eff.is_zuluxer = true;
    eff.is_lite = false;
    if (eff.full_game) {
        eff.target_w = 1200;
        eff.target_h = 675;
    } else {
        if (eff.target_w <= 0) eff.target_w = 1200;
        if (eff.target_h <= 0) eff.target_h = 675;
    }

    if (logger) logger("[PATCH] Running ZuLuxer patcher inside isolated staging...", log_ctx);
    bool patched = hooks->run_patcher(exec_path, assets_dir, stage_dir, &eff, logger, log_ctx);
    if (!patched) {
        if (logger) logger("[ERROR] ZuLuxer patcher failed in staging.", log_ctx);
        zl_rm_tree(tmp_root);
        return false;
    }

    bool split_ok = zl_split_staged_zucompleluxe(game_root, stage_dir, true, "ZuLuxer", "Zuma Luxor Enhanced", logger, log_ctx);
    if (split_ok) {
        char pbase[ZL_PATH_MAX], pdir[ZL_PATH_MAX], mp[ZL_PATH_MAX];
        zl_path_join(pbase, sizeof(pbase), game_root, ZL_PATCH_REL);
        zl_path_join(pdir, sizeof(pdir), pbase, "ZuLuxer");
        zl_path_join(mp, sizeof(mp), pdir, ".zl_zc_meta.ini");
        FILE *mfp = fopen(mp, "wb");
        if (mfp) {
            fprintf(mfp,
                    "edition=zuluxer\n"
                    "tag=%s\n"
                    "full_game=%d\n"
                    "target_w=%d\n"
                    "target_h=%d\n"
                    "provider=%s\n",
                    installed_tag[0] ? installed_tag : "v0.1.3",
                    eff.full_game ? 1 : 0, eff.target_w, eff.target_h,
                    eff.from_local_file ? "local" : "github");
            fclose(mfp);
        }
    }
    zl_rm_tree(tmp_root);
    return split_ok;
}
