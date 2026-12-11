#include "zc_ico_extract.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void print_usage(const char *argv0) {
    fprintf(stderr,
            "Usage:\n"
            "  %s --ico <input.ico> <out.png> [desired_size]\n"
            "  %s --pe <input.exe> <out.png> [desired_size]\n"
            "  %s --pad-adaptive <in_rgba.png> <out_fg.png>\n",
            argv0, argv0, argv0);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static int write_png_chunk(FILE *f, const char tag[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8];
    write_be32(hdr, len);
    memcpy(hdr + 4, tag, 4);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) return -1;
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)tag, 4);
    if (len > 0) crc = crc32(crc, (const Bytef *)data, len);
    uint8_t crc_buf[4];
    write_be32(crc_buf, (uint32_t)crc);
    if (fwrite(crc_buf, 1, 4, f) != 4) return -1;
    return 0;
}

static int pad_adaptive_png(const char *in_path, const char *out_path) {
    FILE *fi = fopen(in_path, "rb");
    if (!fi) {
        fprintf(stderr, "ERROR: cannot open %s\n", in_path);
        return 1;
    }
    fseek(fi, 0, SEEK_END);
    long fsz = ftell(fi);
    fseek(fi, 0, SEEK_SET);
    if (fsz < 33) {
        fclose(fi);
        return 2;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf) {
        fclose(fi);
        return 3;
    }
    if (fread(buf, 1, (size_t)fsz, fi) != (size_t)fsz) {
        free(buf);
        fclose(fi);
        return 4;
    }
    fclose(fi);

    static const uint8_t kSig[8] = {0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A};
    if (memcmp(buf, kSig, 8) != 0) {
        free(buf);
        return 5;
    }

    uint32_t w = 0, h = 0;
    uint8_t bit_depth = 0, color_type = 0;
    uint8_t *idat_cat = NULL;
    size_t idat_len = 0;

    size_t pos = 8;
    while (pos + 12 <= (size_t)fsz) {
        uint32_t clen = read_be32(buf + pos);
        const char *ctag = (const char *)(buf + pos + 4);
        if (pos + 12 + clen > (size_t)fsz) break;
        const uint8_t *cdata = buf + pos + 8;

        if (memcmp(ctag, "IHDR", 4) == 0 && clen >= 13) {
            w = read_be32(cdata);
            h = read_be32(cdata + 4);
            bit_depth = cdata[8];
            color_type = cdata[9];
        } else if (memcmp(ctag, "IDAT", 4) == 0 && clen > 0) {
            uint8_t *nb = (uint8_t *)realloc(idat_cat, idat_len + clen);
            if (!nb) {
                free(idat_cat);
                free(buf);
                return 6;
            }
            idat_cat = nb;
            memcpy(idat_cat + idat_len, cdata, clen);
            idat_len += clen;
        } else if (memcmp(ctag, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (size_t)clen;
    }
    free(buf);

    if (w == 0 || h == 0 || bit_depth != 8 || color_type != 6 || !idat_cat) {
        fprintf(stderr, "ERROR: expected 8-bit RGBA PNG (%ux%u depth=%u type=%u)\n",
                w, h, bit_depth, color_type);
        free(idat_cat);
        return 7;
    }

    uLongf raw_len = (uLongf)(h * (1 + w * 4));
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw) {
        free(idat_cat);
        return 8;
    }
    if (uncompress(raw, &raw_len, idat_cat, (uLong)idat_len) != Z_OK) {
        free(raw);
        free(idat_cat);
        return 9;
    }
    free(idat_cat);

    /* Unfilter scanlines in-place (filters 0..4) */
    uint32_t stride = w * 4;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t *row = raw + y * (1 + stride);
        uint8_t ftype = row[0];
        uint8_t *px = row + 1;
        const uint8_t *prev = (y > 0) ? (raw + (y - 1) * (1 + stride) + 1) : NULL;
        for (uint32_t x = 0; x < stride; ++x) {
            uint8_t a = (x >= 4) ? px[x - 4] : 0;
            uint8_t b = prev ? prev[x] : 0;
            uint8_t c = (prev && x >= 4) ? prev[x - 4] : 0;
            switch (ftype) {
                case 0: break;
                case 1: px[x] = (uint8_t)(px[x] + a); break;
                case 2: px[x] = (uint8_t)(px[x] + b); break;
                case 3: px[x] = (uint8_t)(px[x] + ((uint32_t)a + (uint32_t)b) / 2); break;
                case 4: {
                    int p = (int)a + (int)b - (int)c;
                    int pa = abs(p - (int)a);
                    int pb = abs(p - (int)b);
                    int pc = abs(p - (int)c);
                    uint8_t pr = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    px[x] = (uint8_t)(px[x] + pr);
                    break;
                }
                default: break;
            }
        }
        row[0] = 0;
    }

    uint32_t nw = (w * 3 + 1) / 2;
    uint32_t nh = (h * 3 + 1) / 2;
    if (nw < 108) nw = 108;
    if (nh < 108) nh = 108;
    uint32_t off_x = (nw - w) / 2;
    uint32_t off_y = (nh - h) / 2;

    size_t out_raw_len = (size_t)nh * (1 + (size_t)nw * 4);
    uint8_t *out_raw = (uint8_t *)calloc(1, out_raw_len);
    if (!out_raw) {
        free(raw);
        return 10;
    }
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t *src_px = raw + y * (1 + stride) + 1;
        uint8_t *dst_px = out_raw + (off_y + y) * (1 + nw * 4) + 1 + off_x * 4;
        memcpy(dst_px, src_px, stride);
    }
    free(raw);

    uLongf comp_bound = compressBound((uLong)out_raw_len);
    uint8_t *comp = (uint8_t *)malloc(comp_bound);
    if (!comp) {
        free(out_raw);
        return 11;
    }
    uLongf comp_len = comp_bound;
    if (compress2(comp, &comp_len, out_raw, (uLong)out_raw_len, 6) != Z_OK) {
        free(comp);
        free(out_raw);
        return 12;
    }
    free(out_raw);

    FILE *fo = fopen(out_path, "wb");
    if (!fo) {
        free(comp);
        return 13;
    }
    fwrite(kSig, 1, 8, fo);
    uint8_t ihdr[13];
    write_be32(ihdr, nw);
    write_be32(ihdr + 4, nh);
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    write_png_chunk(fo, "IHDR", ihdr, 13);
    write_png_chunk(fo, "IDAT", comp, (uint32_t)comp_len);
    write_png_chunk(fo, "IEND", NULL, 0);
    fclose(fo);
    free(comp);

    printf("Padded adaptive foreground %ux%u -> %ux%u (offset %u,%u) -> %s\n",
           w, h, nw, nh, off_x, off_y, out_path);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        print_usage(argv[0]);
        return 1;
    }

    const char *mode = argv[1];
    if (strcmp(mode, "--pad-adaptive") == 0) {
        return pad_adaptive_png(argv[2], argv[3]);
    }

    const char *in_path = argv[2];
    const char *out_path = argv[3];
    uint32_t desired = (argc >= 5) ? (uint32_t)strtoul(argv[4], NULL, 10) : 0u;

    ZcExtractedPngInfo info = {0};
    int rc = -99;
    if (strcmp(mode, "--ico") == 0) {
        rc = zc_ico_file_to_png(in_path, out_path, desired, &info);
    } else if (strcmp(mode, "--pe") == 0) {
        rc = zc_pe_icon_to_png(in_path, out_path, desired, &info);
    } else {
        print_usage(argv[0]);
        return 1;
    }

    if (rc != 0) {
        fprintf(stderr, "ERROR: icon extraction failed (rc=%d) for %s\n", rc, in_path);
        return 2;
    }

    printf("%ux%u (%ubpp, %zu bytes) -> %s\n",
           info.width, info.height, info.bit_count, info.png_bytes, out_path);
    return 0;
}
