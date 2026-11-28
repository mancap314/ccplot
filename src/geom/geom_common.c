/* SPDX-License-Identifier: MIT */
#include "geom/geom.h"
#include "raster/stroke.h"

#include <math.h>
#include <string.h>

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
