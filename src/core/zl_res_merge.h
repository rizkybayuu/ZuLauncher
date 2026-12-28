#ifndef ZL_RES_MERGE_H
#define ZL_RES_MERGE_H

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZL_RM_MAX_FILE_BYTES (4u * 1024u * 1024u)

static inline int zl_rm_stricmp(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static inline int zl_rm_strnicmp(const char *a, const char *b, size_t n) {
    if (!a) a = "";
    if (!b) b = "";
    for (size_t i = 0; i < n; ++i) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        if (ca == 0) return 0;
    }
    return 0;
}

static inline char *zl_rm_strdup_span(const char *s, size_t len) {
    char *p = (char *)malloc(len + 1u);
    if (!p) return NULL;
    if (len > 0) memcpy(p, s, len);
    p[len] = '\0';
    return p;
}

static inline bool zl_rm_tag_is(const char *lt, const char *end, const char *name) {
    size_t nl = strlen(name);
    if ((size_t)(end - lt) < nl + 1u) return false;
    if (lt[0] != '<') return false;
    if (zl_rm_strnicmp(lt + 1, name, nl) != 0) return false;
    char ch = lt[1 + nl];
    return isspace((unsigned char)ch) || ch == '/' || ch == '>';
}

static inline bool zl_rm_extract_attr(const char *tag, size_t tag_len, const char *attr,
                                      char *out, size_t out_cap) {
    if (!tag || !attr || !out || out_cap == 0) return false;
    out[0] = '\0';
    size_t alen = strlen(attr);
    const char *p = tag;
    const char *end = tag + tag_len;
    if (p < end && *p == '<') p++;
    /* Skip tag name */
    while (p < end && !isspace((unsigned char)*p) && *p != '>' && *p != '/') p++;
    while (p < end) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p >= end || *p == '>' || *p == '/') break;
        const char *ns = p;
        while (p < end && !isspace((unsigned char)*p) && *p != '=' && *p != '>' && *p != '/') p++;
        size_t nlen = (size_t)(p - ns);
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p < end && *p == '=') {
            p++;
            while (p < end && isspace((unsigned char)*p)) p++;
            const char *vs = p;
            const char *ve = p;
            if (p < end && (*p == '"' || *p == '\'')) {
                char q = *p++;
                vs = p;
                while (p < end && *p != q) p++;
                ve = p;
                if (p < end && *p == q) p++;
            } else {
                while (p < end && !isspace((unsigned char)*p) && *p != '>' && *p != '/') p++;
                ve = p;
            }
            if (nlen == alen && zl_rm_strnicmp(ns, attr, alen) == 0) {
                size_t vlen = (size_t)(ve - vs);
                if (vlen >= out_cap) vlen = out_cap - 1u;
                if (vlen > 0) memcpy(out, vs, vlen);
                out[vlen] = '\0';
                return true;
            }
        } else if (p < end) {
            p++;
        }
    }
    return false;
}

static inline char *zl_rm_inject_requires(const char *raw_tag, const char *req_val) {
    if (!raw_tag) return NULL;
    size_t len = strlen(raw_tag);
    if (!req_val || !req_val[0]) return zl_rm_strdup_span(raw_tag, len);
    char existing[256];
    if (zl_rm_extract_attr(raw_tag, len, "requires", existing, sizeof(existing)) && existing[0]) {
        return zl_rm_strdup_span(raw_tag, len);
    }
    const char *close_pos = NULL;
    if (len >= 2) {
        const char *p = raw_tag + len - 1;
        while (p > raw_tag && isspace((unsigned char)*p)) p--;
        if (*p == '>') {
            const char *q = p - 1;
            while (q > raw_tag && isspace((unsigned char)*q)) q--;
            close_pos = (*q == '/') ? q : p;
        }
    }
    if (!close_pos) return zl_rm_strdup_span(raw_tag, len);
    size_t prefix_len = (size_t)(close_pos - raw_tag);
    while (prefix_len > 0 && isspace((unsigned char)raw_tag[prefix_len - 1])) prefix_len--;
    size_t suffix_len = len - (size_t)(close_pos - raw_tag);
    size_t rlen = strlen(req_val);
    size_t out_cap = prefix_len + 13u + rlen + 2u + suffix_len + 1u;
    char *out = (char *)malloc(out_cap);
    if (!out) return NULL;
    size_t o = 0;
    memcpy(out + o, raw_tag, prefix_len);
    o += prefix_len;
    memcpy(out + o, " requires=\"", 11);
    o += 11;
    memcpy(out + o, req_val, rlen);
    o += rlen;
    out[o++] = '"';
    out[o++] = ' ';
    memcpy(out + o, close_pos, suffix_len);
    o += suffix_len;
    out[o] = '\0';
    return out;
}

