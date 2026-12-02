/* SPDX-License-Identifier: MIT */
#include "draw/ttf_subset.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static unsigned rd16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static int rds16(const unsigned char *p) { return (int16_t)rd16(p); }
static void wr32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}
static void wr16(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v >> 8), p[1] = (unsigned char)v; }

typedef struct {
    const unsigned char *data;
    uint32_t len;
} table;

/* The table with this tag, or {NULL, 0}. */
static table find(const unsigned char *font, size_t len, const char *tag)
{
    table t = { NULL, 0 };
    if (len < 12) return t;
    unsigned n = rd16(font + 4);
    if (12 + (size_t)n * 16 > len) return t;
    for (unsigned i = 0; i < n; i++) {
        const unsigned char *e = font + 12 + i * 16;
        if (memcmp(e, tag, 4) != 0) continue;
        uint32_t off = rd32(e + 8), l = rd32(e + 12);
        if ((size_t)off + l > len) return t;
        t.data = font + off;
        t.len = l;
        return t;
    }
    return t;
}

int cy_ttf_info_read(const unsigned char *font, size_t len, cy_ttf_info *info)
{
    memset(info, 0, sizeof *info);
    table head = find(font, len, "head"), hhea = find(font, len, "hhea"), maxp = find(font, len, "maxp");
    if (!head.data || head.len < 54 || !hhea.data || hhea.len < 36 || !maxp.data || maxp.len < 6) return -1;
    info->units_per_em = (int)rd16(head.data + 18);
    for (int k = 0; k < 4; k++) info->bbox[k] = rds16(head.data + 36 + 2 * k);
    info->ascent = rds16(hhea.data + 4);
    info->descent = rds16(hhea.data + 6);
    info->num_glyphs = (int)rd16(maxp.data + 4);
    info->cap_height = info->ascent;
    table os2 = find(font, len, "OS/2");
    if (os2.data && os2.len >= 90 && rd16(os2.data) >= 2) info->cap_height = rds16(os2.data + 88);
    table post = find(font, len, "post");
    if (post.data && post.len >= 8) info->italic_angle = (int32_t)rd32(post.data + 4) / 65536.0;
    return info->units_per_em > 0 && info->num_glyphs > 0 ? 0 : -1;
}

static uint32_t checksum(const unsigned char *d, size_t len)
{
    uint32_t s = 0;
    size_t i = 0;
    for (; i + 4 <= len; i += 4) s += rd32(d + i);
    if (i < len) {
        unsigned char t[4] = { 0, 0, 0, 0 };
        memcpy(t, d + i, len - i);
        s += rd32(t);
    }
    return s;
}

/* Glyph g's data in glyf (via loca): offset and length. */
static int glyph_range(table loca, table glyf, int long_loca, int g, int num_glyphs, uint32_t *off, uint32_t *len)
{
    if (g < 0 || g >= num_glyphs) return -1;
    uint32_t a, b;
    if (long_loca) {
        if ((size_t)(g + 2) * 4 > loca.len) return -1;
        a = rd32(loca.data + 4 * g), b = rd32(loca.data + 4 * g + 4);
    } else {
        if ((size_t)(g + 2) * 2 > loca.len) return -1;
        a = 2u * rd16(loca.data + 2 * g), b = 2u * rd16(loca.data + 2 * g + 2);
    }
    if (b < a || b > glyf.len) return -1;
    *off = a, *len = b - a;
    return 0;
}

/* Marks the components of composite glyph g (recursively). */
static void add_components(table loca, table glyf, int long_loca, int num_glyphs, int g, unsigned char *used,
                           int depth)
{
    uint32_t off, len;
    if (depth > 8 || glyph_range(loca, glyf, long_loca, g, num_glyphs, &off, &len) || len < 10) return;
    const unsigned char *d = glyf.data + off, *end = d + len;
    if (rds16(d) >= 0) return; /* simple glyph */
    const unsigned char *p = d + 10;
    for (;;) {
        if (p + 4 > end) return;
        unsigned flags = rd16(p), comp = rd16(p + 2);
        p += 4;
        p += (flags & 0x0001) ? 4 : 2;          /* ARG_1_AND_2_ARE_WORDS */
        if (flags & 0x0008) p += 2;             /* WE_HAVE_A_SCALE */
        else if (flags & 0x0040) p += 4;        /* WE_HAVE_AN_X_AND_Y_SCALE */
        else if (flags & 0x0080) p += 8;        /* WE_HAVE_A_TWO_BY_TWO */
        if ((int)comp < num_glyphs && !used[comp]) {
            used[comp] = 1;
            add_components(loca, glyf, long_loca, num_glyphs, (int)comp, used, depth + 1);
        }
        if (!(flags & 0x0020)) return;          /* MORE_COMPONENTS */
    }
}

static int tag_cmp(const void *a, const void *b) { return memcmp(a, b, 4); }

