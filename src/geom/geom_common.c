/* SPDX-License-Identifier: MIT */
#include "geom/geom.h"
#include "raster/shapes.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* ggplot2's resolution(x, zero = FALSE): 1 for mapped discrete positions or
 * a single value, else the smallest gap between distinct values. */
double cc_geom_resolution(const cc_vec *v)
{
    if (v->mapped_discrete || v->n < 2) return 1;
    double *u = malloc((size_t)v->n * sizeof *u);
    if (!u) return 1;
    int m = 0;
    for (int i = 0; i < v->n; i++)
        if (isfinite(v->num[i])) u[m++] = v->num[i];
    qsort(u, (size_t)m, sizeof *u, cmp_d);
    double r = INFINITY;
    for (int i = 1; i < m; i++)
        if (u[i] > u[i - 1] && u[i] - u[i - 1] < r) r = u[i] - u[i - 1];
    free(u);
    return isfinite(r) ? r : 1;
}

static cc_rgba parse_or_na(const char *s)
{
    cc_rgba c = { 0, 0, 0, 0 };
    if (s) cc_color_parse(s, &c);
    return c;
}

cc_rgba cc_geom_colour(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->colour_v) return d->colour_v[i];
    if (l->params.colour) return parse_or_na(l->params.colour);
    return parse_or_na(l->geom->def.colour);
}

cc_rgba cc_geom_fill(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->fill_v) return d->fill_v[i];
    if (l->params.fill) return parse_or_na(l->params.fill);
    return parse_or_na(l->geom->def.fill);
}

static int set(double v) { return v == v; }

double cc_geom_size(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->size_v) return d->size_v[i];
    return set(l->params.size) ? l->params.size : l->geom->def.size;
}

double cc_geom_alpha(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->alpha_v) return d->alpha_v[i];
    return set(l->params.alpha) ? l->params.alpha : l->geom->def.alpha;
}

double cc_geom_linewidth(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->linewidth_v) return d->linewidth_v[i];
    return set(l->params.linewidth) ? l->params.linewidth : l->geom->def.linewidth;
}

double cc_geom_shape(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->shape_v) return d->shape_v[i];
    return set(l->params.shape) ? l->params.shape : l->geom->def.shape;
}

double cc_geom_stroke(const cc_layer *l)
{
    return set(l->params.stroke) ? l->params.stroke : l->geom->def.stroke;
}

const char *cc_geom_linetype(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->linetype_v) return d->linetype_v[i];
    if (l->params.linetype) return l->params.linetype;
    return l->geom->def.linetype;
}

cc_rgba cc_with_alpha(cc_rgba c, double alpha)
{
    if (alpha == alpha) c.a = (float)alpha;
    return c;
}

double cc_coord_value(int trans, double v, const double range[2])
{
    if (isinf(v)) return v < 0 ? range[0] : range[1];
    double t = cc_trans_apply((cc_trans)trans, v);
    if (isinf(t)) return t < 0 ? range[0] : range[1];
    return t;
}

void cc_dline_reset(cc_dline *l)
{
    l->n = 0;
    l->has_last = 0;
}

static void dline_push(const cc_draw_ctx *c, cc_dline *l, double x, double y)
{
    if (l->n == l->cap) {
        int cap = l->cap ? 2 * l->cap : 64;
        double *nx = realloc(l->x, (size_t)cap * sizeof *nx);
        if (nx) l->x = nx;
        double *ny = nx ? realloc(l->y, (size_t)cap * sizeof *ny) : NULL;
        if (ny) l->y = ny;
        if (!nx || !ny) {
            l->oom = 1;
            return;
        }
        l->cap = cap;
    }
    l->x[l->n] = x == x ? cc_map_x(c, x) : NAN;
    l->y[l->n] = y == y ? cc_map_y(c, y) : NAN;
    l->n++;
}