typedef struct {
    char *id;
    char *raw_tag;
    char *setdef_raw;
    char *inherited_req;
} ZlRmEntry;

typedef struct {
    char      *id;
    char      *requires;
    bool       has_req;
    ZlRmEntry *entries;
    size_t     entry_count;
    size_t     entry_cap;
} ZlRmGroup;

typedef struct {
    ZlRmGroup *groups;
    size_t     count;
    size_t     cap;
} ZlRmDoc;

static inline void zl_rm_doc_free(ZlRmDoc *doc) {
    if (!doc) return;
    for (size_t g = 0; g < doc->count; ++g) {
        ZlRmGroup *grp = &doc->groups[g];
        free(grp->id);
        free(grp->requires);
        for (size_t e = 0; e < grp->entry_count; ++e) {
            free(grp->entries[e].id);
            free(grp->entries[e].raw_tag);
            free(grp->entries[e].setdef_raw);
            free(grp->entries[e].inherited_req);
        }
        free(grp->entries);
    }
    free(doc->groups);
    doc->groups = NULL;
    doc->count = 0;
    doc->cap = 0;
}

static inline ZlRmGroup *zl_rm_find_or_add_group(ZlRmDoc *doc, const char *id, const char *req, bool *out_created) {
    if (out_created) *out_created = false;
    for (size_t i = 0; i < doc->count; ++i) {
        if (zl_rm_stricmp(doc->groups[i].id, id) == 0) {
            return &doc->groups[i];
        }
    }
    if (doc->count >= doc->cap) {
        size_t ncap = doc->cap ? doc->cap * 2u : 8u;
        ZlRmGroup *ng = (ZlRmGroup *)realloc(doc->groups, ncap * sizeof(ZlRmGroup));
        if (!ng) return NULL;
        doc->groups = ng;
        doc->cap = ncap;
    }
    ZlRmGroup *g = &doc->groups[doc->count++];
    memset(g, 0, sizeof(*g));
    g->id = zl_rm_strdup_span(id ? id : "", id ? strlen(id) : 0);
    g->requires = zl_rm_strdup_span(req ? req : "", req ? strlen(req) : 0);
    g->has_req = (req && req[0] != '\0');
    if (out_created) *out_created = true;
    return g;
}

static inline bool zl_rm_group_push_or_replace(ZlRmGroup *grp, const char *id, const char *raw_tag,
                                               const char *setdef_raw, const char *inherited_req,
                                               bool allow_replace) {
    if (allow_replace && id && id[0]) {
        for (size_t i = 0; i < grp->entry_count; ++i) {
            if (grp->entries[i].id && zl_rm_stricmp(grp->entries[i].id, id) == 0) {
                /* Remove old slot and append new entry at end so Mod overlay order
                 * (e.g. BLUE_BALL..WHITE_BALL, BLACK_BALL alias="BALL_END") stays contiguous. */
                free(grp->entries[i].id);
                free(grp->entries[i].raw_tag);
                free(grp->entries[i].setdef_raw);
                free(grp->entries[i].inherited_req);
                if (i + 1u < grp->entry_count) {
                    memmove(&grp->entries[i], &grp->entries[i + 1u],
                            (grp->entry_count - i - 1u) * sizeof(ZlRmEntry));
                }
                grp->entry_count--;
                break;
            }
        }
    }
    if (grp->entry_count >= grp->entry_cap) {
        size_t ncap = grp->entry_cap ? grp->entry_cap * 2u : 16u;
        ZlRmEntry *ne = (ZlRmEntry *)realloc(grp->entries, ncap * sizeof(ZlRmEntry));
        if (!ne) return false;
        grp->entries = ne;
        grp->entry_cap = ncap;
    }
    ZlRmEntry *e = &grp->entries[grp->entry_count++];
    e->id = zl_rm_strdup_span(id ? id : "", id ? strlen(id) : 0);
    e->raw_tag = zl_rm_strdup_span(raw_tag, strlen(raw_tag));
    e->setdef_raw = (setdef_raw && setdef_raw[0]) ? zl_rm_strdup_span(setdef_raw, strlen(setdef_raw)) : NULL;
    e->inherited_req = (inherited_req && inherited_req[0]) ? zl_rm_strdup_span(inherited_req, strlen(inherited_req)) : NULL;
    return e->id && e->raw_tag;
}

