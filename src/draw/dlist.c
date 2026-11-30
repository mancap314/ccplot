/* SPDX-License-Identifier: MIT */
#include "draw/dlist.h"
#include "raster/shapes.h"
#include "raster/text.h"
#include "runtime/thread.h"

#include <stdlib.h>
#include <string.h>

void cc_dlist_init(cc_dlist *dl, int width, int height)
{
    memset(dl, 0, sizeof *dl);
    dl->width = width;
    dl->height = height;
}

void cc_dlist_free(cc_dlist *dl)
{
    free(dl->ops);
    free(dl->verbs);
    free(dl->pts);
    free(dl->strs);
    free(dl->nums);
    memset(dl, 0, sizeof *dl);
}

/* Room for `more` items in an arena of `size`-byte elements. */
static int grow(void **buf, int *cap, int used, int more, size_t size)
{
    if (used + more <= *cap) return 0;
    int ncap = *cap ? *cap : 64;
    while (ncap < used + more) {
        if (ncap > (1 << 29)) return -1;
        ncap *= 2;
    }
    void *nb = realloc(*buf, (size_t)ncap * size);
    if (!nb) return -1;
    *buf = nb;
    *cap = ncap;
    return 0;
}

static cc_dl_op *push(cc_dlist *dl, cc_dl_kind kind)
{
    if (dl->oom || grow((void **)&dl->ops, &dl->ops_cap, dl->nops, 1, sizeof *dl->ops)) {
        dl->oom = 1;
        return NULL;
    }
    cc_dl_op *op = &dl->ops[dl->nops++];
    memset(op, 0, sizeof *op);
    op->kind = kind;
    return op;
}

void cc_dl_clear(cc_dlist *dl, cc_rgba c)
{
    cc_dl_op *op = push(dl, CC_DL_CLEAR);
    if (op) op->col = c;
}

void cc_dl_save(cc_dlist *dl) { push(dl, CC_DL_SAVE); }
void cc_dl_restore(cc_dlist *dl) { push(dl, CC_DL_RESTORE); }

void cc_dl_transform(cc_dlist *dl, cc_affine m)
{
    cc_dl_op *op = push(dl, CC_DL_TRANSFORM);
    if (op) op->m = m;
}

void cc_dl_clip(cc_dlist *dl, double x0, double y0, double x1, double y1)
{
    cc_dl_op *op = push(dl, CC_DL_CLIP);
    if (op) op->r[0] = x0, op->r[1] = y0, op->r[2] = x1, op->r[3] = y1;
}

/* Copies the path into the arenas. */
static int add_path(cc_dlist *dl, cc_dl_op *op, const CcPath *p)
{
    if (grow((void **)&dl->verbs, &dl->verbs_cap, dl->nverbs, p->nverbs, 1) ||
        grow((void **)&dl->pts, &dl->pts_cap, dl->npts, p->npts, sizeof *dl->pts)) {
        dl->oom = 1;
        dl->nops--; /* drop the op */
        return -1;
    }
    op->v0 = dl->nverbs, op->nv = p->nverbs;
    op->p0 = dl->npts, op->np = p->npts;
    if (p->nverbs) memcpy(dl->verbs + dl->nverbs, p->verbs, (size_t)p->nverbs);
    if (p->npts) memcpy(dl->pts + dl->npts, p->pts, (size_t)p->npts * sizeof *dl->pts);
    dl->nverbs += p->nverbs;
    dl->npts += p->npts;
    return 0;
}

void cc_dl_fill(cc_dlist *dl, const CcPath *p, cc_fill_rule rule, cc_rgba c)
{
    if (!p || p->nverbs == 0) return;
    cc_dl_op *op = push(dl, CC_DL_FILL);
    if (!op) return;
    op->rule = rule;
    op->col = c;
    add_path(dl, op, p);
}

void cc_dl_stroke(cc_dlist *dl, const CcPath *p, const cc_stroke_style *st, cc_rgba c)
{
    if (!p || p->nverbs == 0) return;
    cc_dl_op *op = push(dl, CC_DL_STROKE);
    if (!op) return;
    op->stroke = *st;
    op->col = c;
    add_path(dl, op, p);
}

