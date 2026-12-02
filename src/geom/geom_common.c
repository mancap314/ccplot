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
    if (d->has_def) return d->def_colour;
    return parse_or_na(l->geom->def.colour);
}

cc_rgba cc_geom_fill(const cc_ldata *d, const cc_layer *l, int i)
{
    if (d->fill_v) return d->fill_v[i];
    if (l->params.fill) return parse_or_na(l->params.fill);
    if (d->has_def) return d->def_fill;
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

#define CC_TWO_PI 6.28318530717958647692

/* the theta and r ranges of the plot */
static const double *polar_trange(const cc_draw_ctx *c) { return c->polar == 1 ? c->xr : c->yr; }
static const double *polar_rrange(const cc_draw_ctx *c) { return c->polar == 1 ? c->yr : c->xr; }

/* scales::rescale(): a zero-width `from` maps to the middle of `to` */
static double rescale(double v, double t0, double t1, const double from[2])
{
    if (v != v) return NAN;
    if (fabs(from[1] - from[0]) < 1e-10 * fmax(1.0, fabs(from[0]))) return (t0 + t1) / 2;
    return t0 + (v - from[0]) / (from[1] - from[0]) * (t1 - t0);
}

static double squish(double v, const double r[2])
{
    return isinf(v) ? (v < 0 ? r[0] : r[1]) : v;
}

int cc_in_arc(double theta, const double arc[2])
{
    if (fabs(arc[1] - arc[0]) > CC_TWO_PI - 1.4901161193847656e-08) return 1;
    double a0 = fmod(arc[0], CC_TWO_PI), a1 = fmod(arc[1], CC_TWO_PI);
    if (a0 < 0) a0 += CC_TWO_PI;
    if (a1 < 0) a1 += CC_TWO_PI;
    if (a0 < a1) return theta >= a0 && theta <= a1;
    return !(theta < a0 && theta > a1);
}

double cc_polar_theta(const cc_draw_ctx *c, double v)
{
    double t = rescale(squish(v, polar_trange(c)), c->arc[0], c->arc[1], polar_trange(c));
    t = fmod(t, CC_TWO_PI); /* R's %%: in [0, 2 pi) */
    if (t < 0) t += CC_TWO_PI;
    return t * c->dir;
}

double cc_polar_r(const cc_draw_ctx *c, double v)
{
    return rescale(squish(v, polar_rrange(c)), c->rr[0], c->rr[1], polar_rrange(c));
}

void cc_polar_px(const cc_draw_ctx *c, double th, double r, double *px, double *py)
{
    double nx = (r * sin(th) + 0.5 - c->bx[0]) / (c->bx[1] - c->bx[0]);
    double ny = (r * cos(th) + 0.5 - c->by[0]) / (c->by[1] - c->by[0]);
    *px = c->px0 + nx * (c->px1 - c->px0);
    *py = c->py1 - ny * (c->py1 - c->py0);
}

void cc_polar_map(const cc_draw_ctx *c, double u, double v, double *px, double *py)
{
    double x = c->swap ? v : u, y = c->swap ? u : v;
    double th = cc_polar_theta(c, c->polar == 1 ? x : y), r = cc_polar_r(c, c->polar == 1 ? y : x);
    cc_polar_px(c, th, r, px, py);
}

/* ggplot2's spiral_arc_length() */
static double spiral_arc(double a, double t1, double t2)
{
    return 0.5 * a * ((t1 * sqrt(1 + t1 * t1) + asinh(t1)) - (t2 * sqrt(1 + t2 * t2) + asinh(t2)));
}

/* CoordPolar$distance() of one segment: the arc length of the spiral
 * through the end points in (theta, r^0.75), over that of a full turn. */
static double polar_dist(const cc_draw_ctx *c, double x0, double y0, double x1, double y1)
{
    if (c->swap) {
        double t = x0;
        x0 = y0, y0 = t;
        t = x1, x1 = y1, y1 = t;
    }
    const double *tr = polar_trange(c), *rr = polar_rrange(c);
    double ta = c->polar == 1 ? x0 : y0, tb = c->polar == 1 ? x1 : y1;
    double ra = c->polar == 1 ? y0 : x0, rb = c->polar == 1 ? y1 : x1;
    double r1 = pow(rescale(ra, c->rr[0] / 0.4, c->rr[1] / 0.4, rr), 0.75);
    double r2 = pow(rescale(rb, c->rr[0] / 0.4, c->rr[1] / 0.4, rr), 0.75);
    double t1 = rescale(ta, c->arc[0], c->arc[1], tr) * c->dir;
    double t2 = rescale(tb, c->arc[0], c->arc[1], tr) * c->dir;
    double slope = (r2 - r1) / (t2 - t1), dist = NAN;
    if (slope == slope && slope != 0 && !isinf(slope)) {
        double tint = t2 - r2 / slope;
        dist = spiral_arc(slope, t1 - tint, t2 - tint);
    } else if (slope == 0) {
        dist = r1 * (t2 - t1);
    } else if (isinf(slope)) {
        dist = r1 - r2;
    }
    return fabs(dist / spiral_arc(1 / CC_TWO_PI, 0, CC_TWO_PI));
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
    if (c->polar) {
        cc_map_xy(c, x, y, &l->x[l->n], &l->y[l->n]);
    } else {
        l->x[l->n] = x == x ? cc_map_x(c, x) : NAN;
        l->y[l->n] = y == y ? cc_map_y(c, y) : NAN;
    }
    l->n++;
}

void cc_dline_add(const cc_draw_ctx *c, cc_dline *l, double x, double y)
{
    if (c->polar) { /* coord_munch(): infinite values become the range ends */
        const double *fx = c->swap ? c->yr : c->xr, *fy = c->swap ? c->xr : c->yr;
        x = squish(x, fx), y = squish(y, fy);
    }
    int ok = isfinite(x) && isfinite(y);
    int bends = c->polar ? 1 : x != l->lx && y != l->ly; /* coord_trans(): oblique only */
    if (!cc_coord_linear(c) && l->has_last && ok && bends) {
        /* coord_munch(): floor(dist / 0.01) pieces (1 to 10000). For
         * coord_trans() the distance is in transformed units over the
         * panel diagonal; segments along an axis stay straight there. */
        double dist;
        if (c->polar) {
            dist = polar_dist(c, l->lx, l->ly, x, y);
        } else {
            double tx0 = c->tx ? cc_trans_apply((cc_trans)c->tx, l->lx) : l->lx;
            double tx1 = c->tx ? cc_trans_apply((cc_trans)c->tx, x) : x;
            double ty0 = c->ty ? cc_trans_apply((cc_trans)c->ty, l->ly) : l->ly;
            double ty1 = c->ty ? cc_trans_apply((cc_trans)c->ty, y) : y;
            double diag = hypot(c->xr[1] - c->xr[0], c->yr[1] - c->yr[0]);
            dist = hypot(tx1 - tx0, ty1 - ty0) / diag;
        }
        double extra = floor(dist / 0.01);
        if (!(extra >= 1)) extra = 1; /* NaN too */
        if (extra > 10000) extra = 10000;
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

void cc_geom_rect_path(const cc_draw_ctx *c, CcPath *p, double xmin, double xmax, double ymin, double ymax)
{
    if (!c->polar) {
        double x0 = cc_map_x(c, xmin), x1 = cc_map_x(c, xmax);
        double y0 = cc_map_y(c, ymax), y1 = cc_map_y(c, ymin);
        cc_path_rect(p, x0, y0, x1 - x0, y1 - y0);
        return;
    }
    cc_dline dl = { 0 };
    cc_dline_add(c, &dl, xmin, ymax);
    cc_dline_add(c, &dl, xmax, ymax);
    cc_dline_add(c, &dl, xmax, ymin);
    cc_dline_add(c, &dl, xmin, ymin);
    cc_dline_close(c, &dl);
    cc_dline_to_path(&dl, p);
    cc_path_close(p);
    cc_dline_free(&dl);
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

cc_key_data cc_geom_key_defaults(const cc_layer *l, const cc_theme *t)
{
    cc_ldata none;
    memset(&none, 0, sizeof none);
    if (t) {
        none.has_def = 1;
        none.def_colour = cc_theme_spec(t, l->geom->def.colour);
        none.def_fill = cc_theme_spec(t, l->geom->def.fill);
    }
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
    k.label_size = l->params.linewidth == l->params.linewidth ? l->params.linewidth : l->params.label_size;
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
