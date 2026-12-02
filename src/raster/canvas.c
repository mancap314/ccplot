/* SPDX-License-Identifier: MIT */
#include "raster/canvas.h"
#include "draw/dlist.h"
#include "raster/shapes.h"
#include "raster/simd.h"
#include "runtime/thread.h"

#include <math.h>

#include <stdlib.h>

CyCanvas *cy_canvas_new(int width, int height)
{
    if (width <= 0 || height <= 0 || width > (1 << 15) || height > (1 << 15))
        return NULL;
    CyCanvas *cv = malloc(sizeof *cv);
    if (!cv) return NULL;
    cv->px = calloc((size_t)width * height * 4, sizeof(float));
    if (!cv->px) {
        free(cv);
        return NULL;
    }
    cv->width = width;
    cv->height = height;
    cv->depth = 0;
    cv->st[0].m = cy_affine_identity();
    cy_rect full = { 0, 0, width, height };
    cv->st[0].clip = full;
    cy_polyset_init(&cv->scratch_poly);
    cy_polyset_init(&cv->scratch_poly2);
    cy_mask_init(&cv->scratch_mask);
    cy_path_init(&cv->scratch_path);
    cv->rec = NULL;
    cv->expand_points = 0;
    cv->sprites = NULL;
    cv->exact_points = 0;
    cv->band_y0 = 0, cv->band_y1 = height;
    cv->owns_px = 1;
    cv->sprite_mode = 0;
    cy_canvas_set_simd(cv, cy_simd_best());
    return cv;
}

CyCanvas *cy_canvas_new_band(const CyCanvas *full, int y0, int y1)
{
    if (!full || !full->px) return NULL;
    CyCanvas *cv = calloc(1, sizeof *cv);
    if (!cv) return NULL;
    cv->width = full->width, cv->height = full->height;
    cv->px = full->px;
    cv->owns_px = 0;
    for (int i = 0; i <= full->depth; i++) cv->st[i] = full->st[i];
    cv->depth = full->depth;
    cy_polyset_init(&cv->scratch_poly);
    cy_polyset_init(&cv->scratch_poly2);
    cy_mask_init(&cv->scratch_mask);
    cy_path_init(&cv->scratch_path);
    cv->exact_points = full->exact_points;
    cv->band_y0 = y0 < 0 ? 0 : y0;
    cv->band_y1 = y1 > full->height ? full->height : y1;
    cv->scratch_mask.win_y0 = cv->band_y0, cv->scratch_mask.win_y1 = cv->band_y1;
    cy_canvas_set_simd(cv, full->simd);
    return cv;
}

void cy_canvas_set_simd(CyCanvas *cv, int level)
{
    if (!cy_simd_available(level)) level = CY_SIMD_SCALAR;
    cv->simd = level;
    cv->scratch_mask.simd = level;
    cy_sprites_set_simd(cv->sprites, level);
}

CyCanvas *cy_canvas_new_recorder(struct cy_dlist *dl)
{
    if (!dl || dl->width <= 0 || dl->height <= 0) return NULL;
    CyCanvas *cv = calloc(1, sizeof *cv);
    if (!cv) return NULL;
    cv->width = dl->width;
    cv->height = dl->height;
    cv->st[0].m = cy_affine_identity();
    cy_rect full = { 0, 0, dl->width, dl->height };
    cv->st[0].clip = full;
    cy_polyset_init(&cv->scratch_poly);
    cy_polyset_init(&cv->scratch_poly2);
    cy_mask_init(&cv->scratch_mask);
    cy_path_init(&cv->scratch_path);
    cv->rec = dl;
    cv->band_y0 = 0, cv->band_y1 = dl->height;
    return cv;
}

void cy_canvas_free(CyCanvas *cv)
{
    if (!cv) return;
    if (cv->sprite_mode != 2) cy_sprites_free(cv->sprites);
    cy_polyset_free(&cv->scratch_poly);
    cy_polyset_free(&cv->scratch_poly2);
    cy_mask_free(&cv->scratch_mask);
    cy_path_free(&cv->scratch_path);
    if (cv->owns_px) free(cv->px);
    free(cv);
}