void cc_dl_text(cc_dlist *dl, cc_font_face face, double size, double lineheight, const char *utf8, double x,
                double y, double hjust, double vjust, double angle, cc_rgba col)
{
    if (!utf8) return;
    size_t len = strlen(utf8) + 1;
    if (dl->nstrs + len > dl->strs_cap) {
        size_t ncap = dl->strs_cap ? dl->strs_cap : 1024;
        while (ncap < dl->nstrs + len) ncap *= 2;
        char *ns = realloc(dl->strs, ncap);
        if (!ns) {
            dl->oom = 1;
            return;
        }
        dl->strs = ns;
        dl->strs_cap = ncap;
    }
    cc_dl_op *op = push(dl, CC_DL_TEXT);
    if (!op) return;
    memcpy(dl->strs + dl->nstrs, utf8, len);
    op->str = dl->nstrs;
    dl->nstrs += len;
    op->face = face;
    op->size = size, op->lineheight = lineheight;
    op->x = x, op->y = y, op->hjust = hjust, op->vjust = vjust, op->angle = angle;
    op->col = col;
}

void cc_dl_raster(cc_dlist *dl, int nx, int ny, const double *xs, const double *ys, const cc_rgba *cells)
{
    if (nx <= 0 || ny <= 0) return;
    size_t need = 2 * (size_t)nx + 2 * (size_t)ny + 4 * (size_t)nx * ny;
    if (dl->nnums + need > dl->nums_cap) {
        size_t ncap = dl->nums_cap ? dl->nums_cap : 1024;
        while (ncap < dl->nnums + need) ncap *= 2;
        double *nn = realloc(dl->nums, ncap * sizeof *nn);
        if (!nn) {
            dl->oom = 1;
            return;
        }
        dl->nums = nn;
        dl->nums_cap = ncap;
    }
    cc_dl_op *op = push(dl, CC_DL_RASTER);
    if (!op) return;
    op->nx = nx, op->ny = ny, op->d0 = dl->nnums;
    double *d = dl->nums + dl->nnums;
    memcpy(d, xs, 2 * (size_t)nx * sizeof *d);
    memcpy(d + 2 * nx, ys, 2 * (size_t)ny * sizeof *d);
    double *col = d + 2 * nx + 2 * ny;
    for (size_t i = 0; i < (size_t)nx * ny; i++) {
        col[4 * i] = cells[i].r, col[4 * i + 1] = cells[i].g;
        col[4 * i + 2] = cells[i].b, col[4 * i + 3] = cells[i].a;
    }
    dl->nnums += need;
}

cc_rgba cc_dl_raster_cell(const cc_dlist *dl, const cc_dl_op *op, int r, int c)
{
    const double *v = dl->nums + op->d0 + 2 * (size_t)op->nx + 2 * (size_t)op->ny + 4 * ((size_t)r * op->nx + c);
    cc_rgba col = { (float)v[0], (float)v[1], (float)v[2], (float)v[3] };
    return col;
}

void cc_dl_point(cc_dlist *dl, int pch, double x, double y, double size, double lwd, cc_rgba col, cc_rgba fill)
{
    cc_dl_op *op = push(dl, CC_DL_POINT);
    if (!op) return;
    op->nx = pch;
    op->x = x, op->y = y, op->size = size, op->angle = lwd;
    op->col = col;
    op->m.a = fill.r, op->m.b = fill.g, op->m.c = fill.b, op->m.d = fill.a;
}

void cc_dl_point_expand(const cc_dl_op *op, cc_dlist *out)
{
    CcCanvas *cv = cc_canvas_new_recorder(out);
    if (!cv) {
        out->oom = 1;
        return;
    }
    cv->expand_points = 1;
    cc_canvas_point(cv, op->nx, op->x, op->y, op->size, op->angle, op->col, cc_dl_point_fill(op));
    cc_canvas_free(cv);
}

CcPath cc_dl_path(const cc_dlist *dl, const cc_dl_op *op)
{
    CcPath p;
    memset(&p, 0, sizeof p);
    p.verbs = dl->verbs + op->v0;
    p.nverbs = p.verbs_cap = op->nv;
    p.pts = dl->pts + op->p0;
    p.npts = p.pts_cap = op->np;
    return p;
}

