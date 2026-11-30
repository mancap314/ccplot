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
    cc_arena_init(&dl->arena, (size_t)256 << 10);
}

void cc_dlist_free(cc_dlist *dl)
{
    cc_arena_free(&dl->arena);
    free(dl->chunks);
    memset(dl, 0, sizeof *dl);
}

void cc_dlist_reset(cc_dlist *dl)
{
    cc_arena_reset(&dl->arena);
    dl->nchunks = 0;
    dl->nops = 0;
    dl->oom = 0;
}

static cc_dl_op *push(cc_dlist *dl, cc_dl_kind kind)
{
    if (dl->oom) return NULL;
    int k = dl->nops / CC_DL_CHUNK;
    if (k == dl->nchunks) { /* a new chunk */
        if (dl->nchunks == dl->chunks_cap) {
            int cap = dl->chunks_cap ? dl->chunks_cap * 2 : 16;
            cc_dl_op **nc = realloc(dl->chunks, (size_t)cap * sizeof *nc);
            if (!nc) {
                dl->oom = 1;
                return NULL;
            }
            dl->chunks = nc;
            dl->chunks_cap = cap;
        }
        cc_dl_op *c = cc_arena_alloc(&dl->arena, CC_DL_CHUNK * sizeof *c);
        if (!c) {
            dl->oom = 1;
            return NULL;
        }
        dl->chunks[dl->nchunks++] = c;
    }
    cc_dl_op *op = &dl->chunks[k][dl->nops % CC_DL_CHUNK];
    dl->nops++;
    memset(op, 0, sizeof *op);
    op->kind = kind;
    return op;
}

