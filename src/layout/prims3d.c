/*
 * Depth-sorted primitives (see prims3d.h).
 * SPDX-License-Identifier: MIT
 */
#include "layout/prims3d.h"
#include "raster/shapes.h"
#include "raster/stroke.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void cy_prims_init(cy_prims *s) { memset(s, 0, sizeof *s); }

void cy_prims_free(cy_prims *s)
{
    free(s->p);
    free(s->xy);
    free(s->order);
    memset(s, 0, sizeof *s);
}

/* A new primitive with room for n vertices, or NULL (out of memory). */
static cy_prim *add(cy_prims *s, cy_prim_kind kind, int n, double depth)
{
    if (s->oom) return NULL;
    if (s->n == s->cap) {
        int nc = s->cap ? 2 * s->cap : 256;
        cy_prim *np = realloc(s->p, (size_t)nc * sizeof *np);
        if (!np) goto oom;
        s->p = np, s->cap = nc;
    }
    if (s->nxy + 2 * n > s->capxy) {
        int nc = s->capxy ? 2 * s->capxy : 1024;
        while (nc < s->nxy + 2 * n) nc *= 2;
        double *nx = realloc(s->xy, (size_t)nc * sizeof *nx);
        if (!nx) goto oom;
        s->xy = nx, s->capxy = nc;
    }
    cy_prim *p = &s->p[s->n];
    memset(p, 0, sizeof *p);
    p->kind = kind;
    p->depth = depth;
    p->layer = s->layer;
    p->seq = s->n;
    p->pt = s->nxy / 2;
    p->npt = n;
    s->nxy += 2 * n;
    s->n++;
    return p;
oom:
    s->oom = 1;
    return NULL;
}

void cy_prims_point(cy_prims *s, double x, double y, double depth, int shape, double size, double lwd,
                    cy_rgba colour, cy_rgba fill)
{
    cy_prim *p = add(s, CY_PRIM_POINT, 1, depth);
    if (!p) return;
    s->xy[2 * p->pt] = x, s->xy[2 * p->pt + 1] = y;
    p->shape = shape, p->size = size, p->lwd = lwd, p->colour = colour, p->fill = fill;
}

void cy_prims_segment(cy_prims *s, double x0, double y0, double x1, double y1, double depth, cy_rgba colour,
                      double lwd, const char *linetype, int round_cap)
{
    cy_prim *p = add(s, CY_PRIM_SEGMENT, 2, depth);
    if (!p) return;
    double *v = &s->xy[2 * p->pt];
    v[0] = x0, v[1] = y0, v[2] = x1, v[3] = y1;
    p->colour = colour, p->lwd = lwd, p->linetype = linetype, p->round_cap = round_cap;
}

void cy_prims_polygon(cy_prims *s, const double *xy, int n, double depth, cy_rgba fill, cy_rgba colour,
                      double lwd, const char *linetype)
{
    if (n < 3) return;
    cy_prim *p = add(s, CY_PRIM_POLYGON, n, depth);
    if (!p) return;
    memcpy(&s->xy[2 * p->pt], xy, (size_t)(2 * n) * sizeof *xy);
    p->fill = fill, p->colour = colour, p->lwd = lwd, p->linetype = linetype;
}

/* The sort: far to near, ties by layer, then emission order. An LSD radix
 * sort on the layer, then the depth's bits (16 bits a pass, stable),
 * instead of qsort():
 * the same order, several times faster for 100k primitives. */
static uint64_t depth_key(double d)
{
    /* larger depth first: the order of -d as an unsigned integer (IEEE
     * doubles order like sign-magnitude integers); NaN last */
    if (d != d) return UINT64_MAX;
    double v = -d;
    if (v == 0) v = 0; /* -0 and +0 alike */
    uint64_t u;
    memcpy(&u, &v, sizeof u);
    return (u >> 63) ? ~u : u ^ 0x8000000000000000ull;
}