void cc_dline_add(const cc_draw_ctx *c, cc_dline *l, double x, double y)
{
    int ok = isfinite(x) && isfinite(y);
    if (!cc_coord_linear(c) && l->has_last && ok && x != l->lx && y != l->ly) {
        /* coord_munch(): floor(dist / 0.01) pieces (at least one), the
         * distance in transformed units over the panel diagonal. Segments
         * along an axis stay straight, so only oblique ones are cut. */
        double tx0 = c->tx ? cc_trans_apply((cc_trans)c->tx, l->lx) : l->lx;
        double tx1 = c->tx ? cc_trans_apply((cc_trans)c->tx, x) : x;
        double ty0 = c->ty ? cc_trans_apply((cc_trans)c->ty, l->ly) : l->ly;
        double ty1 = c->ty ? cc_trans_apply((cc_trans)c->ty, y) : y;
        double diag = hypot(c->xr[1] - c->xr[0], c->yr[1] - c->yr[0]);
        double dist = hypot(tx1 - tx0, ty1 - ty0) / diag;
        double extra = floor(dist / 0.01);
        if (!(extra >= 1)) extra = 1; /* NaN too */
        if (extra > 100000) extra = 100000;
        int k = (int)extra;
        for (int j = 1; j < k; j++) {
            double t = (double)j / k;
            dline_push(c, l, l->lx + t * (x - l->lx), l->ly + t * (y - l->ly));
        }
    }
    if (!l->has_last && ok && (l->n == 0 || !(l->x[l->n - 1] == l->x[l->n - 1]))) l->fx = x, l->fy = y;
    dline_push(c, l, x, y);
    l->has_last = ok;
    l->lx = x, l->ly = y;
}

void cc_dline_close(const cc_draw_ctx *c, cc_dline *l)
{
    if (!cc_coord_linear(c) && l->n > 0 && l->has_last) cc_dline_add(c, l, l->fx, l->fy);
}

void cc_dline_to_path(const cc_dline *l, CcPath *p)
{
    for (int i = 0; i < l->n; i++) {
        if (i == 0) cc_path_move_to(p, l->x[i], l->y[i]);
        else cc_path_line_to(p, l->x[i], l->y[i]);
    }
}

void cc_dline_free(cc_dline *l)
{
    free(l->x);
    free(l->y);
    l->x = l->y = NULL;
    l->n = l->cap = 0;
}

void cc_draw_polyline(CcCanvas *cv, const double *x, const double *y, int n, cc_rgba col,
                      double lwd_px, const char *linetype, int round_ends)
{
    if (n < 1 || col.a <= 0 || !(lwd_px > 0)) return;
    cc_stroke_style st = cc_stroke_style_default(lwd_px);
    st.cap = round_ends ? CC_CAP_ROUND : CC_CAP_BUTT;
    st.join = CC_JOIN_ROUND;
    if (linetype && cc_stroke_set_linetype(&st, linetype) == 1) return; /* blank */
    CcPath p;
    cc_path_init(&p);
    int started = 0;
    for (int i = 0; i < n; i++) {
        if (!(x[i] == x[i]) || !(y[i] == y[i])) { /* NA breaks the line */
            started = 0;
            continue;
        }
        if (!started) cc_path_move_to(&p, x[i], y[i]);
        else cc_path_line_to(&p, x[i], y[i]);
        started = 1;
    }
    cc_canvas_stroke_path(cv, &p, &st, col);
    cc_path_free(&p);
}

/* ------------------------------------------------------------------------ */
/* Legend keys (ggplot2's draw_key_*)                                        */
/* ------------------------------------------------------------------------ */

cc_key_data cc_geom_key_defaults(const cc_layer *l)
{
    cc_ldata none;
    memset(&none, 0, sizeof none);
    cc_key_data k;
    memset(&k, 0, sizeof k);
    k.colour = cc_geom_colour(&none, l, 0);
    k.fill = cc_geom_fill(&none, l, 0);
    k.size = cc_geom_size(&none, l, 0);
    k.alpha = cc_geom_alpha(&none, l, 0);
    k.shape = cc_geom_shape(&none, l, 0);
    k.stroke = cc_geom_stroke(l);
    k.linewidth = cc_geom_linewidth(&none, l, 0);
    k.linetype = cc_geom_linetype(&none, l, 0);
    k.label = "a";
    k.face = CC_FACE_PLAIN;
    k.se = l->params.se;
    k.label_padding = l->params.label_padding;
    k.label_r = l->params.label_r;
    k.label_size = l->params.label_size;
    return k;
}

