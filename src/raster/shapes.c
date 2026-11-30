/* SPDX-License-Identifier: MIT */
#include "raster/shapes.h"
#include "draw/dlist.h"
#include "raster/raster.h"
#include "raster/stroke.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
 * Symbol geometry follows the R graphics engine's conventions. The basic
 * radius is 0.375 x the symbol size. Squares, diamonds and triangles are
 * scaled to have the same area as the circle where R does so (the constants
 * below), and triangles point up on screen.
 */
#define RADIUS 0.375
#define SMALL 0.25
#define SQRC 0.88622692545275801364 /* sqrt(pi / 4)                 */
#define DMDC 1.25331413731550025119 /* sqrt(pi / 4) * sqrt(2)       */
#define TRC0 1.55512030155621416073 /* sqrt(4 * pi / (3 * sqrt(3))) */
#define TRC1 1.34677368708859836060 /* TRC0 * sqrt(3) / 2           */
#define TRC2 0.77756015077810708036 /* TRC0 / 2                     */
#define SQRT2 1.41421356237309504880

typedef struct {
    CcPath outline; /* closed shapes: filled and/or stroked */
    CcPath lines;   /* open strokes: stroked only */
} symbol_paths;

static void square(CcPath *p, double x, double y, double h)
{
    cc_path_rect(p, x - h, y - h, 2 * h, 2 * h);
}

static void diamond(CcPath *p, double x, double y, double h)
{
    cc_pt d[4] = { { x - h, y }, { x, y - h }, { x + h, y }, { x, y + h } };
    cc_path_polygon(p, d, 4);
}

/* Triangle with circumradius-style parameters from the R engine. `up` = 1
 * points up on screen (y decreases upwards). */
static void triangle(CcPath *p, double x, double y, double base, int up)
{
    double r = TRC0 * base, yc = TRC2 * base, xc = TRC1 * base;
    double s = up ? 1.0 : -1.0;
    cc_pt t[3] = { { x, y - s * r }, { x + xc, y + s * yc }, { x - xc, y + s * yc } };
    cc_path_polygon(p, t, 3);
}

static void segment(CcPath *p, double x0, double y0, double x1, double y1)
{
    cc_path_move_to(p, x0, y0);
    cc_path_line_to(p, x1, y1);
}

static void plus(CcPath *p, double x, double y, double h)
{
    segment(p, x - h, y, x + h, y);
    segment(p, x, y - h, x, y + h);
}

static void times(CcPath *p, double x, double y, double h)
{
    segment(p, x - h, y - h, x + h, y + h);
    segment(p, x - h, y + h, x + h, y - h);
}

/* how to paint the outline path */
enum { STROKE, FILL_COL, FILL_COL_BORDER, FILL_BG_BORDER };

/* The symbol's outline (o) and line (l) paths at (x, y); returns the paint
 * mode of the outline. */