void cy_canvas_clear(CyCanvas *cv, cy_rgba c)
{
    if (cv->rec) {
        cy_dl_clear(cv->rec, c);
        return;
    }
    float p[4] = { c.r * c.a, c.g * c.a, c.b * c.a, c.a };
    size_t n = (size_t)cv->width * (size_t)(cv->band_y1 - cv->band_y0);
    float *px = cv->px + (size_t)cv->band_y0 * cv->width * 4;
    for (size_t i = 0; i < n; i++) {
        float *d = px + i * 4;
        d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; d[3] = p[3];
    }
}

int cy_canvas_save(CyCanvas *cv)
{
    if (cv->depth + 1 >= CY_CANVAS_MAX_DEPTH) return -1;
    if (cv->rec) cy_dl_save(cv->rec);
    cv->st[cv->depth + 1] = cv->st[cv->depth];
    cv->depth++;
    return 0;
}

int cy_canvas_restore(CyCanvas *cv)
{
    if (cv->depth == 0) return -1;
    if (cv->rec) cy_dl_restore(cv->rec);
    cv->depth--;
    return 0;
}

void cy_canvas_transform(CyCanvas *cv, cy_affine m)
{
    if (cv->rec) cy_dl_transform(cv->rec, m);
    cv->st[cv->depth].m = cy_affine_mul(cv->st[cv->depth].m, m);
}

void cy_canvas_translate(CyCanvas *cv, double tx, double ty)
{
    cy_canvas_transform(cv, cy_affine_translate(tx, ty));
}

void cy_canvas_scale(CyCanvas *cv, double sx, double sy)
{
    cy_canvas_transform(cv, cy_affine_scale(sx, sy));
}

void cy_canvas_rotate_deg(CyCanvas *cv, double deg)
{
    cy_canvas_transform(cv, cy_affine_rotate_deg(deg));
}