unsigned char *cy_ttf_subset(const unsigned char *font, size_t len, unsigned char *used, size_t *out_len)
{
    cy_ttf_info info;
    if (cy_ttf_info_read(font, len, &info)) return NULL;
    table head = find(font, len, "head"), loca = find(font, len, "loca"), glyf = find(font, len, "glyf");
    if (!loca.data || !glyf.data) return NULL;
    int long_loca = rds16(head.data + 50) != 0, ng = info.num_glyphs;
    used[0] = 1; /* .notdef */
    for (int g = 0; g < ng; g++)
        if (used[g]) add_components(loca, glyf, long_loca, ng, g, used, 0);

    /* the new glyf and (long) loca */
    size_t glen = 0;
    for (int g = 0; g < ng; g++) {
        uint32_t off, l;
        if (used[g] && !glyph_range(loca, glyf, long_loca, g, ng, &off, &l)) glen += (l + 3) & ~3u;
    }
    unsigned char *nglyf = malloc(glen ? glen : 4), *nloca = malloc(((size_t)ng + 1) * 4);
    if (!nglyf || !nloca) {
        free(nglyf);
        free(nloca);
        return NULL;
    }
    size_t pos = 0;
    for (int g = 0; g < ng; g++) {
        wr32(nloca + 4 * g, (uint32_t)pos);
        uint32_t off, l;
        if (!used[g] || glyph_range(loca, glyf, long_loca, g, ng, &off, &l)) continue;
        memcpy(nglyf + pos, glyf.data + off, l);
        size_t padded = (l + 3) & ~3u;
        memset(nglyf + pos + l, 0, padded - l);
        pos += padded;
    }
    wr32(nloca + 4 * ng, (uint32_t)pos);

    /* the tables to write, sorted by tag */
    static const char *const keep[] = { "OS/2", "cmap", "cvt ", "fpgm", "glyf", "head", "hhea",
                                        "hmtx", "loca", "maxp", "name", "post", "prep" };
    struct out_table {
        char tag[4];
        const unsigned char *data;
        uint32_t len;
        unsigned char *own; /* modified copies */
    } t[13];
    int nt = 0;
    unsigned char *nhead = NULL, *npost = NULL;
    for (size_t k = 0; k < sizeof keep / sizeof *keep; k++) {
        table src = find(font, len, keep[k]);
        struct out_table *o = &t[nt];
        memcpy(o->tag, keep[k], 4);
        o->own = NULL;
        if (!strcmp(keep[k], "glyf")) {
            o->data = nglyf, o->len = (uint32_t)pos;
        } else if (!strcmp(keep[k], "loca")) {
            o->data = nloca, o->len = (uint32_t)((size_t)ng + 1) * 4;
        } else if (!src.data) {
            continue;
        } else if (!strcmp(keep[k], "head")) {
            if (!(nhead = malloc(src.len))) goto oom;
            memcpy(nhead, src.data, src.len);
            wr16(nhead + 50, 1);   /* long loca */
            wr32(nhead + 8, 0);    /* checkSumAdjustment, set below */
            o->data = nhead, o->len = src.len;
        } else if (!strcmp(keep[k], "post")) {
            if (src.len < 32 || !(npost = malloc(32))) {
                if (src.len < 32) continue;
                goto oom;
            }
            memcpy(npost, src.data, 32);
            wr32(npost, 0x00030000); /* format 3: no glyph names */
            o->data = npost, o->len = 32;
        } else {
            o->data = src.data, o->len = src.len;
        }
        nt++;
    }
    qsort(t, (size_t)nt, sizeof *t, tag_cmp);

    size_t total = 12 + 16 * (size_t)nt;
    for (int k = 0; k < nt; k++) total += (t[k].len + 3) & ~3u;
    unsigned char *out = calloc(1, total);
    if (!out) goto oom;
    wr32(out, 0x00010000);
    wr16(out + 4, (unsigned)nt);
    unsigned es = 0;
    while ((2u << es) <= (unsigned)nt) es++;
    wr16(out + 6, (1u << es) * 16);
    wr16(out + 8, es);
    wr16(out + 10, (unsigned)nt * 16 - (1u << es) * 16);
    size_t off = 12 + 16 * (size_t)nt, head_off = 0;
    for (int k = 0; k < nt; k++) {
        unsigned char *e = out + 12 + 16 * k;
        memcpy(e, t[k].tag, 4);
        wr32(e + 4, checksum(t[k].data, t[k].len));
        wr32(e + 8, (uint32_t)off);
        wr32(e + 12, t[k].len);
        memcpy(out + off, t[k].data, t[k].len);
        if (!memcmp(t[k].tag, "head", 4)) head_off = off;
        off += (t[k].len + 3) & ~3u;
    }
    if (head_off) wr32(out + head_off + 8, 0xB1B0AFBAu - checksum(out, total));
    free(nglyf);
    free(nloca);
    free(nhead);
    free(npost);
    *out_len = total;
    return out;
oom:
    free(nglyf);
    free(nloca);
    free(nhead);
    free(npost);
    return NULL;
}