static int build(int pch, double x, double y, double size, CcPath *o, CcPath *l)
{
    const double R = RADIUS * size;
    int mode = STROKE;

    switch (pch) {
    case 0: square(o, x, y, R); break;
    case 1: cc_path_circle(o, x, y, R); break;
    case 2: triangle(o, x, y, R, 1); break;
    case 3: plus(l, x, y, SQRT2 * R); break;
    case 4: times(l, x, y, R); break;
    case 5: diamond(o, x, y, SQRT2 * R); break;
    case 6: triangle(o, x, y, R, 0); break;
    case 7: square(o, x, y, R); times(l, x, y, R); break;
    case 8: times(l, x, y, R); plus(l, x, y, SQRT2 * R); break;
    case 9: diamond(o, x, y, SQRT2 * R); plus(l, x, y, SQRT2 * R); break;
    case 10: cc_path_circle(o, x, y, R); plus(l, x, y, R); break;
    case 11: { /* two superimposed triangles (star of David) */
        double r = TRC0 * R, yc = 0.5 * (TRC2 * R + r), xc = TRC1 * R;
        cc_pt t1[3] = { { x, y + r }, { x + xc, y - yc }, { x - xc, y - yc } };
        cc_pt t2[3] = { { x, y - r }, { x + xc, y + yc }, { x - xc, y + yc } };
        cc_path_polygon(o, t1, 3);
        cc_path_polygon(o, t2, 3);
        break;
    }
    case 12: square(o, x, y, R); plus(l, x, y, R); break;
    case 13: cc_path_circle(o, x, y, R); times(l, x, y, R); break;
    case 14: { /* square with an inscribed point-up triangle */
        square(o, x, y, R);
        cc_pt t[3] = { { x, y - R }, { x + R, y + R }, { x - R, y + R } };
        cc_path_polygon(o, t, 3);
        break;
    }
    case 15: square(o, x, y, R); mode = FILL_COL; break;
    case 16: cc_path_circle(o, x, y, R); mode = FILL_COL; break;
    case 17: triangle(o, x, y, R, 1); mode = FILL_COL; break;
    case 18: diamond(o, x, y, R); mode = FILL_COL; break;
    case 19: cc_path_circle(o, x, y, R); mode = FILL_COL_BORDER; break;
    case 20: cc_path_circle(o, x, y, SMALL * size); mode = FILL_COL_BORDER; break;
    case 21: cc_path_circle(o, x, y, R); mode = FILL_BG_BORDER; break;
    case 22: square(o, x, y, SQRC * R); mode = FILL_BG_BORDER; break;
    case 23: diamond(o, x, y, DMDC * R); mode = FILL_BG_BORDER; break;
    case 24: triangle(o, x, y, R, 1); mode = FILL_BG_BORDER; break;
    case 25: triangle(o, x, y, R, 0); mode = FILL_BG_BORDER; break;
    }
    return mode;
}

/* grid's default line style for symbols: butt ends, round joins */
static cc_stroke_style symbol_stroke(double lwd)
{
    cc_stroke_style st = cc_stroke_style_default(lwd);
    st.cap = CC_CAP_BUTT;
    st.join = CC_JOIN_ROUND;
    return st;
}

/* Exact drawing: the paths through the canvas. */
static void paint_paths(CcCanvas *cv, int mode, const CcPath *o, const CcPath *l, double lwd, cc_rgba col,
                        cc_rgba fill)
{
    cc_stroke_style st = symbol_stroke(lwd);
    switch (mode) {
    case STROKE:
        break;
    case FILL_COL:
        cc_canvas_fill_path(cv, o, CC_FILL_NONZERO, col);
        break;
    case FILL_COL_BORDER:
        cc_canvas_fill_path(cv, o, CC_FILL_NONZERO, col);
        break;
    case FILL_BG_BORDER:
        cc_canvas_fill_path(cv, o, CC_FILL_NONZERO, fill);
        break;
    }
    if (mode != FILL_COL && lwd > 0) cc_canvas_stroke_path(cv, o, &st, col);
    if (lwd > 0) cc_canvas_stroke_path(cv, l, &st, col);
}

/* ------------------------------------------------------------------------ */
/* Sprites                                                                   */
/* ------------------------------------------------------------------------ */

#define SPRITE_KEYS 256
#define SIDE (CC_SPRITE_STEPS + 1) /* offsets 0, 1/Q, ..., 1 on each axis */
#define MAX_AREA (40 * 40)         /* larger symbols are drawn exactly */
/* coverage cells (2 bytes each) one canvas may reserve: a key takes its
 * worst case (every slot) when it is made, so whether a key gets sprites
 * depends only on the keys before it, the same in every band of a canvas */
#define MAX_CELLS ((size_t)32 << 20)
#define COV_ONE 65535.0f

/* One (pch, size, lwd): the symbol's geometry around (0, 0) and its coverage
 * at each grid offset. All masks of the key share one box (bx0, by0, bw,
 * bh), relative to the integer part of the centre, that holds the symbol
 * at any offset in [0, 1]. */
typedef struct {
    int pch;
    double size, lwd;
    int mode;
    int has[3];          /* fill, border, lines */
    int nmask;           /* how many of them */
    cc_polyset geo[3];
    int bx0, by0, bw, bh;
    /* SIDE * SIDE slots, each nmask * bw * bh coverage values in units of
     * 1 / 65535, built on first use */
    uint16_t **slot;
} sprite_key;

