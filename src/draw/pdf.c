/* SPDX-License-Identifier: MIT */
#include "draw/pdf.h"
#include "draw/ttf_subset.h"
#include "output/png.h"
#include "raster/fonts.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Byte buffer                                                               */
/* ------------------------------------------------------------------------ */

typedef struct {
    unsigned char *s;
    size_t len, cap;
    int oom;
} bbuf;

static void put_n(bbuf *b, const void *s, size_t n)
{
    if (b->oom) return;
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->len + n + 1) cap *= 2;
        unsigned char *ns = realloc(b->s, cap);
        if (!ns) {
            b->oom = 1;
            return;
        }
        b->s = ns;
        b->cap = cap;
    }
    memcpy(b->s + b->len, s, n);
    b->len += n;
    b->s[b->len] = 0;
}

static void put(bbuf *b, const char *s) { put_n(b, s, strlen(s)); }

static void putf(bbuf *b, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof tmp) n = (int)sizeof tmp - 1; /* only short records use putf */
    put_n(b, tmp, (size_t)n);
}

/* A PDF real: at most 4 decimals, no exponent, trailing zeros dropped. */
static void num(bbuf *b, double v)
{
    char t[64];
    if (!isfinite(v)) v = 0;
    if (fabs(v) < 5e-5) v = 0;
    if (fabs(v) > 1e9) v = v < 0 ? -1e9 : 1e9;
    snprintf(t, sizeof t, "%.4f", v);
    char *dot = strchr(t, '.');
    if (dot) {
        char *e = t + strlen(t) - 1;
        while (e > dot && *e == '0') *e-- = 0;
        if (e == dot) *e = 0;
    }
    if (!strcmp(t, "-0")) strcpy(t, "0");
    put(b, t);
    put(b, " ");
}

/* ------------------------------------------------------------------------ */
/* Resources                                                                 */
/* ------------------------------------------------------------------------ */

#define NFACES 4

typedef struct {
    int used;              /* the face appears in the document */
    unsigned char *glyphs; /* used[glyph] */
    unsigned int *unicode; /* code point of each glyph (first seen) */
    cy_ttf_info info;
    const unsigned char *data;
    size_t data_len;
} face_res;

typedef struct {
    bbuf content;
    const cy_dlist *dl;
    cy_fontset *fs;
    double scale; /* points per device pixel */
    double page_w, page_h;
    /* graphics state */
    cy_affine m[CY_CANVAS_MAX_DEPTH];
    int depth;
    /* transparency: one ExtGState per distinct alpha (in 1/1000) */
    int alphas[256];
    int nalpha;
    face_res face[NFACES];
    int nimages;
    const cy_dl_op **images;
} writer;

static int alpha_index(writer *w, float a)
{
    int q = (int)floor(a * 1000 + 0.5);
    for (int i = 0; i < w->nalpha; i++)
        if (w->alphas[i] == q) return i;
    if (w->nalpha < 256) w->alphas[w->nalpha++] = q;
    return w->nalpha - 1;
}

/* fill (`op` "rg") or stroke ("RG") colour, and the alpha state */
static void set_colour(writer *w, cy_rgba c, const char *op)
{
    bbuf *b = &w->content;
    num(b, c.r);
    num(b, c.g);
    num(b, c.b);
    put(b, op);
    put(b, "\n");
    putf(b, "/GA%d gs\n", alpha_index(w, c.a));
}

static void path_ops(writer *w, const CyPath *p)
{
    bbuf *b = &w->content;
    cy_affine m = w->m[w->depth];
    int k = 0;
    for (int i = 0; i < p->nverbs; i++) {
        switch (p->verbs[i]) {
        case CY_VERB_MOVE:
        case CY_VERB_LINE: {
            cy_pt q = cy_affine_apply(m, p->pts[k++]);
            num(b, q.x);
            num(b, q.y);
            put(b, p->verbs[i] == CY_VERB_MOVE ? "m\n" : "l\n");
            break;
        }
        case CY_VERB_CUBIC:
            for (int j = 0; j < 3; j++) {
                cy_pt q = cy_affine_apply(m, p->pts[k++]);
                num(b, q.x);
                num(b, q.y);
            }
            put(b, "c\n");
            break;
        case CY_VERB_CLOSE: put(b, "h\n"); break;
        default: break;
        }
    }
}

