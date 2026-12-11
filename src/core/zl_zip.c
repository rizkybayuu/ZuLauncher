#include "zl_zip.h"
#include "zl_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* If file is a PE32 with WIN_CERTIFICATE security table at end, stop EOCD scan before security table. */
static uint64_t find_effective_zip_end(FILE *fp, uint64_t fsz) {
    if (fsz < 0x120) return fsz;
    uint8_t dos[0x40];
    if (fseek(fp, 0, SEEK_SET) != 0 || fread(dos, 1, sizeof(dos), fp) != sizeof(dos)) return fsz;
    if (dos[0] != 'M' || dos[1] != 'Z') return fsz;
    uint32_t lfanew = rd32(dos + 0x3C);
    if ((uint64_t)lfanew + 0x100 > fsz) return fsz;
    uint8_t pe[256];
    if (fseek(fp, (long)lfanew, SEEK_SET) != 0 || fread(pe, 1, 200, fp) != 200) return fsz;
    if (memcmp(pe, "PE\0\0", 4) != 0) return fsz;
    uint16_t magic = rd16(pe + 24);
    uint32_t sec_off = 0, sec_sz = 0;
    if (magic == 0x10B) {
        /* OptionalHeader32 DataDirectory[4] = 24 + 96 + 4*8 = 152 */
        sec_off = rd32(pe + 152);
        sec_sz  = rd32(pe + 156);
    } else if (magic == 0x20B) {
        sec_off = rd32(pe + 168);
        sec_sz  = rd32(pe + 172);
    }
    if (sec_off > 0 && sec_sz > 0 && (uint64_t)sec_off < fsz && (uint64_t)sec_off + sec_sz <= fsz) {
        return (uint64_t)sec_off;
    }
    return fsz;
}

bool zl_zip_open(const char *path, ZlZipArchive *out) {
    if (!path || !out) return false;
    memset(out, 0, sizeof(*out));
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long end_pos = ftell(fp);
    if (end_pos < 22) {
        fclose(fp);
        return false;
    }
    uint64_t fsz = (uint64_t)end_pos;
    uint64_t scan_end = find_effective_zip_end(fp, fsz);
    uint64_t tail_sz = scan_end < 65560 ? scan_end : 65560;
    if (tail_sz < 22) {
        fclose(fp);
        return false;
    }

    uint8_t *tail = (uint8_t *)malloc((size_t)tail_sz);
    if (!tail) {
        fclose(fp);
        return false;
    }
    if (fseek(fp, (long)(scan_end - tail_sz), SEEK_SET) != 0 ||
        fread(tail, 1, (size_t)tail_sz, fp) != (size_t)tail_sz) {
        free(tail);
        fclose(fp);
        return false;
    }

    int64_t eocd_idx = -1;
    for (int64_t i = (int64_t)tail_sz - 22; i >= 0; --i) {
        if (tail[i] == 0x50 && tail[i + 1] == 0x4B && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
            uint16_t clen = rd16(tail + i + 20);
            if ((uint64_t)i + 22u + clen == tail_sz) {
                eocd_idx = i;
                break;
            }
        }
    }
    if (eocd_idx < 0) {
        free(tail);
        fclose(fp);
        return false;
    }

    uint16_t total_entries = rd16(tail + eocd_idx + 10);
    uint32_t cd_size = rd32(tail + eocd_idx + 12);
    uint32_t cd_off = rd32(tail + eocd_idx + 16);
    uint64_t eocd_abs = scan_end - tail_sz + (uint64_t)eocd_idx;
    free(tail);

    /* Account for self-extracting prefix or Authenticode offset if needed */
    if ((uint64_t)cd_off + cd_size > eocd_abs) {
        fclose(fp);
        return false;
    }
    uint64_t zip_base = eocd_abs - (uint64_t)cd_off - (uint64_t)cd_size;

    uint8_t *cd = (uint8_t *)malloc(cd_size ? cd_size : 1);
    if (!cd) {
        fclose(fp);
        return false;
    }
    if (cd_size > 0) {
        if (fseek(fp, (long)(zip_base + cd_off), SEEK_SET) != 0 ||
            fread(cd, 1, cd_size, fp) != cd_size) {
            free(cd);
            fclose(fp);
            return false;
        }
    }

    ZlZipEntry *entries = (ZlZipEntry *)calloc(total_entries ? total_entries : 1, sizeof(ZlZipEntry));
    if (!entries) {
        free(cd);
        fclose(fp);
        return false;
    }

    size_t pos = 0;
    size_t count = 0;
    while (pos + 46 <= cd_size && count < total_entries) {
        if (rd32(cd + pos) != 0x02014B50u) break;
        uint16_t method = rd16(cd + pos + 10);
        uint32_t crc    = rd32(cd + pos + 16);
        uint32_t csz    = rd32(cd + pos + 20);
        uint32_t usz    = rd32(cd + pos + 24);
        uint16_t nlen   = rd16(cd + pos + 28);
        uint16_t xlen   = rd16(cd + pos + 30);
        uint16_t clen   = rd16(cd + pos + 32);
        uint32_t lfh    = rd32(cd + pos + 42);
        if (pos + 46 + nlen + xlen + clen > cd_size) break;

        ZlZipEntry *e = &entries[count++];
        size_t copy_n = nlen < sizeof(e->name) - 1 ? nlen : sizeof(e->name) - 1;
        memcpy(e->name, cd + pos + 46, copy_n);
        e->name[copy_n] = '\0';
        for (size_t k = 0; e->name[k]; ++k) {
            if (e->name[k] == '\\') e->name[k] = '/';
        }
        e->method = method;
        e->crc32 = crc;
        e->comp_size = csz;
        e->uncomp_size = usz;
        e->lfh_offset = zip_base + (uint64_t)lfh;
        size_t nl = strlen(e->name);
        e->is_dir = (nl > 0 && e->name[nl - 1] == '/');
        pos += 46 + nlen + xlen + clen;
    }

    free(cd);
    out->fp = fp;
    out->file_size = fsz;
    out->entries = entries;
    out->count = count;
    return true;
}

