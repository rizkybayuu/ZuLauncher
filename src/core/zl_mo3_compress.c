#define _POSIX_C_SOURCE 200809L
#include "zl_mo3_compress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

typedef struct {
    uint8_t *buf;
    size_t   cap;
    size_t   pos;
    uint32_t bitbuf;
    int      bitcnt;
} BitWriter;

static bool bw_reserve(BitWriter *bw, size_t need) {
    if (bw->pos + need <= bw->cap) return true;
    size_t ncap = bw->cap ? bw->cap * 2u : 4096u;
    while (ncap < bw->pos + need) ncap *= 2u;
    uint8_t *nb = (uint8_t *)realloc(bw->buf, ncap);
    if (!nb) return false;
    bw->buf = nb;
    bw->cap = ncap;
    return true;
}

static bool bw_write_bits(BitWriter *bw, uint32_t value, int nbits) {
    if (nbits <= 0) return true;
    uint32_t mask = (nbits >= 32) ? 0xFFFFFFFFu : ((1u << nbits) - 1u);
    value &= mask;
    while (nbits > 0) {
        int take = 32 - bw->bitcnt;
        if (take > nbits) take = nbits;
        bw->bitbuf |= (value << bw->bitcnt);
        bw->bitcnt += take;
        value >>= take;
        nbits -= take;
        while (bw->bitcnt >= 8) {
            if (!bw_reserve(bw, 1u)) return false;
            bw->buf[bw->pos++] = (uint8_t)(bw->bitbuf & 0xFFu);
            bw->bitbuf >>= 8;
            bw->bitcnt -= 8;
        }
    }
    return true;
}

static bool bw_flush(BitWriter *bw) {
    if (bw->bitcnt > 0) {
        if (!bw_reserve(bw, 1u)) return false;
        bw->buf[bw->pos++] = (uint8_t)(bw->bitbuf & 0xFFu);
        bw->bitbuf = 0;
        bw->bitcnt = 0;
    }
    return true;
}

/* Minimum safe IT215 bit-width to encode signed delta `v` without colliding with width-change escapes. */
static int min_safe_width_16(int32_t v) {
    for (int w = 1; w <= 16; ++w) {
        int32_t half = 1 << (w - 1);
        if (v < -half || v >= half) continue;
        if (w <= 6) {
            if (v == -half) continue; /* collides with 1<<(w-1) escape */
        } else {
            /* escape range in unsigned w-bit is [half - 8, half + 7]
             * -> signed: [half - 8, half - 1] and [-half, -half + 7] */
            if (v >= half - 8 || v <= -half + 7) continue;
        }
        return w;
    }
    return 17;
}

static int min_safe_width_8(int32_t v) {
    for (int w = 1; w <= 8; ++w) {
        int32_t half = 1 << (w - 1);
        if (v < -half || v >= half) continue;
        if (w <= 6) {
            if (v == -half) continue;
        } else {
            if (v >= half - 4 || v <= -half + 3) continue;
        }
        return w;
    }
    return 9;
}

static int escape_cost(int cur_w, int esc_bits) {
    if (cur_w <= 6) return cur_w + esc_bits;
    return cur_w;
}

static bool write_width_change(BitWriter *bw, int cur_w, int new_w, int max_w, int esc_bits) {
    uint32_t code = (uint32_t)(new_w - 1);
    if (new_w > cur_w) code--; /* decoder: w2 = bits + 1; if (w2 >= cur_w) w2++; */
    if (cur_w <= 6) {
        if (!bw_write_bits(bw, 1u << (cur_w - 1), cur_w)) return false;
        return bw_write_bits(bw, code, esc_bits);
    } else if (cur_w < max_w) {
        uint32_t half = (esc_bits == 4) ? 8u : 4u;
        uint32_t marker = (1u << (cur_w - 1)) - half + code;
        return bw_write_bits(bw, marker, cur_w);
    } else {
        uint32_t marker = (1u << (max_w - 1)) | code;
        return bw_write_bits(bw, marker, cur_w);
    }
}