static void write_fill(writer *w, const cy_dlist *pdl, const cy_dl_op *op)
{
    if (op->col.a <= 0) return;
    CyPath p = cy_dl_path(pdl, op);
    set_colour(w, op->col, "rg");
    path_ops(w, &p);
    put(&w->content, op->rule == CY_FILL_EVENODD ? "f*\n" : "f\n");
}

static void write_stroke(writer *w, const cy_dlist *pdl, const cy_dl_op *op)
{
    const cy_stroke_style *st = op->stroke;
    double s = cy_affine_scale_factor(w->m[w->depth]);
    if (op->col.a <= 0 || !(st->width * s > 0)) return;
    bbuf *b = &w->content;
    CyPath p = cy_dl_path(pdl, op);
    set_colour(w, op->col, "RG");
    num(b, st->width * s);
    put(b, "w ");
    putf(b, "%d J %d j ", st->cap == CY_CAP_ROUND ? 1 : st->cap == CY_CAP_SQUARE ? 2 : 0,
         st->join == CY_JOIN_ROUND ? 1 : st->join == CY_JOIN_BEVEL ? 2 : 0);
    num(b, st->miter_limit > 0 ? st->miter_limit : 10);
    put(b, "M [");
    for (int i = 0; i < st->ndash; i++) num(b, st->dashes[i] * s);
    put(b, "] ");
    num(b, st->dash_offset * s);
    put(b, "d\n");
    path_ops(w, &p);
    put(b, "S\n");
}

/* Text, laid out as cy_canvas_text() does, each line one TJ run of glyph
 * indices with kerning adjustments. */
static void write_text(writer *w, const cy_dl_op *op)
{
    const char *s = cy_dl_str(w->dl, op);
    if (!*s || op->col.a <= 0 || !(op->size > 0)) return;
    int fi = (int)op->face - 1;
    if (fi < 0 || fi >= NFACES) fi = 0;
    face_res *fr = &w->face[fi];
    if (!fr->glyphs) return;
    bbuf *b = &w->content;
    cy_text_metrics tm = cy_text_measure(w->fs, op->face, op->size, op->lineheight, s);
    double step = cy_text_line_step(op->lineheight, op->size);
    double box = (tm.nlines - 1) * step + cy_text_m_ascent(w->fs, op->face, op->size);
    cy_affine m = w->m[w->depth];
    m = cy_affine_mul(m, cy_affine_translate(op->x, op->y));
    if (op->angle != 0) m = cy_affine_mul(m, cy_affine_rotate_deg(op->angle));
    m = cy_affine_mul(m, cy_affine_translate(-op->hjust * tm.width, op->vjust * box));
    int upem = fr->info.units_per_em;
    set_colour(w, op->col, "rg");
    put(b, "BT\n");
    putf(b, "/F%d ", fi + 1);
    num(b, op->size);
    put(b, "Tf\n");
    const char *line = s;
    for (int k = 0; k < tm.nlines; k++) {
        int n = cy_text_glyphs(w->fs, op->face, op->size, line, NULL, 0);
        cy_glyph_pos *g = malloc((size_t)(n > 0 ? n : 1) * sizeof *g);
        if (!g) {
            w->content.oom = 1;
            break;
        }
        cy_text_glyphs(w->fs, op->face, op->size, line, g, n);
        double lw = cy_text_width(w->fs, op->face, op->size, line);
        /* the line's baseline origin; glyphs drawn upright (y up) */
        cy_affine lm = cy_affine_mul(m, cy_affine_translate(op->hjust * (tm.width - lw), -(tm.nlines - 1 - k) * step));
        lm = cy_affine_mul(lm, cy_affine_scale(1, -1));
        num(b, lm.a);
        num(b, lm.b);
        num(b, lm.c);
        num(b, lm.d);
        num(b, lm.e);
        num(b, lm.f);
        put(b, "Tm\n[<");
        for (int i = 0; i < n; i++) {
            putf(b, "%04X", (unsigned)g[i].glyph & 0xFFFF);
            if (i + 1 < n) {
                /* the pen after this glyph in PDF, against cyplot's layout */
                double natural = g[i].x + cy_font_glyph_advance(w->fs, op->face, g[i].glyph) * op->size / upem;
                double adj = (g[i + 1].x - natural) * 1000 / op->size;
                if (fabs(adj) > 1e-6) {
                    put(b, "> ");
                    num(b, -adj);
                    put(b, "<");
                }
            }
        }
        put(b, ">] TJ\n");
        free(g);
        const char *end = strchr(line, '\n');
        if (!end) break;
        line = end + 1;
    }
    put(b, "ET\n");
}

