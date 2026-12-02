/* SPDX-License-Identifier: MIT */
#include "raster/path.h"

#include <stdlib.h>
#include <string.h>

/* Grows *buf so it can hold `need` elements of `size` bytes. */
static int grow(void **buf, int *cap, int need, size_t size)
{
    if (need <= *cap) return 0;
    int ncap = *cap ? *cap : 16;
    while (ncap < need) ncap *= 2;
    void *nb = realloc(*buf, (size_t)ncap * size);
    if (!nb) return -1;
    *buf = nb;
    *cap = ncap;
    return 0;
}

void cy_path_init(CyPath *p) { memset(p, 0, sizeof *p); }

void cy_path_reset(CyPath *p)
{
    p->nverbs = 0;
    p->npts = 0;
    p->has_cur = 0;
    p->oom = 0;
}

void cy_path_free(CyPath *p)
{
    free(p->verbs);
    free(p->pts);
    cy_path_init(p);
}

static int push(CyPath *p, cy_verb v, const cy_pt *pts, int n)
{
    if (p->oom) return -1;
    if (grow((void **)&p->verbs, &p->verbs_cap, p->nverbs + 1, 1) ||
        grow((void **)&p->pts, &p->pts_cap, p->npts + n, sizeof(cy_pt))) {
        p->oom = 1;
        return -1;
    }
    p->verbs[p->nverbs++] = (unsigned char)v;
    for (int i = 0; i < n; i++) p->pts[p->npts++] = pts[i];
    return 0;
}

void cy_path_move_to(CyPath *p, double x, double y)
{
    cy_pt pt = { x, y };
    /* Consecutive move_to: replace the previous one. */
    if (p->nverbs > 0 && p->verbs[p->nverbs - 1] == CY_VERB_MOVE) {
        p->pts[p->npts - 1] = pt;
    } else if (push(p, CY_VERB_MOVE, &pt, 1)) {
        return;
    }
    p->cur = p->start = pt;
    p->has_cur = 1;
}

static void ensure_cur(CyPath *p, double x, double y)
{
    if (!p->has_cur) cy_path_move_to(p, x, y);
}

void cy_path_line_to(CyPath *p, double x, double y)
{
    ensure_cur(p, x, y);
    cy_pt pt = { x, y };
    if (push(p, CY_VERB_LINE, &pt, 1)) return;
    p->cur = pt;
}

void cy_path_cubic_to(CyPath *p, double c1x, double c1y, double c2x, double c2y,
                      double x, double y)
{
    ensure_cur(p, c1x, c1y);
    cy_pt pts[3] = { { c1x, c1y }, { c2x, c2y }, { x, y } };
    if (push(p, CY_VERB_CUBIC, pts, 3)) return;
    p->cur = pts[2];
}

void cy_path_quad_to(CyPath *p, double cx, double cy, double x, double y)
{
    ensure_cur(p, cx, cy);
    /* Exact degree elevation: c1 = p0 + 2/3 (c - p0), c2 = p1 + 2/3 (c - p1). */
    cy_pt p0 = p->cur;
    cy_path_cubic_to(p, p0.x + 2.0 / 3.0 * (cx - p0.x), p0.y + 2.0 / 3.0 * (cy - p0.y),
                     x + 2.0 / 3.0 * (cx - x), y + 2.0 / 3.0 * (cy - y), x, y);
}

void cy_path_close(CyPath *p)
{
    if (!p->has_cur) return;
    if (p->nverbs > 0 && p->verbs[p->nverbs - 1] == CY_VERB_CLOSE) return;
    if (push(p, CY_VERB_CLOSE, NULL, 0)) return;
    p->cur = p->start;
    /* After close, drawing continues from the sub-path start (a new sub-path
     * begins implicitly on the next line_to, as in PostScript). */
    p->has_cur = 0;
    cy_path_move_to(p, p->start.x, p->start.y);
}

void cy_path_arc(CyPath *p, double cx, double cy, double r, double a0, double a1)
{
    double sweep = a1 - a0;
    cy_pt s = { cx + r * cos(a0), cy + r * sin(a0) };
    if (p->has_cur && p->nverbs > 0 && p->verbs[p->nverbs - 1] != CY_VERB_MOVE)
        cy_path_line_to(p, s.x, s.y);
    else
        cy_path_move_to(p, s.x, s.y);
    if (r <= 0 || sweep == 0) return;

    int n = (int)ceil(fabs(sweep) / (CY_PI / 2) - 1e-9);
    if (n < 1) n = 1;
    double step = sweep / n;
    double k = 4.0 / 3.0 * tan(step / 4); /* control-point distance factor */
    double a = a0;
    for (int i = 0; i < n; i++) {
        double b = (i == n - 1) ? a1 : a + step;
        double ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b);
        cy_path_cubic_to(p, cx + r * (ca - k * sa), cy + r * (sa + k * ca),
                         cx + r * (cb + k * sb), cy + r * (sb - k * cb),
                         cx + r * cb, cy + r * sb);
        a = b;
    }
}

void cy_path_rect(CyPath *p, double x, double y, double w, double h)
{
    cy_path_move_to(p, x, y);
    cy_path_line_to(p, x + w, y);
    cy_path_line_to(p, x + w, y + h);
    cy_path_line_to(p, x, y + h);
    cy_path_close(p);
}

void cy_path_circle(CyPath *p, double cx, double cy, double r)
{
    p->has_cur = 0; /* start a fresh sub-path, no connecting line */
    cy_path_arc(p, cx, cy, r, 0, 2 * CY_PI);
    cy_path_close(p);
}