void cy_canvas_clip_rect(CyCanvas *cv, double x0, double y0, double x1, double y1)
{
    if (cv->rec) cy_dl_clip(cv->rec, x0, y0, x1, y1);
    cy_gstate *s = &cv->st[cv->depth];
    cy_pt c[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    cy_rect r = { INFINITY, INFINITY, -INFINITY, -INFINITY };
    for (int i = 0; i < 4; i++) {
        cy_pt p = cy_affine_apply(s->m, c[i]);
        if (p.x < r.x0) r.x0 = p.x;
        if (p.y < r.y0) r.y0 = p.y;
        if (p.x > r.x1) r.x1 = p.x;
        if (p.y > r.y1) r.y1 = p.y;
    }
    s->clip = cy_rect_intersect(s->clip, r);
}

typedef struct {
    const CyCanvas *cv;
    CyImage *img;
    int rows; /* per job */
} convert_job;

static void convert_rows(void *ctx, int job)
{
    const convert_job *j = ctx;
    const CyCanvas *cv = j->cv;
    int y0 = job * j->rows, y1 = y0 + j->rows < cv->height ? y0 + j->rows : cv->height;
    for (int y = y0; y < y1; y++)
        cy_simd_to_rgba8(cv->simd, cv->px + (size_t)y * cv->width * 4, j->img->pixels + (size_t)y * j->img->stride,
                         cv->width);
}

CyImage *cy_canvas_to_image_pool(const CyCanvas *cv, struct cy_pool *pool)
{
    CyImage *img = cy_image_new(cv->width, cv->height);
    if (!img) return NULL;
    int jobs = cy_pool_threads(pool) * 4;
    if ((size_t)cv->width * cv->height < 100000) jobs = 1;
    convert_job j = { cv, img, (cv->height + jobs - 1) / jobs };
    cy_pool_run(jobs > 1 ? pool : NULL, (cv->height + j.rows - 1) / j.rows, convert_rows, &j);
    return img;
}

CyImage *cy_canvas_to_image(const CyCanvas *cv)
{
    CyImage *img = cy_image_new(cv->width, cv->height);
    if (!img) return NULL;
    for (int y = 0; y < cv->height; y++)
        cy_simd_to_rgba8(cv->simd, cv->px + (size_t)y * cv->width * 4, img->pixels + (size_t)y * img->stride,
                         cv->width);
    return img;
}

void cy_canvas_paint_mask(CyCanvas *cv, const cy_mask *m, cy_rgba c)
{
    if (c.a <= 0.0f || m->w <= 0) return;
    const float src[4] = { c.r * c.a, c.g * c.a, c.b * c.a, c.a };
    /* the columns inside the canvas */
    int xs = m->x0 < 0 ? -m->x0 : 0, xe = m->x0 + m->w > cv->width ? cv->width - m->x0 : m->w;
    if (xe <= xs) return;
    for (int y = 0; y < m->h; y++) {
        int py = m->y0 + y;
        if (py < cv->band_y0 || py >= cv->band_y1) continue;
        float *d = cv->px + ((size_t)py * cv->width + (m->x0 + xs)) * 4;
        cy_simd_paint_span(cv->simd, d, m->cov + (size_t)y * m->stride + xs, xe - xs, src);
    }
}

void cy_canvas_fill_polyset(CyCanvas *cv, const cy_polyset *s, cy_fill_rule rule, cy_rgba c)
{
    cy_rect canvas_rect = { 0, 0, cv->width, cv->height };
    cy_rect clip = cy_rect_intersect(cy_canvas_state(cv)->clip, canvas_rect);
    if (cy_raster_coverage(s, clip, rule, &cv->scratch_mask) == 1)
        cy_canvas_paint_mask(cv, &cv->scratch_mask, c);
}

void cy_canvas_raster(CyCanvas *cv, int nx, int ny, const double *xs, const double *ys, const cy_rgba *cells)
{
    if (cv->rec) {
        cy_dl_raster(cv->rec, nx, ny, xs, ys, cells);
        return;
    }
    CyPath p;
    cy_path_init(&p);
    for (int r = 0; r < ny; r++)
        for (int c = 0; c < nx; c++) {
            cy_rgba col = cells[r * nx + c];
            double x0 = xs[2 * c], x1 = xs[2 * c + 1], y0 = ys[2 * r], y1 = ys[2 * r + 1];
            if (col.a <= 0 || !(x1 > x0) || !(y1 > y0)) continue;
            cy_path_reset(&p);
            cy_path_rect(&p, x0, y0, x1 - x0, y1 - y0);
            cy_canvas_fill_path(cv, &p, CY_FILL_NONZERO, col);
        }
    cy_path_free(&p);
}

int cy_canvas_misses_band(const CyCanvas *cv, const CyPath *p, double margin)
{
    if (cv->band_y0 <= 0 && cv->band_y1 >= cv->height) return 0;
    const cy_affine m = cy_canvas_state(cv)->m;
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < p->npts; i++) {
        double y = m.b * p->pts[i].x + m.d * p->pts[i].y + m.f;
        if (y < lo) lo = y;
        if (y > hi) hi = y;
    }
    /* the curves lie in the hull of their control points */
    return !(hi + margin >= cv->band_y0 && lo - margin <= cv->band_y1);
}

void cy_canvas_fill_path(CyCanvas *cv, const CyPath *p, cy_fill_rule rule, cy_rgba c)
{
    if (cv->rec) {
        cy_dl_fill(cv->rec, p, rule, c);
        return;
    }
    if (cy_canvas_misses_band(cv, p, 1.0)) return;
    cy_polyset *s = &cv->scratch_poly;
    cy_polyset_reset(s);
    cy_path_flatten(p, cy_canvas_state(cv)->m, CY_FLATTEN_TOL, s);
    cy_canvas_fill_polyset(cv, s, rule, c);
}