static void write_raster(writer *w, const cy_dl_op *op)
{
    const double *xs = cy_dl_raster_xs(w->dl, op), *ys = cy_dl_raster_ys(w->dl, op);
    double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
    for (int c = 0; c < op->nx; c++)
        if (xs[2 * c + 1] > xs[2 * c]) x0 = fmin(x0, xs[2 * c]), x1 = fmax(x1, xs[2 * c + 1]);
    for (int r = 0; r < op->ny; r++)
        if (ys[2 * r + 1] > ys[2 * r]) y0 = fmin(y0, ys[2 * r]), y1 = fmax(y1, ys[2 * r + 1]);
    if (!(x1 > x0) || !(y1 > y0)) return;
    const cy_dl_op **ni = realloc((void *)w->images, (size_t)(w->nimages + 1) * sizeof *ni);
    if (!ni) {
        w->content.oom = 1;
        return;
    }
    w->images = ni;
    w->images[w->nimages++] = op;
    /* the unit square onto the cells, the image's first row on top */
    cy_affine m = cy_affine_mul(w->m[w->depth], (cy_affine){ x1 - x0, 0, 0, -(y1 - y0), x0, y1 });
    bbuf *b = &w->content;
    put(b, "q ");
    num(b, m.a);
    num(b, m.b);
    num(b, m.c);
    num(b, m.d);
    num(b, m.e);
    num(b, m.f);
    putf(b, "cm /Im%d Do Q\n", w->nimages);
}

/* ------------------------------------------------------------------------ */
/* Document                                                                  */
/* ------------------------------------------------------------------------ */

typedef struct {
    bbuf out;
    size_t *offsets; /* per object number */
    int nobj, cap;
} doc;

static int new_obj(doc *d)
{
    if (d->nobj + 1 >= d->cap) {
        int cap = d->cap ? d->cap * 2 : 64;
        size_t *no = realloc(d->offsets, (size_t)cap * sizeof *no);
        if (!no) {
            d->out.oom = 1;
            return d->nobj;
        }
        d->offsets = no;
        d->cap = cap;
    }
    return ++d->nobj;
}

static void begin_obj(doc *d, int id)
{
    if (id < d->cap) d->offsets[id] = d->out.len;
    putf(&d->out, "%d 0 obj\n", id);
}

/* A stream object (Flate-compressed unless raw); `extra` adds dictionary
 * entries. */
static void stream_obj(doc *d, int id, const unsigned char *data, size_t n, const char *extra, int compress)
{
    begin_obj(d, id);
    unsigned char *z = NULL;
    int zlen = 0;
    if (compress && n > 0) z = cy_zlib_compress(data, (int)n, &zlen);
    if (compress && n > 0 && !z) {
        d->out.oom = 1;
        return;
    }
    putf(&d->out, "<< /Length %d%s%s >>\nstream\n", z ? zlen : (int)n, z ? " /Filter /FlateDecode" : "",
         extra ? extra : "");
    if (z) put_n(&d->out, z, (size_t)zlen);
    else put_n(&d->out, data, n);
    put(&d->out, "\nendstream\nendobj\n");
    free(z);
}

static const char *const FACE_NAMES[NFACES] = { "LiberationSans", "LiberationSans-Bold", "LiberationSans-Italic",
                                                "LiberationSans-BoldItalic" };

