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
double cy_geom_resolution(const cy_vec *v)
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

static cy_rgba parse_or_na(const char *s)
{
    cy_rgba c = { 0, 0, 0, 0 };
    if (s) cy_color_parse(s, &c);
    return c;
}

cy_rgba cy_geom_colour(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->colour_v) return d->colour_v[i];
    if (l->params.colour) return parse_or_na(l->params.colour);
    if (d->has_def) return d->def_colour;
    return parse_or_na(l->geom->def.colour);
}

cy_rgba cy_geom_fill(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->fill_v) return d->fill_v[i];
    if (l->params.fill) return parse_or_na(l->params.fill);
    if (d->has_def) return d->def_fill;
    return parse_or_na(l->geom->def.fill);
}

static int set(double v) { return v == v; }

double cy_geom_size(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->size_v) return d->size_v[i];
    return set(l->params.size) ? l->params.size : l->geom->def.size;
}

double cy_geom_alpha(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->alpha_v) return d->alpha_v[i];
    return set(l->params.alpha) ? l->params.alpha : l->geom->def.alpha;
}

double cy_geom_linewidth(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->linewidth_v) return d->linewidth_v[i];
    return set(l->params.linewidth) ? l->params.linewidth : l->geom->def.linewidth;
}

double cy_geom_shape(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->shape_v) return d->shape_v[i];
    return set(l->params.shape) ? l->params.shape : l->geom->def.shape;
}

double cy_geom_stroke(const cy_layer *l)
{
    return set(l->params.stroke) ? l->params.stroke : l->geom->def.stroke;
}

const char *cy_geom_linetype(const cy_ldata *d, const cy_layer *l, int i)
{
    if (d->linetype_v) return d->linetype_v[i];
    if (l->params.linetype) return l->params.linetype;
    return l->geom->def.linetype;
}

cy_rgba cy_with_alpha(cy_rgba c, double alpha)
{
    if (alpha == alpha) c.a = (float)alpha;
    return c;
}

double cy_coord_value(int trans, double v, const double range[2])
{
    if (isinf(v)) return v < 0 ? range[0] : range[1];
    double t = cy_trans_apply((cy_trans)trans, v);
    if (isinf(t)) return t < 0 ? range[0] : range[1];
    return t;
}

#define CY_TWO_PI 6.28318530717958647692

/* the theta and r ranges of the plot */
static const double *polar_trange(const cy_draw_ctx *c) { return c->polar == 1 ? c->xr : c->yr; }
static const double *polar_rrange(const cy_draw_ctx *c) { return c->polar == 1 ? c->yr : c->xr; }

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

int cy_in_arc(double theta, const double arc[2])
{
    if (fabs(arc[1] - arc[0]) > CY_TWO_PI - 1.4901161193847656e-08) return 1;
    double a0 = fmod(arc[0], CY_TWO_PI), a1 = fmod(arc[1], CY_TWO_PI);
    if (a0 < 0) a0 += CY_TWO_PI;
    if (a1 < 0) a1 += CY_TWO_PI;
    if (a0 < a1) return theta >= a0 && theta <= a1;
    return !(theta < a0 && theta > a1);
}

double cy_polar_theta(const cy_draw_ctx *c, double v)
{
    double t = rescale(squish(v, polar_trange(c)), c->arc[0], c->arc[1], polar_trange(c));
    t = fmod(t, CY_TWO_PI); /* R's %%: in [0, 2 pi) */
    if (t < 0) t += CY_TWO_PI;
    return t * c->dir;
}

double cy_polar_r(const cy_draw_ctx *c, double v)
{
    return rescale(squish(v, polar_rrange(c)), c->rr[0], c->rr[1], polar_rrange(c));
}