static inline bool zl_rm_parse_into_doc(ZlRmDoc *doc, const char *xml, size_t xml_len,
                                        bool allow_replace, int filter_mode) {
    /* filter_mode: 0 = keep all, 1 = strip MM_BUTTON*, 2 = keep ONLY MM_BUTTON* */
    if (!doc || !xml || xml_len == 0) return true;
    const char *p = xml;
    const char *end = xml + xml_len;

    ZlRmGroup *cur_grp = NULL;
    char cur_grp_req[256] = {0};
    char cur_setdef[512] = {0};
    bool propagate_mode = false;

    while (p < end) {
        const char *lt = (const char *)memchr(p, '<', (size_t)(end - p));
        if (!lt) break;
        if ((size_t)(end - lt) >= 4 && memcmp(lt, "<!--", 4) == 0) {
            const char *ce = lt + 4;
            const char *found = NULL;
            while (ce + 2 < end) {
                if (ce[0] == '-' && ce[1] == '-' && ce[2] == '>') { found = ce + 3; break; }
                ce++;
            }
            p = found ? found : end;
            continue;
        }
        const char *gt = (const char *)memchr(lt + 1, '>', (size_t)(end - (lt + 1)));
        if (!gt) break;
        size_t tlen = (size_t)(gt - lt + 1);

        if (tlen >= 12 && zl_rm_strnicmp(lt, "</Resources", 11) == 0) {
            cur_grp = NULL;
            cur_grp_req[0] = '\0';
            cur_setdef[0] = '\0';
            propagate_mode = false;
            p = gt + 1;
            continue;
        }

        if (zl_rm_tag_is(lt, gt + 1, "Resources")) {
            char gid[128] = {0};
            char greq[256] = {0};
            zl_rm_extract_attr(lt, tlen, "id", gid, sizeof(gid));
            zl_rm_extract_attr(lt, tlen, "requires", greq, sizeof(greq));
            bool created = false;
            ZlRmGroup *g = zl_rm_find_or_add_group(doc, gid, greq, &created);
            if (!g) return false;
            cur_grp = g;
            snprintf(cur_grp_req, sizeof(cur_grp_req), "%s", greq);
            cur_setdef[0] = '\0';
            propagate_mode = false;
            if (!created) {
                const char *existing_req = g->requires ? g->requires : "";
                if (zl_rm_stricmp(existing_req, greq) != 0) {
                    /* Push existing group-level requires onto existing children */
                    if (existing_req[0]) {
                        for (size_t i = 0; i < g->entry_count; ++i) {
                            char own_req[256];
                            if (!zl_rm_extract_attr(g->entries[i].raw_tag, strlen(g->entries[i].raw_tag),
                                                    "requires", own_req, sizeof(own_req)) || !own_req[0]) {
                                char *patched = zl_rm_inject_requires(g->entries[i].raw_tag, existing_req);
                                if (patched) {
                                    free(g->entries[i].raw_tag);
                                    g->entries[i].raw_tag = patched;
                                }
                            }
                        }
                    }
                    free(g->requires);
                    g->requires = zl_rm_strdup_span("", 0);
                    g->has_req = false;
                    propagate_mode = (greq[0] != '\0');
                }
            }
            /* Check self-closing <Resources ... /> */
            const char *q = gt - 1;
            while (q > lt && isspace((unsigned char)*q)) q--;
            if (*q == '/') {
                cur_grp = NULL;
                cur_grp_req[0] = '\0';
                propagate_mode = false;
            }
            p = gt + 1;
            continue;
        }

        if (cur_grp && zl_rm_tag_is(lt, gt + 1, "SetDefaults")) {
            size_t cl = tlen < sizeof(cur_setdef) - 1u ? tlen : sizeof(cur_setdef) - 1u;
            memcpy(cur_setdef, lt, cl);
            cur_setdef[cl] = '\0';
            p = gt + 1;
            continue;
        }

        if (cur_grp && (zl_rm_tag_is(lt, gt + 1, "Image") ||
                        zl_rm_tag_is(lt, gt + 1, "Sound") ||
                        zl_rm_tag_is(lt, gt + 1, "Font"))) {
            char eid[128] = {0};
            zl_rm_extract_attr(lt, tlen, "id", eid, sizeof(eid));
            bool is_mmbtn = (zl_rm_tag_is(lt, gt + 1, "Image") &&
                             (zl_rm_stricmp(eid, "MM_BUTTON") == 0 ||
                              zl_rm_stricmp(eid, "MM_BUTTON_TRIGGER") == 0));
            bool keep = true;
            if (filter_mode == 1 && is_mmbtn) keep = false;
            if (filter_mode == 2 && !is_mmbtn) keep = false;
            if (keep) {
                char *raw = zl_rm_strdup_span(lt, tlen);
                if (!raw) return false;
                if (propagate_mode && cur_grp_req[0]) {
                    char *patched = zl_rm_inject_requires(raw, cur_grp_req);
                    if (patched) {
                        free(raw);
                        raw = patched;
                    }
                }
                bool ok = zl_rm_group_push_or_replace(
                    cur_grp, eid, raw, cur_setdef,
                    propagate_mode ? cur_grp_req : "",
                    allow_replace);
                free(raw);
                if (!ok) return false;
            }
            p = gt + 1;
            continue;
        }

        p = gt + 1;
    }
    return true;
}

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} ZlRmBuf;

