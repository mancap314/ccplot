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

void cc_path_init(CcPath *p) { memset(p, 0, sizeof *p); }

void cc_path_reset(CcPath *p)
{
    p->nverbs = 0;
    p->npts = 0;
    p->has_cur = 0;
    p->oom = 0;
}

void cc_path_free(CcPath *p)
{
    free(p->verbs);
    free(p->pts);
    cc_path_init(p);
}

static int push(CcPath *p, cc_verb v, const cc_pt *pts, int n)
{
    if (p->oom) return -1;
    if (grow((void **)&p->verbs, &p->verbs_cap, p->nverbs + 1, 1) ||
        grow((void **)&p->pts, &p->pts_cap, p->npts + n, sizeof(cc_pt))) {
        p->oom = 1;
        return -1;
    }
    p->verbs[p->nverbs++] = (unsigned char)v;
    for (int i = 0; i < n; i++) p->pts[p->npts++] = pts[i];
    return 0;
}

void cc_path_move_to(CcPath *p, double x, double y)
{
    cc_pt pt = { x, y };
    /* Consecutive move_to: replace the previous one. */
    if (p->nverbs > 0 && p->verbs[p->nverbs - 1] == CC_VERB_MOVE) {
        p->pts[p->npts - 1] = pt;
    } else if (push(p, CC_VERB_MOVE, &pt, 1)) {
        return;
    }
    p->cur = p->start = pt;
    p->has_cur = 1;
}

static void ensure_cur(CcPath *p, double x, double y)
{
    if (!p->has_cur) cc_path_move_to(p, x, y);
}

void cc_path_line_to(CcPath *p, double x, double y)
{
    ensure_cur(p, x, y);
    cc_pt pt = { x, y };
    if (push(p, CC_VERB_LINE, &pt, 1)) return;
    p->cur = pt;
}

void cc_path_cubic_to(CcPath *p, double c1x, double c1y, double c2x, double c2y,
                      double x, double y)
{
    ensure_cur(p, c1x, c1y);
    cc_pt pts[3] = { { c1x, c1y }, { c2x, c2y }, { x, y } };
    if (push(p, CC_VERB_CUBIC, pts, 3)) return;
    p->cur = pts[2];
}

void cc_path_quad_to(CcPath *p, double cx, double cy, double x, double y)
{
    ensure_cur(p, cx, cy);
    /* Exact degree elevation: c1 = p0 + 2/3 (c - p0), c2 = p1 + 2/3 (c - p1). */
    cc_pt p0 = p->cur;
    cc_path_cubic_to(p, p0.x + 2.0 / 3.0 * (cx - p0.x), p0.y + 2.0 / 3.0 * (cy - p0.y),
                     x + 2.0 / 3.0 * (cx - x), y + 2.0 / 3.0 * (cy - y), x, y);
}

void cc_path_close(CcPath *p)
{
    if (!p->has_cur) return;
    if (p->nverbs > 0 && p->verbs[p->nverbs - 1] == CC_VERB_CLOSE) return;
    if (push(p, CC_VERB_CLOSE, NULL, 0)) return;
    p->cur = p->start;
    /* After close, drawing continues from the sub-path start (a new sub-path
     * begins implicitly on the next line_to, as in PostScript). */
    p->has_cur = 0;
    cc_path_move_to(p, p->start.x, p->start.y);
}

void cc_path_arc(CcPath *p, double cx, double cy, double r, double a0, double a1)
{
    double sweep = a1 - a0;
    cc_pt s = { cx + r * cos(a0), cy + r * sin(a0) };
    if (p->has_cur && p->nverbs > 0 && p->verbs[p->nverbs - 1] != CC_VERB_MOVE)
        cc_path_line_to(p, s.x, s.y);
    else
        cc_path_move_to(p, s.x, s.y);
    if (r <= 0 || sweep == 0) return;

    int n = (int)ceil(fabs(sweep) / (CC_PI / 2) - 1e-9);
    if (n < 1) n = 1;
    double step = sweep / n;
    double k = 4.0 / 3.0 * tan(step / 4); /* control-point distance factor */
    double a = a0;
    for (int i = 0; i < n; i++) {
        double b = (i == n - 1) ? a1 : a + step;
        double ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b);
        cc_path_cubic_to(p, cx + r * (ca - k * sa), cy + r * (sa + k * ca),
                         cx + r * (cb + k * sb), cy + r * (sb - k * cb),
                         cx + r * cb, cy + r * sb);
        a = b;
    }
}

void cc_path_rect(CcPath *p, double x, double y, double w, double h)
{
    cc_path_move_to(p, x, y);
    cc_path_line_to(p, x + w, y);
    cc_path_line_to(p, x + w, y + h);
    cc_path_line_to(p, x, y + h);
    cc_path_close(p);
}

void cc_path_circle(CcPath *p, double cx, double cy, double r)
{
    p->has_cur = 0; /* start a fresh sub-path, no connecting line */
    cc_path_arc(p, cx, cy, r, 0, 2 * CC_PI);
    cc_path_close(p);
}

void cc_path_polygon(CcPath *p, const cc_pt *pts, int n)
{
    if (n <= 0) return;
    cc_path_move_to(p, pts[0].x, pts[0].y);
    for (int i = 1; i < n; i++) cc_path_line_to(p, pts[i].x, pts[i].y);
    cc_path_close(p);
}
