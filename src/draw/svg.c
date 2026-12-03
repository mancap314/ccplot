/* SPDX-License-Identifier: MIT */
#include "draw/svg.h"
#include "output/png.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Output buffer                                                             */
/* ------------------------------------------------------------------------ */

typedef struct {
    char *s;
    size_t len, cap;
    int oom;
} sbuf;

static void put_n(sbuf *b, const char *s, size_t n)
{
    if (b->oom) return;
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->len + n + 1) cap *= 2;
        char *ns = realloc(b->s, cap);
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

static void put(sbuf *b, const char *s) { put_n(b, s, strlen(s)); }

static void putf(sbuf *b, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n < sizeof tmp) {
        put_n(b, tmp, (size_t)n);
        return;
    }
    char *big = malloc((size_t)n + 1);
    if (!big) {
        b->oom = 1;
        return;
    }
    va_start(ap, fmt);
    vsnprintf(big, (size_t)n + 1, fmt, ap);
    va_end(ap);
    put_n(b, big, (size_t)n);
    free(big);
}

/* A coordinate with at most 3 decimals, trailing zeros dropped ("12.5"). */
static void num(sbuf *b, double v)
{
    char t[48];
    if (!isfinite(v)) v = 0;
    if (fabs(v) < 5e-4) v = 0;
    snprintf(t, sizeof t, "%.3f", v);
    char *dot = strchr(t, '.');
    if (dot) {
        char *e = t + strlen(t) - 1;
        while (e > dot && *e == '0') *e-- = 0;
        if (e == dot) *e = 0;
    }
    if (!strcmp(t, "-0")) strcpy(t, "0");
    put(b, t);
}

static void attr_num(sbuf *b, const char *name, double v)
{
    putf(b, " %s=\"", name);
    num(b, v);
    put(b, "\"");
}

static int u8(float v)
{
    int x = (int)floor(v * 255.0f + 0.5f);
    return x < 0 ? 0 : x > 255 ? 255 : x;
}

/* fill / stroke colour and opacity attributes */
static void colour(sbuf *b, const char *what, cy_rgba c)
{
    putf(b, " %s=\"#%02X%02X%02X\"", what, u8(c.r), u8(c.g), u8(c.b));
    if (c.a < 1) {
        putf(b, " %s-opacity=\"", what);
        num(b, c.a);
        put(b, "\"");
    }
}

