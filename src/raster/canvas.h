/*
 * Canvas: the internal drawing surface.
 * SPDX-License-Identifier: MIT
 *
 * Pixels are premultiplied RGBA floats in sRGB space (blending happens in
 * gamma space, as in R's graphics devices). Each graphics state holds a
 * user->device transform and an axis-aligned device-space clip rectangle.
 * cy_canvas_save()/restore() push and pop the state.
 */
#ifndef CY_RASTER_CANVAS_H
#define CY_RASTER_CANVAS_H

#include "cyplot.h"
#include "raster/color.h"
#include "raster/geom.h"
#include "raster/path.h"
#include "raster/raster.h"

#define CY_CANVAS_MAX_DEPTH 64

struct cy_dlist;
struct cy_sprites;

typedef struct {
    cy_affine m;  /* user -> device transform */
    cy_rect clip; /* device-space clip rectangle */
} cy_gstate;

typedef struct CyCanvas {
    int width, height;
    float *px; /* width*height*4 premultiplied RGBA */
    cy_gstate st[CY_CANVAS_MAX_DEPTH];
    int depth; /* index of the current state */
    /* scratch buffers reused across draw calls */
    cy_polyset scratch_poly;
    cy_polyset scratch_poly2;
    cy_mask scratch_mask;
    CyPath scratch_path; /* text: a string's glyphs */
    /* recording canvas: drawing calls are appended to this display list
     * (draw/dlist.h) instead of drawn; px is NULL */
    struct cy_dlist *rec;
    int expand_points;  /* recording: points as their paths (vector backends) */
    /* raster: plotting symbols pre-rasterised at sub-pixel offsets
     * (raster/shapes.c), built lazily, owned by the canvas */
    struct cy_sprites *sprites;
    int exact_points;   /* raster: draw symbols from their paths, no sprites */
    int simd;           /* raster/simd.h level of the pixel loops */
    /* the rows this canvas draws, [band_y0, band_y1): all of them, or one
     * band of a canvas whose pixels it shares (px not owned) */
    int band_y0, band_y1;
    int owns_px;
    /* sprites: 0 normal; 1 prepare (build the sprites points need, draw
     * nothing); 2 shared (another canvas's cache, read only: bands) */
    int sprite_mode;
} CyCanvas;

CyCanvas *cy_canvas_new(int width, int height);

/* A canvas that records into `dl` (its size is the list's). The state
 * calls still track transforms and clips. */
CyCanvas *cy_canvas_new_recorder(struct cy_dlist *dl);
void cy_canvas_free(CyCanvas *cv);

/* A canvas drawing rows [y0, y1) of `full`'s pixels (shared), starting from
 * its state. Every pixel of the band comes out as `full` would draw it;
 * bands of one canvas can be drawn on different threads. */
CyCanvas *cy_canvas_new_band(const CyCanvas *full, int y0, int y1);
/* Uses SIMD level `level` (raster/simd.h; it must be available) for the
 * pixel loops; canvases start with the fastest. The pixels are the same. */
void cy_canvas_set_simd(CyCanvas *cv, int level);

/* Sets every pixel to `c`, ignoring clip and transform. */
void cy_canvas_clear(CyCanvas *cv, cy_rgba c);

/* Pushes or pops the graphics state. Returns 0, or -1 on overflow/underflow. */
int cy_canvas_save(CyCanvas *cv);
int cy_canvas_restore(CyCanvas *cv);

/* Post-multiplies the current transform: `m` applies first, in user space. */
void cy_canvas_transform(CyCanvas *cv, cy_affine m);
void cy_canvas_translate(CyCanvas *cv, double tx, double ty);
void cy_canvas_scale(CyCanvas *cv, double sx, double sy);
void cy_canvas_rotate_deg(CyCanvas *cv, double deg);

/* Intersects the clip with a user-space rectangle. Under rotation the
 * rectangle's device-space bounding box is used. */
void cy_canvas_clip_rect(CyCanvas *cv, double x0, double y0, double x1, double y1);

static inline const cy_gstate *cy_canvas_state(const CyCanvas *cv) { return &cv->st[cv->depth]; }

/* Composites `c` (straight alpha) through a coverage mask, source-over. */
void cy_canvas_paint_mask(CyCanvas *cv, const cy_mask *m, cy_rgba c);

/* Fills device-space contours (open ones closed implicitly) with the
 * current clip. */
void cy_canvas_fill_polyset(CyCanvas *cv, const cy_polyset *s, cy_fill_rule rule, cy_rgba c);

/* Whether path p (current transform), grown by `margin` device pixels,
 * misses the rows of a band canvas (0 for a full canvas). */
int cy_canvas_misses_band(const CyCanvas *cv, const CyPath *p, double margin);

/* Fills a user-space path with the current transform and clip. */
void cy_canvas_fill_path(CyCanvas *cv, const CyPath *p, cy_fill_rule rule, cy_rgba c);

/*
 * A grid of cells (geom_raster): row r spans user y ys[2r]..ys[2r+1] and
 * column c spans xs[2c]..xs[2c+1]; cells[r * nx + c] is its colour
 * (straight alpha; a = 0: no cell). Each cell is filled as a rectangle.
 */
void cy_canvas_raster(CyCanvas *cv, int nx, int ny, const double *xs, const double *ys, const cy_rgba *cells);

/* Converts to a new RGBA8 straight-alpha image. */
CyImage *cy_canvas_to_image(const CyCanvas *cv);
/* The same, with rows converted on the threads of `pool` (or NULL). */
struct cy_pool;
CyImage *cy_canvas_to_image_pool(const CyCanvas *cv, struct cy_pool *pool);

#endif /* CY_RASTER_CANVAS_H */