void cy_path_polygon(CyPath *p, const cy_pt *pts, int n)
{
    if (n <= 0) return;
    cy_path_move_to(p, pts[0].x, pts[0].y);
    for (int i = 1; i < n; i++) cy_path_line_to(p, pts[i].x, pts[i].y);
    cy_path_close(p);
}

/* ------------------------------------------------------------------------ */
/* Polysets and flattening                                                   */
/* ------------------------------------------------------------------------ */

void cy_polyset_init(cy_polyset *s) { memset(s, 0, sizeof *s); }

void cy_polyset_reset(cy_polyset *s)
{
    s->npts = 0;
    s->ncont = 0;
    s->oom = 0;
}

void cy_polyset_free(cy_polyset *s)
{
    free(s->pts);
    free(s->starts);
    free(s->closed);
    cy_polyset_init(s);
}

/* Drops the last contour if it has no points. */
static void drop_empty_last(cy_polyset *s)
{
    if (s->ncont > 0 && s->starts[s->ncont - 1] == s->npts) s->ncont--;
}

void cy_polyset_begin(cy_polyset *s)
{
    if (s->oom) return;
    drop_empty_last(s);
    int cap = s->cont_cap;
    if (grow((void **)&s->starts, &cap, s->ncont + 1, sizeof(int))) { s->oom = 1; return; }
    cap = s->cont_cap;
    if (grow((void **)&s->closed, &cap, s->ncont + 1, 1)) { s->oom = 1; return; }
    s->cont_cap = cap;
    s->starts[s->ncont] = s->npts;
    s->closed[s->ncont] = 0;
    s->ncont++;
}

void cy_polyset_add(cy_polyset *s, cy_pt p)
{
    if (s->oom) return;
    if (s->ncont == 0) cy_polyset_begin(s);
    if (s->npts > s->starts[s->ncont - 1]) {
        cy_pt q = s->pts[s->npts - 1];
        if (q.x == p.x && q.y == p.y) return;
    }
    if (grow((void **)&s->pts, &s->pts_cap, s->npts + 1, sizeof(cy_pt))) { s->oom = 1; return; }
    s->pts[s->npts++] = p;
}

void cy_polyset_set_closed(cy_polyset *s, int closed)
{
    if (s->ncont == 0) return;
    int i = s->ncont - 1;
    /* A closed contour does not repeat its first point at the end. */
    if (closed) {
        int st = s->starts[i];
        while (s->npts - st > 1 && s->pts[s->npts - 1].x == s->pts[st].x &&
               s->pts[s->npts - 1].y == s->pts[st].y)
            s->npts--;
    }
    s->closed[i] = (unsigned char)(closed != 0);
}

static void flatten_cubic(cy_polyset *out, cy_pt p0, cy_pt p1, cy_pt p2, cy_pt p3, double tol)
{
    /* Wang's formula: n = ceil(sqrt(3*2/8 * L / tol)),
     * L = max |p_i - 2 p_{i+1} + p_{i+2}|. */
    double ax = p0.x - 2 * p1.x + p2.x, ay = p0.y - 2 * p1.y + p2.y;
    double bx = p1.x - 2 * p2.x + p3.x, by = p1.y - 2 * p2.y + p3.y;
    /* (fmax and ceil spelled out: they are library calls on x86-64 without
     * SSE4.1; the same results) */
    double la = ax * ax + ay * ay, lb = bx * bx + by * by;
    double L = sqrt(la > lb || lb != lb ? la : lb);
    double v = sqrt(0.75 * L / tol);
    int n;
    if (v > 512) {
        n = 512;
    } else {
        n = (int)v;
        n += v > n;
    }
    if (n < 1) n = 1;
    for (int i = 1; i <= n; i++) {
        double t = (double)i / n, u = 1 - t;
        double b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
        cy_pt q = { b0 * p0.x + b1 * p1.x + b2 * p2.x + b3 * p3.x,
                    b0 * p0.y + b1 * p1.y + b2 * p2.y + b3 * p3.y };
        if (i == n) q = p3; /* exact end point */
        cy_polyset_add(out, q);
    }
}

void cy_path_flatten(const CyPath *p, cy_affine m, double tol, cy_polyset *out)
{
    if (tol <= 0) tol = CY_FLATTEN_TOL;
    int k = 0;
    /* A contour starts only when something is drawn after a move, so a bare
     * move (e.g. the implicit one after close) never yields a stray point. */
    int open = 0;
    cy_pt last = { 0, 0 };
    for (int i = 0; i < p->nverbs; i++) {
        cy_verb v = (cy_verb)p->verbs[i];
        if ((v == CY_VERB_LINE || v == CY_VERB_CUBIC) && !open) {
            cy_polyset_begin(out);
            cy_polyset_add(out, last);
            open = 1;
        }
        switch (v) {
        case CY_VERB_MOVE:
            last = cy_affine_apply(m, p->pts[k++]);
            open = 0;
            break;
        case CY_VERB_LINE:
            last = cy_affine_apply(m, p->pts[k++]);
            cy_polyset_add(out, last);
            break;
        case CY_VERB_CUBIC: {
            cy_pt c1 = cy_affine_apply(m, p->pts[k]);
            cy_pt c2 = cy_affine_apply(m, p->pts[k + 1]);
            cy_pt e = cy_affine_apply(m, p->pts[k + 2]);
            k += 3;
            flatten_cubic(out, last, c1, c2, e, tol);
            last = e;
            break;
        }
        case CY_VERB_CLOSE:
            if (open) cy_polyset_set_closed(out, 1);
            open = 0;
            break;
        }
    }
    drop_empty_last(out);
}