/* Font objects of face i; returns the Type0 font's object number. */
static int write_font(doc *d, writer *w, int i)
{
    face_res *fr = &w->face[i];
    size_t sublen = 0;
    unsigned char *sub = cy_ttf_subset(fr->data, fr->data_len, fr->glyphs, &sublen);
    if (!sub) {
        d->out.oom = 1;
        return 0;
    }
    int upem = fr->info.units_per_em, ng = fr->info.num_glyphs;
    double k = 1000.0 / upem;
    char name[64];
    snprintf(name, sizeof name, "CCPLT%c+%s", 'A' + i, FACE_NAMES[i]);

    int file = new_obj(d);
    char extra[48];
    snprintf(extra, sizeof extra, " /Length1 %d", (int)sublen);
    stream_obj(d, file, sub, sublen, extra, 1);
    free(sub);

    int desc = new_obj(d);
    begin_obj(d, desc);
    bbuf *b = &d->out;
    putf(b, "<< /Type /FontDescriptor /FontName /%s /Flags %d /FontBBox [", name,
         32 | (fr->info.italic_angle != 0 ? 64 : 0));
    for (int q = 0; q < 4; q++) num(b, fr->info.bbox[q] * k);
    put(b, "] /ItalicAngle ");
    num(b, fr->info.italic_angle);
    put(b, "/Ascent ");
    num(b, fr->info.ascent * k);
    put(b, "/Descent ");
    num(b, fr->info.descent * k);
    put(b, "/CapHeight ");
    num(b, fr->info.cap_height * k);
    putf(b, "/StemV %d /FontFile2 %d 0 R >>\nendobj\n", i == 1 || i == 3 ? 120 : 80, file);

    int cid = new_obj(d);
    begin_obj(d, cid);
    putf(b, "<< /Type /Font /Subtype /CIDFontType2 /BaseFont /%s "
            "/CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> "
            "/FontDescriptor %d 0 R /CIDToGIDMap /Identity /W [",
         name, desc);
    for (int g = 0; g < ng; g++) {
        if (!fr->glyphs[g]) continue;
        putf(b, "%d [", g);
        num(b, cy_font_glyph_advance(w->fs, (cy_font_face)(i + 1), g) * k);
        put(b, "] ");
    }
    put(b, "] >>\nendobj\n");

    /* ToUnicode: glyph index -> code point, for copying and searching */
    bbuf cmap = { 0 };
    put(&cmap, "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
               "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
               "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
               "1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n");
    int pending = 0;
    char line[64];
    bbuf entries = { 0 };
    for (int g = 0; g < ng; g++) {
        unsigned cp = fr->unicode[g];
        if (!fr->glyphs[g] || cp == 0) continue;
        if (cp > 0xFFFF) { /* UTF-16 surrogate pair */
            unsigned v = cp - 0x10000;
            snprintf(line, sizeof line, "<%04X> <%04X%04X>\n", (unsigned)g, 0xD800 + (v >> 10), 0xDC00 + (v & 0x3FF));
        } else {
            snprintf(line, sizeof line, "<%04X> <%04X>\n", (unsigned)g, cp);
        }
        put(&entries, line);
        if (++pending == 100) {
            putf(&cmap, "%d beginbfchar\n", pending);
            put_n(&cmap, entries.s, entries.len);
            put(&cmap, "endbfchar\n");
            entries.len = 0;
            pending = 0;
        }
    }
    if (pending) {
        putf(&cmap, "%d beginbfchar\n", pending);
        put_n(&cmap, entries.s, entries.len);
        put(&cmap, "endbfchar\n");
    }
    put(&cmap, "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n");
    int tu = new_obj(d);
    if (cmap.oom || entries.oom) d->out.oom = 1;
    else stream_obj(d, tu, cmap.s, cmap.len, NULL, 1);
    free(cmap.s);
    free(entries.s);

    int type0 = new_obj(d);
    begin_obj(d, type0);
    putf(b, "<< /Type /Font /Subtype /Type0 /BaseFont /%s /Encoding /Identity-H /DescendantFonts [%d 0 R] "
            "/ToUnicode %d 0 R >>\nendobj\n",
         name, cid, tu);
    return type0;
}

/* Image XObject (RGB) and its soft mask (alpha); returns the image object. */
static int write_image(doc *d, writer *w, const cy_dl_op *op)
{
    int nx = op->nx, ny = op->ny;
    unsigned char *rgb = malloc((size_t)nx * ny * 3), *alpha = malloc((size_t)nx * ny);
    if (!rgb || !alpha) {
        free(rgb);
        free(alpha);
        d->out.oom = 1;
        return 0;
    }
    int opaque = 1;
    for (int r = 0; r < ny; r++)
        for (int c = 0; c < nx; c++) {
            cy_rgba col = cy_dl_raster_cell(w->dl, op, r, c);
            size_t i = (size_t)r * nx + c;
            float v[4] = { col.r, col.g, col.b, col.a };
            for (int q = 0; q < 4; q++) {
                int x = (int)floor(v[q] * 255.0f + 0.5f);
                x = x < 0 ? 0 : x > 255 ? 255 : x;
                if (q < 3) rgb[i * 3 + q] = (unsigned char)x;
                else alpha[i] = (unsigned char)x;
            }
            opaque &= alpha[i] == 255;
        }
    int smask = 0;
    char extra[200];
    if (!opaque) {
        smask = new_obj(d);
        snprintf(extra, sizeof extra, " /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceGray /BitsPerComponent 8",
                 nx, ny);
        stream_obj(d, smask, alpha, (size_t)nx * ny, extra, 1);
    }
    int img = new_obj(d);
    int n = snprintf(extra, sizeof extra, " /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceRGB /BitsPerComponent 8 /Interpolate false",
                     nx, ny);
    if (smask) snprintf(extra + n, sizeof extra - (size_t)n, " /SMask %d 0 R", smask);
    stream_obj(d, img, rgb, (size_t)nx * ny * 3, extra, 1);
    free(rgb);
    free(alpha);
    return img;
}