/* Compress one mono channel of PCM frames (already signed) into IT215 blocks.
 * Appends uint16_t-prefixed blocks directly into `out`. */
static bool compress_channel_it215(
    const uint8_t *pcm,
    uint32_t nframes,
    bool is_16bit,
    BitWriter *out
) {
    const uint32_t max_blk = is_16bit ? 0x4000u : 0x8000u;
    const int max_w = is_16bit ? 17 : 9;
    const int esc_bits = is_16bit ? 4 : 3;

    int32_t *deltas = (int32_t *)malloc((size_t)max_blk * sizeof(int32_t));
    uint8_t *widths = (uint8_t *)malloc((size_t)max_blk);
    if (!deltas || !widths) {
        free(deltas);
        free(widths);
        return false;
    }

    uint32_t off = 0;
    bool ok = true;
    while (off < nframes && ok) {
        uint32_t cnt = nframes - off;
        if (cnt > max_blk) cnt = max_blk;

        /* IT215 double-delta transform (wrapping 16-bit or 8-bit) */
        int32_t prev1 = 0, prev2 = 0;
        for (uint32_t i = 0; i < cnt; ++i) {
            int32_t s;
            if (is_16bit) {
                s = (int16_t)rd_u16(pcm + (size_t)(off + i) * 2u);
                int32_t d1 = (int16_t)(s - prev1);
                prev1 = s;
                int32_t d2 = (int16_t)(d1 - prev2);
                prev2 = d1;
                deltas[i] = d2;
                widths[i] = (uint8_t)min_safe_width_16(d2);
            } else {
                s = (int8_t)pcm[off + i];
                int32_t d1 = (int8_t)(s - prev1);
                prev1 = s;
                int32_t d2 = (int8_t)(d1 - prev2);
                prev2 = d1;
                deltas[i] = d2;
                widths[i] = (uint8_t)min_safe_width_8(d2);
            }
        }

        BitWriter blk = {0};
        if (!bw_reserve(&blk, (size_t)cnt * (is_16bit ? 2u : 1u) + 256u)) {
            ok = false;
            break;
        }

        int cur_w = max_w;
        uint32_t i = 0;
        while (i < cnt && ok) {
            /* Look ahead up to 16 samples to pick a good width */
            int best_w = widths[i];
            if (best_w < cur_w) {
                int saved = 0;
                uint32_t lim = i + 32u;
                if (lim > cnt) lim = cnt;
                int max_seen = widths[i];
                for (uint32_t j = i; j < lim; ++j) {
                    if (widths[j] > max_seen) {
                        max_seen = widths[j];
                        if (max_seen >= cur_w) break;
                    }
                    saved += (cur_w - max_seen);
                }
                int cost = escape_cost(cur_w, esc_bits);
                /* Pick the lowest width that fits at least the next few samples profitably */
                int run_w = widths[i];
                uint32_t run_end = i + 1u;
                while (run_end < lim && widths[run_end] <= run_w) run_end++;
                int run_saved = (int)(run_end - i) * (cur_w - run_w);
                if (run_saved > cost) {
                    best_w = run_w;
                } else if (saved > cost && max_seen < cur_w) {
                    best_w = max_seen;
                } else {
                    best_w = cur_w;
                }
            } else if (best_w > cur_w) {
                /* Must widen to fit deltas[i]; consider widening further if next few samples need more */
                uint32_t lim = i + 8u;
                if (lim > cnt) lim = cnt;
                int w_hi = best_w;
                for (uint32_t j = i + 1u; j < lim; ++j) {
                    if (widths[j] > w_hi) w_hi = widths[j];
                }
                if (w_hi > best_w) best_w = w_hi;
            }

            if (best_w != cur_w) {
                ok = write_width_change(&blk, cur_w, best_w, max_w, esc_bits);
                cur_w = best_w;
            }
            if (ok) {
                /* When cur_w == max_w (17 for 16-bit, 9 for 8-bit), clear the top escape bit
                 * so negative deltas never set bit 16 (0x10000) / bit 8 (0x100). */
                uint32_t raw_val = (cur_w == max_w)
                    ? ((uint32_t)deltas[i] & ((1u << (max_w - 1)) - 1u))
                    : (uint32_t)deltas[i];
                ok = bw_write_bits(&blk, raw_val, cur_w);
            }
            i++;
        }

        if (ok) ok = bw_flush(&blk);
        if (ok) {
            if (blk.pos > 0xFFFFu) {
                ok = false;
            } else {
                uint8_t hdr[2];
                wr_u16(hdr, (uint16_t)blk.pos);
                if (!bw_reserve(out, 2u + blk.pos)) {
                    ok = false;
                } else {
                    memcpy(out->buf + out->pos, hdr, 2u);
                    out->pos += 2u;
                    memcpy(out->buf + out->pos, blk.buf, blk.pos);
                    out->pos += blk.pos;
                }
            }
        }
        free(blk.buf);
        off += cnt;
    }

    free(deltas);
    free(widths);
    return ok;
}