/* Copies n bytes into the arena; NULL (the op dropped) when out of memory. */
static void *keep(cc_dlist *dl, const void *src, size_t n)
{
    void *p = cc_arena_alloc(&dl->arena, n);
    if (!p) {
        dl->oom = 1;
        dl->nops--; /* the op just pushed */
        return NULL;
    }
    if (n) memcpy(p, src, n);
    return p;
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

/* Copies the path into the arena. */
static int add_path(cc_dlist *dl, cc_dl_op *op, const CcPath *p)
{
    unsigned char *v = keep(dl, p->verbs, (size_t)p->nverbs);
    if (!v) return -1;
    cc_pt *q = keep(dl, p->pts, (size_t)p->npts * sizeof *q);
    if (!q) return -1;
    op->verbs = v, op->nv = p->nverbs;
    op->pts = q, op->np = p->npts;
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
    op->col = c;
    if (!(op->stroke = keep(dl, st, sizeof *st))) return;
    add_path(dl, op, p);
}

void cc_dl_text(cc_dlist *dl, cc_font_face face, double size, double lineheight, const char *utf8, double x,
                double y, double hjust, double vjust, double angle, cc_rgba col)
{
    if (!utf8) return;
    cc_dl_op *op = push(dl, CC_DL_TEXT);
    if (!op || !(op->str = keep(dl, utf8, strlen(utf8) + 1))) return;
    op->face = face;
    op->size = size, op->lineheight = lineheight;
    op->x = x, op->y = y, op->hjust = hjust, op->vjust = vjust, op->angle = angle;
    op->col = col;
}

void cc_dl_raster(cc_dlist *dl, int nx, int ny, const double *xs, const double *ys, const cc_rgba *cells)
{
    if (nx <= 0 || ny <= 0) return;
    size_t need = 2 * (size_t)nx + 2 * (size_t)ny + 4 * (size_t)nx * ny;
    cc_dl_op *op = push(dl, CC_DL_RASTER);
    if (!op) return;
    double *d = cc_arena_alloc(&dl->arena, need * sizeof *d);
    if (!d) {
        dl->oom = 1;
        dl->nops--;
        return;
    }
    op->nx = nx, op->ny = ny, op->nums = d;
    memcpy(d, xs, 2 * (size_t)nx * sizeof *d);
    memcpy(d + 2 * nx, ys, 2 * (size_t)ny * sizeof *d);
    double *col = d + 2 * nx + 2 * ny;
    for (size_t i = 0; i < (size_t)nx * ny; i++) {
        col[4 * i] = cells[i].r, col[4 * i + 1] = cells[i].g;
        col[4 * i + 2] = cells[i].b, col[4 * i + 3] = cells[i].a;
    }
}

cc_rgba cc_dl_raster_cell(const cc_dlist *dl, const cc_dl_op *op, int r, int c)
{
    (void)dl;
    const double *v = op->nums + 2 * (size_t)op->nx + 2 * (size_t)op->ny + 4 * ((size_t)r * op->nx + c);
    cc_rgba col = { (float)v[0], (float)v[1], (float)v[2], (float)v[3] };
    return col;
}

void cc_dl_point(cc_dlist *dl, int pch, double x, double y, double size, double lwd, cc_rgba col, cc_rgba fill)
{
    cc_dl_op *op = push(dl, CC_DL_POINT);
    if (!op) return;
    op->pch = pch;
    op->x = x, op->y = y, op->size = size, op->angle = lwd;
    op->col = col;
    op->fill = fill;
}

void cc_dl_point_expand(const cc_dl_op *op, cc_dlist *out)
{
    CcCanvas *cv = cc_canvas_new_recorder(out);
    if (!cv) {
        out->oom = 1;
        return;
    }
    cv->expand_points = 1;
    cc_canvas_point(cv, op->pch, op->x, op->y, op->size, op->angle, op->col, cc_dl_point_fill(op));
    cc_canvas_free(cv);
}

CcPath cc_dl_path(const cc_dlist *dl, const cc_dl_op *op)
{
    CcPath p;
    memset(&p, 0, sizeof p);
    (void)dl;
    p.verbs = (unsigned char *)op->verbs;
    p.nverbs = p.verbs_cap = op->nv;
    p.pts = (cc_pt *)op->pts;
    p.npts = p.pts_cap = op->np;
    return p;
}

void cc_dlist_replay(const cc_dlist *dl, CcCanvas *cv, cc_fontset *fs)
{
    for (int i = 0; i < dl->nops; i++) {
        const cc_dl_op *op = cc_dl_at(dl, i);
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
            cc_canvas_stroke_path(cv, &p, op->stroke, op->col);
            break;
        }
        case CC_DL_TEXT:
            cc_canvas_text(cv, fs, op->face, op->size, op->lineheight, cc_dl_str(dl, op), op->x, op->y, op->hjust,
                           op->vjust, op->angle, op->col);
            break;
        case CC_DL_POINT:
            cc_canvas_point(cv, op->pch, op->x, op->y, op->size, op->angle, op->col, cc_dl_point_fill(op));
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
        if (cc_dl_at(dl, i)->kind == CC_DL_TEXT) cc_fontset_preload(fs, cc_dl_at(dl, i)->face, cc_dl_str(dl, cc_dl_at(dl, i)));
        points |= cc_dl_at(dl, i)->kind == CC_DL_POINT;
    }
    if (points) {
        int depth = cv->depth;
        cv->sprite_mode = 1;
        for (int i = 0; i < dl->nops; i++) {
            const cc_dl_op *op = cc_dl_at(dl, i);
            switch (op->kind) {
            case CC_DL_SAVE: cc_canvas_save(cv); break;
            case CC_DL_RESTORE: cc_canvas_restore(cv); break;
            case CC_DL_TRANSFORM: cc_canvas_transform(cv, op->m); break;
            case CC_DL_CLIP: cc_canvas_clip_rect(cv, op->r[0], op->r[1], op->r[2], op->r[3]); break;
            case CC_DL_POINT:
                cc_canvas_point(cv, op->pch, op->x, op->y, op->size, op->angle, op->col, cc_dl_point_fill(op));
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