struct cc_sprites {
    sprite_key key[SPRITE_KEYS];
    int nkeys;
    size_t cells;        /* coverage reserved by the keys */
    cc_polyset moved;    /* scratch */
    cc_mask tmp;
};

void cc_sprites_free(struct cc_sprites *s)
{
    if (!s) return;
    for (int i = 0; i < s->nkeys; i++) {
        sprite_key *k = &s->key[i];
        for (int j = 0; j < 3; j++) cc_polyset_free(&k->geo[j]);
        if (!k->slot) continue;
        for (int j = 0; j < SIDE * SIDE; j++) free(k->slot[j]);
        free(k->slot);
    }
    cc_polyset_free(&s->moved);
    cc_mask_free(&s->tmp);
    free(s);
}

/* The symbol's geometry around (0, 0), exactly as paint_paths() draws it:
 * the fill, the border and the lines as polygons filled non-zero. */
static int key_init(sprite_key *k, int pch, double size, double lwd)
{
    memset(k, 0, sizeof *k);
    k->pch = pch, k->size = size, k->lwd = lwd;
    for (int j = 0; j < 3; j++) cc_polyset_init(&k->geo[j]);
    CcPath o, l;
    cc_path_init(&o);
    cc_path_init(&l);
    k->mode = build(pch, 0, 0, size, &o, &l);
    cc_stroke_style st = symbol_stroke(lwd);
    cc_polyset flat;
    cc_polyset_init(&flat);
    if (k->mode != STROKE) {
        cc_path_flatten(&o, cc_affine_identity(), CC_FLATTEN_TOL, &k->geo[0]);
        k->has[0] = 1;
    }
    if (k->mode != FILL_COL && lwd > 0) {
        cc_path_flatten(&o, cc_affine_identity(), CC_FLATTEN_TOL, &flat);
        cc_stroke_polyset(&flat, st.width, st.cap, st.join, st.miter_limit, &k->geo[1]);
        k->has[1] = 1;
    }
    if (lwd > 0 && l.nverbs > 0) {
        cc_polyset_reset(&flat);
        cc_path_flatten(&l, cc_affine_identity(), CC_FLATTEN_TOL, &flat);
        cc_stroke_polyset(&flat, st.width, st.cap, st.join, st.miter_limit, &k->geo[2]);
        k->has[2] = 1;
    }
    cc_path_free(&o);
    cc_path_free(&l);
    cc_polyset_free(&flat);
    int oom = o.oom || l.oom || flat.oom;
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (int j = 0; j < 3; j++) {
        oom |= k->geo[j].oom;
        for (int i = 0; i < k->geo[j].npts; i++) {
            cc_pt p = k->geo[j].pts[i];
            if (p.x < x0) x0 = p.x;
            if (p.x > x1) x1 = p.x;
            if (p.y < y0) y0 = p.y;
            if (p.y > y1) y1 = p.y;
        }
    }
    if (oom || !(x1 >= x0) || !(y1 >= y0) || x1 - x0 > 64 || y1 - y0 > 64) return -1;
    /* at offset f in [0, 1] the symbol spans [x0 + f, x1 + f] */
    k->bx0 = (int)floor(x0), k->by0 = (int)floor(y0);
    k->bw = (int)ceil(x1) + 1 - k->bx0, k->bh = (int)ceil(y1) + 1 - k->by0;
    k->nmask = k->has[0] + k->has[1] + k->has[2];
    if (k->bw * k->bh > MAX_AREA) return -1;
    k->slot = calloc(SIDE * SIDE, sizeof *k->slot);
    return k->slot ? 0 : -1;
}

/* The key's coverage with the centre at offset (i, j) / Q; built on first
 * use unless the cache is shared (read only). */