typedef struct {
    uint32_t smp_hdr_off;
    uint32_t old_data_off;
    uint32_t old_data_len;
    bool     will_compress;
    bool     is_16bit;
    bool     is_stereo;
    bool     is_signed;
    uint32_t length;
    uint8_t *new_data;
    size_t   new_len;
} SmpJob;

bool zl_mo3_compress_file_in_place(
    const char *mo3_path,
    ZlMo3CompressStats *out_stats,
    zl_log_fn logger,
    void *log_ctx
) {
    if (out_stats) memset(out_stats, 0, sizeof(*out_stats));
    if (!mo3_path || !mo3_path[0]) return false;

    FILE *fp = fopen(mo3_path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    rewind(fp);
    if (fsz < 192) {
        fclose(fp);
        if (out_stats) out_stats->not_it_format = true;
        return false;
    }
    if (out_stats) out_stats->orig_size = (uint64_t)fsz;

    uint8_t magic[4] = {0};
    if (fread(magic, 1, 4, fp) != 4) {
        fclose(fp);
        return false;
    }
    if (memcmp(magic, "MO3\0", 4) == 0 || memcmp(magic, "MO3", 3) == 0) {
        fclose(fp);
        if (out_stats) {
            out_stats->already_compressed = true;
            out_stats->new_size = (uint64_t)fsz;
        }
        return true;
    }
    if (memcmp(magic, "IMPM", 4) != 0) {
        fclose(fp);
        if (out_stats) out_stats->not_it_format = true;
        return false;
    }

    rewind(fp);
    uint8_t *raw = (uint8_t *)malloc((size_t)fsz);
    if (!raw) {
        fclose(fp);
        return false;
    }
    if (fread(raw, 1, (size_t)fsz, fp) != (size_t)fsz) {
        free(raw);
        fclose(fp);
        return false;
    }
    fclose(fp);

    uint16_t ordnum = rd_u16(raw + 32);
    uint16_t insnum = rd_u16(raw + 34);
    uint16_t smpnum = rd_u16(raw + 36);
    size_t smp_tbl_off = 192u + (size_t)ordnum + (size_t)insnum * 4u;
    if (smpnum == 0 || smp_tbl_off + (size_t)smpnum * 4u > (size_t)fsz) {
        free(raw);
        if (out_stats) {
            out_stats->already_compressed = true;
            out_stats->new_size = (uint64_t)fsz;
        }
        return true;
    }

    SmpJob *jobs = (SmpJob *)calloc((size_t)smpnum, sizeof(SmpJob));
    if (!jobs) {
        free(raw);
        return false;
    }

    uint32_t min_smp_data_off = (uint32_t)fsz;
    uint32_t max_smp_data_end = 0;
    int to_compress = 0;
    for (uint16_t i = 0; i < smpnum; ++i) {
        uint32_t soff = rd_u32(raw + smp_tbl_off + (size_t)i * 4u);
        if (soff + 80u > (size_t)fsz || memcmp(raw + soff, "IMPS", 4) != 0) continue;
        uint8_t flags = raw[soff + 18];
        uint8_t cvt   = raw[soff + 46];
        uint32_t len  = rd_u32(raw + soff + 48);
        uint32_t doff = rd_u32(raw + soff + 72);
        if (!(flags & 0x01u) || len == 0 || doff == 0 || doff >= (uint32_t)fsz) continue;

        jobs[i].smp_hdr_off = soff;
        jobs[i].old_data_off = doff;
        jobs[i].is_16bit = (flags & 0x02u) != 0;
        jobs[i].is_stereo = (flags & 0x04u) != 0;
        jobs[i].is_signed = (cvt & 0x01u) != 0;
        jobs[i].length = len;
        if (doff < min_smp_data_off) min_smp_data_off = doff;

        if (!(flags & 0x08u)) {
            uint64_t bytes = (uint64_t)len * (jobs[i].is_16bit ? 2u : 1u) * (jobs[i].is_stereo ? 2u : 1u);
            if ((uint64_t)doff + bytes <= (uint64_t)fsz) {
                jobs[i].old_data_len = (uint32_t)bytes;
                jobs[i].will_compress = true;
                to_compress++;
                if ((uint32_t)(doff + bytes) > max_smp_data_end) {
                    max_smp_data_end = (uint32_t)(doff + bytes);
                }
            }
        }
    }
    if (max_smp_data_end < min_smp_data_off || max_smp_data_end > (uint32_t)fsz) {
        max_smp_data_end = (uint32_t)fsz;
    }

    if (to_compress == 0) {
        free(jobs);
        free(raw);
        if (out_stats) {
            out_stats->already_compressed = true;
            out_stats->new_size = (uint64_t)fsz;
        }
        return true;
    }

    if (logger) {
        char msg[256];
        snprintf(msg, sizeof(msg), "[COMPRESS] Compressing %d uncompressed sample(s) in %s (%.1f MB)...",
                 to_compress, zl_path_basename(mo3_path), (double)fsz / 1048576.0);
        logger(msg, log_ctx);
    }

    int compressed_cnt = 0;
    bool ok = true;
    for (uint16_t i = 0; i < smpnum && ok; ++i) {
        if (!jobs[i].will_compress) continue;
        uint32_t ch_bytes = jobs[i].length * (jobs[i].is_16bit ? 2u : 1u);
        const uint8_t *src = raw + jobs[i].old_data_off;
        uint8_t *signed_tmp = NULL;
        if (!jobs[i].is_signed) {
            signed_tmp = (uint8_t *)malloc(jobs[i].old_data_len);
            if (!signed_tmp) { ok = false; break; }
            if (jobs[i].is_16bit) {
                for (uint32_t k = 0; k < jobs[i].old_data_len / 2u; ++k) {
                    uint16_t u = rd_u16(src + (size_t)k * 2u);
                    wr_u16(signed_tmp + (size_t)k * 2u, (uint16_t)(u ^ 0x8000u));
                }
            } else {
                for (uint32_t k = 0; k < jobs[i].old_data_len; ++k) {
                    signed_tmp[k] = (uint8_t)(src[k] ^ 0x80u);
                }
            }
            src = signed_tmp;
        }

        BitWriter cw = {0};
        ok = compress_channel_it215(src, jobs[i].length, jobs[i].is_16bit, &cw);
        if (ok && jobs[i].is_stereo) {
            ok = compress_channel_it215(src + ch_bytes, jobs[i].length, jobs[i].is_16bit, &cw);
        }
        free(signed_tmp);
        if (ok && cw.pos < jobs[i].old_data_len) {
            jobs[i].new_data = cw.buf;
            jobs[i].new_len = cw.pos;
            compressed_cnt++;
        } else {
            free(cw.buf);
            jobs[i].will_compress = false;
        }
    }

    if (!ok || compressed_cnt == 0) {
        for (uint16_t i = 0; i < smpnum; ++i) free(jobs[i].new_data);
        free(jobs);
        free(raw);
        if (out_stats) out_stats->new_size = (uint64_t)fsz;
        return ok;
    }

    /* Keep header cmwt untouched so OpenMPT/BASS preserve exact original mix-volume quirks. */

    /* Write output file: header/orders/instruments/patterns/sample-headers up to min_smp_data_off,
     * followed sequentially by all sample payloads. */
    char tmp_path[ZL_PATH_MAX + 8];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", mo3_path);
    FILE *out = fopen(tmp_path, "wb");
    if (!out) {
        for (uint16_t i = 0; i < smpnum; ++i) free(jobs[i].new_data);
        free(jobs);
        free(raw);
        return false;
    }

    /* First compute new offsets so we can patch sample headers before writing prefix */
    uint32_t cur_off = min_smp_data_off;
    for (uint16_t i = 0; i < smpnum; ++i) {
        if (jobs[i].smp_hdr_off == 0) continue;
        if (jobs[i].will_compress && jobs[i].new_data) {
            wr_u32(raw + jobs[i].smp_hdr_off + 72, cur_off);
            raw[jobs[i].smp_hdr_off + 18] |= 0x08u; /* IT compressed flag */
            raw[jobs[i].smp_hdr_off + 46] |= 0x05u; /* signed (0x01) + IT215 delta (0x04) */
            cur_off += (uint32_t)jobs[i].new_len;
        } else {
            /* Keep already-compressed or incompressible samples verbatim at their new offset */
            uint32_t next_off = (uint32_t)fsz;
            for (uint16_t j = 0; j < smpnum; ++j) {
                if (jobs[j].smp_hdr_off != 0 && jobs[j].old_data_off > jobs[i].old_data_off &&
                    jobs[j].old_data_off < next_off) {
                    next_off = jobs[j].old_data_off;
                }
            }
            uint32_t verbatim_len = (next_off > jobs[i].old_data_off) ? (next_off - jobs[i].old_data_off) : 0;
            wr_u32(raw + jobs[i].smp_hdr_off + 72, cur_off);
            jobs[i].new_len = verbatim_len;
            cur_off += verbatim_len;
        }
    }

    bool wr_ok = (fwrite(raw, 1, min_smp_data_off, out) == min_smp_data_off);
    for (uint16_t i = 0; i < smpnum && wr_ok; ++i) {
        if (jobs[i].smp_hdr_off == 0) continue;
        if (jobs[i].will_compress && jobs[i].new_data) {
            wr_ok = (fwrite(jobs[i].new_data, 1, jobs[i].new_len, out) == jobs[i].new_len);
        } else if (jobs[i].new_len > 0) {
            wr_ok = (fwrite(raw + jobs[i].old_data_off, 1, jobs[i].new_len, out) == jobs[i].new_len);
        }
    }
    /* Preserve trailing OpenMPT extension chunks (STPM/XTPM/AUTH/.APS pre-amp, etc.) verbatim */
    if (wr_ok && max_smp_data_end < (uint32_t)fsz) {
        size_t tail_len = (size_t)((uint32_t)fsz - max_smp_data_end);
        wr_ok = (fwrite(raw + max_smp_data_end, 1, tail_len, out) == tail_len);
        cur_off += (uint32_t)tail_len;
    }
    if (fclose(out) != 0) wr_ok = false;

    for (uint16_t i = 0; i < smpnum; ++i) free(jobs[i].new_data);
    free(jobs);
    free(raw);

    if (!wr_ok || (uint64_t)cur_off >= (uint64_t)fsz) {
        zl_remove_file(tmp_path);
        if (out_stats) out_stats->new_size = (uint64_t)fsz;
        return wr_ok;
    }

    if (!zl_rename_path(tmp_path, mo3_path)) {
        zl_remove_file(tmp_path);
        return false;
    }

    if (out_stats) {
        out_stats->new_size = (uint64_t)cur_off;
        out_stats->samples_compressed = compressed_cnt;
    }
    if (logger) {
        char msg[256];
        snprintf(msg, sizeof(msg), "[COMPRESS] Compressed %s: %.1f MB -> %.1f MB (saved %.0f%%, lossless IT215).",
                 zl_path_basename(mo3_path),
                 (double)fsz / 1048576.0,
                 (double)cur_off / 1048576.0,
                 100.0 * (1.0 - (double)cur_off / (double)fsz));
        logger(msg, log_ctx);
    }
    return true;
}