void zl_zip_close(ZlZipArchive *z) {
    if (!z) return;
    if (z->fp) fclose(z->fp);
    free(z->entries);
    memset(z, 0, sizeof(*z));
}

bool zl_zip_extract_entry_mem(ZlZipArchive *z, const ZlZipEntry *e, uint8_t **out_buf, size_t *out_size) {
    if (!z || !z->fp || !e || !out_buf || !out_size) return false;
    *out_buf = NULL;
    *out_size = 0;
    if (e->is_dir) return false;
    if (e->uncomp_size > 256u * 1024u * 1024u) return false;

    uint8_t lfh[30];
    if (fseek(z->fp, (long)e->lfh_offset, SEEK_SET) != 0 ||
        fread(lfh, 1, sizeof(lfh), z->fp) != sizeof(lfh)) return false;
    if (rd32(lfh) != 0x04034B50u) return false;
    uint16_t nlen = rd16(lfh + 26);
    uint16_t xlen = rd16(lfh + 28);
    uint64_t data_off = e->lfh_offset + 30u + nlen + xlen;
    if (data_off + e->comp_size > z->file_size) return false;

    uint8_t *comp = (uint8_t *)malloc(e->comp_size ? e->comp_size : 1);
    if (!comp) return false;
    if (e->comp_size > 0) {
        if (fseek(z->fp, (long)data_off, SEEK_SET) != 0 ||
            fread(comp, 1, e->comp_size, z->fp) != e->comp_size) {
            free(comp);
            return false;
        }
    }

    uint8_t *out = (uint8_t *)malloc(e->uncomp_size ? e->uncomp_size : 1);
    if (!out) {
        free(comp);
        return false;
    }

    bool ok = false;
    if (e->method == 0) {
        if (e->comp_size == e->uncomp_size) {
            if (e->uncomp_size > 0) memcpy(out, comp, e->uncomp_size);
            ok = true;
        }
    } else if (e->method == 8) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        zs.next_in = comp;
        zs.avail_in = (uInt)e->comp_size;
        zs.next_out = out;
        zs.avail_out = (uInt)e->uncomp_size;
        if (inflateInit2(&zs, -MAX_WBITS) == Z_OK) {
            int rc = inflate(&zs, Z_FINISH);
            ok = (rc == Z_STREAM_END && zs.total_out == e->uncomp_size);
            inflateEnd(&zs);
        }
    }
    free(comp);

    if (ok && e->crc32 != 0) {
        uLong calc = crc32(0L, Z_NULL, 0);
        if (e->uncomp_size > 0) {
            calc = crc32(calc, out, (uInt)e->uncomp_size);
        }
        if ((uint32_t)calc != e->crc32) ok = false;
    }

    if (!ok) {
        free(out);
        return false;
    }
    *out_buf = out;
    *out_size = (size_t)e->uncomp_size;
    return true;
}

bool zl_zip_extract_all(ZlZipArchive *z, const char *dst_dir, const char *strip_prefix, bool overwrite) {
    if (!z || !dst_dir || !dst_dir[0]) return false;
    if (!zl_mkdir_p(dst_dir)) return false;

    size_t plen = strip_prefix ? strlen(strip_prefix) : 0;
    for (size_t i = 0; i < z->count; ++i) {
        const ZlZipEntry *e = &z->entries[i];
        const char *rel = e->name;
        if (plen > 0) {
            if (strncmp(rel, strip_prefix, plen) != 0) continue;
            rel += plen;
            while (*rel == '/') rel++;
        }
        if (!rel[0]) continue;
        char clean[512];
        snprintf(clean, sizeof(clean), "%s", rel);
        size_t cl = strlen(clean);
        while (cl > 0 && clean[cl - 1] == '/') clean[--cl] = '\0';
        if (!clean[0] || !zl_path_is_safe_rel(clean)) return false;

        char dst[ZL_PATH_MAX];
        zl_path_join(dst, sizeof(dst), dst_dir, clean);
        if (e->is_dir) {
            if (!zl_mkdir_p(dst)) return false;
            continue;
        }
        if (!overwrite && zl_file_exists(dst)) continue;

        uint8_t *buf = NULL;
        size_t bsz = 0;
        if (!zl_zip_extract_entry_mem(z, e, &buf, &bsz)) return false;
        bool w = zl_write_bytes(dst, buf, bsz);
        free(buf);
        if (!w) return false;
    }
    return true;
}