static const uint16_t *slot_get(struct cc_sprites *s, sprite_key *k, int i, int j, int shared)
{
    uint16_t **slot = &k->slot[j * SIDE + i];
    if (*slot || shared) return *slot;
    size_t n = (size_t)k->bw * k->bh, total = (size_t)k->nmask * n;
    uint16_t *c = calloc(total ? total : 1, sizeof *c);
    if (!c) return NULL;
    double fx = (double)i / CC_SPRITE_STEPS, fy = (double)j / CC_SPRITE_STEPS;
    cc_rect box = { k->bx0, k->by0, k->bx0 + k->bw, k->by0 + k->bh };
    uint16_t *dst = c;
    for (int g = 0; g < 3; g++) {
        if (!k->has[g]) continue;
        cc_polyset *m = &s->moved;
        cc_polyset_reset(m);
        const cc_polyset *src = &k->geo[g];
        for (int ci = 0; ci < src->ncont; ci++) {
            cc_polyset_begin(m);
            int a = src->starts[ci], len = cc_polyset_contour_len(src, ci);
            for (int pi = 0; pi < len; pi++) {
                cc_pt p = { src->pts[a + pi].x + fx, src->pts[a + pi].y + fy };
                cc_polyset_add(m, p);
            }
            cc_polyset_set_closed(m, src->closed[ci]);
        }
        int r = m->oom ? -1 : cc_raster_coverage(m, box, CC_FILL_NONZERO, &s->tmp);
        if (r < 0) {
            free(c);
            return NULL;
        }
        if (r == 1) {
            const cc_mask *t = &s->tmp;
            for (int y = 0; y < t->h; y++) {
                const float *cov = t->cov + (size_t)y * t->stride;
                uint16_t *row = dst + (size_t)(t->y0 - k->by0 + y) * k->bw + (t->x0 - k->bx0);
                for (int x = 0; x < t->w; x++) {
                    float v = cov[x];
                    row[x] = v <= 0 ? 0 : v >= 1 ? 65535 : (uint16_t)(v * COV_ONE + 0.5f);
                }
            }
        }
        dst += n;
    }
    return *slot = c;
}

void cc_sprites_set_simd(struct cc_sprites *s, int level)
{
    if (s) s->tmp.simd = level;
}

static sprite_key *find_key(CcCanvas *cv, int pch, double size, double lwd)
{
    if (!cv->sprites && cv->sprite_mode == 2) return NULL;
    if (!cv->sprites) {
        if (!(cv->sprites = calloc(1, sizeof *cv->sprites))) return NULL;
        cc_polyset_init(&cv->sprites->moved);
        cc_mask_init(&cv->sprites->tmp);
        cv->sprites->tmp.simd = cv->simd;
    }
    struct cc_sprites *s = cv->sprites;
    for (int i = 0; i < s->nkeys; i++)
        if (s->key[i].pch == pch && s->key[i].size == size && s->key[i].lwd == lwd)
            return s->key[i].slot ? &s->key[i] : NULL;
    if (s->nkeys == SPRITE_KEYS || cv->sprite_mode == 2) return NULL;
    sprite_key *k = &s->key[s->nkeys++];
    size_t worst = 0;
    if (key_init(k, pch, size, lwd) == 0) worst = (size_t)SIDE * SIDE * k->nmask * k->bw * k->bh;
    if (!k->slot || s->cells + worst > MAX_CELLS) {
        free(k->slot);
        k->slot = NULL; /* remembered: drawn exactly */
        return NULL;
    }
    s->cells += worst;
    return k;
}

/*
 * Composites the symbol centred at device (dx, dy) from the coverage at the
 * four grid offsets around it, blended bilinearly; 0, or 1 when it must be
 * drawn exactly (cut by the clip, too large, or out of memory).
 */