void cy_polar_px(const cy_draw_ctx *c, double th, double r, double *px, double *py)
{
    double nx = (r * sin(th) + 0.5 - c->bx[0]) / (c->bx[1] - c->bx[0]);
    double ny = (r * cos(th) + 0.5 - c->by[0]) / (c->by[1] - c->by[0]);
    *px = c->px0 + nx * (c->px1 - c->px0);
    *py = c->py1 - ny * (c->py1 - c->py0);
}

void cy_polar_map(const cy_draw_ctx *c, double u, double v, double *px, double *py)
{
    double x = c->swap ? v : u, y = c->swap ? u : v;
    double th = cy_polar_theta(c, c->polar == 1 ? x : y), r = cy_polar_r(c, c->polar == 1 ? y : x);
    cy_polar_px(c, th, r, px, py);
}

/* ggplot2's spiral_arc_length() */
static double spiral_arc(double a, double t1, double t2)
{
    return 0.5 * a * ((t1 * sqrt(1 + t1 * t1) + asinh(t1)) - (t2 * sqrt(1 + t2 * t2) + asinh(t2)));
}

/* CoordPolar$distance() of one segment: the arc length of the spiral
 * through the end points in (theta, r^0.75), over that of a full turn. */
static double polar_dist(const cy_draw_ctx *c, double x0, double y0, double x1, double y1)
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
    return fabs(dist / spiral_arc(1 / CY_TWO_PI, 0, CY_TWO_PI));
}

void cy_dline_reset(cy_dline *l)
{
    l->n = 0;
    l->has_last = 0;
}

static void dline_push(const cy_draw_ctx *c, cy_dline *l, double x, double y)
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
        cy_map_xy(c, x, y, &l->x[l->n], &l->y[l->n]);
    } else {
        l->x[l->n] = x == x ? cy_map_x(c, x) : NAN;
        l->y[l->n] = y == y ? cy_map_y(c, y) : NAN;
    }
    l->n++;
}

