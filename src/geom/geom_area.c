/*
 * geom_ribbon, geom_area and geom_density (ggplot2's GeomRibbon, and
 * GeomArea / GeomDensity: a ribbon from 0 to y).
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int row, group;
    double x;
} area_rec;

static int cmp_area(const void *a, const void *b)
{
    const area_rec *p = a, *q = b;
    if (p->group != q->group) return p->group < q->group ? -1 : 1;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    return p->row - q->row;
}

/* GeomArea$setup_data: order by group and x; ymin = 0, ymax = y. */
static int setup_area(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    const double *x = cc_ldata_num(d, CC_A_X), *y = cc_ldata_num(d, CC_A_Y);
    if (!x || !y) return 0;
    area_rec *r = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof *r);
    int *idx = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof *idx);
    if (!r || !idx) goto oom;
    for (int i = 0; i < d->n; i++) r[i].row = i, r[i].group = d->group ? d->group[i] : 0, r[i].x = x[i];
    qsort(r, (size_t)d->n, sizeof *r, cmp_area);
    for (int i = 0; i < d->n; i++) idx[i] = r[i].row;
    cc_ldata sorted;
    if (cc_ldata_subset(&sorted, d, idx, d->n)) goto oom;
    cc_ldata_free(d);
    *d = sorted;
    free(r);
    free(idx);
    y = cc_ldata_num(d, CC_A_Y);
    double *ymin = cc_ldata_set_num(d, CC_A_YMIN), *ymax = cc_ldata_set_num(d, CC_A_YMAX);
    if (!ymin || !ymax) goto oom2;
    for (int i = 0; i < d->n; i++) ymin[i] = 0, ymax[i] = y[i];
    return 0;
oom:
    free(r);
    free(idx);
oom2:
    snprintf(err, errsz, "out of memory in geom_area");
    return -1;
}

typedef enum { OUTLINE_BOTH, OUTLINE_UPPER, OUTLINE_LOWER, OUTLINE_FULL } outline_type;

static outline_type outline_of(const cc_layer *l, outline_type dflt)
{
    const char *s = l->params.outline_type;
    if (!s) return dflt;
    if (strcmp(s, "both") == 0) return OUTLINE_BOTH;
    if (strcmp(s, "upper") == 0) return OUTLINE_UPPER;
    if (strcmp(s, "lower") == 0) return OUTLINE_LOWER;
    if (strcmp(s, "full") == 0) return OUTLINE_FULL;
    return dflt;
}

/* Strokes one edge of a ribbon piece (rows[0..m-1], left to right). */
static void ribbon_edge(const cc_draw_ctx *c, const double *x, const double *y, const int *rows, int m,
                        const double *pad, double *ox, double *oy, cc_rgba col, double lw, const char *lt)
{
    int n = 0;
    for (int k = 0; k < m; k++) {
        if (pad && pad[rows[k]] != 0) continue; /* stat_align padding is not outlined */
        ox[n] = cc_map_x(c, x[rows[k]]);
        oy[n] = cc_map_y(c, y[rows[k]]);
        n++;
    }
    if (n >= 2) cc_draw_polyline(c->cv, ox, oy, n, col, lw, lt, 0);
}

/* GeomRibbon$draw_group for every group: a polygon per run of rows without
 * NA (ggplot2 breaks ribbons at missing values), filled with alpha, then
 * the outline (colour without alpha). */
static void draw_ribbon_type(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l, outline_type ot)
{
    const double *x = cc_ldata_num(d, CC_A_X);
    const double *ymin = cc_ldata_num(d, CC_A_YMIN), *ymax = cc_ldata_num(d, CC_A_YMAX);
    const double *pad = cc_ldata_extra(d, "align_padding");
    if (!x || !ymin || !ymax || d->n == 0) return;
    int *rows = malloc((size_t)d->n * sizeof *rows);
    double *ox = malloc((size_t)d->n * 2 * sizeof *ox), *oy = malloc((size_t)d->n * 2 * sizeof *oy);
    if (!rows || !ox || !oy) goto done;
    CcPath p;
    cc_path_init(&p);
    for (int g = 0; g < d->ngroups; g++) {
        int i = 0;
        while (i < d->n) {
            /* the next run of complete rows of group g */
            int m = 0;
            for (; i < d->n; i++) {
                if (d->group[i] != g) continue;
                if (!isfinite(x[i]) || !isfinite(ymin[i]) || !isfinite(ymax[i])) {
                    if (m > 0) break;
                    continue;
                }
                rows[m++] = i;
            }
            if (m < 2) {
                if (i < d->n) i++;
                continue;
            }
            int r0 = rows[0];
            cc_path_reset(&p);
            for (int k = 0; k < m; k++) {
                double px = cc_map_x(c, x[rows[k]]), py = cc_map_y(c, ymax[rows[k]]);
                if (k == 0) cc_path_move_to(&p, px, py);
                else cc_path_line_to(&p, px, py);
            }
            for (int k = m - 1; k >= 0; k--)
                cc_path_line_to(&p, cc_map_x(c, x[rows[k]]), cc_map_y(c, ymin[rows[k]]));
            cc_path_close(&p);
            double alpha = cc_geom_alpha(d, l, r0);
            cc_rgba fill = cc_with_alpha(cc_geom_fill(d, l, r0), alpha);
            if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
            cc_rgba col = cc_geom_colour(d, l, r0);
            double lw = cc_lwd_px(c, cc_geom_linewidth(d, l, r0) * CC_PT);
            const char *lt = cc_geom_linetype(d, l, r0);
            if (col.a > 0 && lw > 0) {
                if (ot == OUTLINE_FULL) {
                    cc_stroke_style st = cc_stroke_style_default(lw);
                    st.join = CC_JOIN_ROUND;
                    st.cap = CC_CAP_BUTT;
                    if (!lt || cc_stroke_set_linetype(&st, lt) != 1) cc_canvas_stroke_path(c->cv, &p, &st, col);
                } else {
                    if (ot == OUTLINE_BOTH || ot == OUTLINE_UPPER)
                        ribbon_edge(c, x, ymax, rows, m, pad, ox, oy, col, lw, lt);
                    if (ot == OUTLINE_BOTH || ot == OUTLINE_LOWER)
                        ribbon_edge(c, x, ymin, rows, m, pad, ox, oy, col, lw, lt);
                }
            }
        }
    }
    cc_path_free(&p);
done:
    free(rows);
    free(ox);
    free(oy);
}