/* Records which glyphs each face uses (before the content is written). */
static int collect_glyphs(writer *w)
{
    for (int i = 0; i < w->dl->nops; i++) {
        const cy_dl_op *op = cy_dl_at(w->dl, i);
        if (op->kind != CY_DL_TEXT) continue;
        int fi = (int)op->face - 1;
        if (fi < 0 || fi >= NFACES) fi = 0;
        face_res *fr = &w->face[fi];
        if (!fr->glyphs) {
            fr->data = cy_font_data((cy_font_face)(fi + 1), &fr->data_len);
            if (cy_ttf_info_read(fr->data, fr->data_len, &fr->info)) return -1;
            fr->glyphs = calloc((size_t)fr->info.num_glyphs, 1);
            fr->unicode = calloc((size_t)fr->info.num_glyphs, sizeof *fr->unicode);
            if (!fr->glyphs || !fr->unicode) return -1;
        }
        fr->used = 1;
        const char *line = cy_dl_str(w->dl, op);
        for (;;) {
            int n = cy_text_glyphs(w->fs, op->face, op->size, line, NULL, 0);
            cy_glyph_pos *g = malloc((size_t)(n > 0 ? n : 1) * sizeof *g);
            if (!g) return -1;
            cy_text_glyphs(w->fs, op->face, op->size, line, g, n);
            for (int k = 0; k < n; k++) {
                if (g[k].glyph < 0 || g[k].glyph >= fr->info.num_glyphs) continue;
                fr->glyphs[g[k].glyph] = 1;
                if (!fr->unicode[g[k].glyph]) fr->unicode[g[k].glyph] = g[k].cp;
            }
            free(g);
            const char *end = strchr(line, '\n');
            if (!end) break;
            line = end + 1;
        }
    }
    return 0;
}

