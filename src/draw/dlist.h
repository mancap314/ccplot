/*
 * Display list: the drawing operations of a plot, recorded once and
 * replayed by each backend (the raster canvas now; SVG and PDF writers).
 *
 * A canvas created with cy_canvas_new_recorder() appends every drawing call
 * (state, transforms, clips, path fills and strokes, text) to a list
 * instead of drawing it. cy_dlist_replay() issues the same calls, in the
 * same order and with the same arguments, to a raster canvas, so recording
 * changes no pixel. Paths, points and strings live in arenas owned by the
 * list; text keeps its string, font face and justification, so vector
 * backends can write real text with the same layout.
 * SPDX-License-Identifier: MIT
 */
#ifndef CY_DRAW_DLIST_H
#define CY_DRAW_DLIST_H

#include <stddef.h>

#include "raster/canvas.h"
#include "raster/stroke.h"
#include "raster/text.h"
#include "runtime/arena.h"

typedef enum {
    CY_DL_CLEAR,     /* col: every pixel, ignoring clip and transform */
    CY_DL_SAVE,
    CY_DL_RESTORE,
    CY_DL_TRANSFORM, /* m: post-multiplied onto the current transform */
    CY_DL_CLIP,      /* r: user-space rectangle x0, y0, x1, y1 */
    CY_DL_FILL,      /* path, rule, col */
    CY_DL_STROKE,    /* path, stroke, col */
    CY_DL_TEXT,      /* text: str, face, size, lineheight, x, y, hjust, vjust, angle, col */
    CY_DL_RASTER,    /* cells: nx x ny colours, column and row edges (cy_canvas_raster) */
    CY_DL_POINT      /* a plotting symbol: pch, x, y, size, lwd (angle), col, fill */
} cy_dl_kind;

/* An operation: its kind and colour, and the fields of its kind. Paths,
 * strings, stroke styles and raster cells live in the list's arena. */
typedef struct {
    cy_dl_kind kind;
    cy_rgba col;
    union {
        cy_affine m;  /* TRANSFORM */
        double r[4];  /* CLIP */
        struct {      /* FILL, STROKE */
            const unsigned char *verbs;
            const cy_pt *pts;
            int nv, np;
            cy_fill_rule rule;
            const cy_stroke_style *stroke;
        };
        struct {      /* TEXT; POINT uses x, y, size, angle (lwd), pch and fill */
            const char *str;
            cy_font_face face;
            int pch;
            double size, lineheight, x, y, hjust, vjust, angle;
            cy_rgba fill;
        };
        struct {      /* RASTER: column edges (2 nx), row edges (2 ny), colours (4 per cell) */
            int nx, ny;
            const double *nums;
        };
    };
} cy_dl_op;

/* Ops are kept in chunks of CY_DL_CHUNK (taken from the arena, never moved). */
#define CY_DL_CHUNK 1024

typedef struct cy_dlist {
    int width, height;   /* device size in pixels */
    cy_arena arena;      /* everything below */
    cy_dl_op **chunks;   /* the table of chunks (the only realloc) */
    int nchunks, chunks_cap;
    int nops;
    int oom;             /* an allocation failed: the list is incomplete */
} cy_dlist;

void cy_dlist_init(cy_dlist *dl, int width, int height);
void cy_dlist_free(cy_dlist *dl);

/* Empties the list for reuse, keeping its first chunk of memory. */
void cy_dlist_reset(cy_dlist *dl);

/* Op i (0 <= i < nops). */
static inline const cy_dl_op *cy_dl_at(const cy_dlist *dl, int i)
{
    return &dl->chunks[i / CY_DL_CHUNK][i % CY_DL_CHUNK];
}

/* Recording (used by the recording canvas). */
void cy_dl_clear(cy_dlist *dl, cy_rgba c);
void cy_dl_save(cy_dlist *dl);
void cy_dl_restore(cy_dlist *dl);
void cy_dl_transform(cy_dlist *dl, cy_affine m);
void cy_dl_clip(cy_dlist *dl, double x0, double y0, double x1, double y1);
void cy_dl_fill(cy_dlist *dl, const CyPath *p, cy_fill_rule rule, cy_rgba c);
void cy_dl_stroke(cy_dlist *dl, const CyPath *p, const cy_stroke_style *st, cy_rgba c);
void cy_dl_text(cy_dlist *dl, cy_font_face face, double size, double lineheight, const char *utf8, double x,
                double y, double hjust, double vjust, double angle, cy_rgba col);

void cy_dl_raster(cy_dlist *dl, int nx, int ny, const double *xs, const double *ys, const cy_rgba *cells);
void cy_dl_point(cy_dlist *dl, int pch, double x, double y, double size, double lwd, cy_rgba col, cy_rgba fill);

/* A point op's fields, and its symbol as fill / stroke ops recorded into
 * `out` (for backends that draw paths). */
static inline cy_rgba cy_dl_point_fill(const cy_dl_op *op) { return op->fill; }
void cy_dl_point_expand(const cy_dl_op *op, cy_dlist *out);

/* A raster op's column edges (2 nx), row edges (2 ny) and colour of cell
 * (r, c). */
static inline const double *cy_dl_raster_xs(const cy_dlist *dl, const cy_dl_op *op)
{
    (void)dl;
    return op->nums;
}
static inline const double *cy_dl_raster_ys(const cy_dlist *dl, const cy_dl_op *op)
{
    (void)dl;
    return op->nums + 2 * (size_t)op->nx;
}
cy_rgba cy_dl_raster_cell(const cy_dlist *dl, const cy_dl_op *op, int r, int c);

/* A read-only view of an op's path (no memory of its own: do not free). */
CyPath cy_dl_path(const cy_dlist *dl, const cy_dl_op *op);

/* The text of a CY_DL_TEXT op. */
static inline const char *cy_dl_str(const cy_dlist *dl, const cy_dl_op *op)
{
    (void)dl;
    return op->str;
}

/* Replays the list onto a raster canvas (text needs the font set). */
/*
 * As cy_dlist_replay(), in horizontal bands drawn on the threads of `pool`
 * (NULL, or a small image: in one go). The pixels are the same: each band
 * replays the whole list and draws its own rows exactly as one canvas
 * would. Loads fs's glyphs first.
 */
struct cy_pool;
void cy_dlist_replay_pool(const cy_dlist *dl, CyCanvas *cv, cy_fontset *fs, struct cy_pool *pool);

void cy_dlist_replay(const cy_dlist *dl, CyCanvas *cv, cy_fontset *fs);

#endif /* CY_DRAW_DLIST_H */