static void draw_area(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    draw_ribbon_type(c, d, l, outline_of(l, OUTLINE_UPPER));
}

static void draw_ribbon(const cc_draw_ctx *c, const cc_ldata *d, const cc_layer *l)
{
    draw_ribbon_type(c, d, l, outline_of(l, OUTLINE_BOTH));
}

/* GeomRibbon$setup_data: ymin or ymax required; order by group and x;
 * y = ymin %||% ymax. */
static int setup_ribbon(cc_ldata *d, const cc_layer *l, char *err, size_t errsz)
{
    if (!cc_ldata_has(d, CC_A_YMIN) && !cc_ldata_has(d, CC_A_YMAX)) {
        snprintf(err, errsz, "either ymin or ymax must be given as an aesthetic");
        return -1;
    }
    const double *x = cc_ldata_num(d, CC_A_X);
    if (!x) return 0;
    area_rec *r = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof *r);
    int *idx = malloc((size_t)(d->n > 0 ? d->n : 1) * sizeof *idx);
    if (!r || !idx) goto oom;
    for (int i = 0; i < d->n; i++) r[i].row = i, r[i].group = d->group ? d->group[i] : 0, r[i].x = x[i];
    qsort(r, (size_t)d->n, sizeof *r, cmp_area);
    for (int i = 0; i < d->n; i++) idx[i] = r[i].row;
    cc_ldata sorted;
    if (cc_ldata_subset(&sorted, d, idx, d->n)) goto oom;
    cc_ldata_free(d);
    *d = sorted;
    free(r);
    free(idx);
    const double *src = cc_ldata_num(d, CC_A_YMIN) ? cc_ldata_num(d, CC_A_YMIN) : cc_ldata_num(d, CC_A_YMAX);
    if (src && !cc_ldata_has(d, CC_A_Y)) {
        double *y = cc_ldata_set_num(d, CC_A_Y);
        if (!y) goto oom2;
        src = cc_ldata_num(d, CC_A_YMIN) ? cc_ldata_num(d, CC_A_YMIN) : cc_ldata_num(d, CC_A_YMAX);
        memcpy(y, src, (size_t)d->n * sizeof *y);
    }
    return 0;
oom:
    free(r);
    free(idx);
oom2:
    snprintf(err, errsz, "out of memory in geom_ribbon");
    return -1;
}

const cc_geom CC_GEOM_AREA = {
    .name = "area",
    .stat = &CC_STAT_ALIGN,
    .position = &CC_POS_STACK,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_area,
    .draw = draw_area,
    .draw_key = cc_draw_key_polygon, /* GeomRibbon's draw_key */
    .def = { .colour = "NA", .fill = "grey20", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
    .orient = { .ok = 1, .ambiguous = 1 },
};

/* geom_density: GeomArea with stat_density, an outline and no fill */
const cc_geom CC_GEOM_DENSITY = {
    .name = "density",
    .stat = &CC_STAT_DENSITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X, CC_A_Y },
    .nrequired = 2,
    .setup_data = setup_area,
    .draw = draw_area,
    .draw_key = cc_draw_key_polygon,
    .def = { .colour = "black", .fill = "NA", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
    .orient = { .ok = 1, .ambiguous = 1 },
};

const cc_geom CC_GEOM_RIBBON = {
    .name = "ribbon",
    .stat = &CC_STAT_IDENTITY,
    .position = &CC_POS_IDENTITY,
    .required = { CC_A_X },
    .nrequired = 1,
    .setup_data = setup_ribbon,
    .draw = draw_ribbon,
    .draw_key = cc_draw_key_polygon,
    .def = { .colour = "NA", .fill = "grey20", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CC_AES_USED_RECT,
    .orient = { .ok = 1, .range_orth = CC_OR_YES },
};