void cc_draw_key_point(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    if (!(k->shape == k->shape) || !(k->size == k->size)) return;
    double st = k->stroke == k->stroke ? k->stroke : 0.5;
    cc_canvas_point(c->cv, (int)k->shape, 0.5 * (x0 + x1), 0.5 * (y0 + y1),
                    cc_pt_px(c, k->size * CC_PT + st * CC_STROKE / 2), cc_lwd_px(c, st * CC_STROKE / 2),
                    cc_with_alpha(k->colour, k->alpha), cc_with_alpha(k->fill, k->alpha));
}

void cc_draw_key_path(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    double y = 0.5 * (y0 + y1), w = x1 - x0;
    double xs[2] = { x0 + 0.1 * w, x0 + 0.9 * w }, ys[2] = { y, y };
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    cc_draw_polyline(c->cv, xs, ys, 2, cc_with_alpha(k->colour, k->alpha), cc_lwd_px(c, lwv * CC_PT),
                     k->linetype, 0);
}

void cc_draw_key_vline(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    double x = 0.5 * (x0 + x1), h = y1 - y0;
    double xs[2] = { x, x }, ys[2] = { y0 + 0.1 * h, y0 + 0.9 * h };
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    cc_draw_polyline(c->cv, xs, ys, 2, cc_with_alpha(k->colour, k->alpha), cc_lwd_px(c, lwv * CC_PT),
                     k->linetype, 0);
}

void cc_draw_key_abline(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    double xs[2] = { x0, x1 }, ys[2] = { y1, y0 };
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    cc_draw_polyline(c->cv, xs, ys, 2, cc_with_alpha(k->colour, k->alpha), cc_lwd_px(c, lwv * CC_PT),
                     k->linetype, 0);
}

/* draw_key_polygon: a rectangle inset by the line width (in mm). */
void cc_draw_key_polygon(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    double inset = 0.5 * lwv / 25.4 * c->dpi; /* unit(lwd, "mm") off the full size */
    cc_rgba fill = cc_with_alpha(k->fill, k->alpha);
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, x0 + inset, y0 + inset, x1 - x0 - 2 * inset, y1 - y0 - 2 * inset);
    if (fill.a > 0) cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, fill);
    if (k->colour.a > 0 && lwv > 0) {
        cc_stroke_style st = cc_stroke_style_default(cc_lwd_px(c, lwv * CC_PT));
        st.join = CC_JOIN_MITER;
        if (!k->linetype || cc_stroke_set_linetype(&st, k->linetype) != 1)
            cc_canvas_stroke_path(c->cv, &p, &st, k->colour);
    }
    cc_path_free(&p);
}

/* draw_key_rect: the whole key filled with fill (or colour), no border. */
void cc_draw_key_rect(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    cc_rgba f = k->fill.a > 0 ? k->fill : k->colour;
    f = cc_with_alpha(f, k->alpha);
    if (f.a <= 0) return;
    CcPath p;
    cc_path_init(&p);
    cc_path_rect(&p, x0, y0, x1 - x0, y1 - y0);
    cc_canvas_fill_path(c->cv, &p, CC_FILL_NONZERO, f);
    cc_path_free(&p);
}

void cc_draw_key_text(const cc_draw_ctx *c, const cc_key_data *k, double x0, double y0, double x1, double y1)
{
    double size = k->size == k->size ? k->size : 3.88;
    cc_canvas_text(c->cv, c->fs, k->face, cc_pt_px(c, size * CC_PT), 1.2, k->label ? k->label : "a",
                   0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5, 0.5, 0, cc_with_alpha(k->colour, k->alpha));
}