void cy_dline_add(const cy_draw_ctx *c, cy_dline *l, double x, double y)
{
    if (c->polar) { /* coord_munch(): infinite values become the range ends */
        const double *fx = c->swap ? c->yr : c->xr, *fy = c->swap ? c->xr : c->yr;
        x = squish(x, fx), y = squish(y, fy);
    }
    int ok = isfinite(x) && isfinite(y);
    int bends = c->polar ? 1 : x != l->lx && y != l->ly; /* coord_trans(): oblique only */
    if (!cy_coord_linear(c) && l->has_last && ok && bends) {
        /* coord_munch(): floor(dist / 0.01) pieces (1 to 10000). For
         * coord_trans() the distance is in transformed units over the
         * panel diagonal; segments along an axis stay straight there. */
        double dist;
        if (c->polar) {
            dist = polar_dist(c, l->lx, l->ly, x, y);
        } else {
            double tx0 = c->tx ? cy_trans_apply((cy_trans)c->tx, l->lx) : l->lx;
            double tx1 = c->tx ? cy_trans_apply((cy_trans)c->tx, x) : x;
            double ty0 = c->ty ? cy_trans_apply((cy_trans)c->ty, l->ly) : l->ly;
            double ty1 = c->ty ? cy_trans_apply((cy_trans)c->ty, y) : y;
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

void cy_dline_close(const cy_draw_ctx *c, cy_dline *l)
{
    if (!cy_coord_linear(c) && l->n > 0 && l->has_last) cy_dline_add(c, l, l->fx, l->fy);
}

void cy_dline_to_path(const cy_dline *l, CyPath *p)
{
    for (int i = 0; i < l->n; i++) {
        if (i == 0) cy_path_move_to(p, l->x[i], l->y[i]);
        else cy_path_line_to(p, l->x[i], l->y[i]);
    }
}

void cy_dline_free(cy_dline *l)
{
    free(l->x);
    free(l->y);
    l->x = l->y = NULL;
    l->n = l->cap = 0;
}

void cy_geom_rect_path(const cy_draw_ctx *c, CyPath *p, double xmin, double xmax, double ymin, double ymax)
{
    if (!c->polar) {
        double x0 = cy_map_x(c, xmin), x1 = cy_map_x(c, xmax);
        double y0 = cy_map_y(c, ymax), y1 = cy_map_y(c, ymin);
        cy_path_rect(p, x0, y0, x1 - x0, y1 - y0);
        return;
    }
    cy_dline dl = { 0 };
    cy_dline_add(c, &dl, xmin, ymax);
    cy_dline_add(c, &dl, xmax, ymax);
    cy_dline_add(c, &dl, xmax, ymin);
    cy_dline_add(c, &dl, xmin, ymin);
    cy_dline_close(c, &dl);
    cy_dline_to_path(&dl, p);
    cy_path_close(p);
    cy_dline_free(&dl);
}

void cy_draw_polyline(CyCanvas *cv, const double *x, const double *y, int n, cy_rgba col,
                      double lwd_px, const char *linetype, int round_ends)
{
    if (n < 1 || col.a <= 0 || !(lwd_px > 0)) return;
    cy_stroke_style st = cy_stroke_style_default(lwd_px);
    st.cap = round_ends ? CY_CAP_ROUND : CY_CAP_BUTT;
    st.join = CY_JOIN_ROUND;
    if (linetype && cy_stroke_set_linetype(&st, linetype) == 1) return; /* blank */
    CyPath p;
    cy_path_init(&p);
    int started = 0;
    for (int i = 0; i < n; i++) {
        if (!(x[i] == x[i]) || !(y[i] == y[i])) { /* NA breaks the line */
            started = 0;
            continue;
        }
        if (!started) cy_path_move_to(&p, x[i], y[i]);
        else cy_path_line_to(&p, x[i], y[i]);
        started = 1;
    }
    cy_canvas_stroke_path(cv, &p, &st, col);
    cy_path_free(&p);
}

/* ------------------------------------------------------------------------ */
/* coord_3d()                                                                */
/* ------------------------------------------------------------------------ */

int cy_map3d(const cy_draw_ctx *c, const cy_ldata *d, int i, double *px, double *py, double *depth)
{
    const double *x = cy_ldata_num(d, CY_A_X), *y = cy_ldata_num(d, CY_A_Y), *z = cy_ldata_num(d, CY_A_Z);
    if (!x || !y) return 0;
    double zv = z ? z[i] : c->f3->zr[0];
    if (!(x[i] == x[i]) || !(y[i] == y[i]) || !(zv == zv)) return 0;
    cy_frame3d_map(c->f3, x[i], y[i], zv, px, py, depth);
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Arrows (grid's arrow())                                                    */
/* ------------------------------------------------------------------------ */

int cy_arrow_ends(const cy_layer *l)
{
    const CyArrow *a = &l->params.arrow;
    if (!a->set_ || !(a->length > 0)) return 0;
    return strcmp(a->ends, "first") == 0 ? 1 : strcmp(a->ends, "both") == 0 ? 3 : 2;
}

cy_rgba cy_arrow_fill(const cy_ldata *d, const cy_layer *l, int i)
{
    cy_rgba f = cy_geom_colour(d, l, i);
    if (l->params.arrow_fill) {
        cy_rgba v;
        if (cy_color_parse(l->params.arrow_fill, &v) == 0) f = v;
    }
    return cy_with_alpha(f, cy_geom_alpha(d, l, i));
}

/* One head with its tip at (tx, ty), pointing away from (px, py). */
static void arrow_head(const cy_draw_ctx *c, const CyArrow *a, double tx, double ty, double px, double py,
                       cy_rgba col, cy_rgba fill, const cy_stroke_style *st, int stroke)
{
    double th = atan2(py - ty, px - tx), an = a->angle * 3.14159265358979323846 / 180;
    double len = a->length * c->dpi;
    CyPath p;
    cy_path_init(&p);
    cy_path_move_to(&p, tx + len * cos(th + an), ty + len * sin(th + an));
    cy_path_line_to(&p, tx, ty);
    cy_path_line_to(&p, tx + len * cos(th - an), ty + len * sin(th - an));
    if (strcmp(a->type, "closed") == 0) {
        cy_path_close(&p);
        if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
    }
    if (stroke) cy_canvas_stroke_path(c->cv, &p, st, col);
    cy_path_free(&p);
}

void cy_draw_arrows(const cy_draw_ctx *c, const CyArrow *a, int ends, const double *x, const double *y, int n,
                    cy_rgba col, cy_rgba fill, double lwd_px, const char *linetype)
{
    if (!ends || !a || !a->set_ || n < 2) return;
    cy_stroke_style st = cy_stroke_style_default(lwd_px > 0 ? lwd_px : 0);
    st.cap = CY_CAP_BUTT;
    st.join = CY_JOIN_ROUND;
    int stroke = col.a > 0 && lwd_px > 0 && !(linetype && cy_stroke_set_linetype(&st, linetype) == 1);
    /* the finite points at each end, and their neighbours */
    int first = -1, last = -1;
    for (int i = 0; i < n; i++)
        if (isfinite(x[i]) && isfinite(y[i])) {
            if (first < 0) first = i;
            last = i;
        }
    if (first < 0 || first == last) return;
    if (ends & 2) {
        int j = last - 1;
        while (j >= first && (!isfinite(x[j]) || !isfinite(y[j]) || (x[j] == x[last] && y[j] == y[last]))) j--;
        if (j >= first) arrow_head(c, a, x[last], y[last], x[j], y[j], col, fill, &st, stroke);
    }
    if (ends & 1) {
        int j = first + 1;
        while (j <= last && (!isfinite(x[j]) || !isfinite(y[j]) || (x[j] == x[first] && y[j] == y[first]))) j++;
        if (j <= last) arrow_head(c, a, x[first], y[first], x[j], y[j], col, fill, &st, stroke);
    }
}

/* ------------------------------------------------------------------------ */
/* Legend keys (ggplot2's draw_key_*)                                        */
/* ------------------------------------------------------------------------ */

cy_key_data cy_geom_key_defaults(const cy_layer *l, const cy_theme *t)
{
    cy_ldata none;
    memset(&none, 0, sizeof none);
    if (t) {
        none.has_def = 1;
        none.def_colour = cy_theme_spec(t, l->geom->def.colour);
        none.def_fill = cy_theme_spec(t, l->geom->def.fill);
    }
    cy_key_data k;
    memset(&k, 0, sizeof k);
    k.colour = cy_geom_colour(&none, l, 0);
    k.fill = cy_geom_fill(&none, l, 0);
    k.size = cy_geom_size(&none, l, 0);
    k.alpha = cy_geom_alpha(&none, l, 0);
    k.shape = cy_geom_shape(&none, l, 0);
    k.stroke = cy_geom_stroke(l);
    k.linewidth = cy_geom_linewidth(&none, l, 0);
    k.linetype = cy_geom_linetype(&none, l, 0);
    k.label = "a";
    k.face = CY_FACE_PLAIN;
    k.se = l->params.se;
    k.label_padding = l->params.label_padding;
    k.label_r = l->params.label_r;
    k.label_size = l->params.linewidth == l->params.linewidth ? l->params.linewidth : l->params.label_size;
    if (l->params.arrow.set_ && l->params.arrow.length > 0 && l->geom->draw_key == cy_draw_key_path) {
        k.arrow = &l->params.arrow;
        k.arrow_fill = cy_arrow_fill(&none, l, 0);
        k.arrow_fill_set = l->params.arrow_fill != NULL;
    }
    return k;
}

void cy_draw_key_point(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    if (!(k->shape == k->shape) || !(k->size == k->size)) return;
    double st = k->stroke == k->stroke ? k->stroke : 0.5;
    cy_canvas_point(c->cv, (int)k->shape, 0.5 * (x0 + x1), 0.5 * (y0 + y1),
                    cy_pt_px(c, k->size * CY_PT + st * CY_STROKE / 2), cy_lwd_px(c, st * CY_STROKE / 2),
                    cy_with_alpha(k->colour, k->alpha), cy_with_alpha(k->fill, k->alpha));
}

void cy_draw_key_path(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    double y = 0.5 * (y0 + y1), w = x1 - x0;
    double xs[2] = { x0 + 0.1 * w, x0 + 0.9 * w }, ys[2] = { y, y };
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    cy_rgba col = cy_with_alpha(k->colour, k->alpha);
    cy_draw_polyline(c->cv, xs, ys, 2, col, cy_lwd_px(c, lwv * CY_PT), k->linetype, 0);
    if (k->arrow) { /* draw_key_path: the layer's arrow, at its own size */
        const CyArrow *a = k->arrow;
        int ends = strcmp(a->ends, "first") == 0 ? 1 : strcmp(a->ends, "both") == 0 ? 3 : 2;
        cy_rgba fill = k->arrow_fill_set ? cy_with_alpha(k->arrow_fill, k->alpha) : col;
        cy_draw_arrows(c, a, ends, xs, ys, 2, col, fill, cy_lwd_px(c, lwv * CY_PT), k->linetype);
    }
}

void cy_draw_key_vline(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    double x = 0.5 * (x0 + x1), h = y1 - y0;
    double xs[2] = { x, x }, ys[2] = { y0 + 0.1 * h, y0 + 0.9 * h };
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    cy_draw_polyline(c->cv, xs, ys, 2, cy_with_alpha(k->colour, k->alpha), cy_lwd_px(c, lwv * CY_PT),
                     k->linetype, 0);
}

void cy_draw_key_abline(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    double xs[2] = { x0, x1 }, ys[2] = { y1, y0 };
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    cy_draw_polyline(c->cv, xs, ys, 2, cy_with_alpha(k->colour, k->alpha), cy_lwd_px(c, lwv * CY_PT),
                     k->linetype, 0);
}

/* draw_key_polygon: a rectangle inset by the line width (in mm). */
void cy_draw_key_polygon(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    double lwv = k->linewidth == k->linewidth ? k->linewidth : 0.5;
    double inset = 0.5 * lwv / 25.4 * c->dpi; /* unit(lwd, "mm") off the full size */
    cy_rgba fill = cy_with_alpha(k->fill, k->alpha);
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, x0 + inset, y0 + inset, x1 - x0 - 2 * inset, y1 - y0 - 2 * inset);
    if (fill.a > 0) cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, fill);
    if (k->colour.a > 0 && lwv > 0) {
        cy_stroke_style st = cy_stroke_style_default(cy_lwd_px(c, lwv * CY_PT));
        st.join = CY_JOIN_MITER;
        if (!k->linetype || cy_stroke_set_linetype(&st, k->linetype) != 1)
            cy_canvas_stroke_path(c->cv, &p, &st, k->colour);
    }
    cy_path_free(&p);
}

/* draw_key_rect: the whole key filled with fill (or colour), no border. */
void cy_draw_key_rect(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    cy_rgba f = k->fill.a > 0 ? k->fill : k->colour;
    f = cy_with_alpha(f, k->alpha);
    if (f.a <= 0) return;
    CyPath p;
    cy_path_init(&p);
    cy_path_rect(&p, x0, y0, x1 - x0, y1 - y0);
    cy_canvas_fill_path(c->cv, &p, CY_FILL_NONZERO, f);
    cy_path_free(&p);
}

void cy_draw_key_text(const cy_draw_ctx *c, const cy_key_data *k, double x0, double y0, double x1, double y1)
{
    double size = k->size == k->size ? k->size : 3.88;
    cy_canvas_text(c->cv, c->fs, k->face, cy_pt_px(c, size * CY_PT), 1.2, k->label ? k->label : "a",
                   0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5, 0.5, 0, cy_with_alpha(k->colour, k->alpha));
}