static void xml_text(sbuf *b, const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)s[i];
        switch (ch) {
        case '&': put(b, "&amp;"); break;
        case '<': put(b, "&lt;"); break;
        case '>': put(b, "&gt;"); break;
        case '"': put(b, "&quot;"); break;
        case '\'': put(b, "&apos;"); break;
        default:
            if (ch < 0x20 && ch != '\t') put(b, " "); /* not allowed in XML 1.0 */
            else put_n(b, (const char *)&s[i], 1);
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Writer                                                                    */
/* ------------------------------------------------------------------------ */

typedef struct {
    cy_affine m;
    cy_rect clip;
} gstate;

typedef struct {
    sbuf out;
    const cy_dlist *dl;
    cy_fontset *fs;
    const cy_svg_opts *o;
    gstate st[CY_CANVAS_MAX_DEPTH];
    int depth;
    int group_open;   /* a clipped <g> is open */
    cy_rect group;    /* its clip */
    int nclip;        /* clipPath ids used */
} writer;

static int is_full(const writer *w, cy_rect r)
{
    return r.x0 <= 0 && r.y0 <= 0 && r.x1 >= w->dl->width && r.y1 >= w->dl->height;
}

/* Opens the clip group of the current clip for the next element. */
static void use_clip(writer *w)
{
    cy_rect c = w->st[w->depth].clip;
    if (w->group_open && c.x0 == w->group.x0 && c.y0 == w->group.y0 && c.x1 == w->group.x1 && c.y1 == w->group.y1)
        return;
    if (w->group_open) {
        put(&w->out, "</g>\n");
        w->group_open = 0;
    }
    if (is_full(w, c)) return;
    w->nclip++;
    putf(&w->out, "<clipPath id=\"c%d\"><rect", w->nclip);
    attr_num(&w->out, "x", c.x0);
    attr_num(&w->out, "y", c.y0);
    attr_num(&w->out, "width", c.x1 - c.x0);
    attr_num(&w->out, "height", c.y1 - c.y0);
    putf(&w->out, "/></clipPath>\n<g clip-path=\"url(#c%d)\">\n", w->nclip);
    w->group_open = 1;
    w->group = c;
}

/* The path data, transformed by m. */
static void path_data(writer *w, const CyPath *p, cy_affine m)
{
    sbuf *b = &w->out;
    put(b, " d=\"");
    int k = 0;
    for (int i = 0; i < p->nverbs; i++) {
        switch (p->verbs[i]) {
        case CY_VERB_MOVE:
        case CY_VERB_LINE: {
            cy_pt q = cy_affine_apply(m, p->pts[k++]);
            put(b, p->verbs[i] == CY_VERB_MOVE ? "M" : "L");
            num(b, q.x);
            put(b, " ");
            num(b, q.y);
            break;
        }
        case CY_VERB_CUBIC:
            put(b, "C");
            for (int j = 0; j < 3; j++) {
                cy_pt q = cy_affine_apply(m, p->pts[k++]);
                if (j) put(b, " ");
                num(b, q.x);
                put(b, " ");
                num(b, q.y);
            }
            break;
        case CY_VERB_CLOSE: put(b, "Z"); break;
        default: break;
        }
    }
    put(b, "\"");
}

static void write_fill(writer *w, const cy_dlist *pdl, const cy_dl_op *op)
{
    if (op->col.a <= 0) return;
    use_clip(w);
    CyPath p = cy_dl_path(pdl, op);
    put(&w->out, "<path");
    path_data(w, &p, w->st[w->depth].m);
    colour(&w->out, "fill", op->col);
    if (op->rule == CY_FILL_EVENODD) put(&w->out, " fill-rule=\"evenodd\"");
    put(&w->out, "/>\n");
}

static void write_stroke(writer *w, const cy_dlist *pdl, const cy_dl_op *op)
{
    const cy_stroke_style *st = op->stroke;
    double s = cy_affine_scale_factor(w->st[w->depth].m);
    if (op->col.a <= 0 || !(st->width * s > 0)) return;
    use_clip(w);
    CyPath p = cy_dl_path(pdl, op);
    sbuf *b = &w->out;
    put(b, "<path");
    path_data(w, &p, w->st[w->depth].m);
    put(b, " fill=\"none\"");
    colour(b, "stroke", op->col);
    attr_num(b, "stroke-width", st->width * s);
    if (st->cap != CY_CAP_BUTT) put(b, st->cap == CY_CAP_ROUND ? " stroke-linecap=\"round\"" : " stroke-linecap=\"square\"");
    if (st->join != CY_JOIN_MITER) put(b, st->join == CY_JOIN_ROUND ? " stroke-linejoin=\"round\"" : " stroke-linejoin=\"bevel\"");
    else attr_num(b, "stroke-miterlimit", st->miter_limit > 0 ? st->miter_limit : 10);
    if (st->ndash > 0) {
        put(b, " stroke-dasharray=\"");
        for (int i = 0; i < st->ndash; i++) {
            if (i) put(b, ",");
            num(b, st->dashes[i] * s);
        }
        put(b, "\"");
        if (st->dash_offset != 0) attr_num(b, "stroke-dashoffset", st->dash_offset * s);
    }
    put(b, "/>\n");
}

static void matrix_attr(sbuf *b, cy_affine m)
{
    put(b, " transform=\"matrix(");
    double v[6] = { m.a, m.b, m.c, m.d, m.e, m.f };
    for (int i = 0; i < 6; i++) {
        if (i) put(b, " ");
        /* the linear part needs more than 3 decimals under rotation */
        if (i < 4) {
            char t[32];
            snprintf(t, sizeof t, "%.6g", fabs(v[i]) < 1e-12 ? 0.0 : v[i]);
            put(b, t);
        } else {
            num(b, v[i]);
        }
    }
    put(b, ")\"");
}

/* Text, laid out as cy_canvas_text() does: each line justified within the
 * block width, the block anchored by hjust / vjust (against the last
 * baseline up to the "M" ascent), rotated about the anchor. */
static void write_text(writer *w, const cy_dl_op *op)
{
    const char *s = cy_dl_str(w->dl, op);
    if (!*s || op->col.a <= 0 || !(op->size > 0)) return;
    use_clip(w);
    sbuf *b = &w->out;
    cy_text_metrics tm = cy_text_measure(w->fs, op->face, op->size, op->lineheight, s);
    double step = cy_text_line_step(op->lineheight, op->size);
    double box = (tm.nlines - 1) * step + cy_text_m_ascent(w->fs, op->face, op->size);
    cy_affine m = w->st[w->depth].m;
    m = cy_affine_mul(m, cy_affine_translate(op->x, op->y));
    if (op->angle != 0) m = cy_affine_mul(m, cy_affine_rotate_deg(op->angle));
    m = cy_affine_mul(m, cy_affine_translate(-op->hjust * tm.width, op->vjust * box));
    if (w->o && w->o->text_as_paths) {
        CyPath p;
        cy_path_init(&p);
        const char *line = s;
        for (int k = 0; k < tm.nlines; k++) {
            const char *end = strchr(line, '\n');
            size_t n = end ? (size_t)(end - line) : strlen(line);
            char *one = malloc(n + 1);
            if (!one) break;
            memcpy(one, line, n);
            one[n] = 0;
            double lw = cy_text_width(w->fs, op->face, op->size, one);
            CyPath lp;
            cy_path_init(&lp);
            cy_text_path(w->fs, op->face, op->size, one, &lp);
            cy_affine lm = cy_affine_mul(m, cy_affine_translate(op->hjust * (tm.width - lw),
                                                                 -(tm.nlines - 1 - k) * step));
            put(b, "<path");
            path_data(w, &lp, lm);
            colour(b, "fill", op->col);
            put(b, "/>\n");
            cy_path_free(&lp);
            free(one);
            line = end ? end + 1 : line + n;
        }
        cy_path_free(&p);
        return;
    }
    put(b, "<text");
    matrix_attr(b, m);
    put(b, " font-family=\"Liberation Sans, Arial, Helvetica, sans-serif\"");
    attr_num(b, "font-size", op->size);
    if (op->face == CY_FACE_BOLD || op->face == CY_FACE_BOLD_ITALIC) put(b, " font-weight=\"bold\"");
    if (op->face == CY_FACE_ITALIC || op->face == CY_FACE_BOLD_ITALIC) put(b, " font-style=\"italic\"");
    colour(b, "fill", op->col);
    put(b, " xml:space=\"preserve\">");
    const char *line = s;
    for (int k = 0; k < tm.nlines; k++) {
        const char *end = strchr(line, '\n');
        size_t n = end ? (size_t)(end - line) : strlen(line);
        double lw = cy_text_width(w->fs, op->face, op->size, line);
        put(b, "<tspan");
        attr_num(b, "x", op->hjust * (tm.width - lw));
        attr_num(b, "y", -(tm.nlines - 1 - k) * step);
        put(b, ">");
        xml_text(b, line, n);
        put(b, "</tspan>");
        line = end ? end + 1 : line + n;
    }
    put(b, "</text>\n");
}

static void base64(sbuf *b, const unsigned char *d, int n)
{
    static const char tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char q[4];
    for (int i = 0; i < n; i += 3) {
        unsigned v = (unsigned)d[i] << 16;
        if (i + 1 < n) v |= (unsigned)d[i + 1] << 8;
        if (i + 2 < n) v |= d[i + 2];
        q[0] = tab[(v >> 18) & 63];
        q[1] = tab[(v >> 12) & 63];
        q[2] = i + 1 < n ? tab[(v >> 6) & 63] : '=';
        q[3] = i + 2 < n ? tab[v & 63] : '=';
        put_n(b, q, 4);
    }
}

/* A raster as one PNG image stretched over its cells' extent. */
static void write_raster(writer *w, const cy_dl_op *op)
{
    const double *xs = cy_dl_raster_xs(w->dl, op), *ys = cy_dl_raster_ys(w->dl, op);
    int nx = op->nx, ny = op->ny;
    double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
    for (int c = 0; c < nx; c++)
        if (xs[2 * c + 1] > xs[2 * c]) x0 = fmin(x0, xs[2 * c]), x1 = fmax(x1, xs[2 * c + 1]);
    for (int r = 0; r < ny; r++)
        if (ys[2 * r + 1] > ys[2 * r]) y0 = fmin(y0, ys[2 * r]), y1 = fmax(y1, ys[2 * r + 1]);
    if (!(x1 > x0) || !(y1 > y0)) return;
    unsigned char *px = malloc((size_t)nx * ny * 4);
    if (!px) {
        w->out.oom = 1;
        return;
    }
    for (int r = 0; r < ny; r++)
        for (int c = 0; c < nx; c++) {
            cy_rgba col = cy_dl_raster_cell(w->dl, op, r, c);
            unsigned char *q = px + ((size_t)r * nx + c) * 4;
            q[0] = (unsigned char)u8(col.r), q[1] = (unsigned char)u8(col.g);
            q[2] = (unsigned char)u8(col.b), q[3] = (unsigned char)u8(col.a);
        }
    size_t len = 0;
    unsigned char *png = cy_png_encode(px, nx, ny, nx * 4, 0, -1, &len);
    free(px);
    if (!png) {
        w->out.oom = 1;
        return;
    }
    use_clip(w);
    sbuf *b = &w->out;
    put(b, "<image");
    matrix_attr(b, w->st[w->depth].m);
    attr_num(b, "x", x0);
    attr_num(b, "y", y0);
    attr_num(b, "width", x1 - x0);
    attr_num(b, "height", y1 - y0);
    put(b, " preserveAspectRatio=\"none\" style=\"image-rendering:pixelated\" xlink:href=\"data:image/png;base64,");
    base64(b, png, (int)len);
    put(b, "\"/>\n");
    free(png);
}

char *cy_svg_write(const cy_dlist *dl, cy_fontset *fs, const cy_svg_opts *o, size_t *len)
{
    writer w;
    memset(&w, 0, sizeof w);
    w.dl = dl;
    w.fs = fs;
    w.o = o;
    w.st[0].m = cy_affine_identity();
    cy_rect full = { 0, 0, dl->width, dl->height };
    w.st[0].clip = full;
    sbuf *b = &w.out;
    put(b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    put(b, "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" version=\"1.1\"");
    if (o && o->width_pt > 0 && o->height_pt > 0) {
        put(b, " width=\"");
        num(b, o->width_pt);
        put(b, "pt\" height=\"");
        num(b, o->height_pt);
        put(b, "pt\"");
    } else {
        putf(b, " width=\"%dpx\" height=\"%dpx\"", dl->width, dl->height);
    }
    putf(b, " viewBox=\"0 0 %d %d\">\n", dl->width, dl->height);
    cy_dlist pts; /* scratch: a point's symbol as paths */
    cy_dlist_init(&pts, dl->width, dl->height);
    for (int i = 0; i < dl->nops; i++) {
        const cy_dl_op *op = cy_dl_at(dl, i);
        gstate *g = &w.st[w.depth];
        switch (op->kind) {
        case CY_DL_CLEAR:
            if (w.group_open) {
                put(b, "</g>\n");
                w.group_open = 0;
            }
            putf(b, "<rect x=\"0\" y=\"0\" width=\"%d\" height=\"%d\"", dl->width, dl->height);
            colour(b, "fill", op->col);
            put(b, "/>\n");
            break;
        case CY_DL_SAVE:
            if (w.depth + 1 < CY_CANVAS_MAX_DEPTH) {
                w.st[w.depth + 1] = *g;
                w.depth++;
            }
            break;
        case CY_DL_RESTORE:
            if (w.depth > 0) w.depth--;
            break;
        case CY_DL_TRANSFORM: g->m = cy_affine_mul(g->m, op->m); break;
        case CY_DL_CLIP: {
            /* as the raster canvas: the device bounding box of the rectangle */
            cy_pt c[4] = { { op->r[0], op->r[1] }, { op->r[2], op->r[1] }, { op->r[2], op->r[3] }, { op->r[0], op->r[3] } };
            cy_rect r = { INFINITY, INFINITY, -INFINITY, -INFINITY };
            for (int k = 0; k < 4; k++) {
                cy_pt p = cy_affine_apply(g->m, c[k]);
                r.x0 = fmin(r.x0, p.x), r.y0 = fmin(r.y0, p.y);
                r.x1 = fmax(r.x1, p.x), r.y1 = fmax(r.y1, p.y);
            }
            g->clip = cy_rect_intersect(g->clip, r);
            break;
        }
        case CY_DL_FILL: write_fill(&w, dl, op); break;
        case CY_DL_STROKE: write_stroke(&w, dl, op); break;
        case CY_DL_TEXT: write_text(&w, op); break;
        case CY_DL_RASTER: write_raster(&w, op); break;
        case CY_DL_POINT: { /* the symbol's paths, drawn in the current state */
            cy_dlist_reset(&pts); /* one scratch list for every point */
            cy_dl_point_expand(op, &pts);
            for (int k = 0; k < pts.nops; k++) {
                const cy_dl_op *q = cy_dl_at(&pts, k);
                if (q->kind == CY_DL_FILL) write_fill(&w, &pts, q);
                else if (q->kind == CY_DL_STROKE) write_stroke(&w, &pts, q);
            }
            break;
        }
        }
    }
    cy_dlist_free(&pts);
    if (w.group_open) put(b, "</g>\n");
    put(b, "</svg>\n");
    if (b->oom) {
        free(b->s);
        return NULL;
    }
    if (len) *len = b->len;
    return b->s;
}