void cc_dlist_replay(const cc_dlist *dl, CcCanvas *cv, cc_fontset *fs)
{
    for (int i = 0; i < dl->nops; i++) {
        const cc_dl_op *op = &dl->ops[i];
        switch (op->kind) {
        case CC_DL_CLEAR: cc_canvas_clear(cv, op->col); break;
        case CC_DL_SAVE: cc_canvas_save(cv); break;
        case CC_DL_RESTORE: cc_canvas_restore(cv); break;
        case CC_DL_TRANSFORM: cc_canvas_transform(cv, op->m); break;
        case CC_DL_CLIP: cc_canvas_clip_rect(cv, op->r[0], op->r[1], op->r[2], op->r[3]); break;
        case CC_DL_FILL: {
            CcPath p = cc_dl_path(dl, op);
            cc_canvas_fill_path(cv, &p, op->rule, op->col);
            break;
        }
        case CC_DL_STROKE: {
            CcPath p = cc_dl_path(dl, op);
            cc_canvas_stroke_path(cv, &p, &op->stroke, op->col);
            break;
        }
        case CC_DL_TEXT:
            cc_canvas_text(cv, fs, op->face, op->size, op->lineheight, cc_dl_str(dl, op), op->x, op->y, op->hjust,
                           op->vjust, op->angle, op->col);
            break;
        case CC_DL_POINT:
            cc_canvas_point(cv, op->nx, op->x, op->y, op->size, op->angle, op->col, cc_dl_point_fill(op));
            break;
        case CC_DL_RASTER: {
            size_t n = (size_t)op->nx * op->ny;
            cc_rgba *cells = malloc((n ? n : 1) * sizeof *cells);
            if (!cells) break;
            for (int r = 0; r < op->ny; r++)
                for (int c = 0; c < op->nx; c++) cells[(size_t)r * op->nx + c] = cc_dl_raster_cell(dl, op, r, c);
            cc_canvas_raster(cv, op->nx, op->ny, cc_dl_raster_xs(dl, op), cc_dl_raster_ys(dl, op), cells);
            free(cells);
            break;
        }
        }
    }
}

typedef struct {
    const cc_dlist *dl;
    const CcCanvas *cv;
    cc_fontset *fs;
    int rows; /* per band */
    unsigned char failed[CC_POOL_MAX_THREADS * 2];
} band_job;

static void replay_band(void *ctx, int job)
{
    band_job *b = ctx;
    int y0 = job * b->rows;
    CcCanvas *band = cc_canvas_new_band(b->cv, y0, y0 + b->rows);
    if (!band) {
        b->failed[job] = 1;
        return;
    }
    band->sprites = b->cv->sprites; /* prepared, read only */
    band->sprite_mode = 2;
    cc_dlist_replay(b->dl, band, b->fs);
    cc_canvas_free(band);
}

void cc_dlist_replay_pool(const cc_dlist *dl, CcCanvas *cv, cc_fontset *fs, struct cc_pool *pool)
{
    int threads = cc_pool_threads(pool);
    /* two bands per thread even out their work; small images go in one */
    int nb = threads * 2;
    if (threads <= 1 || (size_t)cv->width * cv->height < 200000 || cv->band_y0 != 0 || cv->band_y1 != cv->height)
        nb = 1;
    if (nb > cv->height / 16) nb = cv->height / 16;
    if (nb <= 1) {
        cc_dlist_replay(dl, cv, fs);
        return;
    }
    /* what the bands only read: glyphs, and the sprites of every point
     * (built on the full canvas, which makes the same choices) */
    int points = 0;
    for (int i = 0; i < dl->nops; i++) {
        if (dl->ops[i].kind == CC_DL_TEXT) cc_fontset_preload(fs, dl->ops[i].face, cc_dl_str(dl, &dl->ops[i]));
        points |= dl->ops[i].kind == CC_DL_POINT;
    }
    if (points) {
        int depth = cv->depth;
        cv->sprite_mode = 1;
        for (int i = 0; i < dl->nops; i++) {
            const cc_dl_op *op = &dl->ops[i];
            switch (op->kind) {
            case CC_DL_SAVE: cc_canvas_save(cv); break;
            case CC_DL_RESTORE: cc_canvas_restore(cv); break;
            case CC_DL_TRANSFORM: cc_canvas_transform(cv, op->m); break;
            case CC_DL_CLIP: cc_canvas_clip_rect(cv, op->r[0], op->r[1], op->r[2], op->r[3]); break;
            case CC_DL_POINT:
                cc_canvas_point(cv, op->nx, op->x, op->y, op->size, op->angle, op->col, cc_dl_point_fill(op));
                break;
            default: break;
            }
        }
        while (cv->depth > depth) cc_canvas_restore(cv);
        cv->sprite_mode = 0;
    }
    band_job b;
    memset(&b, 0, sizeof b);
    b.dl = dl, b.cv = cv, b.fs = fs;
    b.rows = (cv->height + nb - 1) / nb;
    nb = (cv->height + b.rows - 1) / b.rows;
    cc_pool_run(pool, nb, replay_band, &b);
    int failed = 0;
    for (int j = 0; j < nb; j++) failed |= b.failed[j];
    if (failed) cc_dlist_replay(dl, cv, fs); /* out of memory: again, in one go */
}
