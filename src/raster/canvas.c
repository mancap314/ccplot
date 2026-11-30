/* SPDX-License-Identifier: MIT */
#include "raster/canvas.h"
#include "draw/dlist.h"
#include "raster/shapes.h"
#include "raster/simd.h"

#include <stdlib.h>

CcCanvas *cc_canvas_new(int width, int height)
{
    if (width <= 0 || height <= 0 || width > (1 << 15) || height > (1 << 15))
        return NULL;
    CcCanvas *cv = malloc(sizeof *cv);
    if (!cv) return NULL;
    cv->px = calloc((size_t)width * height * 4, sizeof(float));
    if (!cv->px) {
        free(cv);
        return NULL;
    }
    cv->width = width;
    cv->height = height;
    cv->depth = 0;
    cv->st[0].m = cc_affine_identity();
    cc_rect full = { 0, 0, width, height };
    cv->st[0].clip = full;
    cc_polyset_init(&cv->scratch_poly);
    cc_polyset_init(&cv->scratch_poly2);
    cc_mask_init(&cv->scratch_mask);
    cv->rec = NULL;
    cv->expand_points = 0;
    cv->sprites = NULL;
    cv->exact_points = 0;
    cc_canvas_set_simd(cv, cc_simd_best());
    return cv;
}

void cc_canvas_set_simd(CcCanvas *cv, int level)
{
    if (!cc_simd_available(level)) level = CC_SIMD_SCALAR;
    cv->simd = level;
    cv->scratch_mask.simd = level;
    cc_sprites_set_simd(cv->sprites, level);
}

CcCanvas *cc_canvas_new_recorder(struct cc_dlist *dl)
{
    if (!dl || dl->width <= 0 || dl->height <= 0) return NULL;
    CcCanvas *cv = calloc(1, sizeof *cv);
    if (!cv) return NULL;
    cv->width = dl->width;
    cv->height = dl->height;
    cv->st[0].m = cc_affine_identity();
    cc_rect full = { 0, 0, dl->width, dl->height };
    cv->st[0].clip = full;
    cc_polyset_init(&cv->scratch_poly);
    cc_polyset_init(&cv->scratch_poly2);
    cc_mask_init(&cv->scratch_mask);
    cv->rec = dl;
    return cv;
}

void cc_canvas_free(CcCanvas *cv)
{
    if (!cv) return;
    cc_sprites_free(cv->sprites);
    cc_polyset_free(&cv->scratch_poly);
    cc_polyset_free(&cv->scratch_poly2);
    cc_mask_free(&cv->scratch_mask);
    free(cv->px);
    free(cv);
}

void cc_canvas_clear(CcCanvas *cv, cc_rgba c)
{
    if (cv->rec) {
        cc_dl_clear(cv->rec, c);
        return;
    }
    float p[4] = { c.r * c.a, c.g * c.a, c.b * c.a, c.a };
    size_t n = (size_t)cv->width * cv->height;
    for (size_t i = 0; i < n; i++) {
        float *d = cv->px + i * 4;
        d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; d[3] = p[3];
    }
}

int cc_canvas_save(CcCanvas *cv)
{
    if (cv->depth + 1 >= CC_CANVAS_MAX_DEPTH) return -1;
    if (cv->rec) cc_dl_save(cv->rec);
    cv->st[cv->depth + 1] = cv->st[cv->depth];
    cv->depth++;
    return 0;
}

int cc_canvas_restore(CcCanvas *cv)
{
    if (cv->depth == 0) return -1;
    if (cv->rec) cc_dl_restore(cv->rec);
    cv->depth--;
    return 0;
}

void cc_canvas_transform(CcCanvas *cv, cc_affine m)
{
    if (cv->rec) cc_dl_transform(cv->rec, m);
    cv->st[cv->depth].m = cc_affine_mul(cv->st[cv->depth].m, m);
}

void cc_canvas_translate(CcCanvas *cv, double tx, double ty)
{
    cc_canvas_transform(cv, cc_affine_translate(tx, ty));
}

void cc_canvas_scale(CcCanvas *cv, double sx, double sy)
{
    cc_canvas_transform(cv, cc_affine_scale(sx, sy));
}

