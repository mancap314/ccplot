/*
 * Display list: the drawing operations of a plot, recorded once and
 * replayed by each backend (the raster canvas now; SVG and PDF writers).
 *
 * A canvas created with cc_canvas_new_recorder() appends every drawing call
 * (state, transforms, clips, path fills and strokes, text) to a list
 * instead of drawing it. cc_dlist_replay() issues the same calls, in the
 * same order and with the same arguments, to a raster canvas, so recording
 * changes no pixel. Paths, points and strings live in arenas owned by the
 * list; text keeps its string, font face and justification, so vector
 * backends can write real text with the same layout.
 * SPDX-License-Identifier: MIT
 */
#ifndef CC_DRAW_DLIST_H
#define CC_DRAW_DLIST_H

#include <stddef.h>

#include "raster/canvas.h"
#include "raster/stroke.h"
#include "raster/text.h"
#include "runtime/arena.h"

typedef enum {
    CC_DL_CLEAR,     /* col: every pixel, ignoring clip and transform */
    CC_DL_SAVE,
    CC_DL_RESTORE,
    CC_DL_TRANSFORM, /* m: post-multiplied onto the current transform */
    CC_DL_CLIP,      /* r: user-space rectangle x0, y0, x1, y1 */
    CC_DL_FILL,      /* path, rule, col */
    CC_DL_STROKE,    /* path, stroke, col */
    CC_DL_TEXT,      /* text: str, face, size, lineheight, x, y, hjust, vjust, angle, col */
    CC_DL_RASTER,    /* cells: nx x ny colours, column and row edges (cc_canvas_raster) */
    CC_DL_POINT      /* a plotting symbol: pch, x, y, size, lwd (angle), col, fill */
} cc_dl_kind;

/* An operation: its kind and colour, and the fields of its kind. Paths,
 * strings, stroke styles and raster cells live in the list's arena. */
typedef struct {
    cc_dl_kind kind;
    cc_rgba col;
    union {
        cc_affine m;  /* TRANSFORM */
        double r[4];  /* CLIP */
        struct {      /* FILL, STROKE */
            const unsigned char *verbs;
            const cc_pt *pts;
            int nv, np;
            cc_fill_rule rule;
            const cc_stroke_style *stroke;
        };
        struct {      /* TEXT; POINT uses x, y, size, angle (lwd), pch and fill */
            const char *str;
            cc_font_face face;
            int pch;
            double size, lineheight, x, y, hjust, vjust, angle;
            cc_rgba fill;
        };
        struct {      /* RASTER: column edges (2 nx), row edges (2 ny), colours (4 per cell) */
            int nx, ny;
            const double *nums;
        };
    };
} cc_dl_op;

/* Ops are kept in chunks of CC_DL_CHUNK (taken from the arena, never moved). */
#define CC_DL_CHUNK 1024

typedef struct cc_dlist {
    int width, height;   /* device size in pixels */
    cc_arena arena;      /* everything below */
    cc_dl_op **chunks;   /* the table of chunks (the only realloc) */
    int nchunks, chunks_cap;
    int nops;
    int oom;             /* an allocation failed: the list is incomplete */
} cc_dlist;

void cc_dlist_init(cc_dlist *dl, int width, int height);
void cc_dlist_free(cc_dlist *dl);

/* Empties the list for reuse, keeping its first chunk of memory. */
void cc_dlist_reset(cc_dlist *dl);

/* Op i (0 <= i < nops). */
static inline const cc_dl_op *cc_dl_at(const cc_dlist *dl, int i)
{
    return &dl->chunks[i / CC_DL_CHUNK][i % CC_DL_CHUNK];
}

/* Recording (used by the recording canvas). */
void cc_dl_clear(cc_dlist *dl, cc_rgba c);
void cc_dl_save(cc_dlist *dl);
void cc_dl_restore(cc_dlist *dl);
void cc_dl_transform(cc_dlist *dl, cc_affine m);
void cc_dl_clip(cc_dlist *dl, double x0, double y0, double x1, double y1);
void cc_dl_fill(cc_dlist *dl, const CcPath *p, cc_fill_rule rule, cc_rgba c);
void cc_dl_stroke(cc_dlist *dl, const CcPath *p, const cc_stroke_style *st, cc_rgba c);
void cc_dl_text(cc_dlist *dl, cc_font_face face, double size, double lineheight, const char *utf8, double x,
                double y, double hjust, double vjust, double angle, cc_rgba col);

void cc_dl_raster(cc_dlist *dl, int nx, int ny, const double *xs, const double *ys, const cc_rgba *cells);
void cc_dl_point(cc_dlist *dl, int pch, double x, double y, double size, double lwd, cc_rgba col, cc_rgba fill);

/* A point op's fields, and its symbol as fill / stroke ops recorded into
 * `out` (for backends that draw paths). */
static inline cc_rgba cc_dl_point_fill(const cc_dl_op *op) { return op->fill; }
void cc_dl_point_expand(const cc_dl_op *op, cc_dlist *out);

/* A raster op's column edges (2 nx), row edges (2 ny) and colour of cell
 * (r, c). */
static inline const double *cc_dl_raster_xs(const cc_dlist *dl, const cc_dl_op *op)
{
    (void)dl;
    return op->nums;
}
static inline const double *cc_dl_raster_ys(const cc_dlist *dl, const cc_dl_op *op)
{
    (void)dl;
    return op->nums + 2 * (size_t)op->nx;
}
cc_rgba cc_dl_raster_cell(const cc_dlist *dl, const cc_dl_op *op, int r, int c);

/* A read-only view of an op's path (no memory of its own: do not free). */
CcPath cc_dl_path(const cc_dlist *dl, const cc_dl_op *op);

/* The text of a CC_DL_TEXT op. */
static inline const char *cc_dl_str(const cc_dlist *dl, const cc_dl_op *op)
{
    (void)dl;
    return op->str;
}

/* Replays the list onto a raster canvas (text needs the font set). */
/*
 * As cc_dlist_replay(), in horizontal bands drawn on the threads of `pool`
 * (NULL, or a small image: in one go). The pixels are the same: each band
 * replays the whole list and draws its own rows exactly as one canvas
 * would. Loads fs's glyphs first.
 */
struct cc_pool;
void cc_dlist_replay_pool(const cc_dlist *dl, CcCanvas *cv, cc_fontset *fs, struct cc_pool *pool);

void cc_dlist_replay(const cc_dlist *dl, CcCanvas *cv, cc_fontset *fs);

#endif /* CC_DRAW_DLIST_H */
