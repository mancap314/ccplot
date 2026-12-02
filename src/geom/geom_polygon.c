/*
 * geom_polygon (ggplot2's GeomPolygon): one filled polygon per group, in
 * data order. With the subgroup aesthetic, each group is one path whose
 * subgroups are its rings, filled with the rule (even-odd by default), so
 * inner rings cut holes.
 * SPDX-License-Identifier: MIT
 */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* A row's subgroup, as R's order() sorts it: numbers ascending, levels in
 * order, NA last. */
typedef struct {
    int row;
    double key;
} sub_rec;

static int cmp_sub(const void *a, const void *b)
{
    const sub_rec *p = a, *q = b;
    int pna = isnan(p->key), qna = isnan(q->key);
    if (pna != qna) return pna - qna;
    if (!pna && p->key != q->key) return p->key < q->key ? -1 : 1;
    return p->row - q->row;
}

static double sub_key(const cy_vec *v, int i)
{
    if (v->kind == CY_VEC_NUM) return v->num[i];
    return v->code[i] < 0 ? NAN : (double)v->code[i];
}

static int same_key(double a, double b) { return a == b || (isnan(a) && isnan(b)); }

/* Fills `p` and strokes its outline with the polygon's style (ggplot2:
 * linejoin round, lineend butt; the fill takes alpha, the outline not). */
static void paint(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l, int r, const CyPath *p,
                  cy_fill_rule rule)
{
    cy_rgba fill = cy_with_alpha(cy_geom_fill(d, l, r), cy_geom_alpha(d, l, r));
    if (fill.a > 0) cy_canvas_fill_path(c->cv, p, rule, fill);
    cy_rgba col = cy_geom_colour(d, l, r);
    double lw = cy_lwd_px(c, cy_geom_linewidth(d, l, r) * CY_PT);
    const char *lt = cy_geom_linetype(d, l, r);
    if (col.a <= 0 || !(lw > 0)) return;
    cy_stroke_style st = cy_stroke_style_default(lw);
    st.join = CY_JOIN_ROUND;
    st.cap = CY_CAP_BUTT;
    if (!lt || cy_stroke_set_linetype(&st, lt) != 1) cy_canvas_stroke_path(c->cv, p, &st, col);
}

/* Appends rows[0..m-1] to `p` as a closed ring (munched in non-linear
 * coordinates). Rings of fewer than two points are left out. */
static void add_ring(const cy_draw_ctx *c, const double *x, const double *y, const int *rows, int m,
                     cy_dline *dl, CyPath *p)
{
    if (m < 2) return;
    cy_dline_reset(dl);
    for (int k = 0; k < m; k++) cy_dline_add(c, dl, x[rows[k]], y[rows[k]]);
    cy_dline_close(c, dl);
    cy_dline_to_path(dl, p);
    cy_path_close(p);
}

static void draw_polygon(const cy_draw_ctx *c, const cy_ldata *d, const cy_layer *l)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y);
    if (!x || !y || d->n <= 1) return; /* one row draws nothing */
    const cy_vec *sv = &d->aes[CY_A_SUBGROUP];
    int has_sub = sv->kind != CY_VEC_NONE;
    cy_fill_rule rule = CY_FILL_EVENODD;
    if (l->params.rule && strcmp(l->params.rule, "winding") == 0) rule = CY_FILL_NONZERO;
    int *rows = malloc((size_t)d->n * sizeof *rows);
    sub_rec *rec = has_sub ? malloc((size_t)d->n * sizeof *rec) : NULL;
    cy_dline dl = { 0 };
    CyPath p;
    cy_path_init(&p);
    if (!rows || (has_sub && !rec)) goto done;
    for (int g = 0; g < d->ngroups; g++) {
        int m = 0;
        for (int i = 0; i < d->n; i++)
            if (d->group[i] == g) rows[m++] = i;
        if (m == 0) continue;
        if (!has_sub) {
            /* polygonGrob(): NA positions split the polygon into pieces,
             * each filled and outlined in turn */
            int k = 0;
            while (k < m) {
                while (k < m && (isnan(x[rows[k]]) || isnan(y[rows[k]]))) k++;
                int k0 = k;
                while (k < m && !isnan(x[rows[k]]) && !isnan(y[rows[k]])) k++;
                if (k - k0 < 2) continue;
                cy_path_reset(&p);
                add_ring(c, x, y, rows + k0, k - k0, &dl, &p);
                paint(c, d, l, rows[0], &p, CY_FILL_NONZERO);
            }
            continue;
        }
        /* pathGrob(): the group's rows ordered by subgroup, each subgroup a
         * ring of one path. R stops on NA positions here; they are left out. */
        int n = 0;
        for (int k = 0; k < m; k++)
            if (!isnan(x[rows[k]]) && !isnan(y[rows[k]])) rec[n].row = rows[k], rec[n].key = sub_key(sv, rows[k]), n++;
        if (n == 0) continue;
        qsort(rec, (size_t)n, sizeof *rec, cmp_sub);
        cy_path_reset(&p);
        int k = 0;
        while (k < n) {
            int k0 = k;
            while (k < n && same_key(rec[k].key, rec[k0].key)) rows[k - k0] = rec[k].row, k++;
            add_ring(c, x, y, rows, k - k0, &dl, &p);
        }
        /* the style of the group's first row in subgroup order */
        paint(c, d, l, rec[0].row, &p, rule);
    }
done:
    cy_path_free(&p);
    free(rows);
    free(rec);
    cy_dline_free(&dl);
}

const cy_geom CY_GEOM_POLYGON = {
    .name = "polygon",
    .stat = &CY_STAT_IDENTITY,
    .position = &CY_POS_IDENTITY,
    .required = { CY_A_X, CY_A_Y },
    .nrequired = 2,
    .draw = draw_polygon,
    .draw_key = cy_draw_key_polygon,
    .def = { .colour = "NA", .fill = "mix:0.2", .linetype = "solid", .size = NAN,
             .linewidth = 0.5, .alpha = NAN, .shape = NAN, .stroke = NAN },
    .aes_used = CY_AES_USED_RECT,
};