static inline bool zl_rm_buf_append(ZlRmBuf *b, const char *s, size_t n) {
    if (b->len + n + 1u > b->cap) {
        size_t ncap = b->cap ? b->cap * 2u : 4096u;
        while (ncap < b->len + n + 1u) ncap *= 2u;
        char *nd = (char *)realloc(b->data, ncap);
        if (!nd) return false;
        b->data = nd;
        b->cap = ncap;
    }
    if (n > 0) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

static inline bool zl_rm_buf_str(ZlRmBuf *b, const char *s) {
    return zl_rm_buf_append(b, s, strlen(s));
}

static inline bool zl_rm_serialize_doc(const ZlRmDoc *doc, char **out_xml, size_t *out_len) {
    if (!doc || !out_xml || !out_len) return false;
    *out_xml = NULL;
    *out_len = 0;
    ZlRmBuf b = {0};
    if (!zl_rm_buf_str(&b, "<?xml version=\"1.0\"?>\r\n<ResourceManifest>\r\n")) {
        free(b.data);
        return false;
    }

    for (size_t g = 0; g < doc->count; ++g) {
        const ZlRmGroup *grp = &doc->groups[g];
        if (grp->entry_count == 0) continue; /* Prune empty <Resources> groups */
        if (!zl_rm_buf_str(&b, "\r\n<Resources id=\"") ||
            !zl_rm_buf_str(&b, grp->id ? grp->id : "") ||
            !zl_rm_buf_str(&b, "\"")) {
            free(b.data);
            return false;
        }
        if (grp->requires && grp->requires[0]) {
            if (!zl_rm_buf_str(&b, " requires=\"") ||
                !zl_rm_buf_str(&b, grp->requires) ||
                !zl_rm_buf_str(&b, "\"")) {
                free(b.data);
                return false;
            }
        }
        if (!zl_rm_buf_str(&b, ">\r\n")) {
            free(b.data);
            return false;
        }

        const char *last_setdef = "";
        for (size_t e = 0; e < grp->entry_count; ++e) {
            const ZlRmEntry *ent = &grp->entries[e];
            const char *sd = ent->setdef_raw ? ent->setdef_raw : "";
            if (sd[0] && zl_rm_stricmp(sd, last_setdef) != 0) {
                if (!zl_rm_buf_str(&b, sd) || !zl_rm_buf_str(&b, "\r\n")) {
                    free(b.data);
                    return false;
                }
                last_setdef = sd;
            }
            if (!zl_rm_buf_str(&b, ent->raw_tag) || !zl_rm_buf_str(&b, "\r\n")) {
                free(b.data);
                return false;
            }
        }
        if (!zl_rm_buf_str(&b, "</Resources>\r\n")) {
            free(b.data);
            return false;
        }
    }

    if (!zl_rm_buf_str(&b, "\r\n</ResourceManifest>\r\n")) {
        free(b.data);
        return false;
    }
    *out_xml = b.data;
    *out_len = b.len;
    return true;
}

static inline bool zl_merge_resources_extra_xml(
    const char *base_xml, size_t base_len,
    const char *overlay_xml, size_t overlay_len,
    char **out_xml, size_t *out_len
) {
    if (!out_xml || !out_len) return false;
    ZlRmDoc doc = {0};
    bool ok = zl_rm_parse_into_doc(&doc, base_xml, base_len, true, 0) &&
              zl_rm_parse_into_doc(&doc, overlay_xml, overlay_len, true, 0) &&
              zl_rm_serialize_doc(&doc, out_xml, out_len);
    zl_rm_doc_free(&doc);
    return ok;
}

static inline bool zl_strip_mmbutton_from_resources_extra(
    const char *src_xml, size_t src_len,
    char **out_xml, size_t *out_len
) {
    if (!out_xml || !out_len) return false;
    ZlRmDoc doc = {0};
    bool ok = zl_rm_parse_into_doc(&doc, src_xml, src_len, false, 1) &&
              zl_rm_serialize_doc(&doc, out_xml, out_len);
    zl_rm_doc_free(&doc);
    return ok;
}

static inline bool zl_extract_mmbutton_delta_xml(
    const char *src_xml, size_t src_len,
    char **out_xml, size_t *out_len
) {
    if (!out_xml || !out_len) return false;
    *out_xml = NULL;
    *out_len = 0;
    ZlRmDoc doc = {0};
    bool ok = zl_rm_parse_into_doc(&doc, src_xml, src_len, true, 2);
    size_t total = 0;
    for (size_t g = 0; g < doc.count; ++g) total += doc.groups[g].entry_count;
    if (ok && total > 0) {
        ok = zl_rm_serialize_doc(&doc, out_xml, out_len);
    } else {
        ok = false;
    }
    zl_rm_doc_free(&doc);
    return ok;
}

static inline bool zl_rm_is_zuluxer_mod_id(const char *id) {
    if (!id || !id[0]) return false;
    static const char *const k_ids[] = {
        "BLUE_BALL", "YELLOW_BALL", "RED_BALL", "GREEN_BALL", "PURPLE_BALL", "WHITE_BALL",
        "IMAGE_BLUE_BALL", "IMAGE_YELLOW_BALL", "IMAGE_RED_BALL", "IMAGE_GREEN_BALL", "IMAGE_PURPLE_BALL", "IMAGE_WHITE_BALL",
        "COIN", "IMAGE_COIN", "ZUMA_BAR", "IMAGE_ZUMA_BAR", "ZUMA_BAR_DONE", "IMAGE_ZUMA_BAR_DONE"
    };
    for (size_t i = 0; i < sizeof(k_ids) / sizeof(k_ids[0]); ++i) {
        if (zl_rm_stricmp(id, k_ids[i]) == 0) return true;
    }
    return false;
}

static inline bool zl_rm_is_zuluxer_engine_id(const char *id) {
    if (!id || !id[0]) return false;
    static const char *const k_ids[] = {
        "DIALOG_BUTTON_LOCKED", "IMAGE_DIALOG_BUTTON_LOCKED",
        "HELP_FRONT_DEV", "IMAGE_HELP_FRONT_DEV",
        "HELP_BACK_DEV", "IMAGE_HELP_BACK_DEV",
        "TUT_MOUSE_M", "IMAGE_TUT_MOUSE_M",
        "TUT_TEMPLE5", "IMAGE_TUT_TEMPLE5",
        "ADVTEMPLE5", "IMAGE_ADVTEMPLE5",
        "ADVDOOR5", "IMAGE_ADVDOOR5",
        "BLACK_BALL", "IMAGE_BLACK_BALL",
        "NEXT_BALL", "IMAGE_NEXT_BALL",
        "BLACK_ACCURACY", "IMAGE_BLACK_ACCURACY",
        "BLACK_BACKWARDS", "IMAGE_BLACK_BACKWARDS",
        "BLACK_SLOW", "IMAGE_BLACK_SLOW",
        "BLACK_BOMB", "IMAGE_BLACK_BOMB",
        "BLACK_LIGHT", "IMAGE_BLACK_LIGHT"
    };
    for (size_t i = 0; i < sizeof(k_ids) / sizeof(k_ids[0]); ++i) {
        if (zl_rm_stricmp(id, k_ids[i]) == 0) return true;
    }
    return false;
}

static inline bool zl_split_zuluxer_resources_extra(
    const char *src_xml, size_t src_len,
    char **out_patch_xml, size_t *out_patch_len,
    char **out_mod_xml, size_t *out_mod_len
) {
    if (out_patch_xml) *out_patch_xml = NULL;
    if (out_patch_len) *out_patch_len = 0;
    if (out_mod_xml) *out_mod_xml = NULL;
    if (out_mod_len) *out_mod_len = 0;
    if (!src_xml || !src_len) return false;

    ZlRmDoc full = {0};
    if (!zl_rm_parse_into_doc(&full, src_xml, src_len, true, 0)) {
        zl_rm_doc_free(&full);
        return false;
    }

    ZlRmDoc pdoc = {0}, mdoc = {0};
    for (size_t g = 0; g < full.count; ++g) {
        const ZlRmGroup *fg = &full.groups[g];
        bool c1 = false, c2 = false;
        ZlRmGroup *pg = out_patch_xml ? zl_rm_find_or_add_group(&pdoc, fg->id, fg->requires, &c1) : NULL;
        ZlRmGroup *mg = out_mod_xml ? zl_rm_find_or_add_group(&mdoc, fg->id, fg->requires, &c2) : NULL;
        for (size_t e = 0; e < fg->entry_count; ++e) {
            const ZlRmEntry *ent = &fg->entries[e];
            bool is_black = (zl_rm_stricmp(ent->id, "BLACK_BALL") == 0 ||
                             zl_rm_stricmp(ent->id, "IMAGE_BLACK_BALL") == 0);
            if (pg && (zl_rm_is_zuluxer_engine_id(ent->id))) {
                const char *tag = is_black
                    ? "<Image id=\"BLACK_BALL\"\t\t\t\t\tpath=\"baBallBlack\" alphagrid=\"_ballalpha\" rows=\"50\" alias=\"BALL_END\" requires=\"zumaextracolor.dll\" />"
                    : ent->raw_tag;
                zl_rm_group_push_or_replace(pg, ent->id, tag, ent->setdef_raw, ent->inherited_req, true);
            }
            if (mg && (zl_rm_is_zuluxer_mod_id(ent->id) || is_black)) {
                zl_rm_group_push_or_replace(mg, ent->id, ent->raw_tag, ent->setdef_raw, ent->inherited_req, true);
            }
        }
    }
    zl_rm_doc_free(&full);

    bool ok = true;
    if (out_patch_xml && out_patch_len) ok = ok && zl_rm_serialize_doc(&pdoc, out_patch_xml, out_patch_len);
    if (out_mod_xml && out_mod_len) ok = ok && zl_rm_serialize_doc(&mdoc, out_mod_xml, out_mod_len);
    zl_rm_doc_free(&pdoc);
    zl_rm_doc_free(&mdoc);
    return ok;
}

static inline bool zl_rm_read_file(const char *path, char **out_buf, size_t *out_len) {
    *out_buf = NULL;
    *out_len = 0;
    if (!path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz < 0 || (size_t)sz > ZL_RM_MAX_FILE_BYTES) { fclose(f); return false; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return false; }
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return false; }
    size_t rd = (sz > 0) ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    buf[rd] = '\0';
    *out_buf = buf;
    *out_len = rd;
    return true;
}

static inline bool zl_merge_resources_extra_files(
    const char *patch_xml_path,
    const char *mod_xml_path,
    const char *out_xml_path
) {
    if (!patch_xml_path || !mod_xml_path || !out_xml_path) return false;
    char *base_buf = NULL, *ov_buf = NULL, *merged = NULL;
    size_t base_len = 0, ov_len = 0, merged_len = 0;
    if (!zl_rm_read_file(patch_xml_path, &base_buf, &base_len)) return false;
    if (!zl_rm_read_file(mod_xml_path, &ov_buf, &ov_len)) {
        free(base_buf);
        return false;
    }
    bool ok = zl_merge_resources_extra_xml(base_buf, base_len, ov_buf, ov_len, &merged, &merged_len);
    free(base_buf);
    free(ov_buf);
    if (!ok || !merged) return false;

    FILE *fo = fopen(out_xml_path, "wb");
    if (!fo) {
        free(merged);
        return false;
    }
    ok = (merged_len == 0) || (fwrite(merged, 1, merged_len, fo) == merged_len);
    if (fclose(fo) != 0) ok = false;
    free(merged);
    return ok;
}

#ifdef __cplusplus
}
#endif

#endif /* ZL_RES_MERGE_H */