unsigned char *cy_pdf_write(const cy_dlist *dl, cy_fontset *fs, const cy_pdf_opts *o, size_t *len)
{
    writer *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    w->dl = dl;
    w->fs = fs;
    w->page_w = o && o->width_pt > 0 ? o->width_pt : dl->width * 72.0 / 96;
    w->page_h = o && o->height_pt > 0 ? o->height_pt : dl->height * 72.0 / 96;
    w->scale = w->page_w / dl->width;
    w->m[0] = cy_affine_identity();
    doc d;
    memset(&d, 0, sizeof d);
    unsigned char *result = NULL;
    if (collect_glyphs(w)) goto done;

    /* content: device pixels (y down) to points (y up) */
    bbuf *b = &w->content;
    num(b, w->scale);
    put(b, "0 0 ");
    num(b, -(w->page_h / dl->height));
    put(b, "0 ");
    num(b, w->page_h);
    put(b, "cm\n");
    cy_dlist pts; /* scratch: a point's symbol as paths */
    cy_dlist_init(&pts, dl->width, dl->height);
    for (int i = 0; i < dl->nops; i++) {
        const cy_dl_op *op = cy_dl_at(dl, i);
        switch (op->kind) {
        case CY_DL_CLEAR:
            set_colour(w, op->col, "rg");
            putf(b, "0 0 %d %d re f\n", dl->width, dl->height);
            break;
        case CY_DL_SAVE:
            if (w->depth + 1 < CY_CANVAS_MAX_DEPTH) {
                w->m[w->depth + 1] = w->m[w->depth];
                w->depth++;
                put(b, "q\n");
            }
            break;
        case CY_DL_RESTORE:
            if (w->depth > 0) {
                w->depth--;
                put(b, "Q\n");
            }
            break;
        case CY_DL_TRANSFORM: w->m[w->depth] = cy_affine_mul(w->m[w->depth], op->m); break;
        case CY_DL_CLIP: {
            /* as the raster canvas: the device bounding box of the rectangle */
            cy_pt c[4] = { { op->r[0], op->r[1] }, { op->r[2], op->r[1] }, { op->r[2], op->r[3] }, { op->r[0], op->r[3] } };
            double x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
            for (int k = 0; k < 4; k++) {
                cy_pt p = cy_affine_apply(w->m[w->depth], c[k]);
                x0 = fmin(x0, p.x), y0 = fmin(y0, p.y), x1 = fmax(x1, p.x), y1 = fmax(y1, p.y);
            }
            num(b, x0);
            num(b, y0);
            num(b, x1 - x0);
            num(b, y1 - y0);
            put(b, "re W n\n");
            break;
        }
        case CY_DL_FILL: write_fill(w, dl, op); break;
        case CY_DL_STROKE: write_stroke(w, dl, op); break;
        case CY_DL_TEXT: write_text(w, op); break;
        case CY_DL_RASTER: write_raster(w, op); break;
        case CY_DL_POINT: { /* the symbol's paths, drawn in the current state */
            cy_dlist_reset(&pts); /* one scratch list for every point */
            cy_dl_point_expand(op, &pts);
            for (int k = 0; k < pts.nops; k++) {
                const cy_dl_op *q = cy_dl_at(&pts, k);
                if (q->kind == CY_DL_FILL) write_fill(w, &pts, q);
                else if (q->kind == CY_DL_STROKE) write_stroke(w, &pts, q);
            }
            break;
        }
        }
    }
    cy_dlist_free(&pts);
    while (w->depth > 0) { /* unbalanced lists still give a valid stream */
        put(b, "Q\n");
        w->depth--;
    }
    if (b->oom) goto done;

    /* objects: 1 catalog, 2 pages, 3 page, 4 content, 5 info, then resources */
    put(&d.out, "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");
    for (int k = 0; k < 5; k++) new_obj(&d);
    stream_obj(&d, 4, b->s, b->len, NULL, 1);
    int font_obj[NFACES] = { 0 };
    for (int i = 0; i < NFACES; i++)
        if (w->face[i].used) font_obj[i] = write_font(&d, w, i);
    int *img_obj = calloc((size_t)(w->nimages > 0 ? w->nimages : 1), sizeof *img_obj);
    if (!img_obj) goto done;
    for (int i = 0; i < w->nimages; i++) img_obj[i] = write_image(&d, w, w->images[i]);

    begin_obj(&d, 1);
    put(&d.out, "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    begin_obj(&d, 2);
    put(&d.out, "<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    begin_obj(&d, 3);
    put(&d.out, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ");
    num(&d.out, w->page_w);
    num(&d.out, w->page_h);
    put(&d.out, "] /Contents 4 0 R /Resources << /ProcSet [/PDF /Text /ImageB /ImageC] /ExtGState <<");
    for (int i = 0; i < w->nalpha; i++) {
        putf(&d.out, " /GA%d << /Type /ExtGState /ca ", i);
        num(&d.out, w->alphas[i] / 1000.0);
        put(&d.out, "/CA ");
        num(&d.out, w->alphas[i] / 1000.0);
        put(&d.out, ">>");
    }
    put(&d.out, " >> /Font <<");
    for (int i = 0; i < NFACES; i++)
        if (font_obj[i]) putf(&d.out, " /F%d %d 0 R", i + 1, font_obj[i]);
    put(&d.out, " >> /XObject <<");
    for (int i = 0; i < w->nimages; i++) putf(&d.out, " /Im%d %d 0 R", i + 1, img_obj[i]);
    put(&d.out, " >> >> >>\nendobj\n");
    free(img_obj);
    begin_obj(&d, 5);
    put(&d.out, "<< /Producer (cyplot) /Creator (cyplot) >>\nendobj\n");

    size_t xref = d.out.len;
    putf(&d.out, "xref\n0 %d\n0000000000 65535 f \n", d.nobj + 1);
    for (int i = 1; i <= d.nobj; i++) putf(&d.out, "%010lu 00000 n \n", (unsigned long)d.offsets[i]);
    putf(&d.out, "trailer\n<< /Size %d /Root 1 0 R /Info 5 0 R >>\nstartxref\n%lu\n%%%%EOF\n", d.nobj + 1,
         (unsigned long)xref);
    if (!d.out.oom) {
        result = d.out.s;
        d.out.s = NULL;
        if (len) *len = d.out.len;
    }
done:
    free(d.out.s);
    free(d.offsets);
    free(w->content.s);
    free((void *)w->images);
    for (int i = 0; i < NFACES; i++) {
        free(w->face[i].glyphs);
        free(w->face[i].unicode);
    }
    free(w);
    return result;
}