void cc_canvas_rotate_deg(CcCanvas *cv, double deg)
{
    cc_canvas_transform(cv, cc_affine_rotate_deg(deg));
}

void cc_canvas_clip_rect(CcCanvas *cv, double x0, double y0, double x1, double y1)
{
    if (cv->rec) cc_dl_clip(cv->rec, x0, y0, x1, y1);
    cc_gstate *s = &cv->st[cv->depth];
    cc_pt c[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    cc_rect r = { INFINITY, INFINITY, -INFINITY, -INFINITY };
    for (int i = 0; i < 4; i++) {
        cc_pt p = cc_affine_apply(s->m, c[i]);
        if (p.x < r.x0) r.x0 = p.x;
        if (p.y < r.y0) r.y0 = p.y;
        if (p.x > r.x1) r.x1 = p.x;
        if (p.y > r.y1) r.y1 = p.y;
    }
    s->clip = cc_rect_intersect(s->clip, r);
}

CcImage *cc_canvas_to_image(const CcCanvas *cv)
{
    CcImage *img = cc_image_new(cv->width, cv->height);
    if (!img) return NULL;
    for (int y = 0; y < cv->height; y++)
        cc_simd_to_rgba8(cv->simd, cv->px + (size_t)y * cv->width * 4, img->pixels + (size_t)y * img->stride,
                         cv->width);
    return img;
}

void cc_canvas_paint_mask(CcCanvas *cv, const cc_mask *m, cc_rgba c)
{
    if (c.a <= 0.0f || m->w <= 0) return;
    const float src[4] = { c.r * c.a, c.g * c.a, c.b * c.a, c.a };
    /* the columns inside the canvas */
    int xs = m->x0 < 0 ? -m->x0 : 0, xe = m->x0 + m->w > cv->width ? cv->width - m->x0 : m->w;
    if (xe <= xs) return;
    for (int y = 0; y < m->h; y++) {
        int py = m->y0 + y;
        if (py < 0 || py >= cv->height) continue;
        float *d = cv->px + ((size_t)py * cv->width + (m->x0 + xs)) * 4;
        cc_simd_paint_span(cv->simd, d, m->cov + (size_t)y * m->stride + xs, xe - xs, src);
    }
}

void cc_canvas_fill_polyset(CcCanvas *cv, const cc_polyset *s, cc_fill_rule rule, cc_rgba c)
{
    cc_rect canvas_rect = { 0, 0, cv->width, cv->height };
    cc_rect clip = cc_rect_intersect(cc_canvas_state(cv)->clip, canvas_rect);
    if (cc_raster_coverage(s, clip, rule, &cv->scratch_mask) == 1)
        cc_canvas_paint_mask(cv, &cv->scratch_mask, c);
}

void cc_canvas_raster(CcCanvas *cv, int nx, int ny, const double *xs, const double *ys, const cc_rgba *cells)
{
    if (cv->rec) {
        cc_dl_raster(cv->rec, nx, ny, xs, ys, cells);
        return;
    }
    CcPath p;
    cc_path_init(&p);
    for (int r = 0; r < ny; r++)
        for (int c = 0; c < nx; c++) {
            cc_rgba col = cells[r * nx + c];
            double x0 = xs[2 * c], x1 = xs[2 * c + 1], y0 = ys[2 * r], y1 = ys[2 * r + 1];
            if (col.a <= 0 || !(x1 > x0) || !(y1 > y0)) continue;
            cc_path_reset(&p);
            cc_path_rect(&p, x0, y0, x1 - x0, y1 - y0);
            cc_canvas_fill_path(cv, &p, CC_FILL_NONZERO, col);
        }
    cc_path_free(&p);
}

void cc_canvas_fill_path(CcCanvas *cv, const CcPath *p, cc_fill_rule rule, cc_rgba c)
{
    if (cv->rec) {
        cc_dl_fill(cv->rec, p, rule, c);
        return;
    }
    cc_polyset *s = &cv->scratch_poly;
    cc_polyset_reset(s);
    cc_path_flatten(p, cc_canvas_state(cv)->m, CC_FLATTEN_TOL, s);
    cc_canvas_fill_polyset(cv, s, rule, c);
}
