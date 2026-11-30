/*
 * Canvas: the internal drawing surface.
 * SPDX-License-Identifier: MIT
 *
 * Pixels are premultiplied RGBA floats in sRGB space (blending happens in
 * gamma space, as in R's graphics devices). Each graphics state holds a
 * user->device transform and an axis-aligned device-space clip rectangle.
 * cc_canvas_save()/restore() push and pop the state.
 */
#ifndef CC_RASTER_CANVAS_H
#define CC_RASTER_CANVAS_H

#include "ccplot.h"
#include "raster/color.h"
#include "raster/geom.h"
#include "raster/path.h"
#include "raster/raster.h"

#define CC_CANVAS_MAX_DEPTH 64

struct cc_dlist;
struct cc_sprites;

typedef struct {
    cc_affine m;  /* user -> device transform */
    cc_rect clip; /* device-space clip rectangle */
} cc_gstate;

typedef struct CcCanvas {
    int width, height;
    float *px; /* width*height*4 premultiplied RGBA */
    cc_gstate st[CC_CANVAS_MAX_DEPTH];
    int depth; /* index of the current state */
    /* scratch buffers reused across draw calls */
    cc_polyset scratch_poly;
    cc_polyset scratch_poly2;
    cc_mask scratch_mask;
    CcPath scratch_path; /* text: a string's glyphs */
    /* recording canvas: drawing calls are appended to this display list
     * (draw/dlist.h) instead of drawn; px is NULL */
    struct cc_dlist *rec;
    int expand_points;  /* recording: points as their paths (vector backends) */
    /* raster: plotting symbols pre-rasterised at sub-pixel offsets
     * (raster/shapes.c), built lazily, owned by the canvas */
    struct cc_sprites *sprites;
    int exact_points;   /* raster: draw symbols from their paths, no sprites */
    int simd;           /* raster/simd.h level of the pixel loops */
    /* the rows this canvas draws, [band_y0, band_y1): all of them, or one
     * band of a canvas whose pixels it shares (px not owned) */
    int band_y0, band_y1;
    int owns_px;
    /* sprites: 0 normal; 1 prepare (build the sprites points need, draw
     * nothing); 2 shared (another canvas's cache, read only: bands) */
    int sprite_mode;
} CcCanvas;

CcCanvas *cc_canvas_new(int width, int height);

/* A canvas that records into `dl` (its size is the list's). The state
 * calls still track transforms and clips. */
CcCanvas *cc_canvas_new_recorder(struct cc_dlist *dl);
void cc_canvas_free(CcCanvas *cv);

/* A canvas drawing rows [y0, y1) of `full`'s pixels (shared), starting from
 * its state. Every pixel of the band comes out as `full` would draw it;
 * bands of one canvas can be drawn on different threads. */
CcCanvas *cc_canvas_new_band(const CcCanvas *full, int y0, int y1);
/* Uses SIMD level `level` (raster/simd.h; it must be available) for the
 * pixel loops; canvases start with the fastest. The pixels are the same. */
void cc_canvas_set_simd(CcCanvas *cv, int level);

/* Sets every pixel to `c`, ignoring clip and transform. */
void cc_canvas_clear(CcCanvas *cv, cc_rgba c);

/* Pushes or pops the graphics state. Returns 0, or -1 on overflow/underflow. */
int cc_canvas_save(CcCanvas *cv);
int cc_canvas_restore(CcCanvas *cv);

/* Post-multiplies the current transform: `m` applies first, in user space. */
void cc_canvas_transform(CcCanvas *cv, cc_affine m);
void cc_canvas_translate(CcCanvas *cv, double tx, double ty);
void cc_canvas_scale(CcCanvas *cv, double sx, double sy);
void cc_canvas_rotate_deg(CcCanvas *cv, double deg);

/* Intersects the clip with a user-space rectangle. Under rotation the
 * rectangle's device-space bounding box is used. */
void cc_canvas_clip_rect(CcCanvas *cv, double x0, double y0, double x1, double y1);

static inline const cc_gstate *cc_canvas_state(const CcCanvas *cv) { return &cv->st[cv->depth]; }

/* Composites `c` (straight alpha) through a coverage mask, source-over. */
void cc_canvas_paint_mask(CcCanvas *cv, const cc_mask *m, cc_rgba c);

/* Fills device-space contours (open ones closed implicitly) with the
 * current clip. */
void cc_canvas_fill_polyset(CcCanvas *cv, const cc_polyset *s, cc_fill_rule rule, cc_rgba c);

/* Whether path p (current transform), grown by `margin` device pixels,
 * misses the rows of a band canvas (0 for a full canvas). */
int cc_canvas_misses_band(const CcCanvas *cv, const CcPath *p, double margin);

/* Fills a user-space path with the current transform and clip. */
void cc_canvas_fill_path(CcCanvas *cv, const CcPath *p, cc_fill_rule rule, cc_rgba c);

/*
 * A grid of cells (geom_raster): row r spans user y ys[2r]..ys[2r+1] and
 * column c spans xs[2c]..xs[2c+1]; cells[r * nx + c] is its colour
 * (straight alpha; a = 0: no cell). Each cell is filled as a rectangle.
 */
void cc_canvas_raster(CcCanvas *cv, int nx, int ny, const double *xs, const double *ys, const cc_rgba *cells);

/* Converts to a new RGBA8 straight-alpha image. */
CcImage *cc_canvas_to_image(const CcCanvas *cv);
/* The same, with rows converted on the threads of `pool` (or NULL). */
struct cc_pool;
CcImage *cc_canvas_to_image_pool(const CcCanvas *cv, struct cc_pool *pool);

#endif /* CC_RASTER_CANVAS_H */