void cy_prims_sort(cy_prims *s)
{
    free(s->order);
    size_t n = (size_t)(s->n > 0 ? s->n : 1);
    s->order = malloc(n * sizeof *s->order);
    int *tmp = malloc(n * sizeof *tmp);
    uint64_t *key = malloc(n * sizeof *key);
    unsigned *count = calloc(65536, sizeof *count);
    if (!s->order || !tmp || !key || !count) {
        free(tmp), free(key), free(count);
        s->oom = 1;
        return;
    }
    for (int i = 0; i < s->n; i++) key[i] = depth_key(s->p[i].depth);
    /* the least significant key first: the layer (a stable counting sort
     * over the emission order), then the depth's bits */
    int maxl = 0;
    for (int i = 0; i < s->n; i++) maxl = s->p[i].layer > maxl ? s->p[i].layer : maxl;
    if (maxl < 65536) {
        memset(count, 0, 65536 * sizeof *count);
        for (int i = 0; i < s->n; i++) count[s->p[i].layer]++;
        unsigned sum = 0;
        for (int b = 0; b <= maxl; b++) {
            unsigned c = count[b];
            count[b] = sum;
            sum += c;
        }
        for (int i = 0; i < s->n; i++) s->order[count[s->p[i].layer]++] = i;
    } else {
        for (int i = 0; i < s->n; i++) s->order[i] = i;
    }
    int *src = s->order, *dst = tmp;
    for (int pass = 0; pass < 4; pass++) {
        int shift = 16 * pass;
        memset(count, 0, 65536 * sizeof *count);
        for (int i = 0; i < s->n; i++) count[(key[i] >> shift) & 0xFFFF]++;
        unsigned sum = 0;
        for (int b = 0; b < 65536; b++) {
            unsigned c = count[b];
            count[b] = sum;
            sum += c;
        }
        for (int i = 0; i < s->n; i++) {
            int e = src[i];
            dst[count[(key[e] >> shift) & 0xFFFF]++] = e;
        }
        int *t = src;
        src = dst, dst = t;
    }
    /* after an even number of passes the result is back in s->order */
    free(tmp), free(key), free(count);
}

static void stroke(CyCanvas *cv, const CyPath *path, cy_rgba col, double lwd, const char *lt, int round_join,
                   int round_cap)
{
    if (col.a <= 0 || !(lwd > 0)) return;
    cy_stroke_style st = cy_stroke_style_default(lwd);
    st.cap = round_cap ? CY_CAP_ROUND : CY_CAP_BUTT;
    st.join = round_join ? CY_JOIN_ROUND : CY_JOIN_MITER;
    if (lt && cy_stroke_set_linetype(&st, lt) == 1) return;
    cy_canvas_stroke_path(cv, path, &st, col);
}

void cy_prims_draw(const cy_prims *s, CyCanvas *cv)
{
    CyPath path;
    cy_path_init(&path);
    for (int i = 0; i < s->n; i++) {
        const cy_prim *p = &s->p[s->order ? s->order[i] : i];
        const double *v = &s->xy[2 * p->pt];
        switch (p->kind) {
        case CY_PRIM_POINT:
            cy_canvas_point(cv, p->shape, v[0], v[1], p->size, p->lwd, p->colour, p->fill);
            break;
        case CY_PRIM_SEGMENT:
            cy_path_reset(&path);
            cy_path_move_to(&path, v[0], v[1]);
            cy_path_line_to(&path, v[2], v[3]);
            stroke(cv, &path, p->colour, p->lwd, p->linetype, 1, p->round_cap);
            break;
        case CY_PRIM_POLYGON:
            cy_path_reset(&path);
            cy_path_move_to(&path, v[0], v[1]);
            for (int k = 1; k < p->npt; k++) cy_path_line_to(&path, v[2 * k], v[2 * k + 1]);
            cy_path_close(&path);
            if (p->fill.a > 0) cy_canvas_fill_path(cv, &path, CY_FILL_NONZERO, p->fill);
            if (p->colour.a <= 0 && p->fill.a >= 1)
                stroke(cv, &path, p->fill, 0.75, NULL, 1, 0); /* closes the seams between neighbours */
            else
                stroke(cv, &path, p->colour, p->lwd, p->linetype, 1, 0);
            break;
        }
    }
    cy_path_free(&path);
}