static int paint_sprite(CcCanvas *cv, int pch, double dx, double dy, double size, double lwd, cc_rgba col,
                        cc_rgba fill)
{
    if (!(fabs(dx) < 1e8 && fabs(dy) < 1e8)) return 1;
    sprite_key *k = find_key(cv, pch, size, lwd);
    if (!k) return 1;
    struct cc_sprites *s = cv->sprites;
    double ix = floor(dx), iy = floor(dy);
    double u = (dx - ix) * CC_SPRITE_STEPS, v = (dy - iy) * CC_SPRITE_STEPS;
    int i = (int)u, j = (int)v;
    if (i >= CC_SPRITE_STEPS) i = CC_SPRITE_STEPS - 1;
    if (j >= CC_SPRITE_STEPS) j = CC_SPRITE_STEPS - 1;
    float a = (float)(u - i), b = (float)(v - j);
    int X = (int)ix + k->bx0, Y = (int)iy + k->by0;
    /* only when the box is inside the clip (the exact path would trim it) */
    cc_rect canvas = { 0, 0, cv->width, cv->height };
    cc_rect clip = cc_rect_intersect(cc_canvas_state(cv)->clip, canvas);
    if (X < clip.x0 || Y < clip.y0 || X + k->bw > clip.x1 || Y + k->bh > clip.y1) return 1;
    /* a band canvas draws its own rows only */
    int ya = cv->band_y0 - Y, yb = cv->band_y1 - Y;
    if (ya < 0) ya = 0;
    if (yb > k->bh) yb = k->bh;
    if (yb <= ya) return 0;
    const int shared = cv->sprite_mode == 2;
    const uint16_t *c00 = slot_get(s, k, i, j, shared), *c10 = c00 ? slot_get(s, k, i + 1, j, shared) : NULL;
    const uint16_t *c01 = c10 ? slot_get(s, k, i, j + 1, shared) : NULL;
    const uint16_t *c11 = c01 ? slot_get(s, k, i + 1, j + 1, shared) : NULL;
    if (!c11) return 1;
    if (cv->sprite_mode == 1) return 0; /* prepared */
    const size_t n = (size_t)k->bw * k->bh;
    const float w00 = (1 - a) * (1 - b) / COV_ONE, w10 = a * (1 - b) / COV_ONE, w01 = (1 - a) * b / COV_ONE,
                w11 = a * b / COV_ONE;
    cc_rgba colours[3] = { k->mode == FILL_BG_BORDER ? fill : col, col, col };
    size_t o = 0;
    for (int g = 0; g < 3; g++) {
        if (!k->has[g]) continue;
        const cc_rgba c = colours[g];
        if (c.a > 0) {
            /* the blended mask composited as cc_canvas_paint_mask() does */
            const float sr = c.r * c.a, sg = c.g * c.a, sb = c.b * c.a, sa = c.a;
            for (int y = ya; y < yb; y++) {
                size_t r = o + (size_t)y * k->bw;
                float *d = cv->px + ((size_t)(Y + y) * cv->width + X) * 4;
                for (int x = 0; x < k->bw; x++, d += 4) {
                    size_t q = r + x;
                    if ((c00[q] | c10[q] | c01[q] | c11[q]) == 0) continue;
                    float kv = w00 * c00[q] + w10 * c10[q] + w01 * c01[q] + w11 * c11[q];
                    float al = sa * kv, inv = 1.0f - al;
                    d[0] = sr * kv + d[0] * inv;
                    d[1] = sg * kv + d[1] * inv;
                    d[2] = sb * kv + d[2] * inv;
                    d[3] = al + d[3] * inv;
                }
            }
        }
        o += n;
    }
    return 0;
}

int cc_canvas_point(CcCanvas *cv, int pch, double x, double y, double size, double lwd,
                    cc_rgba col, cc_rgba fill)
{
    if (pch < 0 || pch > 25 || !(size > 0)) return -1;
    if (cv->rec && !cv->expand_points) {
        cc_dl_point(cv->rec, pch, x, y, size, lwd, col, fill);
        return 0;
    }
    const cc_affine *m = &cc_canvas_state(cv)->m;
    if (cv->sprite_mode == 1) { /* prepare: the sprites this point needs, no drawing */
        if (!cv->exact_points && m->a == 1 && m->d == 1 && m->b == 0 && m->c == 0 && isfinite(x) && isfinite(y))
            paint_sprite(cv, pch, x + m->e, y + m->f, size, lwd, col, fill);
        return 0;
    }
    if (!cv->rec && !cv->exact_points && m->a == 1 && m->d == 1 && m->b == 0 && m->c == 0 && isfinite(x) && isfinite(y) &&
        paint_sprite(cv, pch, x + m->e, y + m->f, size, lwd, col, fill) == 0)
        return 0;
    CcPath o, l;
    cc_path_init(&o);
    cc_path_init(&l);
    int mode = build(pch, x, y, size, &o, &l);
    paint_paths(cv, mode, &o, &l, lwd, col, fill);
    cc_path_free(&o);
    cc_path_free(&l);
    return 0;
}
